/* Tests of the Fill tool's area; runs on any machine:
     g++ floodtest.cpp flood.cpp -o floodtest && ./floodtest */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "flood.h"

static int fails = 0;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL: %s\n", what); fails++; } } while (0)

#define W 24
#define H 16
static uint32_t src[W * H];
static unsigned char mask[W * H];
static int box[4];

static int fill(int x, int y, int tol, int alphaonly = 0, int x0 = 0, int y0 = 0, int x1 = W - 1, int y1 = H - 1)
{
    memset(mask, 0, sizeof(mask));
    return FloodMask(src, mask, W, x0, y0, x1, y1, x, y, tol, alphaonly, box);
}

static bool like(uint32_t a, uint32_t b, int tol)
{
    int aa = a >> 24, ba = b >> 24;

    if (abs(aa - ba) * 100 > tol * 255)
        return false;
    for (int s = 0; s < 24; s += 8)
        if (abs((int)((a >> s) & 255) * aa - (int)((b >> s) & 255) * ba) * 100 > tol * 65025)
            return false;
    return true;
}

int main(void)
{
    int i, t;

    /* A diagonal line: its upper side only, no leak through the corners. */
    for (i = 0; i < W * H; i++)
        src[i] = i % W == i / W ? 0xFF000000 : 0xFFFFFFFF;
    CHECK(fill(10, 0, 0) == W * H - H - H * (H - 1) / 2, "diagonal line holds");
    CHECK(mask[5 * W + 5] == 0 && mask[5 * W + 4] == 0 && mask[5 * W + 6] == 255, "one side only");
    CHECK(box[0] == 1 && box[1] == 0 && box[2] == W - 1 && box[3] == H - 1, "box");
    CHECK(fill(5, 5, 0) == 1 && box[0] == 5 && box[3] == 5, "one pixel of the line");
    CHECK(fill(5, 5, 100) == W * H, "tolerance 100: all");

    /* No further than the rectangle, and nothing from outside it. */
    for (i = 0; i < W * H; i++)
        src[i] = 0xFF123456;
    CHECK(fill(4, 4, 0, 0, 2, 3, 7, 9) == 6 * 7, "inside the selection");
    CHECK(box[0] == 2 && box[1] == 3 && box[2] == 7 && box[3] == 9, "selection box");
    CHECK(mask[2 * W + 4] == 0 && mask[4 * W + 8] == 0, "not beyond it");
    CHECK(fill(1, 4, 0, 0, 2, 3, 7, 9) == 0, "a click outside the selection");
    CHECK(fill(-1, 0, 0) == 0 && fill(0, H, 0) == 0, "a click outside the icon");

    /* Transparent pixels are the same, whatever colour they hide. */
    for (i = 0; i < W * H; i++)
        src[i] = (uint32_t)(i * 7919) & 0xFFFFFF;
    CHECK(fill(3, 3, 0) == W * H, "transparent: all the same");
    src[5] = 0x01000000;
    CHECK(fill(3, 3, 0) == W * H - 1, "alpha 1 is not transparent at 0");
    CHECK(fill(3, 3, 1) == W * H, "but like it at 1");

    /* Always against the clicked colour: a ramp does not carry it away. */
    for (i = 0; i < W * H; i++)
        src[i] = 0xFF000000 | (uint32_t)(i % W * 10) * 0x010101;
    CHECK(fill(0, 0, 0) == H, "ramp at 0");
    CHECK(fill(0, 0, 10) == 3 * H, "ramp at 10: up to 25 of 255");

    /* One step of one colour. */
    for (i = 0; i < W * H; i++)
        src[i] = i % W < 12 ? 0xFF808080 : 0xFF808081;
    CHECK(fill(0, 0, 0) == 12 * H, "exact at 0");
    CHECK(fill(0, 0, 1) == W * H, "one level at 1");

    /* The alpha alone. */
    for (i = 0; i < W * H; i++)
        src[i] = (i % W < 12 ? 0x80000000 : 0xFF000000) | ((uint32_t)(i * 7919) & 0xFFFFFF);
    CHECK(fill(0, 0, 0, 1) == 12 * H, "alpha only");

    /* Random pictures against a slow, simple fill. */
    srand(1);
    for (t = 0; t < 400; t++)
    {
        static const uint32_t cols[4] = {0xFF000000, 0xFF303030, 0x80FFFFFF, 0x00ABCDEF};
        static unsigned char m[W * H];
        int x = rand() % W, y = rand() % H, tol = rand() % 60, x0 = rand() % (x + 1), y0 = rand() % (y + 1);
        int x1 = x + rand() % (W - x), y1 = y + rand() % (H - y), n = 1, count;
        bool more = true;

        for (i = 0; i < W * H; i++)
            src[i] = cols[rand() % 3 == 0 ? rand() % 4 : t % 4];
        memset(m, 0, sizeof(m));
        m[y * W + x] = 255;
        while (more)
        {
            more = false;
            for (int b = y0; b <= y1; b++)
                for (int a = x0; a <= x1; a++)
                    if (m[b * W + a] == 0 && like(src[b * W + a], src[y * W + x], tol) &&
                        ((a > x0 && m[b * W + a - 1]) || (a < x1 && m[b * W + a + 1]) ||
                        (b > y0 && m[(b - 1) * W + a]) || (b < y1 && m[(b + 1) * W + a])))
                    {
                        m[b * W + a] = 255;
                        n++;
                        more = true;
                    }
        }
        count = fill(x, y, tol, 0, x0, y0, x1, y1);
        CHECK(count == n && memcmp(m, mask, sizeof(m)) == 0, "as the simple fill");
        for (i = 0; i < W * H; i++)
            if (mask[i] && (i % W < box[0] || i % W > box[2] || i / W < box[1] || i / W > box[3]))
                break;
        CHECK(i == W * H, "all inside the box");
    }
    if (fails)
    {
        printf("FAILED (%d failures)\n", fails);
        return 1;
    }
    printf("ok (0 failures)\n");
    return 0;
}
