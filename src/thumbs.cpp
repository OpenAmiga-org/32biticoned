/* The explorer's images: each icon entry shows its icon, its visible part
   scaled down to the font's height. They are kept by source file and
   date, so building the tree again loads only icons that changed. */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <intuition/imageclass.h>
#include <graphics/blitattr.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include "gui.h"
#include "project.h"
#include "effects.h"
#include "workspace.h"
#include "symbols.h"

/* ---- The image class: ARGB pixels drawn with their alpha ---------------- */

#define THUMBA_ARGB (TAG_USER + 0x7E2001)   /* I: const uint32 *, IA_Width x IA_Height, copied */

struct ThumbData
{
    uint32 *argb;           /* NULL: draws nothing (a spacer) */
};

static Class *thumbclass;

static uint32 ThumbDispatch(Class *cl, Object *o, Msg msg)
{
    struct ThumbData *td;
    struct Image *im;

    switch (msg->MethodID)
    {
    case OM_NEW:
        if ((o = (Object *)IIntuition->IDoSuperMethodA(cl, o, msg)) != NULL)
        {
            const uint32 *src = (const uint32 *)IUtility->GetTagData(THUMBA_ARGB, 0, ((struct opSet *)msg)->ops_AttrList);

            td = (struct ThumbData *)INST_DATA(cl, o);
            im = (struct Image *)o;
            td->argb = NULL;
            if (src != NULL && im->Width > 0 && im->Height > 0 &&
                (td->argb = (uint32 *)malloc(im->Width * im->Height * 4)) != NULL)
                memcpy(td->argb, src, im->Width * im->Height * 4);
        }
        return (uint32)o;
    case OM_DISPOSE:
        td = (struct ThumbData *)INST_DATA(cl, o);
        free(td->argb);
        td->argb = NULL;
        break;
    case IM_DRAW:
    case IM_DRAWFRAME:
        {
            struct impDraw *d = (struct impDraw *)msg;

            td = (struct ThumbData *)INST_DATA(cl, o);
            im = (struct Image *)o;
            /* Not on a palette screen: no alpha there. */
            if (td->argb != NULL && d->imp_RPort != NULL && d->imp_RPort->BitMap != NULL &&
                IGraphics->GetBitMapAttr(d->imp_RPort->BitMap, BMA_DEPTH) > 8)
                IGraphics->BltBitMapTags(
                    BLITA_Source, td->argb,
                    BLITA_SrcType, BLITT_ARGB32,
                    BLITA_SrcBytesPerRow, im->Width * 4,
                    BLITA_Dest, d->imp_RPort,
                    BLITA_DestType, BLITT_RASTPORT,
                    BLITA_DestX, d->imp_Offset.X + im->LeftEdge,
                    BLITA_DestY, d->imp_Offset.Y + im->TopEdge,
                    BLITA_Width, im->Width,
                    BLITA_Height, im->Height,
                    BLITA_UseSrcAlpha, TRUE,
                TAG_DONE);
        }
        return 0;
    }
    return IIntuition->IDoSuperMethodA(cl, o, msg);
}

static Object *NewThumb(const uint32 *argb, int w, int h)
{
    if (thumbclass == NULL)
    {
        if ((thumbclass = IIntuition->MakeClass(NULL, "imageclass", NULL, sizeof(struct ThumbData), 0)) == NULL)
            return NULL;
        thumbclass->cl_Dispatcher.h_Entry = (HOOKFUNC)ThumbDispatch;
    }
    return (Object *)IIntuition->NewObject(thumbclass, NULL,
        IA_Width, w,
        IA_Height, h,
        THUMBA_ARGB, argb,
    TAG_DONE);
}

/* ---- The images of the icons ----------------------------------------------- */

struct Thumb
{
    struct Thumb *next;
    char path[1024];            /* the source file; "" for the spacer */
    struct DateStamp date;
    int64 fsize;
    int size;
    uint32 gen;                 /* the tree it was last used in */
    Object *img;                /* NULL: could not be read */
    BOOL retired;               /* replaced; disposed once the tree lets go */
    BOOL shared;                /* the icon has shared layers */
    uint32 sharedsig;           /* the shared drawer as it was then */
};

static struct Thumb *thumbs;
static uint32 thumbgen;

/* What the files in the shared drawer and its drawers are (names, dates,
   sizes) as one number, so that an icon's image is made again when one
   of its shared layers changes, comes or goes. */
static void SigAdd(uint32 *h, const void *data, size_t n)
{
    const uint8 *b = (const uint8 *)data;

    while (n-- > 0)
        *h = (*h ^ *b++) * 16777619;
}

static void SharedSigDir(const char *dir, uint32 *h, int depth)
{
    APTR ctx;
    struct ExamineData *ed;
    char sub[1024];

    if (depth > 8 || (ctx = IDOS->ObtainDirContextTags(EX_StringNameInput, dir,
            EX_DataFields, EXF_NAME | EXF_TYPE | EXF_DATE | EXF_SIZE, TAG_DONE)) == NULL)
        return;
    while ((ed = IDOS->ExamineDir(ctx)) != NULL)
    {
        if (EXD_IS_LINK(ed))
            continue;
        SigAdd(h, ed->Name, strlen(ed->Name) + 1);
        if (EXD_IS_DIRECTORY(ed))
        {
            snprintf(sub, sizeof(sub), "%s", dir);
            if (IDOS->AddPart(sub, ed->Name, sizeof(sub)))
                SharedSigDir(sub, h, depth + 1);
        }
        else if (EXD_IS_FILE(ed))
        {
            SigAdd(h, &ed->Date, sizeof(ed->Date));
            SigAdd(h, &ed->FileSize, sizeof(ed->FileSize));
        }
    }
    IDOS->ReleaseDirContext(ctx);
}

/* Worked out once per tree (and again after a save). Each save also
   counts in: a save in the same second keeps the file's date, and
   often its size. */
static uint32 sharedsig, sharedsiggen = (uint32)-1, sharedsaves;

static uint32 SharedSig(const char *dir)
{
    if (sharedsiggen != thumbgen)
    {
        sharedsig = 2166136261U;
        SigAdd(&sharedsig, &sharedsaves, sizeof(sharedsaves));
        if (dir != NULL)
            SharedSigDir(dir, &sharedsig, 0);
        sharedsiggen = thumbgen;
    }
    return sharedsig;
}

/* A file in the shared drawer was written: work it out again. */
void ThumbsSharedChanged()
{
    sharedsiggen = (uint32)-1;
    sharedsaves++;
}

/* The source's pixels, w x h ARGB (malloc'd); NULL if it cannot be read.
   shareddir: where an .iced file's shared layers are read from;
   *shared: it has some. */
static uint32 *IconPixels(const char *path, BOOL iced, const char *shareddir, int *w, int *h, BOOL *shared)
{
    char s[1024];
    CProject *p = new CProject;
    uint32 *argb = NULL;
    BOOL ok;

    snprintf(s, sizeof(s), "%s", path);
    *shared = FALSE;
    if (iced)
    {
        ok = p->LoadProject(s, shareddir) == SUCCESS;
        *shared = ok && p->HasShared();
    }
    else
    {
        s[strlen(s) - 5] = '\0';            /* without .info */
        ok = p->LoadDiskIcon(s) == SUCCESS;
    }
    if (!ok)
    {
        delete p;
        return NULL;
    }
    *w = p->GetWidth();
    *h = p->GetHeight();
    if (*w > 0 && *h > 0 && *w <= 256 && *h <= 256 && (argb = (uint32 *)malloc(*w * *h * 4)) != NULL)
        IGraphics->BltBitMapTags(
            BLITA_Source, p->GetViewBitMap(0),
            BLITA_SrcType, BLITT_BITMAP,
            BLITA_Dest, argb,
            BLITA_DestType, BLITT_ARGB32,
            BLITA_DestBytesPerRow, *w * 4,
            BLITA_Width, *w,
            BLITA_Height, *h,
        TAG_DONE);
    if (iced)
        FreeLayersUndo(p);
    p->FreeIcon();
    delete p;
    return argb;
}

/* The icon's visible part (alpha not 0) scaled to fit size x size, in
   the middle; transparent around it. */
static Object *MakeThumb(const char *path, BOOL iced, const char *shareddir, int size, BOOL *shared)
{
    uint32 *argb, *out;
    int w, h, x, y, x0, y0, x1, y1, cw, ch, tw, th;
    Object *img;

    if ((argb = IconPixels(path, iced, shareddir, &w, &h, shared)) == NULL)
        return NULL;
    x0 = w; y0 = h; x1 = y1 = -1;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            if ((argb[y * w + x] >> 24) != 0)
            {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    if (x1 < 0)
    {
        x0 = y0 = 0;            /* all transparent: the whole of it */
        x1 = w - 1;
        y1 = h - 1;
    }
    cw = x1 - x0 + 1;
    ch = y1 - y0 + 1;
    /* As large as fits, never larger than the icon itself. */
    if (cw <= size && ch <= size)
    {
        tw = cw;
        th = ch;
    }
    else if (cw >= ch)
    {
        tw = size;
        th = (ch * size + cw / 2) / cw;
    }
    else
    {
        th = size;
        tw = (cw * size + ch / 2) / ch;
    }
    if (tw < 1) tw = 1;
    if (th < 1) th = 1;
    if ((out = (uint32 *)calloc(size * size, 4)) == NULL)
    {
        free(argb);
        return NULL;
    }
    FxScale((const uint32_t *)argb + y0 * w + x0, cw, ch, w,
        (uint32_t *)out + ((size - th) / 2) * size + (size - tw) / 2, tw, th, size);
    img = NewThumb(out, size, size);
    free(out);
    free(argb);
    return img;
}

/* A symbol (a drawer, a picture's type) at size: from the 16 pixel
   image up to 16, else from the 32 pixel one, scaled down to fit. */
static Object *MakeSymbol(int sym, int size)
{
    const uint32 *src = symbols[sym][size > 16 ? 1 : 0];
    int s = size > 16 ? 32 : 16, d = size < s ? size : s;
    uint32 *out;
    Object *img;

    if ((out = (uint32 *)calloc(size * size, 4)) == NULL)
        return NULL;
    FxScale((const uint32_t *)src, s, s, s,
        (uint32_t *)out + ((size - d) / 2) * size + (size - d) / 2, d, d, size);
    img = NewThumb(out, size, size);
    free(out);
    return img;
}

/* A picture's symbol, by its name's ending. */
static int PictureSymbol(const char *name)
{
    static const struct {const char *suffix; int sym;} types[] =
    {
        {".png", SYM_PNG}, {".iff", SYM_IFF}, {".ilbm", SYM_IFF}, {".lbm", SYM_IFF},
        {".jpg", SYM_JPG}, {".jpeg", SYM_JPG}, {".gif", SYM_GIF}, {".bmp", SYM_BMP},
        {".tif", SYM_TIF}, {".tiff", SYM_TIF}, {".webp", SYM_WEBP}, {".tga", SYM_TGA}
    };

    for (unsigned i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        if (HasSuffix(name, types[i].suffix))
            return types[i].sym;
    return SYM_PICTURE;
}

/* The size of the images: the height of the screen's font. */
int CGUI :: ThumbSize()
{
    struct DrawInfo *dri;
    int size = 0;

    if (m_s != NULL && (dri = IIntuition->GetScreenDrawInfo(m_s)) != NULL)
    {
        if (dri->dri_Font != NULL)
            size = dri->dri_Font->tf_YSize;
        IIntuition->FreeScreenDrawInfo(m_s, dri);
    }
    return size < 1 ? 1 : size > 64 ? 64 : size;
}

/* The image of an explorer entry: an icon's own, or an empty one of the
   same size for the others, so that the names line up. NULL: none.
   fresh: the source was just written (a save in the same second keeps
   its date). */
Object *CGUI :: EntryThumb(const struct ExpEntry *e, BOOL fresh)
{
    char path[1024] = "";
    struct DateStamp date = {0, 0, 0};
    int64 fsize = 0;
    struct ExamineData *ed;
    struct Thumb *t, *old = NULL;
    int size = ThumbSize();
    BOOL iced = FALSE;
    int sym = -1;
    char shared[1024];
    BOOL haveshared = SharedDir(shared, sizeof(shared));

    /* A drawer or a picture: its symbol, kept as "\1" and its number. */
    if (e->kind != EXP_ICON)
    {
        /* The shared drawer and the drawers in it: the shared symbol. */
        sym = e->kind == EXP_DRAWER ? (strncasecmp(e->rel, SHARED_DIR, strlen(SHARED_DIR)) == 0 &&
            (e->rel[strlen(SHARED_DIR)] == '\0' || e->rel[strlen(SHARED_DIR)] == '/') ? SYM_SHARED : SYM_DRAWER) :
            PictureSymbol(e->rel);
        snprintf(path, sizeof(path), "\1%d", sym);
    }
    else
    {
        iced = e->hasiced && ProjPath(e->rel, LAYERS_SUFFIX, path, sizeof(path));
        if (!iced && (!e->hasinfo || !ProjPath(e->rel, ".info", path, sizeof(path))))
            path[0] = '\0';
        if (path[0] != '\0')
        {
            if ((ed = IDOS->ExamineObjectTags(EX_StringNameInput, path, TAG_DONE)) == NULL)
                path[0] = '\0';
            else
            {
                date = ed->Date;
                fsize = ed->FileSize;
                IDOS->FreeDosObject(DOS_EXAMINEDATA, ed);
            }
        }
    }
    for (t = thumbs; t != NULL; t = t->next)
        if (!t->retired && strcmp(t->path, path) == 0)
        {
            if (!(fresh && path[0] != '\0' && sym < 0) && t->size == size && t->fsize == fsize &&
                IDOS->CompareDates(&t->date, &date) == 0 &&
                (!t->shared || t->sharedsig == SharedSig(haveshared ? shared : NULL)))
            {
                t->gen = thumbgen;
                return t->img;
            }
            old = t;
            break;
        }
    if (old != NULL)
        old->retired = TRUE;    /* a node of the tree may still show it */
    if ((t = (struct Thumb *)malloc(sizeof(*t))) == NULL)
        return NULL;
    snprintf(t->path, sizeof(t->path), "%s", path);
    t->date = date;
    t->fsize = fsize;
    t->size = size;
    t->gen = thumbgen;
    t->retired = FALSE;
    t->shared = FALSE;
    t->img = sym >= 0 ? MakeSymbol(sym, size) :
        path[0] != '\0' ? MakeThumb(path, iced, haveshared ? shared : NULL, size, &t->shared) : NULL;
    t->sharedsig = t->shared ? SharedSig(haveshared ? shared : NULL) : 0;
    if (t->img == NULL)
        t->img = NewThumb(NULL, size, size);   /* unreadable: a space */
    t->next = thumbs;
    thumbs = t;
    return t->img;
}

/* After the tree was cleared. all: every image (no project); else those
   replaced, and those the cleared tree did not use (renamed, moved,
   deleted icons). The tree that is built next starts a new generation. */
void FreeThumbs(BOOL all)
{
    struct Thumb **tp = &thumbs, *t;

    while ((t = *tp) != NULL)
    {
        if (all || t->retired || t->gen != thumbgen)
        {
            *tp = t->next;
            if (t->img != NULL)
                IIntuition->DisposeObject(t->img);
            free(t);
        }
        else
            tp = &t->next;
    }
    /* Those kept and not used by the next tree go at the next sweep. */
    thumbgen++;
    if (all && thumbclass != NULL)
    {
        IIntuition->FreeClass(thumbclass);
        thumbclass = NULL;
    }
}
