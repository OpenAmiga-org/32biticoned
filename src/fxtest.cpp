/* Tests of the live effect settings: packing for project files, and
   which effects are drawn. Plain C++: build it on any machine with
   g++ fxtest.cpp effects.cpp -lm -o fxtest, or with the makefile. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "effects.h"

static int failures = 0;

#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); failures++; } } while (0)

static int same(const struct LayerFx *a, const struct LayerFx *b)
{
    return a->on == b->on && a->p.brightness == b->p.brightness && a->p.glow == b->p.glow &&
        a->p.shadowx == b->p.shadowx && a->p.shadowy == b->p.shadowy &&
        a->p.shadowsoft == b->p.shadowsoft && a->p.shadowcolor == b->p.shadowcolor &&
        a->p.outline == b->p.outline && a->p.outlinecolor == b->p.outlinecolor && a->p.fade == b->p.fade &&
        a->p.tint == b->p.tint && a->p.tintcolor == b->p.tintcolor &&
        a->p.bevel == b->p.bevel && a->p.bevelstrength == b->p.bevelstrength &&
        a->p.bevelangle == b->p.bevelangle && a->p.bevelin == b->p.bevelin &&
        a->p.hue == b->p.hue && a->p.saturation == b->p.saturation && a->p.contrast == b->p.contrast &&
        a->p.inner == b->p.inner && a->p.innerx == b->p.innerx && a->p.innery == b->p.innery &&
        a->p.innersoft == b->p.innersoft && a->p.innercolor == b->p.innercolor &&
        a->p.gloss == b->p.gloss && a->p.glosssize == b->p.glosssize && a->p.glosscurve == b->p.glosscurve &&
        a->p.blend == b->p.blend;
}

static uint32_t rnd(void)
{
    static uint32_t v = 2463534242u;

    v ^= v << 13; v ^= v >> 17; v ^= v << 5;
    return v;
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
    a.on = LFX_GLOW | LFX_SHADOW | LFX_OUTLINE;
    a.p.brightness = -40;
    a.p.outline = 3;
    a.p.outlinecolor = 0xABCDEF;
    a.p.glow = 5;
    a.p.shadowx = -3;
    a.p.shadowy = 4;
    a.p.shadowsoft = 25;
    a.p.shadowcolor = 0x123456;
    LayerFxPack(&a, buf);
    CHECK(buf[0] == 0 && buf[3] == (LFX_GLOW | LFX_SHADOW | LFX_OUTLINE), "switches big endian");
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
    /* Seven words (2.0 beta 2): no outline. */
    LayerFxUnpack(&b, buf, 7);
    CHECK(b.p.shadowcolor == 0x123456 && b.p.outline == 0 && b.p.outlinecolor == 0, "seven words: no outline");

    /* Out of range values are brought into range. */
    memset(&b, 0, sizeof(b));
    b.on = 0xFFFFFFFF;
    b.p.brightness = 1000;
    b.p.glow = -2;
    b.p.shadowx = 99;
    b.p.shadowy = -99;
    b.p.shadowsoft = 500;
    b.p.shadowcolor = 0xFF00FF00;
    b.p.outline = 77;
    b.p.outlinecolor = 0xFF112233;
    b.p.fade = 101;
    b.p.tint = -5;
    b.p.bevel = 99;
    b.p.bevelstrength = 101;
    b.p.bevelangle = -500;
    b.p.bevelin = 7;
    b.p.hue = 400;
    b.p.saturation = -101;
    b.p.contrast = 999;
    b.p.inner = 101;
    b.p.innerx = -99;
    b.p.innery = 99;
    b.p.innersoft = 41;
    b.p.innercolor = 0xFF123456;
    b.p.gloss = 101;
    b.p.glosssize = -1;
    b.p.glosscurve = -101;
    b.p.tintcolor = 0xFF445566;
    LayerFxPack(&b, buf);
    LayerFxUnpack(&b, buf, LFX_WORDS);
    CHECK(b.on == LFX_ALL, "unknown switches dropped");
    CHECK(b.p.outline == FX_OUTLINE_MAX && b.p.outlinecolor == 0x112233, "outline clamped");
    CHECK(b.p.fade == 100, "opacity clamped");
    CHECK(b.p.tint == 0 && b.p.tintcolor == 0x445566, "tint clamped");
    CHECK(b.p.bevel == FX_BEVEL_MAX && b.p.bevelstrength == 100 && b.p.bevelangle == -179 && b.p.bevelin == 1, "bevel clamped");
    CHECK(b.p.hue == 180 && b.p.saturation == -100 && b.p.contrast == 100, "colours clamped");
    CHECK(b.p.inner == 100 && b.p.innerx == -16 && b.p.innery == 16 && b.p.innersoft == 40 && b.p.innercolor == 0x123456, "inner shadow clamped");
    CHECK(b.p.gloss == 100 && b.p.glosssize == 0 && b.p.glosscurve == -100, "gloss clamped");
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

    /* An outline around a solid square: in its colour, opaque up to its
       width, outside the square only, nothing beyond. */
    {
        static uint32_t src[20 * 20], dst[20 * 20];
        int x, y;

        for (y = 8; y < 12; y++)
            for (x = 8; x < 12; x++)
                src[y * 20 + x] = 0xFF00FF00;
        memset(&a, 0, sizeof(a));
        a.on = LFX_OUTLINE;
        a.p.outline = 2;
        a.p.outlinecolor = 0x0000FF;
        LayerFxParams(&a, &p);
        CHECK(p.outline == 2 && p.outlinecolor == 0x0000FF, "outline params");
        CHECK(LayerFxActive(&a), "outline active");
        CHECK(FxApply(src, dst, 20, 20, 20, &p), "FxApply outline");
        CHECK(dst[9 * 20 + 9] == 0xFF00FF00 && dst[8 * 20 + 8] == 0xFF00FF00, "the square stays");
        CHECK(dst[9 * 20 + 7] == 0xFF0000FF && dst[9 * 20 + 6] == 0xFF0000FF, "two pixels of outline left of it");
        CHECK(dst[9 * 20 + 13] == 0xFF0000FF && dst[13 * 20 + 9] == 0xFF0000FF, "and right and below");
        CHECK(dst[9 * 20 + 5] == 0 && dst[9 * 20 + 14] == 0, "nothing beyond the width");
        CHECK((dst[6 * 20 + 6] >> 24) > 0 && (dst[6 * 20 + 6] >> 24) < 255, "a round, smooth corner");
        CHECK((dst[6 * 20 + 6] & 0xFFFFFF) == 0x0000FF, "the corner in the outline colour");
        a.on = 0;
        CHECK(!LayerFxActive(&a), "outline off: not active");
        LayerFxParams(&a, &p);
        CHECK(p.outline == 0, "outline off: not in params");
        /* The outline is made before the glow: the glow goes around it. */
        a.on = LFX_OUTLINE | LFX_GLOW;
        a.p.glow = 2;
        LayerFxParams(&a, &p);
        FxApply(src, dst, 20, 20, 20, &p);
        CHECK(dst[9 * 20 + 6] == 0xFF0000FF && (dst[9 * 20 + 5] >> 24) != 0, "glow outside the outline");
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
    a.on = LFX_SHADOW | LFX_OUTLINE | LFX_GLOW;
    a.p.outline = 4;
    a.p.glow = 5;
    CHECK(LayerFxReach(&a) == 4 + 5 + 3, "reach: outline, glow and shadow add up");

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
            p.outline = t % (FX_OUTLINE_MAX + 1);
            p.outlinecolor = 0xC08020;
            p.fade = (t % 3) * 30;
            p.tint = (t % 4) * 30;
            p.tintcolor = 0x30C060;
            p.bevel = t % (FX_BEVEL_MAX + 1);
            p.bevelstrength = 80;
            p.bevelangle = t * 9 - 179;
            p.bevelin = t & 1;
            p.hue = (t % 5) * 40 - 80;
            p.saturation = (t % 3) * 50 - 50;
            p.contrast = (t % 4) * 40 - 60;
            p.inner = (t % 3) * 45;
            p.innerx = t % 33 - 16;
            p.innery = 16 - (t * 5) % 33;
            p.innersoft = (t * 11) % (FX_SOFT_MAX + 1);
            p.innercolor = 0x80FF20;
            p.gloss = t % 6 == 5 ? 70 : 0;
            p.glosssize = 60;
            p.glosscurve = t * 5 - 100;
            if (t % 5 == 4)
                p.bevel = 0;
            if (t >= 30)
                p.outline = p.glow = p.shadowx = p.shadowy = p.shadowsoft = 0;  /* its own reach */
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

    /* Opacity: last, over everything the layer has; the colours stay. */
    {
        uint32_t src[16 * 16], full[16 * 16], half[16 * 16];
        int i, bad = 0;

        for (i = 0; i < 16 * 16; i++)
            src[i] = i % 16 >= 6 && i % 16 < 10 && i / 16 >= 6 && i / 16 < 10 ? 0xFF406080 : 0;
        memset(&a, 0, sizeof(a));
        FxReset(&a.p);
        a.on = LFX_OUTLINE | LFX_SHADOW;
        a.p.outline = 2;
        a.p.outlinecolor = 0xFF0000;
        a.p.shadowx = 3;
        a.p.fade = 50;                          /* not on */
        LayerFxParams(&a, &p);
        CHECK(p.fade == 0, "opacity off: not used");
        FxApply(src, full, 16, 16, 16, &p);
        a.on |= LFX_OPACITY;
        LayerFxParams(&a, &p);
        FxApply(src, half, 16, 16, 16, &p);
        for (i = 0; i < 16 * 16; i++)
            if ((half[i] & 0xFFFFFF) != (full[i] & 0xFFFFFF) || half[i] >> 24 != ((full[i] >> 24) * 50 + 50) / 100)
                bad++;
        CHECK(bad == 0, "opacity 50%: half of the picture, outline and shadow");
        CHECK(half[7 * 16 + 7] >> 24 == 128, "opaque to 128");
        a.on = LFX_OPACITY;
        CHECK(LayerFxActive(&a), "opacity alone is an effect");
        CHECK(LayerFxReach(&a) == 0, "opacity reaches no other pixel");
        a.p.fade = 100;
        LayerFxPack(&a, buf);
        LayerFxUnpack(&b, buf, LFX_WORDS);
        CHECK(same(&a, &b), "opacity 0 round trip");
        LayerFxUnpack(&b, buf, 9);
        CHECK(b.p.fade == 0 && !LayerFxActive(&b), "without its word: as it is");
        a.p.fade = 0;
        CHECK(!LayerFxActive(&a), "opacity 100%: nothing");
    }

    /* Tint: shades of the colour, as light as the pixel was; the
       outline and what comes after it keep their colours. */
    {
        static const uint32_t px[6] = {0xFF000000, 0xFFFFFFFF, 0xFF808080, 0x80404040, 0x00123456, 0xFFFF0000};
        uint32_t src[16 * 16], dst[16 * 16];
        int i;

        memset(src, 0, sizeof(src));
        for (i = 0; i < 6; i++)
            src[5 * 16 + 5 + i] = px[i];
        memset(&a, 0, sizeof(a));
        FxReset(&a.p);
        a.p.tint = 100;
        a.p.tintcolor = 0x2060C0;
        LayerFxParams(&a, &p);
        CHECK(p.tint == 0 && !LayerFxActive(&a) && LayerFxStored(&a), "tint off: kept, not used");
        a.on = LFX_TINT;
        CHECK(LayerFxActive(&a) && LayerFxReach(&a) == 0, "tint is an effect of the pixel alone");
        LayerFxParams(&a, &p);
        FxApply(src, dst, 16, 16, 16, &p);
        CHECK(dst[5 * 16 + 5] == 0xFF000000 && dst[5 * 16 + 6] == 0xFFFFFFFF, "black and white stay");
        CHECK(dst[5 * 16 + 7] == 0xFF2161C0, "middle grey: the colour");
        CHECK(dst[5 * 16 + 8] == 0x80103060, "darker, the alpha stays");
        CHECK(dst[5 * 16 + 9] == 0x00123456 && dst[0] == 0, "transparent pixels are left alone");
        CHECK(dst[5 * 16 + 10] == 0xFF133972, "red: the shade as light as it");
        p.tint = 50;
        FxApply(src, dst, 16, 16, 16, &p);
        CHECK(dst[5 * 16 + 7] == 0xFF5171A0, "half of it");
        p.tint = 100;
        p.tintcolor = 0x808080;
        FxApply(src, dst, 16, 16, 16, &p);
        CHECK(dst[5 * 16 + 10] == 0xFF4C4C4C, "grey: greyscale");
        p.outline = 1;
        p.outlinecolor = 0x0000FF;
        FxApply(src, dst, 16, 16, 16, &p);
        CHECK(dst[4 * 16 + 6] == 0xFF0000FF, "the outline is not tinted");
        LayerFxPack(&a, buf);
        LayerFxUnpack(&b, buf, LFX_WORDS);
        CHECK(same(&a, &b), "tint round trip");
        LayerFxUnpack(&b, buf, 10);
        CHECK(b.p.tint == 0 && !LayerFxActive(&b), "without its words: none");
    }

    /* Bevel: light on the light's side, dark on the other; the middle, the
       alpha and what is around the picture stay. */
    {
        uint32_t src[32 * 32], dst[32 * 32], in[32 * 32];
        int i, bad = 0, x, y;
#define G(d, x, y) ((int)((d)[(y) * 32 + (x)] & 0xFF))

        for (i = 0; i < 32 * 32; i++)
            src[i] = i % 32 >= 6 && i % 32 < 26 && i / 32 >= 6 && i / 32 < 26 ? 0xFF808080 : 0;
        memset(&a, 0, sizeof(a));
        FxReset(&a.p);
        a.p.bevel = 4;
        a.p.bevelstrength = 75;
        LayerFxParams(&a, &p);
        CHECK(p.bevel == 0 && !LayerFxActive(&a) && LayerFxStored(&a), "bevel off: kept, not used");
        a.on = LFX_BEVEL;
        CHECK(LayerFxActive(&a) && LayerFxReach(&a) == 10, "bevel active, its reach");
        LayerFxParams(&a, &p);
        CHECK(FxApply(src, dst, 32, 32, 32, &p), "FxApply bevel");
        for (i = 0; i < 32 * 32; i++)
            bad += (dst[i] >> 24) != (src[i] >> 24) || (src[i] == 0 && dst[i] != 0);
        CHECK(bad == 0, "bevel: the alpha stays");
        CHECK(G(dst, 6, 15) > 165 && G(dst, 15, 6) > 165 && G(dst, 25, 15) < 100 && G(dst, 15, 25) < 100, "light top left, dark bottom right");
        CHECK(G(dst, 7, 7) > G(dst, 6, 15) - 40 && G(dst, 15, 15) == 128, "the middle is as it was");
        CHECK(G(dst, 6, 15) > G(dst, 8, 15) && G(dst, 8, 15) > G(dst, 10, 15) && G(dst, 11, 15) <= 130, "fades inwards");
        /* Symmetric about the light's diagonal. */
        for (bad = 0, y = 0; y < 32; y++)
            for (x = 0; x < 32; x++)
                bad += abs(G(dst, x, y) - G(dst, y, x)) > 1;
        CHECK(bad == 0, "the same on both sides of the light");
        p.bevelin = 1;
        FxApply(src, in, 32, 32, 32, &p);
        CHECK(G(in, 6, 15) < 100 && G(in, 25, 15) > 165, "pressed in: the other way round");
        p.bevelin = 0;
        p.bevelangle = 180;
        FxApply(src, dst, 32, 32, 32, &p);
        for (bad = 0, i = 0; i < 32 * 32; i++)
            bad += abs((int)(dst[i] & 0xFF) - (int)(in[i] & 0xFF)) > 1;
        CHECK(bad == 0, "light from the bottom right: as pressed in");
        p.bevelangle = 90;
        FxApply(src, dst, 32, 32, 32, &p);
        CHECK(G(dst, 25, 15) > 165 && G(dst, 15, 6) > 165 && G(dst, 6, 15) < 100 && G(dst, 15, 25) < 100, "90 clockwise: from the top right");
        p.bevelangle = 45;
        FxApply(src, dst, 32, 32, 32, &p);
        CHECK(G(dst, 15, 6) > 200 && G(dst, 6, 15) == 128 && G(dst, 25, 15) == 128, "45: from the top");
        p.outline = 1;
        p.outlinecolor = 0x0000FF;
        FxApply(src, dst, 32, 32, 32, &p);
        CHECK(dst[5 * 32 + 15] == 0xFF0000FF, "the outline is not bevelled");
        /* A picture that fills the icon has its edge there. */
        for (i = 0; i < 32 * 32; i++)
            src[i] = 0xFF808080;
        LayerFxParams(&a, &p);
        FxApply(src, dst, 32, 32, 32, &p);
        CHECK(G(dst, 0, 15) > 165 && G(dst, 31, 15) < 100, "at the icon's edge");
        a.p.bevelangle = -100;
        a.p.bevelin = 1;
        LayerFxPack(&a, buf);
        LayerFxUnpack(&b, buf, LFX_WORDS);
        CHECK(same(&a, &b), "bevel round trip");
        LayerFxUnpack(&b, buf, 12);
        CHECK(b.p.bevel == 0 && !LayerFxActive(&b), "without its words: none");
        a.p.bevelstrength = 0;
        CHECK(!LayerFxActive(&a), "strength 0: nothing");
    }

    /* Inner shadow: from the side it is moved from, inside only. */
    {
        uint32_t src[32 * 32], dst[32 * 32];
        int i, bad, x, y;

        for (i = 0; i < 32 * 32; i++)
            src[i] = i % 32 >= 6 && i % 32 < 26 && i / 32 >= 6 && i / 32 < 26 ? 0xFF808080 : 0;
        memset(&a, 0, sizeof(a));
        FxReset(&a.p);
        a.p.inner = 50;
        a.p.innerx = 3;
        LayerFxParams(&a, &p);
        CHECK(p.inner == 0 && !LayerFxActive(&a) && LayerFxStored(&a), "inner shadow off: kept, not used");
        a.on = LFX_INNER;
        CHECK(LayerFxActive(&a) && LayerFxReach(&a) == 4, "inner shadow active, its reach");
        LayerFxParams(&a, &p);
        CHECK(FxApply(src, dst, 32, 32, 32, &p), "FxApply inner shadow");
        for (bad = 0, y = 0; y < 32; y++)
            for (x = 0; x < 32; x++)
                bad += dst[y * 32 + x] != (src[y * 32 + x] == 0 ? 0 : x < 9 ? 0xFF404040 : 0xFF808080);
        CHECK(bad == 0, "sharp, 3 to the right: the left 3 columns");
        p.innerx = 0;
        CHECK(FxApply(src, dst, 32, 32, 32, &p) && memcmp(src, dst, sizeof(src)) == 0, "no move, no softness: nothing");
        p.innersoft = 20;
        p.inner = 100;
        p.innercolor = 0xFFFFFF;
        FxApply(src, dst, 32, 32, 32, &p);
        for (bad = 0, y = 0; y < 32; y++)
            for (x = 0; x < 32; x++)
                bad += (dst[y * 32 + x] >> 24) != (src[y * 32 + x] >> 24) || dst[y * 32 + x] != dst[x * 32 + y] ||
                    dst[y * 32 + x] != dst[y * 32 + 31 - x];
        CHECK(bad == 0, "a glow: the same all round, the alpha stays");
        CHECK(G(dst, 6, 15) > 170 && G(dst, 6, 15) > G(dst, 8, 15) && G(dst, 8, 15) > G(dst, 10, 15) && G(dst, 15, 15) < 132, "fades inwards");
        /* A picture that fills the icon, half clear: its edge is the
           icon's, and moved out it leaves nothing on the other side. */
        for (i = 0; i < 32 * 32; i++)
            src[i] = 0x80808080;
        p.innercolor = 0;
        p.innerx = p.innery = 14;
        p.innersoft = 10;
        FxApply(src, dst, 32, 32, 32, &p);
        CHECK(dst[0] == 0x80000000 && dst[31 * 32 + 31] == 0x80808080 && dst[20 * 32 + 31] == 0x80808080, "half clear, to the icon's edge");
        p.outline = 1;
        p.outlinecolor = 0x0000FF;
        for (i = 0; i < 32 * 32; i++)
            src[i] = i % 32 >= 6 && i % 32 < 26 && i / 32 >= 6 && i / 32 < 26 ? 0xFF808080 : 0;
        FxApply(src, dst, 32, 32, 32, &p);
        CHECK(dst[5 * 32 + 15] == 0xFF0000FF, "the outline keeps its colour");
        a.p.innery = -5;
        a.p.innersoft = 13;
        a.p.innercolor = 0x12AB34;
        LayerFxPack(&a, buf);
        LayerFxUnpack(&b, buf, LFX_WORDS);
        CHECK(same(&a, &b), "inner shadow round trip");
        LayerFxUnpack(&b, buf, 19);
        CHECK(b.p.inner == 0 && !LayerFxActive(&b), "without its words: none");
        a.p.innerx = a.p.innery = a.p.innersoft = 0;
        CHECK(!LayerFxActive(&a), "not moved, not soft: nothing");
    }

    /* Blend modes: against the formula, and what they must leave alone. */
    {
        int i, m, k, bad = 0, alpha = 0;
        struct LayerFx own, out;

        for (i = 0; i < 200000; i++)
        {
            uint32_t d = rnd(), s = rnd(), o;

            m = i % FX_BLEND_NUM;
            if (i % 7 == 0) d |= 0xFF000000;
            if (i % 11 == 0) d &= 0xFFFFFF;
            o = FxBlendPixel(d, s, m);
            alpha += (o >> 24) != (s >> 24);
            for (k = 0; k < 24 && (s >> 24) != 0; k += 8)
            {
                double b = (d >> k & 255) / 255.0, c = (s >> k & 255) / 255.0, a1 = (d >> 24) / 255.0;
                double w = m == 0 ? c : m == 1 ? b * c : m == 2 ? 1 - (1 - b) * (1 - c) : b < 0.5 ? 2 * b * c : 1 - 2 * (1 - b) * (1 - c);

                w = ((1 - a1) * c + a1 * w) * 255;
                bad += w - (double)(o >> k & 255) > 1.01 || (double)(o >> k & 255) - w > 1.01;
            }
        }
        CHECK(bad == 0 && alpha == 0, "blend: as the formula, the alpha stays");
        for (bad = 0, i = 0; i < 256; i++)
        {
            uint32_t g = 0xFF000000 | i * 0x10101;

            bad += FxBlendPixel(g, 0xFFFFFFFF, FX_BLEND_MULTIPLY) != g || FxBlendPixel(g, 0xFF000000, FX_BLEND_MULTIPLY) != 0xFF000000;
            bad += FxBlendPixel(g, 0xFF000000, FX_BLEND_SCREEN) != g || FxBlendPixel(g, 0xFFFFFFFF, FX_BLEND_SCREEN) != 0xFFFFFFFF;
            bad += FxBlendPixel(0, g, FX_BLEND_OVERLAY) != g || FxBlendPixel(0xFF000000, g, FX_BLEND_OVERLAY) != 0xFF000000 ||
                FxBlendPixel(0xFFFFFFFF, g, FX_BLEND_OVERLAY) != 0xFFFFFFFF;
        }
        CHECK(bad == 0, "white and black exact, over nothing as it is");
        memset(&a, 0, sizeof(a));
        a.p.blend = FX_BLEND_SCREEN;
        CHECK(LayerFxBlend(&a) == 0 && LayerFxStored(&a), "blend off: kept, not used");
        a.on = LFX_OPACITY;
        CHECK(LayerFxBlend(&a) == FX_BLEND_SCREEN && !LayerFxActive(&a) && LayerFxReach(&a) == 0, "blend is not in the layer's look");
        LayerFxPack(&a, buf);
        LayerFxUnpack(&b, buf, LFX_WORDS);
        CHECK(same(&a, &b), "blend round trip");
        LayerFxUnpack(&b, buf, 27);
        CHECK(LayerFxBlend(&b) == 0, "without its word: normal");
        buf[27 * 4 + 3] = 9;
        LayerFxUnpack(&b, buf, LFX_WORDS);
        CHECK(LayerFxBlend(&b) == 0, "a mode it does not know: normal");
        /* A shared layer: its file's mode, or the icon's own. */
        memset(&own, 0, sizeof(own));
        LayerFxMerge(&out, &a, &own);
        CHECK(LayerFxBlend(&out) == FX_BLEND_SCREEN, "shared: the file's blend");
        own.on = LFX_OPACITY;
        LayerFxMerge(&out, &a, &own);
        CHECK(LayerFxBlend(&out) == 0, "shared: its own, normal");
        own.on = 0;
        LayerFxFill(&own, &a);
        CHECK(own.p.blend == FX_BLEND_SCREEN, "shared: shown before it is ticked");
        LayerFxClean(&own);
        CHECK(!LayerFxStored(&own), "shared: not kept");
    }

    /* Gloss: over the top of the drawing, wherever that is. */
    {
        uint32_t src[32 * 32], dst[32 * 32], moved[32 * 32];
        int i, bad, x, y;

        for (i = 0; i < 32 * 32; i++)
            src[i] = i % 32 >= 6 && i % 32 < 26 && i / 32 >= 6 && i / 32 < 26 ? 0xFF808080 : 0;
        memset(&a, 0, sizeof(a));
        FxReset(&a.p);
        a.p.gloss = 60;
        a.p.glosssize = 50;
        LayerFxParams(&a, &p);
        CHECK(p.gloss == 0 && !LayerFxActive(&a) && LayerFxStored(&a), "gloss off: kept, not used");
        a.on = LFX_GLOSS;
        CHECK(LayerFxActive(&a) && LayerFxReach(&a) == FX_WHOLE, "gloss active, it reaches everything");
        LayerFxParams(&a, &p);
        CHECK(FxApply(src, dst, 32, 32, 32, &p), "FxApply gloss");
        for (bad = 0, y = 0; y < 32; y++)
            for (x = 0; x < 32; x++)
                bad += (dst[y * 32 + x] >> 24) != (src[y * 32 + x] >> 24) || (y >= 16 && dst[y * 32 + x] != src[y * 32 + x]) ||
                    (src[y * 32 + x] != 0 && dst[y * 32 + x] != dst[y * 32 + 6]);
        CHECK(bad == 0, "straight: the lower half as it was, rows even, the alpha stays");
        CHECK(G(dst, 6, 6) > 195 && G(dst, 6, 6) > G(dst, 6, 10) && G(dst, 6, 10) > G(dst, 6, 15) && G(dst, 6, 15) > 150, "strongest at the top, a clear edge");
        p.glosscurve = 100;
        FxApply(src, dst, 32, 32, 32, &p);
        CHECK(G(dst, 15, 17) > 140 && G(dst, 6, 15) == 128 && G(dst, 25, 15) == 128, "curved down: lower in the middle");
        for (bad = 0, i = 0; i < 32 * 32; i++)
            bad += dst[i] != dst[i / 32 * 32 + 31 - i % 32];
        CHECK(bad == 0, "the same left and right");
        /* The drawing somewhere else, with a stray faint pixel: the same. */
        for (i = 0; i < 32 * 32; i++)
            src[i] = i % 32 >= 2 && i % 32 < 22 && i / 32 >= 12 ? 0xFF808080 : 0;
        src[5] = 0x08808080;
        FxApply(src, moved, 32, 32, 32, &p);
        for (bad = 0, y = 0; y < 20; y++)
            for (x = 0; x < 20; x++)
                bad += moved[(y + 12) * 32 + x + 2] != dst[(y + 6) * 32 + x + 6];
        CHECK(bad == 0, "goes with the drawing");
        p.glosscurve = -100;
        FxApply(src, dst, 32, 32, 32, &p);
        CHECK(G(dst, 11, 12 + 9) == 128 && G(dst, 2, 12 + 11) > 140, "curved up: lower at the sides");
        /* A line one pixel wide with faint pixels beside it. */
        for (i = 0; i < 32 * 32; i++)
            moved[i] = i / 32 < 4 || i / 32 >= 28 ? 0 : i % 32 == 16 ? 0xFF808080 : i % 32 == 14 || i % 32 == 18 ? 0x18808080 : 0;
        FxApply(moved, dst, 32, 32, 32, &p);
        CHECK(G(dst, 14, 24) == 128 && G(dst, 18, 24) == 128 && G(dst, 14, 8) > 150, "faint pixels beside a line: no further down");
        p.outline = 1;
        p.outlinecolor = 0x0000FF;
        FxApply(src, dst, 32, 32, 32, &p);
        CHECK(dst[11 * 32 + 10] == 0xFF0000FF, "the outline has no gloss");
        memset(src, 0, sizeof(src));
        CHECK(FxApply(src, dst, 32, 32, 32, &p) && memcmp(src, dst, sizeof(src)) == 0, "nothing drawn: nothing");
        a.p.glosscurve = -45;
        LayerFxPack(&a, buf);
        LayerFxUnpack(&b, buf, LFX_WORDS);
        CHECK(same(&a, &b), "gloss round trip");
        LayerFxUnpack(&b, buf, 24);
        CHECK(b.p.gloss == 0 && !LayerFxActive(&b), "without its words: none");
        a.p.gloss = 0;
        CHECK(!LayerFxActive(&a), "strength 0: nothing");
    }

    /* Colours: greys and the lightness stay for hue and saturation. */
    {
        static const uint32_t px[8] = {0xFF000000, 0xFFFFFFFF, 0xFF808080, 0x80805040, 0x00123456, 0xFFC04040, 0xFF4060A0, 0xFF333333};
        uint32_t src[16 * 16], dst[16 * 16];
        int i, bad, d;
#define PX(i) dst[5 * 16 + 5 + (i)]
#define CH(c, s) ((int)(((c) >> (s)) & 0xFF))
#define LUM(c) (CH(c, 16) * 299 + CH(c, 8) * 587 + CH(c, 0) * 114)

        memset(src, 0, sizeof(src));
        for (i = 0; i < 8; i++)
            src[5 * 16 + 5 + i] = px[i];
        memset(&a, 0, sizeof(a));
        FxReset(&a.p);
        a.p.hue = 60;
        LayerFxParams(&a, &p);
        CHECK(p.hue == 0 && !LayerFxActive(&a) && LayerFxStored(&a), "colours off: kept, not used");
        a.on = LFX_COLOURS;
        CHECK(LayerFxActive(&a) && LayerFxReach(&a) == 0, "colours are an effect of the pixel alone");
        for (bad = 0, d = -180; d <= 180; d += 15)
        {
            a.p.hue = d;
            LayerFxParams(&a, &p);
            FxApply(src, dst, 16, 16, 16, &p);
            bad += PX(0) != px[0] || PX(1) != px[1] || PX(2) != px[2] || PX(4) != px[4] || PX(7) != px[7] || dst[0] != 0 ||
                PX(3) >> 24 != 0x80 || abs(LUM(PX(3)) - LUM(px[3])) > 1000 || abs(LUM(PX(6)) - LUM(px[6])) > 1000;
        }
        CHECK(bad == 0, "hue: greys, clear pixels, alpha and lightness stay");
        p.hue = 60;
        FxApply(src, dst, 16, 16, 16, &p);
        CHECK(CH(PX(5), 8) > CH(px[5], 8) + 20 && CH(PX(5), 0) < CH(px[5], 0), "red turned right goes to yellow");
        p.hue = -60;
        FxApply(src, dst, 16, 16, 16, &p);
        CHECK(CH(PX(5), 0) > CH(px[5], 0) + 40 && CH(PX(5), 8) < CH(PX(5), 0), "and left to violet");
        p.hue = 180;
        FxApply(src, dst, 16, 16, 16, &p);
        i = (int)PX(3);
        p.hue = -180;
        FxApply(src, dst, 16, 16, 16, &p);
        CHECK((int)PX(3) == i, "half a turn is the same both ways");
        p.hue = 0;
        p.saturation = -100;
        FxApply(src, dst, 16, 16, 16, &p);
        for (bad = 0, i = 0; i < 8; i++)
            if (i != 4)
                bad += CH(PX(i), 16) != CH(PX(i), 8) || CH(PX(i), 8) != CH(PX(i), 0) || abs(LUM(PX(i)) - LUM(px[i])) > 1000;
        CHECK(bad == 0, "saturation -100: greyscale, as light");
        p.saturation = 50;
        FxApply(src, dst, 16, 16, 16, &p);
        CHECK(PX(2) == px[2] && CH(PX(6), 0) - CH(PX(6), 16) >= 142 && CH(PX(6), 0) - CH(PX(6), 16) <= 146, "saturation 50: half stronger");
        p.saturation = 0;
        p.contrast = -100;
        FxApply(src, dst, 16, 16, 16, &p);
        CHECK(PX(0) == 0xFF808080 && PX(5) == 0xFF808080 && PX(3) == 0x80808080, "contrast -100: flat");
        p.contrast = -50;
        FxApply(src, dst, 16, 16, 16, &p);
        CHECK(PX(0) == 0xFF404040 && PX(2) == 0xFF808080, "contrast -50: half");
        p.contrast = 100;
        FxApply(src, dst, 16, 16, 16, &p);
        CHECK(PX(5) == 0xFFFF0000 && PX(3) == 0x80800000 && PX(2) == 0xFF808080, "contrast 100: three times");
        for (bad = 0, p.contrast = -100; p.contrast <= 100; p.contrast++)
        {
            for (i = 0; i < 256; i++)
                src[i] = 0xFF000000 | (uint32_t)i * 0x010101;
            p.hue = p.contrast;
            FxApply(src, dst, 16, 16, 16, &p);
            for (i = 0; i < 256; i++)
                bad += CH(dst[i], 16) != CH(dst[i], 8) || CH(dst[i], 8) != CH(dst[i], 0);
        }
        CHECK(bad == 0, "greys stay grey at any contrast");
        src[5 * 16 + 7] = px[2];
        p.contrast = 0;
        p.hue = 90;
        p.tint = 100;
        p.tintcolor = 0x2060C0;
        FxApply(src, dst, 16, 16, 16, &p);
        CHECK(PX(2) == 0xFF2161C0, "the tint comes after it");
        a.p.hue = -170;
        a.p.saturation = -30;
        a.p.contrast = -7;
        LayerFxPack(&a, buf);
        LayerFxUnpack(&b, buf, LFX_WORDS);
        CHECK(same(&a, &b), "colours round trip");
        LayerFxUnpack(&b, buf, 16);
        CHECK(b.p.hue == 0 && !LayerFxActive(&b), "without its words: none");
    }

    /* A shared layer: the file's effects, some of them the icon's own. */
    {
        struct LayerFx file, own, m, f;

        memset(&file, 0, sizeof(file));
        memset(&own, 0, sizeof(own));
        file.on = LFX_OUTLINE | LFX_SHADOW;
        file.p.outline = 2;
        file.p.outlinecolor = 0x0000FF;
        file.p.shadowx = 3;
        file.p.shadowcolor = 0x102030;
        file.p.glow = 5;                        /* off: kept, not drawn */
        LayerFxMerge(&m, &file, &own);
        CHECK(same(&m, &file), "no own effects: the file's");
        own.on = LFX_GLOW;
        own.p.glow = 3;
        own.p.outline = 4;                      /* not on: not used */
        LayerFxMerge(&m, &file, &own);
        CHECK(m.on == (LFX_OUTLINE | LFX_SHADOW | LFX_GLOW) && m.p.glow == 3 && m.p.outline == 2 &&
            m.p.outlinecolor == 0x0000FF && m.p.shadowx == 3, "own glow, the rest the file's");
        own.on = LFX_OUTLINE | LFX_SHADOW;
        LayerFxClean(&own);
        CHECK(own.p.glow == 0 && own.p.outline == 4, "clean: only what is on stays");
        own.p.outline = 0;
        LayerFxMerge(&m, &file, &own);
        CHECK(!LayerFxActive(&m), "own at 0 takes the file's away");
        memset(&f, 0, sizeof(f));
        f.on = LFX_SHADOW;
        f.p.shadowx = 1;
        f.p.brightness = 9;
        LayerFxFill(&f, &file);
        CHECK(f.on == LFX_SHADOW && f.p.shadowx == 1 && f.p.outline == 2 && f.p.outlinecolor == 0x0000FF &&
            f.p.glow == 0 && f.p.brightness == 0, "fill: the file's, none for what is off there");
    }

    /* Skew and perspective: where a small block goes, against where its
       middle should be, and the shape of a full picture. */
    {
        static uint32_t src[64 * 64], dst[64 * 64], dst2[64 * 64];
        struct FxXform t;
        int bad = 0, i, x, y, n;

        FxXformReset(&t);
        CHECK(!FxXformWarps(&t) && !FxXformChanges(&t), "reset: no skew");
        for (n = 0; n < 4000; n++)
        {
            double cx, cy, u, v, a, k, s, g, r, wx, wy, sum = 0, mx = 0, my = 0;
            int bx = 8 + rnd() % 46, by = 8 + rnd() % 46;

            FxXformReset(&t);
            t.size = 70 + rnd() % 81;
            t.angle = rnd() % 4 == 0 ? (int)(rnd() % 360) - 179 : 0;
            t.flipx = rnd() % 5 == 0;
            t.flipy = rnd() % 5 == 0;
            if (rnd() % 3)
                t.skewx = (int)(rnd() % 81) - 40;
            if (rnd() % 3)
                t.skewy = (int)(rnd() % 81) - 40;
            if (rnd() % 3)
                t.perspx = (int)(rnd() % 121) - 60;
            if (rnd() % 3)
                t.perspy = (int)(rnd() % 121) - 60;
            t.dx = (int)(rnd() % 9) - 4;
            t.dy = (int)(rnd() % 9) - 4;
            if (!FxXformWarps(&t))
                continue;
            if (rnd() % 2)
            {
                t.cx2 = rnd() % 129;
                t.cy2 = rnd() % 129;
            }
            cx = t.cx2 == FX_MIDDLE ? 32 : t.cx2 / 2.0;
            cy = t.cy2 == FX_MIDDLE ? 32 : t.cy2 / 2.0;
            memset(src, 0, sizeof(src));
            for (y = -1; y < 2; y++)
                for (x = -1; x < 2; x++)
                    src[(by + y) * 64 + bx + x] = 0xFF3366CC;
            /* One step after the other. */
            u = bx + 0.5 - cx;
            v = by + 0.5 - cy;
            if (t.flipx) u = -u;
            if (t.flipy) v = -v;
            a = t.angle * M_PI / 180;
            k = t.size / 100.0;
            r = k * (u * cos(a) - v * sin(a));
            v = k * (u * sin(a) + v * cos(a));
            u = r - v * tan(t.skewx * M_PI / 180);
            v -= u * tan(t.skewy * M_PI / 180);
            /* The ends' widths are 1 to 1 - p. */
            r = 1 - abs(t.perspx) / 100.0;
            wx = t.perspx > 0 ? 64 - cx : cx;
            g = (1 - r) / (64 - wx + r * wx);
            s = 1 - g * (64 - wx);
            wy = 1 + g * (t.perspx > 0 ? u : -u);
            if (wy < 0.3)
                continue;
            u = u * s / wy;
            v = v * s / wy;
            r = 1 - abs(t.perspy) / 100.0;
            wx = t.perspy > 0 ? cy : 64 - cy;
            g = (1 - r) / (64 - wx + r * wx);
            s = 1 - g * (64 - wx);
            wy = 1 + g * (t.perspy > 0 ? -v : v);
            if (wy < 0.3)
                continue;
            u = u * s / wy + cx + t.dx;
            v = v * s / wy + cy + t.dy;
            if (u < 12 || v < 12 || u > 52 || v > 52)
                continue;
            FxTransform(src, dst, 64, 64, 64, &t);
            for (i = 0; i < 64 * 64; i++)
            {
                int al = dst[i] >> 24;

                sum += al;
                mx += al * (i % 64 + 0.5);
                my += al * (i / 64 + 0.5);
                if (al == 0 ? dst[i] != 0 : (dst[i] & 0xFFFFFF) != 0x3366CC)
                    bad |= 1;       /* one colour stays that colour */
            }
            if (sum <= 0 || fabs(mx / sum - u) > 0.6 || fabs(my / sum - v) > 0.6)
                bad += 2;
        }
        CHECK(bad == 0, "skew and perspective: a block goes where it should");

        for (i = 0; i < 64 * 64; i++)
            src[i] = 0xFF102030;
        FxXformReset(&t);
        t.perspy = 40;
        FxTransform(src, dst, 64, 64, 64, &t);
        {
            double width[64], lost = 0;

            for (y = 0; y < 64; y++)
                for (x = 0, width[y] = 0; x < 64; x++)
                {
                    width[y] += (dst[y * 64 + x] >> 24) / 255.0;
                    lost += dst[y * 64 + x] != dst[y * 64 + 63 - x];
                }
            /* From 38.4 (60%) at the top edge, moved down, to 64. */
            for (y = 0; y < 64 && width[y] < 30; y++)
                ;
            CHECK(y > 9 && y < 16 && width[y + 1] > 37 && width[y + 1] < 41, "the top is 60% as wide");
            CHECK(width[62] > 62 && width[62] <= 64 && width[63] > 0, "the bottom keeps its width");
            CHECK(lost == 0, "and it is the same on both sides");
        }
        /* The four ways are each other, turned. */
        t.angle = 0;
        FxTransform(src, dst, 64, 64, 64, &t);
        t.perspy = -40;
        FxTransform(src, dst2, 64, 64, 64, &t);
        for (i = bad = 0; i < 64 * 64; i++)
            bad += abs((int)(dst[i] >> 24) - (int)(dst2[(63 - i / 64) * 64 + i % 64] >> 24)) > 1;
        CHECK(bad == 0, "negative: the bottom");
        t.perspy = 0;
        t.perspx = 40;
        FxTransform(src, dst2, 64, 64, 64, &t);
        for (i = bad = 0; i < 64 * 64; i++)
            bad += abs((int)(dst[i] >> 24) - (int)(dst2[i % 64 * 64 + 63 - i / 64] >> 24)) > 1;
        CHECK(bad == 0, "horizontal: the right side");
        /* Everything at its largest, any centre: no crash, no colour lost. */
        for (n = 0; n < 300; n++)
        {
            FxXformReset(&t);
            t.size = n % 2 ? 150 : 50;
            t.angle = (int)(rnd() % 360) - 179;
            t.skewx = n % 4 < 2 ? 60 : -60;
            t.skewy = n % 8 < 4 ? 60 : -60;
            t.perspx = n % 16 < 8 ? 60 : -60;
            t.perspy = n % 32 < 16 ? 60 : -60;
            t.cx2 = (int)(rnd() % 200) - 30;
            t.cy2 = (int)(rnd() % 200) - 30;
            FxTransform(src, dst, 64, 64, 64, &t);
            for (i = 0; i < 64 * 64; i++)
                bad += dst[i] != 0 && (dst[i] & 0xFFFFFF) != 0x102030;
        }
        CHECK(bad == 0, "the largest values");
    }

    /* Sharp: each pixel a copy of one of the picture's. */
    {
        static uint32_t src[64 * 64], dst[64 * 64], dst2[64 * 64], small[16 * 16], big[64 * 48];
        struct FxXform t;
        int i, x, y, k, n, bad = 0;

        for (i = 0; i < 64 * 64; i++)
            src[i] = rnd() % 3 ? 0xFF000000 | i : 0x40000000 | i;
        for (k = 2; k <= 4; k++)
        {
            /* About the middle: each pixel k times as wide and high. */
            FxXformReset(&t);
            t.size = k * 100;
            t.sharp = 1;
            FxTransform(src, dst, 64, 64, 64, &t);
            for (i = 0; i < 64 * 64; i++)
            {
                x = (int)floor((i % 64 + 0.5 - 32) / k + 32);
                y = (int)floor((i / 64 + 0.5 - 32) / k + 32);
                bad += dst[i] != src[y * 64 + x];
            }
            /* From the top left corner: blocks from there on. */
            t.cx2 = t.cy2 = 0;
            FxTransform(src, dst, 64, 64, 64, &t);
            for (i = 0; i < 64 * 64; i++)
                bad += dst[i] != src[i / 64 / k * 64 + i % 64 / k];
            /* And back again: the same pixels. */
            if (k == 4)
                t.size = 25;
            else if (k == 2)
                t.size = 50;
            else
                continue;
            FxTransform(dst, dst2, 64, 64, 64, &t);
            for (i = 0; i < 64 * 64; i++)
                if (i % 64 < 64 / k && i / 64 < 64 / k)
                    bad += dst2[i] != src[i];
                else
                    bad += dst2[i] != 0;
        }
        CHECK(bad == 0, "sharp: whole sizes make even blocks");
        /* Twice the size, turned a quarter: the exact turn of the other. */
        FxXformReset(&t);
        t.size = 200;
        t.sharp = 1;
        FxTransform(src, dst, 64, 64, 64, &t);
        t.angle = 90;
        FxTransform(src, dst2, 64, 64, 64, &t);
        for (i = bad = 0; i < 64 * 64; i++)
            bad += dst2[i % 64 * 64 + 63 - i / 64] != dst[i];
        CHECK(bad == 0, "sharp: a quarter turn at 200%");
        /* At 100% it changes nothing by itself. */
        FxXformReset(&t);
        t.sharp = 1;
        CHECK(!FxXformChanges(&t), "sharp alone changes nothing");
        FxTransform(src, dst, 64, 64, 64, &t);
        CHECK(memcmp(src, dst, sizeof(src)) == 0, "sharp at 100%");
        /* Anything else: no pixel that is not in the picture. */
        for (n = bad = 0; n < 400; n++)
        {
            FxXformReset(&t);
            t.sharp = 1;
            t.size = n % 2 ? FX_XFSIZE_MIN + (int)(rnd() % 391) : 100;
            t.angle = (int)(rnd() % 360) - 179;
            t.flipx = rnd() % 2;
            t.dx = (int)(rnd() % 40) - 20;
            t.cx2 = (int)(rnd() % 200) - 30;
            if (n % 4 < 2)
            {
                t.skewx = (int)(rnd() % 121) - 60;
                t.perspy = (int)(rnd() % 121) - 60;
            }
            FxTransform(src, dst, 64, 64, 64, &t);
            for (i = 0; i < 64 * 64; i++)
                bad += dst[i] != 0 && dst[i] != src[dst[i] & 0xFFF];
        }
        CHECK(bad == 0, "sharp: no new colours");
        /* The scaling of pictures. */
        for (i = 0; i < 16 * 16; i++)
            small[i] = 0x80000000 | i;
        FxScaleSharp(small, 16, 16, 16, big, 64, 48, 64);
        for (i = bad = 0; i < 64 * 48; i++)
            bad += big[i] != small[i / 64 / 3 * 16 + i % 64 / 4];
        FxScaleSharp(big, 64, 48, 64, dst, 16, 16, 16);
        CHECK(bad == 0 && memcmp(dst, small, sizeof(small)) == 0, "sharp scaling there and back");
        for (n = bad = 0; n < 300; n++)
        {
            int sw = 1 + rnd() % 64, sh = 1 + rnd() % 64, w = 1 + rnd() % 64, h = 1 + rnd() % 64;

            FxScaleSharp(src, sw, sh, 64, dst, w, h, 64);
            for (y = 0; y < h; y++)
                for (x = 0; x < w; x++)
                {
                    k = dst[y * 64 + x] & 0xFFF;
                    bad += k % 64 >= sw || k / 64 >= sh || fabs((x + 0.5) * sw / w - k % 64 - 0.5) > 0.5001 ||
                        fabs((y + 0.5) * sh / h - k / 64 - 0.5) > 0.5001;
                }
        }
        CHECK(bad == 0, "sharp scaling takes the nearest pixel");
        /* Smooth at the new limits: no crash. */
        FxXformReset(&t);
        t.size = FX_XFSIZE_MIN;
        FxTransform(src, dst, 64, 64, 64, &t);
        CHECK(dst[0] == 0 && dst[32 * 64 + 32] != 0, "10%");
        t.size = FX_XFSIZE_MAX;
        FxTransform(src, dst, 64, 64, 64, &t);
        CHECK(dst[0] != 0 && dst[63 * 64 + 63] != 0, "400%");
    }

    /* Trim and Centre. */
    {
        static uint32_t px[64 * 64];
        int box[4] = {1, 1, 0, 0}, r[4], dx, dy, bad = 0, n;

        FxContent(px, 64, 64, 64, box);
        CHECK(box[0] > box[2], "nothing to see: empty");
        px[5 * 64 + 7] = 0x03FFFFFF;
        FxContent(px, 64, 64, 64, box);
        CHECK(box[0] > box[2], "alpha 3 is not seen");
        px[10 * 64 + 20] = 0x04000000;
        FxContent(px, 64, 64, 64, box);
        CHECK(box[0] == 20 && box[1] == 10 && box[2] == 20 && box[3] == 10, "one pixel");
        px[30 * 64 + 2] = 0xFF000000;
        px[12 * 64 + 41] = 0x80000000;
        FxContent(px, 64, 64, 64, box);
        CHECK(box[0] == 2 && box[1] == 10 && box[2] == 41 && box[3] == 30, "the box around them");
        FxTrim(box, 0, r);
        CHECK(r[0] == 2 && r[1] == 10 && r[2] == 40 && r[3] == 21, "trim");
        FxTrim(box, 1, r);
        CHECK(r[0] == 2 && r[1] == 1 && r[2] == 40 && r[3] == 40, "trim square");
        for (n = 0; n < 20000; n++)
        {
            int w = 16 + rnd() % 241, h = 16 + rnd() % 241, sq = rnd() % 2, l, m;

            box[0] = rnd() % w;
            box[1] = rnd() % h;
            box[2] = box[0] + rnd() % (w - box[0]);
            box[3] = box[1] + rnd() % (h - box[1]);
            FxTrim(box, sq, r);
            /* All of it inside, in the middle, 16 to 256. */
            l = box[0] - r[0];
            m = r[0] + r[2] - 1 - box[2];
            bad += l < 0 || m < 0 || abs(l - m) > 1 || r[2] < 16 || r[2] > 256;
            l = box[1] - r[1];
            m = r[1] + r[3] - 1 - box[3];
            bad += l < 0 || m < 0 || abs(l - m) > 1 || r[3] < 16 || r[3] > 256 || (sq && r[2] != r[3]);
            FxCentre(box, w, h, &dx, &dy);
            l = box[0] + dx;
            m = w - 1 - box[2] - dx;
            bad += l < 0 || m < 0 || abs(l - m) > 1;
            l = box[1] + dy;
            m = h - 1 - box[3] - dy;
            bad += l < 0 || m < 0 || abs(l - m) > 1;
            /* Once more: nothing to do. */
            box[0] += dx; box[2] += dx; box[1] += dy; box[3] += dy;
            FxCentre(box, w, h, &dx, &dy);
            bad += dx != 0 || dy != 0;
        }
        CHECK(bad == 0, "trim and centre keep it all, in the middle");
    }

    printf("%s (%d failures)\n", failures ? "FAILED" : "ok", failures);
    return failures != 0;
}
