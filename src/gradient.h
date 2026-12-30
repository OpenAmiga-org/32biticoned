#ifndef GRADIENT_H
#define GRADIENT_H

/* The Gradient tool's pixels. Plain C++ with no Amiga calls, so it can
   be tested on any machine (gradtest.cpp). */

#include <stdint.h>

/* Gives the pixels of the rectangle x0, y0 - x1, y1 (inclusive) of src
   (ARGB) the gradient from c0 at sx, sy to c1 at ex, ey, in dst; both
   have `stride` pixels per row. Before the start it is all c0, after the
   end all c1. radial: around the start, else along the line.
   Each pixel keeps its own transparency: its alpha is multiplied by the
   gradient's, so the shape stays. When the rectangle is all transparent
   there is no shape, and the gradient fills it. alphaonly: only the
   alpha changes, by the same rule.
   Returns 0, with nothing done, when the start is the end. */
int GradientFill(const uint32_t *src, uint32_t *dst, int stride, int x0, int y0, int x1, int y1,
    int sx, int sy, int ex, int ey, uint32_t c0, uint32_t c1, int radial, int alphaonly);

#endif
