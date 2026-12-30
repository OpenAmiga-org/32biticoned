/* The Text tool and its window: a click with the tool on a text edits
   that text layer, a click elsewhere puts a new text layer there. The
   window has the text (several lines), the font (outline fonts only),
   its size in pixels, how the lines are aligned, Bold and Italic, the
   colour and the angle; the main view shows the text as it changes.
   OK keeps it as one undo step in each image it goes to; Cancel leaves
   the layer as it was (a new one goes again). Modal to the main window. */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <gadgets/texteditor.h>
#include <libraries/asl.h>
#include <libraries/Picasso96.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/asl.h>
#include <proto/Picasso96API.h>
#include "gui.h"
#include "project.h"
#include "workspace.h"

enum
{
    TXID_TEXT = 1, TXID_FONT, TXID_SIZE, TXID_ALIGN, TXID_BOLD, TXID_ITALIC, TXID_COLOUR, TXID_ANGLE,
    TXID_BOTH, TXID_OK, TXID_CANCEL, TXID_COUNT
};

/* What a new text starts with: the last text's font and style. */
static struct TextParams lasttext;
static BOOL havelast;

/* The font requester lists the fonts that have outlines (a .otag). */
static ULONG FontFilter(struct Hook *hook, struct FontRequester *fr, struct TextAttr *ta)
{
    char path[300];
    const char *dot;
    BPTR lock;
    APTR oldwin;
    size_t n;

    if (ta == NULL || ta->ta_Name == NULL || (dot = strrchr(ta->ta_Name, '.')) == NULL ||
        (n = (size_t)(dot - ta->ta_Name)) > sizeof(path) - 12)
        return FALSE;
    strcpy(path, "FONTS:");
    strncat(path, ta->ta_Name, n);
    strcat(path, ".otag");
    oldwin = IDOS->SetProcWindow((APTR)-1);
    lock = IDOS->Lock(path, SHARED_LOCK);
    IDOS->SetProcWindow(oldwin);
    if (lock == ZERO)
        return FALSE;
    IDOS->UnLock(lock);
    return TRUE;
}

/* The font's name without ".font", for its button. */
static void FontLabel(const char *font, char *out, size_t size)
{
    const char *dot = strrchr(font, '.');
    size_t n = dot != NULL && strcmp(dot, ".font") == 0 ? (size_t)(dot - font) : strlen(font);

    if (n >= size)
        n = size - 1;
    memcpy(out, font, n);
    out[n] = '\0';
}

/* The editor's text into t->text (lines split by \n, no last \n). */
static void EditorText(Object *ed, struct Window *win, struct TextParams *t)
{
    STRPTR s = (STRPTR)IIntuition->IDoMethod(ed, GM_TEXTEDITOR_ExportText, NULL);
    size_t n;

    t->text[0] = '\0';
    if (s == NULL)
        return;
    strncpy(t->text, s, TEXT_MAXLEN - 1);
    t->text[TEXT_MAXLEN - 1] = '\0';
    IExec->FreeVec(s);
    n = strlen(t->text);
    while (n > 0 && (t->text[n - 1] == '\n' || t->text[n - 1] == '\r'))
        t->text[--n] = '\0';
}

struct TxState
{
    struct ColorMap *cm;
    LONG pen;
    uint32_t pencolor;
};

static void TxPen(struct TxState *tx, Object *button, struct Window *win, uint32_t color)
{
    LONG pen;

    if (tx->pen >= 0 && tx->pencolor == color)
        return;
    pen = IGraphics->ObtainBestPen(tx->cm, ((color >> 16) & 0xFF) * 0x01010101, ((color >> 8) & 0xFF) * 0x01010101,
        (color & 0xFF) * 0x01010101, OBP_Precision, PRECISION_EXACT, TAG_DONE);
    if (pen < 0)
        return;
    if (win != NULL)
        IIntuition->RefreshSetGadgetAttrs((struct Gadget *)button, win, NULL,
            BUTTON_BackgroundPen, pen, BUTTON_FillPen, pen, TAG_DONE);
    else
        IIntuition->SetAttrs(button, BUTTON_BackgroundPen, pen, BUTTON_FillPen, pen, TAG_DONE);
    if (tx->pen >= 0)
        IGraphics->ReleasePen(tx->cm, tx->pen);
    tx->pen = pen;
    tx->pencolor = color;
}

/* The gadgets' values into t (the text and colour are kept apart). */
static void TxGet(Object **gad, struct TextParams *t)
{
    uint32 v;

    IIntuition->GetAttr(INTEGER_Number, gad[TXID_SIZE], &v);
    t->size = (int)(int32)v;
    IIntuition->GetAttr(CHOOSER_Selected, gad[TXID_ALIGN], &v);
    t->align = (int)v;
    t->flags = 0;
    IIntuition->GetAttr(GA_Selected, gad[TXID_BOLD], &v);
    if (v)
        t->flags |= TEXT_BOLD;
    IIntuition->GetAttr(GA_Selected, gad[TXID_ITALIC], &v);
    if (v)
        t->flags |= TEXT_ITALIC;
    IIntuition->GetAttr(SLIDER_Level, gad[TXID_ANGLE], &v);
    t->angle = (int32)v * 10;
    TextClamp(t);
}

/* The topmost visible text layer whose text is at x, y (within a pixel
   or two of its letters' box), or -1. */
static int TextAt(CProject *p, int state, int32 x, int32 y, uint32 *buf)
{
    struct RenderInfo ri = {buf, 256 * 4, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    int i, px, py, x0, y0, x1, y1;

    IGraphics->InitRastPort(&rp);
    for (i = p->GetNumLayers() - 1; i >= 0; i--)
    {
        if (p->GetLayer(i)->hidden || !p->IsText(i, state))
            continue;
        rp.BitMap = p->LayerBitMap(i, state);
        IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, 256, 256);
        x0 = y0 = 256;
        x1 = y1 = -1;
        for (py = 0; py < 256; py++)
            for (px = 0; px < 256; px++)
                if (buf[py * 256 + px] >> 24)
                {
                    if (px < x0) x0 = px;
                    if (px > x1) x1 = px;
                    if (py < y0) y0 = py;
                    if (py > y1) y1 = py;
                }
        if (x1 >= 0 && x >= x0 - 2 && x <= x1 + 2 && y >= y0 - 2 && y <= y1 + 2)
            return i;
    }
    return -1;
}

void CGUI :: TextTool(int32 x, int32 y, int mode)
{
    struct TextParams *t, *orig = NULL;
    struct TxState tx;
    struct Hook filterhook = {{NULL, NULL}, (HOOKFUNC)FontFilter, NULL, NULL};
    struct Window *mainwin, *win;
    struct ClassLibrary *edbase;
    Class *edclass = NULL;
    struct BitMap *keep = NULL;
    Object *gad[TXID_COUNT], *txwin = NULL;
    uint32 sigmask, result, v;
    uint16 code;
    BOOL done = FALSE, ok = FALSE, isnew, both = TRUE;
    int cur, i, err, otherstate = m_state ^ 1;
    uint32 *buf;
    char fontlabel[TEXT_FONTLEN];
    static CONST_STRPTR aligns[] = {"Left", "Centre", "Right", NULL};

    if (m_proj == NULL || m_proj->IsImage() || m_proj->GetNumLayers() == 0)
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&mainwin);
    CancelStroke();
    EndPolygon();
    if (m_alphamode)
        CopyAlphaToARGB();
    if (mode == TEXTTOOL_EDIT)
    {
        /* The current layer: a text layer in either image. */
        i = m_proj->GetCurLayer();
        if (!m_proj->IsTextLayer(i))
            return;
    }
    else if (mode == TEXTTOOL_NEW)
        i = -1;
    else
    {
        /* A text there: that layer is edited; else a new one. */
        if ((buf = (uint32 *)malloc(256 * 256 * 4)) == NULL)
            return;
        i = TextAt(m_proj, m_state, x, y, buf);
        free(buf);
    }
    isnew = i < 0;
    if ((t = (struct TextParams *)malloc(sizeof(*t))) == NULL)
        return;
    /* A new layer dropped again leaves the icon as changed as it was. */
    BOOL waschanged = m_changed, wastabchanged = m_tabchanged;

    if (isnew)
    {
        int n = m_proj->GetNumLayers();

        if (IsSharedDoc(m_proj))
        {
            Ask(mainwin, "A shared layer's own file has one layer:\n"
                "a text cannot be added to it.", "OK", NULL);
            free(t);
            return;
        }
        AddLayer();
        if (m_proj->GetNumLayers() == n)
        {
            free(t);
            return;
        }
        cur = m_proj->GetCurLayer();
        snprintf(m_proj->GetLayer(cur)->name, LAYERNAMELEN, "Text");
        if (havelast)
            *t = lasttext;
        else
            TextDefaults(t);
        t->text[0] = '\0';
        t->angle = 0;
        t->color = (uint32_t)(m_red & 0xFF) << 16 | (uint32_t)(m_green & 0xFF) << 8 | (uint32_t)(m_blue & 0xFF);
        /* Where clicked (the pixel's middle), or the icon's middle. */
        t->x = x >= 0 ? x * 64 + 32 : (int32)m_proj->GetWidth() * 32;
        t->y = y >= 0 ? y * 64 + 32 : (int32)m_proj->GetHeight() * 32;
        UpdateLayerList();
    }
    else
    {
        SelectLayer(i);
        cur = i;
        /* Text only in the other image (Edit layer): that text to start
           from, and this image becomes text with OK. */
        if (!m_proj->IsText(cur, m_state))
            *t = *m_proj->GetLayer(cur)->text[otherstate];
        else
        {
            *t = *m_proj->GetLayer(cur)->text[m_state];
            if ((orig = (struct TextParams *)malloc(sizeof(*orig))) == NULL)
            {
                free(t);
                return;
            }
            *orig = *t;
        }
        /* Both images when the other one has the same text. */
        both = m_proj->IsText(cur, otherstate) && TextSame(m_proj->GetLayer(cur)->text[otherstate], t);
        LayersChanged();
    }
    /* The layer's pixels as they are, for Cancel (its font may be gone). */
    if ((keep = AllocARGB(256, 256)) != NULL)
        IGraphics->BltBitMap(m_proj->GetBitMap(m_state), 0, 0, keep, 0, 0, 256, 256, 0xC0, 0xFF, NULL);
    edbase = keep != NULL ? IIntuition->OpenClass("gadgets/texteditor.gadget", 0, &edclass) : NULL;
    tx.cm = m_s->ViewPort.ColorMap;
    tx.pen = -1;
    tx.pencolor = 0;
    FontLabel(t->font, fontlabel, sizeof(fontlabel));
    memset(gad, 0, sizeof(gad));
    if (edbase != NULL)
        txwin = WindowObject,
            WA_Title, isnew ? "New text" : "Text",
            WA_ScreenTitle, "32BitIconEd",
            ScreenTag(), m_s,
            WA_CloseGadget, TRUE,
            WA_DepthGadget, TRUE,
            WA_DragBar, TRUE,
            WA_SizeGadget, TRUE,
            WA_Activate, TRUE,
            WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_INTUITICKS,
            WINDOW_RefWindow, mainwin,
            WINDOW_Position, WPOS_CENTERWINDOW,
            WINDOW_Layout, VGroupObject,
                LAYOUT_AddChild, gad[TXID_TEXT] = (Object *)IIntuition->NewObject(edclass, NULL,
                    GA_ID, TXID_TEXT,
                    GA_RelVerify, TRUE,
                    GA_TEXTEDITOR_Contents, t->text,
                TAG_DONE),
                CHILD_MinWidth, 300,
                CHILD_MinHeight, 80,
                LAYOUT_AddChild, VGroupObject,
                    LAYOUT_BevelStyle, BVS_GROUP,
                    LAYOUT_Label, "Font",
                    LAYOUT_AddChild, gad[TXID_FONT] = ButtonObject,
                        GA_ID, TXID_FONT,
                        GA_RelVerify, TRUE,
                        GA_Underscore, 0,       /* before the text: the tags are taken in order */
                        GA_Text, fontlabel,
                    EndObject,
                    CHILD_Label, LabelObject, LABEL_Text, "_Font", LabelEnd,
                    LAYOUT_AddChild, HGroupObject,
                        LAYOUT_AddChild, gad[TXID_SIZE] = IntegerObject,
                            GA_ID, TXID_SIZE,
                            GA_RelVerify, TRUE,
                            INTEGER_Minimum, TEXT_MINSIZE,
                            INTEGER_Maximum, TEXT_MAXSIZE,
                            INTEGER_Number, t->size,
                            INTEGER_MaxChars, 3,
                            INTEGER_Arrows, TRUE,
                        EndObject,
                        LAYOUT_AddChild, LabelObject, LABEL_Text, "pixels", LabelEnd,
                        CHILD_WeightedWidth, 0,
                    EndObject,
                    CHILD_Label, LabelObject, LABEL_Text, "_Size", LabelEnd,
                    LAYOUT_AddChild, HGroupObject,
                        LAYOUT_AddChild, gad[TXID_BOLD] = CheckBoxObject,
                            GA_ID, TXID_BOLD,
                            GA_RelVerify, TRUE,
                            GA_Text, "_Bold",
                            GA_Selected, (t->flags & TEXT_BOLD) != 0,
                        EndObject,
                        LAYOUT_AddChild, gad[TXID_ITALIC] = CheckBoxObject,
                            GA_ID, TXID_ITALIC,
                            GA_RelVerify, TRUE,
                            GA_Text, "_Italic",
                            GA_Selected, (t->flags & TEXT_ITALIC) != 0,
                        EndObject,
                    EndObject,
                    CHILD_Label, LabelObject, LABEL_Text, "Style", LabelEnd,
                EndObject,
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, VGroupObject,
                    LAYOUT_BevelStyle, BVS_GROUP,
                    LAYOUT_Label, "Look",
                    LAYOUT_AddChild, gad[TXID_ALIGN] = ChooserObject,
                        GA_ID, TXID_ALIGN,
                        GA_RelVerify, TRUE,
                        CHOOSER_LabelArray, aligns,
                        CHOOSER_Selected, t->align,
                    EndObject,
                    CHILD_Label, LabelObject, LABEL_Text, "_Lines", LabelEnd,
                    LAYOUT_AddChild, gad[TXID_COLOUR] = ButtonObject,
                        GA_ID, TXID_COLOUR,
                        GA_RelVerify, TRUE,
                        GA_Text, "",
                    EndObject,
                    CHILD_Label, LabelObject, LABEL_Text, "_Colour", LabelEnd,
                    LAYOUT_AddChild, gad[TXID_ANGLE] = SliderObject,
                        GA_ID, TXID_ANGLE,
                        GA_RelVerify, TRUE,
                        SLIDER_Min, -179,
                        SLIDER_Max, 180,
                        SLIDER_Level, t->angle / 10,
                        SLIDER_Orientation, SLIDER_HORIZONTAL,
                        SLIDER_LevelPlace, PLACETEXT_RIGHT,
                        SLIDER_LevelFormat, "%4ld",
                        SLIDER_LevelMaxLen, 4,
                    EndObject,
                    CHILD_Label, LabelObject, LABEL_Text, "_Angle", LabelEnd,
                    LAYOUT_AddChild, gad[TXID_BOTH] = CheckBoxObject,
                        GA_ID, TXID_BOTH,
                        GA_RelVerify, TRUE,
                        GA_Text, "Both i_mages",
                        GA_Selected, both,
                    EndObject,
                EndObject,
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_EvenSize, TRUE,
                    LAYOUT_AddChild, gad[TXID_OK] = ButtonObject,
                        GA_ID, TXID_OK,
                        GA_RelVerify, TRUE,
                        GA_Text, "_OK",
                    EndObject,
                    CHILD_WeightedWidth, 0,
                    LAYOUT_AddChild, SpaceObject, EndObject,
                    LAYOUT_AddChild, gad[TXID_CANCEL] = ButtonObject,
                        GA_ID, TXID_CANCEL,
                        GA_RelVerify, TRUE,
                        GA_Text, "Ca_ncel",
                    EndObject,
                    CHILD_WeightedWidth, 0,
                EndObject,
                CHILD_WeightedHeight, 0,
            EndObject,
        EndObject;

    if (edbase == NULL || txwin == NULL)
        Ask(mainwin, "The Text window cannot be opened (it needs\n"
            "texteditor.gadget and enough memory).", "OK", NULL);
    if (txwin != NULL && gad[TXID_TEXT] != NULL)
        TxPen(&tx, gad[TXID_COLOUR], NULL, t->color);
    if (txwin != NULL && gad[TXID_TEXT] != NULL && (win = (struct Window *)IIntuition->IDoMethod(txwin, WM_OPEN)) != NULL)
    {
        struct TextParams shown;
        BOOL dirty = FALSE;

        Block(TRUE);
        /* Typing goes to the text at once. */
        IIntuition->IDoMethod(txwin, WM_ACTIVATEGADGET, gad[TXID_TEXT]);
        shown = *t;
        IIntuition->GetAttr(WINDOW_SigMask, txwin, &sigmask);
        while (!done)
        {
            IExec->Wait(sigmask | m_sigmask);
            DrainBlocked(txwin);
            while ((result = IIntuition->IDoMethod(txwin, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG)
            {
                switch (result & WMHI_CLASSMASK)
                {
                case WMHI_CLOSEWINDOW:
                    done = TRUE;
                    break;
                case WMHI_INTUITICK:
                    /* What is typed is shown about ten times a second. */
                    dirty = TRUE;
                    break;
                case WMHI_GADGETUP:
                    switch (result & WMHI_GADGETMASK)
                    {
                    case TXID_FONT:
                        {
                            struct FontRequester *fr;

                            if ((fr = (struct FontRequester *)IAsl->AllocAslRequestTags(ASL_FontRequest,
                                    ASLFO_Window, win,
                                    ASLFO_SleepWindow, TRUE,
                                    ASLFO_TitleText, "Font (outline fonts)",
                                    ASLFO_InitialName, t->font,
                                    ASLFO_InitialSize, t->size,
                                    ASLFO_FilterFunc, &filterhook,
                                    ASLFO_MaxHeight, TEXT_MAXSIZE,
                                TAG_DONE)) != NULL)
                            {
                                if (IAsl->AslRequest(fr, NULL) && fr->fo_Attr.ta_Name != NULL)
                                {
                                    strncpy(t->font, fr->fo_Attr.ta_Name, TEXT_FONTLEN - 1);
                                    t->font[TEXT_FONTLEN - 1] = '\0';
                                    FontLabel(t->font, fontlabel, sizeof(fontlabel));
                                    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[TXID_FONT], win, NULL,
                                        GA_Text, fontlabel, TAG_DONE);
                                    dirty = TRUE;
                                }
                                IAsl->FreeAslRequest(fr);
                            }
                        }
                        break;
                    case TXID_COLOUR:
                        if (ColourWindow(txwin))
                        {
                            t->color = (uint32_t)(m_red & 0xFF) << 16 | (uint32_t)(m_green & 0xFF) << 8 | (uint32_t)(m_blue & 0xFF);
                            TxPen(&tx, gad[TXID_COLOUR], win, t->color);
                            dirty = TRUE;
                        }
                        break;
                    case TXID_OK:
                        ok = TRUE;
                        done = TRUE;
                        break;
                    case TXID_CANCEL:
                        done = TRUE;
                        break;
                    default:
                        dirty = TRUE;
                        break;
                    }
                    break;
                }
            }
            if (dirty && !done)
            {
                dirty = FALSE;
                EditorText(gad[TXID_TEXT], win, t);
                TxGet(gad, t);
                if (!TextSame(t, &shown))
                {
                    /* Shown without an undo step; OK makes it one. */
                    shown = *t;
                    m_proj->SetLayerText(cur, m_state, t);
                    if (m_proj->RenderText(cur, m_state) == 1)
                        ClearBitMap(m_proj->GetBitMap(m_state)), CopyARGBToAlpha();
                    m_proj->FxDirty(cur);
                    Redraw();
                    RedrawPreview();
                }
            }
        }
        if (ok)
        {
            EditorText(gad[TXID_TEXT], win, t);
            TxGet(gad, t);
            IIntuition->GetAttr(GA_Selected, gad[TXID_BOTH], &v);
            both = v != 0;
        }
        Block(FALSE);
        IExec->Signal(IExec->FindTask(NULL), 1L << m_port->mp_SigBit);
    }
    if (txwin != NULL)
        IIntuition->DisposeObject(txwin);
    if (edbase != NULL)
        IIntuition->CloseClass(edbase);
    if (tx.pen >= 0)
        IGraphics->ReleasePen(tx.cm, tx.pen);
    /* As it was before the window (the view showed the changes). */
    m_proj->SetLayerText(cur, m_state, orig);
    if (keep != NULL)
    {
        IGraphics->BltBitMap(keep, 0, 0, m_proj->GetBitMap(m_state), 0, 0, 256, 256, 0xC0, 0xFF, NULL);
        CopyARGBToAlpha();
        IGraphics->FreeBitMap(keep);
    }
    m_proj->FxDirty(cur);
    /* Nothing typed: no text (a new layer goes again). */
    if (ok && t->text[0] == '\0' && isnew)
        ok = FALSE;
    if (ok && t->text[0] == '\0')
    {
        Ask(mainwin, "A text layer needs some text: it is left as it was.", "OK", NULL);
        ok = FALSE;
    }
    /* Each image changed only when its text is another (no empty undo
       step for an unchanged one). */
    BOOL here = orig == NULL || !TextSame(t, orig);
    BOOL there = both && !(m_proj->IsText(cur, otherstate) && TextSame(m_proj->GetLayer(cur)->text[otherstate], t));

    if (ok && (here || there))
    {
        err = here ? StoreText(m_state, t) : 0;
        if (err == 0 && there)
            err = StoreText(otherstate, t);
        TextStoreNote(err, t->font);
        if (err == 0 || !isnew)
        {
            lasttext = *t;
            havelast = TRUE;
        }
        if (err != 0 && isnew && !m_proj->IsText(cur, m_state))
            ok = FALSE;
    }
    /* The new layer goes again, without asking. */
    if (!ok && isnew)
    {
        DropCurrentLayer();
        m_changed = waschanged;
        m_tabchanged = wastabchanged;
    }
    free(orig);
    free(t);
    if (m_alphamode)
        CopyARGBToAlpha();
    LayersChanged();
    ShowDoc();
}
