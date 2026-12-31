/* The Transform window: size, rotation, flips, skew, perspective and
   moves of the layers of the image you edit, about a centre shown as a
   marker that can be dragged, shown live, with its own undo/redo. Each
   change is a row with a switch, laid out as the Effects window's: its
   values are in the window while it is on. Modal to the main window. Unlike the effects, these are written into the pixels on Use,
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
#include <proto/layout.h>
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
    TFID_ANGLEDEF, TFID_SKEWX, TFID_SKEWY, TFID_SKEWDEF, TFID_PERSPX, TFID_PERSPY, TFID_PERSPDEF,
    TFID_SIZENUM, TFID_ANGLENUM, TFID_SHARP,
    TFID_ON,                /* the rows' switches: TFID_ON + TFK_... */
    TFID_COUNT = TFID_ON + 6
};

/* The rows, in the window's order. */
enum {TFK_SIZE, TFK_ROTATE, TFK_FLIP, TFK_SKEW, TFK_PERSP, TFK_MOVE, TFK_NUM};
static const char *const tfname[TFK_NUM] = {"Size (%)", "Rotate", "Flip", "Skew", "Perspective", "Move"};

/* The settings: all the rows' values and which rows are on (bits
   1 << TFK_...). One that is off keeps its values. */
struct TfXf
{
    struct FxXform v;
    int on;
};

#define TF_HISTORY 64

struct TfLayer
{
    uint32_t *src;          /* the layer as it is, 256 pixels per row */
    uint32_t *dst;          /* transformed; NULL until it has a change */
    struct TfXf hist[TF_HISTORY];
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
    struct TfXf cur;        /* the chosen layer's settings: the gadgets'
                               values and the centre and move */
    BOOL whole;             /* Whole icon: every own layer with `all` */
    struct TfLayer all;     /* the whole icon's settings and undo (no pixels) */
    uint32_t *flat;         /* the own layers as they are (hidden ones too),
                               together: Default for the whole icon */
    /* Each row: its switch, and beside it its values (on) or nothing
       (off); the two are not disposed with the row. */
    Object *root, *row[TFK_NUM], *opt[TFK_NUM], *none[TFK_NUM];
    BOOL open[TFK_NUM];     /* the values are in the row */
    /* Size and angle have a slider and a number field: where the two
       were set to, so that whichever the user changed is seen. */
    int slid[2], num[2];
};

/* The settings and undo the gadgets show: the chosen layer's, or the
   whole icon's. */
static struct TfLayer *TfHist(struct TfState *tf)
{
    return tf->whole ? &tf->all : &tf->layer[tf->sel];
}

/* The change that settings make: that of the rows that are on. */
static struct FxXform TfDone(const struct TfXf *s)
{
    struct FxXform t, o = s->v;

    FxXformReset(&t);
    t.cx2 = o.cx2;
    t.cy2 = o.cy2;
    t.sharp = o.sharp;
    if (s->on & 1 << TFK_SIZE)
        t.size = o.size;
    if (s->on & 1 << TFK_ROTATE)
        t.angle = o.angle;
    if (s->on & 1 << TFK_FLIP)
    {
        t.flipx = o.flipx;
        t.flipy = o.flipy;
    }
    if (s->on & 1 << TFK_SKEW)
    {
        t.skewx = o.skewx;
        t.skewy = o.skewy;
    }
    if (s->on & 1 << TFK_PERSP)
    {
        t.perspx = o.perspx;
        t.perspy = o.perspy;
    }
    if (s->on & 1 << TFK_MOVE)
    {
        t.dx = o.dx;
        t.dy = o.dy;
    }
    return t;
}

static void TfReset(struct TfXf *s)
{
    memset(s, 0, sizeof(*s));
    FxXformReset(&s->v);
}

static BOOL TfChanged(const struct TfXf *s)
{
    struct FxXform t = TfDone(s);

    return FxXformChanges(&t) != 0;
}

/* A text layer that these settings leave as text (else its pixels are
   changed, and it is no text any more). */
static BOOL TfAsText(const struct TfLayer *l, const struct TfXf *s)
{
    struct FxXform t = TfDone(s);

    return l->text != NULL && !FxXformWarps(&t);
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
static BOOL TfRun(struct TfState *tf, struct TfLayer *l, const struct TfXf *s)
{
    struct FxXform t = TfDone(s);

    l->shown = FALSE;
    if (!FxXformChanges(&t))
        return TRUE;
    if (l->dst == NULL && (l->dst = (uint32_t *)calloc(256 * 256, 4)) == NULL)
        return FALSE;
    /* The pixels beyond the icon's size (kept for a larger size again)
       stay as they are: only w x h is transformed. */
    memcpy(l->dst, l->src, 256 * 256 * 4);
    /* A text is drawn again with the change: sharp at any angle.
       Without its font it stays as it is (Use leaves it so). A skew or
       a perspective changes its pixels instead. */
    if (l->text != NULL && !FxXformWarps(&t))
    {
        *l->tout = *l->text;
        TextXformFx(l->tout, &t, tf->pv.w, tf->pv.h);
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
    FxTransform(l->src, l->dst, tf->pv.w, tf->pv.h, 256, &t);
    return l->shown = TRUE;
}

static int TfLevel(Object *gad)
{
    uint32 v = 0;

    IIntuition->GetAttr(SLIDER_Level, gad, &v);
    return (int32)v;
}

static BOOL TfChecked(Object *gad)
{
    uint32 v = 0;

    IIntuition->GetAttr(GA_Selected, gad, &v);
    return v != 0;
}

static int TfNumber(Object *gad)
{
    uint32 v = 0;

    IIntuition->GetAttr(INTEGER_Number, gad, &v);
    return (int32)v;
}

static int TfIn(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* A value with a slider and a number field (i: 0 size, 1 angle), v
   until now: the one of the two that was changed since they were set
   (a number may be typed and not confirmed yet). */
static int TfValue(struct TfState *tf, int i, Object *slider, Object *field, int v, int lo, int hi)
{
    int level = TfLevel(slider), n = TfNumber(field);

    if (level != tf->slid[i])
    {
        tf->slid[i] = level;
        tf->num[i] = n;     /* a number typed before is dropped */
        return level;
    }
    return n != tf->num[i] ? TfIn(n, lo, hi) : v;
}

/* The chosen layer's settings: the centre and move, and the gadgets. */
static void TfGet(struct TfState *tf, Object **gad, struct TfXf *t)
{
    uint32 k = 0;

    tf->cur.v.size = TfValue(tf, 0, gad[TFID_SIZE], gad[TFID_SIZENUM], tf->cur.v.size, FX_XFSIZE_MIN, FX_XFSIZE_MAX);
    tf->cur.v.angle = TfValue(tf, 1, gad[TFID_ANGLE], gad[TFID_ANGLENUM], tf->cur.v.angle, -FX_ANGLE_MAX + 1, FX_ANGLE_MAX);
    *t = tf->cur;
    IIntuition->GetAttr(CHOOSER_Selected, gad[TFID_SHARP], &k);
    t->v.sharp = k == 1;
    t->v.flipx = TfChecked(gad[TFID_FLIPX]);
    t->v.flipy = TfChecked(gad[TFID_FLIPY]);
    t->v.skewx = TfLevel(gad[TFID_SKEWX]);
    t->v.skewy = TfLevel(gad[TFID_SKEWY]);
    t->v.perspx = TfLevel(gad[TFID_PERSPX]);
    t->v.perspy = TfLevel(gad[TFID_PERSPY]);
    t->on = 0;
    for (int k = 0; k < TFK_NUM; k++)
        if (TfChecked(gad[TFID_ON + k]))
            t->on |= 1 << k;
}

/* The marker where the centre is after the move: the point that stays. */
static void TfMarker(struct TfState *tf)
{
    struct FxXform t = TfDone(&tf->cur);

    tf->pv.markx2 = (t.cx2 == FX_MIDDLE ? tf->pv.w : t.cx2) + 2 * t.dx;
    tf->pv.marky2 = (t.cy2 == FX_MIDDLE ? tf->pv.h : t.cy2) + 2 * t.dy;
}

/* Changes a gadget among a row's values: drawn only while they are in
   the window. */
static void TfAttr(struct TfState *tf, Object *gad, struct Window *win, int kind, uint32 tag, uint32 value)
{
    if (tf->open[kind])
        IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad, win, NULL, tag, value, TAG_DONE);
    else
        IIntuition->SetAttrs(gad, tag, value, TAG_DONE);
}

static void TfRow(struct TfState *tf, struct Window *win, int k, BOOL open)
{
    if (tf->open[k] == open)
        return;
    FxSwap(tf->row[k], win, open ? tf->none[k] : tf->opt[k], open ? tf->opt[k] : tf->none[k]);
    tf->open[k] = open;
}

/* The values of the rows that are on into the window. */
static void TfRows(struct TfState *tf, struct Window *win, int on)
{
    BOOL changed = FALSE;

    for (int k = 0; k < TFK_NUM; k++)
        if (((on & 1 << k) != 0) != (tf->open[k] != FALSE))
        {
            TfRow(tf, win, k, (on & 1 << k) != 0);
            changed = TRUE;
        }
    if (changed)
        ILayout->RethinkLayout((struct Gadget *)tf->root, win, NULL, TRUE);
}

/* The number fields show the values (while a slider is dragged too). */
static void TfNumbers(struct TfState *tf, Object **gad, struct Window *win, const struct TfXf *t)
{
    if (TfNumber(gad[TFID_SIZENUM]) != t->v.size)
        TfAttr(tf, gad[TFID_SIZENUM], win, TFK_SIZE, INTEGER_Number, t->v.size);
    if (TfNumber(gad[TFID_ANGLENUM]) != t->v.angle)
        TfAttr(tf, gad[TFID_ANGLENUM], win, TFK_ROTATE, INTEGER_Number, t->v.angle);
    tf->num[0] = t->v.size;
    tf->num[1] = t->v.angle;
}

static void TfSet(struct TfState *tf, Object **gad, struct Window *win, const struct TfXf *t)
{
    tf->cur = *t;
    TfMarker(tf);
    /* A size beyond the slider's rests at its end. */
    tf->slid[0] = TfIn(t->v.size, FX_SIZE_MIN, FX_SIZE_MAX);
    tf->slid[1] = t->v.angle;
    TfAttr(tf, gad[TFID_SIZE], win, TFK_SIZE, SLIDER_Level, tf->slid[0]);
    TfAttr(tf, gad[TFID_ANGLE], win, TFK_ROTATE, SLIDER_Level, tf->slid[1]);
    TfNumbers(tf, gad, win, t);
    IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[TFID_SHARP], win, NULL, CHOOSER_Selected, t->v.sharp ? 1 : 0, TAG_DONE);
    TfAttr(tf, gad[TFID_FLIPX], win, TFK_FLIP, GA_Selected, t->v.flipx);
    TfAttr(tf, gad[TFID_FLIPY], win, TFK_FLIP, GA_Selected, t->v.flipy);
    TfAttr(tf, gad[TFID_SKEWX], win, TFK_SKEW, SLIDER_Level, t->v.skewx);
    TfAttr(tf, gad[TFID_SKEWY], win, TFK_SKEW, SLIDER_Level, t->v.skewy);
    TfAttr(tf, gad[TFID_PERSPX], win, TFK_PERSP, SLIDER_Level, t->v.perspx);
    TfAttr(tf, gad[TFID_PERSPY], win, TFK_PERSP, SLIDER_Level, t->v.perspy);
    for (int k = 0; k < TFK_NUM; k++)
        IIntuition->RefreshSetGadgetAttrs((struct Gadget *)gad[TFID_ON + k], win, NULL,
            GA_Selected, (t->on & 1 << k) != 0, TAG_DONE);
    TfRows(tf, win, t->on);
}

/* The chosen layer with the gadgets' values (unchanged when out of
   memory), or every visible own layer for the whole icon, and the
   picture. */
static void TfShow(struct TfState *tf, Object **gad, struct Window *win)
{
    struct TfXf t;
    int i;

    TfGet(tf, gad, &t);
    TfNumbers(tf, gad, win, &t);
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
    struct TfXf t;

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

/* One row: its switch and its values. */
static Object *TfRowGroup(struct TfState *tf, Object **gad, int k, int switchw, Object *opt)
{
    tf->opt[k] = opt;
    tf->none[k] = SpaceObject,
        GA_ReadOnly, TRUE,
    EndObject;
    tf->open[k] = TRUE;
    if (opt == NULL || tf->none[k] == NULL)
        return NULL;
    return tf->row[k] = HGroupObject,
        LAYOUT_AddChild, FxCheckBox(gad, TFID_ON + k, tfname[k]),
        CHILD_WeightedWidth, 0,
        CHILD_WeightedHeight, 0,
        CHILD_MinWidth, switchw,
        LAYOUT_AddChild, opt,
        CHILD_NoDispose, TRUE,
    EndObject;
}

/* A row's values with a Default button beside them. */
static Object *TfWithDefault(Object **gad, Object *values, int def, const char *text)
{
    return HGroupObject,
        LAYOUT_AddChild, values,
        LAYOUT_AddChild, FxButton(gad, def, text),
        CHILD_WeightedWidth, 0,
        CHILD_WeightedHeight, 0,
    EndObject;
}

/* A slider with a number field beside it, which shows its value and
   takes larger and smaller ones (lo to hi). */
static Object *TfWithNumber(Object **gad, int id, int min, int max, int num, int lo, int hi, int v)
{
    return HGroupObject,
        LAYOUT_AddChild, gad[id] = SliderObject,
            GA_ID, id,
            GA_RelVerify, TRUE,
            ICA_TARGET, ICTARGET_IDCMP,
            SLIDER_Min, min,
            SLIDER_Max, max,
            SLIDER_Level, v,
            SLIDER_Orientation, SORIENT_HORIZ,
        EndObject,
        LAYOUT_AddChild, gad[num] = IntegerObject,
            GA_ID, num,
            GA_RelVerify, TRUE,
            INTEGER_Minimum, lo,
            INTEGER_Maximum, hi,
            INTEGER_Number, v,
            INTEGER_MaxChars, 4,
            INTEGER_MinVisible, 4,
        EndObject,
        CHILD_WeightedWidth, 0,
    EndObject;
}

/* Two sliders, horizontal and vertical. */
static Object *TfTwo(Object **gad, int idx, int idy, int max)
{
    return VGroupObject,
        LAYOUT_AddChild, FxSlider(gad, idx, -max, max, 0),
        CHILD_Label, LabelObject, LABEL_Text, "Horizontal", LabelEnd,
        LAYOUT_AddChild, FxSlider(gad, idy, -max, max, 0),
        CHILD_Label, LabelObject, LABEL_Text, "Vertical", LabelEnd,
    EndObject;
}

/* The objects that no layout disposes. */
static void TfLoose(struct TfState *tf)
{
    for (int k = 0; k < TFK_NUM; k++)
    {
        if (tf->opt[k] != NULL)
            IIntuition->DisposeObject(tf->opt[k]);
        if (tf->none[k] != NULL)
            IIntuition->DisposeObject(tf->none[k]);
    }
}

/* A key of a button in a row that is closed: the row opens with that
   change alone. FALSE: not one of them (an open row's buttons take
   their keys themselves). */
static BOOL TfKey(struct TfState *tf, int key, struct TfXf *t)
{
    switch (key)
    {
    case 'l': case 'L':
    case 'i': case 'I':
    case 'h': case 'H':
        if (tf->open[TFK_ROTATE])
            return FALSE;
        t->v.angle = (key | 32) == 'l' ? -90 : ((key | 32) == 'i' ? 90 : 180);
        t->on |= 1 << TFK_ROTATE;
        return TRUE;
    case 'z': case 'Z':
    case 'v': case 'V':
        if (tf->open[TFK_FLIP])
            return FALSE;
        t->v.flipx = (key | 32) == 'z';
        t->v.flipy = (key | 32) == 'v';
        t->on |= 1 << TFK_FLIP;
        return TRUE;
    }
    return FALSE;
}

void CGUI :: Transform()
{
    struct Hook renderhook = {{NULL, NULL}, (HOOKFUNC)FxRenderFunc, NULL, NULL};
    struct Hook idcmphook = {{NULL, NULL}, (HOOKFUNC)FxIdcmpFunc, NULL, NULL};
    struct RenderInfo ri = {NULL, 256 * 4, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    struct TfState *tf;
    struct Window *mainwin, *win;
    Object *gad[TFID_COUNT], *tfwin, *list;
    struct LayoutLimits lim;
    int switchw = 0, listw;
    struct TfXf t;
    uint32 sigmask, result, use = FALSE;
    uint16 code;
    BOOL done = FALSE;
    int i;
    STRPTR layernames[MAXLAYERS + 1];
    static CONST_STRPTR scopes[] = {"Chosen layer", "Whole icon", NULL};
    static CONST_STRPTR scalings[] = {"Smooth", "Sharp pixels", NULL};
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
        TfReset(&l->hist[0]);
        if (!l->locked)
            for (int k = 0; k < 256 * 256; k++)
                tf->flat[k] = OverPixel(tf->flat[k], l->src[k]);
    }
    TfReset(&tf->all.hist[0]);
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
    TfReset(&tf->cur);
    tf->slid[0] = tf->num[0] = tf->cur.v.size;
    tf->slid[1] = tf->num[1] = tf->cur.v.angle;
    tf->pv.marker = TRUE;
    TfMarker(tf);
    TfStack(tf);
    TfCompose(tf);
    renderhook.h_Data = tf;
    idcmphook.h_Data = tf;
    memset(gad, 0, sizeof(gad));
    /* The rows, each with its values: so the list is as large as it can
       get, and the window keeps that size (as in the Effects window). */
    for (i = 0; i < TFK_NUM; i++)
    {
        int tw = (int)IGraphics->TextLength(&m_s->RastPort, tfname[i], strlen(tfname[i]));

        if (tw > switchw)
            switchw = tw;
    }
    switchw += m_s->RastPort.TxHeight + 24;
    list = VGroupObject,
        LAYOUT_AddChild, TfRowGroup(tf, gad, TFK_SIZE, switchw, TfWithDefault(gad,
            TfWithNumber(gad, TFID_SIZE, FX_SIZE_MIN, FX_SIZE_MAX, TFID_SIZENUM, FX_XFSIZE_MIN, FX_XFSIZE_MAX, 100), TFID_SIZEDEF, "_Default")),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, TfRowGroup(tf, gad, TFK_ROTATE, switchw, TfWithDefault(gad, VGroupObject,
            LAYOUT_AddChild, TfWithNumber(gad, TFID_ANGLE, -FX_ANGLE_MAX + 1, FX_ANGLE_MAX,
                TFID_ANGLENUM, -FX_ANGLE_MAX + 1, FX_ANGLE_MAX, 0),
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_EvenSize, TRUE,
                LAYOUT_AddChild, FxImageButton(gad, TFID_LEFT, ToolbarImage(6), "_Left", "l"),
                LAYOUT_AddChild, FxImageButton(gad, TFID_RIGHT, ToolbarImage(7), "R_ight", "i"),
                LAYOUT_AddChild, FxImageButton(gad, TFID_HALF, ToolbarImage(8), "_Half turn", "h"),
            EndObject,
        EndObject, TFID_ANGLEDEF, "D_efault")),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, TfRowGroup(tf, gad, TFK_FLIP, switchw, HGroupObject,
            LAYOUT_AddChild, FxCheckBox(gad, TFID_FLIPX, "Hori_zontally"),
            LAYOUT_AddChild, FxCheckBox(gad, TFID_FLIPY, "_Vertically"),
        EndObject),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, TfRowGroup(tf, gad, TFK_SKEW, switchw, TfWithDefault(gad,
            TfTwo(gad, TFID_SKEWX, TFID_SKEWY, FX_SKEW_MAX), TFID_SKEWDEF, "De_fault")),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, TfRowGroup(tf, gad, TFK_PERSP, switchw, TfWithDefault(gad,
            TfTwo(gad, TFID_PERSPX, TFID_PERSPY, FX_PERSP_MAX), TFID_PERSPDEF, "Def_ault")),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddImage, FxBar(),
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, TfRowGroup(tf, gad, TFK_MOVE, switchw, HGroupObject,
            LAYOUT_AddChild, FxImageButton(gad, TFID_UP, ToolbarImage(2), "Up", NULL),
            CHILD_WeightedWidth, 0,
            LAYOUT_AddChild, FxImageButton(gad, TFID_DOWN, ToolbarImage(3), "Down", NULL),
            CHILD_WeightedWidth, 0,
            LAYOUT_AddChild, FxImageButton(gad, TFID_MOVELEFT, ToolbarImage(4), "Left", NULL),
            CHILD_WeightedWidth, 0,
            LAYOUT_AddChild, FxImageButton(gad, TFID_MOVERIGHT, ToolbarImage(5), "Right", NULL),
            CHILD_WeightedWidth, 0,
            LAYOUT_AddChild, SpaceObject, EndObject,
        EndObject),
        CHILD_WeightedHeight, 0,
        CHILD_CacheDomain, FALSE,
        LAYOUT_AddChild, SpaceObject, EndObject,
    EndObject;
    if (list == NULL)
    {
        TfLoose(tf);
        TfFree(tf);
        return;
    }
    memset(&lim, 0, sizeof(lim));
    ILayout->LayoutLimits((struct Gadget *)list, &lim, m_s->RastPort.Font, m_s);
    for (i = 0; i < TFK_NUM; i++)
        TfRow(tf, NULL, i, FALSE);
    tf->pv.zoom = FxZoom(&tf->pv, m_s, lim.MinWidth, &listw);

    tfwin = WindowObject,
        WA_Title, "Transform",
        WA_ScreenTitle, "32BitIconEd",
        ScreenTag(), m_s,
        WA_CloseGadget, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar, TRUE,
        WA_Activate, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_IDCMPUPDATE | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_INACTIVEWINDOW | IDCMP_VANILLAKEY,
        WA_ReportMouse, TRUE,
        WINDOW_IDCMPHook, &idcmphook,
        WINDOW_IDCMPHookBits, IDCMP_IDCMPUPDATE,
        WINDOW_RefWindow, mainwin,
        WINDOW_Position, WPOS_CENTERWINDOW,
        WINDOW_Layout, tf->root = VGroupObject,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, VGroupObject,
                    LAYOUT_AddChild, VGroupObject,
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
                        LAYOUT_AddChild, gad[TFID_SHARP] = ChooserObject,
                            GA_ID, TFID_SHARP,
                            GA_RelVerify, TRUE,
                            CHOOSER_LabelArray, scalings,
                            CHOOSER_Selected, 0,
                        EndObject,
                        CHILD_Label, LabelObject, LABEL_Text, "Scaling", LabelEnd,
                    EndObject,
                    CHILD_WeightedHeight, 0,
                    LAYOUT_AddImage, FxBar(),
                    CHILD_WeightedHeight, 0,
                    LAYOUT_AddChild, list,
                    CHILD_MinWidth, listw,
                    CHILD_MinHeight, lim.MinHeight,
                    LAYOUT_AddChild, HGroupObject,
                        LAYOUT_AddChild, FxImageButton(gad, TFID_UNDO, ToolbarImage(0), "_Undo", "u"),
                        CHILD_WeightedWidth, 0,
                        LAYOUT_AddChild, FxImageButton(gad, TFID_REDO, ToolbarImage(1), "Red_o", "o"),
                        CHILD_WeightedWidth, 0,
                        LAYOUT_AddChild, SpaceObject, EndObject,
                        LAYOUT_AddChild, FxButton(gad, TFID_RESET, "_Reset"),
                    EndObject,
                    CHILD_WeightedHeight, 0,
                EndObject,
                LAYOUT_AddChild, FxPreviewGroup(gad, &renderhook, &tf->pv, VGroupObject,
                    LAYOUT_AddChild, HGroupObject,
                        LAYOUT_AddChild, FxImageButton(gad, TFID_CENTRE, ToolbarImage(9), "Cen_tre", "t"),
                        CHILD_WeightedWidth, 0,
                        LAYOUT_AddChild, VGroupObject,      /* the text beside the middle of the button */
                            LAYOUT_AddChild, SpaceObject, EndObject,
                            LAYOUT_AddImage, LabelObject, LABEL_Text, "Marker _to the middle", LabelEnd,
                            CHILD_WeightedHeight, 0,
                            LAYOUT_AddChild, SpaceObject, EndObject,
                        EndObject,
                        CHILD_WeightedWidth, 0,
                        LAYOUT_AddChild, SpaceObject, EndObject,
                    EndObject,
                    CHILD_WeightedHeight, 0,
                    LAYOUT_AddChild, SpaceObject, EndObject,
                EndObject),
                CHILD_WeightedWidth, 0,
            EndObject,
            LAYOUT_AddImage, FxBar(),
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
                        struct FxXform now = TfDone(&tf->cur);
                        int cx2 = x2 - 2 * now.dx, cy2 = y2 - 2 * now.dy;

                        if (cx2 == tf->pv.w) cx2 = FX_MIDDLE;
                        if (cy2 == tf->pv.h) cy2 = FX_MIDDLE;
                        if (cx2 != tf->cur.v.cx2 || cy2 != tf->cur.v.cy2)
                        {
                            tf->cur.v.cx2 = cx2;
                            tf->cur.v.cy2 = cy2;
                            TfMarker(tf);
                            tf->pv.dirty = TRUE;
                        }
                    }
                    break;
                case WMHI_VANILLAKEY:
                    TfGet(tf, gad, &t);
                    if (TfKey(tf, (int)(result & WMHI_KEYMASK), &t))
                    {
                        TfSet(tf, gad, win, &t);
                        tf->pv.dirty = TRUE;
                        TfPush(tf, gad);
                        TfUndoButtons(tf, gad, win);
                    }
                    break;
                case WMHI_GADGETUP:
                    switch (result & WMHI_GADGETMASK)
                    {
                    case TFID_ON + TFK_SIZE:
                    case TFID_ON + TFK_ROTATE:
                    case TFID_ON + TFK_FLIP:
                    case TFID_ON + TFK_SKEW:
                    case TFID_ON + TFK_PERSP:
                    case TFID_ON + TFK_MOVE:
                        /* The marker goes back with a move that is off. */
                        TfGet(tf, gad, &t);
                        TfSet(tf, gad, win, &t);
                        tf->pv.dirty = TRUE;
                        TfPush(tf, gad);
                        break;
                    case TFID_ANGLEDEF:
                    case TFID_SKEWDEF:
                    case TFID_PERSPDEF:
                        {
                            uint32 id = result & WMHI_GADGETMASK;

                            TfGet(tf, gad, &t);
                            if (id == TFID_ANGLEDEF)
                                t.v.angle = 0;
                            else if (id == TFID_SKEWDEF)
                                t.v.skewx = t.v.skewy = 0;
                            else
                                t.v.perspx = t.v.perspy = 0;
                            TfSet(tf, gad, win, &t);
                            tf->pv.dirty = TRUE;
                            TfPush(tf, gad);
                        }
                        break;
                    case TFID_SKEWX:
                    case TFID_SKEWY:
                    case TFID_PERSPX:
                    case TFID_PERSPY:
                    case TFID_SIZE:
                    case TFID_ANGLE:
                    case TFID_FLIPX:
                    case TFID_FLIPY:
                    case TFID_SHARP:
                        tf->pv.dirty = TRUE;
                        TfPush(tf, gad);
                        break;
                    case TFID_SIZENUM:
                    case TFID_ANGLENUM:
                        /* The slider follows. */
                        TfGet(tf, gad, &t);
                        TfSet(tf, gad, win, &t);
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
                            t.v.size = FxDefaultSize(tf->whole ? tf->flat : l->src, tf->pv.w, tf->pv.h, 256,
                                fx_default_glow + room);
                        }
                        if (t.v.size == 100)
                            t.v.size = 90;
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
                            t.v.angle = TfTurn(t.v.angle, id == TFID_LEFT ? -90 : (id == TFID_RIGHT ? 90 : 180));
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
                            if (id == TFID_UP) t.v.dy--;
                            else if (id == TFID_DOWN) t.v.dy++;
                            else if (id == TFID_MOVELEFT) t.v.dx--;
                            else t.v.dx++;
                            if (t.v.dx >= -tf->pv.w && t.v.dx <= tf->pv.w && t.v.dy >= -tf->pv.h && t.v.dy <= tf->pv.h)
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
                        t.v.cx2 = FX_MIDDLE;
                        t.v.cy2 = FX_MIDDLE;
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
                        TfReset(&t);
                        TfSet(tf, gad, win, &t);
                        tf->pv.dirty = TRUE;
                        TfPush(tf, gad);
                        break;
                    case TFID_USE:
                        {
                            BOOL any = FALSE, pixels = FALSE;    /* a text becomes pixels */

                            TfGet(tf, gad, &l->hist[l->pos]);
                            both = tf->whole && TfChecked(gad[TFID_BOTH]) && !m_proj->IsImage();
                            if (tf->whole)
                            {
                                struct FxXform now = TfDone(&tf->all.hist[tf->all.pos]);

                                any = FxXformChanges(&now) != 0;
                                if (FxXformWarps(&now))
                                    for (i = 0; i < tf->n; i++)
                                        if (!tf->layer[i].locked &&
                                            (m_proj->IsText(i, m_state) || (both && m_proj->IsText(i, m_state ^ 1))))
                                            pixels = TRUE;
                            }
                            else
                                for (i = 0; i < tf->n; i++)
                                    if (!tf->layer[i].hidden && !tf->layer[i].locked && TfChanged(&tf->layer[i].hist[tf->layer[i].pos]))
                                    {
                                        any = TRUE;
                                        if (tf->layer[i].text != NULL && !TfAsText(&tf->layer[i], &tf->layer[i].hist[tf->layer[i].pos]))
                                            pixels = TRUE;
                                    }
                            if (any)
                            {
                                struct EasyStruct es =
                                {
                                    sizeof(struct EasyStruct), 0, "32BitIconEd",
                                    "Are you sure? This replaces the pixels of\n"
                                    "the layers; pixels moved outside the icon\n"
                                    "are lost. Undo takes each layer back.%s", "Transform|Cancel"
                                };
                                struct EasyStruct eswhole =
                                {
                                    sizeof(struct EasyStruct), 0, "32BitIconEd",
                                    "Are you sure? This replaces the pixels of\n"
                                    "every layer of the %s, hidden ones too%s.\n"
                                    "Pixels moved outside it are lost; Undo\n"
                                    "takes each layer back.%s%s", "Transform|Cancel"
                                };
                                const char *textnote = pixels ?
                                    "\n\nSkew and perspective make a text layer pixels:\n"
                                    "its text can then not be edited any more." : "";

                                if (tf->whole ? IIntuition->EasyRequest(win, &eswhole, 0,
                                        m_proj->IsImage() ? "picture" : "icon",
                                        m_proj->IsImage() ? "" : both ? ",\nin both images" :
                                        (m_state ? ",\nin the selected image" : ",\nin the normal image"),
                                        anylocked ? "\nShared layers are left as they are." : "", textnote) == 0 :
                                    IIntuition->EasyRequest(win, &es, 0, textnote) == 0)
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
    TfLoose(tf);
    if (use)
    {
        /* Each changed layer in turn, as its own undo step; then the layer
           that was current before. */
        int cur = m_proj->GetCurLayer();
        BOOL ok = TRUE, otherfailed = FALSE, nofont = FALSE;

        for (i = 0; i < tf->n && ok; i++)
            if (!tf->layer[i].locked && (tf->whole || (!tf->layer[i].hidden && TfChanged(&tf->layer[i].hist[tf->layer[i].pos]))))
            {
                const struct TfXf *s = tf->whole ? &tf->all.hist[tf->all.pos] : &tf->layer[i].hist[tf->layer[i].pos];
                BOOL astext = TfAsText(&tf->layer[i], s);

                SelectLayer(i);
                /* A text layer keeps being text: its text changes; but
                   not with a skew or a perspective. */
                if (astext && !tf->layer[i].nofont)
                {
                    if (tf->layer[i].shown)
                    {
                        int err = StoreText(m_state, tf->layer[i].tout);

                        ok = err != 2;
                        nofont |= err == 1;
                    }
                }
                else if (astext)
                    nofont = TRUE;
                else if (!m_proj->IsText(i, m_state))
                    ok = ApplyImage((const uint32 *)tf->layer[i].dst);
                else if ((ok = StoreText(m_state, NULL, FALSE) == 0) &&     /* no text any more, in one step */
                    !(ok = ApplyImage((const uint32 *)tf->layer[i].dst)))
                {
                    StoreCheckpoint();
                    Undo();     /* text again */
                }
            }
        if (ok && both)
        {
            /* The other image the same way, each layer as its own undo
               step there, written as Merge down does. */
            int other = m_state ^ 1, oldstate = m_state, oldalpha;
            struct FxXform now = TfDone(&tf->all.hist[tf->all.pos]);

            IGraphics->InitRastPort(&rp);
            for (i = 0; i < tf->n && ok; i++)
                if (!tf->layer[i].locked && m_proj->IsText(i, other) && !FxXformWarps(&now))
                {
                    struct TextParams t2 = *m_proj->GetLayer(i)->text[other];
                    int err;

                    TextXformFx(&t2, &now, tf->pv.w, tf->pv.h);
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
                    FxTransform(tf->layer[i].src, tf->layer[i].dst, tf->pv.w, tf->pv.h, 256, &now);
                    SelectLayer(i);
                    oldalpha = m_alphamode;
                    m_alphamode = 0;
                    m_state = other;
                    BOOL wastext = m_proj->IsText(i, other);

                    ok = !wastext || StoreText(other, NULL, FALSE) == 0;
                    if (ok && StoreRegion((const uint32 *)tf->layer[i].dst, 256, 0, 0, 256, 256))
                        WriteRegion((const uint32 *)tf->layer[i].dst, 256, 0, 0, 256, 256);
                    else
                    {
                        if (ok && wastext)
                        {
                            StoreCheckpoint();
                            Undo();     /* text again */
                        }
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
