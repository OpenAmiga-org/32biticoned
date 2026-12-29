#ifndef FLOOD_H
#define FLOOD_H

/* The Fill tool's area. Plain C++ with no Amiga calls, so it can be
   tested on any machine (floodtest.cpp). */

#include <stdint.h>

/* Marks (255 in mask) the pixels connected to x, y, left, right, up and
   down, that have its colour or one like it, inside the rectangle x0, y0
   - x1, y1 (inclusive). src (ARGB) and mask have `stride` pixels per
   row; mask must be 0 in the rectangle.
   tolerance: 0 (the same colour only) to 100 (any colour), always
   against the colour at x, y. All fully transparent pixels are the same
   colour. alphaonly: the alpha alone is compared.
   box gets the marked pixels' rectangle: x0, y0, x1, y1. Returns how
   many were marked: 0 when x, y is outside the rectangle, -1 when out of
   memory (nothing is marked then). */
int FloodMask(const uint32_t *src, unsigned char *mask, int stride, int x0, int y0, int x1, int y1,
    int x, int y, int tolerance, int alphaonly, int box[4]);

#endif
