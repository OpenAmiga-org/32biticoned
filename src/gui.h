
#ifndef GUI_H
#define GUI_H

#include <intuition/intuition.h>
#include <intuition/classes.h>
#include <libraries/gadtools.h>
#include <proto/exec.h>

#include "config.h"
#include "pens.h"
#include "retouch.h"
#include "select.h"
#include "project.h"

#define SUCCESS 0
#define FAILURE -1
#define CLOSE_APP -1
#define MYMSG_REDRAW 1
#define MYMSG_REDRAW_PREVIEW 2
#define MYMSG_ZOOM 3
#define MYMSG_TEXT 4     /* the Text tool clicked: value = x | y << 16 (pixels) */
#define TEXTMSG_SHIFT 0x8000    /* in MYMSG_TEXT's x: with Shift */
/* TextTool's modes: a click (a text there is edited, else a new one),
   always a new one (Shift+click; x < 0: in the middle of the icon), the
   current layer's text. */
enum { TEXTTOOL_CLICK, TEXTTOOL_NEW, TEXTTOOL_EDIT };
#define COLORS 32
#define POLYPOINTS 20

/* Gadgets outside m_gad[]. Small IDs: an ID above 0x7FFF can come back
   sign-extended in an IDCMPUPDATE message. */
#define GADID_HORIZPROP  100
#define GADID_VERTPROP   101
#define GADID_PREVIEW0   102   /* preview of the normal image */
#define GADID_TABS       103
#define GADID_PREVIEW1   104   /* preview of the selected image */
#define GADID_STATERADIO 105
#define GADID_PENSIZE    106
#define GADID_ANTIALIAS  107
#define GADID_PENTYPE    125   /* what the tools paint with (PEN_..., pens.h) */
#define GADID_PENVALUE   127   /* its softness, strength or angle */
#define GADID_TOLERANCE  122   /* the Fill tool's */
#define GADID_GRADSHAPE  123   /* the Gradient tool's */
#define GADID_GRADEND    124
#define GADID_CORNER     126   /* the rectangle tools' */
#define GADID_PENPAGE    108
#define GADID_LAYERADD   109   /* the Layers panel */
#define GADID_LAYERREM   110
#define GADID_LAYERMERGE 111
#define GADID_LAYERNAME  112
#define GADID_LAYERUP    113
#define GADID_LAYERDOWN  114
#define GADID_LAYERLIST  115
#define GADID_EXPLORER   116   /* the project explorer */
#define GADID_BRUSHPAGE  117   /* the brush buttons in the toolbar */
/* 118 was the Layers panel's Add shared button (now in Add's menu). */
#define GADID_CROPSEL    119   /* the Select tool's panel: Crop to selection */
#define GADID_ICONFROMSEL 120  /* ... New icon from selection */
#define GADID_SELCLEAR   121   /* ... Clear selection (the outline only) */

#define GADID_SELTYPE    128   /* ... what it draws (SEL_..., select.h) */
#define GADID_WANDTOL    129   /* ... the Magic wand's tolerance */

#define LAYERS_SUFFIX ".iced"            /* an icon with its layers */
#define OLDLAYERS_SUFFIX ".iconproject"  /* the same, as saved by 2.0 beta 1 */
#define PROJECT_SUFFIX ".icedp"          /* a project file */

/* Whether name ends with suffix (any case). */
static inline BOOL HasSuffix(const char *name, const char *suffix)
{
    size_t n = strlen(name), s = strlen(suffix);

    return n >= s && strcasecmp(name + n - s, suffix) == 0;
}

#define PENSIZE_MAX 32

/* The pages with the drawing tools' settings: one for each pen, and one
   for the filled shapes, which have none; all again with the corner
   radius, for the rectangles. They come after the other tools' pages. */
#define PENPAGE_FIRST 4
#define PENPAGES (2 * (PEN_NUM + 1))
#define RETPAGE PENPAGES    /* and after them the Retouch tool's */
#define WANDPAGE (PENPAGE_FIRST + PENPAGES + 1)     /* the Select tool's with the Magic wand */
struct PenGads
{
    struct Gadget *type, *size, *value, *corner, *aa;   /* NULL: not on this page */
};
#define CORNER_MAX 32    /* the rectangle tools' corner radius */

/* Images of buttons and tabs: loaded once into our own bitmaps. */
#define MAXIMAGES 128

/* Icons that can be open at the same time, one tab each. */
#define MAXDOCS 32

/* A pen of the screen iconed is on (a DrawInfo pen: TEXTPEN, ...), for
   what iconed draws itself; so it follows the screen's colours, dark
   ones too. */
UWORD UIPen(int which);

/* The qualifier keys held now (IEQUALIFIER_...). */
uint32 HeldKeys();
/* Whether a screen's background is dark (explorer.cpp). */
BOOL DarkBackground(struct Screen *s);

enum {GADID_NEW, GADID_OPEN, GADID_SAVE, GADID_SAVEAS, GADID_ZOOMIN, GADID_ZOOMOUT, GADID_STATE, GADID_TRANSPARENCY, GADID_GRID, GADID_ARROWUP, GADID_ARROWDOWN, GADID_ARROWLEFT, GADID_ARROWRIGHT, GADID_FREEHAND, GADID_POINTS, GADID_LINE, GADID_RECTANGLE, GADID_FILLED_RECTANGLE, GADID_ELLIPSE, GADID_FILLED_ELLIPSE, GADID_FILLED_POLYGON, GADID_PIPETTE, GADID_UNDO, GADID_REDO, GADID_CLEAR, GADID_PALETTE, GADID_GRADIENT, GADID_COLORWHEEL, GADID_RED, GADID_GREEN, GADID_BLUE, GADID_ALPHA, GADID_SPACE, GADID_EFFECTS, GADID_SELECT, GADID_ERASER, GADID_BRUSH, GADID_COPY, GADID_PASTE, GADID_SAVELAYERS, GADID_SAVELAYERSAS, GADID_PALTRANSP, GADID_TRANSFORM, GADID_BRUSHLEFT, GADID_BRUSHRIGHT, GADID_BRUSHFLIPX, GADID_BRUSHFLIPY, GADID_BRUSHMODE, GADID_ICONSIZE, GADID_BRUSHANGLE, GADID_BRUSHSIZE, GADID_BRUSHRESET, GADID_PROJNEW, GADID_PROJOPEN, GADID_BUILD, GADID_TEXT, GADID_FLOOD, GADID_GRADTOOL, GADID_POLYGON, GADID_RETOUCH, GADID_SYMX, GADID_SYMY, GADID_NUMGADS};

/* How the brush paints (Brush tool, the mode in the toolbar). */
enum {BRUSHM_NORMAL, BRUSHM_REPLACE, BRUSHM_COLOUR, BRUSHM_ERASE, BRUSHM_BEHIND, BRUSHM_NUM};
/* Turning the copy (the brush): TurnBrush(). */
enum {BTURN_LEFT, BTURN_RIGHT, BTURN_FLIPX, BTURN_FLIPY};

/* The menus (built by CGUI::BuildMenus in workspace.cpp). The Project
   menu's items vary with the recent projects: they carry a PCMD_ as
   user data. The items of the Icon menu: */
#define MENU_PROJECT 0
#define MENU_ICON 1
#define MENU_EDIT 2
#define ITEM_UNDO 0
#define ITEM_REDO 1
#define ITEM_CUT 3
#define ITEM_COPY 4
#define ITEM_COPYMERGED 5
#define ITEM_PASTE 6
#define MENU_SETTINGS 3
#define ITEM_SETTINGS 0
#define PREVM_COPY 100     /* the previews' menu: Copy to the other image */
#define PREVM_SWAP 101     /* ... Swap images */
/* The tabs' menu. */
enum {TABM_CLOSE = 1, TABM_CLOSEOTHERS, TABM_CLOSEALL, TABM_SHOW};
/* The layer list's menu. */
enum {LAYM_MAKEPIXELS = 1, LAYM_MAKELOCAL};
#define ITEM_NEW 0
#define ITEM_NEWFROMPIC 1
#define ITEM_OPEN 3
#define ITEM_SAVE 5
#define ITEM_SAVEAS 6
#define ITEM_SAVELAYERS 7
#define ITEM_SAVELAYERSAS 8
#define ITEM_EXPORT 9
#define ITEM_ICONSIZE 10
#define ITEM_TRIM 11
#define ITEM_CENTRE 12
#define ITEM_ICONDATA 13
#define ITEM_CLOSE 15
enum {PCMD_NONE, PCMD_NEW, PCMD_OPEN, PCMD_CLOSE, PCMD_ADD, PCMD_BUILD, PCMD_REBUILD, PCMD_SETTINGS, PCMD_QUIT, PCMD_RECENT};
#define MAXMENU 64      /* entries of the NewMenu array */
#define PROJF_NOEXPORTASK 1     /* project option: Export does not ask */

enum {OP_FREEHAND, OP_POINTS, OP_LINE, OP_RECTANGLE, OP_FILLED_RECTANGLE, OP_ELLIPSE, OP_FILLED_POLYGON, OP_CLEAR, OP_CHECKPOINT, OP_NOOP, OP_IMAGE, OP_EFFECTS, OP_TEXT,
    OP_MOVE,        /* the layer's image moved: startx right, starty down */
    OP_PLACE};      /* the same for a shared layer: its place on the icon */

struct MyMessage
{
    struct Message msg;
    int type;
    int value;
};

struct Operation
{
    struct Node node;
    int mode;
    int32 startx, starty, endx, endy;
    int32 polyx[POLYPOINTS], polyy[POLYPOINTS];
    int polycount;
    uint32 color;
    int alphamode;
    uint32 *pixels;     /* OP_IMAGE: startx/starty, endx (w) x endy (h) ARGB */
    struct LayerFx fxold, fxnew;    /* OP_EFFECTS: the layer's effects before and after
                                       (a shared layer's: its own ones here) */
    struct TextParams *textold, *textnew;   /* OP_TEXT: its text before and after
                                               (malloc'd; NULL: pixels) */
};

void FreeOperation(struct Node *node);
/* The project's shared layers as listbrowser nodes (layers.cpp). */
/* Strings kept for a tree's nodes (their user data), freed together:
   still there when the tree went with a window that failed. */
struct RelList
{
    char **v;
    int n, max;
};
char *KeepRel(struct RelList *l, const char *rel);
void FreeRels(struct RelList *l);
/* The shared layer selected in a tree from SharedTree: its name to out;
   FALSE: a drawer or nothing is selected. */
BOOL SharedPicked(Object *tree, char *out, size_t size);
struct BatchIcon;
struct BatchNotes;
struct BatchSet;
struct BatchFx;
struct FoundLayers;
struct FxDlg;
struct BatchXf;
struct FxXform;
enum {BATCH_EXPORT, BATCH_LAYERED, BATCH_SHARED, BATCH_DATA, BATCH_SIZE, BATCH_EFFECTS, BATCH_PICTURES, BATCH_TRANSFORM, BATCH_TRIM, BATCH_CENTRE};
/* Where an icon's pixels stay when its size changes. */
enum {ANCHOR_CENTRE, ANCHOR_TOPLEFT};
/* Fills dst (w x h) from a picture's part (newfrompic.cpp). */
BOOL MakeIconImage(struct BitMap *bm, int32 x0, int32 y0, int32 sw, int32 sh,
    uint32 *dst, int32 w, int32 h, int32 fit, const struct SelArea *sel = NULL);
void FreeClipboard();
void MoveList(struct List *from, struct List *to);
class CProject;
void FreeLayersUndo(CProject *proj);

/* An entry of the project explorer (explorer.cpp): the user data of
   its tree node. */
#define EXP_RELLEN 512
#define PSF_MASK    1       /* the transparent colours were chosen */
#define PSF_SIZE    2       /* an icon was made from it */
struct PicSetting
{
    char rel[EXP_RELLEN];
    uint32 flags;           /* PSF_... */
    uint8 mask[32];         /* the transparent colours, a bit each */
    int32 iw, ih, fit;      /* the last icon made from it: size, FIT_... */
};
/* How a picture becomes an icon (New icon from picture). */
#define FIT_FIT     0       /* all of it, as large as fits */
#define FIT_FILL    1       /* filling the icon, cropped */
#define FIT_ONE     2       /* at the real size, cut out */
#define FIT_OWNSIZE 0x100   /* added: the icon gets the picture's size */
#define FIT_SHARP   0x200   /* added: scaled with sharp pixels */
#define FIT_MODE    0xFF    /* the FIT_... without those two */
/* The icon size for a picture (sw x sh) with FIT_OWNSIZE (newfrompic.cpp). */
void PictureIconSize(int32 sw, int32 sh, int32 *w, int32 *h);
enum {EXP_DRAWER, EXP_ICON, EXP_PICTURE};
struct TreeNode;
struct TreeEvent;
struct ExpEntry
{
    char rel[EXP_RELLEN];   /* from the project's drawer: "Gfx/foo"; "" is the root */
    uint8 kind;             /* EXP_... */
    uint8 hasinfo, hasiced; /* an icon: foo.info, foo.iced there */
    struct ExpEntry *next;  /* all entries, to free them */
    struct TreeNode *node;  /* its node in the tree gadget */
};

/* The explorer's context menus. */
enum {CTXM_DRAWER, CTXM_ICON, CTXM_ICONNOEXPORT, CTXM_PICTURE, CTXM_ROOT, CTXM_SHARED, CTXM_SHAREDICON, CTXM_NUM};

/* An open icon that is not the current one. The current icon's state is
   in CGUI's own members (m_proj, m_undobm, ...), so the paint code works
   on it directly; switching tabs moves it out and in. */
struct Document
{
    CProject *proj;
    struct BitMap *undobm[2];
    struct List undobuffer[2];
    struct Operation *currentop[2];
    BOOL changed;
    int scale;                  /* its zoom */
    int symat[2];               /* its mirror lines */
};

/* The gadgets of the small dialogs (CGUI::RunDialog). */
enum {DLG_OK = 1, DLG_CANCEL, DLG_STRING, DLG_LIST, DLG_CHECK, DLG_W, DLG_H, DLG_PRESET, DLG_TYPE, DLG_ANCHOR};

/* A name typed for a new entry, and foo.info or foo.iced as foo (explorer.cpp). */
BOOL GoodName(const char *name);
extern struct Hook eschook;     /* Esc in a dialog's text field cancels (RunDialog) */
void IconName(char *name);
/* Whether a file is a picture that datatypes can read (explorer.cpp). */
BOOL IsPicture(const char *path);

class CGUI
{
        friend class CConfig;
private:
        CConfig         *m_cfg;
        CProject        *m_proj;
        struct Screen *m_s;
        BOOL m_ownscreen;       /* m_s is iconed's own screen, not Workbench */
        BOOL m_screenforced;    /* Workbench can't be used: always own screen */
        int m_screenwhy;        /* SWHY_: what to say about the screen */
        BOOL m_screensaid;      /* said once already */
        BOOL m_switchscreen;    /* Own Screen was picked: switch after the input */
        BOOL m_switchdark;      /* Dark Mode was picked: the screen opens again */
        int m_wantown;          /* ... then own screen or not (-1: as it is) */
        BOOL m_haspens;         /* m_pens are obtained on m_s */
        Object *m_win;
        struct MsgPort *m_port;
        struct Gadget *m_spacegad, *m_previewgad[2], *m_horizprop, *m_vertprop;
        char m_coordtext[64];           /* the coordinates in the view */
        int32 m_coordboxw;              /* their box's width since the view was drawn */
        int32 m_coordvx, m_coordvy;     /* the pointer in the view, last seen */
        BOOL m_coordin;                 /* ... and whether it was in it */
        struct Gadget *m_stateradio;
        struct List m_statelabels;
        int     m_previewflip;
        struct Gadget *m_gad[GADID_NUMGADS];
        /* The colour gadgets in use: m_gad in the main window, or those of
           the colour window while it is open. */
        struct Gadget **m_cg;
        Object *m_cwin;
        uint32  m_sigmask;
        int     m_state;
        int     m_scale;
        int     m_mode;
        int     m_alphamode;
        int     m_grid;
        int32   m_xoffset;      /* image pixel at the view's left edge (may be < 0) */
        int32   m_yoffset;
        int32   m_marginx, m_marginy;   /* room around the icon in the scrollers */
        int32   m_startx, m_starty, m_endx, m_endy;
        int32   m_polyx[POLYPOINTS], m_polyy[POLYPOINTS];
        int     m_polycount;
        BOOL    m_polydone, m_polyclick;
        BOOL    m_polyshown;            /* PolygonShow drew some of it */
        struct BitMap *m_tempbm, *m_undobm[2];
        BOOL    m_begin;
        uint32  m_color;
        int     m_activepen;
        int     m_red, m_green, m_blue, m_alpha;
        struct ColorMap *m_cm;
        int16  m_pens[256];
        int16  m_gradpens[4];
        struct List m_undobuffer[2];
        struct Operation *m_currentop[2];
        BOOL    m_changed;
        struct Document m_docs[MAXDOCS];
        int     m_numdocs, m_curdoc;
        struct List m_tablabels;
        char    m_tabtext[MAXDOCS][64];
        BOOL    m_tabchanged;
        struct Gadget *m_tabsgad;
        Object *m_closeimage;
        Object *m_splash;               /* the start window's picture; freed with the images */
        Object *m_fximage[10];                  /* Effects and Transform windows: undo, redo, the four arrows,
                                                   turn left, right, half, centre */
        Object *m_images[MAXIMAGES];
        struct BitMap *m_imagebm[MAXIMAGES][2];
        int     m_numimages;
        /* Pen size, anti-alias and the drawing done by tools.cpp. */
        int     m_pensize;
        int     m_pentype[2];           /* PEN_...: the tools', the Eraser's */
        int     m_penvalue[PEN_NUM];    /* softness, strength or angle of each */
        BOOL    m_antialias;
        int     m_tolerance;    /* the Fill tool's, 0 - 100 */
        BOOL    m_flooddown;    /* the button is held since a fill or a
                                   gradient's start */
        struct Gadget *m_tolerancegad;
        /* The Gradient tool's: around its start, the end's colour (ARGB;
           the start's is the current one), and its button with its pen
           (-1: none). */
        BOOL    m_gradradial;
        uint32  m_gradend;
        struct Gadget *m_gradshapegad, *m_gradendgad;
        int16   m_gradpen;
        struct Gadget *m_penpage;
        struct Gadget *m_cropgad[2], *m_seltypegad[2], *m_wandtolgad;   /* on page 1 and WANDPAGE */
        int     m_corner;               /* the rectangle tools' corner radius, 0 - CORNER_MAX */
        struct PenGads m_pengads[PENPAGES + 1];
        struct List m_penlabels;        /* the pens' names, with samples */
        int     m_rettype;              /* RET_...: what the Retouch tool does */
        int     m_retvalue[RET_NUM];    /* and how strong each is */
        struct List m_retlabels;
        struct List m_sellabels;
        int     m_penshown;             /* the page shown, or -1 */
        uint16_t *m_air;                /* 256 x 256: the Airbrush's coverage, finer than m_smask */
        double  m_airx, m_airy;         /* its last puff */
        int32   m_airtime;              /* and when that was (AirClock) */
        struct Gadget *m_brushpage;             /* the brush buttons, shown with the Brush tool */
        int     m_brushmode;                    /* BRUSHM_... */
        struct Gadget *m_layerlist, *m_layergad[6];    /* Add, Remove, Merge, Edit, Up, Down */
        int16   m_redpen;                       /* a missing shared layer's name; -1: none */
        struct List m_layerlabels;
        struct ColumnInfo *m_layercols;         /* shown, name */
        uint32  *m_sbase, *m_sbuf, *m_slayer;   /* 256 x 256 ARGB */
        unsigned char *m_smask;                 /* 256 x 256 coverage */
        BOOL    m_stroking;
        int32   m_slastx, m_slasty, m_stampx, m_stampy;
        int32   m_dx0, m_dy0, m_dx1, m_dy1;     /* changed by the stroke */
        int32   m_px0, m_py0, m_px1, m_py1;     /* last shape (line, ...) */
        BOOL    m_hassel, m_selecting;
        /* Symmetry (mirror.h): left to right and up to down on, where the
           icon's lines are (-1: in the middle), those of the stroke being
           painted, and the line being dragged (0: none, 1, 2;
           3: none, but the button is still held after a double-click). */
        BOOL    m_sym[2];
        int     m_symat[2], m_strokesym[2];
        int     m_symdrag;
        int32   m_symgrab;              /* from the pointer to the line */
        uint32  m_symsecs, m_symmicros; /* the last press on a line, */
        int     m_symlast;              /* and which: for a double-click */
        BOOL    m_viewdown;             /* the button is held in the view */
        int     SymSum(int axis);
        int     SymHit(int32 mx, int32 my);
        void    SymDrag(int32 mx, int32 my);
        void    SymChanged();
        void    ShowBoxes(int box[][4], int n);
        void    MaskShow(int32 x0, int32 y0, int32 x1, int32 y1);
        uint32  *m_bpsave;                      /* pixels under the brush */
        int32   m_bpx, m_bpy, m_bpw, m_bph;
        BOOL    m_bpvalid;
        struct SelArea m_sel;                   /* what is selected (m_hassel) */
        struct SelArea m_selbase;               /* and was before this drag */
        int     m_seltype, m_selop;             /* SEL_..., SELOP_... */
        int     m_wandtol;                      /* the Magic wand's, 0 - 100 */
        int     *m_selx, *m_sely, m_seln, m_selmax;     /* Free: the way so far */
        BOOL    m_seldragged, m_selpending;     /* the drag moved; and is not shown yet */
        int32   m_sellastx, m_sellasty;
        void    SelectPaint(int32 x, int32 y, int32 selected);
        void    SelectShape(struct SelArea *area);
        void    SelectPending();
        BOOL    WandArea(int32 x, int32 y, struct SelArea *area);
        void    SetSelection(struct SelArea *area);
        void    MaskCopy(uint32 *clip, int32 x0, int32 y0, int32 x1, int32 y1);
        BOOL    Selected(int32 x, int32 y) {return !m_hassel || SelHas(&m_sel, x, y);}
        BOOL    NewTool();
        void    PaintNew(int32 mx, int32 my, int32 selected, struct IBox *box);
        int     PenType() {return m_pentype[m_mode == GADID_ERASER ? 1 : 0];}
        struct Pen CurrentPen();
        Object  *PenPage(int page);
        void    PenGadget(int id);
        BOOL    HoldTool();
        BOOL    InkTool();
        void    AirHeld();
        void    AirPaint(int32 x, int32 y, int box[4]);
        void    StrokeBegin();
        void    StrokeEnd();
        void    StrokeShow(int32 x0, int32 y0, int32 x1, int32 y1);
        BOOL    ReadCurrent(uint32 *buf);
        void    WriteRegion(const uint32 *buf, int stride, int32 x, int32 y, int32 w, int32 h);
        /* shown: the pixels were drawn with RedrawIconPart, which marked
           the effects to work out again (strokes). */
        BOOL    StoreRegion(const uint32 *buf, int stride, int32 x, int32 y, int32 w, int32 h, BOOL shown = FALSE);
        void    PostRedraw();
public:
        void    DrawSymLines(struct BitMap *bm, int32 ox, int32 oy, int32 w, int32 h, BOOL ends);
        void    CancelStroke();
        /* layers.cpp */
        void    SetupLayers();
        void    SelectLayer(int i);
        void    LayersChanged();
        void    AddLayer();
        void    RemoveLayer();
        void    MergeLayer();
        void    ApplyEffects();
        void    RenameLayer();
        void    MoveLayer(int dir);
        void    UpdateLayerList();
        void    LayerClicked();
        /* Shared layers (layers.cpp). */
        void    AddSharedLayer();
        BOOL    SharedDir(char *out, size_t size);
        BOOL    IsSharedDoc(CProject *p);
        BOOL    SharedCurrentLayer();
        /* The arrow buttons and the cursor keys: the current layer moved,
           as an undo step; held (a key's repeats): the step it began
           goes on. */
        void    MoveImage(int dx, int dy, BOOL held = FALSE);
        BOOL    MoveShared(int dx, int dy, BOOL held);
        void    PlaceShared(int dx, int dy);
        struct Operation *HeldStep(int mode);
        BOOL    StoreMove(int mode, int dx, int dy);
        BOOL    SharedNote();
        /* Text layers (text.cpp's settings, textwin.cpp): the current
           layer is text in the image you edit; a shared or text layer,
           whose pixels the paint tools leave alone. */
        BOOL    TextCurrentLayer();
        BOOL    LockedCurrentLayer();
        /* Says why the current layer cannot be changed (shared or text),
           and TRUE; FALSE when it can. */
        BOOL    LockedNote();
        BOOL    MoveText(int dx, int dy, BOOL held);
        void    TextStoreNote(int err, const char *font);
        /* Make pixels: the current text layer becomes an ordinary one in
           both images (an undo step in each). */
        void    MakePixels();
        /* Make local: the current shared layer becomes the icon's own. */
        void    MakeLocal();
        /* The Text tool clicked at x, y (pixels): the text layer whose
           text is there, or a new one there, in the Text window. */
        void    TextTool(int32 x, int32 y, int mode);
        void    EditLayer();
        void    AddLayerMenu();
        void    DropCurrentLayer();
        BOOL    m_textdown;     /* the Text tool's button is held in the view */
        void    SharedSaved(const char *name);
        int     SharedUsers(const char *name, const char *newname);
        BOOL    SharedRenameOK(const char *name, const char *newname);
        BOOL    SaveLayers(BOOL ask, const char *to = NULL);
        BOOL    OpenLayers(const char *path, BOOL quiet = FALSE);
        BOOL    OpenPath(const char *path, BOOL quiet);
        /* transpwin.cpp */
        BOOL    TransparencyWindow(CProject *p);
        BOOL    PictureTransparency(CProject *p, BOOL quiet);
        void    ChooseTransparency();
        int     m_tpcount;              /* how often the window was opened */
        /* workspace.cpp: per-picture settings of the project */
        BOOL    GetPicSetting(const char *rel, uint8 *mask);
        void    SetPicSetting(const char *rel, const uint8 *mask);
        void    MovePicSettings(const char *oldrel, const char *newrel, BOOL drawer);
        BOOL    GetPicSize(const char *rel, int32 *w, int32 *h, int32 *fit);
        void    SetPicSize(const char *rel, int32 w, int32 h, int32 fit);
        struct PicSetting *PicEntry(const char *rel, BOOL add);
        /* newfrompic.cpp */
        BOOL    AskIconSize(int32 sw, int32 sh, int32 *w, int32 *h, int32 *fit, const char *text = NULL,
                    char *name = NULL, size_t namesize = 0, const char *title = NULL);
        void    NewIconFromPicture(BOOL whole);
        void    DropOnPreview(const struct TreeEvent *ev);
        void    CountSelectedPictures();
        void    NewIconFromImages(const char *rel0, const char *rel1);
        BOOL    NewIconName(const char *picpath, char *name, char *path, size_t size);
        BOOL    OpenNewIcon(uint32 *img0, uint32 *img1, int32 w, int32 h, const char *path);
        /* thumbs.cpp */
        int     ThumbSize();
        Object *EntryThumb(const struct ExpEntry *e, BOOL fresh = FALSE);
        /* build.cpp */
        void    BuildProject(const struct ExpEntry *entries, int count, BOOL rebuild);
        int     CollectIcons(const struct ExpEntry *entries, int count, char (**rels)[EXP_RELLEN]);
        /* Batch actions (batch.cpp). */
        void    Batch(struct ExpEntry *e, int what);
        int     BatchIcons(struct ExpEntry *e, char (**rels)[EXP_RELLEN]);
        BOOL    BatchIconState(const char *rel, struct BatchIcon *bi);
        void    BatchReport(const char *done, struct BatchNotes *bn);
        BOOL    ReloadTab(int i);
        BOOL    TabOf(int i, const char *rel);
        BOOL    ReloadTabs(const char *rel, struct BatchNotes *bn);
        void    BatchExport(char (*rels)[EXP_RELLEN], int n);
        void    BatchLayered(char (*rels)[EXP_RELLEN], int n);
        BOOL    AskBatchShared(char *name, size_t size, int *mode);
        void    BatchShared(char (*rels)[EXP_RELLEN], int n);
        BOOL    AskBatchData(struct BatchSet *bd);
        void    BatchIconData(char (*rels)[EXP_RELLEN], int n);
        void    BatchSize(char (*rels)[EXP_RELLEN], int n, int what);
        BOOL    AskBatchEffects(struct BatchFx *bf, char (*rels)[EXP_RELLEN], int n);
        void    FindLayers(char (*rels)[EXP_RELLEN], int n, struct FoundLayers *fl);
        BOOL    PickLayer(struct FxDlg *d, struct Window *win);
        void    BatchEffects(char (*rels)[EXP_RELLEN], int n);
        BOOL    AskBatchTransform(struct BatchXf *bx);
        void    BatchTransform(char (*rels)[EXP_RELLEN], int n);
        void    BatchPictures(struct ExpEntry *e);
        static int BatchFxGadget(struct Window *win, uint32 id, uint16 code, void *data);
        void    DeletePicSettings(const char *rel, BOOL drawer);
        /* workspace.cpp */
        void    StartWindow();
        BOOL    OpenArgs(int argc, char **argv);
private:
        char    m_projfile[1024];       /* the open project's file; "" in quick mode */
        char    m_projroot[1024];       /* its drawer */
        uint32  m_projflags;            /* PROJF_... */
        int32   m_newiconw, m_newiconh; /* New Icon's last size (the project's; 0: none yet) */
        /* The transparent colours chosen for the project's palette
           pictures, by their name from the project's drawer. */
        struct PicSetting *m_picset;
        int     m_numpicset, m_maxpicset;
        void    FreePicSettings();
        struct NewMenu m_newmenu[MAXMENU];
        char    m_recentlabel[MAXRECENT][80];
        struct Menu *m_menustrip;
        APTR    m_vi;
        struct MsgPort *m_appport;      /* icons dropped on the window */
        void    AppMessages();
        struct Window *MainWindow();
        BOOL    SaveSession();
        void    FreeAllDocs();
        BOOL    CloseAll();
        BOOL    CloseProject();
        BOOL    OpenProjectFile(const char *path);
        BOOL    NewProject(Object *refwin);
        BOOL    OpenProjectDialog(Object *refwin);
        struct Menu *BuildMenus();
        BOOL    OpenScreenPart(BOOL own);
        int     ScreenSetup();
        void    CloseScreenPart();
        BOOL    OpenMainWindow();
        BOOL    SwitchScreen();
        void    ScreenNote();
        uint32  ScreenTag() { return m_ownscreen ? WA_CustomScreen : WA_PubScreen; }
        void    RefreshMenus();
        void    SetPreviewBackground(int bg);
        BOOL    ProjectMenu(uint32 cmd);
        void    ProjectItem(uint32 cmd, BOOL on);
        void    UpdateProjectItems();
        /* explorer.cpp */
        struct Gadget *m_expgad;        /* the tree gadget (projectexplorer.h) */
        struct ExpEntry *m_expentries;  /* the entries of its nodes */
        struct ExpEntry m_exproot;      /* the root, for its context menu */
        BOOL    m_hasexplorer;          /* the window was built with the explorer */
        /* What the tree shows, kept while the window is built again: */
        char  (*m_expopen)[EXP_RELLEN]; /* the open drawers */
        int     m_expnopen, m_expmaxopen;
        char    m_expsel[EXP_RELLEN];   /* the selected entry ("": none) */
        int     m_expselkind;           /* its kind, -1: any */
        int32   m_exptop;               /* the first row shown */
        int32   m_expshare;             /* the explorer's share of the width, per mille (the project's) */
        BOOL    m_expfresh;             /* a project's m_expshare, not yet in the window */
        struct Gadget *m_expwork;       /* the rest of the window, beside the explorer */
        Object  *m_bodygad, *m_rootgad;  /* the group of the explorer and the rest; the window's */
        BOOL    m_hidden;               /* the main window opens (and is) hidden */
        int     m_blockdepth;           /* Block: how many windows block it */
        /* Held while the tree's nodes and entries are freed: the context
           menu hook (Intuition's task) reads them only when it gets it. */
        struct SignalSemaphore m_expsem;
        struct Requester m_blockreq;
        struct Window *m_blockwin;      /* the window it is on, or NULL */
        Object *m_under;                /* the dialog a list was opened from:
                                           RunDialog keeps its messages flowing */
        uint32  m_expgen, m_ctxgen;     /* the tree's build; the context menu's */
        Object *m_ctxmenu[CTXM_NUM];
        Object *m_prevmenu[2];  /* over each preview: the background, Copy to the other image */
        Object *m_tabmenu;      /* over the tabs: Close, Close others, Close all, Show in explorer */
        int     m_tabctx;       /* its context (only the address counts) */
        Object *m_layermenu;    /* over the layer list: Make pixels */
        int     m_layerctx;
        int32   m_tabmx, m_tabmy;   /* where it popped up, in the tabs gadget */
        int     m_prevctx[2];   /* their contexts (only the address counts) */
        Object *CreateExplorer();
        void    CreateContextMenus();
        void    FreeContextMenus();
        void    FreeExplorerList();
        void    KeepExplorerState();
public:
        void    ForgetExplorerState();
        void    AddOpenDrawer(const char *rel);
private:
        void    FillExplorer(struct Window *win);
        int     ScanInto(struct TreeNode *parent, const char *rel, struct Window *win);
        void    LoadDrawer(struct TreeNode *node, struct Window *win);
        void    DropEntry(const struct TreeEvent *ev);
        int     CollectEntries(struct ExpEntry *ctx, struct ExpEntry **list);
        void    ExplorerOpenSelected();
        struct ExpEntry *KeyEntry();
        void    CollapseAll();
        void    CopyEntryPath(const struct ExpEntry *e);
        void    EntryFile(const struct ExpEntry *e, char *out, size_t size);
        void    ShowInWorkbench(const struct ExpEntry *e);
public:
        void    ExplorerShowTab();
private:
        void    ExpandAll(struct TreeNode *node);
        CProject *m_expshown;           /* the tab ExplorerShowTab last saw */
        char  (*m_expselx)[EXP_RELLEN + 2]; /* more selected entries, from the project file (SelKind) */
        int     m_expnselx;
public:
        void    ExpandNode(struct TreeNode *node);
        size_t  ExplorerStateSize();
        size_t  ExplorerStateWrite(uint8 *buf);
        void    ExplorerStateRead(const uint8 *data, size_t size);
private:
        void    DrawerMoved(const char *oldrel, const char *newrel);
        void    OpenDrawersMoved();
        char  (*m_expren)[2][EXP_RELLEN]; /* drawers renamed or moved: old, new */
        int     m_expnren;
        void    ExplorerDeleteSelected();
        void    ExplorerRenameMove(BOOL rename);
        void    ExpClipboard(struct ExpEntry *e, BOOL cut);
        void    ExpPaste(const struct ExpEntry *at);
        BOOL    CopyEntry(const struct ExpEntry *e, const char *dirrel, char *newrel, BOOL loud);
        void    CopyPicSettings(const char *oldrel, const char *newrel, BOOL drawer);
        void    ExpClipChanged();
        BOOL    ExpClipValid();
        BOOL    ExplorerHasFocus();
        char  (*m_expclip)[EXP_RELLEN]; /* entries copied or cut (Amiga+C, X) */
        uint8  *m_expclipkind;
        int     m_expclipn;
        BOOL    m_expclipcut;
        BOOL    m_movecancel;           /* MoveEntry: the user said Cancel */
        char    m_expclipproj[1024];    /* the project they are in */
public:
        BOOL    ExplorerEdit(int what);
        void    SetExpFocus(BOOL on);
        void    UpdateEditMenu();
        void    ContextSelect();
private:
        BOOL    m_expfocus;             /* the explorer was clicked last (not the view) */
        struct TreeNode * volatile m_ctxselnode; /* a right-click's entry, to select */
        uint32  m_ctxselgen;
        volatile BOOL m_tabsel;     /* a right-click on a tab: make it the current one */
        volatile BOOL m_twopics;    /* exactly two pictures are selected in the explorer */
        char    m_typebuf[32];          /* letters typed in the explorer */
        int     m_typelen;
        uint32  m_typesecs, m_typemicros;
        void    SelectMoved(char (*rels)[EXP_RELLEN], const uint8 *kinds, int n);
        BOOL    IsImageTab() { return m_proj != NULL && m_proj->IsImage(); }
        BOOL    OpenPicture(const char *path, BOOL quiet);
        BOOL    OpenObject(const char *path, BOOL quiet);
        void    ImageTools();
        void    ExplorerEvent();
        BOOL    ExplorerKey(struct InputEvent *ie);
        void    ExplorerCommand(uint32 id, APTR context);
        struct ExpEntry *SelectedEntry();
        void    OpenEntry(struct ExpEntry *e);
        void    PictureTransparencyEntry(struct ExpEntry *e);
        BOOL    ProjPath(const char *rel, const char *suffix, char *out, size_t size);
        int     FindTab(const char *rel, BOOL image = FALSE);
        BOOL    RunDialog(Object *dlg, struct Gadget *activate, struct Gadget *list = NULL,
                    int (*other)(struct Window *, uint32, uint16, void *) = NULL, void *data = NULL,
                    struct TreeNode *show = NULL);
        BOOL    AskSize(const char *title, const char *text, int32 *w, int32 *h, int *type = NULL, int *anchor = NULL);
        void    EditIconData();
        void    IconSize();
        void    CopyToOtherImage(int from);
        void    SwapImages();
        void    TabCommand(uint32 id);
        int     TabAt(int32 x, int32 y);
        BOOL    AskName(const char *title, const char *text, char *name, size_t size, int32 *w, int32 *h, int *type = NULL);
        BOOL    AskReplace(const char *name);
        BOOL    PickDrawer(const char *title, const char *start, char *out, size_t size);
        void    AddDrawers(Object *tree, struct TreeNode *parent, const char *path, const char *rel,
                    int depth, struct RelList *rels);
        int     AddSharedNodes(Object *tree, struct TreeNode *parent, const char *path, const char *pre,
                    int depth, struct RelList *rels, struct TreeNode **first);
        /* A tree of the project's shared layers for a window (GA_ID
           DLG_LIST), its names kept in rels; first: the first layer.
           NULL when there is none (said) or it could not be made. */
        Object *SharedTree(struct RelList *rels, struct TreeNode **first);
        BOOL    IconExists(const char *rel);
        void    ExpNewIcon(const char *dirrel);
        void    ExpNewDrawer(const char *dirrel);
        void    ExpNewShared(const char *dirrel);
        void    ExpAddInfo(const char *dirrel);
        BOOL    MakeSharedFrom(const char *info, const char *name);
        BOOL    MoveEntry(struct ExpEntry *e, const char *dirrel, const char *name, BOOL rebuild = TRUE);
        void    MoveEntries(struct ExpEntry *list, int n, const char *dirrel);
        void    ExpRename(struct ExpEntry *e);
        void    ExpMove(struct ExpEntry *list, int n);
        void    ExpDelete(struct ExpEntry *list, int n);
        BOOL    ExportEntry(const char *rel);
        void    SyncCurrent();
        BOOL    ReopenWindow();
        void    StoreExplorerWidth();
        void    ExplorerSaved(BOOL iced, BOOL chosen);
        void    EntryMark(const struct ExpEntry *e, uint32 *color, uint32 *style, int32 *pen);
        void    EntryState(const struct ExpEntry *e, uint32 *color, uint32 *style);
        BOOL    EntryCut(const struct ExpEntry *e);
public:
        BOOL    InProject(CProject *p, char *rel, size_t size);
        void    BuildExplorer(const char *selrel, int selkind);
        BOOL    SyncExplorer();
        BOOL    AddExplorer();
        void    ExportCurrent();
        void    AddToProject();
        void    ProjectSettings();
        void    ContextQuery(struct Window *win, struct ContextMenuMsg *msg);
        void    ContextQueryTree(struct Window *win, struct ContextMenuMsg *msg);
private:
public:
        void    PreviewLost();
        void    BrushPreview(BOOL show, int32 wx, int32 wy);
        BOOL    PreviewTool();
        void    UpdatePenPanel();
        void    UpdateClipGadgets();
        void    Copy();
        void    CopyMerged();
        void    EditUndo(BOOL redo);
        void    Paste();
        void    TurnBrush(int how);
        void    SetBrush(int angle, int size, BOOL relative);
        void    ResetBrush();
        void    BrushChanged(const struct FxXform *old);
        void    BrushFields();
        void    ClearSelection();
        void    CropToSelection();
        /* Icon > Trim and Centre. */
        void    Trim();
        void    Centre();
        BOOL    SharedMissing();
        /* The icon becomes the w x h part at x0, y0 of itself (also
           partly outside it): FALSE when out of memory. */
        BOOL    CropIcon(int32 x0, int32 y0, int32 w, int32 h);
        void    NewIconFromSelection();
        void    DeleteSelected();
        struct Gadget *SelectButton(int id, const char *image, const char *hint);
        BOOL    GetSelection(int32 *x0, int32 *y0, int32 *x1, int32 *y1);
        const struct SelArea *GetSelArea() {return &m_sel;}
private:
        struct BitMap *ReadImage(const char *name, uint32 *width, uint32 *height);
        Object *MakeImage(const char *name, const char *selname);
        Object *AddImage(struct BitMap *bm, struct BitMap *selbm, uint32 w, uint32 h);
        Object *SampleImage(const uint32 *argb);
        Object *PenSample(int pen);
        Object *RetouchSample(int type);
        Object *RetouchPage();
        Object *SelectSample(int type);
        Object *SelectPage(int page);
        void    MakePenLabels();
        void    FreePenLabels();
        Object *ToolbarImage(int which);
        void    FreeImages();
        void    FreeStateLabels();
        void    SetState(int state);
        void    StoreDoc();
        void    FetchDoc(int i);
        BOOL    AddDoc(CProject *proj);
        void    SwitchDoc(int i);
        BOOL    CloseDoc(BOOL ask);
        void    FreeDocAt(int i);
        BOOL    SaveDoc(BOOL ask);
        void    ShowDoc();
        void    UpdateGadgets();
        void    Zoom(int delta);
        void    Effects();
        void    Transform();
        BOOL    ApplyImage(const uint32 *argb);
        int     m_gadsoff;      /* UpdateGadgets: 0 icon, 1 none, 3 image tab, 4 one with a palette; 2 forces */
        int     m_iconmode;     /* the icon tool while an image tab has Select (0: none) */
        void    UpdateTabs();
        void    SetTitle();
        void    EndPolygon();
        BOOL    ConfirmQuit();
public:
        void    MarkChanged();
        void    MarkEdited();
        /* The current layer's effects for the current image, as one undo
           step; FALSE when out of memory (they are then left alone). */
        BOOL    StoreEffects(const struct LayerFx *fxold, const struct LayerFx *fxnew);
        void    UndoBaseEffects();
        /* The current layer's text in an image (NULL: pixels), drawn, as
           one undo step there: 0, 1 the font could not be opened, 2 out
           of memory (then nothing changed). step FALSE: the step goes on
           with what is stored next, or StoreCheckpoint ends it. */
        int     StoreText(int state, const struct TextParams *t, BOOL step = TRUE);
        void    UndoBaseText();
        /* Strokes on a layer with effects: the part of the view still to
           be shown with them, and when they were last worked out. */
        BOOL    m_fxpendset;
        int32   m_fxpend[4];
        double  m_fxlast;
        void    FxFlush();
private:
        struct Gadget *LayerButton(int id, const char *image, const char *hint);
        Object *ImageButton(int id, const char *image, const char *hint, BOOL push, BOOL selected);
        Object *CreateToolbar();
        Object *CreateToolbox();
        Object *CreateView();
        Object *CreateColors(struct Gadget **g);
        void SyncColors();
        BOOL    ObtainPens(CConfig *cfg);
        void    ObtainRedPen();
        void    SettingsWindow();
        void    Redraw();
        void    RedrawPreview();
        void    NewIcon();
        void    LoadIcon();
        void    StoreOperation(int mode, int32 sx, int32 sy, int32 ex, int32 ey, uint32 color);
        void    StoreCheckpoint();
        void    HandleKey(struct InputEvent *ie);
        void    StorePolygon();
        void    StoreTemp();
        void    RestoreTemp();
        void    CreateFilledPolygon();
        BOOL    PolyTool();
        void    PolygonShow(BOOL done);
        void    FlushTop();
        void    FlushBuffer(int state);
        void    Undo();
        void    Redo();
        void    CopyBuffer(int state);
        void    ClearIcon(int state);
public:
        CGUI()
        {
                m_s = NULL;
                m_coordboxw = 0;
                m_coordtext[0] = '\0';
                m_coordvx = m_coordvy = 0;
                m_coordin = FALSE;
                m_ownscreen = m_screenforced = m_screensaid = m_switchscreen = m_switchdark = m_haspens = FALSE;
                m_wantown = -1;
                m_screenwhy = 0;
                m_win = NULL;
                m_sigmask = 0;
                m_state = 0;
                m_scale = 8;
                m_mode  = GADID_FREEHAND;
                m_alphamode = 0;
                m_horizprop = m_vertprop = NULL;
                m_grid = 0;
                m_xoffset = m_yoffset = 0;
                m_marginx = m_marginy = 0;
                m_startx = m_starty = m_endx = m_endy = 0;
                m_polycount = 0;
                m_begin = FALSE;
                m_polydone = m_polyshown = FALSE;
                m_polyclick = FALSE;
                m_red = m_green = m_blue = 0;
                m_alpha = 255;
                m_color = 0xFF00007F;
                m_activepen = 0;
                m_cg = m_gad;
                m_cwin = NULL;
                m_currentop[0] = m_currentop[1] = NULL;
                m_changed = m_tabchanged = FALSE;
                m_fxpendset = FALSE;
                m_fxlast = 0.0;
                m_numdocs = 0;
                m_curdoc = -1;
                m_tabsgad = NULL;
                m_closeimage = NULL;
                m_splash = NULL;
                memset(m_fximage, 0, sizeof(m_fximage));
                m_numimages = 0;
                m_gadsoff = 0;
                m_iconmode = 0;
                m_projfile[0] = m_projroot[0] = '\0';
                m_projflags = 0;
                m_newiconw = m_newiconh = 0;
                m_picset = NULL;
                m_tpcount = 0;
                m_numpicset = m_maxpicset = 0;
                m_menustrip = NULL;
                m_vi = NULL;
                m_appport = NULL;
                m_expgad = NULL;
                m_expentries = NULL;
                memset(&m_exproot, 0, sizeof(m_exproot));
                m_exproot.kind = EXP_DRAWER;
                m_hasexplorer = FALSE;
                m_expopen = NULL;
                m_expnopen = m_expmaxopen = 0;
                m_expfocus = FALSE;
                m_expren = NULL;
                m_expnren = 0;
                m_expselx = NULL;
                m_expnselx = 0;
                m_expshown = NULL;
                m_expclip = NULL;
                m_expclipkind = NULL;
                m_expclipn = 0;
                m_expclipcut = FALSE;
                m_movecancel = FALSE;
                m_expclipproj[0] = '\0';
                m_ctxselnode = NULL;
                m_ctxselgen = 0;
                m_tabsel = FALSE;
                m_twopics = FALSE;
                m_typelen = 0;
                m_typesecs = m_typemicros = 0;
                m_expsel[0] = '\0';
                m_expselkind = -1;
                m_exptop = 0;
                m_expshare = 150;
                m_expwork = NULL;
                m_bodygad = m_rootgad = NULL;
                m_hidden = FALSE;
                m_blockdepth = 0;
                IExec->InitSemaphore(&m_expsem);
                m_blockwin = NULL;
                m_under = NULL;
                m_expfresh = FALSE;
                m_expgen = m_ctxgen = 0;
                memset(m_ctxmenu, 0, sizeof(m_ctxmenu));
                m_prevmenu[0] = m_prevmenu[1] = NULL;
                m_tabmenu = NULL;
                m_layermenu = NULL;
                m_textdown = FALSE;
                m_prevctx[0] = m_prevctx[1] = 0;
                m_pensize = 1;
                m_antialias = FALSE;
                m_corner = 0;
                m_pentype[0] = m_pentype[1] = PEN_PEN;
                m_penvalue[PEN_PEN] = m_penvalue[PEN_DITHER] = 0;
                m_penvalue[PEN_SOFT] = 70;
                m_penvalue[PEN_AIR] = 30;
                m_penvalue[PEN_MARKER] = 50;
                m_penvalue[PEN_CALLIGRAPHY] = 45;
                memset(m_pengads, 0, sizeof(m_pengads));
                m_penshown = -1;
                m_air = NULL;
                m_rettype = RET_SMUDGE;
                m_retvalue[RET_SMUDGE] = 70;
                m_retvalue[RET_BLUR] = 100;
                m_retvalue[RET_SHARPEN] = 50;
                m_retvalue[RET_LIGHTEN] = 30;
                m_retvalue[RET_DARKEN] = 30;
                m_tolerance = 0;
                m_flooddown = FALSE;
                m_tolerancegad = NULL;
                m_gradradial = FALSE;
                m_gradend = 0xFF000000;
                m_gradshapegad = m_gradendgad = NULL;
                m_gradpen = -1;
                m_penpage = m_brushpage = NULL;
                m_cropgad[0] = m_cropgad[1] = m_seltypegad[0] = m_seltypegad[1] = m_wandtolgad = NULL;
                m_seltype = SEL_RECT;
                m_wandtol = 0;
                m_sym[0] = m_sym[1] = m_viewdown = FALSE;
                m_symat[0] = m_symat[1] = m_strokesym[0] = m_strokesym[1] = -1;
                m_symdrag = m_symlast = 0;
                SelNone(&m_sel);
                SelNone(&m_selbase);
                m_selx = m_sely = NULL;
                m_seln = m_selmax = 0;
                m_selop = SELOP_NEW;
                m_seldragged = m_selpending = FALSE;
                m_brushmode = BRUSHM_NORMAL;
                m_layerlist = NULL;
                memset(m_layergad, 0, sizeof(m_layergad));
                IExec->NewList(&m_layerlabels);
                m_layercols = NULL;
                m_redpen = -1;
                m_sbase = m_sbuf = m_slayer = NULL;
                m_smask = NULL;
                m_stroking = FALSE;
                m_hassel = m_selecting = FALSE;
                m_bpsave = NULL;
                m_bpvalid = FALSE;
                m_previewgad[0] = m_previewgad[1] = NULL;
                m_stateradio = NULL;
                m_previewflip = -1;
                IExec->NewList(&m_statelabels);
                IExec->NewList(&m_penlabels);
                IExec->NewList(&m_retlabels);
                IExec->NewList(&m_sellabels);
                m_undobm[0] = m_undobm[1] = NULL;
                IExec->NewList(&m_tablabels);
        }
        /* shown FALSE: the main window opens hidden, until the start
           window has been answered (ShowMainWindow). */
        int Setup(CConfig *cfg, CProject *proj, BOOL shown = TRUE);
        BOOL ShowMainWindow();          /* FALSE: there is no main window */
        /* A small window saying what is being done while a project
           opens: opened by the first Progress (its first line), the
           later ones its second; closed by ProgressDone. */
        void Progress(const char *fmt, ...);
        /* The main window takes no input (an invisible requester and a
           busy pointer) while a window of ours runs its own loop; nests. */
        void Block(BOOL on);
        void    DrainBlocked(Object *dlg);
        void ProgressDone();
        BOOL ProgressShown();
        /* The background behind the previews: PREVBG_... */
        int GetPreviewBg()
        {
            return m_cfg->GetPreviewBg();
        }
        /* The preview image held down with the mouse (it shows the other
           image), or -1. Returns TRUE when it changed. */
        int GetPreviewFlip()
        {
            return m_previewflip;
        }
        BOOL SetPreviewFlip(int flip)
        {
            if (flip == m_previewflip)
                return FALSE;
            m_previewflip = flip;
            return TRUE;
        }
        int Handle();
        void Shutdown();
        CProject *GetProject()
        {
            return m_proj;
        }
        int GetState()
        {
            return m_state;
        }
        int GetScale()
        {
            return m_scale;
        }
        void GetOffsets(int32 *xoffset, int32 *yoffset);
        void SetProps(void);
        Object *GetSpaceGadget()
        {
            return (Object *)m_spacegad;
        }
        struct MsgPort *GetMsgPort()
        {
            return m_port;
        }
        int GetGrid()
        {
            return m_grid;
        }
        int GetAlphaMode()
        {
            return m_alphamode;
        }
        void Paint(int32 mx, int32 my, int32 selected, struct IBox *box);
        void UpdateCoords(int32 vx, int32 vy, BOOL inview);
        void DrawCoords(struct RastPort *wrp, BOOL newview);
        void BuildCoordText();
        void RedrawIconPart(int32 x1, int32 y1, int32 x2, int32 y2);
        void SetRedComponent(int red)
        {
                m_red = red;
                m_color &= 0xFF00FFFF;
                m_color |= red << 16;
        }
        void SetGreenComponent(int green)
        {
                m_green = green;
                m_color &= 0xFFFF00FF;
                m_color |= green << 8;
        }
        void SetBlueComponent(int blue)
        {
                m_blue = blue;
                m_color &= 0xFFFFFF00;
                m_color |= blue;
        }
        void SetAlphaComponent(int alpha)
        {
            m_alpha = alpha;
            m_color &= 0x00FFFFFF;
            m_color |= alpha << 24;
        }
        void UpdateColor();
        void SelectPen(int pen);
        BOOL ColourWindow(Object *refwin);
        BOOL OtherColour(uint32 *col);
        void ObtainGradPen();
        void GradientLine(BOOL show, int32 x, int32 y);
        void GradientEnd();
        /* Whether o is one of the colour gadgets in use (see m_cg). */
        BOOL IsColourGadget(int id, APTR o)
        {
            return m_cg[id] == (struct Gadget *)o;
        }
        void UpdateColorWheel();
        void UpdateColorSliders();
        void RefreshPalette();
        void CopyARGBToAlpha();
        void CopyAlphaToARGB();
};

#endif

