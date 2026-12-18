#ifndef EFFECTS_H
#define EFFECTS_H

/* Image effects: size, brightness, glow and shadow, applied in that order to an
   ARGB picture (0xAARRGGBB, one uint32 per pixel). Plain C++ with no
   Amiga calls, so it can be tested on any machine. */

#include <stdint.h>

#define FX_BRIGHT_MIN   -255
#define FX_BRIGHT_MAX   255
#define FX_GLOW_MAX     20
#define FX_SIZE_MIN     50
#define FX_SIZE_MAX     150
#define FX_SHADOW_MAX   16
#define FX_SOFT_MAX     40  /* tenths: 0.0 to 4.0 */

struct FxParams
{
    int brightness; /* added to every colour channel, 0 = unchanged */
    int glow;       /* glow width in pixels, 0 = no glow */
    int size;       /* percent, 100 = unchanged */
    int shadowx, shadowy;   /* shadow offset in pixels */
    int shadowsoft;         /* shadow softness in tenths, 0 = sharp */
    uint32_t shadowcolor;   /* 0x00RRGGBB */
    /* No shadow when the offset and the softness are all 0. */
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

/* Scales src (sw x sh, sstride pixels per row) to dst (dw x dh, dstride
   pixels per row): the average of the pixels each one covers when it
   gets smaller, bilinear when it gets larger in both directions. Alpha
   is respected (transparent pixels do not darken their neighbours). */
void FxScale(const uint32_t *src, int sw, int sh, int sstride, uint32_t *dst, int dw, int dh, int dstride);

#endif
