/* The Effects window: the live effects (brightness, outline, glow and shadow) of
   the layers of the image you edit, each with a switch, shown live, with
   its own undo/redo. Modal to the main window. A chooser picks the layer
   the sliders work on (only the visible layers: hidden ones are neither
   shown nor changed); the window opens with each layer's stored effects,
   and Use stores the changed ones in their layers (one undo step each),
   which then draw them over their own pixels. */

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
#include <stdio.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/Picasso96API.h>
#include "gui.h"
#include "project.h"
#include "effects.h"
#include "fxwin.h"
#include "workspace.h"

enum
{
    FXID_BRIGHT = FXPV_NATURAL + 1, FXID_BRIGHTDEF, FXID_GLOW, FXID_GLOWDEF,
    FXID_BRIGHTON, FXID_GLOWON, FXID_SHADOWON,
    FXID_SHADOWX, FXID_SHADOWY, FXID_SHADOWSOFT, FXID_SHADOWCOLOUR, FXID_SHADOWDEF,
    FXID_UNDO, FXID_REDO, FXID_RESET, FXID_USE, FXID_CANCEL, FXID_LAYER, FXID_APPLY,
    FXID_OUTLINEON, FXID_OUTLINE, FXID_OUTLINECOLOUR, FXID_OUTLINEDEF,
    FXID_OPACITYON, FXID_OPACITY, FXID_OPACITYDEF, FXID_COUNT
};

#define FX_HISTORY 64
/* The checkerboard square: twice the previews' (Settings). */
#define CHECK (g_uicol.checksize * 2)

/* One layer in the window: its image and its effects. */
struct FxLayer
{
    uint32_t *src;          /* the layer as it is, 256 pixels per row */
    uint32_t *dst;          /* with its effects; NULL until it has some */
    struct LayerFx hist[FX_HISTORY];
    int pos, top;           /* current entry, last entry */
    struct LayerFx orig;    /* its stored effects (with the colour the
                               window starts from when it has none) */
    BOOL hidden;            /* left out of the picture, never changed */
    BOOL locked;            /* a missing shared layer: never changed */
    BOOL shared;            /* a shared layer: the effects on are its own
                               ones here, the others show its file's */
    struct LayerFx file;    /* shared: its file's effects */
    char label[SHAREDNAMELEN + 12];     /* in the chooser */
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
    uint32_t shadowcolor;   /* the current colour when the window opened:
                               the shadow colour of layers with no effects */
    struct ColorMap *cm;    /* the screen's, for the colour buttons' pens */
    LONG pen[2];            /* the shadow's and the outline's colour
                               button's pen, -1 when none was given */
    uint32_t pencolor[2];   /* their colours */
    int ownlabel;           /* the switches say "Own" (1) or "On" (0); -1:
                               always "On" (no shared layer) */
};

/* Same effects (the size is not one). */
static BOOL FxSame(const struct LayerFx *a, const struct LayerFx *b)
{
    return a->on == b->on && a->p.brightness == b->p.brightness && a->p.glow == b->p.glow &&
        a->p.shadowx == b->p.shadowx && a->p.shadowy == b->p.shadowy &&
        a->p.shadowsoft == b->p.shadowsoft && a->p.shadowcolor == b->p.shadowcolor &&
        a->p.outline == b->p.outline && a->p.outlinecolor == b->p.outlinecolor && a->p.fade == b->p.fade;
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

    for (i = 0; i < 2; i++)
        if (fx->pen[i] >= 0)
            IGraphics->ReleasePen(fx->cm, fx->pen[i]);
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
    IGraphics->SetAPen(gpr->gpr_RPort, UIPen(BACKGROUNDPEN));
    IGraphics->RectFill(gpr->gpr_RPort, box->Left, box->Top, box->Left + box->Width - 1, box->Top + box->Height - 1);
    if (w <= 0 || h <= 0 || (buf = (uint32 *)malloc(w * h * 4)) == NULL)
        return 0;
    int check = CHECK;

    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            int i = (y / zoom) * 256 + x / zoom;
            uint32_t c = pv->comp[i];
            uint32 bg = g_uicol.rgb[(((x / check) ^ (y / check)) & 1) ? UIC_CHECKDARK : UIC_CHECKLIGHT];
            uint32 a = c >> 24;
            uint32 r = (((c >> 16) & 0xFF) * a + ((bg >> 16) & 0xFF) * (255 - a)) / 255;
            uint32 g = (((c >> 8) & 0xFF) * a + ((bg >> 8) & 0xFF) * (255 - a)) / 255;
            uint32 b = ((c & 0xFF) * a + (bg & 0xFF) * (255 - a)) / 255;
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

Object *FxCheckBox(Object **gad, int id, const char *text)
{
    return gad[id] = CheckBoxObject,
        GA_ID, id,
        GA_RelVerify, TRUE,
        text != NULL ? GA_Text : TAG_IGNORE, text,
        GA_Selected, FALSE,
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

static BOOL FxChecked(Object *gad)
{
    uint32 v = 0;

    IIntuition->GetAttr(GA_Selected, gad, &v);
    return v != 0;
}

/* The chosen layer's effects from the gadgets (its colours from its
   history). */
static void FxGet(struct FxState *fx, Object **gad, struct LayerFx *f)
{
    struct FxLayer *l = &fx->layer[fx->sel];
    uint32_t color = l->hist[l->pos].p.shadowcolor;     /* f may be that entry */
    uint32_t ocolor = l->hist[l->pos].p.outlinecolor;
    uint32 v;

    FxReset(&f->p);
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_BRIGHT], &v);
    f->p.brightness = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_GLOW], &v);
    f->p.glow = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_SHADOWX], &v);
    f->p.shadowx = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_SHADOWY], &v);
    f->p.shadowy = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_SHADOWSOFT], &v);
    f->p.shadowsoft = (int32)v;
    f->p.shadowcolor = color;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_OUTLINE], &v);
    f->p.outline = (int32)v;
    f->p.outlinecolor = ocolor;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_OPACITY], &v);
    f->p.fade = 100 - (int32)v;
    f->on = (FxChecked(gad[FXID_BRIGHTON]) ? LFX_BRIGHT : 0) | (FxChecked(gad[FXID_GLOWON]) ? LFX_GLOW : 0) |
        (FxChecked(gad[FXID_SHADOWON]) ? LFX_SHADOW : 0) | (FxChecked(gad[FXID_OUTLINEON]) ? LFX_OUTLINE : 0) |
        (FxChecked(gad[FXID_OPACITYON]) ? LFX_OPACITY : 0);
}

/* A colour button shows its colour (a pen of its own): which 0 is the
   shadow's, 1 the outline's. */
static void FxPen(struct FxState *fx, Object **gad, struct Window *win, int which, uint32_t color)
{
    LONG pen;

    if (fx->pen[which] >= 0 && fx->pencolor[which] == color)
        return;
    pen = IGraphics->ObtainBestPen(fx->cm, ((color >> 16) & 0xFF) * 0x01010101, ((color >> 8) & 0xFF) * 0x01010101,
        (color & 0xFF) * 0x01010101, OBP_Precision, PRECISION_EXACT, TAG_DONE);
    if (pen < 0)
        return;
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[which ? FXID_OUTLINECOLOUR : FXID_SHADOWCOLOUR], win, NULL,
        BUTTON_BackgroundPen, pen, BUTTON_FillPen, pen, TAG_DONE);
    if (fx->pen[which] >= 0)
        IGraphics->ReleasePen(fx->cm, fx->pen[which]);
    fx->pen[which] = pen;
    fx->pencolor[which] = color;
}

static void FxSet(struct FxState *fx, Object **gad, struct Window *win, const struct LayerFx *f)
{
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_BRIGHT], win, NULL, SLIDER_Level, f->p.brightness, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_GLOW], win, NULL, SLIDER_Level, f->p.glow, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SHADOWX], win, NULL, SLIDER_Level, f->p.shadowx, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SHADOWY], win, NULL, SLIDER_Level, f->p.shadowy, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SHADOWSOFT], win, NULL, SLIDER_Level, f->p.shadowsoft, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_BRIGHTON], win, NULL, GA_Selected, (f->on & LFX_BRIGHT) != 0, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_GLOWON], win, NULL, GA_Selected, (f->on & LFX_GLOW) != 0, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SHADOWON], win, NULL, GA_Selected, (f->on & LFX_SHADOW) != 0, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_OUTLINE], win, NULL, SLIDER_Level, f->p.outline, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_OUTLINEON], win, NULL, GA_Selected, (f->on & LFX_OUTLINE) != 0, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_OPACITY], win, NULL, SLIDER_Level, 100 - f->p.fade, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_OPACITYON], win, NULL, GA_Selected, (f->on & LFX_OPACITY) != 0, TAG_DONE);
    FxPen(fx, gad, win, 0, f->p.shadowcolor);
    FxPen(fx, gad, win, 1, f->p.outlinecolor);
    /* A shared layer: on is an effect of its own here, instead of its
       file's. */
    if (fx->ownlabel >= 0 && fx->ownlabel != (fx->layer[fx->sel].shared != FALSE))
    {
        static const int ids[] = {FXID_BRIGHTON, FXID_OUTLINEON, FXID_GLOWON, FXID_SHADOWON, FXID_OPACITYON};

        fx->ownlabel = fx->layer[fx->sel].shared != FALSE;
        for (unsigned int i = 0; i < sizeof(ids) / sizeof(ids[0]); i++)
            IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[ids[i]], win, NULL,
                GA_Text, fx->ownlabel ? "Own" : "On", TAG_DONE);
    }
}

/* Works out a layer's look with these effects: TRUE when they are in
   its dst (or it has none). */
static BOOL FxRun(struct FxState *fx, struct FxLayer *l, const struct LayerFx *f)
{
    struct FxParams p;
    struct LayerFx m = *f;

    if (l->shared)
        LayerFxMerge(&m, &l->file, f);
    LayerFxParams(&m, &p);
    if (l->dst == NULL && (l->dst = (uint32_t *)calloc(256 * 256, 4)) == NULL)
        return l->ok = FALSE;
    return l->ok = FxApply(l->src, l->dst, fx->pv.w, fx->pv.h, 256, &p) != 0;
}

/* A slider moved while its effect is off: it is switched on, since that
   is what the change is for. */
static void FxSwitchOn(struct FxState *fx, Object **gad, struct Window *win, struct LayerFx *f)
{
    const struct LayerFx *h = &fx->layer[fx->sel].hist[fx->layer[fx->sel].pos];

    if (!(f->on & LFX_BRIGHT) && f->p.brightness != h->p.brightness)
    {
        f->on |= LFX_BRIGHT;
        IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_BRIGHTON], win, NULL, GA_Selected, TRUE, TAG_DONE);
    }
    if (!(f->on & LFX_GLOW) && f->p.glow != h->p.glow)
    {
        f->on |= LFX_GLOW;
        IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_GLOWON], win, NULL, GA_Selected, TRUE, TAG_DONE);
    }
    if (!(f->on & LFX_SHADOW) && (f->p.shadowx != h->p.shadowx || f->p.shadowy != h->p.shadowy ||
        f->p.shadowsoft != h->p.shadowsoft))
    {
        f->on |= LFX_SHADOW;
        IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_SHADOWON], win, NULL, GA_Selected, TRUE, TAG_DONE);
    }
    if (!(f->on & LFX_OUTLINE) && f->p.outline != h->p.outline)
    {
        f->on |= LFX_OUTLINE;
        IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_OUTLINEON], win, NULL, GA_Selected, TRUE, TAG_DONE);
    }
    if (!(f->on & LFX_OPACITY) && f->p.fade != h->p.fade)
    {
        f->on |= LFX_OPACITY;
        IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_OPACITYON], win, NULL, GA_Selected, TRUE, TAG_DONE);
    }
}

static void FxShow(struct FxState *fx, Object **gad, struct Window *win)
{
    struct LayerFx p;

    FxGet(fx, gad, &p);
    FxSwitchOn(fx, gad, win, &p);
    FxRun(fx, &fx->layer[fx->sel], &p);
    FxCompose(fx);
    IIntuition->RefreshGList((struct Gadget *)gad[FXPV_ZOOMED], win, NULL, 1);
    IIntuition->RefreshGList((struct Gadget *)gad[FXPV_NATURAL], win, NULL, 1);
}

/* Remembers effects as a layer's new undo step. */
static void FxPushFx(struct FxLayer *l, const struct LayerFx *f)
{
    if (FxSame(f, &l->hist[l->pos]))
        return;
    if (l->pos == FX_HISTORY - 1)
    {
        memmove(&l->hist[0], &l->hist[1], (FX_HISTORY - 1) * sizeof(*f));
        l->pos--;
    }
    l->hist[++l->pos] = *f;
    l->top = l->pos;
}

/* A shared layer: the effects not on show its file's values (again). */
static void FxFileValues(struct FxState *fx, Object **gad, struct Window *win, struct LayerFx *f)
{
    struct FxLayer *l = &fx->layer[fx->sel];

    if (!l->shared)
        return;
    LayerFxFill(f, &l->file);
    FxSet(fx, gad, win, f);
}

/* Remembers the gadgets' values as a new undo step; slider: one was
   moved (it switches its effect on). */
static void FxPush(struct FxState *fx, Object **gad, struct Window *win, BOOL slider = FALSE)
{
    struct LayerFx p;

    FxGet(fx, gad, &p);
    if (slider)
        FxSwitchOn(fx, gad, win, &p);
    FxPushFx(&fx->layer[fx->sel], &p);
}

static void FxUndoButtons(struct FxState *fx, Object **gad, struct Window *win)
{
    struct FxLayer *l = &fx->layer[fx->sel];
    struct LayerFx f;

    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_UNDO], win, NULL, GA_Disabled, l->pos == 0, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_REDO], win, NULL, GA_Disabled, l->pos == l->top, TAG_DONE);
    /* Apply: only with an effect switched on, and not into a shared
       layer (its pixels are its file's). */
    FxGet(fx, gad, &f);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[FXID_APPLY], win, NULL, GA_Disabled, l->shared || !LayerFxActive(&f), TAG_DONE);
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
    struct LayerFx p;
    uint32 sigmask, result, use = FALSE, apply = FALSE;
    uint16 code;
    BOOL done = FALSE, anyshared = FALSE;
    int i;
    /* The chooser's labels: the layer names, the top layer first. */
    STRPTR layernames[MAXLAYERS + 1];
    int chosen = 0;
    const char *onlabel;

    if (m_proj == NULL || m_proj->GetNumLayers() == 0)
        return;
    /* Effects only go on visible layers (a missing shared layer shows
       nothing). */
    for (i = 0; i < m_proj->GetNumLayers() && (m_proj->GetLayer(i)->hidden || m_proj->GetLayer(i)->missing); i++)
        ;
    if (i == m_proj->GetNumLayers())
    {
        struct EasyStruct es =
        {
            sizeof(struct EasyStruct), 0, "32BitIconEd",
            "No layer can get effects here: a hidden layer\nmust be shown in the Layers panel first, and the\n"
            "file of a missing shared layer must be there.", "OK"
        };

        IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&mainwin);
        IIntuition->EasyRequest(mainwin, &es, 0);
        return;
    }
    if ((fx = (struct FxState *)calloc(1, sizeof(*fx))) == NULL)
        return;
    fx->pen[0] = fx->pen[1] = -1;
    fx->cm = m_s->ViewPort.ColorMap;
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
        l->shared = m_proj->IsShared(i);
        l->locked = l->shared && m_proj->GetLayer(i)->missing;
        snprintf(l->label, sizeof(l->label), l->shared ? "%s - shared" : "%s",
            l->shared ? m_proj->GetLayer(i)->shared : m_proj->GetLayer(i)->name);
        if (l->shared && !l->hidden && !l->locked)
            anyshared = TRUE;
        /* Its stored effects; one with none starts with the current
           colour for the shadow. */
        l->orig = *m_proj->GetLayerFx(i, m_state);
        l->orig.p.size = 100;
        if (!LayerFxStored(&l->orig))
            l->orig.p.shadowcolor = fx->shadowcolor;
        if (l->shared)
        {
            l->file = m_proj->GetLayer(i)->filefx[m_state];
            l->file.p.size = 100;
            if (!LayerFxStored(&l->file))
                l->file.p.shadowcolor = fx->shadowcolor;
            l->orig = m_proj->GetLayer(i)->ownval[m_state];
            l->orig.p.size = 100;
            LayerFxFill(&l->orig, &l->file);
        }
        l->hist[0] = l->orig;
        if (!l->hidden && LayerFxActive(m_proj->GetLayerFx(i, m_state)))
            FxRun(fx, l, &l->orig);
    }
    /* The chooser: the visible layers, the top one first. It starts at the
       current layer, or the top visible one when that is hidden. */
    for (i = fx->n - 1; i >= 0; i--)
        if (!fx->layer[i].hidden && !fx->layer[i].locked)
        {
            if (i == fx->sel)
                chosen = fx->nvis;
            layernames[fx->nvis] = (STRPTR)fx->layer[i].label;
            fx->vis[fx->nvis++] = i;
        }
    layernames[fx->nvis] = NULL;
    if (fx->layer[fx->sel].hidden || fx->layer[fx->sel].locked)
        fx->sel = fx->vis[0];
    FxStack(fx);
    FxCompose(fx);
    fx->pv.zoom = FX_VIEW / (fx->pv.w > fx->pv.h ? fx->pv.w : fx->pv.h);
    /* A smaller view when the gadgets under it (about 170 pixels
       and 20 lines of text high) would not fit on the screen. */
    while (fx->pv.zoom > 1 && fx->pv.h * fx->pv.zoom + 170 + 20 * m_s->RastPort.TxHeight > m_s->Height)
        fx->pv.zoom--;
    if (fx->pv.zoom < 1)
        fx->pv.zoom = 1;
    renderhook.h_Data = fx;
    fxidcmphook.h_Data = fx;
    memset(gad, 0, sizeof(gad));
    /* Made with the longer text, so that there is room for both. */
    fx->ownlabel = anyshared ? 1 : -1;
    onlabel = anyshared ? "Own" : "On";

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
            LAYOUT_AddChild, gad[FXID_LAYER] = ChooserObject,
                GA_ID, FXID_LAYER,
                GA_RelVerify, TRUE,
                GA_Disabled, fx->nvis < 2,
                CHOOSER_LabelArray, layernames,
                CHOOSER_Selected, chosen,
            EndObject,
            CHILD_Label, LabelObject, LABEL_Text, "Layer", LabelEnd,
            CHILD_WeightedHeight, 0,
            /* Each effect in a frame of its own: its switch, its values
               and its Default button. */
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Brightness",
                LAYOUT_AddChild, FxCheckBox(gad, FXID_BRIGHTON, onlabel),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, FxSlider(gad, FXID_BRIGHT, FX_BRIGHT_MIN, FX_BRIGHT_MAX, 0),
                LAYOUT_AddChild, FxButton(gad, FXID_BRIGHTDEF, "Defau_lt"),
                CHILD_WeightedWidth, 0,
            EndObject,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Outline",
                LAYOUT_AddChild, FxCheckBox(gad, FXID_OUTLINEON, onlabel),
                CHILD_WeightedWidth, 0,
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, VGroupObject,
                    LAYOUT_AddChild, FxSlider(gad, FXID_OUTLINE, 0, FX_OUTLINE_MAX, 0),
                    CHILD_Label, LabelObject, LABEL_Text, "Width", LabelEnd,
                    LAYOUT_AddChild, FxColourButton(gad, FXID_OUTLINECOLOUR, m_pens[m_activepen]),
                    CHILD_Label, LabelObject, LABEL_Text, "Colour", LabelEnd,
                EndObject,
                LAYOUT_AddChild, FxButton(gad, FXID_OUTLINEDEF, "De_fault"),
                CHILD_WeightedWidth, 0,
                CHILD_WeightedHeight, 0,
            EndObject,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Glow",
                LAYOUT_AddChild, FxCheckBox(gad, FXID_GLOWON, onlabel),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, FxSlider(gad, FXID_GLOW, 0, FX_GLOW_MAX, 0),
                LAYOUT_AddChild, FxButton(gad, FXID_GLOWDEF, "_Default"),
                CHILD_WeightedWidth, 0,
            EndObject,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Shadow",
                LAYOUT_AddChild, FxCheckBox(gad, FXID_SHADOWON, onlabel),
                CHILD_WeightedWidth, 0,
                CHILD_WeightedHeight, 0,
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
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Opacity (%)",
                LAYOUT_AddChild, FxCheckBox(gad, FXID_OPACITYON, onlabel),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, FxSlider(gad, FXID_OPACITY, 0, 100, 100),
                LAYOUT_AddChild, FxButton(gad, FXID_OPACITYDEF, "D_efault"),
                CHILD_WeightedWidth, 0,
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
                LAYOUT_AddChild, FxButton(gad, FXID_APPLY, "A_pply"),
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
        Block(TRUE);
        FxSet(fx, gad, win, &fx->layer[fx->sel].hist[0]);
        FxUndoButtons(fx, gad, win);
        IIntuition->GetAttr(WINDOW_SigMask, fxwin, &sigmask);
        while (!done)
        {
            IExec->Wait(sigmask | m_sigmask);
            /* Keep the main window's messages flowing (refreshes). */
            DrainBlocked(fxwin);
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
                    case FXID_OUTLINE:
                    case FXID_OPACITY:
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad, win, TRUE);
                        break;
                    case FXID_BRIGHTON:
                    case FXID_GLOWON:
                    case FXID_SHADOWON:
                    case FXID_OUTLINEON:
                    case FXID_OPACITYON:
                        /* Off on a shared layer: its file's again. */
                        FxGet(fx, gad, &p);
                        FxFileValues(fx, gad, win, &p);
                        FxPushFx(&fx->layer[fx->sel], &p);
                        fx->pv.dirty = TRUE;
                        break;
                    case FXID_BRIGHTDEF:
                        FxGet(fx, gad, &p);
                        p.p.brightness = 0;
                        if (fx->layer[fx->sel].shared)
                            p.on |= LFX_BRIGHT;
                        FxSet(fx, gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad, win);
                        break;
                    case FXID_OPACITYDEF:
                        FxGet(fx, gad, &p);
                        p.p.fade = 0;
                        if (fx->layer[fx->sel].shared)
                            p.on |= LFX_OPACITY;
                        FxSet(fx, gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad, win);
                        break;
                    case FXID_GLOWDEF:
                        /* The look of the AmigaOS 4 selected images. */
                        FxGet(fx, gad, &p);
                        p.p.brightness = fx_default_brightness;
                        p.p.glow = fx_default_glow;
                        p.on |= LFX_BRIGHT | LFX_GLOW;
                        FxSet(fx, gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad, win);
                        break;
                    case FXID_SHADOWCOLOUR:
                    case FXID_OUTLINECOLOUR:
                        /* The chosen layer's shadow or outline colour,
                           chosen in the colour window (it becomes the
                           current colour too): an undo step of that
                           layer. */
                        if (ColourWindow(fxwin))
                        {
                            struct FxLayer *l = &fx->layer[fx->sel];
                            BOOL ol = (result & WMHI_GADGETMASK) == FXID_OUTLINECOLOUR;
                            uint32_t c = (uint32_t)(m_red & 0xFF) << 16 | (uint32_t)(m_green & 0xFF) << 8 | (uint32_t)(m_blue & 0xFF);

                            FxGet(fx, gad, &p);
                            if (ol)
                                p.p.outlinecolor = c;
                            else
                                p.p.shadowcolor = c;
                            /* A shared layer: its own colour here. */
                            if (l->shared)
                                p.on |= ol ? LFX_OUTLINE : LFX_SHADOW;
                            FxPushFx(l, &p);
                            FxSet(fx, gad, win, &p);
                            fx->pv.dirty = TRUE;
                        }
                        break;
                    case FXID_OUTLINEDEF:
                        /* A thin black line. */
                        FxGet(fx, gad, &p);
                        p.p.outline = 1;
                        p.p.outlinecolor = 0x000000;
                        p.on |= LFX_OUTLINE;
                        {
                            struct FxLayer *l = &fx->layer[fx->sel];

                            /* The colour is not a gadget: FxPush reads it
                               from the history, so store it there first. */
                            FxSet(fx, gad, win, &p);
                            FxPushFx(l, &p);
                        }
                        fx->pv.dirty = TRUE;
                        break;
                    case FXID_SHADOWDEF:
                        /* No shadow (a shared layer: its file's). */
                        FxGet(fx, gad, &p);
                        p.p.shadowx = 0;
                        p.p.shadowy = 0;
                        p.p.shadowsoft = 0;
                        p.on &= ~LFX_SHADOW;
                        FxSet(fx, gad, win, &p);
                        FxFileValues(fx, gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPushFx(&fx->layer[fx->sel], &p);
                        break;
                    case FXID_UNDO:
                        {
                            struct FxLayer *l = &fx->layer[fx->sel];

                            if (l->pos > 0)
                            {
                                FxSet(fx, gad, win, &l->hist[--l->pos]);
                                fx->pv.dirty = TRUE;
                            }
                        }
                        break;
                    case FXID_REDO:
                        {
                            struct FxLayer *l = &fx->layer[fx->sel];

                            if (l->pos < l->top)
                            {
                                FxSet(fx, gad, win, &l->hist[++l->pos]);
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
                                FxSet(fx, gad, win, &l->hist[l->pos]);
                                fx->pv.dirty = TRUE;
                            }
                        }
                        break;
                    case FXID_RESET:
                        /* No effects; the colour stays (a shared layer:
                           its file's effects). */
                        FxGet(fx, gad, &p);
                        p.on = 0;
                        p.p.brightness = p.p.glow = p.p.shadowx = p.p.shadowy = p.p.shadowsoft = 0;
                        p.p.outline = p.p.fade = 0;
                        FxSet(fx, gad, win, &p);
                        FxFileValues(fx, gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPushFx(&fx->layer[fx->sel], &p);
                        break;
                    case FXID_USE:
                        use = TRUE;
                        done = TRUE;
                        break;
                    case FXID_APPLY:
                        /* Use, then the chosen layer's effects go into
                           its pixels (ApplyEffects, below). */
                        if (Ask(win, "This will apply the effects to the image data for this layer.",
                            "Apply|Cancel", NULL) != 0)
                            use = apply = TRUE, done = TRUE;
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
            FxGet(fx, gad, &p);
            fx->layer[fx->sel].hist[fx->layer[fx->sel].pos] = p;
        }
        Block(FALSE);
        /* Messages posted to our port meanwhile: let Handle() see them. */
        IExec->Signal(IExec->FindTask(NULL), 1L << m_port->mp_SigBit);
    }
    if (fxwin != NULL)
        IIntuition->DisposeObject(fxwin);
    if (use)
    {
        /* Each layer whose effects changed stores them, as its own undo
           step; then the layer that was current before is again. */
        int cur = m_proj->GetCurLayer();
        BOOL ok = TRUE;

        for (i = 0; i < fx->n && ok; i++)
        {
            struct FxLayer *l = &fx->layer[i];
            struct LayerFx f = l->hist[l->pos];
            const struct LayerFx *was = l->shared ? &m_proj->GetLayer(i)->ownval[m_state] : m_proj->GetLayerFx(i, m_state);

            if (l->hidden || l->locked || FxSame(&f, &l->orig))
                continue;
            /* Of a shared layer only its own effects. */
            if (l->shared)
                LayerFxClean(&f);
            /* Nothing at all: stored as none, so that the project file
               needs no effects for it. */
            if (!LayerFxStored(&f) || (f.on == 0 && f.p.brightness == 0 && f.p.glow == 0 &&
                f.p.shadowx == 0 && f.p.shadowy == 0 && f.p.shadowsoft == 0 && f.p.outline == 0 && f.p.fade == 0))
                memset(&f, 0, sizeof(f));
            if (FxSame(&f, was))
                continue;
            SelectLayer(i);
            ok = StoreEffects(was, &f);
        }
        SelectLayer(cur);
        if (ok && apply && !fx->layer[fx->sel].hidden && !fx->layer[fx->sel].locked)
        {
            SelectLayer(fx->sel);
            ApplyEffects();
            SelectLayer(cur);
        }
        LayersChanged();
        ShowDoc();
        if (!ok)
        {
            /* The layers before it have their effects (Undo takes them
               back); it and the ones after it are as they were. */
            struct EasyStruct es =
            {
                sizeof(struct EasyStruct), 0, "32BitIconEd",
                "Not enough memory: the effects of layer \"%s\"\nand the layers above it were not stored.", "OK"
            };

            IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&mainwin);
            IIntuition->EasyRequest(mainwin, &es, 0, m_proj->GetLayer(i - 1)->name);
        }
    }
    FxFree(fx);
}
