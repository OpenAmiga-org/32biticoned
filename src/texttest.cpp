/* Tests of text.cpp on the host (FreeType, DejaVu Sans):
     g++ texttest.cpp text.cpp $(pkg-config --cflags --libs freetype2) -o texttest && ./texttest */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "text.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); fails++; } } while (0)
#define W 96
static uint32_t a[W * W], b[W * W];
static const char *FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";

static void Box(const uint32_t *p, int *x0, int *y0, int *x1, int *y1)
{
    *x0 = *y0 = W; *x1 = *y1 = -1;
    for (int y = 0; y < W; y++)
        for (int x = 0; x < W; x++)
            if (p[y * W + x] >> 24)
            {
                if (x < *x0) *x0 = x;
                if (x > *x1) *x1 = x;
                if (y < *y0) *y0 = y;
                if (y > *y1) *y1 = y;
            }
}

static void Save(const char *name, const uint32_t *p)
{
    FILE *f = fopen(name, "wb");
    fprintf(f, "P5 %d %d 255\n", W, W);
    for (int i = 0; i < W * W; i++) fputc(255 - (p[i] >> 24), f);
    fclose(f);
}

int main(int argc, char **argv)
{
    struct TextParams t, u;
    uint8_t buf[TEXT_PACKMAX];
    int n, x0, y0, x1, y1, i, diff;
    const char *dir = argc > 1 ? argv[1] : ".";
    char path[1024];

    /* Round trip, and a short or unterminated chunk. */
    TextDefaults(&t);
    strcpy(t.text, "Ab\nCentre");
    strcpy(t.font, FONT);
    t.size = 20; t.align = TEXT_LEFT; t.flags = TEXT_BOLD; t.color = 0x123456;
    t.angle = -455; t.x = 48 * 64 + 13; t.y = 40 * 64;
    n = TextPack(&t, buf);
    CHECK(TextUnpack(&u, buf, n) && TextSame(&t, &u));
    CHECK(!TextUnpack(&u, buf, 33));
    CHECK(!TextUnpack(&u, buf, n - 1));
    /* Clamping. */
    u = t; u.size = 9999; u.align = 7; u.flags = 0xFF; u.color = 0xFF123456; u.angle = 3600 + 1900;
    TextClamp(&u);
    CHECK(u.size == TEXT_MAXSIZE && u.align == TEXT_CENTRE && u.flags == 3 && u.color == 0x123456 && u.angle == -1700);

    /* Plain text, centred on the block's centre, in its colour. */
    TextDefaults(&t);
    strcpy(t.font, FONT);
    strcpy(t.text, "Hello");
    t.size = 20; t.color = 0xFF0000; t.x = 48 * 64; t.y = 48 * 64;
    CHECK(TextRender(&t, a, W, W, W) == 0);
    Box(a, &x0, &y0, &x1, &y1);
    printf("box %d,%d - %d,%d\n", x0, y0, x1, y1);
    CHECK(x1 > x0 && abs((x0 + x1) - 96) <= 3);
    CHECK((a[(y0 + y1) / 2 * W + x0 + 1] & 0xFFFFFF) == 0xFF0000 || (a[(y0 + y1) / 2 * W + x0 + 1] >> 24) == 0);
    for (i = 0, n = 0; i < W * W; i++) n += (a[i] >> 24) > 0 && (a[i] >> 24) < 255;
    CHECK(n > 20);          /* smooth edges: partly covered pixels */
    snprintf(path, sizeof(path), "%s/t_plain.pgm", dir); Save(path, a);

    /* A whole pixel to the right: the same picture, one pixel on. */
    u = t; u.x += 64;
    TextRender(&u, b, W, W, W);
    for (diff = 0, y0 = 0; y0 < W; y0++)
        for (x0 = 1; x0 < W; x0++)
            diff += b[y0 * W + x0] != a[y0 * W + x0 - 1];
    CHECK(diff == 0);
    /* Half a pixel: different coverage (sub-pixel placing), the same ink. */
    u = t; u.x += 32;
    TextRender(&u, b, W, W, W);
    {
        long sa = 0, sb = 0;
        for (diff = 0, i = 0; i < W * W; i++) { diff += a[i] != b[i]; sa += a[i] >> 24; sb += b[i] >> 24; }
        printf("half pixel: %d pixels differ, ink %ld %ld\n", diff, sa, sb);
        CHECK(diff > 20 && labs(sa - sb) * 50 < sa);
    }

    /* Turned 90 degrees clockwise: the box turns too. */
    {
        int ax0, ay0, ax1, ay1;
        Box(a, &ax0, &ay0, &ax1, &ay1);
        u = t; u.angle = 900;
        TextRender(&u, b, W, W, W);
        Box(b, &x0, &y0, &x1, &y1);
        printf("90: box %d,%d - %d,%d (was %d x %d)\n", x0, y0, x1, y1, ax1 - ax0, ay1 - ay0);
        CHECK(abs((x1 - x0) - (ay1 - ay0)) <= 2 && abs((y1 - y0) - (ax1 - ax0)) <= 2);
        CHECK(abs((y0 + y1) - 96) <= 3);
        /* Clockwise: the start of "Hello" (H) at the top. */
        long top = 0, bot = 0;
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++)
            (y < (y0 + y1) / 2 ? top : bot) += (b[y * W + x] >> 24);
        printf("ink top %ld bottom %ld\n", top, bot);
        snprintf(path, sizeof(path), "%s/t_90.pgm", dir); Save(path, b);
    }
    u = t; u.angle = 300; strcpy(u.text, "Two\nlines"); u.flags = TEXT_ITALIC;
    TextRender(&u, b, W, W, W);
    snprintf(path, sizeof(path), "%s/t_30.pgm", dir); Save(path, b);

    /* Bold: more ink. */
    {
        long sa = 0, sb = 0;
        u = t; u.flags = TEXT_BOLD;
        TextRender(&u, b, W, W, W);
        for (i = 0; i < W * W; i++) { sa += a[i] >> 24; sb += b[i] >> 24; }
        CHECK(sb > sa * 6 / 5);
    }
    /* Alignment: left lines start at the block's left edge; right at its right. */
    {
        int lx0, rx1;
        u = t; strcpy(u.text, "Wide line\ni");
        u.align = TEXT_LEFT; TextRender(&u, a, W, W, W);
        u.align = TEXT_RIGHT; TextRender(&u, b, W, W, W);
        /* the bottom line's ink */
        int lb = W, rb = -1;
        for (int y = 52; y < W; y++) for (int x = 0; x < W; x++) {
            if ((a[y * W + x] >> 24) && x < lb) lb = x;
            if ((b[y * W + x] >> 24) && x > rb) rb = x; }
        Box(a, &lx0, &y0, &x1, &y1); Box(b, &x0, &y0, &rx1, &y1);
        printf("left: block %d, i %d; right: block %d, i %d\n", lx0, lb, rx1, rb);
        CHECK(lb - lx0 <= 2 && rx1 - rb <= 2);
    }
    /* Transform: a quarter turn clockwise about (48, 48) takes a text
       right of it to below it, turned too; 200% doubles the size and
       the distance; a flip mirrors the place, not the letters. */
    u = t; u.x = 60 * 64; u.y = 48 * 64; u.angle = 100;
    TextXform(&u, 100, 90, 0, 0, 48.0, 48.0, 0, 0);
    CHECK(u.x == 48 * 64 && u.y == 60 * 64 && u.angle == 1000);
    u = t; u.x = 60 * 64; u.y = 48 * 64;
    TextXform(&u, 200, 0, 0, 0, 48.0, 48.0, 3, -2);
    CHECK(u.x == 75 * 64 && u.y == 46 * 64 && u.size == 40);
    u = t; u.x = 60 * 64; u.y = 50 * 64; u.angle = 300;
    TextXform(&u, 100, 0, 1, 0, 48.0, 48.0, 0, 0);
    CHECK(u.x == 36 * 64 && u.y == 50 * 64 && u.angle == -300);
    u = t; u.x = 60 * 64; u.y = 50 * 64; u.angle = 300;
    TextXform(&u, 100, 0, 1, 1, 48.0, 48.0, 0, 0);
    CHECK(u.x == 36 * 64 && u.y == 46 * 64 && u.angle == -1500);
    /* A font that isn't there: 1, the picture clear. */
    u = t; strcpy(u.font, "/nonexistent.ttf");
    a[5] = 0xFFFFFFFF;
    CHECK(TextRender(&u, a, W, W, W) == 1 && a[5] == 0);
    /* Far outside: nothing, and no crash. */
    u = t; u.x = -900 * 64; u.size = TEXT_MAXSIZE;
    CHECK(TextRender(&u, a, W, W, W) == 0);
    for (i = 0, n = 0; i < W * W; i++) n += a[i] != 0;
    CHECK(n == 0);
    TextCleanup();
    /* Layer names from the text. */
    {
        struct TextParams n;
        char nm[32];

        TextDefaults(&n);
        strcpy(n.text, "OS4\nAmiga");
        TextName(&n, nm, sizeof(nm));
        CHECK(strcmp(nm, "OS4 Amiga") == 0);
        strcpy(n.text, "  a \n\n  b  ");
        TextName(&n, nm, sizeof(nm));
        CHECK(strcmp(nm, "a b") == 0);
        n.text[0] = '\0';
        TextName(&n, nm, sizeof(nm));
        CHECK(strcmp(nm, "Text") == 0);
        strcpy(n.text, "abcdefghijklmnopqrstuvwxyz0123456789");
        TextName(&n, nm, sizeof(nm));
        CHECK(strlen(nm) == 31 && strcmp(nm + 28, "...") == 0 && strncmp(nm, "abcdefghijklmnopqrstuvwxy", 25) == 0);
        strcpy(n.text, "abcdefghijklmnopqrstuvwxyz01234");
        TextName(&n, nm, sizeof(nm));
        CHECK(strcmp(nm, "abcdefghijklmnopqrstuvwxyz01234") == 0);
        strcpy(n.text, "abcdefghijklmnopqrstuvwxyz01234   ");
        TextName(&n, nm, sizeof(nm));
        CHECK(strcmp(nm, "abcdefghijklmnopqrstuvwxyz01234") == 0);
        strcpy(n.text, "abcdefghijklmnopqrstuvwxyz0123 x");
        TextName(&n, nm, sizeof(nm));
        CHECK(strcmp(nm, "abcdefghijklmnopqrstuvwxyz01...") == 0);
        strcpy(n.text, "abcdefghijklmnopqrstuvwxyz0 12345");
        TextName(&n, nm, sizeof(nm));
        CHECK(strcmp(nm, "abcdefghijklmnopqrstuvwxyz0...") == 0);
        printf("names: '%s'\n", nm);
    }
    printf(fails ? "FAILED (%d)\n" : "ok (0 failures)\n", fails);
    return fails != 0;
}
