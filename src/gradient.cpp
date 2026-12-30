/* The Gradient tool's pixels: see gradient.h. */

#include <math.h>
#include "gradient.h"

/* The colour at t (0 to 1) between the two. The colours are weighted
   with their alpha, so a fade to a clear colour keeps the solid one's
   colour. */
static uint32_t Mix(uint32_t c0, uint32_t c1, double t)
{
    double a0 = (c0 >> 24) * (1.0 - t), a1 = (c1 >> 24) * t, a = a0 + a1;
    uint32_t out = (uint32_t)(a + 0.5) << 24;
    int s;

    if (a <= 0.0)
        return c0 & 0x00FFFFFF;
    for (s = 0; s < 24; s += 8)
        out |= (uint32_t)((((c0 >> s) & 0xFF) * a0 + ((c1 >> s) & 0xFF) * a1) / a + 0.5) << s;
    return out;
}

int GradientFill(const uint32_t *src, uint32_t *dst, int stride, int x0, int y0, int x1, int y1,
    int sx, int sy, int ex, int ey, uint32_t c0, uint32_t c1, int radial, int alphaonly)
{
    double dx = ex - sx, dy = ey - sy, len2 = dx * dx + dy * dy;
    int x, y, empty = 1;

    if (len2 == 0.0)
        return 0;
    for (y = y0; y <= y1 && empty; y++)
        for (x = x0; x <= x1 && empty; x++)
            if ((src[y * stride + x] >> 24) != 0)
                empty = 0;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++)
        {
            uint32_t p = src[y * stride + x], pa = p >> 24, c, a;
            double px = x - sx, py = y - sy;
            double t = radial ? sqrt((px * px + py * py) / len2) : (px * dx + py * dy) / len2;

            if (pa == 0 && !empty)
            {
                dst[y * stride + x] = p;
                continue;
            }
            c = Mix(c0, c1, t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t);
            a = empty ? c >> 24 : ((c >> 24) * pa + 127) / 255;
            dst[y * stride + x] = a << 24 | ((alphaonly ? p : c) & 0x00FFFFFF);
        }
    return 1;
}
