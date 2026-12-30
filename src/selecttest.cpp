/* Tests of select.cpp; runs on any machine: make selecttest && ./selecttest */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "select.h"
#include "shapes.h"

#define S 64
static int bad;

static void Check(int ok, const char *what, int p, int q)
{
    if (!ok)
    {
        printf("FAIL %s (%d, %d)\n", what, p, q);
        bad++;
    }
}

static int Count(const struct SelArea *s)
{
    int x, y, n = 0;

    for (y = s->y0; y <= s->y1; y++)
        for (x = s->x0; x <= s->x1; x++)
            n += SelHas(s, x, y) != 0;
    return n;
}

/* The box is no larger than needed, and a full one has no mask. */
static void Tight(const struct SelArea *s, const char *what, int q)
{
    int x, y, l = 0, r = 0, t = 0, b = 0;

    if (s->x0 > s->x1)
    {
        Check(s->mask == NULL, what, q, -1);
        return;
    }
    for (y = s->y0; y <= s->y1; y++) { l |= SelHas(s, s->x0, y); r |= SelHas(s, s->x1, y); }
    for (x = s->x0; x <= s->x1; x++) { t |= SelHas(s, x, s->y0); b |= SelHas(s, x, s->y1); }
    Check(l && r && t && b, what, q, 0);
    Check((s->mask == NULL) == (Count(s) == (s->x1 - s->x0 + 1) * (s->y1 - s->y0 + 1)), what, q, 1);
}

static void Random(struct SelArea *s)
{
    int x[12], y[12], n = 3 + rand() % 10, i;

    for (i = 0; i < n; i++) { x[i] = rand() % S; y[i] = rand() % S; }
    switch (rand() % 3)
    {
    case 0:  SelRect(s, x[0], y[0], x[1], y[1]); break;
    case 1:  SelEllipse(s, x[0], y[0], x[1], y[1]); break;
    default: SelPath(s, x, y, n);
    }
}

int main()
{
    struct SelArea a, b, c, d;
    static unsigned char m[S * S];
    int i, k, x, y, box[4];

    SelRect(&a, 9, 20, 3, 5);
    Check(a.x0 == 3 && a.y0 == 5 && a.x1 == 9 && a.y1 == 20 && a.mask == NULL && Count(&a) == 7 * 16, "rectangle", 0, 0);
    Check(!SelHas(&a, 2, 5) && !SelHas(&a, 10, 5) && !SelHas(&a, 3, 21) && SelHas(&a, 9, 20), "its edges", 0, 0);
    /* Ellipses: the same both ways round, and about pi / 4 of the box. */
    for (i = 1; i <= 40; i++)
        for (k = 1; k <= 40; k++)
        {
            SelEllipse(&a, 5, 6, 5 + i - 1, 6 + k - 1);
            Tight(&a, "ellipse box", i * 100 + k);
            for (y = 0; y < k; y++)
                for (x = 0; x < i; x++)
                    Check(!SelHas(&a, 5 + x, 6 + y) == !SelHas(&a, 5 + i - 1 - x, 6 + y) &&
                        !SelHas(&a, 5 + x, 6 + y) == !SelHas(&a, 5 + x, 6 + k - 1 - y), "ellipse even", i, k);
            if (i > 12 && k > 12)
                Check(abs(Count(&a) * 1000 / (i * k) - 785) < 40, "ellipse area", i, k);
            SelFree(&a);
        }
    /* A line around: as the filled polygon with its edge. */
    for (i = 0; i < 3000; i++)
    {
        int px[40], py[40], n = 1 + rand() % 40;

        for (k = 0; k < n; k++) { px[k] = rand() % S; py[k] = rand() % S; }
        SelPath(&a, px, py, n);
        Tight(&a, "path box", i);
        memset(m, 0, sizeof(m));
        PolygonFill(m, S, S, S, px, py, n, box);
        for (y = 0; y < S; y++)
            for (x = 0; x < S; x++)
                if (m[y * S + x])
                    Check(SelHas(&a, x, y), "path inside", i, y * S + x);
        for (k = 0; k < n; k++)
            Check(SelHas(&a, px[k], py[k]), "path points", i, k);
        SelFree(&a);
    }
    {
        /* A square and its middle; the line does not come twice. */
        int px[4] = {10, 20, 20, 10}, py[4] = {10, 10, 20, 20};

        SelPath(&a, px, py, 4);
        Check(a.mask == NULL && Count(&a) == 121, "square path", Count(&a), 0);
    }
    /* Add and take: pixel by pixel. */
    for (i = 0; i < 4000; i++)
    {
        int op = rand() % 3;

        Random(&a);
        Random(&b);
        if (i % 50 == 0) SelFree(&a);
        if (i % 70 == 0) SelFree(&b);
        Check(SelCombine(&c, &a, &b, op), "memory", i, op);
        Tight(&c, "combined box", i);
        for (y = 0; y < S; y++)
            for (x = 0; x < S; x++)
            {
                int p = SelHas(&a, x, y) != 0, q = SelHas(&b, x, y) != 0;

                Check((SelHas(&c, x, y) != 0) == (op == SELOP_NEW ? q : op == SELOP_ADD ? p || q : p && !q), "combine", i, op);
                m[y * S + x] = SelHas(&c, x, y) ? 255 : 0;
            }
        /* And from a mask and as a copy: the same again. */
        box[0] = box[1] = 0;
        box[2] = box[3] = S - 1;
        SelMask(&d, m, S, box);
        Check(d.x0 == c.x0 && d.y0 == c.y0 && d.x1 == c.x1 && d.y1 == c.y1 && Count(&d) == Count(&c), "from a mask", i, op);
        SelFree(&d);
        SelCopy(&d, &c);
        Check((d.mask == NULL) == (c.mask == NULL) && Count(&d) == Count(&c), "copy", i, op);
        SelFree(&a); SelFree(&b); SelFree(&c); SelFree(&d);
    }
    printf("%s (%d failures)\n", bad ? "FAILED" : "ok", bad);
    return bad != 0;
}
