/* The selection's shapes (see select.h). */

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "select.h"

static int lesser(int a, int b) { return a < b ? a : b; }
static int greater(int a, int b) { return a > b ? a : b; }

void SelFree(struct SelArea *s)
{
    free(s->mask);
    SelNone(s);
}

static int Make(struct SelArea *s, int x0, int y0, int x1, int y1)
{
    SelNone(s);
    if ((s->mask = (unsigned char *)calloc((size_t)(x1 - x0 + 1) * (y1 - y0 + 1), 1)) == NULL)
        return 0;
    s->x0 = x0; s->y0 = y0; s->x1 = x1; s->y1 = y1;
    return 1;
}

/* Only as large as what is selected, and without a mask when that is
   all of it. */
static int Trim(struct SelArea *s)
{
    int w = s->x1 - s->x0 + 1, h = s->y1 - s->y0 + 1, x, y, l = w, t = h, r = -1, b = -1, all = 1;
    unsigned char *m;

    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            if (s->mask[y * w + x])
            {
                l = lesser(l, x); r = greater(r, x);
                t = lesser(t, y); b = greater(b, y);
            }
    if (r < 0)
    {
        SelFree(s);
        return 1;
    }
    for (y = t; y <= b && all; y++)
        all = memchr(s->mask + y * w + l, 0, r - l + 1) == NULL;
    if (all)
    {
        free(s->mask);
        s->mask = NULL;
    }
    else if (r - l + 1 < w || b - t + 1 < h)
    {
        for (y = t; y <= b; y++)
            memmove(s->mask + (y - t) * (r - l + 1), s->mask + y * w + l, r - l + 1);
        if ((m = (unsigned char *)realloc(s->mask, (size_t)(r - l + 1) * (b - t + 1))) != NULL)
            s->mask = m;
    }
    s->x1 = s->x0 + r;
    s->y1 = s->y0 + b;
    s->x0 += l;
    s->y0 += t;
    return 1;
}

int SelCopy(struct SelArea *s, const struct SelArea *from)
{
    size_t n;

    SelNone(s);
    if (from->mask != NULL)
    {
        n = (size_t)(from->x1 - from->x0 + 1) * (from->y1 - from->y0 + 1);
        if ((s->mask = (unsigned char *)malloc(n)) == NULL)
            return 0;
        memcpy(s->mask, from->mask, n);
    }
    s->x0 = from->x0; s->y0 = from->y0; s->x1 = from->x1; s->y1 = from->y1;
    return 1;
}

int SelRect(struct SelArea *s, int x0, int y0, int x1, int y1)
{
    s->x0 = lesser(x0, x1); s->y0 = lesser(y0, y1);
    s->x1 = greater(x0, x1); s->y1 = greater(y0, y1);
    s->mask = NULL;
    return 1;
}

int SelEllipse(struct SelArea *s, int x0, int y0, int x1, int y1)
{
    int l = lesser(x0, x1), t = lesser(y0, y1), w = abs(x1 - x0) + 1, h = abs(y1 - y0) + 1, x, y;

    if (!Make(s, l, t, l + w - 1, t + h - 1))
        return 0;
    for (y = 0; y < h; y++)
    {
        double dy = (2 * y + 1 - h) / (double)h;

        for (x = 0; x < w; x++)
        {
            double dx = (2 * x + 1 - w) / (double)w;

            s->mask[y * w + x] = dx * dx + dy * dy <= 1.0;
        }
    }
    return Trim(s);
}

/* One pixel wide, from x0, y0 to x1, y1 in the mask. */
static void Line(unsigned char *mask, int w, int x0, int y0, int x1, int y1)
{
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, ex = abs(x1 - x0), ey = -abs(y1 - y0), err = ex + ey, e2;

    for (;;)
    {
        mask[y0 * w + x0] = 1;
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2 * err;
        if (e2 >= ey) { err += ey; x0 += sx; }
        if (e2 <= ex) { err += ex; y0 += sy; }
    }
}

int SelPath(struct SelArea *s, const int *x, const int *y, int n)
{
    int l, t, r, b, w, i, j, k;

    SelNone(s);
    if (n < 1)
        return 1;
    l = r = x[0];
    t = b = y[0];
    for (i = 1; i < n; i++)
    {
        l = lesser(l, x[i]); r = greater(r, x[i]);
        t = lesser(t, y[i]); b = greater(b, y[i]);
    }
    if (!Make(s, l, t, r, b))
        return 0;
    w = r - l + 1;
    /* Each side marks, in every row it goes through, the first pixel
       right of it; inside is after an odd number of marks. */
    for (i = 0, j = n - 1; i < n; j = i++)
        if (y[i] != y[j])
            for (k = lesser(y[i], y[j]); k < greater(y[i], y[j]); k++)
            {
                int at = (int)ceil((double)(x[j] - x[i]) * (k - y[i]) / (y[j] - y[i]) + x[i]) - l;

                if (at < w)
                    s->mask[(k - t) * w + at] ^= 1;
            }
    for (k = 0; k <= b - t; k++)
        for (i = 1; i < w; i++)
            s->mask[k * w + i] ^= s->mask[k * w + i - 1];
    for (i = 0, j = n - 1; i < n; j = i++)
        Line(s->mask, w, x[j] - l, y[j] - t, x[i] - l, y[i] - t);
    return Trim(s);
}

int SelMask(struct SelArea *s, const unsigned char *mask, int stride, const int box[4])
{
    int x, y, w = box[2] - box[0] + 1;

    SelNone(s);
    if (box[0] > box[2] || box[1] > box[3])
        return 1;
    if (!Make(s, box[0], box[1], box[2], box[3]))
        return 0;
    for (y = box[1]; y <= box[3]; y++)
        for (x = box[0]; x <= box[2]; x++)
            s->mask[(y - box[1]) * w + x - box[0]] = mask[y * stride + x] != 0;
    return Trim(s);
}

int SelCombine(struct SelArea *s, const struct SelArea *base, const struct SelArea *area, int op)
{
    int x, y, w, none = base->x0 > base->x1, empty = area->x0 > area->x1;

    if (op == SELOP_NEW || (op == SELOP_ADD && none))
        return SelCopy(s, area);
    if (none || empty)
        return SelCopy(s, base);
    if (op == SELOP_ADD)
    {
        if (!Make(s, lesser(base->x0, area->x0), lesser(base->y0, area->y0),
            greater(base->x1, area->x1), greater(base->y1, area->y1)))
            return 0;
    }
    else if (!Make(s, base->x0, base->y0, base->x1, base->y1))
        return 0;
    w = s->x1 - s->x0 + 1;
    for (y = s->y0; y <= s->y1; y++)
        for (x = s->x0; x <= s->x1; x++)
            s->mask[(y - s->y0) * w + x - s->x0] = op == SELOP_ADD ?
                SelHas(base, x, y) || SelHas(area, x, y) : SelHas(base, x, y) && !SelHas(area, x, y);
    return Trim(s);
}
