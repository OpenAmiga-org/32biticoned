/* The Effects window: brightness, glow and shadow of the image you
   edit, shown live, with its own undo/redo. Modal to the main window. A
   chooser picks the layer the sliders work on (only the visible layers:
   hidden ones are neither shown nor changed); each layer keeps its own
   settings and undo while the window is open, and Use applies them all. */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdlib.h>
#include <string.h>
#include <math.h>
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
#include "fxwin.h"

enum
{
    FXID_BRIGHT = FXPV_NATURAL + 1, FXID_BRIGHTDEF, FXID_GLOW, FXID_GLOWDEF,
    FXID_SHADOWX, FXID_SHADOWY, FXID_SHADOWSOFT, FXID_SHADOWCOLOUR, FXID_SHADOWDEF,
    FXID_UNDO, FXID_REDO, FXID_RESET, FXID_USE, FXID_CANCEL, FXID_LAYER, FXID_COUNT
};

#define FX_HISTORY 64
#define CHECK 8         /* checkerboard square */

/* One layer in the window: its image and its effects. */
struct FxLayer
{
    uint32_t *src;          /* the layer as it is, 256 pixels per row */
    uint32_t *dst;          /* with its effects; NULL until it has some */
    struct FxParams hist[FX_HISTORY];
    int pos, top;           /* current entry, last entry */
    BOOL hidden;            /* left out of the picture, never changed */
    BOOL ok;                /* dst holds the effects (not out of memory) */
};

struct FxState
{
    struct FxPreview pv;    /* first: the hooks' h_Data */
    struct FxLayer *layer;  /* bottom first */
    int n, sel;             /* layers; the one the sliders work on */
    int nvis, vis[MAXLAYERS];   /* the visible layers, the top one first
                               (the chooser's entries) */
    uint32_t *below, *above;    /* the visible layers under and over the
                               chosen one, with their effects */
    uint32_t shadowcolor;   /* the current colour when the window opened */
};

/* TRUE when the layer has effects to apply. */
static BOOL FxHasEffects(const struct FxState *fx, const struct FxLayer *l)
{
    struct FxParams r;

    FxReset(&r);
    r.shadowcolor = fx->shadowcolor;
    return memcmp(&l->hist[l->pos], &r, sizeof(r)) != 0;
}

static inline uint32_t FxPixel(const struct FxLayer *l, int k)
{
    return (l->dst != NULL && l->ok) ? l->dst[k] : l->src[k];
}

/* Puts the visible layers under and over the chosen one together, each
   with its effects: again when another layer is chosen or the others
   change, so a slider only redoes the chosen layer. */
static void FxStack(struct FxState *fx)
{
    int x, y, i;

    for (y = 0; y < fx->pv.h; y++)
        for (x = 0; x < fx->pv.w; x++)
        {
            int k = y * 256 + x;
            uint32_t b = 0, a = 0;

            for (i = 0; i < fx->n; i++)
                if (i != fx->sel && !fx->layer[i].hidden)
                {
                    if (i < fx->sel)
                        b = OverPixel(b, FxPixel(&fx->layer[i], k));
                    else
                        a = OverPixel(a, FxPixel(&fx->layer[i], k));
                }
            fx->below[k] = b;
            fx->above[k] = a;
        }
}

/* The picture: the chosen layer (always a visible one) between the
   others. */
static void FxCompose(struct FxState *fx)
{
    int x, y;

    for (y = 0; y < fx->pv.h; y++)
        for (x = 0; x < fx->pv.w; x++)
        {
            int k = y * 256 + x;

            fx->pv.comp[k] = OverPixel(OverPixel(fx->below[k], FxPixel(&fx->layer[fx->sel], k)), fx->above[k]);
        }
}

static void FxFree(struct FxState *fx)
{
    int i;

    if (fx->layer != NULL)
        for (i = 0; i < fx->n; i++)
        {
            free(fx->layer[i].src);
            free(fx->layer[i].dst);
        }
    free(fx->layer);
    free(fx->pv.comp);
    free(fx->below);
    free(fx->above);
    free(fx);
}

ULONG FxRenderFunc(struct Hook *hook, APTR space, struct gpRender *gpr)
{
    struct FxPreview *pv = (struct FxPreview *)hook->h_Data;
    struct IBox *box;
    int zoom, w, h, ox, oy, x, y;
    uint32 *buf;

    IIntuition->GetAttr(SPACE_AreaBox, (Object *)space, (uint32 *)&box);
    zoom = (((struct Gadget *)space)->GadgetID == FXPV_ZOOMED) ? pv->zoom : 1;
    w = pv->w * zoom;
    h = pv->h * zoom;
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
            uint32_t c = pv->comp[i];
            uint32 bg = (((x / CHECK) ^ (y / CHECK)) & 1) ? 0x99 : 0xCC;
            uint32 a = c >> 24;
            uint32 r = (((c >> 16) & 0xFF) * a + bg * (255 - a)) / 255;
            uint32 g = (((c >> 8) & 0xFF) * a + bg * (255 - a)) / 255;
            uint32 b = ((c & 0xFF) * a + bg * (255 - a)) / 255;
            buf[y * w + x] = 0xFF000000 | r << 16 | g << 8 | b;
        }
    if (pv->marker && ((struct Gadget *)space)->GadgetID == FXPV_ZOOMED)
    {
        /* A cross with a ring: black under white, seen on any colour. */
        int cx = pv->markx2 * zoom / 2, cy = pv->marky2 * zoom / 2, pass, t, dx2, dy2;

        for (pass = 0; pass < 2; pass++)
        {
            uint32 c = pass ? 0xFFFFFFFF : 0xFF000000;
            int wide = pass ? 0 : 1;

            for (t = -9; t <= 9; t++)
                for (dx2 = -wide; dx2 <= wide; dx2++)
                {
                    int px, py;
                    if (t > -3 && t < 3)
                        continue;   /* the middle stays clear */
                    px = cx + t; py = cy + dx2;
                    if (px >= 0 && px < w && py >= 0 && py < h) buf[py * w + px] = c;
                    px = cx + dx2; py = cy + t;
                    if (px >= 0 && px < w && py >= 0 && py < h) buf[py * w + px] = c;
                }
            for (dy2 = -6; dy2 <= 6; dy2++)
                for (dx2 = -6; dx2 <= 6; dx2++)
                {
                    int d = dx2 * dx2 + dy2 * dy2, px = cx + dx2, py = cy + dy2;
                    if ((pass ? (d >= 20 && d <= 26) : (d >= 16 && d <= 32)) && px >= 0 && px < w && py >= 0 && py < h)
                        buf[py * w + px] = c;
                }
        }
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

ULONG FxIdcmpFunc(struct Hook *hook, APTR window, struct IntuiMessage *msg)
{
    if (msg->Class == IDCMP_IDCMPUPDATE)
        ((struct FxPreview *)hook->h_Data)->dirty = TRUE;
    return 0;
}

Object *FxSlider(Object **gad, int id, int min, int max, int level)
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

Object *FxButton(Object **gad, int id, const char *text)
{
    return gad[id] = ButtonObject,
        GA_ID, id,
        GA_RelVerify, TRUE,
        GA_Text, text,
    EndObject;
}

/* An image button with the text's underlined key as its shortcut; the
   text itself when there is no image. */
Object *FxImageButton(Object **gad, int id, Object *image, const char *text, const char *key)
{
    if (image == NULL)
        return FxButton(gad, id, text);
    return gad[id] = ButtonObject,
        GA_ID, id,
        GA_RelVerify, TRUE,
        GA_Image, image,
        /* No key: the tag left out (button.gadget does not take NULL). */
        key != NULL ? GA_ActivateKey : TAG_IGNORE, key,
    EndObject;
}

BOOL FxPreviewPoint(Object *space, const struct FxPreview *pv, int mx, int my, int *x2, int *y2)
{
    struct IBox *box;
    int w = pv->w * pv->zoom, h = pv->h * pv->zoom, ox, oy;

    IIntuition->GetAttr(SPACE_AreaBox, space, (uint32 *)&box);
    if (w > box->Width) w = box->Width;
    if (h > box->Height) h = box->Height;
    ox = box->Left + (box->Width - w) / 2;
    oy = box->Top + (box->Height - h) / 2;
    if (mx < ox || my < oy || mx >= ox + w || my >= oy + h)
        return FALSE;
    {
        /* The middle of the screen pixel, to the nearest pixel middle
           or pixel corner (both odd or both even, so a quarter turn
           about it moves pixels exactly). */
        double fx = (2.0 * (mx - ox) + 1.0) / pv->zoom, fy = (2.0 * (my - oy) + 1.0) / pv->zoom;
        int ax = 2 * (int)floor(fx / 2.0) + 1, ay = 2 * (int)floor(fy / 2.0) + 1;    /* pixel middle */
        int bx = 2 * (int)floor(fx / 2.0 + 0.5), by = 2 * (int)floor(fy / 2.0 + 0.5);  /* corner */

        if ((ax - fx) * (ax - fx) + (ay - fy) * (ay - fy) <= (bx - fx) * (bx - fx) + (by - fy) * (by - fy))
        {
            *x2 = ax;
            *y2 = ay;
        }
        else
        {
            *x2 = bx;
            *y2 = by;
        }
    }
    return TRUE;
}

Object *FxPreviewGroup(Object **gad, struct Hook *renderhook, struct FxPreview *pv)
{
    return HGroupObject,
        LAYOUT_AddChild, gad[FXPV_ZOOMED] = SpaceObject,
            GA_ID, FXPV_ZOOMED,
            GA_ReadOnly, TRUE,
            SPACE_MinWidth, pv->w * pv->zoom,
            SPACE_MinHeight, pv->h * pv->zoom,
            SPACE_RenderHook, renderhook,
            SPACE_BevelStyle, BVS_BOX,
            SPACE_DomainBevel, TRUE,
        EndObject,
        CHILD_WeightedWidth, 0,
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, VGroupObject,
            LAYOUT_AddChild, gad[FXPV_NATURAL] = SpaceObject,
                GA_ID, FXPV_NATURAL,
                GA_ReadOnly, TRUE,
                SPACE_MinWidth, pv->w + 16,
                SPACE_MinHeight, pv->h + 16,
                SPACE_RenderHook, renderhook,
                SPACE_BevelStyle, BVS_BOX,
                SPACE_DomainBevel, TRUE,
            EndObject,
            CHILD_WeightedWidth, 0,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, SpaceObject, EndObject,
        EndObject,
        CHILD_WeightedWidth, 0,
    EndObject;
}

static void FxGet(struct FxState *fx, Object **gad, struct FxParams *p)
{
    uint32 v;

    IIntuition->GetAttr(SLIDER_Level, gad[FXID_BRIGHT], &v);
    p->brightness = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_GLOW], &v);
    p->glow = (int32)v;
    p->size = 100;  /* in the Transform window */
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
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SHADOWX], win, NULL, SLIDER_Level, p->shadowx, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SHADOWY], win, NULL, SLIDER_Level, p->shadowy, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SHADOWSOFT], win, NULL, SLIDER_Level, p->shadowsoft, TAG_DONE);
}

/* Works out the chosen layer's effects from the sliders: TRUE when they
   are in its dst (or it has none). */
static BOOL FxRun(struct FxState *fx, struct FxLayer *l, const struct FxParams *p)
{
    if (l->dst == NULL && (l->dst = (uint32_t *)calloc(256 * 256, 4)) == NULL)
        return l->ok = FALSE;
    return l->ok = FxApply(l->src, l->dst, fx->pv.w, fx->pv.h, 256, p) != 0;
}

static void FxShow(struct FxState *fx, Object **gad, struct Window *win)
{
    struct FxParams p;

    FxGet(fx, gad, &p);
    FxRun(fx, &fx->layer[fx->sel], &p);
    FxCompose(fx);
    IIntuition->RefreshGList((struct Gadget *)gad[FXPV_ZOOMED], win, NULL, 1);
    IIntuition->RefreshGList((struct Gadget *)gad[FXPV_NATURAL], win, NULL, 1);
}

/* Remembers the sliders' values as a new undo step. */
static void FxPush(struct FxState *fx, Object **gad, struct Window *win)
{
    struct FxLayer *l = &fx->layer[fx->sel];
    struct FxParams p;

    FxGet(fx, gad, &p);
    if (memcmp(&p, &l->hist[l->pos], sizeof(p)) == 0)
        return;
    if (l->pos == FX_HISTORY - 1)
    {
        memmove(&l->hist[0], &l->hist[1], (FX_HISTORY - 1) * sizeof(p));
        l->pos--;
    }
    l->hist[++l->pos] = p;
    l->top = l->pos;
}

static void FxUndoButtons(struct FxState *fx, Object **gad, struct Window *win)
{
    struct FxLayer *l = &fx->layer[fx->sel];

    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_UNDO], win, NULL, GA_Disabled, l->pos == 0, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_REDO], win, NULL, GA_Disabled, l->pos == l->top, TAG_DONE);
}

void CGUI :: Effects()
{
    struct Hook renderhook = {{NULL, NULL}, (HOOKFUNC)FxRenderFunc, NULL, NULL};
    struct Hook fxidcmphook = {{NULL, NULL}, (HOOKFUNC)FxIdcmpFunc, NULL, NULL};
    struct RenderInfo ri = {NULL, 256 * 4, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    struct FxState *fx;
    struct Window *mainwin, *win;
    Object *gad[FXID_COUNT], *fxwin;
    struct FxParams p;
    uint32 sigmask, result, use = FALSE;
    uint16 code;
    BOOL done = FALSE;
    int i;
    /* The chooser's labels: the layer names, the top layer first. */
    STRPTR layernames[MAXLAYERS + 1];
    int chosen = 0;

    if (m_proj == NULL || m_proj->GetNumLayers() == 0)
        return;
    for (i = 0; i < m_proj->GetNumLayers() && m_proj->GetLayer(i)->hidden; i++)
        ;
    if (i == m_proj->GetNumLayers())
    {
        /* Effects only go on visible layers. */
        struct EasyStruct es =
        {
            sizeof(struct EasyStruct), 0, "32BitIconEd",
            "All layers are hidden. Show a layer in the\nLayers panel to give it effects.", "OK"
        };

        IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&mainwin);
        IIntuition->EasyRequest(mainwin, &es, 0);
        return;
    }
    if ((fx = (struct FxState *)calloc(1, sizeof(*fx))) == NULL)
        return;
    fx->n = m_proj->GetNumLayers();
    fx->sel = m_proj->GetCurLayer();
    fx->layer = (struct FxLayer *)calloc(fx->n, sizeof(struct FxLayer));
    fx->pv.comp = (uint32_t *)calloc(256 * 256, 4);
    fx->below = (uint32_t *)calloc(256 * 256, 4);
    fx->above = (uint32_t *)calloc(256 * 256, 4);
    if (fx->layer == NULL || fx->pv.comp == NULL || fx->below == NULL || fx->above == NULL)
    {
        FxFree(fx);
        return;
    }
    for (i = 0; i < fx->n; i++)
        if ((fx->layer[i].src = (uint32_t *)calloc(256 * 256, 4)) == NULL)
        {
            FxFree(fx);
            return;
        }
    EndPolygon();
    if (m_alphamode)
        CopyAlphaToARGB();
    fx->pv.w = m_proj->GetWidth();
    fx->pv.h = m_proj->GetHeight();
    fx->shadowcolor = (uint32_t)(m_red & 0xFF) << 16 | (uint32_t)(m_green & 0xFF) << 8 | (uint32_t)(m_blue & 0xFF);
    IGraphics->InitRastPort(&rp);
    for (i = 0; i < fx->n; i++)
    {
        struct FxLayer *l = &fx->layer[i];

        rp.BitMap = m_proj->LayerBitMap(i, m_state);
        ri.Memory = l->src;
        IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, 256, 256);
        l->hidden = m_proj->GetLayer(i)->hidden;
        FxReset(&l->hist[0]);
        l->hist[0].shadowcolor = fx->shadowcolor;
    }
    /* The chooser: the visible layers, the top one first. It starts at the
       current layer, or the top visible one when that is hidden. */
    for (i = fx->n - 1; i >= 0; i--)
        if (!fx->layer[i].hidden)
        {
            if (i == fx->sel)
                chosen = fx->nvis;
            layernames[fx->nvis] = (STRPTR)m_proj->GetLayer(i)->name;
            fx->vis[fx->nvis++] = i;
        }
    layernames[fx->nvis] = NULL;
    if (fx->layer[fx->sel].hidden)
        fx->sel = fx->vis[0];
    FxStack(fx);
    FxCompose(fx);
    fx->pv.zoom = FX_VIEW / (fx->pv.w > fx->pv.h ? fx->pv.w : fx->pv.h);
    if (fx->pv.zoom < 1)
        fx->pv.zoom = 1;
    renderhook.h_Data = fx;
    fxidcmphook.h_Data = fx;
    memset(gad, 0, sizeof(gad));

    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&mainwin);
    fxwin = WindowObject,
        WA_Title, "Effects",
        WA_ScreenTitle, "32BitIconEd",
        ScreenTag(), m_s,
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
            LAYOUT_AddChild, FxPreviewGroup(gad, &renderhook, &fx->pv),
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_AddChild, gad[FXID_LAYER] = ChooserObject,
                    GA_ID, FXID_LAYER,
                    GA_RelVerify, TRUE,
                    GA_Disabled, fx->nvis < 2,
                    CHOOSER_LabelArray, layernames,
                    CHOOSER_Selected, chosen,
                EndObject,
                CHILD_Label, LabelObject, LABEL_Text, "Layer", LabelEnd,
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
                    case FXID_SHADOWX:
                    case FXID_SHADOWY:
                    case FXID_SHADOWSOFT:
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad, win);
                        break;
                    case FXID_BRIGHTDEF:
                        FxGet(fx, gad, &p);
                        p.brightness = 0;
                        FxSet(gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad, win);
                        break;
                    case FXID_GLOWDEF:
                        /* The look of the AmigaOS 4 selected images. */
                        FxGet(fx, gad, &p);
                        p.brightness = fx_default_brightness;
                        p.glow = fx_default_glow;
                        FxSet(gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad, win);
                        break;
                    case FXID_SHADOWCOLOUR:
                        /* The current colour, chosen in the colour window;
                           it is the main window's colour, not an undo step. */
                        if (ColourWindow(fxwin))
                        {
                            int j, k;

                            /* One shadow colour for all the layers. */
                            fx->shadowcolor = (uint32_t)(m_red & 0xFF) << 16 | (uint32_t)(m_green & 0xFF) << 8 | (uint32_t)(m_blue & 0xFF);
                            for (j = 0; j < fx->n; j++)
                            {
                                struct FxLayer *l = &fx->layer[j];

                                for (k = 0; k <= l->top; k++)
                                    l->hist[k].shadowcolor = fx->shadowcolor;
                                /* Its look follows the colour too. */
                                if (j != fx->sel && l->dst != NULL)
                                    FxRun(fx, l, &l->hist[l->pos]);
                            }
                            FxStack(fx);
                            IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SHADOWCOLOUR], win, NULL,
                                BUTTON_BackgroundPen, m_pens[m_activepen], BUTTON_FillPen, m_pens[m_activepen], TAG_DONE);
                            fx->pv.dirty = TRUE;
                        }
                        break;
                    case FXID_SHADOWDEF:
                        /* No shadow. */
                        FxGet(fx, gad, &p);
                        p.shadowx = 0;
                        p.shadowy = 0;
                        p.shadowsoft = 0;
                        FxSet(gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad, win);
                        break;
                    case FXID_UNDO:
                        {
                            struct FxLayer *l = &fx->layer[fx->sel];

                            if (l->pos > 0)
                            {
                                FxSet(gad, win, &l->hist[--l->pos]);
                                fx->pv.dirty = TRUE;
                            }
                        }
                        break;
                    case FXID_REDO:
                        {
                            struct FxLayer *l = &fx->layer[fx->sel];

                            if (l->pos < l->top)
                            {
                                FxSet(gad, win, &l->hist[++l->pos]);
                                fx->pv.dirty = TRUE;
                            }
                        }
                        break;
                    case FXID_LAYER:
                        {
                            /* The sliders show the chosen layer's effects. */
                            uint32 k = 0;

                            IIntuition->GetAttr(CHOOSER_Selected, gad[FXID_LAYER], &k);
                            if ((int)k >= 0 && (int)k < fx->nvis && fx->vis[k] != fx->sel)
                            {
                                struct FxLayer *l = &fx->layer[fx->sel];

                                /* The layer left: its sliders into its
                                   history, its look up to date. */
                                FxPush(fx, gad, win);
                                FxGet(fx, gad, &l->hist[l->pos]);
                                FxRun(fx, l, &l->hist[l->pos]);
                                fx->sel = fx->vis[k];
                                FxStack(fx);
                                l = &fx->layer[fx->sel];
                                FxSet(gad, win, &l->hist[l->pos]);
                                fx->pv.dirty = TRUE;
                            }
                        }
                        break;
                    case FXID_RESET:
                        FxReset(&p);
                        FxSet(gad, win, &p);
                        fx->pv.dirty = TRUE;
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
            if (fx->pv.dirty && !done)
            {
                fx->pv.dirty = FALSE;
                FxShow(fx, gad, win);
            }
        }
        if (use)
        {
            /* Every layer with effects; out of memory: leave all alone. */
            FxGet(fx, gad, &p);
            fx->layer[fx->sel].hist[fx->layer[fx->sel].pos] = p;
            for (i = 0; i < fx->n && use; i++)
                if (!fx->layer[i].hidden && FxHasEffects(fx, &fx->layer[i]) && !FxRun(fx, &fx->layer[i], &fx->layer[i].hist[fx->layer[i].pos]))
                    use = FALSE;
        }
        IIntuition->SetAttrs(m_win, WA_BusyPointer, FALSE, TAG_DONE);
        /* Messages posted to our port meanwhile: let Handle() see them. */
        IExec->Signal(IExec->FindTask(NULL), 1L << m_port->mp_SigBit);
    }
    if (fxwin != NULL)
        IIntuition->DisposeObject(fxwin);
    if (use)
    {
        /* Each layer with effects in turn, as its own undo step; then the
           layer that was current before. */
        int cur = m_proj->GetCurLayer();
        BOOL ok = TRUE;

        for (i = 0; i < fx->n && ok; i++)
            if (!fx->layer[i].hidden && FxHasEffects(fx, &fx->layer[i]))
            {
                SelectLayer(i);
                ok = ApplyImage((const uint32 *)fx->layer[i].dst);
            }
        SelectLayer(cur);
        LayersChanged();
        if (!ok)
        {
            /* The layers before it have their effects (Undo takes them
               back); it and the ones after it are as they were. */
            struct EasyStruct es =
            {
                sizeof(struct EasyStruct), 0, "32BitIconEd",
                "Not enough memory: the effects of layer \"%s\"\nand the layers above it were not applied.", "OK"
            };

            IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&mainwin);
            IIntuition->EasyRequest(mainwin, &es, 0, m_proj->GetLayer(i - 1)->name);
        }
    }
    FxFree(fx);
}
