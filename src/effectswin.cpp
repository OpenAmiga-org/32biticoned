/* The Effects window: brightness, glow, size and shadow of the current image,
   shown live, with its own undo/redo. Modal to the main window. */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdlib.h>
#include <string.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <graphics/blitattr.h>
#include <intuition/icclass.h>
#include <libraries/gadtools.h>
#include <libraries/Picasso96.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/Picasso96API.h>
#include "gui.h"
#include "project.h"
#include "effects.h"

enum
{
    FXID_ZOOMED = 1, FXID_NATURAL, FXID_BRIGHT, FXID_BRIGHTDEF, FXID_GLOW, FXID_GLOWDEF, FXID_SIZE, FXID_SIZEDEF,
    FXID_SHADOWX, FXID_SHADOWY, FXID_SHADOWSOFT, FXID_SHADOWCOLOUR, FXID_SHADOWDEF,
    FXID_UNDO, FXID_REDO, FXID_RESET, FXID_USE, FXID_CANCEL, FXID_COUNT
};

#define FX_HISTORY 64
#define FX_VIEW 320     /* largest size of the zoomed view */
#define CHECK 8         /* checkerboard square */

struct FxState
{
    uint32_t *src, *dst;    /* 256 pixels per row */
    uint32_t *below, *above;    /* the other layers, or NULL with one layer */
    int w, h, zoom;
    struct FxParams hist[FX_HISTORY];
    int pos, top;           /* current entry, last entry */
    uint32_t shadowcolor;   /* the current colour when the window opened */
    BOOL dirty;
};

/* Draws dst over a grey checkerboard, `zoom` times enlarged. */
static ULONG fxrenderfunc(struct Hook *hook, APTR space, struct gpRender *gpr)
{
    struct FxState *fx = (struct FxState *)hook->h_Data;
    struct IBox *box;
    int zoom, w, h, ox, oy, x, y;
    uint32 *buf;

    IIntuition->GetAttr(SPACE_AreaBox, (Object *)space, (uint32 *)&box);
    zoom = (((struct Gadget *)space)->GadgetID == FXID_ZOOMED) ? fx->zoom : 1;
    w = fx->w * zoom;
    h = fx->h * zoom;
    if (w > box->Width) w = box->Width;
    if (h > box->Height) h = box->Height;
    ox = (box->Width - w) / 2;
    oy = (box->Height - h) / 2;
    IGraphics->SetAPen(gpr->gpr_RPort, 0);
    IGraphics->RectFill(gpr->gpr_RPort, box->Left, box->Top, box->Left + box->Width - 1, box->Top + box->Height - 1);
    if (w <= 0 || h <= 0 || (buf = (uint32 *)malloc(w * h * 4)) == NULL)
        return 0;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            int i = (y / zoom) * 256 + x / zoom;
            uint32_t c = fx->dst[i];
            if (fx->below != NULL)
                c = OverPixel(OverPixel(fx->below[i], c), fx->above[i]);
            uint32 bg = (((x / CHECK) ^ (y / CHECK)) & 1) ? 0x99 : 0xCC;
            uint32 a = c >> 24;
            uint32 r = (((c >> 16) & 0xFF) * a + bg * (255 - a)) / 255;
            uint32 g = (((c >> 8) & 0xFF) * a + bg * (255 - a)) / 255;
            uint32 b = ((c & 0xFF) * a + bg * (255 - a)) / 255;
            buf[y * w + x] = 0xFF000000 | r << 16 | g << 8 | b;
        }
    IGraphics->BltBitMapTags(
        BLITA_Source, buf,
        BLITA_SrcType, BLITT_ARGB32,
        BLITA_SrcBytesPerRow, w * 4,
        BLITA_Dest, gpr->gpr_RPort,
        BLITA_DestType, BLITT_RASTPORT,
        BLITA_DestX, box->Left + ox,
        BLITA_DestY, box->Top + oy,
        BLITA_Width, w,
        BLITA_Height, h,
    TAG_DONE);
    free(buf);
    return 0;
}

/* A slider is being dragged: show it at once. */
static ULONG fxidcmpfunc(struct Hook *hook, APTR window, struct IntuiMessage *msg)
{
    if (msg->Class == IDCMP_IDCMPUPDATE)
        ((struct FxState *)hook->h_Data)->dirty = TRUE;
    return 0;
}

static Object *FxSlider(Object **gad, int id, int min, int max, int level)
{
    return gad[id] = SliderObject,
        GA_ID, id,
        GA_RelVerify, TRUE,
        ICA_TARGET, ICTARGET_IDCMP,
        SLIDER_Min, min,
        SLIDER_Max, max,
        SLIDER_Level, level,
        SLIDER_Orientation, SORIENT_HORIZ,
        SLIDER_LevelFormat, "%ld",
        SLIDER_LevelPlace, PLACETEXT_RIGHT,
        SLIDER_LevelMaxLen, 4,
    EndObject;
}

/* The softness levels (tenths) as text, 0.0 to 4.0. */
static char softtxt[FX_SOFT_MAX + 1][4];

/* Shows a softness level: the slider formats the returned string with
   "%s". It can run on the input.device task, so it only reads the table. */
static ULONG softlevelfunc(struct Hook *hook, APTR slider, struct TagItem *tags)
{
    int32 v = (int32)IUtility->GetTagData(SLIDER_Level, 0, tags);

    if (v < 0) v = 0;
    if (v > FX_SOFT_MAX) v = FX_SOFT_MAX;
    return (ULONG)softtxt[v];
}

static struct Hook softlevelhook = {{NULL, NULL}, (HOOKFUNC)softlevelfunc, NULL, NULL};

static Object *FxSoftSlider(Object **gad, int id, int max)
{
    int i;

    for (i = 0; i <= FX_SOFT_MAX; i++)
    {
        softtxt[i][0] = '0' + i / 10;
        softtxt[i][1] = '.';
        softtxt[i][2] = '0' + i % 10;
        softtxt[i][3] = '\0';
    }
    return gad[id] = SliderObject,
        GA_ID, id,
        GA_RelVerify, TRUE,
        ICA_TARGET, ICTARGET_IDCMP,
        SLIDER_Min, 0,
        SLIDER_Max, max,
        SLIDER_Level, 0,
        SLIDER_Orientation, SORIENT_HORIZ,
        SLIDER_LevelFormat, "%s",
        SLIDER_LevelHook, &softlevelhook,
        SLIDER_LevelPlace, PLACETEXT_RIGHT,
        SLIDER_LevelMaxLen, 4,
    EndObject;
}

/* A button filled with the pen of the current colour. */
static Object *FxColourButton(Object **gad, int id, LONG pen)
{
    return gad[id] = ButtonObject,
        GA_ID, id,
        GA_RelVerify, TRUE,
        GA_Text, "",
        BUTTON_BackgroundPen, pen,
        BUTTON_FillPen, pen,
    EndObject;
}

static Object *FxButton(Object **gad, int id, const char *text)
{
    return gad[id] = ButtonObject,
        GA_ID, id,
        GA_RelVerify, TRUE,
        GA_Text, text,
    EndObject;
}

/* An image button with the text's underlined key as its shortcut; the
   text itself when there is no image. */
static Object *FxImageButton(Object **gad, int id, Object *image, const char *text, const char *key)
{
    if (image == NULL)
        return FxButton(gad, id, text);
    return gad[id] = ButtonObject,
        GA_ID, id,
        GA_RelVerify, TRUE,
        GA_Image, image,
        GA_ActivateKey, key,
    EndObject;
}

static void FxGet(struct FxState *fx, Object **gad, struct FxParams *p)
{
    uint32 v;

    IIntuition->GetAttr(SLIDER_Level, gad[FXID_BRIGHT], &v);
    p->brightness = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_GLOW], &v);
    p->glow = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_SIZE], &v);
    p->size = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_SHADOWX], &v);
    p->shadowx = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_SHADOWY], &v);
    p->shadowy = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_SHADOWSOFT], &v);
    p->shadowsoft = (int32)v;
    p->shadowcolor = fx->shadowcolor;
}

static void FxSet(Object **gad, struct Window *win, const struct FxParams *p)
{
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_BRIGHT], win, NULL, SLIDER_Level, p->brightness, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_GLOW], win, NULL, SLIDER_Level, p->glow, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SIZE], win, NULL, SLIDER_Level, p->size, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SHADOWX], win, NULL, SLIDER_Level, p->shadowx, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SHADOWY], win, NULL, SLIDER_Level, p->shadowy, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SHADOWSOFT], win, NULL, SLIDER_Level, p->shadowsoft, TAG_DONE);
}

static void FxShow(struct FxState *fx, Object **gad, struct Window *win)
{
    struct FxParams p;

    FxGet(fx, gad, &p);
    FxApply(fx->src, fx->dst, fx->w, fx->h, 256, &p);
    IIntuition->RefreshGList((struct Gadget *)gad[FXID_ZOOMED], win, NULL, 1);
    IIntuition->RefreshGList((struct Gadget *)gad[FXID_NATURAL], win, NULL, 1);
}

/* Remembers the sliders' values as a new undo step. */
static void FxPush(struct FxState *fx, Object **gad, struct Window *win)
{
    struct FxParams p;

    FxGet(fx, gad, &p);
    if (memcmp(&p, &fx->hist[fx->pos], sizeof(p)) == 0)
        return;
    if (fx->pos == FX_HISTORY - 1)
    {
        memmove(&fx->hist[0], &fx->hist[1], (FX_HISTORY - 1) * sizeof(p));
        fx->pos--;
    }
    fx->hist[++fx->pos] = p;
    fx->top = fx->pos;
}

static void FxUndoButtons(struct FxState *fx, Object **gad, struct Window *win)
{
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_UNDO], win, NULL, GA_Disabled, fx->pos == 0, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_REDO], win, NULL, GA_Disabled, fx->pos == fx->top, TAG_DONE);
}

void CGUI :: Effects()
{
    struct Hook renderhook = {{NULL, NULL}, (HOOKFUNC)fxrenderfunc, NULL, NULL};
    struct Hook fxidcmphook = {{NULL, NULL}, (HOOKFUNC)fxidcmpfunc, NULL, NULL};
    struct RenderInfo ri = {NULL, 256 * 4, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    struct FxState *fx;
    struct Window *mainwin, *win;
    Object *gad[FXID_COUNT], *fxwin;
    struct FxParams p;
    uint32 sigmask, result, use = FALSE;
    uint16 code;
    BOOL done = FALSE;
    int vw, vh;

    if (m_proj == NULL || (fx = (struct FxState *)calloc(1, sizeof(*fx))) == NULL)
        return;
    fx->src = (uint32_t *)calloc(256 * 256, 4);
    fx->dst = (uint32_t *)calloc(256 * 256, 4);
    if (fx->src == NULL || fx->dst == NULL)
    {
        free(fx->src); free(fx->dst); free(fx);
        return;
    }
    EndPolygon();
    if (m_alphamode)
        CopyAlphaToARGB();
    fx->w = m_proj->GetWidth();
    fx->h = m_proj->GetHeight();
    IGraphics->InitRastPort(&rp);
    rp.BitMap = m_proj->GetBitMap(m_state);
    ri.Memory = fx->src;
    IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, 256, 256);
    memcpy(fx->dst, fx->src, 256 * 256 * 4);
    fx->below = fx->above = NULL;
    if (m_proj->GetNumLayers() > 1)
    {
        /* The preview shows the image with the other layers. */
        fx->below = (uint32_t *)calloc(256 * 256, 4);
        fx->above = (uint32_t *)calloc(256 * 256, 4);
        if (fx->below != NULL && fx->above != NULL)
        {
            m_proj->Compose(m_state, 0, m_proj->GetCurLayer(), 0, 0, fx->w - 1, fx->h - 1, (uint32 *)fx->below);
            m_proj->Compose(m_state, m_proj->GetCurLayer() + 1, m_proj->GetNumLayers(), 0, 0, fx->w - 1, fx->h - 1, (uint32 *)fx->above);
        }
        else
        {
            free(fx->below);
            free(fx->above);
            fx->below = fx->above = NULL;
        }
    }
    FxReset(&fx->hist[0]);
    fx->shadowcolor = (uint32_t)(m_red & 0xFF) << 16 | (uint32_t)(m_green & 0xFF) << 8 | (uint32_t)(m_blue & 0xFF);
    fx->hist[0].shadowcolor = fx->shadowcolor;
    fx->zoom = FX_VIEW / (fx->w > fx->h ? fx->w : fx->h);
    if (fx->zoom < 1)
        fx->zoom = 1;
    vw = fx->w * fx->zoom;
    vh = fx->h * fx->zoom;
    renderhook.h_Data = fx;
    fxidcmphook.h_Data = fx;
    memset(gad, 0, sizeof(gad));

    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&mainwin);
    fxwin = WindowObject,
        WA_Title, "Effects",
        WA_ScreenTitle, "32BitIconEd",
        WA_CustomScreen, m_s,
        WA_CloseGadget, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar, TRUE,
        WA_Activate, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_IDCMPUPDATE,
        WINDOW_IDCMPHook, &fxidcmphook,
        WINDOW_IDCMPHookBits, IDCMP_IDCMPUPDATE,
        WINDOW_RefWindow, mainwin,
        WINDOW_Position, WPOS_CENTERWINDOW,
        WINDOW_Layout, VGroupObject,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, gad[FXID_ZOOMED] = SpaceObject,
                    GA_ID, FXID_ZOOMED,
                    SPACE_MinWidth, vw,
                    SPACE_MinHeight, vh,
                    SPACE_RenderHook, &renderhook,
                    SPACE_BevelStyle, BVS_BOX,
                    SPACE_DomainBevel, TRUE,
                EndObject,
                CHILD_WeightedWidth, 0,
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, VGroupObject,
                    LAYOUT_AddChild, gad[FXID_NATURAL] = SpaceObject,
                        GA_ID, FXID_NATURAL,
                        SPACE_MinWidth, fx->w + 16,
                        SPACE_MinHeight, fx->h + 16,
                        SPACE_RenderHook, &renderhook,
                        SPACE_BevelStyle, BVS_BOX,
                        SPACE_DomainBevel, TRUE,
                    EndObject,
                    CHILD_WeightedWidth, 0,
                    CHILD_WeightedHeight, 0,
                    LAYOUT_AddChild, SpaceObject, EndObject,
                EndObject,
                CHILD_WeightedWidth, 0,
            EndObject,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxSlider(gad, FXID_BRIGHT, FX_BRIGHT_MIN, FX_BRIGHT_MAX, 0),
                    LAYOUT_AddChild, FxButton(gad, FXID_BRIGHTDEF, "Defau_lt"),
                    CHILD_WeightedWidth, 0,
                EndObject,
                CHILD_Label, LabelObject, LABEL_Text, "Brightness", LabelEnd,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxSlider(gad, FXID_GLOW, 0, FX_GLOW_MAX, 0),
                    LAYOUT_AddChild, FxButton(gad, FXID_GLOWDEF, "_Default"),
                    CHILD_WeightedWidth, 0,
                EndObject,
                CHILD_Label, LabelObject, LABEL_Text, "Glow", LabelEnd,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxSlider(gad, FXID_SIZE, FX_SIZE_MIN, FX_SIZE_MAX, 100),
                    LAYOUT_AddChild, FxButton(gad, FXID_SIZEDEF, "D_efault"),
                    CHILD_WeightedWidth, 0,
                EndObject,
                CHILD_Label, LabelObject, LABEL_Text, "Size", LabelEnd,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, VGroupObject,
                        LAYOUT_AddChild, FxSlider(gad, FXID_SHADOWX, -FX_SHADOW_MAX, FX_SHADOW_MAX, 0),
                        CHILD_Label, LabelObject, LABEL_Text, "Horizontal", LabelEnd,
                        LAYOUT_AddChild, FxSlider(gad, FXID_SHADOWY, -FX_SHADOW_MAX, FX_SHADOW_MAX, 0),
                        CHILD_Label, LabelObject, LABEL_Text, "Vertical", LabelEnd,
                        LAYOUT_AddChild, FxSoftSlider(gad, FXID_SHADOWSOFT, FX_SOFT_MAX),
                        CHILD_Label, LabelObject, LABEL_Text, "Softness", LabelEnd,
                        LAYOUT_AddChild, FxColourButton(gad, FXID_SHADOWCOLOUR, m_pens[m_activepen]),
                        CHILD_Label, LabelObject, LABEL_Text, "Colour", LabelEnd,
                    EndObject,
                    LAYOUT_AddChild, FxButton(gad, FXID_SHADOWDEF, "Def_ault"),
                    CHILD_WeightedWidth, 0,
                    CHILD_WeightedHeight, 0,
                EndObject,
                CHILD_Label, LabelObject, LABEL_Text, "Shadow", LabelEnd,
            EndObject,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, FxImageButton(gad, FXID_UNDO, ToolbarImage(0), "_Undo", "u"),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, FxImageButton(gad, FXID_REDO, ToolbarImage(1), "Red_o", "o"),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
                LAYOUT_AddChild, FxButton(gad, FXID_RESET, "_Reset"),
            EndObject,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_EvenSize, TRUE,
                LAYOUT_AddChild, FxButton(gad, FXID_USE, "U_se"),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
                LAYOUT_AddChild, FxButton(gad, FXID_CANCEL, "_Cancel"),
                CHILD_WeightedWidth, 0,
            EndObject,
            CHILD_WeightedHeight, 0,
        EndObject,
    EndObject;

    if (fxwin != NULL && (win = (struct Window *)IIntuition->IDoMethod(fxwin, WM_OPEN)) != NULL)
    {
        /* The main window takes no input meanwhile. */
        IIntuition->SetAttrs(m_win, WA_BusyPointer, TRUE, TAG_DONE);
        FxUndoButtons(fx, gad, win);
        IIntuition->GetAttr(WINDOW_SigMask, fxwin, &sigmask);
        while (!done)
        {
            IExec->Wait(sigmask | m_sigmask);
            /* Keep the main window's messages flowing (refreshes). */
            while (IIntuition->IDoMethod((Object *)m_win, WM_HANDLEINPUT, &code) != WMHI_LASTMSG)
                ;
            while ((result = IIntuition->IDoMethod(fxwin, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG)
            {
                switch (result & WMHI_CLASSMASK)
                {
                case WMHI_CLOSEWINDOW:
                    done = TRUE;
                    break;
                case WMHI_GADGETUP:
                    switch (result & WMHI_GADGETMASK)
                    {
                    case FXID_BRIGHT:
                    case FXID_GLOW:
                    case FXID_SIZE:
                    case FXID_SHADOWX:
                    case FXID_SHADOWY:
                    case FXID_SHADOWSOFT:
                        fx->dirty = TRUE;
                        FxPush(fx, gad, win);
                        break;
                    case FXID_BRIGHTDEF:
                        FxGet(fx, gad, &p);
                        p.brightness = 0;
                        FxSet(gad, win, &p);
                        fx->dirty = TRUE;
                        FxPush(fx, gad, win);
                        break;
                    case FXID_GLOWDEF:
                        /* The look of the AmigaOS 4 selected images. */
                        FxGet(fx, gad, &p);
                        p.brightness = fx_default_brightness;
                        p.glow = fx_default_glow;
                        FxSet(gad, win, &p);
                        fx->dirty = TRUE;
                        FxPush(fx, gad, win);
                        break;
                    case FXID_SIZEDEF:
                        /* Small enough for the glow to fit; a little
                           smaller when it fits already. */
                        FxGet(fx, gad, &p);
                        p.size = FxDefaultSize(fx->src, fx->w, fx->h, 256, p.glow > 0 ? p.glow : fx_default_glow);
                        if (p.size == 100)
                            p.size = 90;
                        FxSet(gad, win, &p);
                        fx->dirty = TRUE;
                        FxPush(fx, gad, win);
                        break;
                    case FXID_SHADOWCOLOUR:
                        /* The current colour, chosen in the colour window;
                           it is the main window's colour, not an undo step. */
                        if (ColourWindow(fxwin))
                        {
                            int i;

                            fx->shadowcolor = (uint32_t)(m_red & 0xFF) << 16 | (uint32_t)(m_green & 0xFF) << 8 | (uint32_t)(m_blue & 0xFF);
                            for (i = 0; i <= fx->top; i++)
                                fx->hist[i].shadowcolor = fx->shadowcolor;
                            IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SHADOWCOLOUR], win, NULL,
                                BUTTON_BackgroundPen, m_pens[m_activepen], BUTTON_FillPen, m_pens[m_activepen], TAG_DONE);
                            fx->dirty = TRUE;
                        }
                        break;
                    case FXID_SHADOWDEF:
                        /* No shadow. */
                        FxGet(fx, gad, &p);
                        p.shadowx = 0;
                        p.shadowy = 0;
                        p.shadowsoft = 0;
                        FxSet(gad, win, &p);
                        fx->dirty = TRUE;
                        FxPush(fx, gad, win);
                        break;
                    case FXID_UNDO:
                        if (fx->pos > 0)
                        {
                            FxSet(gad, win, &fx->hist[--fx->pos]);
                            fx->dirty = TRUE;
                        }
                        break;
                    case FXID_REDO:
                        if (fx->pos < fx->top)
                        {
                            FxSet(gad, win, &fx->hist[++fx->pos]);
                            fx->dirty = TRUE;
                        }
                        break;
                    case FXID_RESET:
                        FxReset(&p);
                        FxSet(gad, win, &p);
                        fx->dirty = TRUE;
                        FxPush(fx, gad, win);
                        break;
                    case FXID_USE:
                        use = TRUE;
                        done = TRUE;
                        break;
                    case FXID_CANCEL:
                        done = TRUE;
                        break;
                    }
                    FxUndoButtons(fx, gad, win);
                    break;
                }
            }
            if (fx->dirty && !done)
            {
                fx->dirty = FALSE;
                FxShow(fx, gad, win);
            }
        }
        if (use)
        {
            FxGet(fx, gad, &p);
            if (!FxApply(fx->src, fx->dst, fx->w, fx->h, 256, &p))
                use = FALSE;    /* out of memory: leave the image alone */
        }
        IIntuition->SetAttrs(m_win, WA_BusyPointer, FALSE, TAG_DONE);
        /* Messages posted to our port meanwhile: let Handle() see them. */
        IExec->Signal(IExec->FindTask(NULL), 1L << m_port->mp_SigBit);
    }
    if (fxwin != NULL)
        IIntuition->DisposeObject(fxwin);
    if (use)
        ApplyImage((const uint32 *)fx->dst);
    free(fx->src);
    free(fx->dst);
    free(fx->below);
    free(fx->above);
    free(fx);
}
