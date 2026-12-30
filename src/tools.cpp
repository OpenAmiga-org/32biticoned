/* The tools that draw pixel by pixel: pen sizes, anti-alias, the eraser,
   the brush, and the selection with copy and paste. Each stroke is one
   undo step that keeps the changed rectangle (OP_IMAGE). */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <libraries/Picasso96.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <graphics/rpattr.h>
#include <proto/Picasso96API.h>
#include "gui.h"
#include "flood.h"
#include "gradient.h"
#include "shapes.h"
#include "mirror.h"
#include "project.h"
#include "effects.h"
#include "workspace.h"

extern char defname[];

#define SIZE 256

#ifndef min
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#endif

/* The copy buffer, shared by all icons: the brush and what Paste puts
   in, worked out from the copy as it was made (g_orig) with the brush's
   angle, size and flips (g_bxf), so turning it again and again does not
   soften it. Flips and quarter turns at 100% are exact. */
static uint32 *g_clip;
static int32 g_clipw, g_cliph, g_clipx, g_clipy;
static uint32 *g_orig;
static int32 g_origw, g_origh, g_origx, g_origy;
static struct FxXform g_bxf;    /* about the copy's middle, no move */
static unsigned char *g_origcover;  /* which pixels of the copy were selected;
                                       NULL: all */
static unsigned char *g_cover;  /* which brush pixels the turned or sized
                                   copy covers (the rest is margin, left
                                   alone by Replace and Paste); NULL: all */

void FreeClipboard()
{
    free(g_clip);
    g_clip = NULL;
    free(g_cover);
    g_cover = NULL;
    free(g_origcover);
    g_origcover = NULL;
    free(g_orig);
    g_orig = NULL;
}

/* A new copy (clip, w x h, from x, y): the brush starts as it is. sel:
   only what is selected of it, moved by sx, sy in the clip. */
static void NewClip(uint32 *clip, int32 w, int32 h, int32 x, int32 y,
    const struct SelArea *sel = NULL, int32 sx = 0, int32 sy = 0)
{
    FreeClipboard();
    FxXformReset(&g_bxf);
    if ((g_clip = (uint32 *)malloc(w * h * 4)) == NULL)
    {
        free(clip);
        return;
    }
    if (sel != NULL && sel->mask != NULL)
    {
        g_cover = (unsigned char *)malloc(w * h);
        g_origcover = (unsigned char *)malloc(w * h);
        if (g_cover == NULL || g_origcover == NULL)
        {
            FreeClipboard();
            free(clip);
            return;
        }
        for (int32 j = 0; j < h; j++)
            for (int32 i = 0; i < w; i++)
                if (!(g_cover[j * w + i] = g_origcover[j * w + i] = SelHas(sel, sx + i, sy + j) != 0))
                    clip[j * w + i] = 0;
    }
    memcpy(g_clip, clip, w * h * 4);
    g_orig = clip;
    g_clipw = g_origw = w;
    g_cliph = g_origh = h;
    g_clipx = g_origx = x;
    g_clipy = g_origy = y;
}

/* The brush from the copy and g_bxf, as large as it needs to be,
   centred where the copy was: FALSE when out of memory (left as it
   was). */
static BOOL BuildBrush()
{
    const struct FxXform *t = &g_bxf;
    int32 w = g_origw, h = g_origh, nw, nh, x, y;
    uint32 *out;
    unsigned char *cover = NULL;

    if (g_orig == NULL)
        return FALSE;
    if (t->size == 100 && t->angle % 90 == 0)
    {
        /* Flipped, then turned right q quarter turns: pixel by pixel. */
        int q = ((t->angle / 90) % 4 + 4) % 4;

        nw = (q & 1) ? h : w;
        nh = (q & 1) ? w : h;
        if ((out = (uint32 *)malloc(nw * nh * 4)) == NULL)
            return FALSE;
        if (g_origcover != NULL && (cover = (unsigned char *)malloc(nw * nh)) == NULL)
        {
            free(out);
            return FALSE;
        }
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
            {
                int32 fx = t->flipx ? w - 1 - x : x, fy = t->flipy ? h - 1 - y : y, tx, ty;

                switch (q)
                {
                case 1:  tx = h - 1 - fy; ty = fx; break;
                case 2:  tx = w - 1 - fx; ty = h - 1 - fy; break;
                case 3:  tx = fy; ty = w - 1 - fx; break;
                default: tx = fx; ty = fy; break;
                }
                out[ty * nw + tx] = g_orig[y * w + x];
                if (cover != NULL)
                    cover[ty * nw + tx] = g_origcover[y * w + x];
            }
    }
    else
    {
        /* Any angle or size: the copy in the middle of a picture large
           enough for both, transformed there, then the part the turned
           and sized copy covers. Widths and heights keep the copy's
           odd or even, so the middles meet exactly. */
        double k = t->size / 100.0, a = t->angle * M_PI / 180.0, c = fabs(cos(a)), sn = fabs(sin(a));
        int32 cw, ch;
        uint32 *in, *big;
        double fw = ceil(k * (w * c + h * sn)) + 4, fh = ceil(k * (w * sn + h * c)) + 4;

        /* A turned or sized brush of at most 16M pixels (64 MB a buffer):
           a copy of a large picture may be too large to turn. */
        if (fw * fh > 16.0 * 1024 * 1024 || (double)max(w, (int32)fw) * max(h, (int32)fh) > 16.0 * 1024 * 1024)
            return FALSE;
        nw = (int32)fw;
        nh = (int32)fh;
        if ((nw - w) & 1) nw++;
        if ((nh - h) & 1) nh++;
        cw = max(w, nw);
        ch = max(h, nh);
        in = (uint32 *)calloc(cw * ch, 4);
        big = (uint32 *)calloc(cw * ch, 4);
        out = (uint32 *)malloc(nw * nh * 4);
        cover = (unsigned char *)malloc(nw * nh);
        if (in == NULL || big == NULL || out == NULL || cover == NULL)
        {
            free(in);
            free(big);
            free(out);
            free(cover);
            return FALSE;
        }
        for (y = 0; y < h; y++)
            memcpy(in + (y + (ch - h) / 2) * cw + (cw - w) / 2, g_orig + y * w, w * 4);
        FxTransform((const uint32_t *)in, (uint32_t *)big, cw, ch, cw, t);
        for (y = 0; y < nh; y++)
            memcpy(out + y * nw, big + (y + (ch - nh) / 2) * cw + (cw - nw) / 2, nw * 4);
        /* What the copy covers: the same turn and size of an opaque one;
           at least half covered counts. */
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                in[(y + (ch - h) / 2) * cw + (cw - w) / 2 + x] =
                    g_origcover == NULL || g_origcover[y * w + x] ? 0xFF000000 : 0;
        FxTransform((const uint32_t *)in, (uint32_t *)big, cw, ch, cw, t);
        for (y = 0; y < nh; y++)
            for (x = 0; x < nw; x++)
                cover[y * nw + x] = (big[(y + (ch - nh) / 2) * cw + (cw - nw) / 2 + x] >> 24) >= 128;
        free(in);
        free(big);
    }
    free(g_clip);
    g_clip = out;
    free(g_cover);
    g_cover = cover;
    g_clipw = nw;
    g_cliph = nh;
    g_clipx = g_origx + (w - nw) / 2;
    g_clipy = g_origy + (h - nh) / 2;
    return TRUE;
}

/* An angle kept in -179 to 180. */
static int BrushAngle(int angle)
{
    while (angle > FX_ANGLE_MAX)
        angle -= 360;
    while (angle <= -FX_ANGLE_MAX)
        angle += 360;
    return angle;
}

static inline int32 clampi(int32 v, int32 lo, int32 hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline int32 floordiv(int32 a, int32 b)
{
    return a >= 0 ? a / b : -((-a + b - 1) / b);
}

/* ---- reading and writing the current image ------------------------- */

/* The current image as ARGB (256 per row), with the alpha channel that
   is being edited. */
BOOL CGUI :: ReadCurrent(uint32 *buf)
{
    struct RenderInfo ri = {buf, SIZE * 4, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    uint32 *alpha;
    int i;

    IGraphics->InitRastPort(&rp);
    rp.BitMap = m_proj->GetBitMap(m_state);
    IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, SIZE, SIZE);
    if (m_alphamode)
    {
        if ((alpha = (uint32 *)malloc(SIZE * SIZE * 4)) == NULL)
            return FALSE;
        ri.Memory = alpha;
        rp.BitMap = m_proj->GetAlphaBitMap(m_state);
        IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, SIZE, SIZE);
        for (i = 0; i < SIZE * SIZE; i++)
            buf[i] = (alpha[i] << 24) | (buf[i] & 0x00FFFFFF);
        free(alpha);
    }
    return TRUE;
}

/* Writes w x h ARGB pixels (buf: first pixel, stride pixels per row) to
   the current image at x, y: the colours and the alpha channel. */
void CGUI :: WriteRegion(const uint32 *buf, int stride, int32 x, int32 y, int32 w, int32 h)
{
    struct RenderInfo ri = {(APTR)buf, (UWORD)(stride * 4), 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    uint32 *grey;
    int32 i, j;

    if (w <= 0 || h <= 0)
        return;
    IGraphics->InitRastPort(&rp);
    rp.BitMap = m_proj->GetBitMap(m_state);
    IP96->p96WritePixelArray(&ri, 0, 0, &rp, x, y, w, h);
    if ((grey = (uint32 *)malloc(w * h * 4)) != NULL)
    {
        for (j = 0; j < h; j++)
            for (i = 0; i < w; i++)
                grey[j * w + i] = (buf[j * stride + i] >> 24) * 0x00010101;
        ri.Memory = grey;
        ri.BytesPerRow = w * 4;
        rp.BitMap = m_proj->GetAlphaBitMap(m_state);
        IP96->p96WritePixelArray(&ri, 0, 0, &rp, x, y, w, h);
        free(grey);
    }
}

/* Remembers the region as one undo step (it is in the image already). */
BOOL CGUI :: StoreRegion(const uint32 *buf, int stride, int32 x, int32 y, int32 w, int32 h, BOOL shown)
{
    struct Operation *op;
    int32 j;

    if (w <= 0 || h <= 0)
        return FALSE;
    if ((op = (struct Operation *)IExec->AllocMem(sizeof(struct Operation), MEMF_CLEAR|MEMF_SHARED)) == NULL)
        return FALSE;
    if ((op->pixels = (uint32 *)malloc(w * h * 4)) == NULL)
    {
        IExec->FreeMem(op, sizeof(struct Operation));
        return FALSE;
    }
    if (shown)
        MarkEdited();
    else
        MarkChanged();
    for (j = 0; j < h; j++)
        memcpy(op->pixels + j * w, buf + j * stride, w * 4);
    op->mode = OP_IMAGE;
    op->startx = x;
    op->starty = y;
    op->endx = w;
    op->endy = h;
    FlushTop();
    IExec->AddHead(&m_undobuffer[m_state], (struct Node *)op);
    m_currentop[m_state] = op;
    StoreCheckpoint();
    return TRUE;
}

BOOL CGUI :: StoreEffects(const struct LayerFx *fxold, const struct LayerFx *fxnew)
{
    struct Operation *op;

    if ((op = (struct Operation *)IExec->AllocMem(sizeof(struct Operation), MEMF_CLEAR|MEMF_SHARED)) == NULL)
        return FALSE;
    MarkChanged();
    op->mode = OP_EFFECTS;
    op->fxold = *fxold;
    op->fxnew = *fxnew;
    FlushTop();
    IExec->AddHead(&m_undobuffer[m_state], (struct Node *)op);
    m_currentop[m_state] = op;
    StoreCheckpoint();
    m_proj->SetLayerFx(m_proj->GetCurLayer(), m_state, fxnew);
    return TRUE;
}

/* Replaces the current image (effects), as one undo step. */
/* FALSE when it could not keep the undo step (out of memory): the image
   is then left alone. */
BOOL CGUI :: ApplyImage(const uint32 *argb)
{
    BOOL ok;

    if (m_proj == NULL)
        return FALSE;
    CancelStroke();
    if ((ok = StoreRegion(argb, SIZE, 0, 0, SIZE, SIZE)))
        WriteRegion(argb, SIZE, 0, 0, SIZE, SIZE);
    ShowDoc();
    return ok;
}

void CGUI :: PostRedraw()
{
    struct MyMessage *mymsg;

    if ((mymsg = (struct MyMessage *)IExec->AllocMem(sizeof(struct MyMessage), MEMF_SHARED|MEMF_CLEAR)) != NULL)
    {
        mymsg->type = MYMSG_REDRAW;
        IExec->PutMsg(m_port, (struct Message *)mymsg);
    }
}

/* ---- shapes as coverage --------------------------------------------- */

struct Box
{
    int32 x0, y0, x1, y1;   /* inclusive; empty when x0 > x1 */
};

static void BoxAdd(struct Box *b, int32 x0, int32 y0, int32 x1, int32 y1)
{
    if (x0 > x1 || y0 > y1)
        return;
    if (b->x0 > b->x1)
    {
        b->x0 = x0; b->y0 = y0; b->x1 = x1; b->y1 = y1;
        return;
    }
    if (x0 < b->x0) b->x0 = x0;
    if (y0 < b->y0) b->y0 = y0;
    if (x1 > b->x1) b->x1 = x1;
    if (y1 > b->y1) b->y1 = y1;
}

/* A line from a to b with the pen, into the coverage mask (pens.h). */
static void Segment(unsigned char *mask, int32 w, int32 h, double ax, double ay, double bx, double by,
    const struct Pen *pen, struct Box *box)
{
    int a[4];

    if (PenSegment(mask, SIZE, w, h, pen, ax, ay, bx, by, a))
        BoxAdd(box, a[0], a[1], a[2], a[3]);
}

static void Rectangle(unsigned char *mask, int32 w, int32 h, int32 x0, int32 y0, int32 x1, int32 y1,
    const struct Pen *pen, struct Box *box)
{
    Segment(mask, w, h, x0, y0, x1, y0, pen, box);
    Segment(mask, w, h, x1, y0, x1, y1, pen, box);
    Segment(mask, w, h, x1, y1, x0, y1, pen, box);
    Segment(mask, w, h, x0, y1, x0, y0, pen, box);
}

/* A filled rectangle (corners included). */
static void Fill(unsigned char *mask, int32 w, int32 h, int32 x0, int32 y0, int32 x1, int32 y1, struct Box *box)
{
    int32 l = clampi(min(x0, x1), 0, w - 1), r = clampi(max(x0, x1), 0, w - 1);
    int32 t = clampi(min(y0, y1), 0, h - 1), b = clampi(max(y0, y1), 0, h - 1), j;

    if (max(x0, x1) < 0 || min(x0, x1) >= w || max(y0, y1) < 0 || min(y0, y1) >= h)
        return;
    for (j = t; j <= b; j++)
        memset(mask + j * SIZE + l, 255, r - l + 1);
    BoxAdd(box, l, t, r, b);
}

/* An ellipse around cx, cy with radii rx, ry, as a polygon. */
static void Ellipse(unsigned char *mask, int32 w, int32 h, int32 cx, int32 cy, int32 rx, int32 ry,
    const struct Pen *pen, struct Box *box)
{
    int n, i;
    double px, py;

    if (rx == 0 || ry == 0)
    {
        Segment(mask, w, h, cx - rx, cy - ry, cx + rx, cy + ry, pen, box);
        return;
    }
    n = (int)(2.0 * M_PI * (rx > ry ? rx : ry) / 1.5);
    if (n < 12)
        n = 12;
    px = cx + rx;
    py = cy;
    for (i = 1; i <= n; i++)
    {
        double t = 2.0 * M_PI * i / n;
        double qx = cx + rx * cos(t), qy = cy + ry * sin(t);
        Segment(mask, w, h, px, py, qx, qy, pen, box);
        px = qx;
        py = qy;
    }
}

/* A filled ellipse around cx, cy with radii rx, ry. */
static void FillEllipse(unsigned char *mask, int32 w, int32 h, int32 cx, int32 cy, int32 rx, int32 ry,
    BOOL aa, struct Box *box)
{
    double ax = rx + 0.5, ay = ry + 0.5, m = ax < ay ? ax : ay;
    int32 x0 = clampi(cx - rx - 1, 0, w - 1), x1 = clampi(cx + rx + 1, 0, w - 1);
    int32 y0 = clampi(cy - ry - 1, 0, h - 1), y1 = clampi(cy + ry + 1, 0, h - 1), x, y;

    if (cx + rx + 1 < 0 || cx - rx - 1 >= w || cy + ry + 1 < 0 || cy - ry - 1 >= h)
        return;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++)
        {
            double nx = (x - cx) / ax, ny = (y - cy) / ay, f = sqrt(nx * nx + ny * ny), c;
            int v;

            if (aa)
                c = (1.0 - f) * m + 0.5;    /* half covered on the edge of the plain disc */
            else
                c = f <= 1.0 ? 1.0 : 0.0;
            if (c <= 0.0)
                continue;
            v = c >= 1.0 ? 255 : (int)(c * 255.0 + 0.5);
            if (v > mask[y * SIZE + x])
                mask[y * SIZE + x] = v;
        }
    BoxAdd(box, x0, y0, x1, y1);
}

/* What Smudge carries along.
   With Symmetry a pen on each side has its own. */
static struct Smudge g_smudge[4];

/* ---- strokes ----------------------------------------------------------- */

/* The tools that use this code: all but the polygons and the
   pipette. They may start and go outside the icon (the view is larger
   than it); only what falls inside the icon is painted. */
BOOL CGUI :: NewTool()
{
    return !PolyTool() && m_mode != GADID_PIPETTE;
}

/* What the tool in use paints with. */
struct Pen CGUI :: CurrentPen()
{
    struct Pen pen;

    pen.type = PenType();
    pen.size = m_pensize;
    pen.aa = m_antialias;
    pen.value = m_penvalue[pen.type];
    pen.mirx = SymSum(0) + 1;
    pen.miry = SymSum(1) + 1;
    if (m_mode == GADID_RETOUCH)
    {
        /* Soft, and once in each place, however often it passes. */
        pen.type = PEN_RETOUCH;
        pen.value = m_retvalue[m_rettype];
    }
    return pen;
}

/* The Airbrush by hand: it builds up where it goes again or is held. */
BOOL CGUI :: HoldTool()
{
    return PenType() == PEN_AIR &&
        (m_mode == GADID_FREEHAND || m_mode == GADID_POINTS || m_mode == GADID_ERASER);
}

/* The Marker's ink filters the colours; in the alpha channel, and with
   the Eraser, it is as the other pens. */
BOOL CGUI :: InkTool()
{
    switch (m_mode)
    {
    case GADID_FREEHAND:
    case GADID_POINTS:
    case GADID_LINE:
    case GADID_RECTANGLE:
    case GADID_ELLIPSE:
    case GADID_POLYGON:
        return PenType() == PEN_MARKER && !m_alphamode;
    }
    return FALSE;
}

/* The time in 1/50 seconds, from midnight. */
static int32 AirClock()
{
    struct DateStamp ds;

    IDOS->DateStamp(&ds);
    return ds.ds_Minute * 60 * TICKS_PER_SECOND + ds.ds_Tick;
}

/* The Airbrush's puffs up to x, y; when it stays where it is, as many as
   the time since the last ones gives. a gets what they covered. */
void CGUI :: AirPaint(int32 x, int32 y, int a[4])
{
    int32 iw = m_proj->GetWidth(), ih = m_proj->GetHeight(), now = AirClock();
    int strength = m_penvalue[PEN_AIR], b[4];
    double step = AirStep(m_pensize), amount = AirAmount(m_pensize, strength);
    struct Box box = {0, 0, -1, -1};
    BOOL first = m_airtime < 0;

    if (m_mode == GADID_POINTS)
    {
        /* Each dot at its full strength. */
        step = 0.0;
        amount = strength / 100.0;
    }
    if (first || (step == 0.0 && (x != m_airx || y != m_airy)))
    {
        m_airx = x;
        m_airy = y;
        if (AirDab(m_air, m_smask, SIZE, iw, ih, m_pensize, amount, x, y, b))
            BoxAdd(&box, b[0], b[1], b[2], b[3]);
        m_airtime = now;
    }
    else if (x == m_slastx && y == m_slasty)
    {
        /* Held still. Midnight, or a clock that was set, gives nothing. */
        int32 t = now - m_airtime;

        if (t < 0)
            m_airtime = now;
        else if (t >= 2)
        {
            if (AirDab(m_air, m_smask, SIZE, iw, ih, m_pensize,
                AirHold(strength, (double)min(t, TICKS_PER_SECOND / 2) / TICKS_PER_SECOND), x, y, b))
                BoxAdd(&box, b[0], b[1], b[2], b[3]);
            m_airtime = now;
        }
    }
    else
    {
        for (;;)
        {
            double dx = x - m_airx, dy = y - m_airy, d = sqrt(dx * dx + dy * dy);

            if (step <= 0.0 || d < step)
                break;
            m_airx += dx * step / d;
            m_airy += dy * step / d;
            if (AirDab(m_air, m_smask, SIZE, iw, ih, m_pensize, amount, m_airx, m_airy, b))
                BoxAdd(&box, b[0], b[1], b[2], b[3]);
        }
        m_airtime = now;
    }
    a[0] = box.x0; a[1] = box.y0; a[2] = box.x1; a[3] = box.y1;
}

/* The button is held and the mouse does not move: the Airbrush goes on. */
void CGUI :: AirHeld()
{
    int a[4];

    if (!m_stroking || m_proj == NULL || !HoldTool() || m_airtime < 0)
        return;
    AirPaint(m_slastx, m_slasty, a);
    if (a[0] <= a[2])
        MaskShow(a[0], a[1], a[2], a[3]);
}

void CGUI :: StrokeBegin()
{
    struct Box none = {0, 0, -1, -1};

    if (m_sbase == NULL)
        m_sbase = (uint32 *)malloc(SIZE * SIZE * 4);
    if (m_sbuf == NULL)
        m_sbuf = (uint32 *)malloc(SIZE * SIZE * 4);
    if (m_slayer == NULL)
        m_slayer = (uint32 *)malloc(SIZE * SIZE * 4);
    if (m_smask == NULL)
        m_smask = (unsigned char *)malloc(SIZE * SIZE);
    if (m_sbase == NULL || m_sbuf == NULL || m_slayer == NULL || m_smask == NULL)
        return;
    if (!ReadCurrent(m_sbase))
        return;
    memcpy(m_sbuf, m_sbase, SIZE * SIZE * 4);
    memset(m_smask, 0, SIZE * SIZE);
    memset(m_slayer, 0, SIZE * SIZE * 4);
    if (m_mode == GADID_RETOUCH)
    {
        if (m_rettype == RET_SMUDGE)
            memcpy(m_slayer, m_sbase, SIZE * SIZE * 4);
        else if (!RetouchFull((const uint32_t *)m_sbase, (uint32_t *)m_slayer, SIZE, m_proj->GetWidth(), m_proj->GetHeight(),
            m_rettype, m_pensize, m_alphamode))
            return;
    }
    m_dx0 = none.x0; m_dy0 = none.y0; m_dx1 = none.x1; m_dy1 = none.y1;
    if (HoldTool())
    {
        if (m_air == NULL && (m_air = (uint16_t *)malloc(SIZE * SIZE * 2)) == NULL)
            return;
        memset(m_air, 0, SIZE * SIZE * 2);
        m_airtime = -1;
    }
    m_px0 = none.x0; m_py0 = none.y0; m_px1 = none.x1; m_py1 = none.y1;
    /* The gradient has its own way. */
    m_strokesym[0] = m_mode == GADID_GRADTOOL ? -1 : SymSum(0);
    m_strokesym[1] = m_mode == GADID_GRADTOOL ? -1 : SymSum(1);
    m_stroking = TRUE;
}

/* StrokeShow for each box that has something. With effects on the layer
   for all at once, as they are worked out once per move. */
void CGUI :: ShowBoxes(int box[][4], int n)
{
    struct Box all = {0, 0, -1, -1};
    BOOL one = LayerFxActive(m_proj->GetLayerFx(m_proj->GetCurLayer(), m_state));
    int i, j;

    /* Those that overlap are shown as one. */
    for (i = 0; i < n; i++)
        for (j = 0; j < n && box[i][0] <= box[i][2]; j++)
            if (j != i && box[j][0] <= box[j][2] && box[i][0] <= box[j][2] && box[j][0] <= box[i][2] &&
                box[i][1] <= box[j][3] && box[j][1] <= box[i][3])
            {
                box[i][0] = min(box[i][0], box[j][0]); box[i][1] = min(box[i][1], box[j][1]);
                box[i][2] = max(box[i][2], box[j][2]); box[i][3] = max(box[i][3], box[j][3]);
                box[j][0] = 0; box[j][2] = -1;
                /* It is larger now: from the start. */
                i = 0;
                j = -1;
            }
    for (i = 0; i < n; i++)
        if (box[i][0] <= box[i][2])
        {
            if (one)
                BoxAdd(&all, box[i][0], box[i][1], box[i][2], box[i][3]);
            else
                StrokeShow(box[i][0], box[i][1], box[i][2], box[i][3]);
        }
    if (all.x0 <= all.x1)
        StrokeShow(all.x0, all.y0, all.x1, all.y1);
}

/* What the pen's mask got in this box, on the other side of the mirror
   lines too, and shows it. */
void CGUI :: MaskShow(int32 x0, int32 y0, int32 x1, int32 y1)
{
    int box[4] = {(int)x0, (int)y0, (int)x1, (int)y1}, out[4][4];

    ShowBoxes(out, MirrorMask(m_smask, SIZE, m_proj->GetWidth(), m_proj->GetHeight(),
        m_strokesym[0], m_strokesym[1], box, out));
}

/* Recomputes the region from the original image and the mask (or the
   brush layer), puts it into the image and shows it. */
void CGUI :: StrokeShow(int32 x0, int32 y0, int32 x1, int32 y1)
{
    int32 x, y, iw = m_proj->GetWidth(), ih = m_proj->GetHeight();
    uint32 col = m_color;
    double ca = (col >> 24) / 255.0;
    struct Box d = {m_dx0, m_dy0, m_dx1, m_dy1};
    BOOL ink = InkTool();

    x0 = clampi(x0, 0, iw - 1); x1 = clampi(x1, 0, iw - 1);
    y0 = clampi(y0, 0, ih - 1); y1 = clampi(y1, 0, ih - 1);
    if (x0 > x1 || y0 > y1)
        return;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++)
        {
            uint32 b = m_sbase[y * SIZE + x], out;
            double ba = (b >> 24) / 255.0;

            /* Nothing changes outside the selection. */
            if (!Selected(x, y))
            {
                m_sbuf[y * SIZE + x] = b;
                continue;
            }
            /* The gradient's pixels are ready. */
            if (m_mode == GADID_GRADTOOL)
                out = m_slayer[y * SIZE + x];
            else if (m_mode == GADID_RETOUCH)
                /* Smudge works in m_slayer; of the others it is the whole
                   effect. */
                out = m_rettype == RET_SMUDGE ? m_slayer[y * SIZE + x] :
                    RetouchMix(b, m_slayer[y * SIZE + x], m_smask[y * SIZE + x], m_alphamode);
            else if (ink)
                out = InkOver(b, col, m_smask[y * SIZE + x]);
            /* Colour and Erase use the brush's shape only: as a pen. */
            else if (m_mode == GADID_BRUSH && m_brushmode == BRUSHM_REPLACE)
            {
                /* The brush in place of the pixels, its clear ones too. */
                uint32 l = m_slayer[y * SIZE + x];
                if (m_smask[y * SIZE + x] == 0)
                    out = b;
                else if (m_alphamode)
                    out = (l & 0xFF000000) | (b & 0x00FFFFFF);
                else
                    out = (l >> 24) == 0 ? 0 : l;
            }
            else if (m_mode == GADID_BRUSH && m_brushmode == BRUSHM_BEHIND)
            {
                /* The brush under the pixels: shows where they are clear. */
                uint32 l = m_slayer[y * SIZE + x];
                double la = (l >> 24) / 255.0, oa = ba + la * (1.0 - ba);
                if (la == 0.0)
                    out = b;
                else if (m_alphamode)
                    out = ((uint32)(oa * 255.0 + 0.5) << 24) | (b & 0x00FFFFFF);
                else
                {
                    uint32 rgb = 0;
                    int s;
                    for (s = 0; s < 24; s += 8)
                    {
                        double v = (((b >> s) & 0xFF) * ba + ((l >> s) & 0xFF) * la * (1.0 - ba)) / oa;
                        rgb |= (uint32)clampi((int32)(v + 0.5), 0, 255) << s;
                    }
                    out = ((uint32)(oa * 255.0 + 0.5) << 24) | rgb;
                }
            }
            else if (m_mode == GADID_BRUSH && m_brushmode == BRUSHM_NORMAL)
            {
                uint32 l = m_slayer[y * SIZE + x];
                double la = (l >> 24) / 255.0, oa = la + ba * (1.0 - la);
                if (la == 0.0)
                    out = b;
                else if (m_alphamode)
                    out = ((uint32)(oa * 255.0 + 0.5) << 24) | (b & 0x00FFFFFF);
                else
                {
                    uint32 rgb = 0;
                    int s;
                    for (s = 0; s < 24; s += 8)
                    {
                        double v = (((l >> s) & 0xFF) * la + ((b >> s) & 0xFF) * ba * (1.0 - la)) / oa;
                        rgb |= (uint32)(v + 0.5) << s;
                    }
                    out = ((uint32)(oa * 255.0 + 0.5) << 24) | rgb;
                }
            }
            else
            {
                /* The pen's coverage; the brush's alpha in Colour and Erase. */
                double m = (m_mode == GADID_BRUSH ? m_slayer[y * SIZE + x] >> 24 : m_smask[y * SIZE + x]) / 255.0, oa;
                if (m == 0.0)
                    out = b;
                else if (m_mode == GADID_ERASER || (m_mode == GADID_BRUSH && m_brushmode == BRUSHM_ERASE))
                    out = ((uint32)(ba * (1.0 - m) * 255.0 + 0.5) << 24) | (b & 0x00FFFFFF);
                else if (m_alphamode)
                {
                    oa = ba + (m_alpha / 255.0 - ba) * m;
                    out = ((uint32)(oa * 255.0 + 0.5) << 24) | (b & 0x00FFFFFF);
                }
                else
                {
                    /* The colour replaces the pixel where the pen covers
                       it fully, mixed (premultiplied) at the edges. */
                    uint32 rgb = 0;
                    int s;
                    oa = ba + (ca - ba) * m;
                    for (s = 0; s < 24; s += 8)
                    {
                        double pb = ((b >> s) & 0xFF) * ba, pc = ((col >> s) & 0xFF) * ca;
                        double v = oa > 0.0 ? (pb + (pc - pb) * m) / oa : 0.0;
                        rgb |= (uint32)clampi((int32)(v + 0.5), 0, 255) << s;
                    }
                    out = ((uint32)(oa * 255.0 + 0.5) << 24) | rgb;
                }
            }
            m_sbuf[y * SIZE + x] = out;
        }
    WriteRegion(m_sbuf + y0 * SIZE + x0, SIZE, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    RedrawIconPart(x0, y0, x1, y1);
    BoxAdd(&d, x0, y0, x1, y1);
    m_dx0 = d.x0; m_dy0 = d.y0; m_dx1 = d.x1; m_dy1 = d.y1;
}

void CGUI :: StrokeEnd()
{
    int32 j, w = m_dx1 - m_dx0 + 1, h = m_dy1 - m_dy0 + 1;
    BOOL same = TRUE;

    m_stroking = FALSE;
    /* The pen preview uses the mask too: nothing of the stroke may stay. */
    if (m_smask != NULL)
        memset(m_smask, 0, SIZE * SIZE);
    if (w > 0 && h > 0)
    {
        for (j = m_dy0; j <= m_dy1 && same; j++)
            same = memcmp(m_sbuf + j * SIZE + m_dx0, m_sbase + j * SIZE + m_dx0, w * 4) == 0;
        /* No undo step for a stroke that changed nothing; without
           memory for one, the stroke is taken back. */
        /* In alpha mode RedrawIconPart shows the alpha and marks no
           effects: the whole layer is marked then. */
        if (!same && !StoreRegion(m_sbuf + m_dy0 * SIZE + m_dx0, SIZE, m_dx0, m_dy0, w, h, !m_alphamode))
        {
            WriteRegion(m_sbase + m_dy0 * SIZE + m_dx0, SIZE, m_dx0, m_dy0, w, h);
            m_proj->FxDirty(m_proj->GetCurLayer());
            PostRedraw();
        }
    }
    if (m_hassel)
        PostRedraw();
}

/* Ends a stroke or a selection that is still going on. */
void CGUI :: CancelStroke()
{
    GradientLine(FALSE, 0, 0);
    if (m_stroking && m_proj != NULL)
        StrokeEnd();
    m_stroking = FALSE;
    SelectPending();
    m_selecting = FALSE;
}

/* Prints the brush, centred on x, y, onto the stroke's layer. In Replace
   the mask marks where the brush has been, its clear pixels too: there
   the stroke takes the place of the image. Its own earlier prints are
   painted over as usual, so the clear corners of a print cut no notches
   in the stroke. */
static BOOL Prints(BOOL replace, int32 i, int32 j)
{
    if (i < 0 || j < 0 || i >= g_clipw || j >= g_cliph)
        return FALSE;
    /* In Replace the margin of a turned or sized brush is not part of it
       (elsewhere its soft edge blends in). */
    if (replace)
        return g_cover == NULL || g_cover[j * g_clipw + i];
    return (g_clip[j * g_clipw + i] >> 24) != 0;
}

static void PrintPixel(uint32 *l, unsigned char *m, BOOL replace, uint32 c)
{
    if (replace && *m == 0)
    {
        *l = c;
        *m = 255;
    }
    else if ((c >> 24) == 255 || (*l >> 24) == 0)
        *l = c;
    else if ((c >> 24) != 0)
    {
        /* The new print over the earlier ones. */
        uint32 rgb = 0;
        double ca = (c >> 24) / 255.0, la = (*l >> 24) / 255.0, oa = ca + la * (1.0 - ca);
        int s;

        for (s = 0; s < 24; s += 8)
            rgb |= (uint32)((((c >> s) & 0xFF) * ca + ((*l >> s) & 0xFF) * la * (1.0 - ca)) / oa + 0.5) << s;
        *l = ((uint32)(oa * 255.0 + 0.5) << 24) | rgb;
    }
}

/* sumx, sumy: the mirror lines (mirror.h; -1: none); box gets the part of
   each side (1: left to right, 2: up to down). What is on the icon on the
   brush's own side is mirrored. Where a print meets its mirrored one,
   the half on the brush's side of the line is printed, and only that. */
static void Stamp(uint32 *layer, unsigned char *mask, BOOL replace, int32 iw, int32 ih, int32 x, int32 y,
    int32 sumx, int32 sumy, struct Box box[4])
{
    int32 i, j, ox = x - g_clipw / 2, oy = y - g_cliph / 2;
    BOOL right = 2 * ox + g_clipw - 1 > sumx, below = 2 * oy + g_cliph - 1 > sumy;
    int side;

    for (side = 0; side < 4; side++)
    {
        int32 bx = side & 1 ? sumx - ox - g_clipw + 1 : ox, by = side & 2 ? sumy - oy - g_cliph + 1 : oy;

        if (((side & 1) && sumx < 0) || ((side & 2) && sumy < 0))
            continue;
        for (j = 0; j < g_cliph; j++)
        {
            int32 sy = oy + j, ty = side & 2 ? sumy - sy : sy, mj = sumy - sy - oy;
            BOOL fary = sumy >= 0 && 2 * sy != sumy && (2 * sy > sumy) != below;

            if (sy < 0 || sy >= ih || ty < 0 || ty >= ih || ((side & 2) && ty == sy))
                continue;
            for (i = 0; i < g_clipw; i++)
            {
                int32 sx = ox + i, tx = side & 1 ? sumx - sx : sx, mi = sumx - sx - ox;
                BOOL farx = sumx >= 0 && 2 * sx != sumx && (2 * sx > sumx) != right;

                if (sx < 0 || sx >= iw || tx < 0 || tx >= iw || ((side & 1) && tx == sx) || !Prints(replace, i, j))
                    continue;
                /* The other pixels of the brush that come here too. */
                if ((farx && sumx - sx >= 0 && sumx - sx < iw && Prints(replace, mi, j)) ||
                    (fary && sumy - sy >= 0 && sumy - sy < ih && Prints(replace, i, mj)) ||
                    (fary && sumx >= 0 && sumx - sx >= 0 && sumx - sx < iw && sumy - sy >= 0 && sumy - sy < ih &&
                        Prints(replace, mi, mj)))
                    continue;
                PrintPixel(&layer[ty * SIZE + tx], &mask[ty * SIZE + tx], replace, g_clip[j * g_clipw + i]);
            }
        }
        BoxAdd(&box[side], clampi(bx, 0, iw - 1), clampi(by, 0, ih - 1),
            clampi(bx + g_clipw - 1, 0, iw - 1), clampi(by + g_cliph - 1, 0, ih - 1));
    }
}

/* ---- the Gradient tool ------------------------------------------------ */

/* The line shown while a gradient is dragged, with what was under it, so
   that it can be taken away. */
#define GRADLINE_MAX 4096
static struct {int16 x, y; uint32 c;} g_line[GRADLINE_MAX];
static int g_linelen = 0;

/* Takes the line away, and shows it (show TRUE) from the start to x, y
   (icon pixels), from pixel middle to pixel middle; black and white
   dashes, so it is seen on any colour. */
void CGUI :: GradientLine(BOOL show, int32 x, int32 y)
{
    struct Window *win = NULL;
    struct IBox *box = NULL;
    int32 x0, y0, dx, dy, n, i;

    if (g_linelen == 0 && !show)
        return;
    if (m_win != NULL)
        IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    if (win != NULL)
        for (i = 0; i < g_linelen; i++)
            IP96->p96WritePixel(win->RPort, g_line[i].x, g_line[i].y, g_line[i].c);
    g_linelen = 0;
    if (!show || win == NULL)
        return;
    IIntuition->GetAttr(SPACE_AreaBox, (Object *)m_spacegad, (uint32 *)&box);
    if (box == NULL)
        return;
    x0 = (m_startx - m_xoffset) * m_scale + m_scale / 2;
    y0 = (m_starty - m_yoffset) * m_scale + m_scale / 2;
    dx = (x - m_startx) * m_scale;
    dy = (y - m_starty) * m_scale;
    n = max(abs(dx), abs(dy));
    for (i = 0; i <= n && g_linelen < GRADLINE_MAX; i++)
    {
        int32 px = x0 + (n > 0 ? dx * i / n : 0), py = y0 + (n > 0 ? dy * i / n : 0);

        if (px < 0 || py < 0 || px >= box->Width || py >= box->Height)
            continue;
        px += box->Left;
        py += box->Top;
        g_line[g_linelen].x = px;
        g_line[g_linelen].y = py;
        g_line[g_linelen++].c = IP96->p96ReadPixel(win->RPort, px, py);
        IP96->p96WritePixel(win->RPort, px, py, (i / 4) & 1 ? 0xFFFFFFFF : 0xFF000000);
    }
}

/* Released: the gradient, from the start to where the line ended. */
void CGUI :: GradientEnd()
{
    int32 x0, y0, x1, y1;

    GradientLine(FALSE, 0, 0);
    if (!m_stroking || m_proj == NULL)
        return;
    /* Inside the selection when there is one. */
    if (!GetSelection(&x0, &y0, &x1, &y1))
    {
        x0 = y0 = 0;
        x1 = m_proj->GetWidth() - 1;
        y1 = m_proj->GetHeight() - 1;
    }
    if (GradientFill((const uint32_t *)m_sbase, (uint32_t *)m_slayer, SIZE, x0, y0, x1, y1,
        m_startx, m_starty, m_slastx, m_slasty, m_color, m_gradend, m_gradradial, m_alphamode))
        StrokeShow(x0, y0, x1, y1);
}

/* Paint() for the tools above: mx, my are relative to the view. */
void CGUI :: PaintNew(int32 mx, int32 my, int32 selected, struct IBox *box)
{
    int32 iw = m_proj->GetWidth(), ih = m_proj->GetHeight(), x, y;
    struct Box b = {0, 0, -1, -1};
    struct Pen pen = CurrentPen();
    /* The brush, Smudge and Fill work on each side by themselves (of
       side 1 - 3: 1 left to right, 2 up to down); the pens' mask is
       mirrored when it is shown. */
    struct Box sides[4] = {b, b, b, b};
    int side;
#define SIDE(s) ((!((s) & 1) || m_strokesym[0] >= 0) && (!((s) & 2) || m_strokesym[1] >= 0))

    GetOffsets(&m_xoffset, &m_yoffset);
    x = floordiv(mx, m_scale) + m_xoffset;
    y = floordiv(my, m_scale) + m_yoffset;

    /* Released: also when another tool came in between. */
    if (!selected)
        m_flooddown = FALSE;
    if (m_mode == GADID_SELECT)
    {
        x = clampi(x, 0, iw - 1);
        y = clampi(y, 0, ih - 1);
        SelectPaint(x, y, selected);
        return;
    }

    if (!selected)
    {
        if (m_stroking && m_mode == GADID_GRADTOOL)
            GradientEnd();
        if (m_stroking)
            StrokeEnd();
        /* Released: what was left without effects gets them. */
        FxFlush();
        return;
    }
    if (m_mode == GADID_FLOOD)
    {
        /* One fill for each press: moving, or an Undo from the keyboard,
           with the button held fills nothing more. Not from the strip
           at the view's edge where the icon is not drawn. */
        if (m_flooddown)
            return;
        m_flooddown = TRUE;
        if (mx >= box->Width / m_scale * m_scale || my >= box->Height / m_scale * m_scale)
            return;
    }
    if (m_mode == GADID_GRADTOOL)
    {
        /* Ended by something else, such as an Undo from the keyboard:
           nothing more until the next press. */
        if (m_flooddown && !m_stroking)
            return;
        m_flooddown = TRUE;
    }
    if (!m_stroking)
    {
        BrushPreview(FALSE, 0, 0);
        StrokeBegin();
        if (!m_stroking)
            return;
        m_startx = m_slastx = x;
        m_starty = m_slasty = y;
        if (m_mode == GADID_BRUSH && g_clip != NULL)
        {
            /* The first print; the next one a quarter brush away. */
            Stamp(m_slayer, m_smask, m_brushmode == BRUSHM_REPLACE, iw, ih, x, y,
                m_strokesym[0], m_strokesym[1], sides);
            m_stampx = x;
            m_stampy = y;
        }
        else if (m_mode == GADID_RETOUCH && m_rettype == RET_SMUDGE)
        {
            for (side = 0; side < 4; side++)
                if (SIDE(side))
                    SmudgeStart(&g_smudge[side], (const uint32_t *)m_slayer, SIZE, iw, ih, m_pensize,
                        side & 1 ? MirrorPen(m_strokesym[0], x, m_pensize) : x,
                        side & 2 ? MirrorPen(m_strokesym[1], y, m_pensize) : y);
        }
        else if (m_mode == GADID_FLOOD)
        {
            /* Inside the selection when there is one. */
            int32 x0, y0, x1, y1;
            int area[4];

            if (!GetSelection(&x0, &y0, &x1, &y1))
            {
                x0 = y0 = 0;
                x1 = iw - 1;
                y1 = ih - 1;
            }
            if (x >= 0 && y >= 0 && x < iw && y < ih)
            {
                unsigned char *one = (unsigned char *)malloc(SIZE * SIZE);
                int32 i, j;

                /* Each side from its own pixel, by itself: they need not
                   look alike. */
                for (side = 0; side < 4 && one != NULL; side++)
                {
                    int32 fx = side & 1 ? m_strokesym[0] - x : x, fy = side & 2 ? m_strokesym[1] - y : y;

                    if (!SIDE(side) || fx < x0 || fy < y0 || fx > x1 || fy > y1 || !Selected(fx, fy))
                        continue;
                    /* What is not selected in the rectangle is marked, so
                       it does not go there. */
                    memset(one, 0, SIZE * SIZE);
                    if (m_hassel && m_sel.mask != NULL)
                        for (j = y0; j <= y1; j++)
                            for (i = x0; i <= x1; i++)
                                one[j * SIZE + i] = Selected(i, j) ? 0 : 1;
                    if (FloodMask((const uint32_t *)m_sbase, one, SIZE, x0, y0, x1, y1, fx, fy,
                        m_tolerance, m_alphamode, area) <= 0)
                        continue;
                    for (j = area[1]; j <= area[3]; j++)
                        for (i = area[0]; i <= area[2]; i++)
                            if (one[j * SIZE + i] == 255)
                                m_smask[j * SIZE + i] = 255;
                    BoxAdd(&sides[side], area[0], area[1], area[2], area[3]);
                }
                free(one);
            }
        }
    }
    switch (m_mode)
    {
    case GADID_GRADTOOL:
        /* Only the line; the gradient comes with the release. */
        GradientLine(TRUE, x, y);
        break;
    case GADID_RETOUCH:
        if (m_rettype == RET_SMUDGE)
        {
            int a[4];

            for (side = 0; side < 4; side++)
            {
                int fx = m_slastx, fy = m_slasty, tx = x, ty = y;

                if (!SIDE(side))
                    continue;
                if (side & 1)
                {
                    fx = MirrorPen(m_strokesym[0], fx, m_pensize);
                    tx = MirrorPen(m_strokesym[0], tx, m_pensize);
                    /* Along the line itself: once is enough. */
                    if (fx == m_slastx && tx == x)
                    {
                        SmudgeFlip(&g_smudge[side], &g_smudge[side ^ 1], m_pensize, 1);
                        continue;
                    }
                }
                if (side & 2)
                {
                    fy = MirrorPen(m_strokesym[1], fy, m_pensize);
                    ty = MirrorPen(m_strokesym[1], ty, m_pensize);
                    if (fy == m_slasty && ty == y)
                    {
                        SmudgeFlip(&g_smudge[side], &g_smudge[side ^ 2], m_pensize, 0);
                        continue;
                    }
                }
                if (m_strokesym[0] >= 0 && MirrorPen(m_strokesym[0], fx, m_pensize) == fx &&
                    MirrorPen(m_strokesym[0], tx, m_pensize) == tx)
                    SmudgeEven(&g_smudge[side], m_pensize, 1);
                if (m_strokesym[1] >= 0 && MirrorPen(m_strokesym[1], fy, m_pensize) == fy &&
                    MirrorPen(m_strokesym[1], ty, m_pensize) == ty)
                    SmudgeEven(&g_smudge[side], m_pensize, 0);
                if (SmudgeMove(&g_smudge[side], (uint32_t *)m_slayer, SIZE, iw, ih, m_pensize, m_retvalue[RET_SMUDGE],
                    fx, fy, tx, ty, m_alphamode, a, m_hassel ? &m_sel : NULL))
                    BoxAdd(&sides[side], a[0], a[1], a[2], a[3]);
            }
        }
        else
            Segment(m_smask, iw, ih, m_slastx, m_slasty, x, y, &pen, &b);
        break;
    case GADID_FREEHAND:
    case GADID_ERASER:
        if (pen.type == PEN_AIR)
        {
            int a[4] = {0, 0, -1, -1};

            AirPaint(x, y, a);
            BoxAdd(&b, a[0], a[1], a[2], a[3]);
            break;
        }
        Segment(m_smask, iw, ih, m_slastx, m_slasty, x, y, &pen, &b);
        break;
    case GADID_POINTS:
        if (pen.type == PEN_AIR)
        {
            int a[4] = {0, 0, -1, -1};

            AirPaint(x, y, a);
            BoxAdd(&b, a[0], a[1], a[2], a[3]);
            break;
        }
        Segment(m_smask, iw, ih, x, y, x, y, &pen, &b);
        break;
    case GADID_BRUSH:
        if (g_clip != NULL)
        {
            /* Prints along the way, a quarter of the brush apart,
               counted from the last print. */
            int32 step = max(1, min(g_clipw, g_cliph) / 4);
            for (;;)
            {
                int32 dx = x - m_stampx, dy = y - m_stampy, n = max(abs(dx), abs(dy));
                if (n < step)
                    break;
                m_stampx += dx * step / n;
                m_stampy += dy * step / n;
                Stamp(m_slayer, m_smask, m_brushmode == BRUSHM_REPLACE, iw, ih, m_stampx, m_stampy,
                    m_strokesym[0], m_strokesym[1], sides);
            }
        }
        break;
    case GADID_LINE:
    case GADID_RECTANGLE:
    case GADID_FILLED_RECTANGLE:
    case GADID_ELLIPSE:
    case GADID_FILLED_ELLIPSE:
        /* The shape follows the pointer: the last one is taken away. */
        if (m_px0 <= m_px1)
        {
            /* Its mirrored ones too. */
            int a[4] = {(int)m_px0, (int)m_py0, (int)m_px1, (int)m_py1}, out[4][4], n, k, j;

            n = MirrorMask(m_smask, SIZE, iw, ih, m_strokesym[0], m_strokesym[1], a, out);
            for (k = 0; k < n; k++)
                for (j = out[k][1]; j <= out[k][3]; j++)
                    memset(m_smask + j * SIZE + out[k][0], 0, out[k][2] - out[k][0] + 1);
            BoxAdd(&b, m_px0, m_py0, m_px1, m_py1);
        }
        {
            struct Box s = {0, 0, -1, -1};
            if (m_mode == GADID_LINE)
                Segment(m_smask, iw, ih, m_startx, m_starty, x, y, &pen, &s);
            else if (m_corner > 0 && (m_mode == GADID_RECTANGLE || m_mode == GADID_FILLED_RECTANGLE))
            {
                int a[4];
                if (m_mode == GADID_RECTANGLE ?
                    (pen.type == PEN_PEN ?
                    RoundedLine(m_smask, SIZE, iw, ih, m_startx, m_starty, x, y, m_corner, m_pensize, m_antialias, a) :
                    PenRounded(m_smask, SIZE, iw, ih, &pen, m_startx, m_starty, x, y, m_corner, a)) :
                    RoundedFill(m_smask, SIZE, iw, ih, m_startx, m_starty, x, y, m_corner, m_antialias, a))
                    BoxAdd(&s, a[0], a[1], a[2], a[3]);
            }
            else if (m_mode == GADID_RECTANGLE)
                Rectangle(m_smask, iw, ih, m_startx, m_starty, x, y, &pen, &s);
            else if (m_mode == GADID_FILLED_RECTANGLE)
                Fill(m_smask, iw, ih, m_startx, m_starty, x, y, &s);
            else if (m_mode == GADID_FILLED_ELLIPSE)
                FillEllipse(m_smask, iw, ih, m_startx, m_starty, abs(x - m_startx), abs(y - m_starty), m_antialias, &s);
            else
                Ellipse(m_smask, iw, ih, m_startx, m_starty, abs(x - m_startx), abs(y - m_starty), &pen, &s);
            m_px0 = s.x0; m_py0 = s.y0; m_px1 = s.x1; m_py1 = s.y1;
            BoxAdd(&b, s.x0, s.y0, s.x1, s.y1);
        }
        break;
    }
    m_slastx = x;
    m_slasty = y;
    if (b.x0 <= b.x1)
        MaskShow(b.x0, b.y0, b.x1, b.y1);
    else
    {
        int out[4][4];

        for (side = 0; side < 4; side++)
        {
            out[side][0] = sides[side].x0; out[side][1] = sides[side].y0;
            out[side][2] = sides[side].x1; out[side][3] = sides[side].y1;
        }
        ShowBoxes(out, 4);
    }
#undef SIDE
}

/* ---- the mirror lines (Symmetry) -------------------------------------- */

#define SYM_OUT 12      /* how far a line sticks out of the icon, */
#define SYM_GRIP 5      /* and half the square at its end */
#define SYM_CATCH 8     /* the pointer may be this far beside it */

/* The line's sum (mirror.h): axis 0 left to right, 1 up to down; -1: off. */
int CGUI :: SymSum(int axis)
{
    int size;

    if (!m_sym[axis] || m_proj == NULL)
        return -1;
    size = axis == 0 ? m_proj->GetWidth() : m_proj->GetHeight();
    return m_symat[axis] < 0 ? size - 1 : min(m_symat[axis], 2 * size - 2);
}

/* The lines in a bitmap of w x h whose top left is ox, oy of the icon as
   large as in the view. The dashes go by the icon, so a part drawn again
   fits. ends: also what sticks out, with a square to drag it. */
void CGUI :: DrawSymLines(struct BitMap *bm, int32 ox, int32 oy, int32 w, int32 h, BOOL ends)
{
    struct RastPort rp;
    int axis, pass, e;

    if (m_proj == NULL || (!m_sym[0] && !m_sym[1]))
        return;
    IGraphics->InitRastPort(&rp);
    rp.BitMap = bm;
    for (axis = 0; axis < 2; axis++)
    {
        /* As if it were upright: along is down the line. */
        int32 len = (axis == 0 ? m_proj->GetHeight() : m_proj->GetWidth()) * m_scale;
        int32 thick = m_scale >= 4 ? 2 : 1, out = ends ? SYM_OUT : 0;
        int32 at = (SymSum(axis) + 1) * m_scale / 2 - thick / 2 - (axis == 0 ? ox : oy);
        int32 o = axis == 0 ? oy : ox, across = axis == 0 ? w : h, along = axis == 0 ? h : w;
        int32 from = max(-out, o), to = min(len + out, o + along) - 1, a, b, k;

        if (SymSum(axis) < 0)
            continue;
        if (at + thick > 0 && at < across)
            for (pass = 0; pass < 2; pass++)
            {
                IGraphics->SetRPAttrs(&rp, RPTAG_APenColor, pass ? 0xFFFFFFFF : 0xFF000000, TAG_DONE);
                for (k = floordiv(from, 4); k * 4 <= to; k++)
                {
                    if ((k & 1) != pass)
                        continue;
                    a = max(k * 4, from) - o;
                    b = min(k * 4 + 3, to) - o;
                    if (axis == 0)
                        IGraphics->RectFill(&rp, max(at, 0), a, min(at + thick, w) - 1, b);
                    else
                        IGraphics->RectFill(&rp, a, max(at, 0), b, min(at + thick, h) - 1);
                }
            }
        for (e = 0; ends && e < 2; e++)
            for (pass = 0; pass < 2; pass++)
            {
                /* The square, black with a colour in it. */
                int32 r = SYM_GRIP - pass, mid = at + thick / 2;
                int32 c = (e ? len + SYM_OUT + SYM_GRIP : -SYM_OUT - SYM_GRIP - 1) - o;
                int32 x0 = (axis == 0 ? mid : c) - r, y0 = (axis == 0 ? c : mid) - r;
                int32 x1 = x0 + 2 * r, y1 = y0 + 2 * r;

                x0 = max(x0, 0); y0 = max(y0, 0);
                x1 = min(x1, w - 1); y1 = min(y1, h - 1);
                if (x0 > x1 || y0 > y1)
                    continue;
                IGraphics->SetRPAttrs(&rp, RPTAG_APenColor, pass ? 0xFF5A9BFF : 0xFF000000, TAG_DONE);
                IGraphics->RectFill(&rp, x0, y0, x1, y1);
            }
    }
}

/* Pressed at mx, my in the view: 1 or 2 when that is on the end of a
   line, outside the icon. A double-click puts it in the middle (3). */
int CGUI :: SymHit(int32 mx, int32 my)
{
    int32 px, py;
    uint32 secs, micros;
    int axis;

    if (m_proj == NULL || m_proj->IsImage())
        return 0;
    GetOffsets(&m_xoffset, &m_yoffset);
    px = mx + m_xoffset * m_scale;
    py = my + m_yoffset * m_scale;
    for (axis = 0; axis < 2; axis++)
    {
        int32 at = (SymSum(axis) + 1) * m_scale / 2, len = (axis == 0 ? m_proj->GetHeight() : m_proj->GetWidth()) * m_scale;
        int32 across = axis == 0 ? px : py, along = axis == 0 ? py : px, reach = SYM_OUT + 2 * SYM_GRIP + 4;

        if (SymSum(axis) < 0 || abs(across - at) > SYM_CATCH ||
            !((along < 0 && along >= -reach) || (along >= len && along < len + reach)))
            continue;
        BrushPreview(FALSE, 0, 0);
        m_symgrab = at - across;
        IIntuition->CurrentTime(&secs, &micros);
        if (m_symlast == axis + 1 && IIntuition->DoubleClick(m_symsecs, m_symmicros, secs, micros))
        {
            m_symat[axis] = -1;
            m_symlast = 0;
            if (PolyTool() && m_begin)
                PolygonShow(FALSE);
            PostRedraw();
            return 3;       /* held, but not dragged */
        }
        else
        {
            m_symlast = axis + 1;
            m_symsecs = secs;
            m_symmicros = micros;
        }
        return axis + 1;
    }
    return 0;
}

/* The line held follows the pointer, half a pixel at a time. */
void CGUI :: SymDrag(int32 mx, int32 my)
{
    int axis = m_symdrag - 1, size, at;
    int32 p;

    if (axis > 1)
        return;
    GetOffsets(&m_xoffset, &m_yoffset);
    size = axis == 0 ? m_proj->GetWidth() : m_proj->GetHeight();
    p = (axis == 0 ? mx + m_xoffset * m_scale : my + m_yoffset * m_scale) + m_symgrab;
    at = MirrorAt(floordiv(2 * p + m_scale / 2, m_scale), size);
    if (at == SymSum(axis))
        return;
    m_symlast = 0;
    /* In the middle it stays there when the size changes. */
    m_symat[axis] = at == size - 1 ? -1 : at;
    /* A polygon begun is drawn anew with it. */
    if (PolyTool() && m_begin)
        PolygonShow(FALSE);
    PostRedraw();
}

/* Switched on or off. */
void CGUI :: SymChanged()
{
    if (m_proj == NULL || m_proj->IsImage())
        return;
    BrushPreview(FALSE, 0, 0);
    if (PolyTool() && m_begin)
        PolygonShow(FALSE);
    PostRedraw();
}

/* The polygon as far as it is drawn, in place of what was shown of it
   (the image before it is in m_tempbm). done: closed, or filled with
   smooth edges, as one undo step. */
void CGUI :: PolygonShow(BOOL done)
{
    int32 iw = m_proj->GetWidth(), ih = m_proj->GetHeight();
    BOOL filled = m_mode == GADID_FILLED_POLYGON;
    struct Pen pen = CurrentPen();
    int i, n = m_polycount;
    struct Box b = {0, 0, -1, -1};

    /* The filled one's edge. */
    if (filled)
    {
        pen.type = PEN_PEN;
        pen.size = 1;
    }
    m_polyshown = TRUE;
    BrushPreview(FALSE, 0, 0);
    IGraphics->BltBitMap(m_tempbm, 0, 0, m_alphamode ? m_proj->GetAlphaBitMap(m_state) : m_proj->GetBitMap(m_state),
        0, 0, SIZE, SIZE, 0xC0, 0xFF, NULL);
    if (m_alphamode)
        CopyAlphaToARGB();
    else
        CopyARGBToAlpha();
    StrokeBegin();
    if (m_stroking)
    {
        if (filled && done)
        {
            int x[POLYPOINTS], y[POLYPOINTS], a[4];

            for (i = 0; i <= n; i++)
            {
                x[i] = m_polyx[i];
                y[i] = m_polyy[i];
            }
            if (PolygonFill(m_smask, SIZE, iw, ih, x, y, n + 1, a))
                BoxAdd(&b, a[0], a[1], a[2], a[3]);
        }
        if (n == 0)
            Segment(m_smask, iw, ih, m_polyx[0], m_polyy[0], m_polyx[0], m_polyy[0], &pen, &b);
        for (i = 1; i <= n; i++)
            Segment(m_smask, iw, ih, m_polyx[i - 1], m_polyy[i - 1], m_polyx[i], m_polyy[i], &pen, &b);
        if (done)
            Segment(m_smask, iw, ih, m_polyx[n], m_polyy[n], m_polyx[0], m_polyy[0], &pen, &b);
        if (b.x0 <= b.x1)
            MaskShow(b.x0, b.y0, b.x1, b.y1);
        if (done)
            StrokeEnd();
        else
        {
            /* Not a step yet: RestoreTemp takes it away. */
            m_stroking = FALSE;
            memset(m_smask, 0, SIZE * SIZE);
        }
    }
    /* Also where something of it was before. */
    RedrawIconPart(0, 0, iw - 1, ih - 1);
}

/* The coordinates in the view's bottom left corner: the pixel under the
   pointer (vx, vy: in the view), the start, end and size of a shape or
   selection being drawn, or the icon's size when the pointer is not on
   the icon. */
void CGUI :: UpdateCoords(int32 vx, int32 vy, BOOL inview)
{
    struct Window *win;

    m_coordvx = vx;
    m_coordvy = vy;
    m_coordin = inview;
    if (m_spacegad == NULL || (win = MainWindow()) == NULL)
        return;
    /* Drawn again even when the same: the brush preview may have gone
       over it. */
    DrawCoords(win->RPort, FALSE);
}

/* m_coordtext for the pointer last seen (m_coordvx, m_coordvy). */
void CGUI :: BuildCoordText()
{
    char *text = m_coordtext;
    const size_t size = sizeof(m_coordtext);
    int32 x, y, iw, ih, vx = m_coordvx, vy = m_coordvy;
    BOOL shape, inview = m_coordin;

    text[0] = '\0';
    if (m_proj != NULL)
    {
        GetOffsets(&m_xoffset, &m_yoffset);
        iw = m_proj->GetWidth();
        ih = m_proj->GetHeight();
        x = floordiv(vx, m_scale) + m_xoffset;
        y = floordiv(vy, m_scale) + m_yoffset;
        shape = m_stroking && (m_mode == GADID_LINE || m_mode == GADID_RECTANGLE ||
            m_mode == GADID_FILLED_RECTANGLE || m_mode == GADID_ELLIPSE ||
            m_mode == GADID_FILLED_ELLIPSE || m_mode == GADID_GRADTOOL);
        if (m_symdrag == 1 || m_symdrag == 2)
        {
            /* Where the mirror line is, from the icon's edge. */
            int at = SymSum(m_symdrag - 1) + 1;

            snprintf(text, size, "Mirror line: %ld%s of %ld", (long)(at / 2), at & 1 ? ".5" : "",
                (long)(m_symdrag == 1 ? iw : ih));
            return;
        }
        if (m_mode == GADID_SELECT && m_selecting && (m_seltype == SEL_RECT || m_seltype == SEL_ELLIPSE))
        {
            /* A selection stays on the icon. */
            x = clampi(x, 0, iw - 1);
            y = clampi(y, 0, ih - 1);
            shape = TRUE;
        }
        if (shape && (m_mode == GADID_ELLIPSE || m_mode == GADID_FILLED_ELLIPSE))
            /* From the centre: the size is the ellipse's. */
            snprintf(text, size, "%ld, %ld - %ld, %ld (%ld x %ld)",
                (long)m_startx, (long)m_starty, (long)x, (long)y,
                (long)(2 * abs(x - m_startx) + 1), (long)(2 * abs(y - m_starty) + 1));
        else if (shape)
            snprintf(text, size, "%ld, %ld - %ld, %ld (%ld x %ld)",
                (long)m_startx, (long)m_starty, (long)x, (long)y,
                (long)(abs(x - m_startx) + 1), (long)(abs(y - m_starty) + 1));
        else if (inview && x >= 0 && y >= 0 && x < iw && y < ih)
            snprintf(text, size, "%ld, %ld", (long)x, (long)y);
        else
            snprintf(text, size, "%ld x %ld", (long)iw, (long)ih);
    }
}

/* Light text on a dark box, in the view's bottom left corner. The box
   only grows until the view is drawn again (newview), so a shorter text
   leaves nothing of a longer one behind. */
void CGUI :: DrawCoords(struct RastPort *wrp, BOOL newview)
{
    struct IBox *box = NULL;
    struct RastPort rp;
    struct TextExtent te;
    struct DrawInfo *dri;
    int32 len, n, w, h, x, y;
    BOOL palette;

    if (newview)
        m_coordboxw = 0;
    BuildCoordText();
    if (wrp == NULL || m_spacegad == NULL || m_coordtext[0] == '\0')
        return;
    IIntuition->GetAttr(SPACE_AreaBox, (Object *)m_spacegad, (uint32 *)&box);
    if (box == NULL)
        return;
    rp = *wrp;      /* the window's own pens stay as they are */
    /* Always the window's font: the view's render hook gets a rastport
       with another one, and a box of another height left a line of the
       last one behind. */
    if (MainWindow() != NULL && MainWindow()->RPort->Font != NULL)
        IGraphics->SetFont(&rp, MainWindow()->RPort->Font);
    palette = IGraphics->GetBitMapAttr(rp.BitMap, BMA_DEPTH) <= 8;
    len = strlen(m_coordtext);
    w = IGraphics->TextLength(&rp, m_coordtext, len) + 8;
    h = rp.TxHeight + 4;
    if (w < m_coordboxw)
        w = m_coordboxw;
    m_coordboxw = w;
    if (w > box->Width)
        w = box->Width;
    if (h > box->Height || w < 8)
        return;
    x = box->Left;
    y = box->Top + box->Height - h;
    /* A palette screen has no colours of their own: the screen's pens. */
    if (palette && m_s != NULL && (dri = IIntuition->GetScreenDrawInfo(m_s)) != NULL)
    {
        IGraphics->SetAPen(&rp, dri->dri_Pens[SHADOWPEN]);
        IGraphics->RectFill(&rp, x, y, x + w - 1, y + h - 1);
        IGraphics->SetAPen(&rp, dri->dri_Pens[SHINEPEN]);
        IGraphics->SetDrMd(&rp, JAM1);
        IIntuition->FreeScreenDrawInfo(m_s, dri);
    }
    else
    {
        IGraphics->SetRPAttrs(&rp, RPTAG_APenColor, 0xFF404040, TAG_DONE);
        IGraphics->RectFill(&rp, x, y, x + w - 1, y + h - 1);
        IGraphics->SetRPAttrs(&rp, RPTAG_APenColor, 0xFFFFFFFF, RPTAG_DrMd, JAM1, TAG_DONE);
    }
    n = IGraphics->TextFit(&rp, m_coordtext, len, &te, NULL, 1, w - 8, h);
    IGraphics->Move(&rp, x + 4, y + 2 + rp.TxBaseline);
    IGraphics->Text(&rp, m_coordtext, n);
}



/* ---- selection, copy and paste --------------------------------------- */

/* The rectangle around what is selected (Selected() has its pixels). */
BOOL CGUI :: GetSelection(int32 *x0, int32 *y0, int32 *x1, int32 *y1)
{
    if (!m_hassel || m_proj == NULL)
        return FALSE;
    *x0 = m_sel.x0; *y0 = m_sel.y0;
    *x1 = min(m_sel.x1, (int32)m_proj->GetWidth() - 1);
    *y1 = min(m_sel.y1, (int32)m_proj->GetHeight() - 1);
    return *x0 <= *x1 && *y0 <= *y1;
}

void CGUI :: ClearSelection()
{
    m_hassel = FALSE;
    m_selecting = FALSE;
    m_selpending = FALSE;
    SelFree(&m_sel);
    SelFree(&m_selbase);
}

/* area is the selection now (and is no longer the caller's). */
void CGUI :: SetSelection(struct SelArea *area)
{
    SelFree(&m_sel);
    m_sel = *area;
    SelNone(area);
    m_hassel = m_sel.x0 <= m_sel.x1;
}

/* The drag has made this shape so far: it, or what was selected before
   with it added or taken away, is the selection. */
void CGUI :: SelectShape(struct SelArea *area)
{
    struct SelArea all;

    if (m_selop == SELOP_NEW)
        SetSelection(area);
    else if (SelCombine(&all, &m_selbase, area, m_selop))
        SetSelection(&all);
    else
        IIntuition->DisplayBeep(NULL);
    SelFree(area);
}

/* The shape of the drag as far as it has come: made when it is shown,
   not for every move of the mouse, as it takes time in a large picture. */
void CGUI :: SelectPending()
{
    struct SelArea area;

    if (!m_selpending)
        return;
    m_selpending = FALSE;
    if (m_seltype == SEL_RECT ? SelRect(&area, m_startx, m_starty, m_sellastx, m_sellasty) :
        m_seltype == SEL_ELLIPSE ? SelEllipse(&area, m_startx, m_starty, m_sellastx, m_sellasty) :
        SelPath(&area, m_selx, m_sely, m_seln))
        SelectShape(&area);
    else
        IIntuition->DisplayBeep(NULL);
}

/* The Magic wand: the pixels connected to x, y with its colour or one
   like it, in the current layer or the picture. */
BOOL CGUI :: WandArea(int32 x, int32 y, struct SelArea *area)
{
    int32 w = m_proj->GetWidth(), h = m_proj->GetHeight(), stride = m_proj->IsImage() ? w : SIZE;
    int32 rows = m_proj->IsImage() ? h : SIZE;
    uint32 *buf = (uint32 *)malloc(stride * rows * 4);
    unsigned char *mask = (unsigned char *)calloc(stride * rows, 1);
    int box[4];
    BOOL ok = buf != NULL && mask != NULL;

    if (ok && m_proj->IsImage())
        IGraphics->BltBitMapTags(
            BLITA_Source, m_proj->GetPicture(),
            BLITA_SrcType, BLITT_BITMAP,
            BLITA_Dest, buf,
            BLITA_DestType, BLITT_ARGB32,
            BLITA_DestBytesPerRow, w * 4,
            BLITA_Width, w,
            BLITA_Height, h,
        TAG_DONE);
    else if (ok)
        ok = ReadCurrent(buf);
    ok = ok && FloodMask((const uint32_t *)buf, mask, stride, 0, 0, w - 1, h - 1, x, y, m_wandtol,
        !m_proj->IsImage() && m_alphamode, box) > 0 && SelMask(area, mask, stride, box);
    free(buf);
    free(mask);
    return ok;
}

/* The Select tool at x, y in the image: pressed, moved or released. */
void CGUI :: SelectPaint(int32 x, int32 y, int32 selected)
{
    struct SelArea area;

    if (!selected)
    {
        /* A click without dragging removes the selection (with Shift or
           Ctrl it stays). */
        if (m_selecting)
        {
            SelectPending();
            m_selecting = FALSE;
            SelFree(&m_selbase);
            PostRedraw();
        }
        return;
    }
    SelNone(&area);
    if (!m_selecting)
    {
        uint32 keys;

        /* Ended by something else, such as an Undo from the keyboard:
           nothing more until the next press. */
        if (m_flooddown)
            return;
        m_flooddown = TRUE;
        keys = HeldKeys();

        m_selop = (keys & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? SELOP_ADD :
            (keys & IEQUALIFIER_CONTROL) ? SELOP_TAKE : SELOP_NEW;
        SelFree(&m_selbase);
        if (m_selop == SELOP_NEW)
        {
            m_hassel = FALSE;
            SelFree(&m_sel);
        }
        else if (m_hassel && !SelCopy(&m_selbase, &m_sel))
        {
            IIntuition->DisplayBeep(NULL);
            return;
        }
        m_selecting = TRUE;
        m_seldragged = FALSE;
        m_startx = m_sellastx = x;
        m_starty = m_sellasty = y;
        m_seln = 0;
        if (m_seltype == SEL_WAND)
        {
            if (WandArea(x, y, &area))
                SelectShape(&area);
            else
                IIntuition->DisplayBeep(NULL);
            PostRedraw();
        }
        if (m_seltype != SEL_FREE)
            return;
    }
    else if (m_seltype == SEL_WAND || (x == m_sellastx && y == m_sellasty))
        return;
    else
        m_seldragged = TRUE;
    m_sellastx = x;
    m_sellasty = y;
    if (m_seltype == SEL_FREE)
    {
        if (m_seln >= m_selmax)
        {
            int n = m_selmax + 512, *px, *py;

            if ((px = (int *)realloc(m_selx, n * sizeof(int))) != NULL)
                m_selx = px;
            if ((py = (int *)realloc(m_sely, n * sizeof(int))) != NULL)
                m_sely = py;
            if (px == NULL || py == NULL)
            {
                IIntuition->DisplayBeep(NULL);
                return;
            }
            m_selmax = n;
        }
        m_selx[m_seln] = x;
        m_sely[m_seln++] = y;
        if (!m_seldragged)
            return;
    }
    m_selpending = TRUE;
    PostRedraw();
}

/* What is copied from x0, y0 - x1, y1 without what is not selected. */
void CGUI :: MaskCopy(uint32 *clip, int32 x0, int32 y0, int32 x1, int32 y1)
{
    int32 x, y;

    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++)
            if (!Selected(x, y))
                clip[(y - y0) * (x1 - x0 + 1) + x - x0] = 0;
}

/* Copies the selection, or the whole image. */
void CGUI :: Copy()
{
    uint32 *buf, *clip;
    int32 x0, y0, x1, y1, j;

    if (m_proj == NULL)
        return;
    /* Not the outline of a polygon being drawn. */
    if (PolyTool() && !m_proj->IsImage())
        RestoreTemp();
    SelectPending();
    if (!GetSelection(&x0, &y0, &x1, &y1))
    {
        x0 = y0 = 0;
        x1 = m_proj->GetWidth() - 1;
        y1 = m_proj->GetHeight() - 1;
    }
    if (m_proj->IsImage())
    {
        /* A picture: straight from it, at any size it can have. */
        if ((clip = (uint32 *)malloc((x1 - x0 + 1) * (y1 - y0 + 1) * 4)) == NULL)
            return;
        IGraphics->BltBitMapTags(
            BLITA_Source, m_proj->GetPicture(),
            BLITA_SrcType, BLITT_BITMAP,
            BLITA_SrcX, x0,
            BLITA_SrcY, y0,
            BLITA_Dest, clip,
            BLITA_DestType, BLITT_ARGB32,
            BLITA_DestBytesPerRow, (x1 - x0 + 1) * 4,
            BLITA_Width, x1 - x0 + 1,
            BLITA_Height, y1 - y0 + 1,
        TAG_DONE);
        NewClip(clip, x1 - x0 + 1, y1 - y0 + 1, 0, 0,     /* pasted into an icon: top left */
            m_hassel ? &m_sel : NULL, x0, y0);
        UpdateClipGadgets();
        return;
    }
    if ((buf = (uint32 *)malloc(SIZE * SIZE * 4)) == NULL)
        return;
    if ((clip = (uint32 *)malloc((x1 - x0 + 1) * (y1 - y0 + 1) * 4)) == NULL)
    {
        free(buf);
        return;
    }
    if (!ReadCurrent(buf))
    {
        free(buf);
        free(clip);
        return;
    }
    for (j = y0; j <= y1; j++)
        memcpy(clip + (j - y0) * (x1 - x0 + 1), buf + j * SIZE + x0, (x1 - x0 + 1) * 4);
    free(buf);
    NewClip(clip, x1 - x0 + 1, y1 - y0 + 1, x0, y0, m_hassel ? &m_sel : NULL, x0, y0);
    UpdateClipGadgets();
}

/* Copies what is seen: all shown layers of the image, merged, with
   their live effects, from the selection or the whole icon. In alpha
   mode its alpha is the merged alpha (Paste takes only that there). */
void CGUI :: CopyMerged()
{
    uint32 *buf, *clip;
    int32 x0, y0, x1, y1, j;

    if (m_proj == NULL)
        return;
    /* A picture has no layers: the same as Copy. */
    if (m_proj->IsImage())
    {
        Copy();
        return;
    }
    if (PolyTool())
        RestoreTemp();
    SelectPending();
    if (!GetSelection(&x0, &y0, &x1, &y1))
    {
        x0 = y0 = 0;
        x1 = m_proj->GetWidth() - 1;
        y1 = m_proj->GetHeight() - 1;
    }
    if ((buf = (uint32 *)malloc(SIZE * SIZE * 4)) == NULL)
        return;
    if ((clip = (uint32 *)malloc((x1 - x0 + 1) * (y1 - y0 + 1) * 4)) == NULL)
    {
        free(buf);
        return;
    }
    /* The current layer's alpha edits into its pixels first, as the
       layers are put together from those. */
    if (m_alphamode)
        CopyAlphaToARGB();
    m_proj->Compose(m_state, 0, m_proj->GetNumLayers(), x0, y0, x1, y1, buf);
    for (j = y0; j <= y1; j++)
        memcpy(clip + (j - y0) * (x1 - x0 + 1), buf + j * SIZE + x0, (x1 - x0 + 1) * 4);
    free(buf);
    NewClip(clip, x1 - x0 + 1, y1 - y0 + 1, x0, y0, m_hassel ? &m_sel : NULL, x0, y0);
    UpdateClipGadgets();
}

/* Puts the copy in place of the pixels under it: at the selection, or
   where it was copied from. The pasted area is selected afterwards. */
void CGUI :: Paste()
{
    int32 px, py, x0, y0, x1, y1, iw, ih;

    if (m_proj == NULL || m_proj->IsImage() || g_clip == NULL || LockedNote())
        return;
    if (PolyTool())
        RestoreTemp();
    iw = m_proj->GetWidth();
    ih = m_proj->GetHeight();
    SelectPending();
    if (GetSelection(&x0, &y0, &x1, &y1))
    {
        /* The copy as it was at the selection's top left; a turned or
           sized brush centred on it. */
        px = x0 + (g_origw - g_clipw) / 2;
        py = y0 + (g_origh - g_cliph) / 2;
    }
    else
    {
        px = g_clipx;
        py = g_clipy;
    }
    x0 = max(px, 0);
    y0 = max(py, 0);
    x1 = min(px + g_clipw, iw) - 1;
    y1 = min(py + g_cliph, ih) - 1;
    if (x0 > x1 || y0 > y1)
        return;
    CancelStroke();
    {
        int32 w = x1 - x0 + 1, h = y1 - y0 + 1, i, j;
        uint32 *cur, *out;

        if ((cur = (uint32 *)malloc(SIZE * SIZE * 4)) == NULL)
            return;
        if ((out = (uint32 *)malloc(w * h * 4)) == NULL || !ReadCurrent(cur))
        {
            free(out);
            free(cur);
            return;
        }
        /* In alpha mode only the alpha channel is pasted. */
        for (j = 0; j < h; j++)
            for (i = 0; i < w; i++)
            {
                int32 k = (y0 - py + j) * g_clipw + (x0 - px + i);
                uint32 c = g_clip[k];

                /* What was not selected, and the margin of a turned or
                   sized brush: left as it is. */
                if (g_cover != NULL && !g_cover[k])
                    c = cur[(y0 + j) * SIZE + x0 + i];
                else if (m_alphamode)
                    c = (c & 0xFF000000) | (cur[(y0 + j) * SIZE + x0 + i] & 0x00FFFFFF);
                out[j * w + i] = c;
            }
        free(cur);
        if (StoreRegion(out, w, x0, y0, w, h))
            WriteRegion(out, w, x0, y0, w, h);
        free(out);
    }
    {
        /* What was pasted is selected, in its shape. */
        struct SelArea area;
        int inclip[4] = {(int)(x0 - px), (int)(y0 - py), (int)(x1 - px), (int)(y1 - py)};

        if (g_cover == NULL || !SelMask(&area, g_cover, g_clipw, inclip))
            SelRect(&area, x0, y0, x1, y1);
        else if (area.x0 <= area.x1)
        {
            area.x0 += px; area.x1 += px;
            area.y0 += py; area.y1 += py;
        }
        SetSelection(&area);
    }
    ShowDoc();
}

/* Turns or flips the brush (so Paste too) as it is seen: a flip after a
   turn mirrors the turn as well. */
void CGUI :: TurnBrush(int how)
{
    struct FxXform old = g_bxf;

    if (g_orig == NULL || m_stroking)
        return;
    switch (how)
    {
    case BTURN_RIGHT: g_bxf.angle = BrushAngle(g_bxf.angle + 90); break;
    case BTURN_LEFT:  g_bxf.angle = BrushAngle(g_bxf.angle - 90); break;
    case BTURN_FLIPX: g_bxf.flipx = !g_bxf.flipx; g_bxf.angle = BrushAngle(-g_bxf.angle); break;
    default:          g_bxf.flipy = !g_bxf.flipy; g_bxf.angle = BrushAngle(-g_bxf.angle); break;
    }
    BrushChanged(&old);
}

/* The brush's angle and size: changed by dangle degrees and dsize
   percent (the keys), or set (the toolbar's fields); reset: as copied. */
void CGUI :: SetBrush(int angle, int size, BOOL relative)
{
    struct FxXform old = g_bxf;

    if (g_orig == NULL || m_stroking)
        return;
    if (relative)
    {
        angle += g_bxf.angle;
        size += g_bxf.size;
    }
    g_bxf.angle = BrushAngle(angle);
    g_bxf.size = size < FX_SIZE_MIN ? FX_SIZE_MIN : size > FX_SIZE_MAX ? FX_SIZE_MAX : size;
    BrushChanged(&old);
}

void CGUI :: ResetBrush()
{
    struct FxXform old = g_bxf;

    if (g_orig == NULL || m_stroking)
        return;
    FxXformReset(&g_bxf);
    BrushChanged(&old);
}

/* After g_bxf changed (from old): the brush worked out anew (out of
   memory: as it was), the toolbar's fields, the brush under the pointer. */
void CGUI :: BrushChanged(const struct FxXform *old)
{
    struct Window *win;

    if (memcmp(old, &g_bxf, sizeof(g_bxf)) != 0 && !BuildBrush())
    {
        g_bxf = *old;
        IIntuition->DisplayBeep(NULL);
    }
    BrushFields();
    if (m_win != NULL)
    {
        IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
        BrushPreview(FALSE, 0, 0);
        if (win != NULL && m_mode == GADID_BRUSH)
            BrushPreview(TRUE, win->MouseX, win->MouseY);
    }
}

/* The toolbar's Angle and Size show the brush's; without a copy they
   are disabled. */
void CGUI :: BrushFields()
{
    struct Window *win;

    if (m_win == NULL || m_gad[GADID_BRUSHANGLE] == NULL)
        return;
    /* Drawn only while their page shows (the Brush tool); otherwise
       set, and drawn with the page. */
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    if (m_mode == GADID_BRUSH && win != NULL)
    {
        IIntuition->RefreshSetGadgetAttrs(m_gad[GADID_BRUSHANGLE], win, NULL, INTEGER_Number, g_bxf.angle,
            GA_Disabled, g_orig == NULL, TAG_DONE);
        IIntuition->RefreshSetGadgetAttrs(m_gad[GADID_BRUSHSIZE], win, NULL, INTEGER_Number, g_bxf.size,
            GA_Disabled, g_orig == NULL, TAG_DONE);
        IIntuition->RefreshSetGadgetAttrs(m_gad[GADID_BRUSHRESET], win, NULL, GA_Disabled, g_orig == NULL, TAG_DONE);
    }
    else
    {
        IIntuition->SetGadgetAttrs(m_gad[GADID_BRUSHANGLE], NULL, NULL, INTEGER_Number, g_bxf.angle,
            GA_Disabled, g_orig == NULL, TAG_DONE);
        IIntuition->SetGadgetAttrs(m_gad[GADID_BRUSHSIZE], NULL, NULL, INTEGER_Number, g_bxf.size,
            GA_Disabled, g_orig == NULL, TAG_DONE);
        IIntuition->SetGadgetAttrs(m_gad[GADID_BRUSHRESET], NULL, NULL, GA_Disabled, g_orig == NULL, TAG_DONE);
    }
}

/* Paste and the brush need something copied. */
void CGUI :: UpdateClipGadgets()
{
    struct Window *win;

    if (m_win == NULL)
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    /* An image tab is read-only: no Paste, no Brush; so is a shared
       layer in an icon. */
    BOOL ro = m_proj != NULL && (m_proj->IsImage() || LockedCurrentLayer());

    IIntuition->RefreshSetGadgetAttrs(m_gad[GADID_PASTE], win, NULL, GA_Disabled,
        m_proj == NULL || g_clip == NULL || ro, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(m_gad[GADID_BRUSH], win, NULL, GA_Disabled,
        g_clip == NULL || ro, TAG_DONE);
    BrushFields();
    UpdateEditMenu();
}

/* Cut, Copy and Paste in the Edit menu: the explorer's entries while it
   has the focus, else the current tab's pixels (Copy also of a picture;
   no Cut). */
void CGUI :: UpdateEditMenu()
{
    struct Window *win = MainWindow();
    BOOL exp = ExplorerHasFocus(), ro = m_proj != NULL && (m_proj->IsImage() || LockedCurrentLayer());
    BOOL on[3];
    static const int items[3] = {ITEM_CUT, ITEM_COPY, ITEM_PASTE};

    if (win == NULL || m_menustrip == NULL)
        return;
    on[0] = exp;
    on[1] = exp || m_proj != NULL;
    on[2] = exp ? ExpClipValid() : m_proj != NULL && g_clip != NULL && !ro;
    for (int i = 0; i < 3; i++)
        if (on[i])
            IIntuition->OnMenu(win, FULLMENUNUM(MENU_EDIT, items[i], NOSUB));
        else
            IIntuition->OffMenu(win, FULLMENUNUM(MENU_EDIT, items[i], NOSUB));
}

/* Shows the settings of the tool in use. */
void CGUI :: UpdatePenPanel()
{
    struct Window *win;
    struct PenGads *g;
    uint32 page;

    if (m_win == NULL || m_penpage == NULL)
        return;
    m_penshown = -1;
    switch (m_mode)
    {
    case GADID_FREEHAND:
    case GADID_POINTS:
    case GADID_LINE:
    case GADID_ELLIPSE:
    case GADID_ERASER:
    case GADID_POLYGON:
        m_penshown = PenType();
        break;
    case GADID_RECTANGLE:
        m_penshown = PEN_NUM + 1 + PenType();
        break;
    case GADID_FILLED_ELLIPSE:
    case GADID_FILLED_POLYGON:
        m_penshown = PEN_NUM;
        break;
    case GADID_FILLED_RECTANGLE:
        m_penshown = PEN_NUM + 1 + PEN_NUM;
        break;
    case GADID_SELECT:
        page = m_seltype == SEL_WAND ? WANDPAGE : 1;
        break;
    case GADID_FLOOD:
        page = 2;
        break;
    case GADID_RETOUCH:
        m_penshown = RETPAGE;
        break;
    case GADID_GRADTOOL:
        page = 3;
        break;
    default:
        page = 0;
    }
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    /* The pages share these settings. */
    if (m_penshown >= 0)
    {
        page = PENPAGE_FIRST + m_penshown;
        g = &m_pengads[m_penshown];
        if (g->type != NULL)
            IIntuition->SetGadgetAttrs(g->type, win, NULL, CHOOSER_Selected,
                m_penshown == RETPAGE ? m_rettype : PenType(), TAG_DONE);
        IIntuition->SetGadgetAttrs(g->size, win, NULL, SLIDER_Level, m_pensize, TAG_DONE);
        if (g->value != NULL)
            IIntuition->SetGadgetAttrs(g->value, win, NULL, SLIDER_Level,
                m_penshown == RETPAGE ? m_retvalue[m_rettype] : m_penvalue[PenType()], TAG_DONE);
        if (g->corner != NULL)
            IIntuition->SetGadgetAttrs(g->corner, win, NULL, SLIDER_Level, m_corner, TAG_DONE);
        if (g->aa != NULL)
            IIntuition->SetGadgetAttrs(g->aa, win, NULL, GA_Selected, m_antialias, TAG_DONE);
    }
    if (m_mode == GADID_SELECT && m_seltypegad[m_seltype == SEL_WAND ? 1 : 0] != NULL)
        IIntuition->SetGadgetAttrs(m_seltypegad[m_seltype == SEL_WAND ? 1 : 0], win, NULL,
            CHOOSER_Selected, m_seltype, TAG_DONE);
    IIntuition->SetGadgetAttrs(m_penpage, win, NULL, PAGE_Current, page, TAG_DONE);
    ILayout->RethinkLayout(m_penpage, win, NULL, TRUE);
    /* The brush buttons in the toolbar: with the Brush tool only. */
    if (m_brushpage != NULL)
    {
        IIntuition->SetGadgetAttrs(m_brushpage, win, NULL, PAGE_Current, m_mode == GADID_BRUSH ? 1 : 0, TAG_DONE);
        ILayout->RethinkLayout(m_brushpage, win, NULL, TRUE);
    }
}

/* ---- the brush under the pointer ------------------------------------ */

/* The view was drawn again: what was saved under the brush, or under the
   Gradient tool's line, is gone. */
void CGUI :: PreviewLost()
{
    m_bpvalid = FALSE;
    g_linelen = 0;
}

/* The tools that show what they paint under the pointer. */
BOOL CGUI :: PreviewTool()
{
    switch (m_mode)
    {
    case GADID_BRUSH:
        return g_clip != NULL;
    case GADID_FREEHAND:
    case GADID_POINTS:
    case GADID_LINE:
    case GADID_RECTANGLE:
    case GADID_ELLIPSE:
    case GADID_ERASER:
    case GADID_POLYGON:
    case GADID_RETOUCH:
        return TRUE;
    }
    return FALSE;
}

/* Shows the brush, or the pen of the pen tools, at the pointer (window
   coordinates wx, wy) the way it would be painted, or takes it away
   (show FALSE). The pixels under it are kept and put back, like a
   sprite. The pen is shown in the pen colour, the
   Marker's as its ink will look there; the eraser's pen
   inverts what is under it. */
void CGUI :: BrushPreview(BOOL show, int32 wx, int32 wy)
{
    struct Window *win;
    struct IBox *box;
    struct RenderInfo ri = {NULL, 0, 0, RGBFB_A8R8G8B8};
    int32 s = m_scale, ix, iy, bx, by, bw, bh, vx0, vy0, vx1, vy1, w, h, i, j;
    int32 iw, ih;
    BOOL brush = m_mode == GADID_BRUSH;
    struct Box pen = {0, 0, -1, -1};
    struct Pen cur = CurrentPen();
    uint32 *buf, *under = NULL;

    if (m_win == NULL)
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    if (m_bpvalid)
    {
        ri.Memory = m_bpsave;
        ri.BytesPerRow = m_bpw * 4;
        IP96->p96WritePixelArray(&ri, 0, 0, win->RPort, m_bpx, m_bpy, m_bpw, m_bph);
        m_bpvalid = FALSE;
    }
    if (!show || !PreviewTool() || m_proj == NULL || m_stroking || m_symdrag)
        return;
    IIntuition->GetAttr(SPACE_AreaBox, (Object *)m_spacegad, (uint32 *)&box);
    if (wx < box->Left || wy < box->Top || wx >= box->Left + box->Width || wy >= box->Top + box->Height)
        return;
    GetOffsets(&m_xoffset, &m_yoffset);
    iw = m_proj->GetWidth();
    ih = m_proj->GetHeight();
    ix = floordiv(wx - box->Left, s) + m_xoffset;
    iy = floordiv(wy - box->Top, s) + m_yoffset;
    if (brush)
    {
        bx = ix - g_clipw / 2;      /* brush's top left in image pixels */
        by = iy - g_cliph / 2;
        bw = g_clipw;
        bh = g_cliph;
    }
    else
    {
        /* The pen's coverage, as one dot of a stroke would have it. */
        if (m_smask == NULL && (m_smask = (unsigned char *)malloc(SIZE * SIZE)) != NULL)
            memset(m_smask, 0, SIZE * SIZE);
        if (m_smask == NULL)
            return;
        /* The Retouch tool has no colour: only its pen's outline. */
        if (m_mode == GADID_RETOUCH)
        {
            cur.type = PEN_PEN;
            cur.aa = FALSE;
        }
        Segment(m_smask, iw, ih, ix, iy, ix, iy, &cur, &pen);
        if (pen.x0 > pen.x1)
            return;
        bx = pen.x0;
        by = pen.y0;
        bw = pen.x1 - pen.x0 + 1;
        bh = pen.y1 - pen.y0 + 1;
    }
    /* Only where it would be painted: inside the icon and the view. */
    vx0 = max((max(bx, 0) - m_xoffset) * s, 0);
    vy0 = max((max(by, 0) - m_yoffset) * s, 0);
    vx1 = min((min(bx + bw, iw) - m_xoffset) * s, (box->Width / s) * s) - 1;
    vy1 = min((min(by + bh, ih) - m_yoffset) * s, (box->Height / s) * s) - 1;
    w = vx1 - vx0 + 1;
    h = vy1 - vy0 + 1;
    buf = NULL;
    if (w > 0 && h > 0)
    {
        free(m_bpsave);
        if ((m_bpsave = (uint32 *)malloc(w * h * 4)) == NULL || (buf = (uint32 *)malloc(w * h * 4)) == NULL)
        {
            free(m_bpsave);
            m_bpsave = NULL;
        }
    }
    if (buf != NULL)
    {
        m_bpx = box->Left + vx0;
        m_bpy = box->Top + vy0;
        m_bpw = w;
        m_bph = h;
        ri.Memory = m_bpsave;
        ri.BytesPerRow = w * 4;
        IP96->p96ReadPixelArray(&ri, 0, 0, win->RPort, m_bpx, m_bpy, w, h);
        /* The box of a pen is inside the icon. Without memory: as the
           other pens. */
        if (!brush && InkTool() && (under = (uint32 *)malloc(bw * bh * 4)) != NULL)
        {
            struct RenderInfo ui = {under, (UWORD)(bw * 4), 0, RGBFB_A8R8G8B8};
            struct RastPort rp;

            IGraphics->InitRastPort(&rp);
            rp.BitMap = m_proj->GetBitMap(m_state);
            IP96->p96ReadPixelArray(&ui, 0, 0, &rp, bx, by, bw, bh);
        }
        for (j = 0; j < h; j++)
            for (i = 0; i < w; i++)
            {
                int32 px = (vx0 + i) / s + m_xoffset, py = (vy0 + j) / s + m_yoffset;
                uint32 d = m_bpsave[j * w + i], c, a, out = 0;
                int k;

                if (brush)
                {
                    c = g_clip[(py - by) * g_clipw + (px - bx)];
                    a = c >> 24;
                    if (m_brushmode == BRUSHM_ERASE)
                        c = ~d;             /* as the eraser shows */
                    else if (m_brushmode == BRUSHM_COLOUR)
                    {
                        /* The shape in the colour it paints. */
                        if (m_alphamode)
                            c = (uint32)m_alpha * 0x00010101;
                        else
                        {
                            c = m_color;
                            a = a * (m_color >> 24) / 255;
                        }
                    }
                    else if (m_alphamode)
                        c = 0xFFFFFFFF;     /* the alpha view is grey */
                }
                else
                {
                    a = m_smask[py * SIZE + px];
                    if (m_mode == GADID_RETOUCH)
                    {
                        /* Black on light, white on dark. */
                        c = ((d >> 16) & 0xFF) + ((d >> 7) & 0x1FE) + (d & 0xFF) >= 512 ? 0 : 0xFFFFFF;
                        if (px > pen.x0 && px < pen.x1 && py > pen.y0 && py < pen.y1 &&
                            m_smask[py * SIZE + px - 1] && m_smask[py * SIZE + px + 1] &&
                            m_smask[(py - 1) * SIZE + px] && m_smask[(py + 1) * SIZE + px])
                            a = 0;
                    }
                    else if (m_mode == GADID_ERASER)
                        c = ~d;
                    else if (m_alphamode)
                    {
                        uint32 g = m_color >> 24;
                        c = (g << 16) | (g << 8) | g;
                    }
                    else
                    {
                        c = m_color;
                        a = a * (m_color >> 24) / 255;  /* as faint as it paints */
                        if (under != NULL)
                        {
                            /* The ink filters what the layer has there. */
                            uint32 u = under[(py - by) * bw + (px - bx)], ba = u >> 24, e = 0;

                            for (k = 0; k < 24; k += 8)
                            {
                                uint32 q = (c >> k) & 0xFF;
                                e |= (q * (255 - ba) + q * ((u >> k) & 0xFF) / 255 * ba) / 255 << k;
                            }
                            c = e;
                        }
                    }
                }
                /* Only where it paints; the Retouch pen is an outline. */
                if (m_mode != GADID_RETOUCH && !Selected(px, py))
                    a = 0;
                for (k = 0; k < 24; k += 8)
                    out |= ((((c >> k) & 0xFF) * a + ((d >> k) & 0xFF) * (255 - a)) / 255) << k;
                buf[j * w + i] = 0xFF000000 | out;
            }
        ri.Memory = buf;
        IP96->p96WritePixelArray(&ri, 0, 0, win->RPort, m_bpx, m_bpy, w, h);
        free(buf);
        free(under);
        m_bpvalid = TRUE;
    }
    if (!brush)
        for (j = pen.y0; j <= pen.y1; j++)
            memset(m_smask + j * SIZE + pen.x0, 0, pen.x1 - pen.x0 + 1);
}

/* ---- Crop to selection (the Select tool's panel) ---------------------- */

/* The icon becomes the selection. */
void CGUI :: CropToSelection()
{
    int32 x0, y0, x1, y1, w, h;
    char text[300];

    if (m_proj == NULL || m_proj->IsImage() || IsSharedDoc(m_proj))
        return;
    SelectPending();
    if (!GetSelection(&x0, &y0, &x1, &y1))
    {
        Ask(MainWindow(), "Select a part of the icon first.", "OK", NULL);
        return;
    }
    w = x1 - x0 + 1;
    h = y1 - y0 + 1;
    if (w < 16 || h < 16)
    {
        Ask(MainWindow(), "An icon is 16 x 16 at least:\nselect a larger part.", "OK", NULL);
        return;
    }
    if (w == (int32)m_proj->GetWidth() && h == (int32)m_proj->GetHeight())
        return;
    snprintf(text, sizeof(text), "Crop the icon to %ld x %ld?\n"
        "What is outside %s, in every\n"
        "layer and in both images. Undo takes each layer\n"
        "back, but not the size nor where the shared\n"
        "layers are.", (long)w, (long)h,
        m_sel.mask != NULL ? "the rectangle around\nthe selection is lost" : "the selection is lost");
    if (Ask(MainWindow(), "%s", "Crop|Cancel", text) == 0)
        return;
    CropIcon(x0, y0, w, h);
}

/* Every layer of the icon's own, hidden ones too, in both images, each as
   its own undo step (the size stays when they are undone; Icon size...
   changes it). Shared layers keep their place on the picture. What is
   beyond the icon's edges is not taken in. */
BOOL CGUI :: CropIcon(int32 x0, int32 y0, int32 w, int32 h)
{
    struct RenderInfo ri = {NULL, SIZE * 4, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    uint32 *src, *dst;
    int32 ow = m_proj->GetWidth(), oh = m_proj->GetHeight(), x, y;
    int i, s, cur, oldstate = m_state, oldalpha = m_alphamode;
    BOOL ok = TRUE, nofont = FALSE;

    if ((src = (uint32 *)malloc(SIZE * SIZE * 4)) == NULL || (dst = (uint32 *)malloc(SIZE * SIZE * 4)) == NULL)
    {
        free(src);
        Ask(MainWindow(), "Not enough memory to change the icon.", "OK", NULL);
        return FALSE;
    }
    CancelStroke();
    EndPolygon();
    if (m_alphamode)
        CopyAlphaToARGB();
    cur = m_proj->GetCurLayer();
    IGraphics->InitRastPort(&rp);
    m_alphamode = 0;
    for (s = 0; s < 2 && ok; s++)
        for (i = 0; i < m_proj->GetNumLayers() && ok; i++)
        {
            int err = 1;

            if (m_proj->IsText(i, s))
            {
                /* A text moves with the pixels and stays text: drawn
                   again, so a part cut off comes back with a larger
                   size. Without its font it becomes pixels, cropped
                   as any layer's. */
                struct TextParams t = *m_proj->GetLayer(i)->text[s];

                t.x -= x0 * 64;
                t.y -= y0 * 64;
                TextClamp(&t);
                SelectLayer(i);
                m_state = s;
                if ((err = StoreText(s, &t)) == 1)
                {
                    err = StoreText(s, NULL) != 0 ? 2 : 1;
                    nofont |= err == 1;
                }
                if (err == 2)
                    ok = FALSE;
            }
            if (err == 1 && ok && !m_proj->IsShared(i))
            {
                rp.BitMap = m_proj->LayerBitMap(i, s);
                ri.Memory = src;
                IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, SIZE, SIZE);
                memset(dst, 0, SIZE * SIZE * 4);
                for (y = max(0, -y0); y < h && y0 + y < oh; y++)
                    for (x = max(0, -x0); x < w && x0 + x < ow; x++)
                        dst[y * SIZE + x] = src[(y0 + y) * SIZE + x0 + x];
                SelectLayer(i);
                m_state = s;
                if (StoreRegion(dst, SIZE, 0, 0, SIZE, SIZE))
                    WriteRegion(dst, SIZE, 0, 0, SIZE, SIZE);
                else
                    ok = FALSE;
            }
        }
    m_state = oldstate;
    SelectLayer(cur);
    m_alphamode = oldalpha;
    free(src);
    free(dst);
    if (!ok)
    {
        if (m_alphamode)
            CopyARGBToAlpha();
        LayersChanged();
        Ask(MainWindow(), "Not enough memory to change every layer: the icon\n"
            "keeps its size, and the layers changed so far\n"
            "are moved. Undo takes them back.%s", "OK",
            (APTR)(nofont ? "\nA text whose font is missing was made pixels." : ""));
        return FALSE;
    }
    /* A shared layer stays where it was on the picture: its place is
       from the centre, which moved. */
    m_proj->SetWidth(w);
    m_proj->SetHeight(h);
    m_proj->KeepSharedPlaces(ow, oh, -x0, -y0);
    /* A mirror line that was moved stays on the picture. */
    if (m_symat[0] >= 0)
        m_symat[0] = max(0, m_symat[0] - 2 * (int)x0);
    if (m_symat[1] >= 0)
        m_symat[1] = max(0, m_symat[1] - 2 * (int)y0);
    if (m_proj->HasShared())
    {
        char dir[1024];

        m_proj->ReloadShared(SharedDir(dir, sizeof(dir)) ? dir : NULL);
    }
    ClearSelection();
    if (m_alphamode)
        CopyARGBToAlpha();
    MarkChanged();
    LayersChanged();
    ShowDoc();
    if (nofont)
        Ask(MainWindow(), "A text's font is not on this Amiga: that text\n"
            "layer was made pixels to move it (two Undo steps\n"
            "take it back).", "OK", NULL);
    return TRUE;
}

/* A shared layer whose file is missing is not seen, so Trim and Centre
   cannot measure the icon: says so. */
BOOL CGUI :: SharedMissing()
{
    int m = m_proj->FirstMissing();

    if (m < 0)
        return FALSE;
    Ask(MainWindow(), "The shared layer \"%s\" is missing: without it\n"
        "the drawing cannot be measured.", "OK", m_proj->GetLayer(m)->shared);
    return TRUE;
}

/* The icon as small as what is seen of it: measured in both images
   together, with the effects. */
void CGUI :: Trim()
{
    int box[4], r[4], q[4], how;
    int32 w, h;
    char text[400], size[80];
    BOOL plain, square;

    if (m_proj == NULL || m_proj->IsImage())
        return;
    if (IsSharedDoc(m_proj))
    {
        Ask(MainWindow(), "A shared layer is not trimmed: its size would\n"
            "move it in every icon that has it.", "OK", NULL);
        return;
    }
    if (SharedMissing())
        return;
    CancelStroke();
    EndPolygon();
    if (m_alphamode)
        CopyAlphaToARGB();
    if (!m_proj->ContentBox(box))
    {
        Ask(MainWindow(), "There is nothing to see in this icon.", "OK", NULL);
        return;
    }
    w = m_proj->GetWidth();
    h = m_proj->GetHeight();
    FxTrim(box, FALSE, r);
    FxTrim(box, TRUE, q);
    plain = r[2] != w || r[3] != h;
    square = (q[2] != w || q[3] != h) && r[2] != r[3];
    if (!plain && !square)
    {
        Ask(MainWindow(), "This icon has no empty edges to trim.", "OK", NULL);
        return;
    }
    if (plain && square)
        snprintf(size, sizeof(size), "%ld x %ld, or square to %ld x %ld", (long)r[2], (long)r[3], (long)q[2], (long)q[3]);
    else if (plain)
        snprintf(size, sizeof(size), "%ld x %ld", (long)r[2], (long)r[3]);
    else
        snprintf(size, sizeof(size), "%ld x %ld", (long)q[2], (long)q[3]);
    snprintf(text, sizeof(text), "Trim the icon from %ld x %ld to %s?\n"
        "This cuts every layer, in both images. Undo takes\n"
        "each layer back, but not the size nor where the\n"
        "shared layers are.", (long)w, (long)h, size);
    how = Ask(MainWindow(), "%s", plain && square ? "Trim|Trim square|Cancel" : plain ? "Trim|Cancel" : "Trim square|Cancel", text);
    if (how == 0)
        return;
    if (!plain || how == 2)
        memcpy(r, q, sizeof(r));
    CropIcon(r[0], r[1], r[2], r[3]);
}

/* What is seen of the icon to its middle, in both images by the same
   way: every layer moves. */
void CGUI :: Centre()
{
    int box[4], dx, dy;

    if (m_proj == NULL || m_proj->IsImage())
        return;
    if (SharedMissing())
        return;
    CancelStroke();
    EndPolygon();
    if (m_alphamode)
        CopyAlphaToARGB();
    if (!m_proj->ContentBox(box))
    {
        Ask(MainWindow(), "There is nothing to see in this icon.", "OK", NULL);
        return;
    }
    FxCentre(box, m_proj->GetWidth(), m_proj->GetHeight(), &dx, &dy);
    if (dx == 0 && dy == 0)
    {
        Ask(MainWindow(), "The drawing is in the middle already.", "OK", NULL);
        return;
    }
    CropIcon(-dx, -dy, m_proj->GetWidth(), m_proj->GetHeight());
}

/* New icon from selection: what is seen in the selection (all shown
   layers, merged, in both images) as a new icon of that size, beside
   this one. A picture tab: New Icon from Picture with its selection. */
void CGUI :: NewIconFromSelection()
{
    char name[108], path[1024], from[1024];
    uint32 *buf, *img[2];
    int32 x0, y0, x1, y1, w, h, j;
    int s;
    CProject *src = m_proj;

    if (m_proj == NULL)
        return;
    if (m_proj->IsImage())
    {
        NewIconFromPicture(FALSE);
        return;
    }
    /* Not in the shared drawer: it holds shared layers only. */
    if (IsSharedDoc(m_proj))
    {
        Ask(MainWindow(), "A new icon cannot be made in the shared drawer:\n"
            "use Copy merged and paste it into an icon.", "OK", NULL);
        return;
    }
    SelectPending();
    if (!GetSelection(&x0, &y0, &x1, &y1))
    {
        Ask(MainWindow(), "Select a part of the icon first.", "OK", NULL);
        return;
    }
    w = x1 - x0 + 1;
    h = y1 - y0 + 1;
    if (w < 16 || h < 16)
    {
        Ask(MainWindow(), "An icon is 16 x 16 at least:\nselect a larger part.", "OK", NULL);
        return;
    }
    if (PolyTool())
        RestoreTemp();
    snprintf(from, sizeof(from), "%s", m_proj->GetName());
    snprintf(name, sizeof(name), "%s_part", (const char *)IDOS->FilePart(from));
    /* An icon not saved yet has no drawer: the project's, or none (Save
       then asks where, as for a new icon). */
    if (strchr(from, ':') == NULL)
    {
        if (m_projroot[0] != '\0')
        {
            snprintf(from, sizeof(from), "%s", m_projroot);
            IDOS->AddPart(from, name, sizeof(from));
        }
        else
            from[0] = '\0';
    }
    if (from[0] == '\0')
        snprintf(path, sizeof(path), "%s", defname);
    else
        do
            if (!AskName("New icon from selection", "Name of the new icon:", name, sizeof(name), NULL, NULL))
                return;
        while (!NewIconName(from, name, path, sizeof(path)));
    buf = (uint32 *)malloc(SIZE * SIZE * 4);
    img[0] = (uint32 *)malloc(w * h * 4);
    img[1] = (uint32 *)malloc(w * h * 4);
    if (buf != NULL && img[0] != NULL && img[1] != NULL)
    {
        /* The current layer's alpha edits into its pixels first, as
           Copy Merged does. */
        if (m_alphamode)
            CopyAlphaToARGB();
        for (s = 0; s < 2; s++)
        {
            m_proj->Compose(s, 0, m_proj->GetNumLayers(), x0, y0, x1, y1, buf);
            for (j = y0; j <= y1; j++)
                memcpy(img[s] + (j - y0) * w, buf + j * SIZE + x0, w * 4);
            MaskCopy(img[s], x0, y0, x1, y1);
        }
        /* No new tab (too many): this one keeps its selection. */
        {
            struct SelArea keep;

            SelCopy(&keep, &m_sel);
            if (!OpenNewIcon(img[0], img[1], w, h, path) && m_proj == src)
            {
                SetSelection(&keep);
                ShowDoc();
            }
            SelFree(&keep);
        }
    }
    else
        Ask(MainWindow(), "Not enough memory for the new icon.", "OK", NULL);
    free(buf);
    free(img[0]);
    free(img[1]);
}

/* Del: the selection in the current layer and image made transparent
   (in alpha mode its alpha only), as one step of undo. */
void CGUI :: DeleteSelected()
{
    int32 x0, y0, x1, y1, w, h, i, j;
    uint32 *cur, *out;

    SelectPending();
    if (m_proj == NULL || m_proj->IsImage() || !GetSelection(&x0, &y0, &x1, &y1) || LockedNote())
        return;
    if (PolyTool())
        RestoreTemp();
    CancelStroke();
    w = x1 - x0 + 1;
    h = y1 - y0 + 1;
    if ((cur = (uint32 *)malloc(SIZE * SIZE * 4)) == NULL)
        return;
    if ((out = (uint32 *)malloc(w * h * 4)) == NULL || !ReadCurrent(cur))
    {
        free(out);
        free(cur);
        return;
    }
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
        {
            uint32 c = cur[(y0 + j) * SIZE + x0 + i];

            out[j * w + i] = !Selected(x0 + i, y0 + j) ? c : m_alphamode ? c & 0x00FFFFFF : 0;
        }
    free(cur);
    if (StoreRegion(out, w, x0, y0, w, h))
        WriteRegion(out, w, x0, y0, w, h);
    free(out);
    ShowDoc();
}
