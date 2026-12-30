
#ifndef PROJECT_H
#define PROJECT_H

#include <string.h>
#include <workbench/icon.h>
#include <workbench/workbench.h>
#include <graphics/gfx.h>
#include <proto/graphics.h>
#include <intuition/classusr.h>
#include <datatypes/pictureclass.h>
#include "effects.h"
#include "text.h"

/* A bitmap that holds icon data: always 32-bit ARGB, whatever the
   screen's depth, so nothing is lost on a 16-bit screen. Only bitmaps
   that are just for display may follow the screen. */
static inline struct BitMap *AllocARGB(uint32 width, uint32 height)
{
    return IGraphics->AllocBitMapTags(width, height, 32,
        BMATags_PixelFormat, PIXF_A8R8G8B8,
        BMATags_Clear, TRUE,
        TAG_DONE);
}

#define SUCCESS 0
#define FAILURE -1
/* The largest picture iconed opens: 64 million pixels, and the 16-bit
   row length and offsets of the blits. */
#define PICTURE_FITS(w, h) ((w) <= 16383 && (h) <= 32767 && (uint64)(w) * (h) <= 0x10000000 / 4)
#define TOOLARGE -2     /* LoadPicture: more than maxpixels (size in GetWidth/GetHeight) */
/* A palette picture's own transparency: none, one colour (GIF, IFF), or
   an alpha channel from the datatype (PNG). */
#define TRANSP_NONE     0
#define TRANSP_COLOUR   1
#define TRANSP_ALPHA    2
#define MASKBIT(m, i)   (((m)[(i) >> 3] >> ((i) & 7)) & 1)

#define MAXLAYERS 16
#define LAYERNAMELEN 32
/* Shared layers: .iced files with one layer in the project's drawer
   SHARED_DIR or a drawer in it; an icon's layer names one by its path
   there, without .iced (Badges/Round). */
#define SHARED_DIR ".shared"        /* an unusual name: no clash with a drawer of the user's */
#define SHARED_LABEL "Shared"       /* how the explorer shows it */
#define SHAREDNAMELEN 256

/* The icon's Workbench data, as Edit icon data shows it. */
#define MAXTOOLTYPES 256
#define TOOLTYPELEN 1024
struct IconInfo
{
        int type;                       /* WBDISK ... WBKICK */
        int32 stack;
        BOOL fixed;                     /* a position of its own on Workbench */
        int32 x, y;
        BOOL frameless;
        char deftool[TOOLTYPELEN];
        int numtt;
        char tt[MAXTOOLTYPES][TOOLTYPELEN];
        /* The drawer window (disks, drawers, the trashcan). */
        int32 left, top, width, height;
        uint16 viewmode;                /* DDVM_... */
        uint32 show;                    /* DDFLAGS_SHOW... */
        BOOL cut;                       /* tool types left out or cut short */
};

/* A layer: its two images (normal, selected) and, while it is not the
   current layer, its undo. The current layer's images are the project's
   own bitmaps (GetBitMap) and its undo is in CGUI, so the paint code
   works on it as on a single image. Layer 0 is the bottom one. */
struct IffIn;
struct IcedHeader;

struct IconLayer
{
        char name[LAYERNAMELEN];
        BOOL hidden;                            /* left out of the picture */
        struct BitMap *bm[2], *alphabm[2];      /* not the current layer */
        struct BitMap *undobm[2];               /* not the current layer */
        struct List undo[2];
        struct Node *currentop[2];
        /* Live effects per image, and the layer with them (256 x 256
           ARGB), made when they are first drawn; NULL when it has none. */
        struct LayerFx fx[2];
        uint32 *fxbuf[2];
        BOOL fxdirty[2];                        /* fxbuf must be made again */
        uint32 fxw[2], fxh[2];                  /* the icon size fxbuf was made at */
        BOOL fxrset[2];                         /* fxr: a part of fxbuf to make again */
        int fxr[2][4];                          /* x0, y0, x1, y1 */
        /* A shared layer: its file's path in the shared drawer ("": a
           layer of the icon's own). Its pixels and effects are the
           file's, read when the icon is opened; missing: the file is
           not there (or not one layer), and nothing is drawn. */
        char shared[SHAREDNAMELEN];
        BOOL missing;
        struct DateStamp shareddate;            /* the file's, when read */
        /* Where it is in this icon: pixels from the centred place (the
           arrow buttons move it), and the file's size when read. */
        int32 sharedx, sharedy;
        uint32 sharedw, sharedh;
        /* Its effects: the file's (filefx), and this icon's own ones
           (ownval: the effects on in it, each instead of the file's, at
           0 for none); fx is the two together, as drawn. */
        struct LayerFx filefx[2], ownval[2];
        /* A text layer: its text per image (NULL: pixels). Its pixels are
           the text drawn (RenderText), kept in its images as any layer's
           are, so they are there also without the font. */
        struct TextParams *text[2];
};

void ClearBitMap(struct BitMap *bm);

/* A Transform window change (FxTransform's, on a w x h icon) on a text. */
static inline void TextXformFx(struct TextParams *o, const struct FxXform *t, int w, int h)
{
    int c2x = t->cx2 == FX_MIDDLE ? w : t->cx2, c2y = t->cy2 == FX_MIDDLE ? h : t->cy2;

    TextXform(o, t->size, t->angle, t->flipx, t->flipy, c2x / 2.0, c2y / 2.0, t->dx, t->dy);
}

/* src over dst, both ARGB with straight (not premultiplied) alpha. */
static inline uint32 OverPixel(uint32 d, uint32 s)
{
        uint32 sa = s >> 24, da = d >> 24, oa, out, k;

        if (sa == 0)
                return d;
        if (sa == 255 || da == 0)
                return s;
        oa = sa * 255 + da * (255 - sa);        /* alpha, times 255 */
        out = ((oa + 127) / 255) << 24;
        for (k = 0; k < 24; k += 8)
                out |= ((((s >> k) & 0xFF) * sa * 255 + ((d >> k) & 0xFF) * da * (255 - sa) + oa / 2) / oa) << k;
        return out;
}

class CProject
{
private:
        char m_name[1024];
        struct DiskObject *m_dobj;
        struct BitMap *m_bm[2], *m_alphabm[2];
        uint32 m_width, m_height;
        struct IconLayer *m_layer[MAXLAYERS];
        int m_numlayers, m_curlayer, m_layerseq;
        BOOL m_fxdefer;
        struct BitMap *m_viewbm[2];             /* all layers together */
        uint32 *m_viewbuf, *m_tmpbuf;           /* 256 x 256 ARGB each */
        char m_projname[1024];                   /* project file, "" if none */
        struct BitMap *m_imgbm;                 /* a picture (image tab), any size */
        /* A palette picture: its colour per pixel and its palette, so the
           transparent colours can be chosen again. */
        uint8 *m_imgidx;                        /* NULL: no palette */
        uint32 m_pal[256];                      /* 0x00RRGGBB */
        int m_numcolors;
        uint8 m_tmask[32];                      /* the transparent colours, a bit each */
        int m_owntransp;                        /* TRANSP_... */
        /* Edit icon data: the DiskObject points at these instead of its
           own strings while they are set; FreeIcon puts its own back. */
        BOOL m_ownset;
        STRPTR m_origtool, *m_origtt;
        struct DrawerData *m_origdd;
        char *m_owntool, **m_owntt;
        struct DrawerData *m_owndd;
        void FreeOwnData();
        int LoadIcon();
        BOOL Buffers();
        void ReadPalette(Object *dto, struct BitMapHeader *bmh, uint32 *argb, uint32 alpha);
public:
        CProject()
        {
                m_name[0] = '\0';
                m_dobj = NULL;
                m_bm[0] = m_bm[1] = NULL;
                m_alphabm[0] = m_alphabm[1] = NULL;
                m_numlayers = m_curlayer = 0;
                m_layerseq = 0;
                m_fxdefer = FALSE;
                m_viewbm[0] = m_viewbm[1] = NULL;
                m_viewbuf = m_tmpbuf = NULL;
                m_projname[0] = '\0';
                m_imgbm = NULL;
                m_imgidx = NULL;
                m_numcolors = 0;
                memset(m_tmask, 0, sizeof(m_tmask));
                m_owntransp = TRANSP_NONE;
                m_width = m_height = 0;
                m_ownset = FALSE;
                m_origtool = NULL;
                m_origtt = NULL;
                m_origdd = NULL;
                m_owntool = NULL;
                m_owntt = NULL;
                m_owndd = NULL;
        }
        /* An image tab: a picture, read-only, at its own size. Its icon
           bitmaps exist (256 x 256, empty) so that code meant for icons
           finds them, but only m_imgbm is shown. */
        int LoadPicture(const char *name, uint32 maxpixels);
        BOOL IsImage() { return m_imgbm != NULL; }
        struct BitMap *GetPicture() { return m_imgbm; }
        /* Palette pictures. */
        BOOL HasPalette() { return m_imgidx != NULL; }
        int GetNumColors() { return m_numcolors; }
        uint32 GetPaletteColor(int i) { return m_pal[i & 255]; }
        const uint8 *GetIndexes() { return m_imgidx; }
        /* The picture's own transparency (TRANSP_...), until one is chosen. */
        int OwnTransparency() { return m_owntransp; }
        void GetTransparent(uint8 *mask) { memcpy(mask, m_tmask, 32); }
        /* Makes the colours in mask (a bit each) transparent and all the
           others opaque. */
        BOOL SetTransparent(const uint8 *mask);
        int LoadDefaultIcon(int type);
        /* The icon's Workbench data (type, tool types, ...). */
        BOOL GetIconInfo(struct IconInfo *ii);
        BOOL SetIconInfo(const struct IconInfo *ii);
        int LoadDiskIcon(char *name);
        int LoadBitMappedIcon();
        int LoadPaletteMappedIcon();
        int SaveIcon(char *name);
        /* Writes the icon as it was read (LoadDiskIcon), with the icon
           data set since, to name.info: its images are not touched. */
        BOOL PutInfo(const char *name);
        /* An image of the icon from ARGB (w x h, at most 256 x 256); the
           icon gets that size. */
        BOOL SetImageARGB(const uint32 *argb, int w, int h, int state);
        void FreeIcon();
        void SetName(const char *name)
        {
                strncpy(m_name, name, sizeof(m_name) - 1);
                m_name[sizeof(m_name) - 1] = '\0';
        }
        char *GetName()
        {
                return m_name;
        }
        uint32 GetWidth()
        {
            return m_width;
        }
        uint32 GetHeight()
        {
            return m_height;
        }
        void SetWidth(uint32 width)
        {
            m_width = width;
        }
        void SetHeight(uint32 height)
        {
            m_height = height;
        }
        struct BitMap *GetBitMap(int state)
        {
            return m_bm[state];
        }
        struct BitMap *GetAlphaBitMap(int state)
        {
            return m_alphabm[state];
        }
        void MoveLeft(int state);
        void MoveRight(int state);
        void MoveUp(int state);
        void MoveDown(int state);

        /* Layers (layers in project.cpp). */
        BOOL InitLayers();
        int GetNumLayers() { return m_numlayers; }
        int GetCurLayer() { return m_curlayer; }
        struct IconLayer *GetLayer(int i) { return m_layer[i]; }
        struct IconLayer *NewLayer();
        void FreeLayer(struct IconLayer *l);
        BOOL InsertLayer(int at, struct IconLayer *l);
        struct IconLayer *RemoveLayer(int i);
        void SetCurLayer(int i);
        void SwapLayers(int a, int b);
        struct BitMap *LayerBitMap(int i, int state);
        /* Live effects: set marks that layer's look to be worked out
           again; FxDirty does so for layer i (-1: all) after its pixels
           changed. */
        const struct LayerFx *GetLayerFx(int i, int state) { return &m_layer[i]->fx[state]; }
        /* A shared layer's: its own ones here (ownval). */
        void SetLayerFx(int i, int state, const struct LayerFx *f);
        /* A shared layer has effects of its own in this icon. */
        BOOL HasOwnFx(int i) { return IsShared(i) && (m_layer[i]->ownval[0].on | m_layer[i]->ownval[1].on) != 0; }
        /* Layer i has effects on either image. */
        BOOL LayerHasFx(int i);
        /* Layer i's image as it looks with its effects (stride 256);
           FALSE when it has none or there is no memory. */
        BOOL LayerFxPixels(int i, int state, uint32 *out);
        void FxDirty(int i);
        /* Only what pixels x0, y0 - x1, y1 of layer i's image can change. */
        void FxDirtyRect(int i, int state, int x0, int y0, int x1, int y1);
        /* While set, out of date parts are not worked out (the last look
           is drawn): for strokes that come faster than the effects. */
        void SetFxDefer(BOOL defer) { m_fxdefer = defer; }
        static void FreeFx(struct IconLayer *l);
        uint32 *FxLook(int i, int state);
        void Compose(int state, int lo, int hi, int x0, int y0, int x1, int y1, uint32 *out);
        struct BitMap *GetViewBitMap(int state, int x0, int y0, int x1, int y1);
        struct BitMap *GetViewBitMap(int state)
        {
            if (m_imgbm != NULL)
                return m_imgbm;
            return GetViewBitMap(state, 0, 0, m_width - 1, m_height - 1);
        }
        int SaveProject(char *name);
        /* shareddir: the project's shared drawer, where shared layers
           are read from (NULL: none, they are missing). */
        int LoadProject(char *name, const char *shareddir = NULL);
        /* Shared layers. */
        BOOL IsShared(int i) { return m_layer[i]->shared[0] != '\0'; }
        /* Text layers: text in this image, or in either. */
        BOOL IsText(int i, int state) { return m_layer[i]->text[state] != NULL; }
        BOOL IsTextLayer(int i) { return m_layer[i]->text[0] != NULL || m_layer[i]->text[1] != NULL; }
        /* Sets (copies; NULL: pixels again) a layer's text in an image,
           without drawing it; FALSE: out of memory (left as it was). */
        BOOL SetLayerText(int i, int state, const struct TextParams *t);
        /* Draws a layer's text into its image: 0, or TextRender's error
           (the image is then left as it was). */
        int RenderText(int i, int state);
        /* Every text layer moved by whole pixels, in both images (its
           pixels are moved by the caller). */
        void MoveTexts(int32 dx, int32 dy);
        void RenderTexts();
        void NameText(int i);
        BOOL HasShared();
        /* The first shared layer whose file is missing, or -1. */
        int FirstMissing();
        /* Reads shared layers from their files again: all, or those named
           only (NULL: all). TRUE when one was read. */
        BOOL ReloadShared(const char *shareddir, const char *only = NULL);
        /* The box around what is seen in either image, effects included, for
           FxTrim and FxCentre; FALSE: nothing is, or out of memory. */
        BOOL ContentBox(int box[4]);
        /* The icon's size changed from ow x oh (already set) and its own
           pixels moved by dx, dy: the shared layers keep their place on
           the picture (call ReloadShared after). */
        void KeepSharedPlaces(int32 ow, int32 oh, int32 dx, int32 dy);
        /* A new layer that is the shared layer name (not in the list yet). */
        struct IconLayer *NewSharedLayer(const char *name);
        /* Shared layer i becomes a layer of the icon's own: its file's
           pixels (or text) as they are now, with the effects it has here.
           FALSE: its file could not be read (it is then missing). Its
           undo is the caller's to start again. */
        BOOL MakeLocal(int i, const char *shareddir);
        /* The newest date of the shared layers' files; FALSE: none. */
        BOOL SharedDate(struct DateStamp *ds);
        /* The number of layers in an .iced file, -1 when it is not one;
           shared: it has shared layers. */
        static int IcedLayers(const char *path, BOOL *shared = NULL);
        /* Calls f for each layer of an .iced file, the bottom one first
           (a shared one with its file's name); FALSE, and none, when the
           file cannot be read. */
        static BOOL ListLayers(const char *path, void (*f)(void *data, const char *name, BOOL shared), void *data);
        /* In an .iced file, the shared layers named oldname: renamed to
           newname (NULL: only counted). Returns how many, -1 on error.
           An oldname ending in / is a drawer in the shared drawer: the
           layers in it, and newname (ending in / too) takes its place. */
        /* check: only whether the rename could be made (the file
           writable, every new name fitting); nothing is written. */
        static int SharedRefs(const char *path, const char *oldname, const char *newname, BOOL check = FALSE);
        /* Whether the shared layer name is oldname (as SharedRefs takes
           it; NULL: any); out (SHAREDNAMELEN), when given: its new name
           with newname. FALSE also when the new name does not fit. */
        static BOOL SharedMatch(const char *name, const char *oldname, const char *newname, char *out);
        /* A shared layer's name is a path in the shared drawer
           (Badges/Round), never one that leads out of it. */
        static BOOL GoodSharedName(const char *name);
    private:
        int ReadProject(char *name);
        int ReadIced(char *name);
        int ReadOldProject(char *name);
        BOOL ReadIcedLayer(struct IffIn *in, const struct IcedHeader *hd);
        BOOL ReadShared(int i, const char *shareddir, BOOL keeptext = FALSE);
        void SharedFx(int i);
    public:
        char *GetProjName() { return m_projname; }
        void SetProjName(const char *name)
        {
                strncpy(m_projname, name, sizeof(m_projname) - 1);
                m_projname[sizeof(m_projname) - 1] = '\0';
        }
};

#endif

