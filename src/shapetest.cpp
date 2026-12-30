/* Tests of shapes.cpp; runs on any machine: make shapetest && ./shapetest */

#include <stdio.h>
#include <string.h>
#include "shapes.h"

#define S 64
static unsigned char a[S * S], b[S * S];
static int box[4], bad;

static void Check(int ok, const char *what, int p, int q)
{
    if (!ok)
    {
        printf("FAIL %s (%d, %d)\n", what, p, q);
        bad++;
    }
}

static int Count(const unsigned char *m)
{
    int i, n = 0;

    for (i = 0; i < S * S; i++)
        n += m[i] != 0;
    return n;
}

/* Left-right and up-down the same, in the rectangle x0, y0 - x1, y1. */
static int Even(const unsigned char *m, int x0, int y0, int x1, int y1)
{
    int x, y;

    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++)
            if (m[y * S + x] != m[y * S + x0 + x1 - x] || m[y * S + x] != m[(y0 + y1 - y) * S + x])
                return 0;
    return 1;
}

int main()
{
    static const int sqx[] = {5, 20, 20, 5}, sqy[] = {5, 5, 20, 20};
    static const int bowx[] = {10, 40, 10, 40}, bowy[] = {10, 40, 40, 10};
    int r, aa, x, y, w, size;

    for (aa = 0; aa < 2; aa++)
    {
        /* Radius 0: the plain rectangle, from any corner. */
        memset(a, 0, sizeof(a));
        RoundedFill(a, S, S, S, 30, 25, 10, 5, 0, aa, box);
        Check(Count(a) == 21 * 21 && a[5 * S + 10] == 255 && a[25 * S + 30] == 255, "fill 0", aa, Count(a));
        for (r = 1; r <= 32; r++)
            for (w = 1; w <= 40; w++)
            {
                memset(a, 0, sizeof(a));
                RoundedFill(a, S, S, S, 10, 12, 10 + w - 1, 41, r, aa, box);
                Check(Even(a, 10, 12, 10 + w - 1, 41), "fill even", r, w);
                Check(a[12 * S + 10 + w / 2] != 0 && a[27 * S + 10] >= 250, "fill reaches its sides", r, w);
                Check(a[11 * S + 10 + w / 2] == 0 && a[27 * S + 9] == 0, "fill inside its rectangle", r, w);
                for (size = 1; size <= 16; size++)
                {
                    memset(b, 0, sizeof(b));
                    RoundedLine(b, S, S, S, 10, 12, 10 + w - 1, 41, r, size, aa, box);
                    if (size & 1)
                        Check(Even(b, 0, 0, 2 * 10 + w - 1, 53), "line even", r, w);
                    Check(b[27 * S + 10] >= 250, "line on its side", r, size);
                    for (y = 0; y < S; y++)
                        for (x = 0; x < S; x++)
                            if (b[y * S + x] && (x < box[0] || x > box[2] || y < box[1] || y > box[3]))
                                Check(0, "line in its box", x, y);
                }
                /* One pixel wide: only pixels of the filled one, none of
                   it missing outside the line. */
                if (!aa)
                {
                    memset(b, 0, sizeof(b));
                    RoundedLine(b, S, S, S, 10, 12, 10 + w - 1, 41, r, 1, 0, box);
                    for (y = 1; y < S - 1; y++)
                        for (x = 1; x < S - 1; x++)
                        {
                            int in = a[y * S + x], edge = in && !(a[y * S + x - 1] && a[y * S + x + 1] &&
                                a[(y - 1) * S + x] && a[(y + 1) * S + x]);
                            Check((b[y * S + x] != 0) == (edge != 0), "line is the edge", r, w);
                        }
                }
            }
        /* Half outside, and all outside. */
        memset(a, 0, sizeof(a));
        Check(RoundedFill(a, S, S, S, -10, -10, 10, 10, 6, aa, box) && Count(a) > 0, "half outside", aa, 0);
        memset(a, 0, sizeof(a));
        Check(!RoundedFill(a, S, S, S, -30, -30, -10, -10, 6, aa, box) && Count(a) == 0, "outside", aa, 0);
        Check(!RoundedLine(a, S, S, S, 80, 80, 90, 90, 6, 3, aa, box) && Count(a) == 0, "line outside", aa, 0);
    }
    /* A corner of radius 4 is cut, one of 1 is not (without aa). */
    memset(a, 0, sizeof(a));
    RoundedFill(a, S, S, S, 10, 10, 29, 29, 4, 0, box);
    Check(a[10 * S + 10] == 0 && a[10 * S + 13] == 255 && a[11 * S + 11] == 255, "corner 4", 0, 0);
    memset(a, 0, sizeof(a));
    RoundedFill(a, S, S, S, 10, 10, 29, 29, 1, 0, box);
    Check(a[10 * S + 10] == 255, "corner 1", 0, 0);

    memset(a, 0, sizeof(a));
    PolygonFill(a, S, S, S, sqx, sqy, 4, box);
    Check(a[12 * S + 12] == 255 && a[12 * S + 4] == 0 && a[12 * S + 21] == 0 && Count(a) >= 15 * 15, "square", Count(a), 0);
    memset(a, 0, sizeof(a));
    PolygonFill(a, S, S, S, bowx, bowy, 4, box);
    /* Two triangles, above and below the crossing. */
    Check(a[14 * S + 25] == 255 && a[36 * S + 25] == 255 && a[25 * S + 14] == 0 && a[25 * S + 36] == 0, "bow", 0, 0);
    memset(a, 0, sizeof(a));
    Check(!PolygonFill(a, S, S, S, sqx, sqy, 2, box) && Count(a) == 0, "two corners", 0, 0);
    printf("%s (%d failures)\n", bad ? "FAILED" : "ok", bad);
    return bad != 0;
}
