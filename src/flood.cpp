/* The Fill tool's area: see flood.h. */

#include <stdlib.h>
#include "flood.h"

/* The largest difference of the alpha and the colours, each colour
   weighted with its pixel's alpha (so what is hidden in transparent
   pixels does not count), is at most tolerance percent. Whole numbers:
   at 0 nothing is rounded away. */
static bool Like(uint32_t a, uint32_t b, int tolerance, int alphaonly)
{
    int aa = a >> 24, ba = b >> 24, s;

    if (abs(aa - ba) * 100 > tolerance * 255)
        return false;
    if (alphaonly)
        return true;
    for (s = 0; s < 24; s += 8)
        if (abs((int)((a >> s) & 0xFF) * aa - (int)((b >> s) & 0xFF) * ba) * 100 > tolerance * 255 * 255)
            return false;
    return true;
}

int FloodMask(const uint32_t *src, unsigned char *mask, int stride, int x0, int y0, int x1, int y1,
    int x, int y, int tolerance, int alphaonly, int box[4])
{
    static const int dx[4] = {-1, 1, 0, 0}, dy[4] = {0, 0, -1, 1};
    int *stack, n = 0, count = 0, i;
    uint32_t want;

    if (x < x0 || y < y0 || x > x1 || y > y1)
        return 0;
    /* Every pixel is put on the stack once at most: when it is marked. */
    if ((stack = (int *)malloc((size_t)(x1 - x0 + 1) * (y1 - y0 + 1) * sizeof(int))) == NULL)
        return -1;
    want = src[y * stride + x];
    box[0] = box[2] = x;
    box[1] = box[3] = y;
    mask[y * stride + x] = 255;
    stack[n++] = y * stride + x;
    while (n > 0)
    {
        int p = stack[--n], px = p % stride, py = p / stride;

        count++;
        if (px < box[0]) box[0] = px;
        if (py < box[1]) box[1] = py;
        if (px > box[2]) box[2] = px;
        if (py > box[3]) box[3] = py;
        for (i = 0; i < 4; i++)
        {
            int nx = px + dx[i], ny = py + dy[i], q = ny * stride + nx;

            if (nx < x0 || ny < y0 || nx > x1 || ny > y1 || mask[q] != 0 ||
                !Like(src[q], want, tolerance, alphaonly))
                continue;
            mask[q] = 255;
            stack[n++] = q;
        }
    }
    free(stack);
    return count;
}
