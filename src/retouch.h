#ifndef RETOUCH_H
#define RETOUCH_H

#include <stdint.h>
#include "select.h"

/* The Retouch tool: changes what is on the layer. Pixels are ARGB (not
   premultiplied), `stride` per row, w x h of them used. Plain C++ with no
   Amiga calls, so it can be tested on any machine (retouchtest.cpp).
   Blur, Sharpen, Lighten and Darken: RetouchFull gives the image with the
   whole effect everywhere, RetouchMix takes as much of it as the pen
   covers, so one stroke never does it twice in a place. Smudge moves the
   colours along (SmudgeStart, SmudgeMove). alpha: the alpha channel is
   edited; it changes and the colours stay. */

enum {RET_SMUDGE, RET_BLUR, RET_SHARPEN, RET_LIGHTEN, RET_DARKEN, RET_NUM};

/* size: the pen's; a larger one blurs more. Not for Smudge. Returns 0
   when there is no memory. */
int RetouchFull(const uint32_t *src, uint32_t *dst, int stride, int w, int h, int type, int size, int alpha);

/* The pixel with coverage (0 - 255) of the whole effect. */
uint32_t RetouchMix(uint32_t pixel, uint32_t full, int coverage, int alpha);

/* What the pen carries: SMUDGE_MAX x SMUDGE_MAX pixels, premultiplied. */
#define SMUDGE_MAX 34
struct Smudge
{
    float px[SMUDGE_MAX * SMUDGE_MAX][4];   /* a, r, g, b */
};

/* The pen is put down at x, y. */
void SmudgeStart(struct Smudge *s, const uint32_t *image, int stride, int w, int h, int size, int x, int y);

/* What a mirrored pen carries when it was at the same place as the other:
   the same, flipped left to right (or up to down). */
void SmudgeFlip(struct Smudge *to, const struct Smudge *from, int size, int leftright);

/* A pen on the line itself carries the same on both of its halves. */
void SmudgeEven(struct Smudge *s, int size, int leftright);

/* It moves from x0, y0 to x1, y1 in the image. strength 1 - 100: how far
   it drags the colours. box gets the part looked at, inclusive; 0 when
   none of it is in the image. sel: only what is selected changes (NULL:
   all). */
int SmudgeMove(struct Smudge *s, uint32_t *image, int stride, int w, int h, int size, int strength,
    int x0, int y0, int x1, int y1, int alpha, int box[4], const struct SelArea *sel = 0);

#endif
