/* Tests of the live effect settings: packing for project files, and
   which effects are drawn. Plain C++: build it on any machine with
   g++ fxtest.cpp effects.cpp -lm -o fxtest, or with the makefile. */

#include <stdio.h>
#include <string.h>
#include "effects.h"

static int failures = 0;

#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); failures++; } } while (0)

static int same(const struct LayerFx *a, const struct LayerFx *b)
{
    return a->on == b->on && a->p.brightness == b->p.brightness && a->p.glow == b->p.glow &&
        a->p.shadowx == b->p.shadowx && a->p.shadowy == b->p.shadowy &&
        a->p.shadowsoft == b->p.shadowsoft && a->p.shadowcolor == b->p.shadowcolor;
}

int main()
{
    struct LayerFx a, b;
    struct FxParams p;
    uint8_t buf[LFX_WORDS * 4 + 8];

    /* A cleared layer has no effects and needs no version 3. */
    memset(&a, 0, sizeof(a));
    CHECK(!LayerFxActive(&a), "cleared: not active");
    CHECK(!LayerFxStored(&a), "cleared: not stored");

    /* Round trip, with negative values. */
    FxReset(&a.p);
    a.on = LFX_GLOW | LFX_SHADOW;
    a.p.brightness = -40;
    a.p.glow = 5;
    a.p.shadowx = -3;
    a.p.shadowy = 4;
    a.p.shadowsoft = 25;
    a.p.shadowcolor = 0x123456;
    LayerFxPack(&a, buf);
    CHECK(buf[0] == 0 && buf[3] == (LFX_GLOW | LFX_SHADOW), "switches big endian");
    CHECK(buf[4] == 0xFF && buf[7] == (uint8_t)-40, "brightness big endian");
    memset(&b, 0x55, sizeof(b));
    LayerFxUnpack(&b, buf, LFX_WORDS);
    CHECK(same(&a, &b), "round trip");
    CHECK(b.p.size == 100, "size 100 after unpack");
    CHECK(LayerFxStored(&b) && LayerFxActive(&b), "stored and active");

    /* Off effects keep their values but are not drawn. */
    LayerFxParams(&b, &p);
    CHECK(p.brightness == 0 && p.glow == 5 && p.shadowx == -3 && p.shadowsoft == 25 && p.size == 100, "params leave brightness out");
    b.on = 0;
    CHECK(!LayerFxActive(&b) && LayerFxStored(&b), "all off: kept, not drawn");
    LayerFxParams(&b, &p);
    CHECK(p.glow == 0 && p.shadowx == 0 && p.shadowy == 0 && p.shadowsoft == 0, "all off: nothing in params");

    /* A switch on with nothing to draw. */
    memset(&b, 0, sizeof(b));
    b.on = LFX_BRIGHT | LFX_GLOW | LFX_SHADOW;
    CHECK(!LayerFxActive(&b), "on but zero: not active");

    /* Fewer words (an older writer): the missing ones are 0. */
    LayerFxUnpack(&b, buf, 3);
    CHECK(b.on == a.on && b.p.brightness == -40 && b.p.glow == 5 && b.p.shadowx == 0 && b.p.shadowcolor == 0, "three words");

    /* Out of range values are brought into range. */
    memset(&b, 0, sizeof(b));
    b.on = 0xFFFFFFFF;
    b.p.brightness = 1000;
    b.p.glow = -2;
    b.p.shadowx = 99;
    b.p.shadowy = -99;
    b.p.shadowsoft = 500;
    b.p.shadowcolor = 0xFF00FF00;
    LayerFxPack(&b, buf);
    LayerFxUnpack(&b, buf, LFX_WORDS);
    CHECK(b.on == (LFX_BRIGHT | LFX_GLOW | LFX_SHADOW), "unknown switches dropped");
    CHECK(b.p.brightness == FX_BRIGHT_MAX && b.p.glow == 0 && b.p.shadowx == FX_SHADOW_MAX &&
        b.p.shadowy == -FX_SHADOW_MAX && b.p.shadowsoft == FX_SOFT_MAX && b.p.shadowcolor == 0x00FF00, "clamped");

    /* The drawing: a glow around one dot reaches its neighbour. */
    {
        static uint32_t src[16 * 16], dst[16 * 16];

        memset(&a, 0, sizeof(a));
        a.on = LFX_GLOW;
        a.p.glow = 2;
        src[8 * 16 + 8] = 0xFFFF0000;
        LayerFxParams(&a, &p);
        CHECK(FxApply(src, dst, 16, 16, 16, &p), "FxApply");
        CHECK(dst[8 * 16 + 8] == 0xFFFF0000, "the dot stays");
        CHECK((dst[8 * 16 + 9] >> 24) != 0, "glow next to it");
        CHECK(dst[0] == 0, "far corner clear");
    }

    /* How far the effects reach. */
    memset(&a, 0, sizeof(a));
    CHECK(LayerFxReach(&a) == 0, "reach: none");
    a.on = LFX_GLOW | LFX_BRIGHT;
    a.p.glow = 5;
    a.p.brightness = 30;
    CHECK(LayerFxReach(&a) == 5, "reach: glow");
    a.on |= LFX_SHADOW;
    a.p.shadowx = -3;
    a.p.shadowy = 2;
    a.p.shadowsoft = 40;
    CHECK(LayerFxReach(&a) == 5 + 3 + 14, "reach: glow 5, then a shadow 3 away, blur 14");
    a.on = LFX_SHADOW;
    a.p.shadowsoft = 0;
    CHECK(LayerFxReach(&a) == 3, "reach: sharp shadow");

    /* A rectangle worked out on its own is exactly what the whole
       picture gives there, for every effect and near the edges. */
    {
        static uint32_t src[80 * 80], full[80 * 80], part[80 * 80];
        unsigned seed = 12345;
        int t, bad = 0;

        for (t = 0; t < 40; t++)
        {
            int i, x0, y0, x1, y1, x, y;

            for (i = 0; i < 80 * 80; i++)
            {
                seed = seed * 1103515245 + 12345;
                /* Sparse blobs: mostly transparent, some soft. */
                src[i] = ((seed >> 16) % 9 == 0) ? ((seed >> 8) & 0xFFFFFF) | (((seed >> 24) % 2) ? 0xFF000000 : 0x80000000) : 0;
            }
            FxReset(&p);
            p.brightness = (t % 3) * 30 - 30;
            p.glow = t % 7;
            p.shadowx = (t % 5) - 2;
            p.shadowy = (t % 4) - 1;
            p.shadowsoft = (t * 7) % (FX_SOFT_MAX + 1);
            p.shadowcolor = 0x204060;
            FxApply(src, full, 80, 80, 80, &p);
            memset(part, 0x5A, sizeof(part));
            seed = seed * 1103515245 + 12345;
            x0 = (seed >> 8) % 80;
            y0 = (seed >> 16) % 80;
            x1 = x0 + (seed >> 4) % 20;
            y1 = y0 + (seed >> 12) % 20;
            CHECK(FxApplyRect(src, part, 80, 80, 80, &p, x0, y0, x1, y1), "FxApplyRect");
            for (y = 0; y < 80; y++)
                for (x = 0; x < 80; x++)
                {
                    int in = x >= x0 && x <= x1 && y >= y0 && y <= y1;

                    if (in ? part[y * 80 + x] != full[y * 80 + x] : part[y * 80 + x] != 0x5A5A5A5A)
                        bad++;
                }
        }
        CHECK(bad == 0, "rectangles match the whole picture, and nothing else is written");
        if (bad)
            printf("  %d pixels differ\n", bad);
    }

    printf("%s (%d failures)\n", failures ? "FAILED" : "ok", failures);
    return failures != 0;
}
