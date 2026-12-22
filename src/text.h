/* Text layers: their settings, and drawing the text with FreeType from
   the font's outlines, at any angle and at fractional positions, in 256
   levels of grey (no hinting, so the shapes are the font's own). */

#ifndef TEXT_H
#define TEXT_H

#include <stdint.h>

#define TEXT_MAXLEN 4096        /* bytes of text, Latin-1, lines split by \n */
#define TEXT_FONTLEN 256
#define TEXT_MINSIZE 4
#define TEXT_MAXSIZE 256
#define TEXT_MAXANGLE 1800      /* tenths of a degree, either way */

enum {TEXT_LEFT, TEXT_CENTRE, TEXT_RIGHT};
#define TEXT_BOLD 1
#define TEXT_ITALIC 2

struct TextParams
{
    char text[TEXT_MAXLEN];
    char font[TEXT_FONTLEN];    /* as the font requester names it: "DejaVu Sans.font" */
    int size;                   /* the font's height in pixels */
    int align;                  /* TEXT_LEFT, ... (of the lines in the block) */
    uint32_t flags;             /* TEXT_BOLD, TEXT_ITALIC: made bolder, slanted */
    uint32_t color;             /* 0xRRGGBB */
    int32_t angle;              /* tenths of a degree, clockwise */
    int32_t x, y;               /* the centre of the text block, 1/64 pixels */
};

void TextDefaults(struct TextParams *t);
int TextSame(const struct TextParams *a, const struct TextParams *b);
/* Keeps the numbers in range (after reading them from a file). */
void TextClamp(struct TextParams *t);

/* The TEXT chunk: 8 big endian words (size, align, flags, colour,
   angle, x, y, 0), the font name and the text, each ending in a NUL.
   TextPack returns the size (at most TEXT_PACKMAX); TextUnpack FALSE
   when it is not one. */
#define TEXT_PACKMAX (32 + TEXT_FONTLEN + TEXT_MAXLEN)
int TextPack(const struct TextParams *t, uint8_t *out);
int TextUnpack(struct TextParams *t, const uint8_t *in, int size);

/* The Transform window's change on a text, which stays text: its
   centre goes where a point there goes (flips about cx, cy, then turned
   angle degrees clockwise and sized size percent about it, then moved
   dx, dy pixels); the angle adds up and the size scales. A flip keeps
   the letters readable: the text turns the other way instead of being
   mirrored (both flips: half a turn). */
void TextXform(struct TextParams *t, int size, int angle, int flipx, int flipy, double cx, double cy, int dx, int dy);

/* Draws the text into argb (w x h, stride pixels a row), which it
   clears first: the text's colour, its alpha the coverage. 0: done;
   1: the font could not be opened (argb is left clear); 2: out of
   memory. */
int TextRender(const struct TextParams *t, uint32_t *argb, int w, int h, int stride);

/* The font file of a font name, for FreeType: on AmigaOS the .otag's
   OT_FontFile; elsewhere (the tests) the name itself. FALSE: none. */
int TextFontFile(const char *font, char *path, int len);
/* Lets go of the opened font (at the end). */
void TextCleanup(void);

/* A layer name from t's text: its lines joined by spaces, cut to len - 1
   characters (with "..." when cut); "Text" for no text. */
void TextName(const struct TextParams *t, char *buf, int len);

#endif
