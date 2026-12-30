/* The Effects window: the live effects (colours, tint, brightness, bevel, inner shadow, gloss, outline, glow,
   shadow and opacity) of the layers of the image you edit, shown live,
   with its own undo/redo. Modal to the main window. The effects are on
   the left, each with a switch; its values are there only while it is
   on. The previews are on the right. A chooser picks the layer the
   effects are of (only the visible layers: hidden ones are neither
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
#include <graphics/text.h>
#include <libraries/Picasso96.h>
#include <stdio.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/layout.h>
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
    FXID_OPACITYON, FXID_OPACITY, FXID_OPACITYDEF,
    FXID_TINTON, FXID_TINT, FXID_TINTCOLOUR, FXID_TINTDEF,
    FXID_BEVELON, FXID_BEVEL, FXID_BEVELSTRENGTH, FXID_BEVELANGLE, FXID_BEVELIN, FXID_BEVELDEF,
    FXID_COLOURSON, FXID_HUE, FXID_SATURATION, FXID_CONTRAST, FXID_COLOURSDEF,
    FXID_INNERON, FXID_INNER, FXID_INNERX, FXID_INNERY, FXID_INNERSOFT, FXID_INNERCOLOUR, FXID_INNERDEF,
    FXID_GLOSSON, FXID_GLOSS, FXID_GLOSSSIZE, FXID_GLOSSCURVE, FXID_GLOSSDEF, FXID_BLEND, FXID_COUNT
};

/* The effects as the window lists them (in the order they are applied),
   with their switches. */
enum {FXK_COLOURS, FXK_TINT, FXK_BRIGHT, FXK_BEVEL, FXK_INNER, FXK_GLOSS, FXK_OUTLINE, FXK_GLOW, FXK_SHADOW,
    FXK_OPACITY, FXK_NUM};
static const struct {uint32_t bit; int on; const char *name;} fxkind[FXK_NUM] =
{
    {LFX_COLOURS, FXID_COLOURSON, "Colours"},
    {LFX_TINT, FXID_TINTON, "Tint"},
    {LFX_BRIGHT, FXID_BRIGHTON, "Brightness"},
    {LFX_BEVEL, FXID_BEVELON, "Bevel"},
    {LFX_INNER, FXID_INNERON, "Inner shadow"},
    {LFX_GLOSS, FXID_GLOSSON, "Gloss"},
    {LFX_OUTLINE, FXID_OUTLINEON, "Outline"},
    {LFX_GLOW, FXID_GLOWON, "Glow"},
    {LFX_SHADOW, FXID_SHADOWON, "Shadow"},
    {LFX_OPACITY, FXID_OPACITYON, "Opacity (%)"}
};
static STRPTR fxblendnames[] = {(STRPTR)"Normal", (STRPTR)"Multiply", (STRPTR)"Screen", (STRPTR)"Overlay", NULL};
/* The colour buttons, and their effects. */
enum {FXC_SHADOW, FXC_OUTLINE, FXC_TINT, FXC_INNER, FXC_NUM};
static const struct {int id, kind;} fxcolour[FXC_NUM] =
    {{FXID_SHADOWCOLOUR, FXK_SHADOW}, {FXID_OUTLINECOLOUR, FXK_OUTLINE}, {FXID_TINTCOLOUR, FXK_TINT},
    {FXID_INNERCOLOUR, FXK_INNER}};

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
    int blend;              /* how it goes onto the layers below */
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
    BOOL oneabove;          /* one over it has a blend mode: those go on
                               one by one, `above` is not used */
    uint32_t color;         /* the current colour when the window opened:
                               the shadow colour of layers with no
                               effects, the tint of those with none */
    struct ColorMap *cm;    /* the screen's, for the colour buttons' pens */
    LONG pen[FXC_NUM];      /* the colour buttons' pens, -1 when none was
                               given */
    uint32_t pencolor[FXC_NUM];     /* their colours */
    /* Each effect's row: its switch, and beside it its values (on) or a
       note (off). The two are not disposed with the row, so that they
       can change places. */
    Object *root, *row[FXK_NUM], *opt[FXK_NUM], *note[FXK_NUM];
    BOOL open[FXK_NUM];     /* the values are in the row */
    BOOL noted[FXK_NUM];    /* the note has its text */
    struct Hook notehook[FXK_NUM];  /* draw the notes */
};

/* Same effects (the size is not one). */
static BOOL FxSame(const struct LayerFx *a, const struct LayerFx *b)
{
    return a->on == b->on && a->p.brightness == b->p.brightness && a->p.glow == b->p.glow &&
        a->p.shadowx == b->p.shadowx && a->p.shadowy == b->p.shadowy &&
        a->p.shadowsoft == b->p.shadowsoft && a->p.shadowcolor == b->p.shadowcolor &&
        a->p.outline == b->p.outline && a->p.outlinecolor == b->p.outlinecolor && a->p.fade == b->p.fade &&
        a->p.blend == b->p.blend &&
        a->p.tint == b->p.tint && a->p.tintcolor == b->p.tintcolor &&
        a->p.bevel == b->p.bevel && a->p.bevelstrength == b->p.bevelstrength &&
        a->p.bevelangle == b->p.bevelangle && a->p.bevelin == b->p.bevelin &&
        a->p.hue == b->p.hue && a->p.saturation == b->p.saturation && a->p.contrast == b->p.contrast &&
        a->p.inner == b->p.inner && a->p.innerx == b->p.innerx && a->p.innery == b->p.innery &&
        a->p.innersoft == b->p.innersoft && a->p.innercolor == b->p.innercolor &&
        a->p.gloss == b->p.gloss && a->p.glosssize == b->p.glosssize && a->p.glosscurve == b->p.glosscurve;
}

static inline uint32_t FxPixel(const struct FxLayer *l, int k)
{
    return (l->dst != NULL && l->ok) ? l->dst[k] : l->src[k];
}

/* Layer l's pixel k on top of c. */
static inline uint32_t FxOver(uint32_t c, const struct FxLayer *l, int k)
{
    return OverPixel(c, FxBlendPixel(c, FxPixel(l, k), l->blend));
}

/* Puts the visible layers under and over the chosen one together, each
   with its effects: again when another layer is chosen or the others
   change, so a slider only redoes the chosen layer. */
static void FxStack(struct FxState *fx)
{
    int x, y, i;

    fx->oneabove = FALSE;
    for (i = fx->sel + 1; i < fx->n; i++)
        if (!fx->layer[i].hidden && fx->layer[i].blend)
            fx->oneabove = TRUE;
    for (y = 0; y < fx->pv.h; y++)
        for (x = 0; x < fx->pv.w; x++)
        {
            int k = y * 256 + x;
            uint32_t b = 0, a = 0;

            for (i = 0; i < fx->n; i++)
                if (i != fx->sel && !fx->layer[i].hidden)
                {
                    if (i < fx->sel)
                        b = FxOver(b, &fx->layer[i], k);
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
    int x, y, i;

    for (y = 0; y < fx->pv.h; y++)
        for (x = 0; x < fx->pv.w; x++)
        {
            int k = y * 256 + x;

            uint32_t c = FxOver(fx->below[k], &fx->layer[fx->sel], k);

            if (!fx->oneabove)
                c = OverPixel(c, fx->above[k]);
            else
                for (i = fx->sel + 1; i < fx->n; i++)
                    if (!fx->layer[i].hidden)
                        c = FxOver(c, &fx->layer[i], k);
            fx->pv.comp[k] = c;
        }
}

static void FxFree(struct FxState *fx)
{
    int i;

    for (i = 0; i < FXC_NUM; i++)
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

static Object *FxPreviewSpace(Object **gad, int id, struct Hook *renderhook, int w, int h)
{
    return gad[id] = SpaceObject,
        GA_ID, id,
        GA_ReadOnly, TRUE,
        SPACE_MinWidth, w,
        SPACE_MinHeight, h,
        SPACE_RenderHook, renderhook,
        SPACE_BevelStyle, BVS_BOX,
        SPACE_DomainBevel, TRUE,
    EndObject;
}

Object *FxPreviewGroup(Object **gad, struct Hook *renderhook, struct FxPreview *pv, BOOL below)
{
    if (below)
        return VGroupObject,
            LAYOUT_AddChild, FxPreviewSpace(gad, FXPV_ZOOMED, renderhook, pv->w * pv->zoom, pv->h * pv->zoom),
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, FxPreviewSpace(gad, FXPV_NATURAL, renderhook, pv->w + 16, pv->h + 16),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
            EndObject,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, SpaceObject, EndObject,
        EndObject;
    return HGroupObject,
        LAYOUT_AddChild, FxPreviewSpace(gad, FXPV_ZOOMED, renderhook, pv->w * pv->zoom, pv->h * pv->zoom),
        CHILD_WeightedWidth, 0,
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, VGroupObject,
            LAYOUT_AddChild, FxPreviewSpace(gad, FXPV_NATURAL, renderhook, pv->w + 16, pv->h + 16),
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
    uint32_t ocolor = l->hist[l->pos].p.outlinecolor, tcolor = l->hist[l->pos].p.tintcolor;
    uint32_t icolor = l->hist[l->pos].p.innercolor;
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
    IIntuition->GetAttr(CHOOSER_Selected, gad[FXID_BLEND], &v);
    f->p.blend = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_TINT], &v);
    f->p.tint = (int32)v;
    f->p.tintcolor = tcolor;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_BEVEL], &v);
    f->p.bevel = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_BEVELSTRENGTH], &v);
    f->p.bevelstrength = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_BEVELANGLE], &v);
    f->p.bevelangle = (int32)v;
    f->p.bevelin = FxChecked(gad[FXID_BEVELIN]) ? 1 : 0;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_HUE], &v);
    f->p.hue = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_SATURATION], &v);
    f->p.saturation = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_CONTRAST], &v);
    f->p.contrast = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_INNER], &v);
    f->p.inner = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_INNERX], &v);
    f->p.innerx = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_INNERY], &v);
    f->p.innery = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_INNERSOFT], &v);
    f->p.innersoft = (int32)v;
    f->p.innercolor = icolor;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_GLOSS], &v);
    f->p.gloss = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_GLOSSSIZE], &v);
    f->p.glosssize = (int32)v;
    IIntuition->GetAttr(SLIDER_Level, gad[FXID_GLOSSCURVE], &v);
    f->p.glosscurve = (int32)v;
    f->on = 0;
    for (int k = 0; k < FXK_NUM; k++)
        if (FxChecked(gad[fxkind[k].on]))
            f->on |= fxkind[k].bit;
}

/* Changes a gadget among an effect's values: drawn only while they are
   in the window. */
static void FxAttr(struct FxState *fx, Object *gad, struct Window *win, int kind, uint32 tag, uint32 value)
{
    if (fx->open[kind])
        IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad, win, NULL, tag, value, TAG_DONE);
    else
        IIntuition->SetAttrs(gad, tag, value, TAG_DONE);
}

/* A colour button (FXC_...) shows its colour, with a pen of its own. */
static void FxPen(struct FxState *fx, Object **gad, struct Window *win, int which, uint32_t color)
{
    Object *button = gad[fxcolour[which].id];
    LONG pen;

    if (fx->pen[which] >= 0 && fx->pencolor[which] == color)
        return;
    pen = IGraphics->ObtainBestPen(fx->cm, ((color >> 16) & 0xFF) * 0x01010101, ((color >> 8) & 0xFF) * 0x01010101,
        (color & 0xFF) * 0x01010101, OBP_Precision, PRECISION_EXACT, TAG_DONE);
    if (pen < 0)
        return;
    IIntuition->SetAttrs(button, BUTTON_BackgroundPen, pen, TAG_DONE);
    FxAttr(fx, button, win, fxcolour[which].kind, BUTTON_FillPen, pen);
    if (fx->pen[which] >= 0)
        IGraphics->ReleasePen(fx->cm, fx->pen[which]);
    fx->pen[which] = pen;
    fx->pencolor[which] = color;
}

/* Puts an effect's values (open) or its note into its row. */
static void FxRow(struct FxState *fx, struct Window *win, int k, BOOL open)
{
    static struct TagItem keep[] = {{CHILD_NoDispose, TRUE}, {TAG_DONE, 0}};

    if (fx->open[k] == open)
        return;
    IIntuition->IDoMethod(fx->row[k], LM_REMOVECHILD, win, open ? fx->note[k] : fx->opt[k]);
    IIntuition->IDoMethod(fx->row[k], LM_ADDCHILD, win, open ? fx->opt[k] : fx->note[k], keep);
    fx->open[k] = open;
}

/* The rows for these effects: the values of those that are on; an
   effect that is off on a shared layer says so when its file has it. */
static void FxRows(struct FxState *fx, struct Window *win, const struct LayerFx *f)
{
    const struct FxLayer *l = &fx->layer[fx->sel];
    BOOL changed = FALSE;

    for (int k = 0; k < FXK_NUM; k++)
    {
        BOOL open = (f->on & fxkind[k].bit) != 0, noted = FALSE;

        if (l->shared && !open)
        {
            struct LayerFx one = l->file;

            one.on &= fxkind[k].bit;
            noted = LayerFxActive(&one) || LayerFxBlend(&one);
        }
        if (open != fx->open[k])
        {
            FxRow(fx, win, k, open);
            changed = TRUE;
        }
        if (noted != fx->noted[k])
        {
            fx->noted[k] = noted;
            changed = TRUE;
        }
    }
    if (changed)
        ILayout->RethinkLayout((struct Gadget *)fx->root, win, NULL, TRUE);
}

static void FxSet(struct FxState *fx, Object **gad, struct Window *win, const struct LayerFx *f)
{
    FxAttr(fx, gad[FXID_TINT], win, FXK_TINT, SLIDER_Level, f->p.tint);
    FxAttr(fx, gad[FXID_BRIGHT], win, FXK_BRIGHT, SLIDER_Level, f->p.brightness);
    FxAttr(fx, gad[FXID_HUE], win, FXK_COLOURS, SLIDER_Level, f->p.hue);
    FxAttr(fx, gad[FXID_SATURATION], win, FXK_COLOURS, SLIDER_Level, f->p.saturation);
    FxAttr(fx, gad[FXID_CONTRAST], win, FXK_COLOURS, SLIDER_Level, f->p.contrast);
    FxAttr(fx, gad[FXID_BEVEL], win, FXK_BEVEL, SLIDER_Level, f->p.bevel);
    FxAttr(fx, gad[FXID_BEVELSTRENGTH], win, FXK_BEVEL, SLIDER_Level, f->p.bevelstrength);
    FxAttr(fx, gad[FXID_BEVELANGLE], win, FXK_BEVEL, SLIDER_Level, f->p.bevelangle);
    FxAttr(fx, gad[FXID_BEVELIN], win, FXK_BEVEL, GA_Selected, f->p.bevelin != 0);
    FxAttr(fx, gad[FXID_INNER], win, FXK_INNER, SLIDER_Level, f->p.inner);
    FxAttr(fx, gad[FXID_INNERX], win, FXK_INNER, SLIDER_Level, f->p.innerx);
    FxAttr(fx, gad[FXID_INNERY], win, FXK_INNER, SLIDER_Level, f->p.innery);
    FxAttr(fx, gad[FXID_INNERSOFT], win, FXK_INNER, SLIDER_Level, f->p.innersoft);
    FxAttr(fx, gad[FXID_GLOSS], win, FXK_GLOSS, SLIDER_Level, f->p.gloss);
    FxAttr(fx, gad[FXID_GLOSSSIZE], win, FXK_GLOSS, SLIDER_Level, f->p.glosssize);
    FxAttr(fx, gad[FXID_GLOSSCURVE], win, FXK_GLOSS, SLIDER_Level, f->p.glosscurve);
    FxAttr(fx, gad[FXID_OUTLINE], win, FXK_OUTLINE, SLIDER_Level, f->p.outline);
    FxAttr(fx, gad[FXID_GLOW], win, FXK_GLOW, SLIDER_Level, f->p.glow);
    FxAttr(fx, gad[FXID_SHADOWX], win, FXK_SHADOW, SLIDER_Level, f->p.shadowx);
    FxAttr(fx, gad[FXID_SHADOWY], win, FXK_SHADOW, SLIDER_Level, f->p.shadowy);
    FxAttr(fx, gad[FXID_SHADOWSOFT], win, FXK_SHADOW, SLIDER_Level, f->p.shadowsoft);
    FxAttr(fx, gad[FXID_OPACITY], win, FXK_OPACITY, SLIDER_Level, 100 - f->p.fade);
    FxAttr(fx, gad[FXID_BLEND], win, FXK_OPACITY, CHOOSER_Selected, f->p.blend);
    FxPen(fx, gad, win, FXC_SHADOW, f->p.shadowcolor);
    FxPen(fx, gad, win, FXC_OUTLINE, f->p.outlinecolor);
    FxPen(fx, gad, win, FXC_TINT, f->p.tintcolor);
    FxPen(fx, gad, win, FXC_INNER, f->p.innercolor);
    for (int k = 0; k < FXK_NUM; k++)
        IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[fxkind[k].on], win, NULL,
            GA_Selected, (f->on & fxkind[k].bit) != 0, TAG_DONE);
    FxRows(fx, win, f);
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
    l->blend = p.blend;
    if (l->dst == NULL && (l->dst = (uint32_t *)calloc(256 * 256, 4)) == NULL)
        return l->ok = FALSE;
    return l->ok = FxApply(l->src, l->dst, fx->pv.w, fx->pv.h, 256, &p) != 0;
}

static void FxShow(struct FxState *fx, Object **gad, struct Window *win)
{
    struct LayerFx p;

    FxGet(fx, gad, &p);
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

/* An inner shadow never set (or none of it) starts where its Default
   puts it, with no strength: at 0, 0 and sharp there would be nothing to
   see at any strength. */
static void FxInnerStart(struct LayerFx *f)
{
    if (f->p.inner == 0 && f->p.innerx == 0 && f->p.innery == 0 && f->p.innersoft == 0)
    {
        f->p.innerx = f->p.innery = FX_INNER_MOVE;
        f->p.innersoft = FX_INNER_SOFT;
    }
}

/* A gloss without a size (never set, or none of it): the same. Its size
   slider starts at 1. */
static void FxGlossStart(struct LayerFx *f)
{
    if (f->p.glosssize == 0)
    {
        f->p.gloss = 0;
        f->p.glosssize = FX_GLOSS_SIZE;
        f->p.glosscurve = FX_GLOSS_CURVE;
    }
}

/* A shared layer: the effects not on show its file's values (again). */
static void FxFileValues(struct FxState *fx, Object **gad, struct Window *win, struct LayerFx *f)
{
    struct FxLayer *l = &fx->layer[fx->sel];

    if (!l->shared)
        return;
    LayerFxFill(f, &l->file);
    /* (One that is on keeps its values, also all at 0.) */
    if (!(f->on & LFX_INNER))
        FxInnerStart(f);
    FxGlossStart(f);
    FxSet(fx, gad, win, f);
}

/* Remembers the gadgets' values as a new undo step. */
static void FxPush(struct FxState *fx, Object **gad)
{
    struct LayerFx p;

    FxGet(fx, gad, &p);
    FxPushFx(&fx->layer[fx->sel], &p);
}

/* The note beside an effect that is off, in italics, with a RastPort of
   its own: the style would stay for the window's other texts (as with a
   button in italics). hook->h_Data: whether the note is there. */
static ULONG FxNoteFunc(struct Hook *hook, APTR space, struct gpRender *gpr)
{
    static const char text[] = "From shared layer";
    struct DrawInfo *dri = gpr->gpr_GInfo != NULL ? gpr->gpr_GInfo->gi_DrInfo : NULL;
    struct IBox *box = NULL;
    struct RastPort rp;

    if (!*(const BOOL *)hook->h_Data || dri == NULL)
        return 0;
    IIntuition->GetAttr(SPACE_AreaBox, (Object *)space, (uint32 *)&box);
    if (box == NULL)
        return 0;
    IGraphics->InitRastPort(&rp);
    rp.BitMap = gpr->gpr_RPort->BitMap;
    rp.Layer = gpr->gpr_RPort->Layer;
    IGraphics->SetFont(&rp, dri->dri_Font);
    IGraphics->SetSoftStyle(&rp, FSF_ITALIC, FSF_ITALIC);
    IGraphics->SetRPAttrs(&rp, RPTAG_APen, (ULONG)dri->dri_Pens[TEXTPEN], RPTAG_DrMd, JAM1, TAG_DONE);
    IGraphics->Move(&rp, box->Left + 4, box->Top + (box->Height - rp.TxHeight) / 2 + rp.TxBaseline);
    IGraphics->Text(&rp, text, sizeof(text) - 1);
    return 0;
}

/* One effect's row: its switch and its values. */
static Object *FxRowGroup(struct FxState *fx, Object **gad, int k, int switchw, Object *opt)
{
    fx->opt[k] = opt;
    fx->notehook[k].h_Entry = (HOOKFUNC)FxNoteFunc;
    fx->notehook[k].h_Data = &fx->noted[k];
    fx->note[k] = SpaceObject,
        GA_ReadOnly, TRUE,
        SPACE_RenderHook, &fx->notehook[k],
    EndObject;
    fx->open[k] = TRUE;
    if (opt == NULL || fx->note[k] == NULL)
        return NULL;
    return fx->row[k] = HGroupObject,
        LAYOUT_AddChild, FxCheckBox(gad, fxkind[k].on, fxkind[k].name),
        CHILD_WeightedWidth, 0,
        CHILD_WeightedHeight, 0,
        CHILD_MinWidth, switchw,
        LAYOUT_AddChild, opt,
        CHILD_NoDispose, TRUE,
    EndObject;
}

/* An effect with one slider: that and its Default button. */
static Object *FxOneSlider(Object **gad, Object *slider, int def, const char *text)
{
    return HGroupObject,
        LAYOUT_AddChild, slider,
        LAYOUT_AddChild, FxButton(gad, def, text),
        CHILD_WeightedWidth, 0,
    EndObject;
}

static Object *FxBar(void)
{
    return BevelObject, BEVEL_Style, BVS_SBAR_VERT, EndImage;
}

/* The objects that no layout disposes. */
static void FxLoose(struct FxState *fx)
{
    for (int k = 0; k < FXK_NUM; k++)
    {
        if (fx->opt[k] != NULL)
            IIntuition->DisposeObject(fx->opt[k]);
        if (fx->note[k] != NULL)
            IIntuition->DisposeObject(fx->note[k]);
    }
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

/* A tint never set starts with this colour. */
static void FxTintStart(struct LayerFx *f, uint32_t color)
{
    if (!(f->on & LFX_TINT) && f->p.tint == 0 && f->p.tintcolor == 0)
        f->p.tintcolor = color;
}

/* A bevel without a width (never set, or none of it): its slider starts
   at 1, so it is one with no strength. */
static void FxBevelStart(struct LayerFx *f)
{
    if (f->p.bevel == 0)
    {
        f->p.bevel = FX_BEVEL_SIZE;
        f->p.bevelstrength = 0;
    }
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
    BOOL done = FALSE;
    int i;
    /* The chooser's labels: the layer names, the top layer first. */
    STRPTR layernames[MAXLAYERS + 1];
    int chosen = 0;
    Object *list;
    struct LayoutLimits lim;
    int switchw = 0, listw;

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
    for (i = 0; i < FXC_NUM; i++)
        fx->pen[i] = -1;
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
    fx->color = (uint32_t)(m_red & 0xFF) << 16 | (uint32_t)(m_green & 0xFF) << 8 | (uint32_t)(m_blue & 0xFF);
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
        /* Its stored effects; one with none starts with the current
           colour for the shadow, and one with no tint for that. */
        l->orig = *m_proj->GetLayerFx(i, m_state);
        l->orig.p.size = 100;
        if (!LayerFxStored(&l->orig))
            l->orig.p.shadowcolor = fx->color;
        FxTintStart(&l->orig, fx->color);
        FxBevelStart(&l->orig);
        FxInnerStart(&l->orig);
        FxGlossStart(&l->orig);
        if (l->shared)
        {
            l->file = m_proj->GetLayer(i)->filefx[m_state];
            l->file.p.size = 100;
            if (!LayerFxStored(&l->file))
                l->file.p.shadowcolor = fx->color;
            FxTintStart(&l->file, fx->color);
            FxBevelStart(&l->file);
            FxInnerStart(&l->file);
            FxGlossStart(&l->file);
            l->orig = m_proj->GetLayer(i)->ownval[m_state];
            l->orig.p.size = 100;
            LayerFxFill(&l->orig, &l->file);
            FxBevelStart(&l->orig);
            FxInnerStart(&l->orig);
            FxGlossStart(&l->orig);
        }
        l->hist[0] = l->orig;
        l->blend = LayerFxBlend(m_proj->GetLayerFx(i, m_state));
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
    renderhook.h_Data = fx;
    fxidcmphook.h_Data = fx;
    memset(gad, 0, sizeof(gad));
    /* The effects, each with its values: so the list is as large as it
       can get, and the window keeps that size. A row's own size changes
       with what is in it, so the layout must not remember it. */
    for (i = 0; i < FXK_NUM; i++)
    {
        int tw = (int)IGraphics->TextLength(&m_s->RastPort, fxkind[i].name, strlen(fxkind[i].name));

        if (tw > switchw)
            switchw = tw;
    }
    switchw += m_s->RastPort.TxHeight + 24;
    list = VGroupObject,
        LAYOUT_AddChild, FxRowGroup(fx, gad, FXK_COLOURS, switchw, HGroupObject,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_AddChild, FxSlider(gad, FXID_HUE, -FX_ANGLE_MAX, FX_ANGLE_MAX, 0),
                CHILD_Label, LabelObject, LABEL_Text, "Hue", LabelEnd,
                LAYOUT_AddChild, FxSlider(gad, FXID_SATURATION, -100, 100, 0),
                CHILD_Label, LabelObject, LABEL_Text, "Saturation", LabelEnd,
                LAYOUT_AddChild, FxSlider(gad, FXID_CONTRAST, -100, 100, 0),
                CHILD_Label, LabelObject, LABEL_Text, "Contrast", LabelEnd,
            EndObject,
            LAYOUT_AddChild, FxButton(gad, FXID_COLOURSDEF, "Default"),
            CHILD_WeightedWidth, 0,
            CHILD_WeightedHeight, 0,
        EndObject),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, FxRowGroup(fx, gad, FXK_TINT, switchw, HGroupObject,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_AddChild, FxSlider(gad, FXID_TINT, 0, 100, 0),
                CHILD_Label, LabelObject, LABEL_Text, "Strength", LabelEnd,
                LAYOUT_AddChild, FxColourButton(gad, FXID_TINTCOLOUR, m_pens[m_activepen]),
                CHILD_Label, LabelObject, LABEL_Text, "Colour", LabelEnd,
            EndObject,
            LAYOUT_AddChild, FxButton(gad, FXID_TINTDEF, "Defaul_t"),
            CHILD_WeightedWidth, 0,
            CHILD_WeightedHeight, 0,
        EndObject),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, FxRowGroup(fx, gad, FXK_BRIGHT, switchw,
            FxOneSlider(gad, FxSlider(gad, FXID_BRIGHT, FX_BRIGHT_MIN, FX_BRIGHT_MAX, 0), FXID_BRIGHTDEF, "Defau_lt")),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, FxRowGroup(fx, gad, FXK_BEVEL, switchw, HGroupObject,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_AddChild, FxSlider(gad, FXID_BEVELSTRENGTH, 0, 100, 0),
                CHILD_Label, LabelObject, LABEL_Text, "Strength", LabelEnd,
                LAYOUT_AddChild, FxSlider(gad, FXID_BEVEL, 1, FX_BEVEL_MAX, FX_BEVEL_SIZE),
                CHILD_Label, LabelObject, LABEL_Text, "Size", LabelEnd,
                LAYOUT_AddChild, FxSlider(gad, FXID_BEVELANGLE, -FX_ANGLE_MAX + 1, FX_ANGLE_MAX, 0),
                CHILD_Label, LabelObject, LABEL_Text, "Light angle", LabelEnd,
                LAYOUT_AddChild, FxCheckBox(gad, FXID_BEVELIN, "Pressed in"),
                CHILD_Label, LabelObject, LABEL_Text, "", LabelEnd,
            EndObject,
            LAYOUT_AddChild, FxButton(gad, FXID_BEVELDEF, "Default"),
            CHILD_WeightedWidth, 0,
            CHILD_WeightedHeight, 0,
        EndObject),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, FxRowGroup(fx, gad, FXK_INNER, switchw, HGroupObject,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_AddChild, FxSlider(gad, FXID_INNER, 0, 100, 0),
                CHILD_Label, LabelObject, LABEL_Text, "Strength", LabelEnd,
                LAYOUT_AddChild, FxSlider(gad, FXID_INNERX, -FX_SHADOW_MAX, FX_SHADOW_MAX, 0),
                CHILD_Label, LabelObject, LABEL_Text, "Horizontal", LabelEnd,
                LAYOUT_AddChild, FxSlider(gad, FXID_INNERY, -FX_SHADOW_MAX, FX_SHADOW_MAX, 0),
                CHILD_Label, LabelObject, LABEL_Text, "Vertical", LabelEnd,
                LAYOUT_AddChild, FxSoftSlider(gad, FXID_INNERSOFT, FX_SOFT_MAX),
                CHILD_Label, LabelObject, LABEL_Text, "Softness", LabelEnd,
                LAYOUT_AddChild, FxColourButton(gad, FXID_INNERCOLOUR, m_pens[m_activepen]),
                CHILD_Label, LabelObject, LABEL_Text, "Colour", LabelEnd,
            EndObject,
            LAYOUT_AddChild, FxButton(gad, FXID_INNERDEF, "Default"),
            CHILD_WeightedWidth, 0,
            CHILD_WeightedHeight, 0,
        EndObject),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, FxRowGroup(fx, gad, FXK_GLOSS, switchw, HGroupObject,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_AddChild, FxSlider(gad, FXID_GLOSS, 0, 100, 0),
                CHILD_Label, LabelObject, LABEL_Text, "Strength", LabelEnd,
                LAYOUT_AddChild, FxSlider(gad, FXID_GLOSSSIZE, 1, 100, 1),
                CHILD_Label, LabelObject, LABEL_Text, "Size (%)", LabelEnd,
                LAYOUT_AddChild, FxSlider(gad, FXID_GLOSSCURVE, -100, 100, 0),
                CHILD_Label, LabelObject, LABEL_Text, "Curve", LabelEnd,
            EndObject,
            LAYOUT_AddChild, FxButton(gad, FXID_GLOSSDEF, "Default"),
            CHILD_WeightedWidth, 0,
            CHILD_WeightedHeight, 0,
        EndObject),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, FxRowGroup(fx, gad, FXK_OUTLINE, switchw, HGroupObject,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_AddChild, FxSlider(gad, FXID_OUTLINE, 0, FX_OUTLINE_MAX, 0),
                CHILD_Label, LabelObject, LABEL_Text, "Width", LabelEnd,
                LAYOUT_AddChild, FxColourButton(gad, FXID_OUTLINECOLOUR, m_pens[m_activepen]),
                CHILD_Label, LabelObject, LABEL_Text, "Colour", LabelEnd,
            EndObject,
            LAYOUT_AddChild, FxButton(gad, FXID_OUTLINEDEF, "De_fault"),
            CHILD_WeightedWidth, 0,
            CHILD_WeightedHeight, 0,
        EndObject),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, FxRowGroup(fx, gad, FXK_GLOW, switchw,
            FxOneSlider(gad, FxSlider(gad, FXID_GLOW, 0, FX_GLOW_MAX, 0), FXID_GLOWDEF, "_Default")),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, FxRowGroup(fx, gad, FXK_SHADOW, switchw, HGroupObject,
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
        EndObject),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, FxRowGroup(fx, gad, FXK_OPACITY, switchw, HGroupObject,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_AddChild, FxSlider(gad, FXID_OPACITY, 0, 100, 100),
                LAYOUT_AddChild, gad[FXID_BLEND] = ChooserObject,
                    GA_ID, FXID_BLEND,
                    GA_RelVerify, TRUE,
                    CHOOSER_LabelArray, fxblendnames,
                    CHOOSER_Selected, 0,
                EndObject,
                CHILD_Label, LabelObject, LABEL_Text, "Blend", LabelEnd,
            EndObject,
            LAYOUT_AddChild, FxButton(gad, FXID_OPACITYDEF, "D_efault"),
            CHILD_WeightedWidth, 0,
            CHILD_WeightedHeight, 0,
        EndObject),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddChild, SpaceObject, EndObject,
    EndObject;
    if (list == NULL)
    {
        FxLoose(fx);
        FxFree(fx);
        return;
    }
    memset(&lim, 0, sizeof(lim));
    ILayout->LayoutLimits((struct Gadget *)list, &lim, m_s->RastPort.Font, m_s);
    for (i = 0; i < FXK_NUM; i++)
        FxRow(fx, NULL, i, FALSE);
    fx->pv.zoom = FX_VIEW / (fx->pv.w > fx->pv.h ? fx->pv.w : fx->pv.h);
    /* A smaller view when the window would not fit on the screen: the
       other preview is under it, the effects beside it. */
    while (fx->pv.zoom > 1 && (fx->pv.h * (fx->pv.zoom + 1) + 90 + 2 * m_s->RastPort.TxHeight > m_s->Height ||
        fx->pv.w * fx->pv.zoom + lim.MinWidth + 40 > m_s->Width))
        fx->pv.zoom--;
    if (fx->pv.zoom < 1)
        fx->pv.zoom = 1;
    /* Longer sliders where there is room. */
    listw = m_s->Width - 40 - fx->pv.w * fx->pv.zoom;
    if (listw > lim.MinWidth + 90)
        listw = lim.MinWidth + 90;
    if (listw < lim.MinWidth)
        listw = lim.MinWidth;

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
        WINDOW_Layout, fx->root = VGroupObject,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, VGroupObject,
                    LAYOUT_AddChild, gad[FXID_LAYER] = ChooserObject,
                        GA_ID, FXID_LAYER,
                        GA_RelVerify, TRUE,
                        GA_Disabled, fx->nvis < 2,
                        GA_Underscore, 0,       /* a "_" in the name is just that */
                        CHOOSER_LabelArray, layernames,
                        CHOOSER_Selected, chosen,
                    EndObject,
                    CHILD_Label, LabelObject, LABEL_Text, "Layer", LabelEnd,
                    CHILD_WeightedHeight, 0,
                    LAYOUT_AddChild, list,
                    CHILD_MinWidth, listw,
                    CHILD_MinHeight, lim.MinHeight,
                    LAYOUT_AddChild, HGroupObject,
                        LAYOUT_AddChild, FxImageButton(gad, FXID_UNDO, ToolbarImage(0), "_Undo", "u"),
                        CHILD_WeightedWidth, 0,
                        LAYOUT_AddChild, FxImageButton(gad, FXID_REDO, ToolbarImage(1), "Red_o", "o"),
                        CHILD_WeightedWidth, 0,
                        LAYOUT_AddChild, SpaceObject, EndObject,
                        LAYOUT_AddChild, FxButton(gad, FXID_RESET, "_Reset"),
                    EndObject,
                    CHILD_WeightedHeight, 0,
                EndObject,
                LAYOUT_AddChild, FxPreviewGroup(gad, &renderhook, &fx->pv, TRUE),
                CHILD_WeightedWidth, 0,
            EndObject,
            LAYOUT_AddImage, FxBar(),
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
                    case FXID_BLEND:
                    case FXID_TINT:
                    case FXID_BEVEL:
                    case FXID_BEVELSTRENGTH:
                    case FXID_BEVELANGLE:
                    case FXID_BEVELIN:
                    case FXID_INNER:
                    case FXID_INNERX:
                    case FXID_INNERY:
                    case FXID_INNERSOFT:
                    case FXID_GLOSS:
                    case FXID_GLOSSSIZE:
                    case FXID_GLOSSCURVE:
                    case FXID_HUE:
                    case FXID_SATURATION:
                    case FXID_CONTRAST:
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad);
                        break;
                    case FXID_BRIGHTON:
                    case FXID_GLOWON:
                    case FXID_SHADOWON:
                    case FXID_OUTLINEON:
                    case FXID_OPACITYON:
                    case FXID_TINTON:
                    case FXID_BEVELON:
                    case FXID_COLOURSON:
                    case FXID_INNERON:
                    case FXID_GLOSSON:
                        /* Off on a shared layer: its file's again. */
                        FxGet(fx, gad, &p);
                        FxFileValues(fx, gad, win, &p);
                        FxRows(fx, win, &p);
                        FxPushFx(&fx->layer[fx->sel], &p);
                        fx->pv.dirty = TRUE;
                        break;
                    case FXID_BRIGHTDEF:
                        FxGet(fx, gad, &p);
                        p.p.brightness = 0;
                        FxSet(fx, gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad);
                        break;
                    case FXID_OPACITYDEF:
                        FxGet(fx, gad, &p);
                        p.p.fade = p.p.blend = 0;
                        FxSet(fx, gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad);
                        break;
                    case FXID_TINTDEF:
                        /* None; the colour stays. */
                        FxGet(fx, gad, &p);
                        p.p.tint = 0;
                        FxSet(fx, gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad);
                        break;
                    case FXID_COLOURSDEF:
                        FxGet(fx, gad, &p);
                        p.p.hue = p.p.saturation = p.p.contrast = 0;
                        FxSet(fx, gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad);
                        break;
                    case FXID_BEVELDEF:
                        /* A raised edge, lit from the top left. */
                        FxGet(fx, gad, &p);
                        p.p.bevel = FX_BEVEL_SIZE;
                        p.p.bevelstrength = 75;
                        p.p.bevelangle = p.p.bevelin = 0;
                        FxSet(fx, gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad);
                        break;
                    case FXID_GLOWDEF:
                        /* The look of the AmigaOS 4 selected images. */
                        FxGet(fx, gad, &p);
                        p.p.brightness = fx_default_brightness;
                        p.p.glow = fx_default_glow;
                        p.on |= LFX_BRIGHT | LFX_GLOW;
                        FxSet(fx, gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad);
                        break;
                    case FXID_SHADOWCOLOUR:
                    case FXID_OUTLINECOLOUR:
                    case FXID_TINTCOLOUR:
                    case FXID_INNERCOLOUR:
                        /* The chosen layer's shadow, outline, tint or inner
                           shadow colour, chosen in the colour window (it becomes the
                           current colour too): an undo step of that
                           layer. */
                        if (ColourWindow(fxwin))
                        {
                            struct FxLayer *l = &fx->layer[fx->sel];
                            int id = result & WMHI_GADGETMASK;
                            uint32_t c = (uint32_t)(m_red & 0xFF) << 16 | (uint32_t)(m_green & 0xFF) << 8 | (uint32_t)(m_blue & 0xFF);

                            FxGet(fx, gad, &p);
                            if (id == FXID_OUTLINECOLOUR)
                                p.p.outlinecolor = c;
                            else if (id == FXID_TINTCOLOUR)
                                p.p.tintcolor = c;
                            else if (id == FXID_INNERCOLOUR)
                                p.p.innercolor = c;
                            else
                                p.p.shadowcolor = c;
                            FxPushFx(l, &p);
                            FxSet(fx, gad, win, &p);
                            fx->pv.dirty = TRUE;
                        }
                        break;
                    case FXID_GLOSSDEF:
                        /* Over the upper half, curved down. */
                        FxGet(fx, gad, &p);
                        p.p.gloss = 60;
                        p.p.glosssize = FX_GLOSS_SIZE;
                        p.p.glosscurve = FX_GLOSS_CURVE;
                        FxSet(fx, gad, win, &p);
                        fx->pv.dirty = TRUE;
                        FxPush(fx, gad);
                        break;
                    case FXID_INNERDEF:
                        /* A black one from the top left. The colour goes
                           into the history first, as the outline's. */
                        FxGet(fx, gad, &p);
                        p.p.inner = 75;
                        p.p.innerx = p.p.innery = FX_INNER_MOVE;
                        p.p.innersoft = FX_INNER_SOFT;
                        p.p.innercolor = 0x000000;
                        FxSet(fx, gad, win, &p);
                        FxPushFx(&fx->layer[fx->sel], &p);
                        fx->pv.dirty = TRUE;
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
                                FxPush(fx, gad);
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
                        p.p.outline = p.p.fade = p.p.blend = p.p.tint = 0;
                        p.p.bevel = FX_BEVEL_SIZE;
                        p.p.bevelstrength = p.p.bevelangle = p.p.bevelin = 0;
                        p.p.hue = p.p.saturation = p.p.contrast = 0;
                        p.p.inner = p.p.innerx = p.p.innery = p.p.innersoft = 0;
                        FxInnerStart(&p);
                        p.p.glosssize = 0;
                        FxGlossStart(&p);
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
                        FxGet(fx, gad, &p);
                        if (Ask(win, LayerFxBlend(&p) ? "This will apply the effects to the image data for this layer.\n"
                            "Its blend mode stays a setting: it goes by the layers below." :
                            "This will apply the effects to the image data for this layer.",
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
    /* Without a window the list went with it, or was never in it. */
    if (fxwin != NULL)
        IIntuition->DisposeObject(fxwin);
    FxLoose(fx);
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
            /* The colour a tint never set started with (not one chosen
               for it, or stored before). */
            else if (!(f.on & LFX_TINT) && f.p.tint == 0 && f.p.tintcolor == fx->color && was->p.tintcolor != l->orig.p.tintcolor)
                f.p.tintcolor = 0;
            /* Nor the width a bevel starts with when that is all of it. */
            if (!(f.on & LFX_BEVEL) && f.p.bevel == FX_BEVEL_SIZE && f.p.bevelstrength == 0 && f.p.bevelangle == 0 && f.p.bevelin == 0)
                f.p.bevel = 0;
            /* Nor where an inner shadow or a gloss starts. */
            if (!(f.on & LFX_INNER) && f.p.inner == 0 && f.p.innerx == FX_INNER_MOVE && f.p.innery == FX_INNER_MOVE &&
                f.p.innersoft == FX_INNER_SOFT)
                f.p.innerx = f.p.innery = f.p.innersoft = 0;
            if (!(f.on & LFX_GLOSS) && f.p.gloss == 0 && f.p.glosssize == FX_GLOSS_SIZE && f.p.glosscurve == FX_GLOSS_CURVE)
                f.p.glosssize = f.p.glosscurve = 0;
            /* Nothing at all: stored as none, so that the project file
               needs no effects for it. */
            if (!LayerFxStored(&f) || (f.on == 0 && f.p.brightness == 0 && f.p.glow == 0 &&
                f.p.shadowx == 0 && f.p.shadowy == 0 && f.p.shadowsoft == 0 && f.p.outline == 0 && f.p.fade == 0 && f.p.blend == 0 && f.p.tint == 0 &&
                f.p.bevel == 0 && f.p.bevelstrength == 0 && f.p.bevelangle == 0 && f.p.bevelin == 0 &&
                f.p.hue == 0 && f.p.saturation == 0 && f.p.contrast == 0 &&
                f.p.inner == 0 && f.p.innerx == 0 && f.p.innery == 0 && f.p.innersoft == 0 &&
                f.p.gloss == 0 && f.p.glosssize == 0 && f.p.glosscurve == 0))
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
