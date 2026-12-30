/* Rounded rectangles and the filled polygon (see shapes.h). */

#include <math.h>
#include "shapes.h"

static int lesser(int a, int b) { return a < b ? a : b; }
static int greater(int a, int b) { return a > b ? a : b; }

static int Clip(int box[4], int x0, int y0, int x1, int y1, int w, int h)
{
    box[0] = greater(x0, 0);
    box[1] = greater(y0, 0);
    box[2] = lesser(x1, w - 1);
    box[3] = lesser(y1, h - 1);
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

/* How far px, py is outside (inside: below 0) a rectangle around 0, 0,
   hx, hy from its centre to its sides, with corners of radius r. */
static double Distance(double px, double py, double hx, double hy, double r)
{
    double qx = fabs(px) - hx + r, qy = fabs(py) - hy + r;
    double ox = qx > 0.0 ? qx : 0.0, oy = qy > 0.0 ? qy : 0.0, in = qx > qy ? qx : qy;

    return sqrt(ox * ox + oy * oy) + (in < 0.0 ? in : 0.0) - r;
}

/* The radius that fits a rectangle of w x h pixels. */
static double Fit(int radius, int w, int h)
{
    double m = lesser(w, h) / 2.0;

    return radius < 0 ? 0.0 : (radius < m ? radius : m);
}

int RoundedFill(unsigned char *mask, int stride, int w, int h, int x0, int y0, int x1, int y1,
    int radius, int aa, int box[4])
{
    int l = lesser(x0, x1), r = greater(x0, x1), t = lesser(y0, y1), b = greater(y0, y1), x, y;
    double cx = (l + r) / 2.0, cy = (t + b) / 2.0, hx = (r - l + 1) / 2.0, hy = (b - t + 1) / 2.0;
    double rad = Fit(radius, r - l + 1, b - t + 1);

    if (!Clip(box, l, t, r, b, w, h))
        return 0;
    for (y = box[1]; y <= box[3]; y++)
        for (x = box[0]; x <= box[2]; x++)
        {
            double d = Distance(x - cx, y - cy, hx, hy, rad);

            Put(mask + y * stride + x, aa ? 0.5 - d : (d <= 1e-6 ? 1.0 : 0.0));
        }
    return 1;
}

int RoundedLine(unsigned char *mask, int stride, int w, int h, int x0, int y0, int x1, int y1,
    int radius, int size, int aa, int box[4])
{
    int l = lesser(x0, x1), r = greater(x0, x1), t = lesser(y0, y1), b = greater(y0, y1), x, y;
    double cx = (l + r) / 2.0, cy = (t + b) / 2.0, hx = (r - l) / 2.0, hy = (b - t) / 2.0;
    double rad = Fit(radius, r - l + 1, b - t + 1), half = size / 2.0;

    if (size == 1 && !aa)
    {
        /* Inside, with a neighbour outside: a line without steps of two
           pixels, and the same shape as the filled one. */
        double fx = hx + 0.5, fy = hy + 0.5;

        if (!Clip(box, l, t, r, b, w, h))
            return 0;
        for (y = box[1]; y <= box[3]; y++)
            for (x = box[0]; x <= box[2]; x++)
            {
                double px = x - cx, py = y - cy;

                if (Distance(px, py, fx, fy, rad) <= 1e-6 &&
                    (Distance(px - 1, py, fx, fy, rad) > 1e-6 || Distance(px + 1, py, fx, fy, rad) > 1e-6 ||
                     Distance(px, py - 1, fx, fy, rad) > 1e-6 || Distance(px, py + 1, fx, fy, rad) > 1e-6))
                    mask[y * stride + x] = 255;
            }
        return 1;
    }
    /* The line's middle goes through the edge pixels' centres, half a
       pixel inside the filled shape; an even pen is centred between
       pixels, as for the other tools. */
    rad = rad > 0.5 ? rad - 0.5 : 0.0;
    if (!(size & 1))
    {
        cx += 0.5;
        cy += 0.5;
    }
    if (!Clip(box, l - size / 2 - 1, t - size / 2 - 1, r + size / 2 + 2, b + size / 2 + 2, w, h))
        return 0;
    for (y = box[1]; y <= box[3]; y++)
        for (x = box[0]; x <= box[2]; x++)
        {
            double d = fabs(Distance(x - cx, y - cy, hx, hy, rad));

            Put(mask + y * stride + x, aa ? half + 0.5 - d : (d <= half + 1e-6 ? 1.0 : 0.0));
        }
    return 1;
}

int PolygonFill(unsigned char *mask, int stride, int w, int h, const int *px, const int *py, int n, int box[4])
{
    int x0, y0, x1, y1, x, y, i, j;

    if (n < 3)
        return 0;
    x0 = x1 = px[0];
    y0 = y1 = py[0];
    for (i = 1; i < n; i++)
    {
        x0 = lesser(x0, px[i]);
        x1 = greater(x1, px[i]);
        y0 = lesser(y0, py[i]);
        y1 = greater(y1, py[i]);
    }
    if (!Clip(box, x0, y0, x1, y1, w, h))
        return 0;
    for (y = box[1]; y <= box[3]; y++)
        for (x = box[0]; x <= box[2]; x++)
        {
            int in = 0;

            for (i = 0, j = n - 1; i < n; j = i++)
                if ((py[i] > y) != (py[j] > y) &&
                    x < (double)(px[j] - px[i]) * (y - py[i]) / (py[j] - py[i]) + px[i])
                    in = !in;
            if (in)
                mask[y * stride + x] = 255;
        }
    return 1;
}
