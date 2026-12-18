/* The transparency window: which colours of a palette picture become
   transparent. The palette as a grid and a preview over a checkerboard;
   a click in either makes a colour transparent or opaque again. Modal to
   the main window. */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdlib.h>
#include <string.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <graphics/blitattr.h>
#include <intuition/icclass.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/dos.h>
#include <stdio.h>
#include "gui.h"
#include "project.h"
#include "workspace.h"

enum {TPID_GRID = 1, TPID_PREVIEW, TPID_OK, TPID_NONE, TPID_CANCEL};

#define TP_CELL     16      /* a colour in the grid */
#define TP_COLS     16
#define TP_VIEW     320     /* largest size of the preview */
#define TP_ZOOM     8       /* largest enlargement of a small picture */
#define TP_CHECK    (g_uicol.checksize * 2)  /* checkerboard square (Settings) */

struct TpState
{
    CProject *p;
    uint8 mask[32];
    int rows;               /* of the grid */
    uint8 *pidx;            /* the preview: a colour per pixel */
    int pw, ph;
    BOOL held[2];           /* the mouse button is down in grid, preview */
    uint32 redraw;          /* gadgets to draw again: bit 0 grid, 1 preview */
};

static uint32 Checker(int x, int y)
{
    return 0xFF000000 | g_uicol.rgb[(((x / TP_CHECK) ^ (y / TP_CHECK)) & 1) ? UIC_CHECKDARK : UIC_CHECKLIGHT];
}

static void Blit(struct RastPort *rp, uint32 *buf, int w, int h, int x, int y)
{
    IGraphics->BltBitMapTags(
        BLITA_Source, buf,
        BLITA_SrcType, BLITT_ARGB32,
        BLITA_SrcBytesPerRow, w * 4,
        BLITA_Dest, rp,
        BLITA_DestType, BLITT_RASTPORT,
        BLITA_DestX, x,
        BLITA_DestY, y,
        BLITA_Width, w,
        BLITA_Height, h,
    TAG_DONE);
}

/* The grid: a transparent colour is a checkerboard inside a frame of its
   colour; the others are filled with it. */
static void DrawGrid(struct TpState *tp, struct RastPort *rp, struct IBox *box)
{
    int n = tp->p->GetNumColors(), w = TP_COLS * TP_CELL, h = tp->rows * TP_CELL, x, y, i, cx, cy;
    uint32 *buf, c;

    IGraphics->SetAPen(rp, UIPen(BACKGROUNDPEN));
    IGraphics->RectFill(rp, box->Left, box->Top, box->Left + box->Width - 1, box->Top + box->Height - 1);
    if (w > box->Width) w = box->Width;
    if (h > box->Height) h = box->Height;
    if (w <= 0 || h <= 0 || (buf = (uint32 *)malloc(w * h * 4)) == NULL)
        return;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            i = (y / TP_CELL) * TP_COLS + x / TP_CELL;
            cx = x % TP_CELL;
            cy = y % TP_CELL;
            if (i >= n || cx == TP_CELL - 1 || cy == TP_CELL - 1)
                c = 0xFF808080;         /* the lines between the cells */
            else if (MASKBIT(tp->mask, i) && cx >= 3 && cx < TP_CELL - 4 && cy >= 3 && cy < TP_CELL - 4)
                c = ((((cx - 3) / 3) ^ ((cy - 3) / 3)) & 1) ? 0xFF999999 : 0xFFFFFFFF;
            else
                c = 0xFF000000 | tp->p->GetPaletteColor(i);
            buf[y * w + x] = c;
        }
    Blit(rp, buf, w, h, box->Left, box->Top);
    free(buf);
}

static void PreviewOffset(struct TpState *tp, struct IBox *box, int *ox, int *oy)
{
    *ox = (box->Width - tp->pw) / 2;
    *oy = (box->Height - tp->ph) / 2;
    if (*ox < 0) *ox = 0;
    if (*oy < 0) *oy = 0;
}

static void DrawPreview(struct TpState *tp, struct RastPort *rp, struct IBox *box)
{
    int w = tp->pw, h = tp->ph, ox, oy, x, y;
    uint32 *buf;
    uint8 i;

    IGraphics->SetAPen(rp, UIPen(BACKGROUNDPEN));
    IGraphics->RectFill(rp, box->Left, box->Top, box->Left + box->Width - 1, box->Top + box->Height - 1);
    PreviewOffset(tp, box, &ox, &oy);
    if (w > box->Width) w = box->Width;
    if (h > box->Height) h = box->Height;
    if (w <= 0 || h <= 0 || (buf = (uint32 *)malloc(w * h * 4)) == NULL)
        return;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            i = tp->pidx[y * tp->pw + x];
            buf[y * w + x] = MASKBIT(tp->mask, i) ? Checker(x, y) : 0xFF000000 | tp->p->GetPaletteColor(i);
        }
    Blit(rp, buf, w, h, box->Left + ox, box->Top + oy);
    free(buf);
}

static ULONG tprenderfunc(struct Hook *hook, APTR space, struct gpRender *gpr)
{
    struct TpState *tp = (struct TpState *)hook->h_Data;
    struct IBox *box;

    IIntuition->GetAttr(SPACE_AreaBox, (Object *)space, (uint32 *)&box);
    if (((struct Gadget *)space)->GadgetID == TPID_GRID)
        DrawGrid(tp, gpr->gpr_RPort, box);
    else
        DrawPreview(tp, gpr->gpr_RPort, box);
    return 0;
}

/* The colour under the pointer in the grid or the preview, or -1. */
static int ColourAt(struct TpState *tp, uint32 id, int32 mx, int32 my, struct IBox *box)
{
    int ox, oy, i;

    if (id == TPID_GRID)
    {
        if (mx < 0 || my < 0 || mx >= TP_COLS * TP_CELL || (mx % TP_CELL) == TP_CELL - 1 ||
            (my % TP_CELL) == TP_CELL - 1)
            return -1;
        i = (my / TP_CELL) * TP_COLS + mx / TP_CELL;
        return i < tp->p->GetNumColors() ? i : -1;
    }
    PreviewOffset(tp, box, &ox, &oy);
    mx -= ox;
    my -= oy;
    if (mx < 0 || my < 0 || mx >= tp->pw || my >= tp->ph)
        return -1;
    return tp->pidx[my * tp->pw + mx];
}

/* A press in the grid or the preview turns that colour over. */
static ULONG tpidcmpfunc(struct Hook *hook, APTR window, struct IntuiMessage *msg)
{
    struct TpState *tp = (struct TpState *)hook->h_Data;
    struct TagItem *tags = (struct TagItem *)msg->IAddress, *tag;
    struct IBox *box;
    uint32 id;
    int32 mx, my;
    BOOL selected;
    int i;

    if (msg->Class != IDCMP_IDCMPUPDATE || (tag = IUtility->FindTagItem(GA_ID, tags)) == NULL ||
        ((id = tag->ti_Data) != TPID_GRID && id != TPID_PREVIEW))
        return 0;
    if ((tag = IUtility->FindTagItem(SPACE_MouseX, tags)) == NULL)
        return 0;
    mx = tag->ti_Data;
    if ((tag = IUtility->FindTagItem(SPACE_MouseY, tags)) == NULL)
        return 0;
    my = tag->ti_Data;
    if ((tag = IUtility->FindTagItem(SPACE_AreaBox, tags)) == NULL)
        return 0;
    box = (struct IBox *)tag->ti_Data;
    selected = IUtility->GetTagData(GA_Selected, FALSE, tags);
    if (selected && !tp->held[id - TPID_GRID] && (i = ColourAt(tp, id, mx, my, box)) >= 0)
    {
        tp->mask[i >> 3] ^= 1 << (i & 7);
        tp->redraw = 3;
    }
    tp->held[id - TPID_GRID] = selected;
    return 0;
}

/* The preview's colours: the picture made to fit TP_VIEW, or enlarged up
   to TP_ZOOM times when it is small. */
static BOOL MakePreview(struct TpState *tp)
{
    int w = tp->p->GetWidth(), h = tp->p->GetHeight(), x, y, z;
    const uint8 *idx = tp->p->GetIndexes();

    if (w <= TP_VIEW && h <= TP_VIEW)
    {
        for (z = TP_ZOOM; z > 1 && (w * z > TP_VIEW || h * z > TP_VIEW); z--)
            ;
        tp->pw = w * z;
        tp->ph = h * z;
    }
    else if (w >= h)
    {
        tp->pw = TP_VIEW;
        tp->ph = (int)((uint64)h * TP_VIEW / w);
    }
    else
    {
        tp->ph = TP_VIEW;
        tp->pw = (int)((uint64)w * TP_VIEW / h);
    }
    if (tp->pw < 1) tp->pw = 1;
    if (tp->ph < 1) tp->ph = 1;
    if ((tp->pidx = (uint8 *)malloc(tp->pw * tp->ph)) == NULL)
        return FALSE;
    for (y = 0; y < tp->ph; y++)
        for (x = 0; x < tp->pw; x++)
            tp->pidx[y * tp->pw + x] = idx[(uint64)y * h / tp->ph * w + (uint64)x * w / tp->pw];
    return TRUE;
}

/* Opens the transparency window for a palette picture. OK makes the
   colours picked transparent, None makes them all opaque; in a project
   the choice is kept in the project file. The main window takes no input
   meanwhile (a requester blocks it). TRUE when the picture changed;
   FALSE on Cancel (or when the window cannot open), which keeps it as it
   is. */
BOOL CGUI :: TransparencyWindow(CProject *p)
{
    struct TpState tp;
    struct Hook renderhook = {{NULL, NULL}, (HOOKFUNC)tprenderfunc, NULL, NULL};
    struct Hook idcmphook = {{NULL, NULL}, (HOOKFUNC)tpidcmpfunc, NULL, NULL};
    struct Gadget *grid, *preview;
    struct Window *win, *mainwin;
    struct Requester block;
    BOOL blocked;
    Object *wobj;
    uint32 sigmask = 0, othersig = 0, result;
    uint16 code;
    char title[300], rel[EXP_RELLEN];
    int done = 0;           /* TPID_OK, TPID_NONE or TPID_CANCEL */

    if (p == NULL || !p->HasPalette() || m_win == NULL)
        return FALSE;
    m_tpcount++;
    memset(&tp, 0, sizeof(tp));
    tp.p = p;
    p->GetTransparent(tp.mask);
    tp.rows = (p->GetNumColors() + TP_COLS - 1) / TP_COLS;
    if (!MakePreview(&tp))
        return FALSE;
    renderhook.h_Data = idcmphook.h_Data = &tp;
    snprintf(title, sizeof(title), "Transparency: %s", IDOS->FilePart(p->GetName()));
    wobj = WindowObject,
        WA_Title, title,
        WA_ScreenTitle, "32BitIconEd",
        ScreenTag(), m_s,
        WA_CloseGadget, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar, TRUE,
        WA_Activate, TRUE,
        WA_StayTop, TRUE,       /* a click on the blocked main window would hide it */
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_RAWKEY | IDCMP_GADGETUP | IDCMP_IDCMPUPDATE,
        WINDOW_IDCMPHook, &idcmphook,
        WINDOW_IDCMPHookBits, IDCMP_IDCMPUPDATE,
        WINDOW_RefWindow, MainWindow(),
        WINDOW_Position, WPOS_CENTERWINDOW,
        WINDOW_Layout, VGroupObject,
            LAYOUT_AddImage, LabelObject,
                LABEL_Text, "Click colours, in the palette or in the picture,\n"
                            "to make them transparent; click again for opaque.",
            LabelEnd,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, grid = (struct Gadget *)SpaceObject,
                    GA_ID, TPID_GRID,
                    GA_ReadOnly, FALSE,
                    SPACE_MinWidth, TP_COLS * TP_CELL,
                    SPACE_MinHeight, tp.rows * TP_CELL,
                    SPACE_RenderHook, &renderhook,
                    SPACE_BevelStyle, BVS_NONE,
                EndObject,
                CHILD_WeightedWidth, 0,
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, preview = (struct Gadget *)SpaceObject,
                    GA_ID, TPID_PREVIEW,
                    GA_ReadOnly, FALSE,
                    SPACE_MinWidth, tp.pw,
                    SPACE_MinHeight, tp.ph,
                    SPACE_RenderHook, &renderhook,
                    SPACE_BevelStyle, BVS_BOX,
                EndObject,
            EndObject,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, ButtonObject, GA_ID, TPID_OK, GA_RelVerify, TRUE, GA_Text, "_OK", EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ButtonObject, GA_ID, TPID_NONE, GA_RelVerify, TRUE, GA_Text, "_None",
                    GA_HintInfo, "No transparent colours: the picture stays opaque", EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
                LAYOUT_AddChild, ButtonObject, GA_ID, TPID_CANCEL, GA_RelVerify, TRUE, GA_Text, "_Cancel", EndObject,
                CHILD_WeightedWidth, 0,
            EndGroup,
            CHILD_WeightedHeight, 0,
        EndObject,
    EndObject;
    if (wobj == NULL || (win = RA_OpenWindow(wobj)) == NULL)
    {
        if (wobj != NULL)
            IIntuition->DisposeObject(wobj);
        free(tp.pidx);
        return FALSE;
    }
    IIntuition->SetGadgetAttrs(grid, win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
    IIntuition->SetGadgetAttrs(preview, win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
    IIntuition->SetAttrs(m_win, WA_BusyPointer, TRUE, TAG_DONE);
    /* An invisible requester: the main window ignores clicks and keys. */
    mainwin = MainWindow();
    IIntuition->InitRequester(&block);
    blocked = mainwin != NULL && IIntuition->Request(&block, mainwin);
    IIntuition->GetAttr(WINDOW_SigMask, wobj, &sigmask);
    IIntuition->GetAttr(WINDOW_SigMask, m_win, &othersig);
    while (done == 0)
    {
        IExec->Wait(sigmask | othersig);
        /* Keep the main window's messages flowing (refreshes). */
        while (IIntuition->IDoMethod(m_win, WM_HANDLEINPUT, &code) != WMHI_LASTMSG)
            ;
        while (done == 0 && (result = IIntuition->IDoMethod(wobj, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG)
        {
            switch (result & WMHI_CLASSMASK)
            {
            case WMHI_CLOSEWINDOW:
                done = TPID_CANCEL;
                break;
            case WMHI_RAWKEY:
                if ((result & WMHI_KEYMASK) == 0x45)            /* Esc */
                    done = TPID_CANCEL;
                else if ((result & WMHI_KEYMASK) == 0x44 || (result & WMHI_KEYMASK) == 0x43)
                    done = TPID_OK;                             /* Return, Enter */
                break;
            case WMHI_GADGETUP:
                if ((result & WMHI_GADGETMASK) >= TPID_OK && (result & WMHI_GADGETMASK) <= TPID_CANCEL)
                    done = result & WMHI_GADGETMASK;
                break;
            }
        }
        if (tp.redraw != 0 && done == 0)
        {
            IIntuition->DoGadgetMethod(grid, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
            IIntuition->DoGadgetMethod(preview, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
            tp.redraw = 0;
        }
    }
    if (blocked)
        IIntuition->EndRequest(&block, mainwin);
    IIntuition->SetAttrs(m_win, WA_BusyPointer, FALSE, TAG_DONE);
    IIntuition->DisposeObject(wobj);
    free(tp.pidx);
    if (done == TPID_CANCEL)
        return FALSE;
    if (done == TPID_NONE)
        memset(tp.mask, 0, sizeof(tp.mask));
    if (!p->SetTransparent(tp.mask))
    {
        Ask(MainWindow(), "Not enough memory to change the picture.", "OK", NULL);
        return FALSE;
    }
    if (InProject(p, rel, sizeof(rel)))
    {
        SetPicSetting(rel, tp.mask);
        SaveSession();
    }
    return TRUE;
}

/* A palette picture that has just been read: the colours chosen for it
   in the project before, else its own transparency, else (unless quiet)
   the transparency window. */
BOOL CGUI :: PictureTransparency(CProject *p, BOOL quiet)
{
    char rel[EXP_RELLEN];
    uint8 mask[32];

    if (!p->HasPalette())
        return FALSE;
    if (InProject(p, rel, sizeof(rel)) && GetPicSetting(rel, mask))
        return p->SetTransparent(mask);
    if (p->OwnTransparency() == TRANSP_NONE && !quiet)
        return TransparencyWindow(p);
    return FALSE;
}

/* The Transparency button (or the explorer's item) on the current image
   tab: the window again, and the picture shown anew. */
void CGUI :: ChooseTransparency()
{
    if (m_proj == NULL || !m_proj->IsImage() || !m_proj->HasPalette())
        return;
    if (TransparencyWindow(m_proj))
        Redraw();
}
