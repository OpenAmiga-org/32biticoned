/* The Transform window: size, rotation, flips and moves of the layers of
   the image you edit, about a centre shown as a marker that can be
   dragged, shown live, with its own undo/redo. Modal to the main
   window. Unlike the effects, these are written into the pixels on Use,
   after an "are you sure". A chooser picks the layer (only the visible
   ones); each keeps its own settings and undo while the window is open.
   "Apply to: Whole icon" instead turns all the icon's own layers together
   (hidden ones too; shared ones stay as they are) with one set of
   settings, on the image you edit or on both. */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdlib.h>
#include <string.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <intuition/icclass.h>
#include <libraries/Picasso96.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/Picasso96API.h>
#include "gui.h"
#include "project.h"
#include "effects.h"
#include "fxwin.h"
#include "workspace.h"

enum
{
    TFID_SIZE = FXPV_NATURAL + 1, TFID_SIZEDEF, TFID_ANGLE, TFID_LEFT, TFID_RIGHT, TFID_HALF,
    TFID_FLIPX, TFID_FLIPY, TFID_UP, TFID_DOWN, TFID_MOVELEFT, TFID_MOVERIGHT, TFID_CENTRE, TFID_UNDO, TFID_REDO, TFID_RESET, TFID_USE, TFID_CANCEL, TFID_LAYER, TFID_SCOPE, TFID_BOTH,
    TFID_COUNT
};

#define TF_HISTORY 64

struct TfLayer
{
    uint32_t *src;          /* the layer as it is, 256 pixels per row */
    uint32_t *dst;          /* transformed; NULL until it has a change */
    struct FxXform hist[TF_HISTORY];
    int pos, top;           /* current entry, last entry */
    BOOL hidden;            /* left out of the picture, never changed */
    BOOL locked;            /* a shared layer: shown, never changed */
    BOOL shown;             /* dst holds its change (not out of memory) */
    /* A text layer (in the image you edit): its text, and the text
       with the change (drawn into dst), so that it stays text; NULL:
       pixels. nofont: its font cannot be opened (its pixels turn). */
    struct TextParams *text, *tout;
    BOOL nofont;
};

struct TfState
{
    struct FxPreview pv;    /* first: the hooks' h_Data */
    struct TfLayer *layer;  /* bottom first */
    int n, sel;
    int nvis, vis[MAXLAYERS];   /* the visible layers, the top one first */
    uint32_t *below, *above;    /* the visible layers under and over the
                               chosen one */
    struct FxXform cur;     /* the chosen layer's settings: the gadgets'
                               values and the centre and move */
    BOOL whole;             /* Whole icon: every own layer with `all` */
    struct TfLayer all;     /* the whole icon's settings and undo (no pixels) */
    uint32_t *flat;         /* the own layers as they are (hidden ones too),
                               together: Default for the whole icon */
};

/* The settings and undo the gadgets show: the chosen layer's, or the
   whole icon's. */
static struct TfLayer *TfHist(struct TfState *tf)
{
    return tf->whole ? &tf->all : &tf->layer[tf->sel];
}

static BOOL TfChanged(const struct FxXform *t)
{
    return FxXformChanges(t) != 0;
}

static inline uint32_t TfPixel(const struct TfLayer *l, int k)
{
    return l->shown ? l->dst[k] : l->src[k];
}

/* Puts the visible layers under and over the chosen one together, each
   with its change: again when another layer is chosen. */
static void TfStack(struct TfState *tf)
{
    int x, y, i;

    for (y = 0; y < tf->pv.h; y++)
        for (x = 0; x < tf->pv.w; x++)
        {
            int k = y * 256 + x;
            uint32_t b = 0, a = 0;

            for (i = 0; i < tf->n; i++)
                if (i != tf->sel && !tf->layer[i].hidden)
                {
                    if (i < tf->sel)
                        b = OverPixel(b, TfPixel(&tf->layer[i], k));
                    else
                        a = OverPixel(a, TfPixel(&tf->layer[i], k));
                }
            tf->below[k] = b;
            tf->above[k] = a;
        }
}

static void TfCompose(struct TfState *tf)
{
    int x, y, i;

    if (tf->whole)
    {
        for (y = 0; y < tf->pv.h; y++)
            for (x = 0; x < tf->pv.w; x++)
            {
                int k = y * 256 + x;
                uint32_t c = 0;

                for (i = 0; i < tf->n; i++)
                    if (!tf->layer[i].hidden)
                        c = OverPixel(c, TfPixel(&tf->layer[i], k));
                tf->pv.comp[k] = c;
            }
        return;
    }
    for (y = 0; y < tf->pv.h; y++)
        for (x = 0; x < tf->pv.w; x++)
        {
            int k = y * 256 + x;

            tf->pv.comp[k] = OverPixel(OverPixel(tf->below[k], TfPixel(&tf->layer[tf->sel], k)), tf->above[k]);
        }
}

static void TfFree(struct TfState *tf)
{
    int i;

    if (tf->layer != NULL)
        for (i = 0; i < tf->n; i++)
        {
            free(tf->layer[i].src);
            free(tf->layer[i].dst);
            free(tf->layer[i].text);
            free(tf->layer[i].tout);
        }
    free(tf->layer);
    free(tf->pv.comp);
    free(tf->below);
    free(tf->above);
    free(tf->flat);
    free(tf);
}

/* Works out a layer's change into its dst: FALSE when out of memory. */
static BOOL TfRun(struct TfState *tf, struct TfLayer *l, const struct FxXform *t)
{
    l->shown = FALSE;
    if (!TfChanged(t))
        return TRUE;
    if (l->dst == NULL && (l->dst = (uint32_t *)calloc(256 * 256, 4)) == NULL)
        return FALSE;
    /* The pixels beyond the icon's size (kept for a larger size again)
       stay as they are: only w x h is transformed. */
    memcpy(l->dst, l->src, 256 * 256 * 4);
    /* A text is drawn again with the change: sharp at any angle.
       Without its font it stays as it is (Use leaves it so). */
    if (l->text != NULL)
    {
        *l->tout = *l->text;
        TextXformFx(l->tout, t, tf->pv.w, tf->pv.h);
        int err = TextRender(l->tout, l->dst, 256, 256, 256);

        if (err == 0)
            return l->shown = TRUE;
        /* Out of memory only now: shown unchanged, tried again next
           time (Use says if it still fails). */
        if (err == 1)
            l->nofont = TRUE;
        memcpy(l->dst, l->src, 256 * 256 * 4);
        return l->shown = TRUE;
    }
    FxTransform(l->src, l->dst, tf->pv.w, tf->pv.h, 256, t);
    return l->shown = TRUE;
}

/* The chosen layer's settings: the centre and move, and the gadgets. */
static void TfGet(struct TfState *tf, Object **gad, struct FxXform *t)
{
    uint32 v;

    *t = tf->cur;
    IIntuition->GetAttr(SLIDER_Level, gad[TFID_SIZE], &v);
    t->size = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[TFID_ANGLE], &v);
    t->angle = (int32)v;
    IIntuition->GetAttr(GA_Selected, gad[TFID_FLIPX], &v);
    t->flipx = v != 0;
    IIntuition->GetAttr(GA_Selected, gad[TFID_FLIPY], &v);
    t->flipy = v != 0;
}

/* The marker where the centre is after the move: the point that stays. */
static void TfMarker(struct TfState *tf)
{
    tf->pv.markx2 = (tf->cur.cx2 == FX_MIDDLE ? tf->pv.w : tf->cur.cx2) + 2 * tf->cur.dx;
    tf->pv.marky2 = (tf->cur.cy2 == FX_MIDDLE ? tf->pv.h : tf->cur.cy2) + 2 * tf->cur.dy;
}

static void TfSet(struct TfState *tf, Object **gad, struct Window *win, const struct FxXform *t)
{
    tf->cur = *t;
    TfMarker(tf);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[TFID_SIZE], win, NULL, SLIDER_Level, t->size, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[TFID_ANGLE], win, NULL, SLIDER_Level, t->angle, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[TFID_FLIPX], win, NULL, GA_Selected, t->flipx, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[TFID_FLIPY], win, NULL, GA_Selected, t->flipy, TAG_DONE);
}

/* The chosen layer with the gadgets' values (unchanged when out of
   memory), or every visible own layer for the whole icon, and the
   picture. */
static void TfShow(struct TfState *tf, Object **gad, struct Window *win)
{
    struct FxXform t;
    int i;

    TfGet(tf, gad, &t);
    if (tf->whole)
    {
        for (i = 0; i < tf->n; i++)
            if (!tf->layer[i].hidden && !tf->layer[i].locked)
                TfRun(tf, &tf->layer[i], &t);
    }
    else
        TfRun(tf, &tf->layer[tf->sel], &t);
    TfCompose(tf);
    IIntuition->RefreshGList((struct Gadget *)gad[FXPV_ZOOMED], win, NULL, 1);
    IIntuition->RefreshGList((struct Gadget *)gad[FXPV_NATURAL], win, NULL, 1);
}

/* Remembers the gadgets' values as a new undo step. */
static void TfPush(struct TfState *tf, Object **gad)
{
    struct TfLayer *l = TfHist(tf);
    struct FxXform t;

    TfGet(tf, gad, &t);
    if (memcmp(&t, &l->hist[l->pos], sizeof(t)) == 0)
        return;
    if (l->pos == TF_HISTORY - 1)
    {
        memmove(&l->hist[0], &l->hist[1], (TF_HISTORY - 1) * sizeof(t));
        l->pos--;
    }
    l->hist[++l->pos] = t;
    l->top = l->pos;
}

static void TfUndoButtons(struct TfState *tf, Object **gad, struct Window *win)
{
    struct TfLayer *l = TfHist(tf);

    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[TFID_UNDO], win, NULL, GA_Disabled, l->pos == 0, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[TFID_REDO], win, NULL, GA_Disabled, l->pos == l->top, TAG_DONE);
}

/* An angle turned by `by` degrees, kept in -179 to 180. */
static int TfTurn(int angle, int by)
{
    angle += by;
    while (angle > FX_ANGLE_MAX)
        angle -= 360;
    while (angle <= -FX_ANGLE_MAX)
        angle += 360;
    return angle;
}

static Object *TfCheckBox(Object **gad, int id, const char *text)
{
    return gad[id] = CheckBoxObject,
        GA_ID, id,
        GA_RelVerify, TRUE,
        GA_Text, text,
        GA_Selected, FALSE,
    EndObject;
}

void CGUI :: Transform()
{
    struct Hook renderhook = {{NULL, NULL}, (HOOKFUNC)FxRenderFunc, NULL, NULL};
    struct Hook idcmphook = {{NULL, NULL}, (HOOKFUNC)FxIdcmpFunc, NULL, NULL};
    struct RenderInfo ri = {NULL, 256 * 4, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    struct TfState *tf;
    struct Window *mainwin, *win;
    Object *gad[TFID_COUNT], *tfwin;
    struct FxXform t;
    uint32 sigmask, result, use = FALSE;
    uint16 code;
    BOOL done = FALSE;
    int i;
    STRPTR layernames[MAXLAYERS + 1];
    static CONST_STRPTR scopes[] = {"Chosen layer", "Whole icon", NULL};
    static char noneshown[] = "(no layer shown)";
    BOOL both = FALSE, anylocked = FALSE;
    int chosen = 0, x2, y2;
    BOOL dragging = FALSE;      /* the marker is being moved */

    if (m_proj == NULL || m_proj->GetNumLayers() == 0)
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&mainwin);
    for (i = 0; i < m_proj->GetNumLayers() && m_proj->IsShared(i); i++)
        ;
    if (i == m_proj->GetNumLayers())
    {
        struct EasyStruct es =
        {
            sizeof(struct EasyStruct), 0, "32BitIconEd",
            "No layer can be transformed here: a shared\nlayer is changed in its own file.", "OK"
        };

        IIntuition->EasyRequest(mainwin, &es, 0);
        return;
    }
    if ((tf = (struct TfState *)calloc(1, sizeof(*tf))) == NULL)
        return;
    tf->n = m_proj->GetNumLayers();
    tf->sel = m_proj->GetCurLayer();
    tf->layer = (struct TfLayer *)calloc(tf->n, sizeof(struct TfLayer));
    tf->pv.comp = (uint32_t *)calloc(256 * 256, 4);
    tf->below = (uint32_t *)calloc(256 * 256, 4);
    tf->above = (uint32_t *)calloc(256 * 256, 4);
    tf->flat = (uint32_t *)calloc(256 * 256, 4);
    if (tf->layer == NULL || tf->pv.comp == NULL || tf->below == NULL || tf->above == NULL || tf->flat == NULL)
    {
        TfFree(tf);
        return;
    }
    for (i = 0; i < tf->n; i++)
        if ((tf->layer[i].src = (uint32_t *)calloc(256 * 256, 4)) == NULL)
        {
            TfFree(tf);
            return;
        }
    EndPolygon();
    if (m_alphamode)
        CopyAlphaToARGB();
    tf->pv.w = m_proj->GetWidth();
    tf->pv.h = m_proj->GetHeight();
    IGraphics->InitRastPort(&rp);
    for (i = 0; i < tf->n; i++)
    {
        struct TfLayer *l = &tf->layer[i];

        rp.BitMap = m_proj->LayerBitMap(i, m_state);
        ri.Memory = l->src;
        IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, 256, 256);
        l->hidden = m_proj->GetLayer(i)->hidden;
        l->locked = m_proj->IsShared(i);
        anylocked |= l->locked;
        if (m_proj->IsText(i, m_state))
        {
            l->text = (struct TextParams *)malloc(sizeof(struct TextParams));
            l->tout = (struct TextParams *)malloc(sizeof(struct TextParams));
            if (l->text == NULL || l->tout == NULL)
            {
                /* Out of memory: its pixels turn. */
                free(l->text);
                free(l->tout);
                l->text = l->tout = NULL;
            }
            else
                *l->text = *m_proj->GetLayer(i)->text[m_state];
        }
        FxXformReset(&l->hist[0]);
        if (!l->locked)
            for (int k = 0; k < 256 * 256; k++)
                tf->flat[k] = OverPixel(tf->flat[k], l->src[k]);
    }
    FxXformReset(&tf->all.hist[0]);
    /* The chooser: the visible layers, the top one first, starting at the
       current layer or the top visible one when that is hidden. */
    for (i = tf->n - 1; i >= 0; i--)
        if (!tf->layer[i].hidden && !tf->layer[i].locked)
        {
            if (i == tf->sel)
                chosen = tf->nvis;
            layernames[tf->nvis] = (STRPTR)m_proj->GetLayer(i)->name;
            tf->vis[tf->nvis++] = i;
        }
    layernames[tf->nvis] = NULL;
    if (tf->nvis == 0)
    {
        /* Only hidden own layers: the whole icon is all there is. */
        layernames[0] = noneshown;
        layernames[1] = NULL;
        tf->whole = TRUE;
        for (tf->sel = 0; tf->layer[tf->sel].locked; tf->sel++)
            ;
    }
    else if (tf->layer[tf->sel].hidden || tf->layer[tf->sel].locked)
        tf->sel = tf->vis[0];
    FxXformReset(&tf->cur);
    tf->pv.marker = TRUE;
    TfMarker(tf);
    TfStack(tf);
    TfCompose(tf);
    tf->pv.zoom = FX_VIEW / (tf->pv.w > tf->pv.h ? tf->pv.w : tf->pv.h);
    if (tf->pv.zoom < 1)
        tf->pv.zoom = 1;
    renderhook.h_Data = tf;
    idcmphook.h_Data = tf;
    memset(gad, 0, sizeof(gad));

    tfwin = WindowObject,
        WA_Title, "Transform",
        WA_ScreenTitle, "32BitIconEd",
        ScreenTag(), m_s,
        WA_CloseGadget, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar, TRUE,
        WA_Activate, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_IDCMPUPDATE | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_INACTIVEWINDOW,
        WA_ReportMouse, TRUE,
        WINDOW_IDCMPHook, &idcmphook,
        WINDOW_IDCMPHookBits, IDCMP_IDCMPUPDATE,
        WINDOW_RefWindow, mainwin,
        WINDOW_Position, WPOS_CENTERWINDOW,
        WINDOW_Layout, VGroupObject,
            LAYOUT_AddChild, FxPreviewGroup(gad, &renderhook, &tf->pv),
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, gad[TFID_SCOPE] = ChooserObject,
                        GA_ID, TFID_SCOPE,
                        GA_RelVerify, TRUE,
                        GA_Disabled, tf->nvis == 0,
                        CHOOSER_LabelArray, scopes,
                        CHOOSER_Selected, tf->whole ? 1 : 0,
                    EndObject,
                    LAYOUT_AddChild, gad[TFID_BOTH] = CheckBoxObject,
                        GA_ID, TFID_BOTH,
                        GA_RelVerify, TRUE,
                        GA_Text, "_Both images",
                        GA_Selected, FALSE,
                        GA_Disabled, !tf->whole || m_proj->IsImage(),
                    EndObject,
                    CHILD_WeightedWidth, 0,
                EndObject,
                CHILD_Label, LabelObject, LABEL_Text, "Apply to", LabelEnd,
                LAYOUT_AddChild, gad[TFID_LAYER] = ChooserObject,
                    GA_ID, TFID_LAYER,
                    GA_RelVerify, TRUE,
                    GA_Disabled, tf->nvis < 2 || tf->whole,
                    GA_Underscore, 0,       /* a "_" in the name is just that */
                    CHOOSER_LabelArray, layernames,
                    CHOOSER_Selected, chosen,
                EndObject,
                CHILD_Label, LabelObject, LABEL_Text, "Layer", LabelEnd,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxSlider(gad, TFID_SIZE, FX_SIZE_MIN, FX_SIZE_MAX, 100),
                    LAYOUT_AddChild, FxButton(gad, TFID_SIZEDEF, "_Default"),
                    CHILD_WeightedWidth, 0,
                EndObject,
                CHILD_Label, LabelObject, LABEL_Text, "Size", LabelEnd,
                LAYOUT_AddChild, VGroupObject,
                    LAYOUT_AddChild, FxSlider(gad, TFID_ANGLE, -FX_ANGLE_MAX + 1, FX_ANGLE_MAX, 0),
                    LAYOUT_AddChild, HGroupObject,
                        LAYOUT_EvenSize, TRUE,
                        LAYOUT_AddChild, FxImageButton(gad, TFID_LEFT, ToolbarImage(6), "_Left", "l"),
                        LAYOUT_AddChild, FxImageButton(gad, TFID_RIGHT, ToolbarImage(7), "R_ight", "i"),
                        LAYOUT_AddChild, FxImageButton(gad, TFID_HALF, ToolbarImage(8), "_Half turn", "h"),
                    EndObject,
                EndObject,
                CHILD_Label, LabelObject, LABEL_Text, "Rotate", LabelEnd,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, TfCheckBox(gad, TFID_FLIPX, "Hori_zontally"),
                    LAYOUT_AddChild, TfCheckBox(gad, TFID_FLIPY, "_Vertically"),
                EndObject,
                CHILD_Label, LabelObject, LABEL_Text, "Flip", LabelEnd,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxImageButton(gad, TFID_UP, ToolbarImage(2), "Up", NULL),
                    CHILD_WeightedWidth, 0,
                    LAYOUT_AddChild, FxImageButton(gad, TFID_DOWN, ToolbarImage(3), "Down", NULL),
                    CHILD_WeightedWidth, 0,
                    LAYOUT_AddChild, FxImageButton(gad, TFID_MOVELEFT, ToolbarImage(4), "Left", NULL),
                    CHILD_WeightedWidth, 0,
                    LAYOUT_AddChild, FxImageButton(gad, TFID_MOVERIGHT, ToolbarImage(5), "Right", NULL),
                    CHILD_WeightedWidth, 0,
                    LAYOUT_AddChild, SpaceObject, EndObject,
                    LAYOUT_AddChild, FxImageButton(gad, TFID_CENTRE, ToolbarImage(9), "Cen_tre", "t"),
                    CHILD_WeightedWidth, 0,
                EndObject,
                CHILD_Label, LabelObject, LABEL_Text, "Move", LabelEnd,
            EndObject,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, FxImageButton(gad, TFID_UNDO, ToolbarImage(0), "_Undo", "u"),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, FxImageButton(gad, TFID_REDO, ToolbarImage(1), "Red_o", "o"),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
                LAYOUT_AddChild, FxButton(gad, TFID_RESET, "_Reset"),
            EndObject,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_EvenSize, TRUE,
                LAYOUT_AddChild, FxButton(gad, TFID_USE, "U_se"),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
                LAYOUT_AddChild, FxButton(gad, TFID_CANCEL, "_Cancel"),
                CHILD_WeightedWidth, 0,
            EndObject,
            CHILD_WeightedHeight, 0,
        EndObject,
    EndObject;

    if (tfwin != NULL && (win = (struct Window *)IIntuition->IDoMethod(tfwin, WM_OPEN)) != NULL)
    {
        Block(TRUE);
        TfUndoButtons(tf, gad, win);
        IIntuition->GetAttr(WINDOW_SigMask, tfwin, &sigmask);
        while (!done)
        {
            IExec->Wait(sigmask | m_sigmask);
            DrainBlocked(tfwin);
            while ((result = IIntuition->IDoMethod(tfwin, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG)
            {
                struct TfLayer *l = TfHist(tf);

                switch (result & WMHI_CLASSMASK)
                {
                case WMHI_CLOSEWINDOW:
                    done = TRUE;
                    break;
                case WMHI_INACTIVE:
                    /* The button may be let go elsewhere: the drag ends. */
                    if (dragging)
                    {
                        dragging = FALSE;
                        TfPush(tf, gad);
                        TfUndoButtons(tf, gad, win);
                    }
                    break;
                case WMHI_MOUSEBUTTONS:
                case WMHI_MOUSEMOVE:
                    /* The marker follows the mouse while the button is
                       held on the zoomed preview; letting go is one undo
                       step. */
                    if ((result & WMHI_CLASSMASK) == WMHI_MOUSEBUTTONS)
                    {
                        if (code == SELECTDOWN)
                            dragging = FxPreviewPoint(gad[FXPV_ZOOMED], &tf->pv, win->MouseX, win->MouseY, &x2, &y2);
                        else if (code == SELECTUP && dragging)
                        {
                            dragging = FALSE;
                            TfPush(tf, gad);
                            TfUndoButtons(tf, gad, win);
                            break;
                        }
                    }
                    if (dragging && FxPreviewPoint(gad[FXPV_ZOOMED], &tf->pv, win->MouseX, win->MouseY, &x2, &y2))
                    {
                        /* The centre is where the marker is before the move. */
                        int cx2 = x2 - 2 * tf->cur.dx, cy2 = y2 - 2 * tf->cur.dy;

                        if (cx2 == tf->pv.w) cx2 = FX_MIDDLE;
                        if (cy2 == tf->pv.h) cy2 = FX_MIDDLE;
                        if (cx2 != tf->cur.cx2 || cy2 != tf->cur.cy2)
                        {
                            tf->cur.cx2 = cx2;
                            tf->cur.cy2 = cy2;
                            TfMarker(tf);
                            tf->pv.dirty = TRUE;
                        }
                    }
                    break;
                case WMHI_GADGETUP:
                    switch (result & WMHI_GADGETMASK)
                    {
                    case TFID_SIZE:
                    case TFID_ANGLE:
                    case TFID_FLIPX:
                    case TFID_FLIPY:
                        tf->pv.dirty = TRUE;
                        TfPush(tf, gad);
                        break;
                    case TFID_SIZEDEF:
                        /* Small enough for the glow to fit, around the
                           outline of the layer (or the widest of the
                           icon's own layers) when it has one; a little
                           smaller when it fits already. */
                        {
                            int room = 0, k;

                            for (k = 0; k < tf->n; k++)
                                if (tf->whole ? !m_proj->IsShared(k) : k == tf->sel)
                                {
                                    const struct LayerFx *lf = m_proj->GetLayerFx(k, m_state);

                                    if ((lf->on & LFX_OUTLINE) && lf->p.outline > room)
                                        room = lf->p.outline;
                                }
                            TfGet(tf, gad, &t);
                            t.size = FxDefaultSize(tf->whole ? tf->flat : l->src, tf->pv.w, tf->pv.h, 256,
                                fx_default_glow + room);
                        }
                        if (t.size == 100)
                            t.size = 90;
                        TfSet(tf, gad, win, &t);
                        tf->pv.dirty = TRUE;
                        TfPush(tf, gad);
                        break;
                    case TFID_LEFT:
                    case TFID_RIGHT:
                    case TFID_HALF:
                        {
                            uint32 id = result & WMHI_GADGETMASK;

                            TfGet(tf, gad, &t);
                            t.angle = TfTurn(t.angle, id == TFID_LEFT ? -90 : (id == TFID_RIGHT ? 90 : 180));
                            TfSet(tf, gad, win, &t);
                            tf->pv.dirty = TRUE;
                            TfPush(tf, gad);
                        }
                        break;
                    case TFID_UP:
                    case TFID_DOWN:
                    case TFID_MOVELEFT:
                    case TFID_MOVERIGHT:
                        {
                            /* One pixel; what leaves the icon is lost on Use. */
                            uint32 id = result & WMHI_GADGETMASK;

                            TfGet(tf, gad, &t);
                            if (id == TFID_UP) t.dy--;
                            else if (id == TFID_DOWN) t.dy++;
                            else if (id == TFID_MOVELEFT) t.dx--;
                            else t.dx++;
                            if (t.dx >= -tf->pv.w && t.dx <= tf->pv.w && t.dy >= -tf->pv.h && t.dy <= tf->pv.h)
                            {
                                TfSet(tf, gad, win, &t);
                                tf->pv.dirty = TRUE;
                                TfPush(tf, gad);
                            }
                        }
                        break;
                    case TFID_CENTRE:
                        /* The centre back in the middle of the icon. */
                        TfGet(tf, gad, &t);
                        t.cx2 = FX_MIDDLE;
                        t.cy2 = FX_MIDDLE;
                        TfSet(tf, gad, win, &t);
                        tf->pv.dirty = TRUE;
                        TfPush(tf, gad);
                        break;
                    case TFID_UNDO:
                        if (l->pos > 0)
                        {
                            TfSet(tf, gad, win, &l->hist[--l->pos]);
                            tf->pv.dirty = TRUE;
                        }
                        break;
                    case TFID_REDO:
                        if (l->pos < l->top)
                        {
                            TfSet(tf, gad, win, &l->hist[++l->pos]);
                            tf->pv.dirty = TRUE;
                        }
                        break;
                    case TFID_LAYER:
                        {
                            uint32 k = 0;

                            IIntuition->GetAttr(CHOOSER_Selected, gad[TFID_LAYER], &k);
                            if ((int)k >= 0 && (int)k < tf->nvis && tf->vis[k] != tf->sel)
                            {
                                /* The layer left: its gadgets into its
                                   history, its change in its dst. */
                                TfPush(tf, gad);
                                TfGet(tf, gad, &l->hist[l->pos]);
                                TfRun(tf, l, &l->hist[l->pos]);
                                tf->sel = tf->vis[k];
                                TfStack(tf);
                                l = &tf->layer[tf->sel];
                                TfSet(tf, gad, win, &l->hist[l->pos]);
                                tf->pv.dirty = TRUE;
                            }
                        }
                        break;
                    case TFID_SCOPE:
                        {
                            uint32 k = 0;

                            IIntuition->GetAttr(CHOOSER_Selected, gad[TFID_SCOPE], &k);
                            if ((k == 1) != (tf->whole != FALSE))
                            {
                                /* The settings left keep their place; each
                                   way has its own. Back to one layer: the
                                   layers as their own settings have them. */
                                TfPush(tf, gad);
                                TfGet(tf, gad, &l->hist[l->pos]);
                                tf->whole = k == 1;
                                if (!tf->whole)
                                {
                                    for (i = 0; i < tf->n; i++)
                                        if (!tf->layer[i].hidden && !tf->layer[i].locked)
                                            TfRun(tf, &tf->layer[i], &tf->layer[i].hist[tf->layer[i].pos]);
                                    TfStack(tf);
                                }
                                l = TfHist(tf);
                                TfSet(tf, gad, win, &l->hist[l->pos]);
                                IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[TFID_LAYER], win, NULL, GA_Disabled, tf->nvis < 2 || tf->whole, TAG_DONE);
                                IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[TFID_BOTH], win, NULL, GA_Disabled, !tf->whole || m_proj->IsImage(), TAG_DONE);
                                tf->pv.dirty = TRUE;
                            }
                        }
                        break;
                    case TFID_RESET:
                        FxXformReset(&t);
                        TfSet(tf, gad, win, &t);
                        tf->pv.dirty = TRUE;
                        TfPush(tf, gad);
                        break;
                    case TFID_USE:
                        {
                            BOOL any = FALSE;

                            TfGet(tf, gad, &l->hist[l->pos]);
                            if (tf->whole)
                                any = TfChanged(&tf->all.hist[tf->all.pos]);
                            else
                                for (i = 0; i < tf->n; i++)
                                    if (!tf->layer[i].hidden && !tf->layer[i].locked && TfChanged(&tf->layer[i].hist[tf->layer[i].pos]))
                                        any = TRUE;
                            if (any)
                            {
                                struct EasyStruct es =
                                {
                                    sizeof(struct EasyStruct), 0, "32BitIconEd",
                                    "Are you sure? This replaces the pixels of\n"
                                    "the layers; pixels moved outside the icon\n"
                                    "are lost. Undo takes each layer back.", "Transform|Cancel"
                                };
                                struct EasyStruct eswhole =
                                {
                                    sizeof(struct EasyStruct), 0, "32BitIconEd",
                                    "Are you sure? This replaces the pixels of\n"
                                    "every layer of the %s, hidden ones too%s.\n"
                                    "Pixels moved outside it are lost; Undo\n"
                                    "takes each layer back.%s", "Transform|Cancel"
                                };
                                uint32 v = 0;

                                IIntuition->GetAttr(GA_Selected, gad[TFID_BOTH], &v);
                                both = tf->whole && v != 0 && !m_proj->IsImage();
                                if (tf->whole ? IIntuition->EasyRequest(win, &eswhole, 0,
                                        m_proj->IsImage() ? "picture" : "icon",
                                        m_proj->IsImage() ? "" : both ? ",\nin both images" :
                                        (m_state ? ",\nin the selected image" : ",\nin the normal image"),
                                        anylocked ? "\nShared layers are left as they are." : "") == 0 :
                                    IIntuition->EasyRequest(win, &es, 0) == 0)
                                    break;
                            }
                            use = any;
                            done = TRUE;
                        }
                        break;
                    case TFID_CANCEL:
                        done = TRUE;
                        break;
                    }
                    TfUndoButtons(tf, gad, win);
                    break;
                }
            }
            if (tf->pv.dirty && !done)
            {
                tf->pv.dirty = FALSE;
                TfShow(tf, gad, win);
            }
        }
        if (use)
        {
            /* Every changed layer worked out; out of memory: leave all alone. */
            for (i = 0; i < tf->n && use; i++)
                if (!tf->layer[i].locked && (tf->whole || !tf->layer[i].hidden) &&
                    !TfRun(tf, &tf->layer[i], tf->whole ? &tf->all.hist[tf->all.pos] : &tf->layer[i].hist[tf->layer[i].pos]))
                    use = FALSE;
        }
        Block(FALSE);
        IExec->Signal(IExec->FindTask(NULL), 1L << m_port->mp_SigBit);
    }
    if (tfwin != NULL)
        IIntuition->DisposeObject(tfwin);
    if (use)
    {
        /* Each changed layer in turn, as its own undo step; then the layer
           that was current before. */
        int cur = m_proj->GetCurLayer();
        BOOL ok = TRUE, otherfailed = FALSE, nofont = FALSE;

        for (i = 0; i < tf->n && ok; i++)
            if (!tf->layer[i].locked && (tf->whole || (!tf->layer[i].hidden && TfChanged(&tf->layer[i].hist[tf->layer[i].pos]))))
            {
                SelectLayer(i);
                /* A text layer keeps being text: its text changes. */
                if (tf->layer[i].text != NULL && !tf->layer[i].nofont)
                {
                    if (tf->layer[i].shown)
                    {
                        int err = StoreText(m_state, tf->layer[i].tout);

                        ok = err != 2;
                        nofont |= err == 1;
                    }
                }
                else if (tf->layer[i].text != NULL)
                    nofont = TRUE;
                else
                    ok = ApplyImage((const uint32 *)tf->layer[i].dst);
            }
        if (ok && both)
        {
            /* The other image the same way, each layer as its own undo
               step there, written as Merge down does. */
            int other = m_state ^ 1, oldstate = m_state, oldalpha;

            IGraphics->InitRastPort(&rp);
            for (i = 0; i < tf->n && ok; i++)
                if (!tf->layer[i].locked && m_proj->IsText(i, other))
                {
                    struct TextParams t2 = *m_proj->GetLayer(i)->text[other];
                    int err;

                    TextXformFx(&t2, &tf->all.hist[tf->all.pos], tf->pv.w, tf->pv.h);
                    SelectLayer(i);
                    err = StoreText(other, &t2);
                    if (err == 2)
                    {
                        ok = FALSE;
                        otherfailed = TRUE;
                    }
                    nofont |= err == 1;
                }
                else if (!tf->layer[i].locked)
                {
                    rp.BitMap = m_proj->LayerBitMap(i, other);
                    ri.Memory = tf->layer[i].src;
                    IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, 256, 256);
                    memcpy(tf->layer[i].dst, tf->layer[i].src, 256 * 256 * 4);
                    FxTransform(tf->layer[i].src, tf->layer[i].dst, tf->pv.w, tf->pv.h, 256, &tf->all.hist[tf->all.pos]);
                    SelectLayer(i);
                    oldalpha = m_alphamode;
                    m_alphamode = 0;
                    m_state = other;
                    if (StoreRegion((const uint32 *)tf->layer[i].dst, 256, 0, 0, 256, 256))
                        WriteRegion((const uint32 *)tf->layer[i].dst, 256, 0, 0, 256, 256);
                    else
                    {
                        ok = FALSE;
                        otherfailed = TRUE;
                    }
                    m_state = oldstate;
                    m_alphamode = oldalpha;
                    if (m_alphamode)
                        CopyARGBToAlpha();
                }
        }
        SelectLayer(cur);
        LayersChanged();
        if (!ok)
        {
            struct EasyStruct es =
            {
                sizeof(struct EasyStruct), 0, "32BitIconEd",
                "Not enough memory: layer \"%s\" and the layers\nabove it were not transformed%s.", "OK"
            };

            IIntuition->EasyRequest(mainwin, &es, 0, m_proj->GetLayer(i - 1)->name,
                otherfailed ? " in the other image" : both ? ",\nand the other image not at all" : "");
        }
        else if (nofont)
            Ask(mainwin, "A text layer's font cannot be opened: that text\n"
                "was left as it was (its font can be chosen again\n"
                "in the Text window).", "OK", NULL);
    }
    TfFree(tf);
}
