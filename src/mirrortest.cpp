/* Tests mirror.cpp on any machine: make mirrortest CXX=g++ && ./mirrortest */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mirror.h"
#include "retouch.h"

#define S 64
static unsigned char a[S * S], b[S * S], want[S * S];
static int failures = 0;

static void Check(int ok, const char *what, int n)
{
    if (!ok && failures++ < 20)
        printf("FAILED: %s (%d)\n", what, n);
}

int main()
{
    int n, i, j, x, y, out[4][4];

    srand(1);
    for (n = 0; n < 4000; n++)
    {
        int w = 1 + rand() % S, h = 1 + rand() % S;
        int sx = rand() % 3 ? rand() % (2 * w - 1) : -1, sy = rand() % 3 ? rand() % (2 * h - 1) : -1;
        int box[4] = {rand() % (w + 8) - 4, rand() % (h + 8) - 4, 0, 0}, c;

        box[2] = box[0] + rand() % 20;
        box[3] = box[1] + rand() % 20;
        memset(a, 0, sizeof(a));
        /* What an earlier part of the stroke left, already mirrored, is
           not needed here: only the box has something. */
        for (y = box[1]; y <= box[3]; y++)
            for (x = box[0]; x <= box[2]; x++)
                if (x >= 0 && y >= 0 && x < w && y < h && rand() % 2)
                    a[y * S + x] = rand() % 256;
        memset(want, 0, sizeof(want));
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                for (j = 0; j < (sy < 0 ? 1 : 2); j++)
                    for (i = 0; i < (sx < 0 ? 1 : 2); i++)
                    {
                        int p = i ? sx - x : x, q = j ? sy - y : y;
                        if (p >= 0 && q >= 0 && p < w && q < h && a[q * S + p] > want[y * S + x])
                            want[y * S + x] = a[q * S + p];
                    }
        memcpy(b, a, sizeof(a));
        c = MirrorMask(b, S, w, h, sx, sy, box, out);
        Check(memcmp(b, want, sizeof(b)) == 0, "mirrored", n);
        /* All of it in the boxes, which do not overlap. */
        for (i = 0; i < c; i++)
        {
            Check(out[i][0] >= 0 && out[i][1] >= 0 && out[i][2] < w && out[i][3] < h &&
                out[i][0] <= out[i][2] && out[i][1] <= out[i][3], "box", n);
            for (y = out[i][1]; y <= out[i][3]; y++)
                for (x = out[i][0]; x <= out[i][2]; x++)
                {
                    Check(b[y * S + x] == want[y * S + x], "overlap", n);
                    b[y * S + x] = want[y * S + x] = 0;
                }
        }
        for (i = 0; i < S * S; i++)
            Check(b[i] == 0, "outside the boxes", n);
    }
    /* The other pen covers the mirrored pixels: the corner as Smudge has it. */
    for (n = 1; n <= 32; n++)
        for (x = -5; x < 70; x++)
        {
            int l = x - (n - 1) / 2, m = MirrorPen(63, x, n) - (n - 1) / 2;
            Check(m == 63 - (l + n - 1), "pen", n);
            Check(MirrorPen(63, MirrorPen(63, x, n), n) == x, "pen back", n);
        }
    /* Two smudges, a mirrored one beside the first, on a mirrored picture. */
    for (n = 1; n <= 12; n++)
    {
        static uint32_t p[S * S];
        static struct Smudge s, t;
        int bx[4], d = 0;

        for (y = 0; y < S; y++)
            for (x = 0; x < S / 2; x++)
                p[y * S + x] = p[y * S + S - 1 - x] = 0xFF000000 | (rand() & 0xFFFFFF);
        SmudgeStart(&s, p, S, S, S, n, 8, 20);
        SmudgeStart(&t, p, S, S, S, n, MirrorPen(63, 8, n), 20);
        SmudgeMove(&s, p, S, S, S, n, 70, 8, 20, 15, 30, 0, bx);
        SmudgeMove(&t, p, S, S, S, n, 70, MirrorPen(63, 8, n), 20, MirrorPen(63, 15, n), 30, 0, bx);
        for (y = 0; y < S; y++)
            for (x = 0; x < S / 2; x++)
                d += p[y * S + x] != p[y * S + S - 1 - x];
        Check(d == 0, "smudge", n);
    }
    /* From the left up to the line, then along it: both halves the same
       in the rows where only the pen on the line has been. */
    for (n = 2; n <= 16; n += 2)
    {
        static uint32_t p[S * S];
        static struct Smudge s;
        int bx[4], d = 0;

        for (y = 0; y < S; y++)
            for (x = 0; x < S / 2; x++)
                p[y * S + x] = p[y * S + S - 1 - x] = 0xFF000000 | (rand() & 0xFFFFFF);
        SmudgeStart(&s, p, S, S, S, n, 8, 12);
        SmudgeEven(&s, n, 1);
        SmudgeMove(&s, p, S, S, S, n, 70, 31, 12, 31, 50, 0, bx);
        for (y = 0; y < S; y++)
            for (x = 0; x < S / 2; x++)
                for (i = 0; i < 24; i += 8)
                    d += abs((int)(p[y * S + x] >> i & 255) - (int)(p[y * S + S - 1 - x] >> i & 255)) > 1;
        Check(d == 0, "smudge along the line", n);
    }
    Check(MirrorAt(64, 64) == 63 && MirrorAt(-9, 64) == 0 && MirrorAt(999, 64) == 126 && MirrorAt(63, 64) == 62, "at", 0);
    printf("%s (%d failures)\n", failures ? "FAILED" : "ok", failures);
    return failures != 0;
}
