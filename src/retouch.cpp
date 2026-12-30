/* The Retouch tool's effects (see retouch.h). */

#include <math.h>
#include <stdlib.h>
#include "retouch.h"

static int clamp(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* a, r, g, b, the colours premultiplied; 0 - 255. */
static void Split(uint32_t p, float *f)
{
    float a = (float)(p >> 24);

    f[0] = a;
    f[1] = ((p >> 16) & 0xFF) * a / 255.0f;
    f[2] = ((p >> 8) & 0xFF) * a / 255.0f;
    f[3] = (p & 0xFF) * a / 255.0f;
}

static uint32_t Join(const float *f, uint32_t old, int alpha)
{
    int a = clamp((int)(f[0] + 0.5f), 0, 255), i;
    uint32_t out = (uint32_t)a << 24;

    if (alpha)
        return out | (old & 0x00FFFFFF);
    /* A clear pixel keeps the colour it had. */
    if (a == 0)
        return old & 0x00FFFFFF;
    for (i = 1; i < 4; i++)
        out |= (uint32_t)clamp((int)(f[i] * 255.0f / f[0] + 0.5f), 0, 255) << (24 - 8 * i);
    return out;
}

/* A soft picture of src, premultiplied (w x h x 4): a Gaussian, first
   along the rows, then the columns; at the edges it uses what is there. */
static float *Soft(const uint32_t *src, int stride, int w, int h, double sigma)
{
    float *a = (float *)malloc(w * h * 4 * sizeof(float)), *b = (float *)malloc(w * h * 4 * sizeof(float));
    float k[32];
    int r = clamp((int)ceil(sigma * 2.5), 1, 31), x, y, i, c, pass;

    if (a == NULL || b == NULL)
    {
        free(a);
        free(b);
        return NULL;
    }
    for (i = 0; i <= r; i++)
        k[i] = (float)exp(-i * i / (2.0 * sigma * sigma));
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            Split(src[y * stride + x], a + (y * w + x) * 4);
    for (pass = 0; pass < 2; pass++)
    {
        int n = pass ? h : w, step = pass ? w : 1;
        float *t;

        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
            {
                int at = pass ? y : x, lo = at > r ? -r : -at, hi = at + r < n ? r : n - 1 - at;
                const float *p = a + (y * w + x + lo * step) * 4;
                float s[4] = {0, 0, 0, 0}, sum = 0;

                for (i = lo; i <= hi; i++, p += step * 4)
                {
                    float q = k[i < 0 ? -i : i];

                    sum += q;
                    for (c = 0; c < 4; c++)
                        s[c] += p[c] * q;
                }
                for (c = 0; c < 4; c++)
                    b[(y * w + x) * 4 + c] = s[c] / sum;
            }
        t = a; a = b; b = t;
    }
    free(b);
    return a;
}

/* Bright, in the pixel's own colour: as bright as the colour goes, then
   half way to white. Near black the colour is only chance: plain grey. */
static uint32_t Bright(uint32_t p)
{
    int c[3] = {(int)(p >> 16) & 0xFF, (int)(p >> 8) & 0xFF, (int)p & 0xFF}, i, v = c[0];
    uint32_t out = p & 0xFF000000;
    double own;

    if (c[1] > v) v = c[1];
    if (c[2] > v) v = c[2];
    own = v >= 64 ? 1.0 : v / 64.0;
    for (i = 0; i < 3; i++)
    {
        double q = (v > 0 ? c[i] * 255.0 / v : 255.0) * own + 255.0 * (1.0 - own);

        out |= (uint32_t)((q + 255.0) / 2.0 + 0.5) << (16 - 8 * i);
    }
    return out;
}

int RetouchFull(const uint32_t *src, uint32_t *dst, int stride, int w, int h, int type, int size, int alpha)
{
    float *soft = NULL;
    int x, y, c;

    if (type == RET_BLUR || type == RET_SHARPEN)
        if ((soft = Soft(src, stride, w, h, type == RET_BLUR ? 0.8 + size / 12.0 : 1.0)) == NULL)
            return 0;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            uint32_t p = src[y * stride + x], out = p;

            if (type == RET_BLUR)
                out = Join(soft + (y * w + x) * 4, p, alpha);
            else if (type == RET_SHARPEN)
            {
                const float *s = soft + (y * w + x) * 4;
                float f[4];

                /* Away from the soft picture as far as the pixel is from it. */
                Split(p, f);
                for (c = 0; c < 4; c++)
                {
                    f[c] = 2.0f * f[c] - s[c];
                    f[c] = f[c] < 0.0f ? 0.0f : (f[c] > 255.0f ? 255.0f : f[c]);
                }
                for (c = 1; c < 4; c++)
                    if (f[c] > f[0])
                        f[c] = f[0];
                out = Join(f, p, alpha);
            }
            else if (type == RET_LIGHTEN)
                out = alpha ? p | 0xFF000000 : Bright(p);
            else if (type == RET_DARKEN)
                out = alpha ? p & 0x00FFFFFF : p & 0xFF000000;
            dst[y * stride + x] = out;
        }
    free(soft);
    return 1;
}

uint32_t RetouchMix(uint32_t pixel, uint32_t full, int coverage, int alpha)
{
    float a[4], b[4], m = coverage / 255.0f;
    int c;

    if (coverage <= 0 || pixel == full)
        return pixel;
    if (coverage >= 255)
        return full;
    Split(pixel, a);
    Split(full, b);
    for (c = 0; c < 4; c++)
        a[c] += (b[c] - a[c]) * m;
    return Join(a, pixel, alpha);
}

/* The pen's top left pixel and width with its middle at x, y. */
static int Corner(int at, int size) { return at - (size - 1) / 2; }

/* The k-th of the steps from a to b. Half a pixel goes on, whichever way
   the path goes, so that a mirrored path is the same one mirrored. */
static int Step(int a, int b, int k, int steps)
{
    int d = (int)floor((double)abs(b - a) * k / steps + 0.5);

    return b < a ? a - d : a + d;
}

void SmudgeStart(struct Smudge *s, const uint32_t *image, int stride, int w, int h, int size, int x, int y)
{
    int i, j, n = clamp(size, 1, SMUDGE_MAX), l = Corner(x, n), t = Corner(y, n);

    /* Beside the image: as its nearest pixel. */
    for (j = 0; j < n; j++)
        for (i = 0; i < n; i++)
            Split(image[clamp(t + j, 0, h - 1) * stride + clamp(l + i, 0, w - 1)], s->px[j * SMUDGE_MAX + i]);
}

void SmudgeFlip(struct Smudge *to, const struct Smudge *from, int size, int leftright)
{
    int i, j, c, n = clamp(size, 1, SMUDGE_MAX);

    for (j = 0; j < n; j++)
        for (i = 0; i < n; i++)
            for (c = 0; c < 4; c++)
                to->px[j * SMUDGE_MAX + i][c] =
                    from->px[(leftright ? j : n - 1 - j) * SMUDGE_MAX + (leftright ? n - 1 - i : i)][c];
}

void SmudgeEven(struct Smudge *s, int size, int leftright)
{
    static struct Smudge other;
    int i, j, c, n = clamp(size, 1, SMUDGE_MAX);

    SmudgeFlip(&other, s, n, leftright);
    for (j = 0; j < n; j++)
        for (i = 0; i < n; i++)
            for (c = 0; c < 4; c++)
                s->px[j * SMUDGE_MAX + i][c] = (s->px[j * SMUDGE_MAX + i][c] + other.px[j * SMUDGE_MAX + i][c]) / 2.0f;
}

int SmudgeMove(struct Smudge *s, uint32_t *image, int stride, int w, int h, int size, int strength,
    int x0, int y0, int x1, int y1, int alpha, int box[4], const struct SelArea *sel)
{
    int n = clamp(size, 1, SMUDGE_MAX), steps = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0), k, i, j, c;
    int lx = x0 < x1 ? x0 : x1, hx = x0 < x1 ? x1 : x0, ly = y0 < y1 ? y0 : y1, hy = y0 < y1 ? y1 : y0;
    float keep = strength / 100.0f, mid = (n - 1) / 2.0f, r = n / 2.0f + 0.5f;

    box[0] = clamp(Corner(lx, n), 0, w);
    box[1] = clamp(Corner(ly, n), 0, h);
    box[2] = clamp(Corner(hx, n) + n - 1, -1, w - 1);
    box[3] = clamp(Corner(hy, n) + n - 1, -1, h - 1);
    for (k = 1; k <= steps; k++)
    {
        int l = Corner(Step(x0, x1, k, steps), n);
        int t = Corner(Step(y0, y1, k, steps), n);

        for (j = 0; j < n; j++)
            for (i = 0; i < n; i++)
            {
                float *have = s->px[j * SMUDGE_MAX + i], here[4], d, m;
                int x = l + i, y = t + j;
                uint32_t *p = image + clamp(y, 0, h - 1) * stride + clamp(x, 0, w - 1);

                Split(*p, here);
                /* Some of what is here is picked up. */
                for (c = 0; c < 4; c++)
                    have[c] = have[c] * keep + here[c] * (1.0f - keep);
                if (x < 0 || y < 0 || x >= w || y >= h || (sel != NULL && !SelHas(sel, x, y)))
                    continue;
                /* Soft towards the pen's edge. */
                d = 1.0f - (float)sqrt((i - mid) * (i - mid) + (j - mid) * (j - mid)) / r;
                if (d <= 0.0f)
                    continue;
                m = d >= 0.5f ? 1.0f : d * 2.0f;
                for (c = 0; c < 4; c++)
                    here[c] += (have[c] - here[c]) * m;
                *p = Join(here, *p, alpha);
            }
    }
    return box[0] <= box[2] && box[1] <= box[3];
}
