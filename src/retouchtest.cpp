/* Tests of retouch.cpp; runs on any machine: make retouchtest && ./retouchtest */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "retouch.h"

#define S 64
static uint32_t a[S * S], b[S * S], c[S * S];
static struct Smudge sm;
static int box[4], bad;

static void Check(int ok, const char *what, int p, int q)
{
    if (!ok)
    {
        printf("FAIL %s (%d, %d)\n", what, p, q);
        bad++;
    }
}

static int Light(uint32_t p) { return ((p >> 16) & 255) + ((p >> 8) & 255) + (p & 255); }

static void Fill(uint32_t l, uint32_t r)
{
    for (int i = 0; i < S * S; i++)
        a[i] = i % S < S / 2 ? l : r;
}

int main()
{
    int t, i, size, al;

    /* One colour stays as it is, up to the edges; clear pixels stay clear. */
    for (al = 0; al < 2; al++)
        for (size = 1; size <= 32; size++)
        {
            Fill(0xFF3060C0, 0xFF3060C0);
            for (t = RET_BLUR; t <= RET_SHARPEN; t++)
            {
                Check(RetouchFull(a, b, S, S, S, t, size, al), "memory", t, size);
                Check(memcmp(a, b, sizeof(a)) == 0, "one colour", t, size);
            }
            SmudgeStart(&sm, a, S, S, S, size, 5, 5);
            memcpy(b, a, sizeof(a));
            SmudgeMove(&sm, b, S, S, S, size, 80, 5, 5, 70, 40, al, box);
            Check(memcmp(a, b, sizeof(a)) == 0, "one colour smudged", size, al);
        }
    Fill(0x00123456, 0x00123456);
    for (t = RET_BLUR; t < RET_NUM; t++)
    {
        RetouchFull(a, b, S, S, S, t, 9, 0);
        for (i = 0; i < S * S; i++)
            Check(b[i] >> 24 == 0, "clear stays clear", t, i);
    }
    /* Blur: soft between the two, untouched far away. A clear side takes
       the colour, not its own hidden one. */
    Fill(0xFFFF0000, 0xFF0000FF);
    RetouchFull(a, b, S, S, S, RET_BLUR, 12, 0);
    Check(b[20 * S] == a[20 * S] && b[20 * S + 63] == a[20 * S + 63], "blur far", 0, 0);
    Check(((b[20 * S + 31] >> 16) & 255) < 200 && (b[20 * S + 31] & 255) > 60 && b[20 * S + 31] >> 24 == 255, "blur middle", b[20 * S + 31], 0);
    Fill(0xFFFF0000, 0x0000FF00);
    RetouchFull(a, b, S, S, S, RET_BLUR, 12, 0);
    Check((b[20 * S + 32] >> 24) > 60 && (b[20 * S + 32] & 0xFFFFFF) == 0xFF0000, "blur into clear", b[20 * S + 32], 0);
    RetouchFull(a, b, S, S, S, RET_BLUR, 12, 1);
    Check((b[20 * S + 32] >> 24) > 60 && (b[20 * S + 32] & 0xFFFFFF) == 0x00FF00, "blur alpha", b[20 * S + 32], 0);
    /* Sharpen after blur: nearer to the hard edge. */
    Fill(0xFF404040, 0xFFC0C0C0);
    RetouchFull(a, b, S, S, S, RET_BLUR, 4, 0);
    RetouchFull(b, c, S, S, S, RET_SHARPEN, 4, 0);
    Check((c[20 * S + 32] & 255) > (b[20 * S + 32] & 255) && (c[20 * S + 31] & 255) < (b[20 * S + 31] & 255), "sharpen", c[20 * S + 32], b[20 * S + 32]);
    /* Mix: none, all, and lighten and darken go one way and keep alpha. */
    for (i = 0; i < 100000; i++)
    {
        uint32_t p = (uint32_t)(rand() & 0xFFFF) << 16 | (rand() & 0xFFFF), q;
        int m = rand() & 255;

        a[0] = p | 0x40000000;
        p = a[0];
        RetouchFull(a, b, S, 1, 1, RET_LIGHTEN, 1, 0);
        q = RetouchMix(p, b[0], m, 0);
        Check(q >> 24 == p >> 24 && Light(q) + 6 >= Light(p), "lighten", p, q);
        RetouchFull(a, b, S, 1, 1, RET_DARKEN, 1, 0);
        q = RetouchMix(p, b[0], m, 0);
        Check(q >> 24 == p >> 24 && Light(q) <= Light(p) + 6, "darken", p, q);
        Check(RetouchMix(p, b[0], 0, 0) == p && RetouchMix(p, b[0], 255, 0) == b[0], "mix ends", p, m);
        RetouchFull(a, b, S, 1, 1, RET_LIGHTEN, 1, 1);
        q = RetouchMix(p, b[0], m, 1);
        Check(q >> 24 >= p >> 24 && !((p ^ q) & 0xFFFFFF), "lighten alpha", p, q);
    }
    /* Red stays red when it gets lighter. */
    a[0] = 0xFFE02020;
    RetouchFull(a, b, S, 1, 1, RET_LIGHTEN, 1, 0);
    i = RetouchMix(a[0], b[0], 77, 0);
    Check(((i >> 16) & 255) > 224 && ((i >> 8) & 255) < 80, "light red", i, 0);
    /* Smudge: drags red into the blue; stronger goes further; nothing
       outside the box; standing still does nothing. */
    for (size = 1; size <= 32; size++)
    {
        int far[2], s;

        for (s = 0; s < 2; s++)
        {
            Fill(0xFFFF0000, 0xFF0000FF);
            memcpy(b, a, sizeof(a));
            SmudgeStart(&sm, b, S, S, S, size, 20, 30);
            SmudgeMove(&sm, b, S, S, S, size, 50, 20, 30, 20, 30, 0, box);
            Check(memcmp(a, b, sizeof(a)) == 0, "still", size, s);
            SmudgeMove(&sm, b, S, S, S, size, s ? 90 : 50, 20, 30, 50, 30, 0, box);
            for (i = 0; i < S * S; i++)
                if (a[i] != b[i])
                    Check(i % S >= box[0] && i % S <= box[2] && i / S >= box[1] && i / S <= box[3], "smudge box", size, i);
            for (far[s] = 32; far[s] < 63 && ((b[30 * S + far[s]] >> 16) & 255) > 20; far[s]++)
                ;
        }
        Check(far[0] > 32 && far[1] > far[0], "smudge distance", size * 1000 + far[0], far[1]);
        Check(!SmudgeMove(&sm, b, S, S, S, size, 50, -90, -90, -80, -80, 0, box), "outside", size, 0);
        SmudgeStart(&sm, b, S, S, S, size, -10, 70);
        SmudgeMove(&sm, b, S, S, S, size, 50, -10, 70, 70, -10, 0, box);
    }
    /* A selection: nothing outside it changes, and the speed of the mouse
       makes no difference. */
    {
        struct SelArea sel = {24, 0, 40, S - 1, 0};

        Fill(0xFFFF0000, 0xFF0000FF);
        memcpy(b, a, sizeof(a));
        SmudgeStart(&sm, b, S, S, S, 9, 10, 30);
        SmudgeMove(&sm, b, S, S, S, 9, 80, 10, 30, 60, 30, 0, box, &sel);
        memcpy(c, a, sizeof(a));
        SmudgeStart(&sm, c, S, S, S, 9, 10, 30);
        for (i = 10; i < 60; i++)
            SmudgeMove(&sm, c, S, S, S, 9, 80, i, 30, i + 1, 30, 0, box, &sel);
        Check(memcmp(b, c, sizeof(b)) == 0 && memcmp(a, b, sizeof(a)) != 0, "smudge speed", 0, 0);
        for (i = 0; i < S * S; i++)
            Check(a[i] == b[i] || (i % S >= 24 && i % S <= 40), "smudge outside", i % S, i / S);
    }
    printf("%s (%d failures)\n", bad ? "FAILED" : "ok", bad);
    return bad != 0;
}
