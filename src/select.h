#ifndef SELECT_H
#define SELECT_H

/* The selection: a rectangle, or any pixels in one. Plain C++ with no
   Amiga calls, so it can be tested on any machine (selecttest.cpp). */

struct SelArea
{
    int x0, y0, x1, y1;     /* inclusive; none when x0 > x1 */
    unsigned char *mask;    /* 1: selected, a row is x1 - x0 + 1 long;
                               NULL: all of the rectangle */
};

/* What the Select tool draws. */
enum {SEL_RECT, SEL_ELLIPSE, SEL_FREE, SEL_WAND, SEL_NUM};

/* What it does with what was selected before. */
enum {SELOP_NEW, SELOP_ADD, SELOP_TAKE};

static inline int SelHas(const struct SelArea *s, int x, int y)
{
    return x >= s->x0 && y >= s->y0 && x <= s->x1 && y <= s->y1 &&
        (s->mask == 0 || s->mask[(y - s->y0) * (s->x1 - s->x0 + 1) + x - s->x0]);
}

static inline void SelNone(struct SelArea *s) { s->x0 = s->y0 = 0; s->x1 = s->y1 = -1; s->mask = 0; }

/* Frees the mask: nothing is selected. */
void SelFree(struct SelArea *s);

/* All below make s anew (what is in it is not freed) and return 0, with
   nothing selected, when there is no memory. */
int SelCopy(struct SelArea *s, const struct SelArea *from);

/* Any two opposite corners. */
int SelRect(struct SelArea *s, int x0, int y0, int x1, int y1);

/* As large as fits between the corners. */
int SelEllipse(struct SelArea *s, int x0, int y0, int x1, int y1);

/* What the line through the n points goes around, with the line; it is
   closed from the last point to the first. Where it crosses itself every
   other part is outside. */
int SelPath(struct SelArea *s, const int *x, const int *y, int n);

/* The pixels that are not 0 in a mask of `stride` bytes per row, looked
   at in box (x0, y0, x1, y1, inclusive). */
int SelMask(struct SelArea *s, const unsigned char *mask, int stride, const int box[4]);

/* base with area added or taken away (SELOP_NEW: only area). */
int SelCombine(struct SelArea *s, const struct SelArea *base, const struct SelArea *area, int op);

#endif
