/* Image effects: size, colours, tint, brightness, bevel, inner shadow,
   gloss, outline, glow and shadow. See effects.h. */

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "effects.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* The stock AmigaOS 4 selected images, measured on the icons in SYS:
   (darkness on about 420 of 550 icons, the glow fitted on the icons
   whose selected image has the same shape as the normal one):
   every colour channel 84 darker, and a glow in (250,200,0) behind the
   picture. The glow at a pixel is the largest alpha(neighbour) / 255 *
   glow_profile[distance] (fitted to within about 3 alpha levels). */
#define GLOW_R 250
#define GLOW_G 200
#define GLOW_B 0
static const double glow_profile[] = {191, 182, 118, 62, 24, 0};
#define PROFILE_LEN ((int)(sizeof(glow_profile) / sizeof(glow_profile[0])))

const int fx_default_brightness = -84;
const int fx_default_glow = PROFILE_LEN - 1;

void FxReset(struct FxParams *p)
{
    p->brightness = 0;
    p->glow = 0;
    p->size = 100;
    p->shadowx = 0;
    p->shadowy = 0;
    p->shadowsoft = 0;
    p->shadowcolor = 0x000000;  /* callers set the colour they use */
    p->outline = 0;
    p->outlinecolor = 0x000000;
    p->fade = 0;
    p->blend = FX_BLEND_NORMAL;
    p->tint = 0;
    p->tintcolor = 0x000000;
    p->bevel = 0;
    p->bevelstrength = 0;
    p->bevelangle = 0;
    p->bevelin = 0;
    p->hue = 0;
    p->saturation = 0;
    p->contrast = 0;
    p->inner = 0;
    p->innerx = p->innery = 0;
    p->innersoft = 0;
    p->innercolor = 0x000000;
    p->gloss = 0;
    p->glosssize = 0;
    p->glosscurve = 0;
}

static inline int clamp255(int v)
{
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

/* ---- size --------------------------------------------------------- */

/* Premultiplied bilinear sample at (x, y) in pixel-centre coordinates;
   outside the picture is transparent. */
static void sample(const uint32_t *src, int w, int h, int stride, double x, double y, double acc[4])
{
    int x0 = (int)floor(x), y0 = (int)floor(y);
    double fx = x - x0, fy = y - y0;
    int i, j;

    for (j = 0; j < 2; j++)
    {
        int yy = y0 + j;
        double wy = j ? fy : 1.0 - fy;
        if (yy < 0 || yy >= h || wy == 0.0)
            continue;
        for (i = 0; i < 2; i++)
        {
            int xx = x0 + i;
            double wt = wy * (i ? fx : 1.0 - fx);
            uint32_t c;
            double a;
            if (xx < 0 || xx >= w || wt == 0.0)
                continue;
            c = src[yy * stride + xx];
            a = (c >> 24) * wt;
            acc[0] += a;
            acc[1] += ((c >> 16) & 0xFF) * a;
            acc[2] += ((c >> 8) & 0xFF) * a;
            acc[3] += (c & 0xFF) * a;
        }
    }
}

/* Scales the pixels about the centre of the picture; the picture keeps
   its size. Pixels moved outside are lost. */
static void resize(const uint32_t *src, uint32_t *dst, int w, int h, int stride, int percent)
{
    double k = percent / 100.0;
    double cx = w / 2.0, cy = h / 2.0;
    int n = k < 1.0 ? (int)ceil(1.0 / k) + 1 : 1;   /* samples per axis */
    int x, y, i, j;

    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            double acc[4] = {0, 0, 0, 0};
            uint32_t out = 0;
            for (j = 0; j < n; j++)
                for (i = 0; i < n; i++)
                {
                    double dx = x + (i + 0.5) / n, dy = y + (j + 0.5) / n;
                    sample(src, w, h, stride, cx + (dx - cx) / k - 0.5, cy + (dy - cy) / k - 0.5, acc);
                }
            if (acc[0] > 0.0)
            {
                int a = clamp255((int)(acc[0] / (n * n) + 0.5));
                out = (uint32_t)a << 24 |
                    (uint32_t)clamp255((int)(acc[1] / acc[0] + 0.5)) << 16 |
                    (uint32_t)clamp255((int)(acc[2] / acc[0] + 0.5)) << 8 |
                    (uint32_t)clamp255((int)(acc[3] / acc[0] + 0.5));
                if (a == 0)
                    out = 0;
            }
            dst[y * stride + x] = out;
        }
}

/* ---- transform ---------------------------------------------------- */

void FxXformReset(struct FxXform *t)
{
    t->size = 100;
    t->angle = 0;
    t->flipx = 0;
    t->flipy = 0;
    t->cx2 = FX_MIDDLE;
    t->cy2 = FX_MIDDLE;
    t->dx = 0;
    t->dy = 0;
    t->skewx = 0;
    t->skewy = 0;
    t->perspx = 0;
    t->perspy = 0;
    t->sharp = 0;
}

int FxXformChanges(const struct FxXform *t)
{
    return t->size != 100 || t->angle != 0 || t->flipx || t->flipy || t->dx != 0 || t->dy != 0 ||
        FxXformWarps(t);
}

int FxXformWarps(const struct FxXform *t)
{
    return t->skewx != 0 || t->skewy != 0 || t->perspx != 0 || t->perspy != 0;
}

/* 3 x 3 matrices, by rows, on (x, y, 1): m = a after m. */
static void after(double m[9], const double a[9])
{
    double o[9];
    int i, j;

    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            o[i * 3 + j] = a[i * 3] * m[j] + a[i * 3 + 1] * m[3 + j] + a[i * 3 + 2] * m[6 + j];
    memcpy(m, o, sizeof(o));
}

/* A perspective along one axis, about 0: the side `narrow` pixels away
   shrinks to 1 - p of the other one, `wide` pixels away the other way,
   which keeps its size. A point d toward the narrow side is scaled by
   s / (1 + g * d). */
static void perspective(double p, double narrow, double wide, double *s, double *g)
{
    if (narrow < 0.0) narrow = 0.0;     /* the centre is outside */
    if (wide < 0.0) wide = 0.0;
    *g = p / (wide + (1.0 - p) * narrow);
    *s = 1.0 - *g * wide;
}

/* All of a change as the matrix from the picture made to its source
   (homogeneous: a point with a last part of 0 or less has none). */
static void backwards(const struct FxXform *t, double cx, double cy, int w, int h, double inv[9])
{
    double k = t->size / 100.0, a = t->angle * M_PI / 180.0, s, g, det;
    double ca = k * cos(a), sa = k * sin(a), fx = t->flipx ? -1.0 : 1.0, fy = t->flipy ? -1.0 : 1.0;
    double m[9] = {1, 0, -cx, 0, 1, -cy, 0, 0, 1};
    double turn[9] = {ca * fx, -sa * fy, 0, sa * fx, ca * fy, 0, 0, 0, 1};
    double skewx[9] = {1, -tan(t->skewx * M_PI / 180.0), 0, 0, 1, 0, 0, 0, 1};
    double skewy[9] = {1, 0, 0, -tan(t->skewy * M_PI / 180.0), 1, 0, 0, 0, 1};
    double place[9] = {1, 0, cx + t->dx, 0, 1, cy + t->dy, 0, 0, 1};
    int i;

    after(m, turn);
    after(m, skewx);
    after(m, skewy);
    if (t->perspx != 0)
    {
        int right = t->perspx > 0;

        perspective(abs(t->perspx) / 100.0, right ? w - cx : cx, right ? cx : w - cx, &s, &g);
        double px[9] = {s, 0, 0, 0, s, 0, right ? g : -g, 0, 1};
        after(m, px);
    }
    if (t->perspy != 0)
    {
        int top = t->perspy > 0;

        perspective(abs(t->perspy) / 100.0, top ? cy : h - cy, top ? h - cy : cy, &s, &g);
        double py[9] = {s, 0, 0, 0, s, 0, 0, top ? -g : g, 1};
        after(m, py);
    }
    after(m, place);
    inv[0] = m[4] * m[8] - m[5] * m[7];
    inv[1] = m[2] * m[7] - m[1] * m[8];
    inv[2] = m[1] * m[5] - m[2] * m[4];
    inv[3] = m[5] * m[6] - m[3] * m[8];
    inv[4] = m[0] * m[8] - m[2] * m[6];
    inv[5] = m[2] * m[3] - m[0] * m[5];
    inv[6] = m[3] * m[7] - m[4] * m[6];
    inv[7] = m[1] * m[6] - m[0] * m[7];
    inv[8] = m[0] * m[4] - m[1] * m[3];
    det = m[0] * inv[0] + m[1] * inv[3] + m[2] * inv[6];
    for (i = 0; i < 9; i++)
        inv[i] /= det;
}

static uint32_t unpremul(const double acc[4], double total);

/* The pixel that has the point (x, y), counted from the picture's top
   left edge; 0 outside it. On a pixel edge the one after it: a little
   added, so that rounding does not decide. */
static uint32_t nearest(const uint32_t *src, int w, int h, int stride, double x, double y)
{
    x = floor(x + 1e-6);
    y = floor(y + 1e-6);
    if (x < 0.0 || y < 0.0 || x >= w || y >= h)
        return 0;
    return src[(int)y * stride + (int)x];
}

/* FxTransform with a skew or a perspective: one resample, with more
   samples for a pixel where the picture gets smaller. */
static void warp(const uint32_t *src, uint32_t *dst, int w, int h, int stride, const struct FxXform *t,
    double cx, double cy)
{
    double m[9];
    int x, y, i, j;

    backwards(t, cx, cy, w, h, m);
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            double px = x + 0.5, py = y + 0.5, d = m[6] * px + m[7] * py + m[8];
            double acc[4] = {0, 0, 0, 0}, sx, sy, ax, ay, bx, by, len;
            int n = 1;

            dst[y * stride + x] = 0;
            if (d <= 0.0)
                continue;
            sx = (m[0] * px + m[1] * py + m[2]) / d;
            sy = (m[3] * px + m[4] * py + m[5]) / d;
            if (t->sharp)
            {
                dst[y * stride + x] = nearest(src, w, h, stride, sx, sy);
                continue;
            }
            /* How far apart in the source its neighbours are. */
            ax = (m[0] - sx * m[6]) / d;
            ay = (m[3] - sy * m[6]) / d;
            bx = (m[1] - sx * m[7]) / d;
            by = (m[4] - sy * m[7]) / d;
            len = sqrt(ax * ax + ay * ay > bx * bx + by * by ? ax * ax + ay * ay : bx * bx + by * by);
            if (sx < -2.0 - 2.0 * len || sy < -2.0 - 2.0 * len || sx > w + 2.0 + 2.0 * len || sy > h + 2.0 + 2.0 * len)
                continue;
            if (len > 1.0001)
                n = len > 7.0 ? 8 : (int)ceil(len) + 1;
            for (j = 0; j < n; j++)
                for (i = 0; i < n; i++)
                {
                    double qx = x + (i + 0.5) / n, qy = y + (j + 0.5) / n;

                    if ((d = m[6] * qx + m[7] * qy + m[8]) > 0.0)
                        sample(src, w, h, stride, (m[0] * qx + m[1] * qy + m[2]) / d - 0.5,
                            (m[3] * qx + m[4] * qy + m[5]) / d - 0.5, acc);
                }
            dst[y * stride + x] = unpremul(acc, n * n);
        }
}

/* v / 2, rounded down (toward the top left) also for odd negative v. */
static inline int half_down(int v)
{
    return v >= 0 ? v / 2 : -((1 - v) / 2);
}

void FxTransform(const uint32_t *src, uint32_t *dst, int w, int h, int stride, const struct FxXform *t)
{
    int x, y;
    /* The centre, doubled so that a pixel edge or middle is whole. */
    int c2x = t->cx2 == FX_MIDDLE ? w : t->cx2, c2y = t->cy2 == FX_MIDDLE ? h : t->cy2;

    if (FxXformWarps(t))
        warp(src, dst, w, h, stride, t, c2x / 2.0, c2y / 2.0);
    else if (t->size == 100 && t->angle % 90 == 0)
    {
        /* Exact: every pixel comes from one pixel. Offsets of pixel
           middles from the centre are doubled so that they stay whole
           numbers. */
        int q = ((t->angle / 90) % 4 + 4) % 4;  /* clockwise quarter turns */

        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
            {
                /* Back through the move first. */
                int ox = 2 * (x - t->dx) + 1 - c2x, oy = 2 * (y - t->dy) + 1 - c2y, sx2, sy2, sx, sy;

                /* Back through the turn: a quarter turn clockwise moves
                   (dx, dy) to (-dy, dx). */
                switch (q)
                {
                case 0: sx2 = ox; sy2 = oy; break;
                case 1: sx2 = oy; sy2 = -ox; break;
                case 2: sx2 = -ox; sy2 = -oy; break;
                default: sx2 = -oy; sy2 = ox; break;
                }
                sx = half_down(sx2 + c2x - 1);
                sy = half_down(sy2 + c2y - 1);
                /* Back through the flips, about the centre too. */
                if (t->flipx)
                    sx = c2x - 1 - sx;
                if (t->flipy)
                    sy = c2y - 1 - sy;
                dst[y * stride + x] = (sx >= 0 && sx < w && sy >= 0 && sy < h) ? src[sy * stride + sx] : 0;
            }
    }
    else
    {
        /* One resample for rotation and size, as resize() does for the
           size alone (the same result at angle 0 without flips). */
        double k = t->size / 100.0, a = t->angle * M_PI / 180.0;
        double ca = cos(a), sa = sin(a);
        double cx = c2x / 2.0, cy = c2y / 2.0;
        int n = k < 1.0 ? (int)ceil(1.0 / k) + 1 : 1;   /* samples per axis */
        /* The picture's corner furthest from the centre, and a pixel's
           own size there. */
        double fx = cx > w / 2.0 ? cx : w - cx, fy = cy > h / 2.0 ? cy : h - cy;
        double far = sqrt(fx * fx + fy * fy) + 1.0 / k + 2.0;
        int i, j;

        if (t->sharp)
            n = 1;
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
            {
                double acc[4] = {0, 0, 0, 0};
                uint32_t out = 0;
                /* Its middle, from the centre: nothing of the picture is
                   near when it is further out than all of that. */
                double mx = (x - t->dx + 0.5 - cx) / k, my = (y - t->dy + 0.5 - cy) / k;

                if (mx * mx + my * my > far * far)
                {
                    dst[y * stride + x] = 0;
                    continue;
                }
                for (j = 0; j < n; j++)
                    for (i = 0; i < n; i++)
                    {
                        /* Back through the move, then the size. */
                        double dx = (x - t->dx + (i + 0.5) / n - cx) / k, dy = (y - t->dy + (j + 0.5) / n - cy) / k;
                        /* Back through the turn (clockwise on the screen,
                           where y grows downward), then the flips. */
                        double sx = cx + dx * ca + dy * sa, sy = cy - dx * sa + dy * ca;
                        if (t->flipx)
                            sx = 2.0 * cx - sx;
                        if (t->flipy)
                            sy = 2.0 * cy - sy;
                        if (t->sharp)
                        {
                            out = nearest(src, w, h, stride, sx, sy);
                            continue;
                        }
                        sample(src, w, h, stride, sx - 0.5, sy - 0.5, acc);
                    }
                if (acc[0] > 0.0)
                {
                    int al = clamp255((int)(acc[0] / (n * n) + 0.5));
                    if (al != 0)
                        out = (uint32_t)al << 24 |
                            (uint32_t)clamp255((int)(acc[1] / acc[0] + 0.5)) << 16 |
                            (uint32_t)clamp255((int)(acc[2] / acc[0] + 0.5)) << 8 |
                            (uint32_t)clamp255((int)(acc[3] / acc[0] + 0.5));
                }
                dst[y * stride + x] = out;
            }
    }
}

void FxContent(const uint32_t *px, int w, int h, int stride, int box[4])
{
    int x, y;

    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            if (px[y * stride + x] >> 24 > FX_UNSEEN)
            {
                if (box[0] > box[2])
                {
                    box[0] = box[2] = x;
                    box[1] = box[3] = y;
                }
                if (x < box[0]) box[0] = x;
                if (x > box[2]) box[2] = x;
                if (y > box[3]) box[3] = y;
                if (y < box[1]) box[1] = y;
            }
}

void FxTrim(const int box[4], int square, int rect[4])
{
    int cw = box[2] - box[0] + 1, ch = box[3] - box[1] + 1;
    int w = cw < 16 ? 16 : cw, h = ch < 16 ? 16 : ch;

    if (square)
        w = h = w > h ? w : h;
    rect[0] = box[0] - (w - cw) / 2;
    rect[1] = box[1] - (h - ch) / 2;
    rect[2] = w;
    rect[3] = h;
}

void FxCentre(const int box[4], int w, int h, int *dx, int *dy)
{
    /* The space on the right less that on the left. */
    *dx = (w - 1 - box[2] - box[0]) / 2;
    *dy = (h - 1 - box[3] - box[1]) / 2;
}

/* From premultiplied sums (alpha sum a over weight total) to a pixel. */
static uint32_t unpremul(const double acc[4], double total)
{
    int a;

    if (acc[0] <= 0.0 || total <= 0.0)
        return 0;
    a = clamp255((int)(acc[0] / total + 0.5));
    if (a == 0)
        return 0;
    return (uint32_t)a << 24 |
        (uint32_t)clamp255((int)(acc[1] / acc[0] + 0.5)) << 16 |
        (uint32_t)clamp255((int)(acc[2] / acc[0] + 0.5)) << 8 |
        (uint32_t)clamp255((int)(acc[3] / acc[0] + 0.5));
}

void FxScale(const uint32_t *src, int sw, int sh, int sstride, uint32_t *dst, int dw, int dh, int dstride)
{
    double kx = (double)sw / dw, ky = (double)sh / dh;
    int x, y, sx, sy;

    for (y = 0; y < dh; y++)
        for (x = 0; x < dw; x++)
        {
            double acc[4] = {0, 0, 0, 0}, total = 0.0;

            if (kx <= 1.0 && ky <= 1.0)
            {
                /* Larger: bilinear at the pixel's centre, clamped to the
                   picture's edge pixels. */
                double cx = (x + 0.5) * kx - 0.5, cy = (y + 0.5) * ky - 0.5;

                if (cx < 0.0) cx = 0.0;
                if (cy < 0.0) cy = 0.0;
                if (cx > sw - 1) cx = sw - 1;
                if (cy > sh - 1) cy = sh - 1;
                sample(src, sw, sh, sstride, cx, cy, acc);
                total = 1.0;
            }
            else
            {
                /* The area the pixel covers in src, edge pixels in part. */
                double fx0 = x * kx, fx1 = (x + 1) * kx, fy0 = y * ky, fy1 = (y + 1) * ky;

                for (sy = (int)fy0; sy < sh && sy < fy1; sy++)
                {
                    double wy = (sy + 1 < fy1 ? sy + 1 : fy1) - (sy > fy0 ? sy : fy0);

                    for (sx = (int)fx0; sx < sw && sx < fx1; sx++)
                    {
                        double wt = wy * ((sx + 1 < fx1 ? sx + 1 : fx1) - (sx > fx0 ? sx : fx0));
                        uint32_t c = src[sy * sstride + sx];
                        double a = (c >> 24) * wt;

                        acc[0] += a;
                        acc[1] += ((c >> 16) & 0xFF) * a;
                        acc[2] += ((c >> 8) & 0xFF) * a;
                        acc[3] += (c & 0xFF) * a;
                        total += wt;
                    }
                }
            }
            dst[y * dstride + x] = unpremul(acc, total);
        }
}

void FxScaleSharp(const uint32_t *src, int sw, int sh, int sstride, uint32_t *dst, int dw, int dh, int dstride)
{
    int x, y;

    /* The source pixel under the middle of each new one. */
    for (y = 0; y < dh; y++)
    {
        const uint32_t *row = src + (int)((int64_t)(2 * y + 1) * sh / (2 * dh)) * sstride;

        for (x = 0; x < dw; x++)
            dst[y * dstride + x] = row[(int)((int64_t)(2 * x + 1) * sw / (2 * dw))];
    }
}

/* ---- glow ---------------------------------------------------------- */

#define INF 1e20

/* One dimension of the exact Euclidean distance transform (Felzenszwalb
   and Huttenlocher): f in, squared distances out. */
static void edt1d(const double *f, double *d, int n, int *v, double *z)
{
    int k = 0, q;

    v[0] = 0;
    z[0] = -INF;
    z[1] = INF;
    for (q = 1; q < n; q++)
    {
        double s = ((f[q] + q * q) - (f[v[k]] + v[k] * v[k])) / (2.0 * q - 2.0 * v[k]);
        while (s <= z[k])
        {
            k--;
            s = ((f[q] + q * q) - (f[v[k]] + v[k] * v[k])) / (2.0 * q - 2.0 * v[k]);
        }
        k++;
        v[k] = q;
        z[k] = s;
        z[k + 1] = INF;
    }
    k = 0;
    for (q = 0; q < n; q++)
    {
        while (z[k + 1] < q)
            k++;
        d[q] = (q - v[k]) * (q - v[k]) + f[v[k]];
    }
}

/* Squared distance of every pixel to the nearest pixel of the mask. */
static int distances(const unsigned char *mask, double *dist, int w, int h)
{
    int n = w > h ? w : h;
    double *f = (double *)malloc(n * sizeof(double));
    double *d = (double *)malloc(n * sizeof(double));
    double *z = (double *)malloc((n + 1) * sizeof(double));
    int *v = (int *)malloc(n * sizeof(int));
    int x, y;

    if (f == NULL || d == NULL || z == NULL || v == NULL)
    {
        free(f); free(d); free(z); free(v);
        return 0;
    }
    for (x = 0; x < w; x++)
    {
        for (y = 0; y < h; y++)
            f[y] = mask[y * w + x] ? 0.0 : INF;
        edt1d(f, d, h, v, z);
        for (y = 0; y < h; y++)
            dist[y * w + x] = d[y];
    }
    for (y = 0; y < h; y++)
    {
        for (x = 0; x < w; x++)
            f[x] = dist[y * w + x];
        edt1d(f, d, w, v, z);
        for (x = 0; x < w; x++)
            dist[y * w + x] = d[x];
    }
    free(f); free(d); free(z); free(v);
    return 1;
}

/* The glow profile stretched to a glow `width` wide. */
static double glow_alpha(double d, int width)
{
    double t = d * fx_default_glow / width;
    int i;

    if (t >= PROFILE_LEN - 1)
        return 0.0;
    i = (int)t;
    return glow_profile[i] + (glow_profile[i + 1] - glow_profile[i]) * (t - i);
}

struct Offset
{
    int dx, dy;
    double a;   /* profile value at this distance */
};

static int cmpoffset(const void *p, const void *q)
{
    double a = ((const struct Offset *)p)->a, b = ((const struct Offset *)q)->a;
    return a < b ? 1 : (a > b ? -1 : 0);
}

/* Puts a glow behind the picture (in place). */
static int glow(uint32_t *img, int w, int h, int stride, int width)
{
    unsigned char *mask = (unsigned char *)malloc(w * h);
    double *dist = (double *)malloc(w * h * sizeof(double));
    struct Offset *offs = (struct Offset *)malloc((2 * width + 1) * (2 * width + 1) * sizeof(struct Offset));
    int x, y, i, noffs = 0;

    if (mask == NULL || dist == NULL || offs == NULL)
    {
        free(mask); free(dist); free(offs);
        return 0;
    }
    /* Offsets within reach, strongest first. */
    for (y = -width; y <= width; y++)
        for (x = -width; x <= width; x++)
        {
            double a = glow_alpha(sqrt((double)(x * x + y * y)), width);
            if (a > 0.0)
            {
                offs[noffs].dx = x;
                offs[noffs].dy = y;
                offs[noffs].a = a;
                noffs++;
            }
        }
    qsort(offs, noffs, sizeof(struct Offset), cmpoffset);
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            mask[y * w + x] = (img[y * stride + x] >> 24) != 0;
    if (!distances(mask, dist, w, h))
    {
        free(mask); free(dist); free(offs);
        return 0;
    }
    /* The glow alpha of each pixel, kept in dist. */
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            double best = 0.0;
            if ((img[y * stride + x] >> 24) != 255 && dist[y * w + x] < (double)width * width)
                for (i = 0; i < noffs && offs[i].a > best; i++)
                {
                    int xx = x + offs[i].dx, yy = y + offs[i].dy;
                    double v;
                    if (xx < 0 || yy < 0 || xx >= w || yy >= h)
                        continue;
                    v = (img[yy * stride + xx] >> 24) * offs[i].a / 255.0;
                    if (v > best)
                        best = v;
                }
            dist[y * w + x] = best;
        }
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            uint32_t c = img[y * stride + x];
            double ga = dist[y * w + x];
            double fa = (c >> 24) / 255.0, ba = ga / 255.0;
            double oa = fa + ba * (1.0 - fa);
            int r, g, b;

            if (ga <= 0.0 || fa >= 1.0)
                continue;
            /* The picture over the glow. */
            r = (int)((((c >> 16) & 0xFF) * fa + GLOW_R * ba * (1.0 - fa)) / oa + 0.5);
            g = (int)((((c >> 8) & 0xFF) * fa + GLOW_G * ba * (1.0 - fa)) / oa + 0.5);
            b = (int)(((c & 0xFF) * fa + GLOW_B * ba * (1.0 - fa)) / oa + 0.5);
            img[y * stride + x] = (uint32_t)clamp255((int)(oa * 255.0 + 0.5)) << 24 |
                (uint32_t)clamp255(r) << 16 | (uint32_t)clamp255(g) << 8 | (uint32_t)clamp255(b);
        }
    free(mask); free(dist); free(offs);
    return 1;
}

/* ---- outline ------------------------------------------------------- */

/* A line `width` pixels wide in `color` around the picture, outside it:
   the picture's shape grown by `width` (with smooth edges, so a curve
   stays round), behind the picture. Where the picture is partly clear,
   the line shows through, as it does under a smooth edge. */
static int outline(uint32_t *img, int w, int h, int stride, int width, uint32_t color)
{
    float *line = (float *)malloc((size_t)w * h * sizeof(float));
    struct Offset *offs = (struct Offset *)malloc((2 * width + 1) * (2 * width + 1) * sizeof(struct Offset));
    double cr = (color >> 16) & 0xFF, cg = (color >> 8) & 0xFF, cb = color & 0xFF;
    int x, y, i, noffs = 0;

    if (line == NULL || offs == NULL)
    {
        free(line); free(offs);
        return 0;
    }
    /* The offsets within reach and how much of a pixel there the line
       covers: all of it up to `width` pixels from a pixel of the
       picture, then fading out over the next pixel. */
    for (y = -width; y <= width; y++)
        for (x = -width; x <= width; x++)
        {
            double a = width + 1.0 - sqrt((double)(x * x + y * y));
            if (a > 0.0)
            {
                offs[noffs].dx = x;
                offs[noffs].dy = y;
                offs[noffs].a = a > 1.0 ? 1.0 : a;
                noffs++;
            }
        }
    qsort(offs, noffs, sizeof(struct Offset), cmpoffset);
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            double best = 0.0;
            if ((img[y * stride + x] >> 24) != 255)
                for (i = 0; i < noffs && offs[i].a * 255.0 > best; i++)
                {
                    int xx = x + offs[i].dx, yy = y + offs[i].dy;
                    double v;
                    if (xx < 0 || yy < 0 || xx >= w || yy >= h)
                        continue;
                    v = (img[yy * stride + xx] >> 24) * offs[i].a;
                    if (v > best)
                        best = v;
                }
            line[y * w + x] = (float)(best / 255.0);
        }
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            uint32_t c = img[y * stride + x];
            double fa = (c >> 24) / 255.0, la = line[y * w + x], oa, k;

            if (fa >= 1.0 || la * (1.0 - fa) * 255.0 < 0.5)
                continue;
            /* The picture over the line. */
            oa = fa + la * (1.0 - fa);
            k = la * (1.0 - fa);
            img[y * stride + x] = (uint32_t)clamp255((int)(oa * 255.0 + 0.5)) << 24 |
                (uint32_t)clamp255((int)((((c >> 16) & 0xFF) * fa + cr * k) / oa + 0.5)) << 16 |
                (uint32_t)clamp255((int)((((c >> 8) & 0xFF) * fa + cg * k) / oa + 0.5)) << 8 |
                (uint32_t)clamp255((int)(((c & 0xFF) * fa + cb * k) / oa + 0.5));
        }
    free(line); free(offs);
    return 1;
}

/* ---- blur ---------------------------------------------------------- */

#define FX_BLUR_R 16        /* 3 sigma at FX_SOFT_MAX (sigma 4.5) is 14 */

/* One pass of a Gaussian blur (kernel k[-r..r]) along rows or columns of
   the w x h mask; outside the mask counts as 0. */
static void gaussblur(const float *in, float *out, int w, int h, const float *k, int r, int alongx)
{
    int n = alongx ? w : h, lines = alongx ? h : w;
    int step = alongx ? 1 : w, next = alongx ? w : 1;
    int l, i, j;

    for (l = 0; l < lines; l++)
    {
        const float *a = in + l * next;
        float *b = out + l * next;

        for (i = 0; i < n; i++)
        {
            int lo = i - r < 0 ? -i : -r, hi = i + r >= n ? n - 1 - i : r;
            float sum = 0.0f;

            for (j = lo; j <= hi; j++)
                sum += a[(i + j) * step] * k[j];
            b[i * step] = sum;
        }
    }
}

/* The radius of a blur of `soft` tenths (0: none), up to FX_BLUR_R. As
   wide as three box blurs of radius v: sigma = sqrt(v (v + 1)). */
static int softradius(int soft)
{
    double v = soft / 10.0;
    int r = (int)ceil(3.0 * sqrt(v * (v + 1.0)));

    return r > FX_BLUR_R ? FX_BLUR_R : r;
}

/* Its kernel into k[-r..r]; gives r. For a soft above 0. */
static int softkernel(float *k, int soft)
{
    double v = soft / 10.0, sigma = sqrt(v * (v + 1.0)), sum = 0.0;
    int x, r = softradius(soft);

    for (x = -r; x <= r; x++)
        sum += (k[x] = (float)exp(-(x * x) / (2.0 * sigma * sigma)));
    for (x = -r; x <= r; x++)
        k[x] = (float)(k[x] / sum);
    return r;
}

/* How much of a pixel is inside the picture, 0 to 1: how solid it is
   against the pixels around it, so that a half clear picture has its
   edge where it ends. */
static double cover(const uint32_t *img, int w, int h, int stride, int x, int y)
{
    int most = 0, i, j;

    for (j = y > 0 ? y - 1 : 0; j <= y + 1 && j < h; j++)
        for (i = x > 0 ? x - 1 : 0; i <= x + 1 && i < w; i++)
            if ((int)(img[j * stride + i] >> 24) > most)
                most = img[j * stride + i] >> 24;
    return most > 0 ? (double)(img[y * stride + x] >> 24) / most : 0.0;
}

/* ---- bevel --------------------------------------------------------- */

/* The blur that rounds the bevel's plate: softer for a wider edge. */
static double bevelsigma(int size) { return 0.4 + 0.12 * size; }
static int bevelblur(int size) { return (int)ceil(2.5 * bevelsigma(size)); }    /* its radius, up to 4 */

/* A light edge on the side the light comes from and a dark one on the
   other, inside the picture, `size` pixels wide: the picture is taken as
   a plate with a rounded edge, and each pixel is lit by how its place on
   the edge is turned. The alpha stays. */
static int bevel(uint32_t *img, int w, int h, int stride, int size, int strength, int angle, int in)
{
    float kern[2 * FX_BLUR_R + 1], *k = kern + FX_BLUR_R;
    int r = size + 1, br = bevelblur(size), x, y, i, s, noffs = 0;
    /* With a border of one pixel, for the slope at the picture's edge. */
    int ww = w + 2, hh = h + 2;
    float *plate = (float *)malloc((size_t)ww * hh * sizeof(float));
    float *tmp = (float *)malloc((size_t)ww * hh * sizeof(float));
    float *solid = (float *)malloc((size_t)w * h * sizeof(float));
    struct Offset *offs = (struct Offset *)malloc((2 * r + 1) * (2 * r + 1) * sizeof(struct Offset));
    double a = (angle - 45) * M_PI / 180.0, lx = sin(a), ly = -cos(a), power = strength / 100.0, sigma = bevelsigma(size), sum = 0.0;

    if (plate == NULL || tmp == NULL || solid == NULL || offs == NULL)
    {
        free(plate); free(tmp); free(solid); free(offs);
        return 0;
    }
    if (in)
    {
        lx = -lx;
        ly = -ly;
    }
    /* The offsets within reach, the nearest first (a: minus the
       distance). */
    for (y = -r; y <= r; y++)
        for (x = -r; x <= r; x++)
            if (x * x + y * y <= r * r)
            {
                offs[noffs].dx = x;
                offs[noffs].dy = y;
                offs[noffs].a = -sqrt((double)(x * x + y * y));
                noffs++;
            }
    qsort(offs, noffs, sizeof(struct Offset), cmpoffset);
    /* What each pixel adds to a distance to it: the edge goes through a
       pixel as far from its middle as it is covered, measured against
       the pixels around it (a half clear picture has its edge where it
       ends). One that is about as solid as those is no edge. */
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            double c = cover(img, w, h, stride, x, y);

            solid[y * w + x] = (float)(c - 0.5 + (c > 0.75 ? (c - 0.75) * 4.0 * r : 0.0));
        }
    /* Which places have something of an edge within reach (across, then
       down): the others, most of a large picture, are flat. */
    memset(tmp, 0, (size_t)ww * hh * sizeof(float));
    memset(plate, 0, (size_t)ww * hh * sizeof(float));
    for (y = 0; y < hh; y++)
        for (x = 0, i = 0; x < ww; x++)
            if (x == 0 || y == 0 || x == ww - 1 || y == hh - 1 || solid[(y - 1) * w + x - 1] < size)
                for (i = i > x - r ? i : x - r; i <= x + r && i < ww; i++)
                    if (i >= 0)
                        tmp[y * ww + i] = 1.0f;
    for (x = 0; x < ww; x++)
        for (y = 0, i = 0; y < hh; y++)
            if (tmp[y * ww + x] != 0.0f)
                for (i = i > y - r ? i : y - r; i <= y + r && i < hh; i++)
                    if (i >= 0)
                        plate[i * ww + x] = 1.0f;
    /* How high the plate is: up from its edge over `size` pixels, then
       flat. */
    for (y = 0; y < hh; y++)
        for (x = 0; x < ww; x++)
        {
            double best = size;

            if (plate[y * ww + x] == 0.0f)
            {
                plate[y * ww + x] = (float)size;
                continue;
            }

            /* Nothing adds less than -0.5. */
            for (i = 0; i < noffs && -offs[i].a - 0.5 < best; i++)
            {
                int xx = x - 1 + offs[i].dx, yy = y - 1 + offs[i].dy;
                double d = -offs[i].a + (xx < 0 || yy < 0 || xx >= w || yy >= h ? -0.5 : solid[yy * w + xx]);

                if (d < best)
                    best = d;
            }
            best /= size;
            plate[y * ww + x] = best <= 0.0 ? 0.0f : best >= 1.0 ? (float)size : (float)(size * sin(best * M_PI / 2.0));
        }
    for (x = -br; x <= br; x++)
        sum += (k[x] = (float)exp(-(x * x) / (2.0 * sigma * sigma)));
    for (x = -br; x <= br; x++)
        k[x] = (float)(k[x] / sum);
    gaussblur(plate, tmp, ww, hh, k, br, 1);
    gaussblur(tmp, plate, ww, hh, k, br, 0);
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            const float *p = plate + (y + 1) * ww + x + 1;
            uint32_t c = img[y * stride + x], out = c & 0xFF000000;
            double light = -((p[1] - p[-1]) * lx + (p[ww] - p[-ww]) * ly) / 2.4;

            if ((c >> 24) == 0)
                continue;
            light = (light > 1.0 ? 1.0 : light < -1.0 ? -1.0 : light) * power;
            for (s = 0; s < 24; s += 8)
            {
                int v = (c >> s) & 0xFF;

                out |= (uint32_t)clamp255((int)(light > 0.0 ? v + (255 - v) * light + 0.5 : v * (1.0 + 0.9 * light) + 0.5)) << s;
            }
            img[y * stride + x] = out;
        }
    free(plate); free(tmp); free(solid); free(offs);
    return 1;
}

/* ---- inner shadow -------------------------------------------------- */

/* What is around the picture throws `color` onto it, `strength` percent
   strong, moved by dx, dy and blurred by `soft` (tenths): as if the
   picture lay deeper. The alpha stays. */
static int inner(uint32_t *img, int w, int h, int stride, int strength, int dx, int dy, int soft, uint32_t color)
{
    float kern[2 * FX_BLUR_R + 1], *k = kern + FX_BLUR_R, *in, *tmp = NULL;
    int x, y, s, r = soft > 0 ? softkernel(k, soft) : 0;
    /* With a border as wide as the blur, for what is moved out. */
    int ww = w + 2 * r, hh = h + 2 * r;

    in = (float *)malloc((size_t)ww * hh * sizeof(float));
    if (soft > 0)
        tmp = (float *)malloc((size_t)ww * hh * sizeof(float));
    if (in == NULL || (soft > 0 && tmp == NULL))
    {
        free(in); free(tmp);
        return 0;
    }
    for (y = 0; y < hh; y++)
        for (x = 0; x < ww; x++)
        {
            int sx = x - r - dx, sy = y - r - dy;

            in[y * ww + x] = sx < 0 || sy < 0 || sx >= w || sy >= h ? 0.0f : (float)cover(img, w, h, stride, sx, sy);
        }
    if (soft > 0)
    {
        gaussblur(in, tmp, ww, hh, k, r, 1);
        gaussblur(tmp, in, ww, hh, k, r, 0);
    }
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            uint32_t c = img[y * stride + x], out = c & 0xFF000000;
            double m = (1.0 - in[(y + r) * ww + x + r]) * strength / 100.0;

            if ((c >> 24) == 0)
                continue;
            for (s = 0; s < 24; s += 8)
            {
                int v = (c >> s) & 0xFF, t = (color >> s) & 0xFF;

                out |= (uint32_t)clamp255((int)floor(v + (t - v) * m + 0.5)) << s;
            }
            img[y * stride + x] = out;
        }
    free(in); free(tmp);
    return 1;
}

/* ---- gloss --------------------------------------------------------- */

/* A white shine over the top `size` percent of the drawing, strongest at
   its top; the lower edge curved by `curve` (-100 up to 100 down). The
   alpha stays. */
static void gloss(uint32_t *img, int w, int h, int stride, int strength, int size, int curve)
{
    int x, y, s, most = 0, x0 = w, y0 = h, x1 = -1, y1 = -1;

    /* Where the drawing begins and ends: the faintest pixels, as a soft
       pen leaves them, do not count. */
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            if ((int)(img[y * stride + x] >> 24) > most)
                most = img[y * stride + x] >> 24;
    if (most == 0)
        return;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            if ((int)(img[y * stride + x] >> 24) * 8 >= most)
            {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    for (x = 0; x < w; x++)
    {
        double high = y1 - y0 + 1, u = (2 * x - x0 - x1) / (double)(x1 - x0 + 1);
        double edge;

        /* How far down the edge is here, from the drawing's top: as much
           lower in the middle as higher at the sides (and faint pixels
           beside the drawing as its side). */
        u = u < -1.0 ? -1.0 : u > 1.0 ? 1.0 : u;
        edge = high * (size / 100.0 + curve / 100.0 * (0.125 - 0.25 * u * u));

        for (y = 0; y < h; y++)
        {
            uint32_t c = img[y * stride + x], out = c & 0xFF000000;
            double d = y - y0 + 0.5, m;

            if ((c >> 24) == 0 || d - 0.5 >= edge)
                continue;
            /* Down to a third at the edge, which is smooth. */
            m = (1.0 - 0.65 * (d < 0.0 ? 0.0 : d > edge ? 1.0 : d / edge)) * strength / 100.0;
            if (edge - d < 0.5)
                m *= edge - d + 0.5;
            for (s = 0; s < 24; s += 8)
            {
                int v = (c >> s) & 0xFF;

                out |= (uint32_t)clamp255((int)(v + (255 - v) * m + 0.5)) << s;
            }
            img[y * stride + x] = out;
        }
    }
}

/* ---- shadow -------------------------------------------------------- */

#define SHADOW_ALPHA 0.5    /* half transparent */

/* A copy of the picture's shape in `color`, moved by dx, dy and blurred
   by `soft` (tenths, up to FX_SOFT_MAX), behind the picture. */
static int shadow(uint32_t *img, int w, int h, int stride, int dx, int dy, int soft, uint32_t color)
{
    float *mask, *tmp = NULL, kern[2 * FX_BLUR_R + 1], *k = kern + FX_BLUR_R;
    int x, y, r = 0;
    double cr = (color >> 16) & 0xFF, cg = (color >> 8) & 0xFF, cb = color & 0xFF;

    if (soft > 0)
        r = softkernel(k, soft);

    mask = (float *)malloc((size_t)w * h * sizeof(float));
    if (soft > 0)
        tmp = (float *)malloc((size_t)w * h * sizeof(float));
    if (mask == NULL || (soft > 0 && tmp == NULL))
    {
        free(mask); free(tmp);
        return 0;
    }
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            int sx = x - dx, sy = y - dy;
            mask[y * w + x] = (sx < 0 || sy < 0 || sx >= w || sy >= h) ? 0.0f :
                (float)((img[sy * stride + sx] >> 24) / 255.0 * SHADOW_ALPHA);
        }
    if (soft > 0)
    {
        gaussblur(mask, tmp, w, h, k, r, 1);
        gaussblur(tmp, mask, w, h, k, r, 0);
    }
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            uint32_t c = img[y * stride + x];
            double fa = (c >> 24) / 255.0, sa = mask[y * w + x], oa, k;

            /* Skip where the alpha would not change, so that the blur's
               faint tails leave transparent pixels as they are. */
            if (fa >= 1.0 || sa * (1.0 - fa) * 255.0 < 0.5)
                continue;
            /* The picture over the shadow. */
            oa = fa + sa * (1.0 - fa);
            k = sa * (1.0 - fa);
            img[y * stride + x] = (uint32_t)clamp255((int)(oa * 255.0 + 0.5)) << 24 |
                (uint32_t)clamp255((int)((((c >> 16) & 0xFF) * fa + cr * k) / oa + 0.5)) << 16 |
                (uint32_t)clamp255((int)((((c >> 8) & 0xFF) * fa + cg * k) / oa + 0.5)) << 8 |
                (uint32_t)clamp255((int)(((c & 0xFF) * fa + cb * k) / oa + 0.5));
        }
    free(mask); free(tmp);
    return 1;
}

/* ---- colours ------------------------------------------------------- */

/* The hue turned (red towards yellow and green), the colours made
   stronger or weaker, light and dark moved apart or together, in that
   order. The first two keep how light a pixel is (as far as the colour
   can be shown), and greys as they are. The alpha stays. */
static void colours(uint32_t *img, int w, int h, int stride, int hue, int saturation, int contrast)
{
    double a = hue * M_PI / 180.0, sat = (100 + saturation) / 100.0;
    double co = cos(a) * sat, si = sin(a) * sat;
    double con = contrast < 0 ? (100 + contrast) / 100.0 : (100 + 2 * contrast) / 100.0;
    int x, y;

    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            uint32_t c = img[y * stride + x];
            double r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF, l, u, v, u2, v2;

            if ((c >> 24) == 0)
                continue;
            /* The lightness, and the colour as blue and red without it
               (scaled so that a turn keeps its strength). */
            l = (r * 299 + g * 587 + b * 114) / 1000;   /* exact for a grey */
            u = (b - l) * 0.492;
            v = (r - l) * 0.877;
            u2 = u * co - v * si;
            v2 = u * si + v * co;
            r = v2 / 0.877;
            b = u2 / 0.492;
            g = -(r * 0.299 + b * 0.114) / 0.587;
            l = 128.0 + (l - 128.0) * con;
            img[y * stride + x] = (c & 0xFF000000) |
                (uint32_t)clamp255((int)floor(l + r * con + 0.5)) << 16 |
                (uint32_t)clamp255((int)floor(l + g * con + 0.5)) << 8 |
                (uint32_t)clamp255((int)floor(l + b * con + 0.5));
        }
}

/* ---- tint ---------------------------------------------------------- */

/* Each pixel in the shade of the colour that is as light as it was:
   black stays black, white stays white, a middle grey becomes the
   colour. Mixed with the pixel by percent. The alpha stays. */
static void tint(uint32_t *img, int w, int h, int stride, int percent, uint32_t color)
{
    int x, y, s;

    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            uint32_t c = img[y * stride + x], out = c & 0xFF000000;
            /* Twice the lightness, 0 to 510. */
            int l = (int)(((c >> 16) & 0xFF) * 299 + ((c >> 8) & 0xFF) * 587 + (c & 0xFF) * 114 + 250) / 500;

            if ((c >> 24) == 0)
                continue;
            for (s = 0; s < 24; s += 8)
            {
                int v = (c >> s) & 0xFF, t = (color >> s) & 0xFF;

                t = l <= 255 ? (t * l + 127) / 255 : t + ((255 - t) * (l - 255) + 127) / 255;
                out |= (uint32_t)((v * (100 - percent) + t * percent + 50) / 100) << s;
            }
            img[y * stride + x] = out;
        }
}

/* ---- all ----------------------------------------------------------- */

int FxDefaultSize(const uint32_t *src, int w, int h, int stride, int width)
{
    int x, y, minx = w, miny = h, maxx = -1, maxy = -1;
    double k = 1.0, cx = w / 2.0, cy = h / 2.0;

    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            if ((src[y * stride + x] >> 24) >= 128)
            {
                if (x < minx) minx = x;
                if (x > maxx) maxx = x;
                if (y < miny) miny = y;
                if (y > maxy) maxy = y;
            }
    if (maxx < 0)
        return 100;
    /* Each side of the shrunk picture plus the glow must stay inside. */
    if (cx - minx > 0) k = fmin(k, (cx - width) / (cx - minx));
    if (maxx + 1 - cx > 0) k = fmin(k, (w - cx - width) / (maxx + 1 - cx));
    if (cy - miny > 0) k = fmin(k, (cy - width) / (cy - miny));
    if (maxy + 1 - cy > 0) k = fmin(k, (h - cy - width) / (maxy + 1 - cy));
    x = (int)floor(k * 100.0);
    return x < FX_SIZE_MIN ? FX_SIZE_MIN : (x > 100 ? 100 : x);
}

int FxApplyRect(const uint32_t *src, uint32_t *dst, int w, int h, int stride, const struct FxParams *p,
    int x0, int y0, int x1, int y1)
{
    int r = FxReach(p), wx0, wy0, wx1, wy1, ww, wh, y;
    uint32_t *a, *b;

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w - 1) x1 = w - 1;
    if (y1 > h - 1) y1 = h - 1;
    if (x0 > x1 || y0 > y1)
        return 1;
    /* Everything a pixel of the rectangle depends on: the effects treat
       what is outside the picture as transparent, so cutting it out
       there changes nothing inside the rectangle. */
    wx0 = x0 - r < 0 ? 0 : x0 - r;
    wy0 = y0 - r < 0 ? 0 : y0 - r;
    wx1 = x1 + r > w - 1 ? w - 1 : x1 + r;
    wy1 = y1 + r > h - 1 ? h - 1 : y1 + r;
    ww = wx1 - wx0 + 1;
    wh = wy1 - wy0 + 1;
    a = (uint32_t *)malloc((size_t)ww * wh * 4 * 2);
    if (a == NULL)
        return 0;
    b = a + ww * wh;
    for (y = 0; y < wh; y++)
        memcpy(a + y * ww, src + (wy0 + y) * stride + wx0, ww * 4);
    if (!FxApply(a, b, ww, wh, ww, p))
    {
        free(a);
        return 0;
    }
    for (y = y0; y <= y1; y++)
        memcpy(dst + y * stride + x0, b + (y - wy0) * ww + (x0 - wx0), (x1 - x0 + 1) * 4);
    free(a);
    return 1;
}

int FxApply(const uint32_t *src, uint32_t *dst, int w, int h, int stride, const struct FxParams *p)
{
    int x, y, ok = 1;

    if (p->size != 100)
        resize(src, dst, w, h, stride, p->size);
    else
        for (y = 0; y < h; y++)
            memcpy(dst + y * stride, src + y * stride, w * sizeof(uint32_t));
    if (p->hue != 0 || p->saturation != 0 || p->contrast != 0)
        colours(dst, w, h, stride, p->hue, p->saturation, p->contrast);
    if (p->tint > 0)
        tint(dst, w, h, stride, p->tint, p->tintcolor);
    if (p->brightness != 0)
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
            {
                uint32_t c = dst[y * stride + x];
                if ((c >> 24) == 0)
                    continue;
                dst[y * stride + x] = (c & 0xFF000000) |
                    (uint32_t)clamp255((int)((c >> 16) & 0xFF) + p->brightness) << 16 |
                    (uint32_t)clamp255((int)((c >> 8) & 0xFF) + p->brightness) << 8 |
                    (uint32_t)clamp255((int)(c & 0xFF) + p->brightness);
            }
    if (p->bevel > 0 && p->bevelstrength > 0)
        ok = bevel(dst, w, h, stride, p->bevel, p->bevelstrength, p->bevelangle, p->bevelin);
    if (ok && p->inner > 0 && (p->innerx != 0 || p->innery != 0 || p->innersoft > 0))
        ok = inner(dst, w, h, stride, p->inner, p->innerx, p->innery, p->innersoft, p->innercolor);
    if (p->gloss > 0 && p->glosssize > 0)
        gloss(dst, w, h, stride, p->gloss, p->glosssize, p->glosscurve);
    if (ok && p->outline > 0)
        ok = outline(dst, w, h, stride, p->outline, p->outlinecolor);
    if (ok && p->glow > 0)
        ok = glow(dst, w, h, stride, p->glow);
    if (ok && (p->shadowx != 0 || p->shadowy != 0 || p->shadowsoft > 0))
        ok = shadow(dst, w, h, stride, p->shadowx, p->shadowy, p->shadowsoft, p->shadowcolor);
    /* Last, so that the outline, glow and shadow fade with the picture. */
    if (p->fade > 0)
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
            {
                uint32_t c = dst[y * stride + x];

                dst[y * stride + x] = (c & 0xFFFFFF) | ((c >> 24) * (uint32_t)(100 - p->fade) + 50) / 100 << 24;
            }
    return ok;
}

int LayerFxActive(const struct LayerFx *f)
{
    return ((f->on & LFX_BRIGHT) && f->p.brightness != 0) ||
        ((f->on & LFX_GLOW) && f->p.glow > 0) ||
        ((f->on & LFX_OUTLINE) && f->p.outline > 0) ||
        ((f->on & LFX_OPACITY) && f->p.fade > 0) ||
        ((f->on & LFX_TINT) && f->p.tint > 0) ||
        ((f->on & LFX_BEVEL) && f->p.bevel > 0 && f->p.bevelstrength > 0) ||
        ((f->on & LFX_INNER) && f->p.inner > 0 && (f->p.innerx != 0 || f->p.innery != 0 || f->p.innersoft > 0)) ||
        ((f->on & LFX_GLOSS) && f->p.gloss > 0 && f->p.glosssize > 0) ||
        ((f->on & LFX_COLOURS) && (f->p.hue != 0 || f->p.saturation != 0 || f->p.contrast != 0)) ||
        ((f->on & LFX_SHADOW) && (f->p.shadowx != 0 || f->p.shadowy != 0 || f->p.shadowsoft > 0));
}

int LayerFxBlend(const struct LayerFx *f)
{
    return (f->on & LFX_OPACITY) ? f->p.blend : FX_BLEND_NORMAL;
}

int LayerFxStored(const struct LayerFx *f)
{
    return f->on != 0 || f->p.brightness != 0 || f->p.glow != 0 || f->p.shadowx != 0 ||
        f->p.shadowy != 0 || f->p.shadowsoft != 0 || f->p.shadowcolor != 0 ||
        f->p.outline != 0 || f->p.outlinecolor != 0 || f->p.fade != 0 || f->p.blend != 0 ||
        f->p.tint != 0 || f->p.tintcolor != 0 ||
        f->p.bevel != 0 || f->p.bevelstrength != 0 || f->p.bevelangle != 0 || f->p.bevelin != 0 ||
        f->p.hue != 0 || f->p.saturation != 0 || f->p.contrast != 0 ||
        f->p.inner != 0 || f->p.innerx != 0 || f->p.innery != 0 || f->p.innersoft != 0 || f->p.innercolor != 0 ||
        f->p.gloss != 0 || f->p.glosssize != 0 || f->p.glosscurve != 0;
}

void LayerFxParams(const struct LayerFx *f, struct FxParams *p)
{
    FxReset(p);
    if (f->on & LFX_BRIGHT)
        p->brightness = f->p.brightness;
    if (f->on & LFX_GLOW)
        p->glow = f->p.glow;
    if (f->on & LFX_SHADOW)
    {
        p->shadowx = f->p.shadowx;
        p->shadowy = f->p.shadowy;
        p->shadowsoft = f->p.shadowsoft;
    }
    p->shadowcolor = f->p.shadowcolor;
    if (f->on & LFX_OUTLINE)
        p->outline = f->p.outline;
    p->outlinecolor = f->p.outlinecolor;
    if (f->on & LFX_OPACITY)
    {
        p->fade = f->p.fade;
        p->blend = f->p.blend;
    }
    if (f->on & LFX_TINT)
        p->tint = f->p.tint;
    p->tintcolor = f->p.tintcolor;
    if (f->on & LFX_BEVEL)
    {
        p->bevel = f->p.bevel;
        p->bevelstrength = f->p.bevelstrength;
        p->bevelangle = f->p.bevelangle;
        p->bevelin = f->p.bevelin;
    }
    if (f->on & LFX_COLOURS)
    {
        p->hue = f->p.hue;
        p->saturation = f->p.saturation;
        p->contrast = f->p.contrast;
    }
    if (f->on & LFX_INNER)
    {
        p->inner = f->p.inner;
        p->innerx = f->p.innerx;
        p->innery = f->p.innery;
        p->innersoft = f->p.innersoft;
    }
    p->innercolor = f->p.innercolor;
    if (f->on & LFX_GLOSS)
    {
        p->gloss = f->p.gloss;
        p->glosssize = f->p.glosssize;
        p->glosscurve = f->p.glosscurve;
    }
}

/* The values of the effects in bits: from src, or cleared (NULL). */
static void fxvalues(struct LayerFx *f, const struct LayerFx *src, uint32_t bits)
{
    struct FxParams none;

    memset(&none, 0, sizeof(none));
    const struct FxParams *p = src != NULL ? &src->p : &none;

    if (bits & LFX_BRIGHT)
        f->p.brightness = p->brightness;
    if (bits & LFX_GLOW)
        f->p.glow = p->glow;
    if (bits & LFX_SHADOW)
    {
        f->p.shadowx = p->shadowx;
        f->p.shadowy = p->shadowy;
        f->p.shadowsoft = p->shadowsoft;
        f->p.shadowcolor = p->shadowcolor;
    }
    if (bits & LFX_OUTLINE)
    {
        f->p.outline = p->outline;
        f->p.outlinecolor = p->outlinecolor;
    }
    if (bits & LFX_OPACITY)
    {
        f->p.fade = p->fade;
        f->p.blend = p->blend;
    }
    if (bits & LFX_TINT)
    {
        f->p.tint = p->tint;
        f->p.tintcolor = p->tintcolor;
    }
    if (bits & LFX_BEVEL)
    {
        f->p.bevel = p->bevel;
        f->p.bevelstrength = p->bevelstrength;
        f->p.bevelangle = p->bevelangle;
        f->p.bevelin = p->bevelin;
    }
    if (bits & LFX_COLOURS)
    {
        f->p.hue = p->hue;
        f->p.saturation = p->saturation;
        f->p.contrast = p->contrast;
    }
    if (bits & LFX_INNER)
    {
        f->p.inner = p->inner;
        f->p.innerx = p->innerx;
        f->p.innery = p->innery;
        f->p.innersoft = p->innersoft;
        f->p.innercolor = p->innercolor;
    }
    if (bits & LFX_GLOSS)
    {
        f->p.gloss = p->gloss;
        f->p.glosssize = p->glosssize;
        f->p.glosscurve = p->glosscurve;
    }
}

void LayerFxMerge(struct LayerFx *out, const struct LayerFx *file, const struct LayerFx *own)
{
    struct LayerFx f = *file;

    fxvalues(&f, own, own->on);
    f.on |= own->on;
    *out = f;
}

void LayerFxFill(struct LayerFx *f, const struct LayerFx *file)
{
    uint32_t color = file->p.shadowcolor, ocolor = file->p.outlinecolor, tcolor = file->p.tintcolor, icolor = file->p.innercolor;
    int bsize = file->p.bevel;

    fxvalues(f, file, ~f->on & file->on);
    fxvalues(f, NULL, ~f->on & ~file->on);
    /* The colours of effects the file has off, and the bevel's width:
       only a start. */
    if (!(f->on & LFX_SHADOW))
        f->p.shadowcolor = color;
    if (!(f->on & LFX_OUTLINE))
        f->p.outlinecolor = ocolor;
    if (!(f->on & LFX_TINT))
        f->p.tintcolor = tcolor;
    if (!(f->on & LFX_INNER))
        f->p.innercolor = icolor;
    if (!(f->on & LFX_BEVEL) && f->p.bevel == 0)
        f->p.bevel = bsize;
}

void LayerFxClean(struct LayerFx *f)
{
    fxvalues(f, NULL, ~f->on);
}

int LayerFxReach(const struct LayerFx *f)
{
    struct FxParams p;

    LayerFxParams(f, &p);
    return FxReach(&p);
}

int FxReach(const struct FxParams *pp)
{
    struct FxParams p = *pp;
    int r = 0, sx, sy, blur = 0;

    if (p.gloss > 0 && p.glosssize > 0)
        return FX_WHOLE;

    /* The outline comes first; the glow and the shadow are made from the
       picture with it, so the reaches add up. */
    if (p.outline > 0)
        r = p.outline;
    if (p.glow > 0)
        r += p.glow;
    if (p.shadowx != 0 || p.shadowy != 0 || p.shadowsoft > 0)
    {
        sx = p.shadowx < 0 ? -p.shadowx : p.shadowx;
        sy = p.shadowy < 0 ? -p.shadowy : p.shadowy;
        if (p.shadowsoft > 0)
            blur = softradius(p.shadowsoft);
        /* The shadow is made from the picture with its glow, so the two
           reaches add up. */
        r += (sx > sy ? sx : sy) + blur;
    }
    /* The bevel changes no alpha, so what comes after it is made from the
       same shape: its own reach is the plate's, the pixels' around it, the
       blur's and one for the slope. */
    if (p.bevel > 0 && p.bevelstrength > 0 && r < p.bevel + 3 + bevelblur(p.bevel))
        r = p.bevel + 3 + bevelblur(p.bevel);
    /* Nor does the inner shadow: its move, its blur and the pixels around
       one. */
    if (p.inner > 0 && (p.innerx != 0 || p.innery != 0 || p.innersoft > 0))
    {
        sx = p.innerx < 0 ? -p.innerx : p.innerx;
        sy = p.innery < 0 ? -p.innery : p.innery;
        sx = (sx > sy ? sx : sy) + softradius(p.innersoft) + 1;
        if (r < sx)
            r = sx;
    }
    return r;
}

void LayerFxPack(const struct LayerFx *f, uint8_t *out)
{
    uint32_t v[LFX_WORDS];
    int i;

    v[0] = f->on;
    v[1] = (uint32_t)f->p.brightness;
    v[2] = (uint32_t)f->p.glow;
    v[3] = (uint32_t)f->p.shadowx;
    v[4] = (uint32_t)f->p.shadowy;
    v[5] = (uint32_t)f->p.shadowsoft;
    v[6] = f->p.shadowcolor;
    v[7] = (uint32_t)f->p.outline;
    v[8] = f->p.outlinecolor;
    v[9] = (uint32_t)f->p.fade;
    v[10] = (uint32_t)f->p.tint;
    v[11] = f->p.tintcolor;
    v[12] = (uint32_t)f->p.bevel;
    v[13] = (uint32_t)f->p.bevelstrength;
    v[14] = (uint32_t)f->p.bevelangle;
    v[15] = f->p.bevelin != 0;
    v[16] = (uint32_t)f->p.hue;
    v[17] = (uint32_t)f->p.saturation;
    v[18] = (uint32_t)f->p.contrast;
    v[19] = (uint32_t)f->p.inner;
    v[20] = (uint32_t)f->p.innerx;
    v[21] = (uint32_t)f->p.innery;
    v[22] = (uint32_t)f->p.innersoft;
    v[23] = f->p.innercolor;
    v[24] = (uint32_t)f->p.gloss;
    v[25] = (uint32_t)f->p.glosssize;
    v[26] = (uint32_t)f->p.glosscurve;
    v[27] = (uint32_t)f->p.blend;
    for (i = 0; i < LFX_WORDS; i++)
    {
        out[4 * i] = (uint8_t)(v[i] >> 24);
        out[4 * i + 1] = (uint8_t)(v[i] >> 16);
        out[4 * i + 2] = (uint8_t)(v[i] >> 8);
        out[4 * i + 3] = (uint8_t)v[i];
    }
}

static int inrange(int32_t v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : (int)v);
}

void LayerFxUnpack(struct LayerFx *f, const uint8_t *in, int n)
{
    uint32_t v[LFX_WORDS];
    int i;

    for (i = 0; i < LFX_WORDS; i++)
        v[i] = i < n ? (uint32_t)in[4 * i] << 24 | (uint32_t)in[4 * i + 1] << 16 |
            (uint32_t)in[4 * i + 2] << 8 | in[4 * i + 3] : 0;
    FxReset(&f->p);
    f->on = v[0] & LFX_ALL;
    f->p.brightness = inrange((int32_t)v[1], FX_BRIGHT_MIN, FX_BRIGHT_MAX);
    f->p.glow = inrange((int32_t)v[2], 0, FX_GLOW_MAX);
    f->p.shadowx = inrange((int32_t)v[3], -FX_SHADOW_MAX, FX_SHADOW_MAX);
    f->p.shadowy = inrange((int32_t)v[4], -FX_SHADOW_MAX, FX_SHADOW_MAX);
    f->p.shadowsoft = inrange((int32_t)v[5], 0, FX_SOFT_MAX);
    f->p.shadowcolor = v[6] & 0xFFFFFF;
    f->p.outline = inrange((int32_t)v[7], 0, FX_OUTLINE_MAX);
    f->p.outlinecolor = v[8] & 0xFFFFFF;
    f->p.fade = inrange((int32_t)v[9], 0, 100);
    f->p.tint = inrange((int32_t)v[10], 0, 100);
    f->p.tintcolor = v[11] & 0xFFFFFF;
    f->p.bevel = inrange((int32_t)v[12], 0, FX_BEVEL_MAX);
    f->p.bevelstrength = inrange((int32_t)v[13], 0, 100);
    f->p.bevelangle = inrange((int32_t)v[14], -FX_ANGLE_MAX + 1, FX_ANGLE_MAX);
    f->p.bevelin = v[15] != 0;
    f->p.hue = inrange((int32_t)v[16], -FX_ANGLE_MAX, FX_ANGLE_MAX);
    f->p.saturation = inrange((int32_t)v[17], -100, 100);
    f->p.contrast = inrange((int32_t)v[18], -100, 100);
    f->p.inner = inrange((int32_t)v[19], 0, 100);
    f->p.innerx = inrange((int32_t)v[20], -FX_SHADOW_MAX, FX_SHADOW_MAX);
    f->p.innery = inrange((int32_t)v[21], -FX_SHADOW_MAX, FX_SHADOW_MAX);
    f->p.innersoft = inrange((int32_t)v[22], 0, FX_SOFT_MAX);
    f->p.innercolor = v[23] & 0xFFFFFF;
    f->p.gloss = inrange((int32_t)v[24], 0, 100);
    f->p.glosssize = inrange((int32_t)v[25], 0, 100);
    f->p.glosscurve = inrange((int32_t)v[26], -100, 100);
    /* One it does not know (from a later version): none. */
    f->p.blend = v[27] < FX_BLEND_NUM ? (int)v[27] : FX_BLEND_NORMAL;
}
