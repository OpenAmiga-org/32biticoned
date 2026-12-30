#ifndef PENS_H
#define PENS_H

#include <stdint.h>

/* What the drawing tools paint with: a line or a dot of a pen as coverage
   (0 - 255) in a mask of `stride` bytes per row, w x h of it used. The
   larger value wins, so a stroke does not darken itself. Pixel centres
   are at whole numbers; pens of an even size are centred between pixels.
   Plain C++ with no Amiga calls, so it can be tested on any machine
   (pentest.cpp).
   box gets the rectangle that was looked at (x0, y0, x1, y1, inclusive);
   0 is returned, with nothing drawn, when none of it is in the mask. */

enum {PEN_PEN, PEN_SOFT, PEN_AIR, PEN_MARKER, PEN_CALLIGRAPHY, PEN_DITHER, PEN_NUM};
/* Not in the list: the Retouch tool's. As the Airbrush, but its middle has
   the full strength in even sizes too. */
#define PEN_RETOUCH PEN_NUM

struct Pen
{
    int type;       /* PEN_... */
    int size;       /* pixels */
    int aa;         /* smooth edges: Pen and Calligraphy pen */
    int value;      /* Soft pen: softness, 0 - 100; Airbrush, Marker:
                       strength, 1 - 100; Calligraphy pen: the tip's
                       angle in degrees, 0 lying, 90 standing */
    int mirx, miry; /* Dither pen with Symmetry: the lines' sums (mirror.h)
                       + 1, so its pattern is mirrored too; 0: none */
};

/* A line from ax, ay to bx, by; a dot when they are the same. The
   Airbrush's is even, at its strength (see AirDab). */
int PenSegment(unsigned char *mask, int stride, int w, int h, const struct Pen *pen,
    double ax, double ay, double bx, double by, int box[4]);

/* The outline of a rectangle with rounded corners, along the same line as
   RoundedLine's (shapes.h). */
int PenRounded(unsigned char *mask, int stride, int w, int h, const struct Pen *pen,
    int x0, int y0, int x1, int y1, int radius, int box[4]);

/* The Marker's ink (ARGB) over a pixel, where the pen covers it by
   coverage (0 - 255): see-through as real ink, so it colours and darkens
   what is there and never makes it brighter; on a clear pixel it is the
   colour itself. */
uint32_t InkOver(uint32_t under, uint32_t ink, int coverage);

/* The Airbrush by hand builds up: a puff at x, y takes away `amount`
   (0 - 1) of what is still missing. air (stride x h) keeps it finer than
   the mask, or many weak puffs would add up to nothing. */
int AirDab(uint16_t *air, unsigned char *mask, int stride, int w, int h, int size, double amount,
    double x, double y, int box[4]);

/* How far apart the puffs of a moving Airbrush are, and the amount of
   each, so that passing once gives the strength in the middle. */
double AirStep(int size);
double AirAmount(int size, int strength);

/* The amount for holding it still for `time` seconds. */
double AirHold(int strength, double time);

#endif
