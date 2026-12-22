/* Text layers (text.h). */

#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include "text.h"

#ifdef __amigaos4__
#include <proto/exec.h>
#include <proto/diskfont.h>
#include <proto/utility.h>
#include <diskfont/diskfonttag.h>
#include <diskfont/diskfont.h>
#endif

void TextDefaults(struct TextParams *t)
{
    memset(t, 0, sizeof(*t));
    strcpy(t->font, "DejaVu Sans.font");
    t->size = 12;
    t->align = TEXT_CENTRE;
}

int TextSame(const struct TextParams *a, const struct TextParams *b)
{
    return strcmp(a->text, b->text) == 0 && strcmp(a->font, b->font) == 0 &&
        a->size == b->size && a->align == b->align && a->flags == b->flags &&
        a->color == b->color && a->angle == b->angle && a->x == b->x && a->y == b->y;
}

void TextClamp(struct TextParams *t)
{
    t->text[TEXT_MAXLEN - 1] = '\0';
    t->font[TEXT_FONTLEN - 1] = '\0';
    if (t->size < TEXT_MINSIZE)
        t->size = TEXT_MINSIZE;
    if (t->size > TEXT_MAXSIZE)
        t->size = TEXT_MAXSIZE;
    if (t->align < TEXT_LEFT || t->align > TEXT_RIGHT)
        t->align = TEXT_CENTRE;
    t->flags &= TEXT_BOLD | TEXT_ITALIC;
    t->color &= 0xFFFFFF;
    /* Any angle, kept to -179.9 .. 180 degrees. */
    t->angle %= 3600;
    if (t->angle > TEXT_MAXANGLE)
        t->angle -= 3600;
    if (t->angle <= -TEXT_MAXANGLE)
        t->angle += 3600;
    /* Far enough out to be gone from any icon, and no further. */
    if (t->x < -1024 * 64) t->x = -1024 * 64;
    if (t->x > 1024 * 64) t->x = 1024 * 64;
    if (t->y < -1024 * 64) t->y = -1024 * 64;
    if (t->y > 1024 * 64) t->y = 1024 * 64;
}

static void PutWord(uint8_t *p, uint32_t v)
{
    p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v;
}

static uint32_t GetWord(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

int TextPack(const struct TextParams *t, uint8_t *out)
{
    int n = 32, fl = (int)strnlen(t->font, TEXT_FONTLEN - 1), tl = (int)strnlen(t->text, TEXT_MAXLEN - 1);

    PutWord(out, (uint32_t)t->size);
    PutWord(out + 4, (uint32_t)t->align);
    PutWord(out + 8, t->flags);
    PutWord(out + 12, t->color);
    PutWord(out + 16, (uint32_t)t->angle);
    PutWord(out + 20, (uint32_t)t->x);
    PutWord(out + 24, (uint32_t)t->y);
    PutWord(out + 28, 0);
    memcpy(out + n, t->font, fl);
    n += fl;
    out[n++] = '\0';
    memcpy(out + n, t->text, tl);
    n += tl;
    out[n++] = '\0';
    return n;
}

int TextUnpack(struct TextParams *t, const uint8_t *in, int size)
{
    const uint8_t *f, *x, *end = in + size;

    if (size < 34)
        return 0;
    f = in + 32;
    if ((x = (const uint8_t *)memchr(f, '\0', end - f)) == NULL)
        return 0;
    x++;
    if (memchr(x, '\0', end - x) == NULL)
        return 0;
    memset(t, 0, sizeof(*t));
    t->size = (int32_t)GetWord(in);
    t->align = (int32_t)GetWord(in + 4);
    t->flags = GetWord(in + 8);
    t->color = GetWord(in + 12);
    t->angle = (int32_t)GetWord(in + 16);
    t->x = (int32_t)GetWord(in + 20);
    t->y = (int32_t)GetWord(in + 24);
    strncpy(t->font, (const char *)f, TEXT_FONTLEN - 1);
    strncpy(t->text, (const char *)x, TEXT_MAXLEN - 1);
    TextClamp(t);
    return 1;
}

void TextXform(struct TextParams *t, int size, int angle, int flipx, int flipy, double cx, double cy, int dx, int dy)
{
    double fx = t->x / 64.0 - cx, fy = t->y / 64.0 - cy, k = size / 100.0;
    double a = angle * M_PI / 180.0, ca = cos(a), sa = sin(a), rx, ry;

    if (flipx)
        fx = -fx;
    if (flipy)
        fy = -fy;
    if (flipx && flipy)
        t->angle += 1800;
    else if (flipx || flipy)
        t->angle = -t->angle;
    rx = fx * ca - fy * sa;
    ry = fx * sa + fy * ca;
    t->x = (int32_t)lround((cx + k * rx + dx) * 64.0);
    t->y = (int32_t)lround((cy + k * ry + dy) * 64.0);
    t->angle += angle * 10;
    t->size = (int)lround(t->size * k);
    TextClamp(t);
}

/* ---- the font ---------------------------------------------------------- */

static FT_Library ftlib;
static FT_Face ftface;
static char ftpath[1024];
static char ftfont[TEXT_FONTLEN];   /* the font ftface is for */

int TextFontFile(const char *font, char *path, int len)
{
#ifdef __amigaos4__
    struct OutlineFont *olf;
    const char *file;
    int ok = 0;

    if (font[0] == '\0' || (olf = IDiskfont->OpenOutlineFont(font, NULL, OFF_OPEN)) == NULL)
        return 0;
    file = (const char *)IUtility->GetTagData(OT_FontFile, 0, olf->olf_OTagList);
    if (file != NULL && file[0] != '\0' && (int)strlen(file) < len)
    {
        strcpy(path, file);
        ok = 1;
    }
    IDiskfont->CloseOutlineFont(olf, NULL);
    return ok;
#else
    if (font[0] == '\0' || (int)strlen(font) >= len)
        return 0;
    strcpy(path, font);
    return 1;
#endif
}

void TextName(const struct TextParams *t, char *buf, int len)
{
    const char *s = t->text;
    int n = 0;
    int space = 0;

    if (len < 1)
        return;
    while (*s != '\0' && n < len - 1)
    {
        unsigned char c = (unsigned char)*s++;

        if (c == '\n' || c == '\r' || c == '\t' || c == ' ')
        {
            space = n > 0;
            continue;
        }
        if (space)
        {
            if (n >= len - 2)
            {
                s--;    /* not taken: the "..." below */
                break;
            }
            buf[n++] = ' ';
            space = 0;
        }
        buf[n++] = (char)c;
    }
    buf[n] = '\0';
    /* Cut: "..." in the last three places. */
    while (*s == ' ' || *s == '\n' || *s == '\r' || *s == '\t')
        s++;
    if (*s != '\0' && len >= 8)
    {
        if (n > len - 4)
            n = len - 4;
        while (n > 0 && buf[n - 1] == ' ')
            n--;
        strcpy(buf + n, "...");
    }
    if (buf[0] == '\0' && len > 4)
        strcpy(buf, "Text");
}

void TextCleanup(void)
{
    if (ftface != NULL)
        FT_Done_Face(ftface);
    if (ftlib != NULL)
        FT_Done_FreeType(ftlib);
    ftface = NULL;
    ftlib = NULL;
    ftpath[0] = '\0';
    ftfont[0] = '\0';
}

/* The font's face, kept open for the next text of the same font. */
static FT_Face OpenFace(const char *font)
{
    char path[1024];

    /* The same font as last time: no need to ask diskfont again (that
       opens the font, for each preview and each undo step). */
    if (ftface != NULL && font[0] != '\0' && strcmp(font, ftfont) == 0)
        return ftface;
    if (!TextFontFile(font, path, sizeof(path)))
        return NULL;
    if (ftface != NULL && strcmp(path, ftpath) == 0)
    {
        if (strlen(font) < sizeof(ftfont))
            strcpy(ftfont, font);
        return ftface;
    }
    if (ftface != NULL)
        FT_Done_Face(ftface);
    ftface = NULL;
    ftpath[0] = '\0';
    ftfont[0] = '\0';
    if (ftlib == NULL && FT_Init_FreeType(&ftlib) != 0)
    {
        ftlib = NULL;
        return NULL;
    }
    if (FT_New_Face(ftlib, path, 0, &ftface) != 0)
    {
        ftface = NULL;
        return NULL;
    }
    if (!FT_IS_SCALABLE(ftface))
    {
        FT_Done_Face(ftface);
        ftface = NULL;
        return NULL;
    }
    FT_Select_Charmap(ftface, FT_ENCODING_UNICODE);
    strcpy(ftpath, path);
    if (strlen(font) < sizeof(ftfont))
        strcpy(ftfont, font);
    return ftface;
}

/* ---- drawing ------------------------------------------------------------ */

/* Loads a glyph's outline, made bolder when asked; its advance (26.6)
   to adv. FALSE: it has none. */
static int LoadGlyph(FT_Face face, FT_UInt gi, FT_Pos bold, FT_Pos *adv)
{
    if (FT_Load_Glyph(face, gi, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP) != 0)
        return 0;
    *adv = (face->glyph->linearHoriAdvance + 512) >> 10;
    if (face->glyph->format != FT_GLYPH_FORMAT_OUTLINE)
        return 0;
    if (bold > 0)
    {
        FT_Outline_Embolden(&face->glyph->outline, bold);
        *adv += bold;
    }
    return 1;
}

/* A line's width (26.6): from start to the end of the line. */
static FT_Pos LineWidth(FT_Face face, const unsigned char *s, int n, FT_Pos bold)
{
    FT_Pos w = 0, adv;
    FT_UInt prev = 0, gi;
    FT_Vector k;
    int i;

    for (i = 0; i < n; i++)
    {
        gi = FT_Get_Char_Index(face, s[i]);
        if (prev != 0 && gi != 0 && FT_HAS_KERNING(face) &&
            FT_Get_Kerning(face, prev, gi, FT_KERNING_UNFITTED, &k) == 0)
            w += k.x;
        adv = 0;
        LoadGlyph(face, gi, bold, &adv);
        w += adv;
        prev = gi;
    }
    return w;
}

int TextRender(const struct TextParams *t, uint32_t *argb, int w, int h, int stride)
{
    FT_Face face;
    FT_Pos bold, lh, asc, desc, bw = 0, bh, adv;
    FT_Matrix rot, shear;
    FT_Vector k;
    FT_UInt prev, gi;
    double a = t->angle * M_PI / 1800.0, ca = cos(a), sa = sin(a);
    double cx = t->x / 64.0, cy = t->y / 64.0;
    const unsigned char *s = (const unsigned char *)t->text, *line;
    unsigned char *cov;
    int nl = 1, i, x, y, n, li;

    for (y = 0; y < h; y++)
        memset(argb + (size_t)y * stride, 0, (size_t)w * 4);
    if ((face = OpenFace(t->font)) == NULL)
        return 1;
    if (FT_Set_Pixel_Sizes(face, 0, (FT_UInt)t->size) != 0)
        return 1;
    if ((cov = (unsigned char *)calloc((size_t)w * h, 1)) == NULL)
        return 2;
    bold = (t->flags & TEXT_BOLD) ? t->size * 64 / 24 : 0;
    lh = face->size->metrics.height;
    asc = face->size->metrics.ascender;
    desc = face->size->metrics.descender;     /* below the baseline: negative */
    /* The block: as wide as its widest line, its lines lh apart. */
    for (i = 0; s[i] != '\0'; i++)
        if (s[i] == '\n')
            nl++;
    for (line = s; ; line += n + 1)
    {
        FT_Pos lw;

        n = (int)(strchr((const char *)line, '\n') ? strchr((const char *)line, '\n') - (const char *)line : strlen((const char *)line));
        if ((lw = LineWidth(face, line, n, bold)) > bw)
            bw = lw;
        if (line[n] == '\0')
            break;
    }
    bh = (nl - 1) * lh + asc - desc;
    /* Clockwise on the screen, where y goes down; FreeType's y goes up. */
    rot.xx = (FT_Fixed)(ca * 65536.0);
    rot.xy = (FT_Fixed)(sa * 65536.0);
    rot.yx = (FT_Fixed)(-sa * 65536.0);
    rot.yy = (FT_Fixed)(ca * 65536.0);
    shear.xx = 0x10000;
    shear.xy = (FT_Fixed)(0.2 * 65536.0);
    shear.yx = 0;
    shear.yy = 0x10000;
    for (line = s, li = 0; ; line += n + 1, li++)
    {
        FT_Pos pen;

        n = (int)(strchr((const char *)line, '\n') ? strchr((const char *)line, '\n') - (const char *)line : strlen((const char *)line));
        pen = t->align == TEXT_LEFT ? 0 : t->align == TEXT_RIGHT ? bw - LineWidth(face, line, n, bold) :
            (bw - LineWidth(face, line, n, bold)) / 2;
        prev = 0;
        for (i = 0; i < n; i++)
        {
            FT_GlyphSlot g;
            double lx, ly, px, py;

            gi = FT_Get_Char_Index(face, line[i]);
            if (prev != 0 && gi != 0 && FT_HAS_KERNING(face) &&
                FT_Get_Kerning(face, prev, gi, FT_KERNING_UNFITTED, &k) == 0)
                pen += k.x;
            prev = gi;
            adv = 0;
            if (!LoadGlyph(face, gi, bold, &adv))
            {
                pen += adv;
                continue;
            }
            g = face->glyph;
            /* The glyph's origin in the block, from its centre; then on
               the picture, turned about the block's centre. */
            lx = pen / 64.0 - bw / 128.0;
            ly = (asc + li * lh) / 64.0 - bh / 128.0;
            px = cx + lx * ca - ly * sa;
            py = cy + lx * sa + ly * ca;
            pen += adv;
            if (t->flags & TEXT_ITALIC)
                FT_Outline_Transform(&g->outline, &shear);
            FT_Outline_Transform(&g->outline, &rot);
            FT_Outline_Translate(&g->outline, (FT_Pos)lround(px * 64.0), (FT_Pos)lround(-py * 64.0));
            if (FT_Render_Glyph(g, FT_RENDER_MODE_NORMAL) != 0 || g->bitmap.pixel_mode != FT_PIXEL_MODE_GRAY)
                continue;
            for (y = 0; y < (int)g->bitmap.rows; y++)
            {
                int iy = y - g->bitmap_top;
                const unsigned char *src = g->bitmap.buffer + y * g->bitmap.pitch;

                if (iy < 0 || iy >= h)
                    continue;
                for (x = 0; x < (int)g->bitmap.width; x++)
                {
                    int ix = g->bitmap_left + x;
                    unsigned c = src[x];
                    unsigned char *d;

                    if (c == 0 || ix < 0 || ix >= w)
                        continue;
                    /* Where glyphs overlap, both cover the pixel. */
                    d = cov + (size_t)iy * w + ix;
                    *d = (unsigned char)(*d + (c * (255 - *d) + 127) / 255);
                }
            }
        }
        if (line[n] == '\0')
            break;
    }
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            if (cov[(size_t)y * w + x] != 0)
                argb[(size_t)y * stride + x] = ((uint32_t)cov[(size_t)y * w + x] << 24) | (t->color & 0xFFFFFF);
    free(cov);
    return 0;
}
