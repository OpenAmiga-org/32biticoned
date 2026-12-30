#ifndef SHAPES_H
#define SHAPES_H

/* The rounded rectangles and the filled polygon as coverage (0 - 255) in
   a mask of `stride` bytes per row, w x h of it used. The larger value
   wins. Pixel centres are at whole numbers. Plain C++ with no Amiga
   calls, so it can be tested on any machine (shapetest.cpp).
   box gets the rectangle that was looked at (x0, y0, x1, y1, inclusive);
   0 is returned, with nothing drawn, when none of it is in the mask. */

/* A filled rectangle from x0, y0 to x1, y1 (inclusive, any two opposite
   corners) with corners of `radius` pixels, at most half the shorter
   side. aa: smooth corners. */
int RoundedFill(unsigned char *mask, int stride, int w, int h, int x0, int y0, int x1, int y1,
    int radius, int aa, int box[4]);

/* Its outline, `size` pixels wide and centred on the edge pixels as the
   Rectangle tool's; one pixel wide without aa it is the edge of the
   filled one. */
int RoundedLine(unsigned char *mask, int stride, int w, int h, int x0, int y0, int x1, int y1,
    int radius, int size, int aa, int box[4]);

/* The pixels whose centres are inside the polygon of n corners; where it
   crosses itself every other part is outside. Its edge is not smooth:
   the caller draws a line over it. */
int PolygonFill(unsigned char *mask, int stride, int w, int h, const int *x, const int *y, int n, int box[4]);

#endif
