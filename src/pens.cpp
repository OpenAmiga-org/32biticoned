/* The pens of the drawing tools (see pens.h). */

#include <math.h>
#include <stdlib.h>
#include "pens.h"

static double lesser(double a, double b) { return a < b ? a : b; }
static double greater(double a, double b) { return a > b ? a : b; }

/* The pixels within r of the rectangle x0, y0 - x1, y1. */
static int Clip(int box[4], double x0, double y0, double x1, double y1, double r, int w, int h)
{
    box[0] = (int)greater(floor(x0 - r), 0);
    box[1] = (int)greater(floor(y0 - r), 0);
    box[2] = (int)lesser(ceil(x1 + r), w - 1);
    box[3] = (int)lesser(ceil(y1 + r), h - 1);
    return box[0] <= box[2] && box[1] <= box[3];
}

static void Put(unsigned char *m, double c)
{
    int v;

    if (c <= 0.0)
        return;
    v = c >= 1.0 ? 255 : (int)(c * 255.0 + 0.5);
    if (v > *m)
        *m = v;
}

/* How far x, y is from the line a - b. */
static double Distance(double x, double y, double ax, double ay, double bx, double by)
{
    double dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
    double t = len2 > 0.0 ? ((x - ax) * dx + (y - ay) * dy) / len2 : 0.0;

    t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
    dx = ax + t * dx - x;
    dy = ay + t * dy - y;
    return sqrt(dx * dx + dy * dy);
}

/* The coverage d from the middle of a pen of radius r that fades out
   towards its edge: soft 0 as a smooth pen, 1 from the middle on. */
static double Fade(double d, double r, double soft)
{
    double in = (r - 0.5) * (1.0 - soft), t = (r + 0.5 - d) / (r + 0.5 - in);

    t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
    return t + soft * (t * t * (3.0 - 2.0 * t) - t);
}

/* Whether the Dither pen leaves a pixel out: every other one, counted from
   the same side of a mirror line on both sides of it. */
static int DitherGap(const struct Pen *pen, int x, int y)
{
    if (pen->mirx > 0 && pen->mirx - 1 - x < x)
        x = pen->mirx - 1 - x;
    if (pen->miry > 0 && pen->miry - 1 - y < y)
        y = pen->miry - 1 - y;
    return (x + y) & 1;
}

/* One pixel wide, the same pixels as graphics.library's Draw(). dither:
   only those of the checkerboard. */
static int Thin(unsigned char *mask, int stride, int w, int h, double ax, double ay, double bx, double by,
    const struct Pen *dither, int box[4])
{
    int px = (int)floor(ax + 0.5), py = (int)floor(ay + 0.5);
    int qx = (int)floor(bx + 0.5), qy = (int)floor(by + 0.5);
    int sx = px < qx ? 1 : -1, sy = py < qy ? 1 : -1;
    int ex = abs(qx - px), ey = -abs(qy - py), err = ex + ey, e2;

    if (!Clip(box, lesser(px, qx), lesser(py, qy), greater(px, qx), greater(py, qy), 0, w, h))
        return 0;
    for (;;)
    {
        if (px >= 0 && py >= 0 && px < w && py < h && !(dither != NULL && DitherGap(dither, px, py)))
            mask[py * stride + px] = 255;
        if (px == qx && py == qy)
            break;
        e2 = 2 * err;
        if (e2 >= ey) { err += ey; px += sx; }
        if (e2 <= ex) { err += ex; py += sy; }
    }
    return 1;
}

/* A flat tip moved from a to b covers a parallelogram, widened by half
   the tip's thickness. */
static int Flat(unsigned char *mask, int stride, int w, int h, const struct Pen *pen,
    double ax, double ay, double bx, double by, int box[4])
{
    double thick = greater(1.0, pen->size / 8.0), half = (pen->size - thick) / 2.0;
    double nx = half * cos(pen->value * M_PI / 180.0), ny = -half * sin(pen->value * M_PI / 180.0);
    double dx = bx - ax, dy = by - ay, area = dx * ny - dy * nx, r = thick / 2.0;
    int x, y;

    if (!Clip(box, lesser(ax, bx) - fabs(nx), lesser(ay, by) - fabs(ny),
        greater(ax, bx) + fabs(nx), greater(ay, by) + fabs(ny), r + 1, w, h))
        return 0;
    for (y = box[1]; y <= box[3]; y++)
        for (x = box[0]; x <= box[2]; x++)
        {
            double d = -1.0;

            /* Mostly painted by the segments before: a shape has hundreds. */
            if (mask[y * stride + x] == 255)
                continue;
            if (fabs(area) > 1e-9)
            {
                /* x, y = a + s * (b - a) + t * n: inside for s 0 to 1
                   and t -1 to 1. */
                double qx = x - ax, qy = y - ay;
                double s = (qx * ny - qy * nx) / area, t = (dx * qy - dy * qx) / area;

                if (s >= 0.0 && s <= 1.0 && t >= -1.0 && t <= 1.0)
                    d = 0.0;
            }
            if (d < 0.0)
            {
                d = Distance(x, y, ax - nx, ay - ny, ax + nx, ay + ny);
                d = lesser(d, Distance(x, y, bx - nx, by - ny, bx + nx, by + ny));
                d = lesser(d, Distance(x, y, ax - nx, ay - ny, bx - nx, by - ny));
                d = lesser(d, Distance(x, y, ax + nx, ay + ny, bx + nx, by + ny));
            }
            Put(mask + y * stride + x, pen->aa ? r + 0.5 - d : (d <= r + 1e-6 ? 1.0 : 0.0));
        }
    return 1;
}

int PenSegment(unsigned char *mask, int stride, int w, int h, const struct Pen *pen,
    double ax, double ay, double bx, double by, int box[4])
{
    double r = pen->size / 2.0, o = (pen->size & 1) ? 0.0 : 0.5;
    int x, y, full = 255;

    if (pen->size == 1 && (pen->type == PEN_DITHER ||
        ((pen->type == PEN_PEN || pen->type == PEN_CALLIGRAPHY) && !pen->aa)))
        return Thin(mask, stride, w, h, ax, ay, bx, by, pen->type == PEN_DITHER ? pen : NULL, box);
    ax += o; ay += o; bx += o; by += o;
    if (pen->type == PEN_CALLIGRAPHY)
        return Flat(mask, stride, w, h, pen, ax, ay, bx, by, box);
    if (!Clip(box, lesser(ax, bx), lesser(ay, by), greater(ax, bx), greater(ay, by), r + 1, w, h))
        return 0;
    /* The most the pen gives. */
    if (pen->type == PEN_AIR || pen->type == PEN_MARKER || pen->type == PEN_RETOUCH)
        full = (int)(pen->value / 100.0 * 255.0 + 0.5);
    for (y = box[1]; y <= box[3]; y++)
        for (x = box[0]; x <= box[2]; x++)
        {
            double d, c;

            /* Mostly painted by the segments before: a shape has hundreds. */
            if (mask[y * stride + x] >= full)
                continue;
            d = Distance(x, y, ax, ay, bx, by);
            if (d >= r + 0.5)
                continue;
            switch (pen->type)
            {
            case PEN_SOFT:
                c = Fade(d, r, pen->value / 100.0);
                break;
            case PEN_AIR:
                c = Fade(d, r, 1.0) * pen->value / 100.0;
                break;
            case PEN_RETOUCH:
                /* The pixels nearest the middle of an even pen are beside it. */
                c = lesser(Fade(d, r, 1.0) / Fade(o * M_SQRT2, r, 1.0), 1.0) * pen->value / 100.0;
                break;
            case PEN_MARKER:
                c = lesser(greater(r + 0.5 - d, 0.0), 1.0) * pen->value / 100.0;
                break;
            case PEN_DITHER:
                c = d <= r + 1e-6 && !DitherGap(pen, x, y) ? 1.0 : 0.0;
                break;
            default:
                c = pen->aa ? r + 0.5 - d : (d <= r + 1e-6 ? 1.0 : 0.0);
            }
            Put(mask + y * stride + x, c);
        }
    return 1;
}

int PenRounded(unsigned char *mask, int stride, int w, int h, const struct Pen *pen,
    int x0, int y0, int x1, int y1, int radius, int box[4])
{
    double l = lesser(x0, x1), r = greater(x0, x1), t = lesser(y0, y1), b = greater(y0, y1);
    double rad = lesser(radius, lesser(r - l + 1, b - t + 1) / 2.0), px, py;
    int n, i, c, any = 0;

    rad = rad > 0.5 ? rad - 0.5 : 0.0;
    n = (int)ceil(rad * M_PI / 2.0);
    if (n < 4)
        n = 4;
    px = l + rad;
    py = t;
    /* Around from the top left: each side, then the corner after it. */
    for (c = 0; c < 4; c++)
    {
        double cx = c == 0 || c == 1 ? r - rad : l + rad, cy = c == 1 || c == 2 ? b - rad : t + rad;

        for (i = 0; i <= n; i++)
        {
            double a = (c - 1 + (double)i / n) * M_PI / 2.0;
            double qx = cx + rad * cos(a), qy = cy + rad * sin(a);
            int s[4];

            if (PenSegment(mask, stride, w, h, pen, px, py, qx, qy, s))
            {
                if (!any || s[0] < box[0]) box[0] = s[0];
                if (!any || s[1] < box[1]) box[1] = s[1];
                if (!any || s[2] > box[2]) box[2] = s[2];
                if (!any || s[3] > box[3]) box[3] = s[3];
                any = 1;
            }
            px = qx;
            py = qy;
        }
    }
    return any;
}

uint32_t InkOver(uint32_t under, uint32_t ink, int coverage)
{
    double k = coverage / 255.0 * (ink >> 24) / 255.0, ba = (under >> 24) / 255.0, oa = k + ba * (1.0 - k);
    uint32_t out;
    int s;

    if (k <= 0.0)
        return under;
    out = (uint32_t)(oa * 255.0 + 0.5) << 24;
    for (s = 0; s < 24; s += 8)
    {
        double b = (under >> s) & 0xFF, c = (ink >> s) & 0xFF;

        /* The ink alone, the ink filtering the pixel, the pixel alone. */
        out |= (uint32_t)((k * (1.0 - ba) * c + k * ba * b * c / 255.0 + (1.0 - k) * ba * b) / oa + 0.5) << s;
    }
    return out;
}

int AirDab(uint16_t *air, unsigned char *mask, int stride, int w, int h, int size, double amount,
    double x, double y, int box[4])
{
    double r = size / 2.0, o = (size & 1) ? 0.0 : 0.5;
    int i, j;

    x += o;
    y += o;
    if (!Clip(box, x, y, x, y, r + 1, w, h))
        return 0;
    for (j = box[1]; j <= box[3]; j++)
        for (i = box[0]; i <= box[2]; i++)
        {
            uint16_t *a = air + j * stride + i;
            double c = Fade(sqrt((i - x) * (i - x) + (j - y) * (j - y)), r, 1.0) * amount;

            if (c <= 0.0)
                continue;
            *a = (uint16_t)(*a + (65535 - *a) * c + 0.5);
            mask[j * stride + i] = (unsigned char)(*a / 257.0 + 0.5);
        }
    return 1;
}

double AirStep(int size)
{
    return greater(1.0, size / 8.0);
}

double AirAmount(int size, int strength)
{
    /* The puffs that reach a point as the brush passes over it, each
       counted as its coverage there. */
    double n = (size / 2.0 + 0.5) / AirStep(size);

    return 1.0 - pow(1.0 - strength / 100.0, 1.0 / n);
}

double AirHold(int strength, double time)
{
    /* As much as passing over it four times a second. */
    return 1.0 - pow(1.0 - strength / 100.0, 4.0 * time);
}
