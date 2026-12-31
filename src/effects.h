#ifndef EFFECTS_H
#define EFFECTS_H

/* Image effects: size, colours, tint, brightness, bevel, inner
   shadow, gloss, outline, glow, shadow and opacity, applied in that order to an ARGB picture (0xAARRGGBB, one uint32 per pixel). Plain C++ with no
   Amiga calls, so it can be tested on any machine. */

#include <stdint.h>

#define FX_BRIGHT_MIN   -255
#define FX_BRIGHT_MAX   255
#define FX_GLOW_MAX     20
#define FX_SIZE_MIN     50
#define FX_SIZE_MAX     150
#define FX_SHADOW_MAX   16
#define FX_SOFT_MAX     40  /* tenths: 0.0 to 4.0 */
#define FX_OUTLINE_MAX  4   /* outline width in pixels */
#define FX_BEVEL_MAX    8   /* bevel width in pixels */
#define FX_BEVEL_SIZE   4   /* and what it starts with */
#define FX_BLEND_NORMAL    0   /* how a layer goes onto those below */
#define FX_BLEND_MULTIPLY  1
#define FX_BLEND_SCREEN    2
#define FX_BLEND_OVERLAY   3
#define FX_BLEND_NUM       4
#define FX_GLOSS_SIZE   50  /* what the gloss starts with: how far down, */
#define FX_GLOSS_CURVE  100 /* and its edge, curved down */
#define FX_INNER_MOVE   2   /* what the inner shadow starts with: right */
#define FX_INNER_SOFT   20  /* and down, and its softness */

struct FxParams
{
    int brightness; /* added to every colour channel, 0 = unchanged */
    int glow;       /* glow width in pixels, 0 = no glow */
    int size;       /* percent, 100 = unchanged */
    int shadowx, shadowy;   /* shadow offset in pixels */
    int shadowsoft;         /* shadow softness in tenths, 0 = sharp; no
                               shadow when these three are all 0 */
    uint32_t shadowcolor;   /* 0x00RRGGBB */
    int outline;            /* outline width in pixels, 0 = none */
    uint32_t outlinecolor;  /* 0x00RRGGBB */
    int fade;               /* percent taken off the opacity of all of it,
                               0 = as it is, 100 = nothing is seen */
    int blend;              /* FX_BLEND_...: how the layer's colours mix with
                               the layers below; FxApply leaves it out */
    int tint;               /* how much of the tint, percent, 0 = none */
    uint32_t tintcolor;     /* 0x00RRGGBB */
    int bevel;              /* width of the bevel's edge in pixels, */
    int bevelstrength;      /* percent; no bevel when one of them is 0 */
    int bevelangle;         /* where the light comes from: degrees
                               clockwise from the top left */
    int bevelin;            /* 1: pressed in, 0: raised */
    int hue;                /* degrees the colours are turned, 0 = none */
    int saturation;         /* percent more or less: -100 grey, 0 as it
                               is, 100 twice as strong */
    int contrast;           /* -100 all middle grey, 0 as it is, 100
                               three times as far from middle grey */
    int inner;              /* the inner shadow's strength, percent */
    int innerx, innery;     /* moved in by this many pixels */
    int innersoft;          /* softness in tenths; none when these three
                               are all 0 */
    uint32_t innercolor;    /* 0x00RRGGBB; a light one is an inner glow */
    int gloss;              /* a white shine from the top, percent */
    int glosssize;          /* how far down the drawing it goes, percent;
                               no gloss when one of the two is 0 */
    int glosscurve;         /* its lower edge: -100 curved up, 0 straight,
                               100 curved down */
};

/* The AmigaOS 4 selected-image look (measured on the stock icons). */
extern const int fx_default_brightness;
extern const int fx_default_glow;

void FxReset(struct FxParams *p);

/* A size (percent) that leaves room for a glow of the given width around
   the picture's pixels; 100 when there is room already. */
int FxDefaultSize(const uint32_t *src, int w, int h, int stride, int glow);

/* src and dst are w x h with `stride` pixels per row; they must not
   overlap. Returns 0 when out of memory (dst then has no glow). */
int FxApply(const uint32_t *src, uint32_t *dst, int w, int h, int stride, const struct FxParams *p);

/* FxApply for the rectangle x0, y0 - x1, y1 (inclusive) of dst only:
   reads src around it as far as the effects reach and gives exactly
   the pixels FxApply gives there. p->size must be 100. Returns 0 when
   out of memory (dst is then unchanged). */
int FxApplyRect(const uint32_t *src, uint32_t *dst, int w, int h, int stride, const struct FxParams *p,
    int x0, int y0, int x1, int y1);
/* How far the effects reach from a pixel (size 100): FX_WHOLE with a
   gloss, which goes by where the whole drawing begins and ends. */
#define FX_WHOLE        256
int FxReach(const struct FxParams *p);

/* The Transform window's changes, which are written into the pixels:
   flips, then rotation and size, then skew, then perspective, all about
   one centre (by default the middle of the picture), then a move. */
#define FX_ANGLE_MAX    180 /* degrees, -179 to 180, positive clockwise */
#define FX_XFSIZE_MIN   10  /* percent; the slider and the brush go from */
#define FX_XFSIZE_MAX   400 /* FX_SIZE_MIN to FX_SIZE_MAX */
#define FX_SKEW_MAX     60  /* degrees either way */
#define FX_PERSP_MAX    60  /* percent either way */
#define FX_MIDDLE       (-0x7FFF)   /* FxXform centre: the picture's middle */

struct FxXform
{
    int size;       /* percent, 100 = unchanged */
    int angle;      /* degrees clockwise */
    int flipx, flipy;   /* mirrored left to right, top to bottom */
    int cx2, cy2;   /* the centre in half pixels from the top left edge
                       (pixel x's middle is 2x + 1), anywhere, also
                       outside the picture; FX_MIDDLE = the middle */
    int dx, dy;     /* then moved by whole pixels (right, down) */
    int skewx, skewy;   /* degrees: the top leans to the right, the right
                       side is lifted */
    int perspx, perspy; /* percent the right side (the left one when
                       negative) is shorter than the other, and the top
                       (the bottom) narrower; the larger side keeps its
                       size when the centre is inside the picture */
    int sharp;      /* each pixel is a copy of the nearest one: hard edges
                       and no new colours, for pixel art; 0: smooth */
};

void FxXformReset(struct FxXform *t);
/* TRUE when it changes the pixels (the centre or sharp alone does not). */
int FxXformChanges(const struct FxXform *t);
/* TRUE with a skew or a perspective, which a text layer cannot have as
   text. */
int FxXformWarps(const struct FxXform *t);

/* src and dst are w x h with `stride` pixels per row and must not
   overlap; the picture keeps its size. Flips and quarter turns at 100%
   move pixels exactly (on a picture that is not square, or whose width
   and height differ in being odd or even, rounding toward the top
   left); any other angle or size resamples once. A centre on a pixel
   edge or a pixel's middle keeps quarter turns exact too. Skew and
   perspective are part of that one resample. With sharp nothing is
   mixed: whole sizes (200%) make even blocks of each pixel. Pixels moved outside
   are lost; areas nothing reaches become transparent. */
void FxTransform(const uint32_t *src, uint32_t *dst, int w, int h, int stride, const struct FxXform *t);

/* Trim and Centre: the box (left, top, right, bottom, inclusive; left
   beyond right: empty) around what can be seen in a picture, made larger
   to hold it too when it has something already. Alpha up to FX_UNSEEN
   does not count: no eye finds it, but it would hold on to the edges of
   a soft shadow. */
#define FX_UNSEEN       3
void FxContent(const uint32_t *px, int w, int h, int stride, int box[4]);
/* The icon cut to that box: its left and top in the old one (negative:
   outside it) and its size, 16 x 16 at least; square: as wide as high. */
void FxTrim(const int box[4], int square, int rect[4]);
/* How far to move a box to the middle of w x h; what is half a pixel
   beside it stays. */
void FxCentre(const int box[4], int w, int h, int *dx, int *dy);

/* A layer's live effects for one image (normal or selected): drawn over
   the layer's own pixels, which they never change. Each effect has its
   own switch, so its values are kept while it is off. All zero (as a
   cleared layer has) means no effects. */
#define LFX_BRIGHT      1
#define LFX_GLOW        2
#define LFX_SHADOW      4
#define LFX_OUTLINE     8
#define LFX_OPACITY     16  /* p.fade and p.blend */
#define LFX_TINT        32
#define LFX_BEVEL       64
#define LFX_COLOURS     128 /* hue, saturation, contrast */
#define LFX_INNER       256
#define LFX_GLOSS       512
#define LFX_ALL         1023

struct LayerFx
{
    struct FxParams p;      /* the values; p.size is not used (always 100) */
    uint32_t on;            /* LFX_... */
};

/* TRUE when it draws anything: the layer's look is not its pixels. */
int LayerFxActive(const struct LayerFx *f);
/* Its blend mode, FX_BLEND_NORMAL when that is off. It is not in the
   layer's look: whoever puts the layers together uses it. */
int LayerFxBlend(const struct LayerFx *f);

/* Pixel s of a layer, about to go over pixel d of those below: s with
   its colour mixed with d's (both ARGB, straight alpha). As much as
   there is of d: over nothing s stays as it is. Its alpha stays. */
static inline uint32_t FxBlendPixel(uint32_t d, uint32_t s, int mode)
{
    uint32_t da = d >> 24, out = s & 0xFF000000;
    int k;

    if (mode == FX_BLEND_NORMAL || da == 0 || out == 0)
        return s;
    for (k = 0; k < 24; k += 8)
    {
        uint32_t b = (d >> k) & 0xFF, c = (s >> k) & 0xFF, m;

        if (mode == FX_BLEND_MULTIPLY)
            m = (b * c + 127) / 255;
        else if (mode == FX_BLEND_SCREEN)
            m = 255 - ((255 - b) * (255 - c) + 127) / 255;
        else if (b < 128)
            m = (2 * b * c + 127) / 255;
        else
            m = 255 - (2 * (255 - b) * (255 - c) + 127) / 255;
        out |= ((c * (255 - da) + m * da + 127) / 255) << k;
    }
    return out;
}
/* TRUE when it is not all zero, so a project file must keep it. */
int LayerFxStored(const struct LayerFx *f);
/* The values FxApply needs: the effects that are off left out, size
   100. */
void LayerFxParams(const struct LayerFx *f, struct FxParams *p);

/* A shared layer in one icon: file has its file's effects, own the ones
   the icon has of its own (on: those set here, also set to nothing).
   Merge gives what is drawn: each effect from own when it is on there,
   else from file. Fill makes f what the user sees: each effect not on
   in f gets the file's values (none when it is off there), so that
   switching it on changes nothing yet. Clean clears the values of the
   effects not on in f, as they are kept. */
void LayerFxMerge(struct LayerFx *out, const struct LayerFx *file, const struct LayerFx *own);
void LayerFxFill(struct LayerFx *f, const struct LayerFx *file);
void LayerFxClean(struct LayerFx *f);

/* How far its effects reach from a pixel, in pixels: what a change to
   the layer's pixels can change around it. */
int LayerFxReach(const struct LayerFx *f);

/* In project files: LFX_WORDS 32 bit big endian numbers (the switches,
   brightness, glow, shadow x, y, softness, colour, outline width,
   outline colour, fade, tint, tint colour, bevel, its strength, angle
   and direction, hue, saturation, contrast, the inner shadow's strength, x,
   y, softness and colour, the gloss's strength, size and curve, the blend mode; from the outline on since 2.0 beta 3). Unpack takes `n`
   words, as many as the file has: missing ones are 0 and extra ones are
   left out; values out of range are brought into it. */
#define LFX_WORDS       28
void LayerFxPack(const struct LayerFx *f, uint8_t *out);
void LayerFxUnpack(struct LayerFx *f, const uint8_t *in, int n);

/* Scales src (sw x sh, sstride pixels per row) to dst (dw x dh, dstride
   pixels per row): the average of the pixels each one covers when it
   gets smaller, bilinear when it gets larger in both directions. Alpha
   is respected (transparent pixels do not darken their neighbours). */
void FxScale(const uint32_t *src, int sw, int sh, int sstride, uint32_t *dst, int dw, int dh, int dstride);
/* The same with a copy of the nearest pixel, for pixel art. */
void FxScaleSharp(const uint32_t *src, int sw, int sh, int sstride, uint32_t *dst, int dw, int dh, int dstride);

#endif
