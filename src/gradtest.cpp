/* Tests of gradient.cpp: make gradtest && ./gradtest */

#include <stdio.h>
#include <string.h>
#include "gradient.h"

static int failures = 0;
#define CHECK(c, text) do { if (!(c)) { printf("FAIL: %s\n", text); failures++; } } while (0)

#define W 12
#define H 8
static uint32_t src[W * H], dst[W * H];
#define D(x, y) dst[(y) * W + (x)]

static void fill(uint32_t c)
{
    for (int i = 0; i < W * H; i++)
        src[i] = c, dst[i] = 0xDEADBEEF;
}

static int run(int sx, int sy, int ex, int ey, uint32_t c0, uint32_t c1, int radial, int alphaonly)
{
    return GradientFill(src, dst, W, 0, 0, W - 1, H - 1, sx, sy, ex, ey, c0, c1, radial, alphaonly);
}

int main()
{
    int x, y, ok;

    /* Along the line; all one colour before and after it. */
    fill(0xFF123456);
    CHECK(run(2, 3, 7, 3, 0xFF000000, 0xFFFFFFFF, 0, 0) == 1, "done");
    CHECK(D(2, 0) == 0xFF000000 && D(0, 5) == 0xFF000000, "start and before");
    CHECK(D(7, 0) == 0xFFFFFFFF && D(11, 7) == 0xFFFFFFFF, "end and after");
    CHECK(D(3, 4) == 0xFF333333 && D(4, 4) == 0xFF666666, "between");
    for (ok = 1, y = 1; y < H; y++)
        for (x = 0; x < W; x++)
            ok = ok && D(x, y) == D(x, 0);
    CHECK(ok, "the same across the line");
    /* Backwards, and a slanted line. */
    run(7, 0, 2, 0, 0xFF000000, 0xFFFFFFFF, 0, 0);
    CHECK(D(0, 0) == 0xFFFFFFFF && D(11, 0) == 0xFF000000 && D(6, 0) == 0xFF333333, "backwards");
    run(0, 0, 4, 4, 0xFF000000, 0xFFFFFFFF, 0, 0);
    CHECK(D(4, 0) == D(0, 4) && D(4, 0) == D(2, 2) && D(2, 2) == 0xFF808080, "slanted");

    /* Around the start, also outside the picture. */
    run(5, 4, 9, 4, 0xFFFF0000, 0xFF0000FF, 1, 0);
    CHECK(D(5, 4) == 0xFFFF0000 && D(9, 4) == 0xFF0000FF && D(1, 4) == 0xFF0000FF && D(5, 0) == 0xFF0000FF, "radial");
    CHECK(D(7, 4) == D(3, 4) && D(7, 4) == D(5, 6) && D(7, 4) == 0xFF800080, "radial between");
    CHECK(D(11, 0) == 0xFF0000FF, "radial after");
    CHECK(run(-20, -20, 40, 30, 0xFFFF0000, 0xFF0000FF, 0, 0) == 1 && D(0, 0) != D(11, 7), "ends outside");

    /* A click only. */
    fill(0xFF123456);
    CHECK(run(3, 3, 3, 3, 0xFF000000, 0xFFFFFFFF, 0, 0) == 0 && D(0, 0) == 0xDEADBEEF, "no line: nothing");

    /* The shape stays: its alpha times the gradient's. */
    src[0] = 0x00ABCDEF;
    src[1] = 0x80123456;
    run(0, 0, 11, 0, 0xFF0000FF, 0xFF0000FF, 0, 0);
    CHECK(D(0, 0) == 0x00ABCDEF, "clear pixels stay clear");
    CHECK(D(1, 0) == 0x800000FF && D(2, 0) == 0xFF0000FF, "soft edge stays soft");
    run(0, 0, 11, 0, 0x800000FF, 0x800000FF, 0, 0);
    CHECK(D(1, 0) == 0x400000FF && D(2, 0) == 0x800000FF, "half clear colour");
    /* Blue to nothing keeps its blue, whatever colour nothing has. */
    run(2, 0, 6, 0, 0xFF0000FF, 0x00FFFF00, 0, 0);
    CHECK(D(2, 0) == 0xFF0000FF && D(4, 0) == 0x800000FF && (D(6, 0) >> 24) == 0, "fade out");

    /* Nothing there: filled. Only the rectangle is looked at and changed. */
    fill(0);
    src[0] = 0xFFFFFFFF;
    GradientFill(src, dst, W, 2, 2, 5, 4, 2, 2, 5, 2, 0x80FF0000, 0xFF00FF00, 0, 0);
    CHECK(D(2, 2) == 0x80FF0000 && D(5, 4) == 0xFF00FF00, "empty rectangle is filled");
    CHECK(D(0, 0) == 0xDEADBEEF && D(6, 2) == 0xDEADBEEF && D(2, 5) == 0xDEADBEEF && D(5, 1) == 0xDEADBEEF, "inside only");
    run(0, 0, 11, 0, 0xFFFF0000, 0xFF00FF00, 0, 0);
    CHECK((D(0, 0) >> 24) == 255 && D(5, 4) == 0, "not empty: the shape only");

    /* Alpha only. */
    fill(0xFF123456);
    src[1] = 0x80123456;
    src[2] = 0;
    run(0, 0, 11, 0, 0x80FFFFFF, 0x80000000, 0, 1);
    CHECK(D(0, 0) == 0x80123456 && D(1, 0) == 0x40123456 && D(2, 0) == 0, "alpha only");

    printf(failures == 0 ? "ok (0 failures)\n" : "FAILED (%d failures)\n", failures);
    return failures != 0;
}
