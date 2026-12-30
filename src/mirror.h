#ifndef MIRROR_H
#define MIRROR_H

#include <stdint.h>

/* Symmetry: what is painted on one side of a line is painted on the other
   too. A line is given as the sum of any pixel's place and its mirrored
   one's: pixel x is mirrored to sum - x, so width - 1 is the middle, an
   even sum a line through the middle of a pixel, and -1 no line. Plain
   C++ with no Amiga calls, so it can be tested on any machine
   (mirrortest.cpp). */

/* Mirrors what the mask (coverage 0 - 255, `stride` bytes per row, w x h
   of it used) has in box (x0, y0, x1, y1, inclusive); where both sides
   have something the larger value wins. out gets the boxes that hold it
   all now, box's own first, apart from each other; returns how many
   (0 when box is not in the mask). */
int MirrorMask(unsigned char *mask, int stride, int w, int h, int sumx, int sumy, const int box[4], int out[4][4]);

/* Where a square pen of size pixels at `at` is on the other side: one of
   an even size is not centred on its pixel (Smudge). */
int MirrorPen(int sum, int at, int size);

/* The line's sum for a place in half pixels from the image's edge (the
   middle of a 64 pixel wide image is 64), kept on the image. */
int MirrorAt(int half, int size);

#endif
