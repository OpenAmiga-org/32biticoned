
#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <sys/time.h>
#include <stdlib.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <graphics/blitattr.h>
#include <graphics/gfxmacros.h>
#include <libraries/gadtools.h>
#include <intuition/icclass.h>
#include <gadgets/gradientslider.h>
#include <gadgets/colorwheel.h>
#include <libraries/Picasso96.h>
#include <intuition/menuclass.h>
#include "gui.h"
#include "workspace.h"
#include "config.h"
#include "project.h"
#include "effects.h"
#include <stdio.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <string.h>
#include <math.h>
#include <proto/intuition.h>
#include <proto/keymap.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/colorwheel.h>
#include <proto/Picasso96API.h>
#include <proto/datatypes.h>
#include <datatypes/pictureclass.h>
#include <gadgets/radiobutton.h>
#include <proto/radiobutton.h>
#include <proto/chooser.h>
#include <images/bitmap.h>
#include <proto/bitmap.h>

#define min(a,b) ((a)<(b)?(a):(b))
#define max(a,b) ((a)>(b)?(a):(b))

ULONG editfunc(struct Hook *hook, APTR space, struct gpRender *gpr);
ULONG previewfunc(struct Hook *hook, APTR space, struct gpRender *gpr);
extern struct Hook ctxhook;

ULONG idcmpfunc(struct Hook *hook, APTR window, struct IntuiMessage *msg);
ULONG sliderdispfunc(struct Hook *hook, APTR slider, struct TagItem *tags);
ULONG levelfunc(struct Hook *hook, APTR slider, struct TagItem *tags);

char *RequestFile(struct Window *parentwin, BOOL savemode, char *drawer, char *iconname);

struct Hook edithook={{NULL, NULL}, (HOOKFUNC)editfunc, NULL, NULL};
struct Hook previewhook={{NULL, NULL}, (HOOKFUNC)previewfunc, NULL, NULL};
struct Hook idcmphook={{NULL, NULL}, (HOOKFUNC)idcmpfunc, NULL, NULL};
struct Hook sliderdisphook={{NULL, NULL}, (HOOKFUNC)sliderdispfunc, NULL, NULL};
struct Hook levelhook={{NULL, NULL}, (HOOKFUNC)levelfunc, NULL, NULL};

/* Toolbar images: TBImages: (AISS) when the image is there, else the
   images that come with iconed in PROGDIR:Images/. */
#define TBIMAGES 64
static char tbimages[TBIMAGES][64];
static int tbimagecount;

static const char *TBImage(const char *name)
{
        char *path;
        BPTR lock;
        APTR oldwin;

        path = tbimages[tbimagecount++ % TBIMAGES];
        strcpy(path, "TBImages:");
        strcat(path, name);
        oldwin = IDOS->SetProcWindow((APTR)-1);
        lock = IDOS->Lock(path, SHARED_LOCK);
        IDOS->SetProcWindow(oldwin);
        if (lock != ZERO)
                IDOS->UnLock(lock);
        else
        {
                strcpy(path, "PROGDIR:Images/");
                strcat(path, name);
        }
        return path;
}

char defname[]="Unnamed";
char scrname[]="32BitIconEd";

/* The transparency checkerboard in a box, its squares from the box's
   corner: the colours and square size of the Settings window. */
static void DrawChecker(struct RastPort *rp, int32 x0, int32 y0, int32 w, int32 h)
{
    int32 n = g_uicol.checksize, x, y;
    uint32 *buf;

    if (w <= 0 || h <= 0)
        return;
    /* In one go: small squares would be many fills. */
    if ((buf = (uint32 *)malloc(w * h * 4)) != NULL)
    {
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                buf[y * w + x] = 0xFF000000 | g_uicol.rgb[((x / n) ^ (y / n)) & 1 ? UIC_CHECKDARK : UIC_CHECKLIGHT];
        IGraphics->BltBitMapTags(
            BLITA_Source, buf,
            BLITA_SrcType, BLITT_ARGB32,
            BLITA_SrcBytesPerRow, w * 4,
            BLITA_Dest, rp,
            BLITA_DestType, BLITT_RASTPORT,
            BLITA_DestX, x0,
            BLITA_DestY, y0,
            BLITA_Width, w,
            BLITA_Height, h,
        TAG_DONE);
        free(buf);
        return;
    }
    for (y = 0; y < h; y += n)
        for (x = 0; x < w; x += n)
        {
            IGraphics->SetRPAttrs(rp, RPTAG_APenColor,
                0xFF000000 | g_uicol.rgb[((x / n) ^ (y / n)) & 1 ? UIC_CHECKDARK : UIC_CHECKLIGHT], TAG_DONE);
            IGraphics->RectFill(rp, x0 + x, y0 + y, x0 + min(x + n, w) - 1, y0 + min(y + n, h) - 1);
        }
}

/* The grid's colour (Settings): the screen's dark edge pen by default. */
static void GridPen(struct RastPort *rp)
{
    if (g_uicol.rgb[UIC_GRID] == UIC_SCREENPEN)
        IGraphics->SetAPen(rp, UIPen(SHADOWPEN));
    else
        IGraphics->SetRPAttrs(rp, RPTAG_APenColor, 0xFF000000 | g_uicol.rgb[UIC_GRID], TAG_DONE);
}


extern uint32 colortable[256];
struct BitMap *g_friendbm;


char drawer[1024]="", wintitle[256];

ULONG levelfunc(struct Hook *hook, APTR slider, struct TagItem *tags)
{
        struct TagItem *tag;

        if ((tag = IUtility->FindTagItem(SLIDER_Level, tags)) != NULL)
                return tag->ti_Data;
        return 0;
};

ULONG sliderdispfunc(struct Hook *hook, APTR slider, struct TagItem *tags)
{
        struct TagItem *tag, *leveltag;
        ULONG triplet[3];
        CGUI *gui;
        struct ColorWheelRGB rgb;
        struct ColorWheelHSB hsb;
        int i;

        if ((gui = (CGUI *)hook->h_Data) == NULL)
                return 0;
        if ((tag = IUtility->FindTagItem(GA_ID, tags)) != NULL)
        {
                /* Only the sliders in use: the main window's are left
                   behind while the colour window is open. */
                if (tag->ti_Data >= GADID_RED && tag->ti_Data <= GADID_ALPHA &&
                    !gui->IsColourGadget(tag->ti_Data, slider))
                        return 0;
                if ((leveltag = IUtility->FindTagItem(SLIDER_Level, tags)) != NULL)
                {
                        if (tag->ti_Data == GADID_RED)
                        {
                                gui->SetRedComponent(leveltag->ti_Data);
                                gui->UpdateColor();
                                if ((tag = IUtility->FindTagItem(GA_UserInput, tags)) != NULL)
                                {
                                        if (tag->ti_Data)
                                        {
                                                gui->UpdateColorWheel();
                                        }
                                }
                                gui->RefreshPalette();
                        }
                        else if (tag->ti_Data == GADID_GREEN)
                        {
                                gui->SetGreenComponent(leveltag->ti_Data);
                                gui->UpdateColor();
                                if ((tag = IUtility->FindTagItem(GA_UserInput, tags)) != NULL)
                                {
                                        if (tag->ti_Data)
                                        {
                                                gui->UpdateColorWheel();
                                        }
                                }
                                gui->RefreshPalette();
                        }
                        else if (tag->ti_Data == GADID_BLUE)
                        {
                                gui->SetBlueComponent(leveltag->ti_Data);
                                gui->UpdateColor();
                                if ((tag = IUtility->FindTagItem(GA_UserInput, tags)) != NULL)
                                {
                                        if (tag->ti_Data)
                                        {
                                                gui->UpdateColorWheel();
                                        }
                                }
                                gui->RefreshPalette();
                        }
                        else if (tag->ti_Data == GADID_ALPHA)
                                gui->SetAlphaComponent(leveltag->ti_Data);
                }
        }
        return 0;
}

void CGUI :: UpdateColor()
{
    IGraphics->SetRGB32(&m_s->ViewPort, m_pens[m_activepen], ((m_red & 0xF0) << 24) | ((m_red & 0xF) * 0x1111111), ((m_green & 0xF0) << 24) | ((m_green & 0xF) * 0x1111111), ((m_blue & 0xF0) << 24) | ((m_blue & 0xF) * 0x1111111));
}

void CGUI :: UpdateColorSliders()
{
        struct ColorWheelHSB hsb;
        struct ColorWheelRGB rgb;
        struct Window *win;

        IIntuition->GetAttr(WHEEL_HSB, (Object *)m_cg[GADID_COLORWHEEL], (uint32 *)&hsb);
        IIntuition->GetAttr(WINDOW_Window, m_cwin != NULL ? m_cwin : m_win, (uint32 *)&win);
        IColorWheel->ConvertHSBToRGB(&hsb, &rgb);
        IIntuition->SetGadgetAttrs((struct Gadget *)m_cg[GADID_RED], win, NULL, SLIDER_Level, rgb.cw_Red >> 24, TAG_DONE);
        IIntuition->SetGadgetAttrs((struct Gadget *)m_cg[GADID_GREEN], win, NULL, SLIDER_Level, rgb.cw_Green >> 24, TAG_DONE);
        IIntuition->SetGadgetAttrs((struct Gadget *)m_cg[GADID_BLUE], win, NULL, SLIDER_Level, rgb.cw_Blue >> 24, TAG_DONE);
        IIntuition->SetGadgetAttrs((struct Gadget *)m_cg[GADID_ALPHA], win, NULL, SLIDER_Level, m_alpha, TAG_DONE);
        /*
        for (int i = 0; i < 4; i++)
        {
                hsb.cw_Brightness = 0xffffffff - ((0xffffffff / 4) * i);
                IColorWheel->ConvertHSBToRGB(&hsb,&rgb);
                IGraphics->SetRGB32(&m_screen->ViewPort, m_gradpens[i], rgb.cw_Red, rgb.cw_Green, rgb.cw_Blue);
        }
    IIntuition->RefreshGList((struct Gadget *)m_cg[GAD_GRADIENT], m_win, NULL, 1);
    */
}

void CGUI :: UpdateColorWheel()
{
    struct Window *win;

    IIntuition->GetAttr(WINDOW_Window, m_cwin != NULL ? m_cwin : m_win, (uint32 *)&win);
    IIntuition->SetGadgetAttrs((struct Gadget *)m_cg[GADID_COLORWHEEL], win, NULL, WHEEL_Red, ((m_red & 0xF0) << 24) | ((m_red & 0xF) * 0x1111111), WHEEL_Green, ((m_green & 0xF0) << 24) | ((m_green & 0xF) * 0x1111111), WHEEL_Blue, ((m_blue & 0xF0) << 24) | ((m_blue & 0xF) * 0x1111111));
        //LoadGradientColors();
}

void CGUI :: RefreshPalette()
{
    struct Window *win;

    IIntuition->GetAttr(WINDOW_Window, m_cwin != NULL ? m_cwin : m_win, (uint32 *)&win);
    IIntuition->RefreshGList((struct Gadget *)m_cg[GADID_PALETTE], win, NULL, 1);
}

/* Makes palette entry `pen` the current colour. */
void CGUI :: SelectPen(int pen)
{
    uint32 triplet[3];

    m_activepen = pen;
    IGraphics->GetRGB32(m_s->ViewPort.ColorMap, m_pens[m_activepen], 1, triplet);
    SetRedComponent(triplet[0] >> 24);
    SetGreenComponent(triplet[1] >> 24);
    SetBlueComponent(triplet[2] >> 24);
    UpdateColorWheel();
    UpdateColorSliders();
}

/* Shows the current colour in the colour gadgets in use. */
void CGUI :: SyncColors()
{
    struct Window *win;

    IIntuition->GetAttr(WINDOW_Window, m_cwin != NULL ? m_cwin : m_win, (uint32 *)&win);
    IIntuition->SetGadgetAttrs((struct Gadget *)m_cg[GADID_PALETTE], win, NULL, PALETTE_Colour, m_activepen, TAG_DONE);
    UpdateColorWheel();
    IIntuition->SetGadgetAttrs((struct Gadget *)m_cg[GADID_RED], win, NULL, SLIDER_Level, m_red, TAG_DONE);
    IIntuition->SetGadgetAttrs((struct Gadget *)m_cg[GADID_GREEN], win, NULL, SLIDER_Level, m_green, TAG_DONE);
    IIntuition->SetGadgetAttrs((struct Gadget *)m_cg[GADID_BLUE], win, NULL, SLIDER_Level, m_blue, TAG_DONE);
    IIntuition->SetGadgetAttrs((struct Gadget *)m_cg[GADID_ALPHA], win, NULL, SLIDER_Level, m_alpha, TAG_DONE);
    RefreshPalette();
}

/* The colour window's wheel and brightness bar update its sliders. */
static ULONG colidcmpfunc(struct Hook *hook, APTR window, struct IntuiMessage *msg)
{
    struct TagItem *tag;
    CGUI *gui = (CGUI *)hook->h_Data;

    if (msg->Class != IDCMP_IDCMPUPDATE || gui == NULL)
        return 0;
    if ((tag = IUtility->FindTagItem(GA_ID, (struct TagItem *)msg->IAddress)) != NULL &&
        (tag->ti_Data == GADID_COLORWHEEL || tag->ti_Data == GADID_GRADIENT) &&
        IUtility->GetTagData(GA_UserInput, FALSE, (struct TagItem *)msg->IAddress))
        gui->UpdateColorSliders();
    return 0;
}

#define GADID_COLCLOSE GADID_NUMGADS

/* A window with the same colour gadgets as the main window, for choosing
   the current colour; the main window shows the result. refwin (the
   window that opened it) is kept refreshed meanwhile. TRUE when it could
   be opened. */
BOOL CGUI :: ColourWindow(Object *refwin)
{
    struct Gadget *cg[GADID_NUMGADS];
    struct Hook colhook = {{NULL, NULL}, (HOOKFUNC)colidcmpfunc, NULL, NULL};
    struct Window *refw, *win;
    Object *colwin;
    uint32 sigmask, result, othersig = 0;
    uint16 code;
    BOOL done = FALSE;

    memset(cg, 0, sizeof(cg));
    colhook.h_Data = this;
    IIntuition->GetAttr(WINDOW_Window, refwin, (uint32 *)&refw);
    colwin = WindowObject,
        WA_Title, "Colour",
        WA_ScreenTitle, "32BitIconEd",
        ScreenTag(), m_s,
        WA_CloseGadget, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar, TRUE,
        WA_SizeGadget, TRUE,
        WA_Activate, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_IDCMPUPDATE,
        WINDOW_IDCMPHook, &colhook,
        WINDOW_IDCMPHookBits, IDCMP_IDCMPUPDATE,
        WINDOW_RefWindow, refw,
        WINDOW_Position, WPOS_CENTERWINDOW,
        WINDOW_Layout, VGroupObject,
            LAYOUT_AddChild, CreateColors(cg),
            CHILD_MinHeight, 110,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, SpaceObject, EndObject,
                LAYOUT_AddChild, ButtonObject,
                    GA_ID, GADID_COLCLOSE,
                    GA_RelVerify, TRUE,
                    GA_Text, "_Close",
                EndObject,
                CHILD_WeightedWidth, 0,
            EndObject,
            CHILD_WeightedHeight, 0,
        EndObject,
    EndObject;
    if (colwin == NULL || (win = (struct Window *)IIntuition->IDoMethod(colwin, WM_OPEN)) == NULL)
    {
        if (colwin != NULL)
            IIntuition->DisposeObject(colwin);
        return FALSE;
    }
    IIntuition->SetGadgetAttrs(cg[GADID_COLORWHEEL], win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
    IIntuition->SetGadgetAttrs(cg[GADID_GRADIENT], win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
    IIntuition->SetAttrs(refwin, WA_BusyPointer, TRUE, TAG_DONE);
    Block(TRUE);
    m_cg = cg;
    m_cwin = colwin;
    IIntuition->GetAttr(WINDOW_SigMask, colwin, &sigmask);
    IIntuition->GetAttr(WINDOW_SigMask, refwin, &othersig);
    while (!done)
    {
        IExec->Wait(sigmask | othersig | m_sigmask);
        /* Keep the other windows' messages flowing (refreshes). */
        DrainBlocked(colwin);
        while (refwin != m_win && IIntuition->IDoMethod(refwin, WM_HANDLEINPUT, &code) != WMHI_LASTMSG)
            ;
        while ((result = IIntuition->IDoMethod(colwin, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG)
        {
            switch (result & WMHI_CLASSMASK)
            {
            case WMHI_CLOSEWINDOW:
                done = TRUE;
                break;
            case WMHI_GADGETUP:
                if ((result & WMHI_GADGETMASK) == GADID_PALETTE)
                    SelectPen(code);
                else if ((result & WMHI_GADGETMASK) == GADID_COLCLOSE)
                    done = TRUE;
                break;
            }
        }
    }
    m_cg = m_gad;
    m_cwin = NULL;
    IIntuition->DisposeObject(colwin);
    IIntuition->SetAttrs(refwin, WA_BusyPointer, FALSE, TAG_DONE);
    Block(FALSE);
    SyncColors();
    return TRUE;
}

/* The Colour window over the main window for another colour than the
   current one: the current colour and the palette are as they were
   afterwards. TRUE when it could be opened. */
BOOL CGUI :: OtherColour(uint32 *col)
{
    uint32 pal[COLORS][3];
    int i, pen = m_activepen, red = m_red, green = m_green, blue = m_blue, alpha = m_alpha;
    BOOL ok;

    for (i = 0; i < COLORS; i++)
        IGraphics->GetRGB32(m_s->ViewPort.ColorMap, m_pens[i], 1, pal[i]);
    /* The window starts with it: with the palette's entry of that colour,
       or for now in the current one's place. */
    for (i = 0; i < COLORS; i++)
        if ((pal[i][0] >> 24) == ((*col >> 16) & 0xFF) && (pal[i][1] >> 24) == ((*col >> 8) & 0xFF) &&
            (pal[i][2] >> 24) == (*col & 0xFF))
            break;
    m_activepen = i < COLORS ? i : pen;
    SetRedComponent((*col >> 16) & 0xFF);
    SetGreenComponent((*col >> 8) & 0xFF);
    SetBlueComponent(*col & 0xFF);
    SetAlphaComponent(*col >> 24);
    UpdateColor();
    if ((ok = ColourWindow(m_win)))
        *col = (uint32)(m_alpha & 0xFF) << 24 | (uint32)(m_red & 0xFF) << 16 | (uint32)(m_green & 0xFF) << 8 |
            (uint32)(m_blue & 0xFF);
    for (i = 0; i < COLORS; i++)
        IGraphics->SetRGB32(&m_s->ViewPort, m_pens[i], pal[i][0], pal[i][1], pal[i][2]);
    m_activepen = pen;
    SetRedComponent(red);
    SetGreenComponent(green);
    SetBlueComponent(blue);
    SetAlphaComponent(alpha);
    SyncColors();
    return ok;
}

/* While painting on a layer with effects, they are worked out at most
   this often (milliseconds); the moves in between show the stroke a
   moment later. */
#define FX_REDRAW_MS 40.0

static BOOL fxflushing = FALSE;     /* FxFlush's redraw: marked already */

/* Milliseconds, for the effects' pace while painting. */
static double FxNow()
{
    struct timeval tv;

    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}

/* The outline of a selection that is not a rectangle, along the pixels'
   edges, for the pixels x0, y0 - x1, y1 of the image: black and white
   dashes by their place in the view. Put together in memory: a Magic
   wand's selection can have an edge at every pixel. */
static void DrawSelEdge(struct BitMap *bm, const struct SelArea *a, int32 x0, int32 y0, int32 x1, int32 y1,
    int32 xoffset, int32 yoffset, int32 scale, int32 maxx, int32 maxy)
{
    static const int8 dx[4] = {0, 0, -1, 1}, dy[4] = {-1, 1, 0, 0};
    int32 left = (x0 - xoffset) * scale, top = (y0 - yoffset) * scale, x, y, d, i;
    int32 w = min((x1 + 1 - xoffset) * scale - 1, maxx) - left + 1, h = min((y1 + 1 - yoffset) * scale - 1, maxy) - top + 1;
    uint32 *buf;

    if (w <= 0 || h <= 0 || (buf = (uint32 *)calloc(w * h, 4)) == NULL)
        return;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++)
        {
            if (!SelHas(a, x, y))
                continue;
            for (d = 0; d < 4; d++)
            {
                if (SelHas(a, x + dx[d], y + dy[d]))
                    continue;
                for (i = 0; i < scale; i++)
                {
                    int32 px = (x - x0) * scale + (dy[d] ? i : dx[d] > 0 ? scale - 1 : 0);
                    int32 py = (y - y0) * scale + (dx[d] ? i : dy[d] > 0 ? scale - 1 : 0);

                    if (px < w && py < h)
                        buf[py * w + px] = ((left + px + top + py) / 4) & 1 ? 0xFFFFFFFF : 0xFF000000;
                }
            }
        }
    IGraphics->BltBitMapTags(
        BLITA_Source, buf,
        BLITA_SrcType, BLITT_ARGB32,
        BLITA_SrcBytesPerRow, w * 4,
        BLITA_Dest, bm,
        BLITA_DestType, BLITT_BITMAP,
        BLITA_DestX, left,
        BLITA_DestY, top,
        BLITA_Width, w,
        BLITA_Height, h,
        BLITA_UseSrcAlpha, TRUE,
    TAG_DONE);
    free(buf);
}

/* The part of the view a stroke left without its effects, shown with
   them (on release). */
void CGUI :: FxFlush()
{
    if (m_fxpendset && m_proj != NULL)
    {
        int32 b[4] = {m_fxpend[0], m_fxpend[1], m_fxpend[2], m_fxpend[3]};

        m_fxpendset = FALSE;
        if (b[2] > (int32)m_proj->GetWidth() - 1) b[2] = (int32)m_proj->GetWidth() - 1;
        if (b[3] > (int32)m_proj->GetHeight() - 1) b[3] = (int32)m_proj->GetHeight() - 1;
        if (b[0] > b[2] || b[1] > b[3])
            return;
        m_fxlast = 0.0;
        /* Already grown by the reach, and marked in the layer. */
        fxflushing = TRUE;
        RedrawIconPart(b[0], b[1], b[2], b[3]);
        fxflushing = FALSE;
    }
}

void CGUI :: RedrawIconPart(int32 x1, int32 y1, int32 x2, int32 y2)
{
    BOOL fxwork = FALSE;
    struct IBox *box;
    struct BitMap *bm, *bm2, *friendbm;
    struct RastPort rp;
    int32 width, height, x, y;
    struct Window *win;
    struct BitScaleArgs bsa;
    struct RenderInfo ri={NULL, 256, 0, RGBFB_CLUT};

    IIntuition->GetAttr(SPACE_AreaBox, (Object *)m_spacegad, (uint32 *)&box);
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    if (m_alphamode == 0 && m_proj->GetNumLayers() > 0 && !fxflushing)
    {
        /* A layer with effects: its look is worked out again, and the
           part shown again grows by how far the effects reach. */
        const struct LayerFx *f = m_proj->GetLayerFx(m_proj->GetCurLayer(), m_state);

        if (LayerFxActive(f))
        {
            int r = LayerFxReach(f);
            double now = FxNow();
            int32 part[4] = {x1, y1, x2, y2};

            m_proj->FxDirtyRect(m_proj->GetCurLayer(), m_state, x1, y1, x2, y2);
            x1 = x1 - r < 0 ? 0 : x1 - r;
            y1 = y1 - r < 0 ? 0 : y1 - r;
            x2 = x2 + r > (int32)m_proj->GetWidth() - 1 ? (int32)m_proj->GetWidth() - 1 : x2 + r;
            y2 = y2 + r > (int32)m_proj->GetHeight() - 1 ? (int32)m_proj->GetHeight() - 1 : y2 + r;
            if (now - m_fxlast < FX_REDRAW_MS)
            {
                /* Faster than the effects: shown without working them
                   out, and remembered for the next time or the release. */
                if (!m_fxpendset)
                {
                    m_fxpend[0] = x1; m_fxpend[1] = y1; m_fxpend[2] = x2; m_fxpend[3] = y2;
                    m_fxpendset = TRUE;
                }
                else
                {
                    if (x1 < m_fxpend[0]) m_fxpend[0] = x1;
                    if (y1 < m_fxpend[1]) m_fxpend[1] = y1;
                    if (x2 > m_fxpend[2]) m_fxpend[2] = x2;
                    if (y2 > m_fxpend[3]) m_fxpend[3] = y2;
                }
                m_proj->SetFxDefer(TRUE);
                /* Nothing else has changed: with a gloss the reach is
                   the whole icon, slow to draw at every step. */
                x1 = part[0]; y1 = part[1]; x2 = part[2]; y2 = part[3];
            }
            else
            {
                /* Worked out now: the parts left before are shown too. */
                if (m_fxpendset)
                {
                    if (m_fxpend[0] < x1) x1 = m_fxpend[0];
                    if (m_fxpend[1] < y1) y1 = m_fxpend[1];
                    if (m_fxpend[2] > x2) x2 = m_fxpend[2];
                    if (m_fxpend[3] > y2) y2 = m_fxpend[3];
                    m_fxpendset = FALSE;
                }
                fxwork = TRUE;
            }
        }
    }
    if (m_alphamode == 0)
        friendbm = m_proj->GetViewBitMap(m_state, x1, y1, x2, y2);
    else
        friendbm = m_proj->GetAlphaBitMap(m_state);
    m_proj->SetFxDefer(FALSE);
    if (fxwork)
        m_fxlast = FxNow();
    /* Only what the view shows is scaled: all of a large icon is slow. */
    if (x1 < (int32)m_xoffset) x1 = (int32)m_xoffset;
    if (y1 < (int32)m_yoffset) y1 = (int32)m_yoffset;
    if (x2 > (int32)m_xoffset + (int32)(box->Width / m_scale) - 1) x2 = (int32)m_xoffset + (int32)(box->Width / m_scale) - 1;
    if (y2 > (int32)m_yoffset + (int32)(box->Height / m_scale) - 1) y2 = (int32)m_yoffset + (int32)(box->Height / m_scale) - 1;
    if (x1 > x2 || y1 > y2)
        return;
    width = x2 - x1 + 1;
    height = y2 - y1 + 1;
    if ((bm = IGraphics->AllocBitMap(width, height, 32, BMF_CLEAR, g_friendbm)) == NULL)
        return;
    if ((bm2 = IGraphics->AllocBitMap(width * m_scale, height * m_scale, 32, 0, g_friendbm)) == NULL)
    {
        IGraphics->FreeBitMap(bm);
        return;
    }
    IGraphics->InitRastPort(&rp);
    /*
    ri.Memory = malloc(256 * 256);
    rp.BitMap = friendbm;
    IP96->p96ReadPixelArray(&ri, x1, y1, &rp, x1, y1, width, height);
    */
    rp.BitMap = bm;
    /*
    IGraphics->SetAPen(&rp, 255);
    IGraphics->SetBPen(&rp, 254);
    IGraphics->SetDrMd(&rp, JAM2);
    SetAfPt(&rp, areapt, 3);
    IGraphics->RectFill(&rp, 0, 0, width - 1, height - 1);
    */
    IGraphics->BltBitMapTags(
        BLITA_SrcX, x1,
        BLITA_SrcY, y1,
        BLITA_DestX, 0,
        BLITA_DestY, 0,
        BLITA_Source, friendbm,
        BLITA_SrcType, BLITT_BITMAP,
        BLITA_Dest, bm,
        BLITA_DestType, BLITT_BITMAP,
        BLITA_Width, width,
        BLITA_Height, height,
        BLITA_UseSrcAlpha, (m_alphamode == 0)?(TRUE):(FALSE),
        //BLITA_AlphaMask, (m_alphamode == 0)?(ri.Memory):(NULL),
        //BLITA_CLUT, (m_alphamode == 0)?(NULL):(colortable),
    TAG_DONE);
    bsa.bsa_SrcX = 0;
    bsa.bsa_SrcY = 0;
    bsa.bsa_DestX = 0;
    bsa.bsa_DestY = 0;
    bsa.bsa_SrcWidth = width;
    bsa.bsa_SrcHeight = height;
    bsa.bsa_XSrcFactor = 1;
    bsa.bsa_XDestFactor = m_scale;
    bsa.bsa_YSrcFactor = 1;
    bsa.bsa_YDestFactor = m_scale;
    bsa.bsa_SrcBitMap = bm;
    bsa.bsa_DestBitMap = bm2;
    bsa.bsa_Flags = 0;
    IGraphics->BitMapScale(&bsa);
    if (m_grid)
    {
        rp.BitMap = bm2;
        GridPen(&rp);
        for (x = 0; x < width; x++)
        {
            IGraphics->Move(&rp, ((x + 1) * m_scale) - 1, 0);
            IGraphics->Draw(&rp, ((x + 1) * m_scale) - 1, (height * m_scale) - 1);
        }
        for (y = 0; y < height; y++)
        {
            IGraphics->Move(&rp, 0, ((y + 1) * m_scale) - 1);
            IGraphics->Draw(&rp, (width * m_scale) - 1, ((y + 1) * m_scale) - 1);
        }
    }
    if (!m_proj->IsImage())
        DrawSymLines(bm2, x1 * m_scale, y1 * m_scale, width * m_scale, height * m_scale, FALSE);
    IGraphics->BltBitMapTags(
        BLITA_SrcX, 0,
        BLITA_SrcY, 0,
        BLITA_DestX, box->Left + ((x1 - (int32)m_xoffset) * m_scale),
        BLITA_DestY, box->Top + ((y1 - (int32)m_yoffset) * m_scale),
        BLITA_Source, bm2,
        BLITA_SrcType, BLITT_BITMAP,
        BLITA_Dest, win->RPort,
        BLITA_DestType, BLITT_RASTPORT,
        BLITA_Width, width * m_scale,
        BLITA_Height, height * m_scale,
    TAG_DONE);
    IGraphics->FreeBitMap(bm);
    IGraphics->FreeBitMap(bm2);
    DrawCoords(win->RPort, FALSE);
    //free(ri.Memory);
}

ULONG editfunc(struct Hook *hook, APTR space, struct gpRender *gpr)
{
    CGUI *gui;
    CProject *proj;
    struct IBox *box;
    struct BitMap *bm, *bm2, *friendbm;
    struct RastPort rp;
    int scale;
    struct BitScaleArgs bsa;
    int32 xoffset, yoffset;
    int x, y;
    int alphamode;

    if ((gui = (CGUI *)hook->h_Data) == NULL)
        return 0;
    gui->PreviewLost();
    if ((proj = gui->GetProject()) == NULL)
    {
        /* No icon open: "No icon loaded" in the middle. */
        static const char text[] = "No icon loaded";
        struct RastPort *rport = gpr->gpr_RPort;
        int32 len;

        IIntuition->GetAttr(SPACE_AreaBox, (Object *)space, (uint32 *)&box);
        IGraphics->SetAPen(rport, UIPen(BACKGROUNDPEN));
        IGraphics->RectFill(rport, box->Left, box->Top, box->Left + box->Width - 1, box->Top + box->Height - 1);
        IGraphics->SetAPen(rport, UIPen(TEXTPEN));
        IGraphics->SetDrMd(rport, JAM1);
        len = IGraphics->TextLength(rport, text, sizeof(text) - 1);
        IGraphics->Move(rport, box->Left + (box->Width - len) / 2,
            box->Top + (box->Height - rport->TxHeight) / 2 + rport->TxBaseline);
        IGraphics->Text(rport, text, sizeof(text) - 1);
        return 0;
    }
    IIntuition->GetAttr(SPACE_AreaBox, (Object *)space, (uint32 *)&box);
    /* A picture has no alpha view: always shown as it looks. */
    if ((alphamode = proj->IsImage() ? 0 : gui->GetAlphaMode()) == 0)
        friendbm = proj->GetViewBitMap(gui->GetState());
    else
        friendbm = proj->GetAlphaBitMap(gui->GetState());
    if ((bm = IGraphics->AllocBitMap(box->Width, box->Height, 32, BMF_CLEAR, g_friendbm)) == NULL)
        return 0;
    scale = gui->GetScale();
    gui->GetOffsets(&xoffset, &yoffset);
    IGraphics->InitRastPort(&rp);
    {
        /* The part of the icon that is in the view, wherever the icon is. */
        int32 vw = box->Width / scale, vh = box->Height / scale;
        int32 iw = proj->GetWidth(), ih = proj->GetHeight();
        int32 ix0 = max(0, xoffset), iy0 = max(0, yoffset);
        int32 ix1 = min(iw, xoffset + vw), iy1 = min(ih, yoffset + vh);
        int32 w = ix1 - ix0, h = iy1 - iy0;
        int32 dx = (ix0 - xoffset) * scale, dy = (iy0 - yoffset) * scale;
        int32 l, t, r, b;

        if (w > 0 && h > 0 && (bm2 = IGraphics->AllocBitMap(w, h, 32, BMF_CLEAR, g_friendbm)) != NULL)
        {
            IGraphics->BltBitMapTags(
                BLITA_SrcX, ix0,
                BLITA_SrcY, iy0,
                BLITA_DestX, 0,
                BLITA_DestY, 0,
                BLITA_Source, friendbm,
                BLITA_SrcType, BLITT_BITMAP,
                BLITA_Dest, bm2,
                BLITA_DestType, BLITT_BITMAP,
                BLITA_Width, w,
                BLITA_Height, h,
                BLITA_UseSrcAlpha, (alphamode == 0)?(TRUE):(FALSE),
            TAG_DONE);
            bsa.bsa_SrcX = 0;
            bsa.bsa_SrcY = 0;
            bsa.bsa_DestX = dx;
            bsa.bsa_DestY = dy;
            bsa.bsa_SrcWidth = w;
            bsa.bsa_SrcHeight = h;
            bsa.bsa_XSrcFactor = 1;
            bsa.bsa_XDestFactor = scale;
            bsa.bsa_YSrcFactor = 1;
            bsa.bsa_YDestFactor = scale;
            bsa.bsa_SrcBitMap = bm2;
            bsa.bsa_DestBitMap = bm;
            bsa.bsa_Flags = 0;
            IGraphics->BitMapScale(&bsa);
            IGraphics->FreeBitMap(bm2);
            rp.BitMap = bm;
            GridPen(&rp);
            /* Below 4x the grid would hide the picture. */
            if (gui->GetGrid() && scale >= 4)
            {
                for (x = 0; x < w; x++)
                {
                    IGraphics->Move(&rp, dx + ((x + 1) * scale) - 1, dy);
                    IGraphics->Draw(&rp, dx + ((x + 1) * scale) - 1, dy + h * scale - 1);
                }
                for (y = 0; y < h; y++)
                {
                    IGraphics->Move(&rp, dx, dy + ((y + 1) * scale) - 1);
                    IGraphics->Draw(&rp, dx + w * scale - 1, dy + ((y + 1) * scale) - 1);
                }
            }
        }
        /* A frame around the icon, so its edges show in the view. */
        rp.BitMap = bm;
        IGraphics->SetAPen(&rp, UIPen(TEXTPEN));
        l = -xoffset * scale - 1;
        t = -yoffset * scale - 1;
        r = (iw - xoffset) * scale;
        b = (ih - yoffset) * scale;
        if (gui->GetGrid() && scale >= 4)
        {
            r--;            /* on the last grid line */
            b--;
        }
        {
            int32 maxx = box->Width - 1, maxy = box->Height - 1;
            int32 cl = max(l, 0), ct = max(t, 0), cr = min(r, maxx), cb = min(b, maxy);
            if (cl <= cr && ct <= cb)
            {
                if (t >= 0) { IGraphics->Move(&rp, cl, t); IGraphics->Draw(&rp, cr, t); }
                if (b <= maxy) { IGraphics->Move(&rp, cl, b); IGraphics->Draw(&rp, cr, b); }
                if (l >= 0) { IGraphics->Move(&rp, l, ct); IGraphics->Draw(&rp, l, cb); }
                if (r <= maxx) { IGraphics->Move(&rp, r, ct); IGraphics->Draw(&rp, r, cb); }
            }
        }
    }
    {
        /* The selection: a dashed frame around the selected pixels. */
        int32 sx0, sy0, sx1, sy1;
        BOOL some = gui->GetSelection(&sx0, &sy0, &sx1, &sy1);
        if (some && gui->GetSelArea()->mask != NULL)
        {
            DrawSelEdge(bm, gui->GetSelArea(), max(sx0, (int32)xoffset), max(sy0, (int32)yoffset),
                min(sx1, (int32)xoffset + box->Width / scale), min(sy1, (int32)yoffset + box->Height / scale),
                xoffset, yoffset, scale, box->Width - 1, box->Height - 1);
        }
        else if (some)
        {
            int32 l = (sx0 - (int32)xoffset) * scale, t = (sy0 - (int32)yoffset) * scale;
            int32 r = (sx1 + 1 - (int32)xoffset) * scale - 1, b = (sy1 + 1 - (int32)yoffset) * scale - 1;
            int32 maxx = box->Width - 1, maxy = box->Height - 1;
            rp.BitMap = bm;
            IGraphics->SetRPAttrs(&rp, RPTAG_APenColor, 0xFF000000, RPTAG_BPenColor, 0xFFFFFFFF, TAG_DONE);
            IGraphics->SetDrMd(&rp, JAM2);
            SetDrPt(&rp, 0xF0F0);
            if (l <= maxx && t <= maxy && r >= 0 && b >= 0)
            {
                int32 cl = max(l, 0), ct = max(t, 0), cr = min(r, maxx), cb = min(b, maxy);
                if (t >= 0) { IGraphics->Move(&rp, cl, t); IGraphics->Draw(&rp, cr, t); }
                if (b <= maxy) { IGraphics->Move(&rp, cl, b); IGraphics->Draw(&rp, cr, b); }
                if (l >= 0) { IGraphics->Move(&rp, l, ct); IGraphics->Draw(&rp, l, cb); }
                if (r <= maxx) { IGraphics->Move(&rp, r, ct); IGraphics->Draw(&rp, r, cb); }
            }
            SetDrPt(&rp, 0xFFFF);
        }
    }
    if (!proj->IsImage())
        gui->DrawSymLines(bm, xoffset * scale, yoffset * scale, box->Width, box->Height, TRUE);
    IGraphics->BltBitMapTags(
        BLITA_SrcX, 0,
        BLITA_SrcY, 0,
        BLITA_DestX, box->Left,
        BLITA_DestY, box->Top,
        BLITA_Source, bm,
        BLITA_SrcType, BLITT_BITMAP,
        BLITA_Dest, gpr->gpr_RPort,
        BLITA_DestType, BLITT_RASTPORT,
        BLITA_Width, box->Width,
        BLITA_Height, box->Height,
    TAG_DONE);
    IGraphics->FreeBitMap(bm);
    gui->DrawCoords(gpr->gpr_RPort, TRUE);
    return 0;
}

/* One preview square (GADID_PREVIEW0: normal image, GADID_PREVIEW1:
   selected image), the image centred in it. While the mouse button is
   held on it, it shows the other image. */
ULONG previewfunc(struct Hook *hook, APTR space, struct gpRender *gpr)
{
    CGUI *gui;
    CProject *proj;
    struct IBox *box;
    uint32 width, height, ox, oy, iw, ih;
    struct BitMap *bm2, *friendbm;
    struct RastPort rp;
    int state;

    if ((gui = (CGUI *)hook->h_Data) == NULL)
        return 0;
    IIntuition->GetAttr(SPACE_AreaBox, (Object *)space, (uint32 *)&box);
    if ((proj = gui->GetProject()) == NULL)
    {
        IGraphics->SetAPen(gpr->gpr_RPort, UIPen(BACKGROUNDPEN));
        IGraphics->RectFill(gpr->gpr_RPort, box->Left, box->Top, box->Left + box->Width - 1, box->Top + box->Height - 1);
        return 0;
    }
    state = (((struct Gadget *)space)->GadgetID == GADID_PREVIEW1) ? 1 : 0;
    if (proj->IsImage())
    {
        /* A picture has one image: its top left corner in the first. */
        if (state == 1)
        {
            IGraphics->SetAPen(gpr->gpr_RPort, UIPen(BACKGROUNDPEN));
            IGraphics->RectFill(gpr->gpr_RPort, box->Left, box->Top, box->Left + box->Width - 1, box->Top + box->Height - 1);
            return 0;
        }
    }
    else if (gui->GetPreviewFlip() == state)
        state ^= 1;
    friendbm = proj->GetViewBitMap(state);
    width = box->Width;
    height = box->Height;
    iw = (proj->GetWidth() < width) ? proj->GetWidth() : width;
    ih = (proj->GetHeight() < height) ? proj->GetHeight() : height;
    ox = (width - iw) / 2;
    oy = (height - ih) / 2;
    if ((bm2 = IGraphics->AllocBitMap(width, height, 32, BMF_CLEAR, g_friendbm)) == NULL)
        return 0;
    IGraphics->InitRastPort(&rp);
    rp.BitMap = bm2;
    IGraphics->SetAPen(&rp, UIPen(BACKGROUNDPEN));
    IGraphics->RectFill(&rp, 0, 0, width - 1, height - 1);
    /* The background behind the image: Settings/Preview Background. */
    switch (gui->GetPreviewBg())
    {
    case PREVBG_GREY:
    case PREVBG_BLACK:
    case PREVBG_WHITE:
        {
            static const uint32 bgcolors[PREVBG_NUM] = {0, 0xFFAAAAAA, 0xFF000000, 0xFFFFFFFF};

            IGraphics->SetRPAttrs(&rp, RPTAG_APenColor, bgcolors[gui->GetPreviewBg()], TAG_DONE);
            IGraphics->RectFill(&rp, ox, oy, ox + iw - 1, oy + ih - 1);
        }
        break;
    default:
        /* The same colours as everywhere transparency is shown. */
        DrawChecker(&rp, ox, oy, iw, ih);
        break;
    }
    IGraphics->BltBitMapTags(
        BLITA_SrcX, 0,
        BLITA_SrcY, 0,
        BLITA_DestX, ox,
        BLITA_DestY, oy,
        BLITA_Source, friendbm,
        BLITA_SrcType, BLITT_BITMAP,
        BLITA_Dest, bm2,
        BLITA_DestType, BLITT_BITMAP,
        BLITA_Width, iw,
        BLITA_Height, ih,
        BLITA_UseSrcAlpha, TRUE,
    TAG_DONE);
    IGraphics->BltBitMapTags(
        BLITA_SrcX, 0,
        BLITA_SrcY, 0,
        BLITA_DestX, box->Left,
        BLITA_DestY, box->Top,
        BLITA_Source, bm2,
        BLITA_SrcType, BLITT_BITMAP,
        BLITA_Dest, gpr->gpr_RPort,
        BLITA_DestType, BLITT_RASTPORT,
        BLITA_Width, width,
        BLITA_Height, height,
    TAG_DONE);
    IGraphics->FreeBitMap(bm2);
    return 0;
}

ULONG idcmpfunc(struct Hook *hook, APTR window, struct IntuiMessage *msg)
{
    struct TagItem *tags, *tag;
    CGUI *gui;
    struct MyMessage *mymsg;
    int32 mx, my, selected;
    struct IBox *box;

    switch (msg->Class)
    {
    case IDCMP_IDCMPUPDATE:
        if ((gui = (CGUI *)hook->h_Data) == NULL)
            return 0;
        tags = (struct TagItem *)msg->IAddress;
        if ((tag = IUtility->FindTagItem(GA_ID, tags)) != NULL)
        {
            uint32 GA_ID_VALUE = tag->ti_Data;

            switch (GA_ID_VALUE)
            {
            case GADID_VERTPROP:
            case GADID_HORIZPROP:
                if ((mymsg = (struct MyMessage *)IExec->AllocMem(sizeof(struct MyMessage), MEMF_SHARED|MEMF_CLEAR)) != NULL)
                {
                    mymsg->type = MYMSG_REDRAW;
                    IExec->PutMsg(gui->GetMsgPort(), (struct Message *)mymsg);
                }
                break;
            case GADID_SPACE:
                if ((tag = IUtility->FindTagItem(SPACE_MouseX, tags)) != NULL)
                {
                    mx = tag->ti_Data;
                    if ((tag = IUtility->FindTagItem(SPACE_MouseY, tags)) != NULL)
                    {
                        my = tag->ti_Data;
                        if ((tag = IUtility->FindTagItem(GA_Selected, tags)) != NULL)
                        {
                            selected = tag->ti_Data;
                            if ((tag = IUtility->FindTagItem(SPACE_AreaBox, tags)) != NULL)
                            {
                                box = (struct IBox *)tag->ti_Data;
                                if (gui->GetProject() == NULL)
                                    break;
                                gui->Paint(mx, my, selected, box);
                                /* Only whole cells are drawn: the strip
                                   after the last one is off the icon. */
                                gui->UpdateCoords(mx, my, mx >= 0 && my >= 0 &&
                                    mx < box->Width / gui->GetScale() * gui->GetScale() &&
                                    my < box->Height / gui->GetScale() * gui->GetScale());
                                if (!selected)
                                {
                                    if ((mymsg = (struct MyMessage *)IExec->AllocMem(sizeof(struct MyMessage), MEMF_SHARED|MEMF_CLEAR)) != NULL)
                                    {
                                        mymsg->type = MYMSG_REDRAW_PREVIEW;
                                        IExec->PutMsg(gui->GetMsgPort(), (struct Message *)mymsg);
                                    }
                                }
                            }
                        }
                    }
                }
                break;
            case GADID_PREVIEW0:
            case GADID_PREVIEW1:
                /* Held down: the preview shows the other image. Both
                   previews also notify (not selected) when they are
                   redrawn, so only the held one may end the flip. */
                if ((tag = IUtility->FindTagItem(GA_Selected, tags)) != NULL)
                {
                    int which = (GA_ID_VALUE == GADID_PREVIEW1) ? 1 : 0;
                    int flip = tag->ti_Data ? which : (gui->GetPreviewFlip() == which ? -1 : gui->GetPreviewFlip());

                    if (gui->SetPreviewFlip(flip))
                    {
                        if ((mymsg = (struct MyMessage *)IExec->AllocMem(sizeof(struct MyMessage), MEMF_SHARED|MEMF_CLEAR)) != NULL)
                        {
                            mymsg->type = MYMSG_REDRAW_PREVIEW;
                            IExec->PutMsg(gui->GetMsgPort(), (struct Message *)mymsg);
                        }
                    }
                }
                break;
            case GADID_COLORWHEEL:
            case GADID_GRADIENT:
                if ((tag = IUtility->FindTagItem(GA_UserInput, tags)) != NULL)
                {
                        if (tag->ti_Data)
                        {
                                gui->UpdateColorSliders();
                        }
                }
                break;
            }
        }
        break;
    case IDCMP_NEWSIZE:
        if ((gui = (CGUI *)hook->h_Data) == NULL)
            return 0;
        gui->SetProps();
        break;
    case IDCMP_EXTENDEDMOUSE:
        /* Ctrl + mouse wheel over the image zooms in or out. */
        if ((gui = (CGUI *)hook->h_Data) == NULL || msg->Code != IMSGCODE_INTUIWHEELDATA ||
            !(msg->Qualifier & IEQUALIFIER_CONTROL) || gui->GetProject() == NULL)
            return 0;
        {
            struct IntuiWheelData *wd = (struct IntuiWheelData *)msg->IAddress;

            box = NULL;
            IIntuition->GetAttr(SPACE_AreaBox, (Object *)gui->GetSpaceGadget(), (uint32 *)&box);
            if (wd == NULL || wd->WheelY == 0 || box == NULL ||
                msg->MouseX < box->Left || msg->MouseX >= box->Left + box->Width ||
                msg->MouseY < box->Top || msg->MouseY >= box->Top + box->Height)
                return 0;
            if ((mymsg = (struct MyMessage *)IExec->AllocMem(sizeof(struct MyMessage), MEMF_SHARED|MEMF_CLEAR)) != NULL)
            {
                mymsg->type = MYMSG_ZOOM;
                mymsg->value = wd->WheelY < 0 ? 1 : -1;
                IExec->PutMsg(gui->GetMsgPort(), (struct Message *)mymsg);
            }
        }
        break;
    }
    return 0;
}

/* Zooms in (delta > 0) or out by one step. */
void CGUI :: Zoom(int delta)
{
    struct Window *win;
    int scale = m_scale + delta;

    if (m_proj == NULL || scale < (m_proj->IsImage() ? 1 : 6) || scale > 16)
        return;
    m_scale = scale;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    SetProps();
    IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
    UpdateCoords(m_coordvx, m_coordvy, m_coordin);
}

/* The view is larger than the icon: the scrollers have a margin of one
   view around it, so the icon can be anywhere in the view. */
static inline int32 clampi(int32 v, int32 lo, int32 hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void CGUI :: GetOffsets(int32 *xoffset, int32 *yoffset)
{
    uint32 x, y;

    if (m_horizprop == NULL || m_vertprop == NULL)
    {
        *xoffset = 0;
        *yoffset = 0;
        return;
    }
    IIntuition->GetAttr(SCROLLER_Top, (Object *)m_horizprop, &x);
    IIntuition->GetAttr(SCROLLER_Top, (Object *)m_vertprop, &y);
    *xoffset = (int32)x - m_marginx;
    *yoffset = (int32)y - m_marginy;
}

void CGUI :: SetProps()
{
    struct IBox *box;
    struct Window *win;

    if (m_horizprop == NULL || m_vertprop == NULL)
        return;
    IIntuition->GetAttr(SPACE_AreaBox, (Object *)m_spacegad, (uint32 *)&box);
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    if (m_proj == NULL)
    {
        m_marginx = m_marginy = 0;
        IIntuition->SetGadgetAttrs((struct Gadget *)m_horizprop, win, NULL, SCROLLER_Top, 0, SCROLLER_Visible, 1, SCROLLER_Total, 1, TAG_DONE);
        IIntuition->SetGadgetAttrs((struct Gadget *)m_vertprop, win, NULL, SCROLLER_Top, 0, SCROLLER_Visible, 1, SCROLLER_Total, 1, TAG_DONE);
        IIntuition->RefreshGList(m_horizprop, win, NULL, 1);
        IIntuition->RefreshGList(m_vertprop, win, NULL, 1);
        return;
    }
    {
        /* Keep the icon where it is in the view. */
        int32 ox, oy, mx = box->Width / m_scale, my = box->Height / m_scale;
        int32 iw = m_proj->GetWidth(), ih = m_proj->GetHeight();

        GetOffsets(&ox, &oy);
        /* An icon that would be out of view (another tab, a new icon)
           starts at the top left again. */
        if (ox >= iw || ox <= -mx)
            ox = 0;
        if (oy >= ih || oy <= -my)
            oy = 0;
        m_marginx = mx;
        m_marginy = my;
        IIntuition->SetGadgetAttrs((struct Gadget *)m_horizprop, win, NULL, SCROLLER_Total, iw + 2 * mx, SCROLLER_Visible, mx,
            SCROLLER_Top, clampi(ox + mx, 0, iw + mx), TAG_DONE);
        IIntuition->SetGadgetAttrs((struct Gadget *)m_vertprop, win, NULL, SCROLLER_Total, ih + 2 * my, SCROLLER_Visible, my,
            SCROLLER_Top, clampi(oy + my, 0, ih + my), TAG_DONE);
        /* The scrollers do not draw themselves after SetGadgetAttrs. */
        IIntuition->RefreshGList(m_horizprop, win, NULL, 1);
        IIntuition->RefreshGList(m_vertprop, win, NULL, 1);
    }
}

/* ---- Open icons (tabs) ---------------------------------------------------

   Every open icon is a Document. The current one lives in CGUI's own
   members (m_proj, m_undobm, m_undobuffer, m_currentop, m_changed), so the
   paint code needs no changes; m_docs[m_curdoc] is out of date while its
   icon is the current one. StoreDoc() and FetchDoc() move it out and in. */

void MoveList(struct List *from, struct List *to)
{
    struct Node *node;

    IExec->NewList(to);
    while ((node = IExec->RemHead(from)) != NULL)
        IExec->AddTail(to, node);
}

/* The two tools that are drawn corner by corner. */
BOOL CGUI :: PolyTool()
{
    return m_mode == GADID_FILLED_POLYGON || m_mode == GADID_POLYGON;
}

/* An unfinished polygon is dropped, as before 2.0 when the icon changed. */
void CGUI :: EndPolygon()
{
    if (PolyTool())
        RestoreTemp();
}

void CGUI :: MarkChanged()
{
    /* The current layer's pixels may have changed (every change of
       pixels is to the current layer): its effects are worked out again
       when next drawn, which costs only when it has effects. */
    if (m_proj != NULL && m_proj->GetNumLayers() > 0)
        m_proj->FxDirty(m_proj->GetCurLayer());
    MarkEdited();
}

/* A change whose pixels RedrawIconPart has shown (strokes): it marks
   the part of the effects to work out again itself. */
void CGUI :: MarkEdited()
{
    if (!m_changed)
    {
        m_changed = TRUE;
        m_tabchanged = TRUE;
    }
}

void CGUI :: StoreDoc()
{
    struct Document *d = &m_docs[m_curdoc];

    CancelStroke();
    EndPolygon();
    if (m_alphamode)
        CopyAlphaToARGB();
    d->proj = m_proj;
    d->undobm[0] = m_undobm[0];
    d->undobm[1] = m_undobm[1];
    MoveList(&m_undobuffer[0], &d->undobuffer[0]);
    MoveList(&m_undobuffer[1], &d->undobuffer[1]);
    d->currentop[0] = m_currentop[0];
    d->currentop[1] = m_currentop[1];
    d->changed = m_changed;
    d->scale = m_scale;
    d->symat[0] = m_symat[0];
    d->symat[1] = m_symat[1];
}

void CGUI :: FetchDoc(int i)
{
    struct Document *d = &m_docs[i];

    ClearSelection();
    m_curdoc = i;
    m_proj = d->proj;
    m_undobm[0] = d->undobm[0];
    m_undobm[1] = d->undobm[1];
    MoveList(&d->undobuffer[0], &m_undobuffer[0]);
    MoveList(&d->undobuffer[1], &m_undobuffer[1]);
    m_currentop[0] = d->currentop[0];
    m_currentop[1] = d->currentop[1];
    m_changed = d->changed;
    m_symat[0] = d->symat[0];
    m_symat[1] = d->symat[1];
    if (d->scale > 0)
        m_scale = d->scale;
    m_begin = FALSE;
    if (m_alphamode)
        CopyARGBToAlpha();
}

/* Frees a stored document (not the current one) and closes the gap. */
void CGUI :: FreeDocAt(int i)
{
    struct Document *d = &m_docs[i];
    struct Node *node;
    int s;

    for (s = 0; s < 2; s++)
    {
        while ((node = IExec->RemHead(&d->undobuffer[s])) != NULL)
            FreeOperation(node);
        if (d->undobm[s] != NULL)
            IGraphics->FreeBitMap(d->undobm[s]);
    }
    if (d->proj != NULL)
    {
        FreeLayersUndo(d->proj);
        d->proj->FreeIcon();
        delete d->proj;
    }
    for (s = i; s < m_numdocs - 1; s++)
    {
        m_docs[s] = m_docs[s + 1];
        MoveList(&m_docs[s + 1].undobuffer[0], &m_docs[s].undobuffer[0]);
        MoveList(&m_docs[s + 1].undobuffer[1], &m_docs[s].undobuffer[1]);
    }
    m_numdocs--;
}

/* Opens proj in a new tab and makes it the current icon. */
BOOL CGUI :: AddDoc(CProject *proj)
{
    struct BitMap *bm0, *bm1;
    struct Window *win = NULL;

    ClearSelection();
    if (m_win != NULL)
        IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    if (m_numdocs >= MAXDOCS)
    {
        struct EasyStruct es =
        {
            sizeof(struct EasyStruct), 0, "32BitIconEd",
            "There are already %ld icons open.\nClose one of them first.", "OK"
        };
        IIntuition->EasyRequest(win, &es, 0, MAXDOCS);
        return FALSE;
    }
    bm0 = AllocARGB(256, 256);
    bm1 = AllocARGB(256, 256);
    if (bm0 == NULL || bm1 == NULL)
    {
        if (bm0 != NULL)
            IGraphics->FreeBitMap(bm0);
        if (bm1 != NULL)
            IGraphics->FreeBitMap(bm1);
        return FALSE;
    }
    if (m_curdoc >= 0)
        StoreDoc();
    m_curdoc = m_numdocs++;
    m_proj = proj;
    m_undobm[0] = bm0;
    m_undobm[1] = bm1;
    IExec->NewList(&m_undobuffer[0]);
    IExec->NewList(&m_undobuffer[1]);
    m_currentop[0] = m_currentop[1] = NULL;
    m_changed = FALSE;
    m_symat[0] = m_symat[1] = -1;
    m_begin = FALSE;
    CopyARGBToAlpha();
    CopyBuffer(0);
    CopyBuffer(1);
    m_docs[m_curdoc].proj = proj;
    /* An icon keeps the zoom of the tab before (at least 6); a picture
       starts as large as fits in the view, from 1:1 up to 8. */
    if (proj->IsImage())
    {
        struct IBox *box = NULL;

        m_scale = 1;
        if (m_spacegad != NULL)
            IIntuition->GetAttr(SPACE_AreaBox, (Object *)m_spacegad, (uint32 *)&box);
        if (box != NULL && box->Width > 0 && box->Height > 0)
            while (m_scale < 8 && proj->GetWidth() * (m_scale + 1) <= (uint32)box->Width &&
                proj->GetHeight() * (m_scale + 1) <= (uint32)box->Height)
                m_scale++;
    }
    else if (m_scale < 6)
        m_scale = 8;
    m_docs[m_curdoc].scale = m_scale;
    IExec->NewList(&m_docs[m_curdoc].undobuffer[0]);
    IExec->NewList(&m_docs[m_curdoc].undobuffer[1]);
    SetupLayers();
    ShowDoc();
    return TRUE;
}

void CGUI :: SwitchDoc(int i)
{
    if (i == m_curdoc || i < 0 || i >= m_numdocs)
        return;
    StoreDoc();
    FetchDoc(i);
    ShowDoc();
}

/* Asks whether the changes of the current icon may be lost. */
static BOOL AskDiscard(struct Window *win, const char *name, const char *action)
{
    struct EasyStruct es =
    {
        sizeof(struct EasyStruct), 0, "32BitIconEd",
        "The icon \"%s\" has changes that are not saved.", NULL
    };

    es.es_GadgetFormat = (STRPTR)action;
    return IIntuition->EasyRequest(win, &es, 0, name) != 0;
}

/* Closes the current icon. After the last one no icon is open. */
BOOL CGUI :: CloseDoc(BOOL ask)
{
    struct Window *win;
    int i;

    if (m_proj == NULL)
        return FALSE;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    if (ask && m_changed && !AskDiscard(win, IDOS->FilePart(m_proj->GetName()), "Close anyway|Cancel"))
        return FALSE;
    i = m_curdoc;
    StoreDoc();
    FreeDocAt(i);
    if (m_numdocs == 0)
    {
        /* The last icon: no icon is open now ("No icon loaded"). */
        m_curdoc = -1;
        m_proj = NULL;
        m_undobm[0] = m_undobm[1] = NULL;
        m_currentop[0] = m_currentop[1] = NULL;
        m_changed = FALSE;
        m_flooddown = FALSE;
        m_viewdown = FALSE;
        m_symdrag = 0;
        m_begin = FALSE;
        ClearSelection();
    }
    else
        FetchDoc(i < m_numdocs ? i : m_numdocs - 1);
    ShowDoc();
    return TRUE;
}

/* Saves the current icon; ask (or no name yet) brings up the file
   requester. */
BOOL CGUI :: SaveDoc(BOOL ask)
{
    if (m_proj != NULL && m_proj->IsImage())
        return TRUE;        /* read-only, never changed */
    struct Window *win;
    char *name, filename[256];

    if (m_proj == NULL)
        return FALSE;
    /* In a project, Save writes the .iced file; Export writes the icon. */
    {
        char rel[EXP_RELLEN], path[1024];

        if (!ask && InProject(m_proj, rel, sizeof(rel)) && ProjPath(rel, LAYERS_SUFFIX, path, sizeof(path)))
        {
            /* SaveLayers updates the tree: the entry has its .iced now. */
            return SaveLayers(FALSE, path);
        }
    }
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    EndPolygon();
    if (m_alphamode == 0)
        CopyARGBToAlpha();
    else
        CopyAlphaToARGB();
    Redraw();
    if (ask || strcmp(m_proj->GetName(), defname) == 0)
    {
        if ((name = RequestFile(win, TRUE, drawer, filename)) == NULL)
            return FALSE;
        m_proj->SetName(name);
    }
    if (!m_proj->SaveIcon(m_proj->GetName()))
    {
        struct EasyStruct es =
        {
            sizeof(struct EasyStruct), 0, "32BitIconEd",
            "Could not save the icon\n%s.info", "OK"
        };
        IIntuition->EasyRequest(win, &es, 0, m_proj->GetName());
        ShowDoc();
        return FALSE;
    }
    /* The icon holds the layers merged: they are only kept by a project. */
    if (m_proj->GetNumLayers() == 0 || (m_proj->GetNumLayers() == 1 && !m_proj->GetLayer(0)->hidden))
        m_changed = FALSE;
    ShowDoc();
    ExplorerSaved(FALSE, FALSE);
    return TRUE;
}

/* TRUE when the program may quit: no changes, or the user says so. */
BOOL CGUI :: ConfirmQuit()
{
    struct Window *win;
    int i, n = 0;
    struct EasyStruct es =
    {
        sizeof(struct EasyStruct), 0, "32BitIconEd",
        "%ld icon(s) have changes that are not saved.", "Quit anyway|Cancel"
    };

    for (i = 0; i < m_numdocs; i++)
        if (i == m_curdoc ? m_changed : m_docs[i].changed)
            n++;
    if (n == 0)
        return TRUE;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    return IIntuition->EasyRequest(win, &es, 0, n) != 0;
}

void CGUI :: SetTitle()
{
    struct Window *win;

    if (m_win == NULL)
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    if (m_proj == NULL)
        snprintf(wintitle, sizeof(wintitle), "%s", scrname);
    else
        snprintf(wintitle, sizeof(wintitle), "%s%s", m_proj->GetName(), m_changed ? " (changed)" : "");
    if (m_projfile[0] != '\0')
    {
        /* The project: its file's name without .icedp. */
        const char *f = IDOS->FilePart(m_projfile);
        size_t l = strlen(wintitle);

        snprintf(wintitle + l, sizeof(wintitle) - l, "%s[Project %.*s]", m_proj != NULL ? "   " : " ",
            (int)(strlen(f) - (HasSuffix(f, PROJECT_SUFFIX) ? strlen(PROJECT_SUFFIX) : 0)), f);
    }
    IIntuition->SetWindowTitles(win, wintitle, scrname);
}

/* Builds the tab labels again: the file name, "*" when changed. */
void CGUI :: UpdateTabs()
{
    struct Window *win = NULL;
    struct Node *node;
    BOOL changed;
    int i;

    if (m_tabsgad != NULL && m_win != NULL)
    {
        IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
        IIntuition->RefreshSetGadgetAttrs(m_tabsgad, win, NULL, CLICKTAB_Labels, ~0, TAG_DONE);
    }
    while ((node = IExec->RemHead(&m_tablabels)) != NULL)
        IClickTab->FreeClickTabNode(node);
    for (i = 0; i < m_numdocs; i++)
    {
        CProject *p = i == m_curdoc ? m_proj : m_docs[i].proj, *q;
        const char *more = "";
        int k;

        /* logo.png's icon beside logo.png's picture: "logo.png.info". */
        for (k = 0; k < m_numdocs && !p->IsImage(); k++)
        {
            q = k == m_curdoc ? m_proj : m_docs[k].proj;
            if (k != i && q->IsImage() && strcasecmp(q->GetName(), p->GetName()) == 0)
                more = ".info";
        }
        changed = (i == m_curdoc) ? m_changed : m_docs[i].changed;
        snprintf(m_tabtext[i], sizeof(m_tabtext[i]), "%s%s%s",
            IDOS->FilePart(p->GetName()), more, changed ? " *" : "");
        /* In a project, a tab from outside it in italics. */
        if ((node = IClickTab->AllocClickTabNode(
            TNA_Text, m_tabtext[i],
            TNA_Number, i,
            TNA_CloseGadget, TRUE,
            TNA_SoftStyle, m_projfile[0] != '\0' &&
                !InProject(i == m_curdoc ? m_proj : m_docs[i].proj, NULL, 0) ? FSF_ITALIC : FS_NORMAL,
        TAG_DONE)) != NULL)
            IExec->AddTail(&m_tablabels, node);
    }
    m_tabchanged = FALSE;
    if (m_tabsgad != NULL && win != NULL)
    {
        static int lasttabs = -1;

        IIntuition->RefreshSetGadgetAttrs(m_tabsgad, win, NULL,
            CLICKTAB_Labels, &m_tablabels,
            m_curdoc >= 0 ? CLICKTAB_Current : TAG_IGNORE, m_curdoc,
        TAG_DONE);
        /* Beside the explorer, the column tops were left cut off when
           tabs came or went: the window lays itself out again. */
        if (m_hasexplorer && m_numdocs != lasttabs)
            IIntuition->IDoMethod(m_win, WM_RETHINK);
        lasttabs = m_numdocs;
    }
}

/* The tab under (x, y) in the tabs gadget, from its help test (it
   gives the tab's index); -1: none. */
int CGUI :: TabAt(int32 x, int32 y)
{
    struct gpHitTest ht;
    uint32 r;

    if (m_tabsgad == NULL || MainWindow() == NULL)
        return -1;
    ht.MethodID = GM_HELPTEST;
    ht.gpht_GInfo = NULL;
    ht.gpht_Mouse.X = x;
    ht.gpht_Mouse.Y = y;
    r = IIntuition->DoGadgetMethodA(m_tabsgad, MainWindow(), NULL, (Msg)&ht);
    if (r == GMR_NOHELPHIT || r == GMR_HELPHIT || (r & 0xFFFF0000) != GMR_HELPCODE || (int)(r & 0xFFFF) >= m_numdocs)
        return -1;
    return (int)(r & 0xFFFF);
}

/* A pick in the tabs' menu: for the tab it popped up over, which the
   right-click made the current one (Close, Close others, Show in
   explorer: the current one when it was beside the tabs). Changes are
   asked about once for all. */
void CGUI :: TabCommand(uint32 id)
{
    char rel[EXP_RELLEN];
    int i, tab = TabAt(m_tabmx, m_tabmy), n = 0;
    CProject *p, *keep;

    if (tab < 0)
        tab = m_curdoc;
    if (tab < 0 || tab >= m_numdocs)
        return;
    keep = tab == m_curdoc ? m_proj : m_docs[tab].proj;
    switch (id)
    {
    case TABM_CLOSE:
        /* The right-click made it the current tab already. */
        SwitchDoc(tab);
        CloseDoc(TRUE);
        break;
    case TABM_CLOSEOTHERS:
    case TABM_CLOSEALL:
        for (i = 0; i < m_numdocs; i++)
            if ((id == TABM_CLOSEALL || i != tab) && (i == m_curdoc ? m_changed : m_docs[i].changed))
                n++;
        if (n > 0 && Ask(MainWindow(), "%ld icon(s) have changes that are not saved.", "Close anyway|Cancel", (APTR)n) == 0)
            break;
        for (i = m_numdocs - 1; i >= 0; i--)
        {
            p = i == m_curdoc ? m_proj : m_docs[i].proj;
            if (id == TABM_CLOSEALL || p != keep)
            {
                SwitchDoc(i);
                CloseDoc(FALSE);
            }
        }
        break;
    case TABM_SHOW:
        if (m_projfile[0] == '\0' || !m_hasexplorer)
        {
            Ask(MainWindow(), "No project is open.", "OK", NULL);
            break;
        }
        if (!InProject(keep, rel, sizeof(rel)))
        {
            Ask(MainWindow(), "\"%s\"\nis not in the project.", "OK", (APTR)IDOS->FilePart(keep->GetName()));
            break;
        }
        BuildExplorer(rel, keep->IsImage() ? EXP_PICTURE : EXP_ICON);
        break;
    }
    UpdateTabs();
}

/* The buttons and menu items that need an icon are disabled while no
   icon is open. */
void CGUI :: UpdateGadgets()
{
    static const int ids[] =
    {
        GADID_SAVE, GADID_SAVEAS, GADID_ZOOMIN, GADID_ZOOMOUT, GADID_STATE,
        GADID_TRANSPARENCY, GADID_GRID, GADID_ARROWUP, GADID_ARROWDOWN,
        GADID_ARROWLEFT, GADID_ARROWRIGHT, GADID_SYMX, GADID_SYMY, GADID_UNDO, GADID_REDO, GADID_CLEAR, GADID_EFFECTS, GADID_TRANSFORM,
        GADID_COPY, GADID_PASTE, GADID_SAVELAYERS, GADID_SAVELAYERSAS, GADID_ICONSIZE
    };
    static const uint32 menus[] =
    {
        FULLMENUNUM(MENU_ICON, ITEM_SAVE, NOSUB),
        FULLMENUNUM(MENU_ICON, ITEM_SAVEAS, NOSUB),
        FULLMENUNUM(MENU_ICON, ITEM_CLOSE, NOSUB),
        FULLMENUNUM(MENU_ICON, ITEM_SAVELAYERS, NOSUB),
        FULLMENUNUM(MENU_ICON, ITEM_SAVELAYERSAS, NOSUB),
        FULLMENUNUM(MENU_ICON, ITEM_ICONSIZE, NOSUB),
        FULLMENUNUM(MENU_ICON, ITEM_TRIM, NOSUB),
        FULLMENUNUM(MENU_ICON, ITEM_CENTRE, NOSUB),
        FULLMENUNUM(MENU_ICON, ITEM_ICONDATA, NOSUB)
    };
    /* An image tab is read-only: of these only zoom, the grid, Copy and
       Close; of the tools only Select. */
    static const int imageon[] = {GADID_ZOOMIN, GADID_ZOOMOUT, GADID_GRID, GADID_COPY};
    static const int painttools[] =
    {
        GADID_FREEHAND, GADID_POINTS, GADID_LINE, GADID_RECTANGLE, GADID_FILLED_RECTANGLE,
        GADID_ELLIPSE, GADID_FILLED_ELLIPSE, GADID_FILLED_POLYGON, GADID_PIPETTE,
        GADID_ERASER, GADID_BRUSH, GADID_FLOOD, GADID_GRADTOOL, GADID_POLYGON, GADID_RETOUCH
    };
    struct Window *win;
    /* 5: an icon whose current layer is shared (read-only here): only
       Select of the tools, and nothing that changes its pixels; the
       arrow buttons move it on the icon. */
    static const int lockedoff[] = {GADID_CLEAR, GADID_PASTE};
    int state = m_proj == NULL ? 1 : !m_proj->IsImage() ? (LockedCurrentLayer() ? 5 : 0) : m_proj->HasPalette() ? 4 : 3;
    BOOL off, image = state == 3 || state == 4, locked = state == 5;
    unsigned int i, j;

    /* Crop to selection: icons, but not a shared layer's own file (its
       size would move it in every icon). */
    for (i = 0; i < 2; i++)
        if (m_cropgad[i] != NULL)
        {
            IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
            IIntuition->SetGadgetAttrs(m_cropgad[i], win, NULL, GA_Disabled,
                m_proj == NULL || m_proj->IsImage() || IsSharedDoc(m_proj), TAG_DONE);
        }
    if (state == m_gadsoff)
        return;
    m_gadsoff = state;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    for (i = 0; i < sizeof(ids) / sizeof(ids[0]); i++)
    {
        off = state == 1;
        if (image)
        {
            off = TRUE;
            for (j = 0; j < sizeof(imageon) / sizeof(imageon[0]); j++)
                if (ids[i] == imageon[j])
                    off = FALSE;
        }
        if (locked)
            for (j = 0; j < sizeof(lockedoff) / sizeof(lockedoff[0]); j++)
                if (ids[i] == lockedoff[j])
                    off = TRUE;
        IIntuition->RefreshSetGadgetAttrs(m_gad[ids[i]], win, NULL, GA_Disabled, off, TAG_DONE);
    }
    for (i = 0; i < sizeof(painttools) / sizeof(painttools[0]); i++)
        IIntuition->RefreshSetGadgetAttrs(m_gad[painttools[i]], win, NULL, GA_Disabled, image || locked, TAG_DONE);
    /* The Text tool makes a layer of its own: on any icon. */
    IIntuition->RefreshSetGadgetAttrs(m_gad[GADID_TEXT], win, NULL, GA_Disabled, state == 1 || image, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(m_stateradio, win, NULL, GA_Disabled, state != 0 && state != 5, TAG_DONE);
    /* Choosing transparent colours: palette pictures only. */
    IIntuition->RefreshSetGadgetAttrs(m_gad[GADID_PALTRANSP], win, NULL, GA_Disabled, state != 4, TAG_DONE);
    for (i = 0; i < sizeof(menus) / sizeof(menus[0]); i++)
    {
        off = state == 1 || (image && menus[i] != FULLMENUNUM(MENU_ICON, ITEM_CLOSE, NOSUB));
        if (off)
            IIntuition->OffMenu(win, menus[i]);
        else
            IIntuition->OnMenu(win, menus[i]);
    }
    /* The Edit menu as its buttons; Cut, Copy and Paste: UpdateEditMenu. */
    for (i = 0; i < 3; i++)
    {
        static const int edititems[] = {ITEM_UNDO, ITEM_REDO, ITEM_COPYMERGED};
        uint32 m = FULLMENUNUM(MENU_EDIT, edititems[i], NOSUB);

        off = state == 1 || (image && edititems[i] != ITEM_COPYMERGED);
        if (off)
            IIntuition->OffMenu(win, m);
        else
            IIntuition->OnMenu(win, m);
    }
    UpdateEditMenu();
    /* Copy to the other image, in the previews' menus: icons only. */
    for (i = 0; i < 2; i++)
    {
        for (uint32 id = PREVM_COPY; id <= PREVM_SWAP; id++)
        {
            Object *item = m_prevmenu[i] == NULL ? NULL :
                (Object *)IIntuition->IDoMethod(m_prevmenu[i], MM_FINDID, 0, id);

            if (item != NULL)
                IIntuition->SetAttrs(item, MA_Disabled, state != 0 && state != 5, TAG_DONE);
        }
    }
    /* A new icon from a picture: in image tabs only. */
    if (image)
        IIntuition->OnMenu(win, FULLMENUNUM(MENU_ICON, ITEM_NEWFROMPIC, NOSUB));
    else
        IIntuition->OffMenu(win, FULLMENUNUM(MENU_ICON, ITEM_NEWFROMPIC, NOSUB));
}

/* An image tab has only the Select tool: the icon tool comes back with
   the next icon tab. */
void CGUI :: ImageTools()
{
    struct Window *win;
    int mode = m_mode;

    /* A shared or text layer (read-only here) too; the Text tool also
       stays on an icon. */
    BOOL selectonly = IsImageTab() || LockedCurrentLayer();

    if (selectonly && m_mode != GADID_SELECT && (IsImageTab() || m_mode != GADID_TEXT))
    {
        m_iconmode = m_mode;
        mode = GADID_SELECT;
    }
    else if (m_proj != NULL && !selectonly && m_iconmode != 0)
    {
        if (m_mode == GADID_SELECT)
            mode = m_iconmode;
        m_iconmode = 0;
    }
    if (mode == m_mode)
        return;
    CancelStroke();
    BrushPreview(FALSE, 0, 0);
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    IIntuition->RefreshSetGadgetAttrs(m_gad[m_mode], win, NULL, GA_Selected, FALSE, TAG_DONE);
    m_mode = mode;
    m_flooddown = FALSE;
    IIntuition->RefreshSetGadgetAttrs(m_gad[m_mode], win, NULL, GA_Selected, TRUE, TAG_DONE);
    m_begin = FALSE;
    m_polycount = 0;
    UpdatePenPanel();
}

/* Gadgets that an image tab (read-only) takes. */
static BOOL ImageGadget(uint32 id)
{
    switch (id)
    {
    case GADID_SAVE: case GADID_SAVEAS: case GADID_STATE: case GADID_TRANSPARENCY:
    case GADID_ARROWUP: case GADID_ARROWDOWN: case GADID_ARROWLEFT: case GADID_ARROWRIGHT:
    case GADID_FREEHAND: case GADID_POINTS: case GADID_LINE: case GADID_RECTANGLE:
    case GADID_FILLED_RECTANGLE: case GADID_ELLIPSE: case GADID_FILLED_ELLIPSE:
    case GADID_FILLED_POLYGON: case GADID_PIPETTE: case GADID_UNDO: case GADID_REDO:
    case GADID_CLEAR: case GADID_EFFECTS: case GADID_TRANSFORM: case GADID_ERASER: case GADID_BRUSH:
    case GADID_PASTE: case GADID_SAVELAYERS: case GADID_SAVELAYERSAS: case GADID_STATERADIO:
    case GADID_ICONSIZE: case GADID_CROPSEL: case GADID_TEXT:
    case GADID_FLOOD: case GADID_GRADTOOL: case GADID_POLYGON: case GADID_RETOUCH:
        return FALSE;
    }
    /* GADID_PALTRANSP is for image tabs only (disabled in icon tabs). */
    return !(id >= GADID_LAYERADD && id <= GADID_LAYERLIST);
}

/* Gadgets that do nothing without an icon. */
static BOOL NeedsIcon(uint32 id)
{
    return (id >= GADID_SAVE && id <= GADID_ARROWRIGHT) || id == GADID_UNDO || id == GADID_REDO ||
        id == GADID_CLEAR || id == GADID_STATERADIO || id == GADID_EFFECTS || id == GADID_TRANSFORM ||
        id == GADID_COPY || id == GADID_PASTE || id == GADID_SAVELAYERS || id == GADID_SAVELAYERSAS ||
        id == GADID_ICONSIZE || (id >= GADID_LAYERADD && id <= GADID_LAYERLIST) ||
        id == GADID_CROPSEL || id == GADID_ICONFROMSEL || id == GADID_SELCLEAR || id == GADID_TEXT;
}

/* Shows the current icon: scrollers, image, preview, title and tabs. */
void CGUI :: ShowDoc()
{
    /* A part left without effects belongs to the icon shown before. */
    m_fxpendset = FALSE;
    UpdateTabs();
    if (m_win == NULL)
        return;
    UpdateGadgets();
    ImageTools();
    UpdateProjectItems();
    UpdateClipGadgets();
    UpdateLayerList();
    SetTitle();
    SetProps();
    Redraw();
    /* Another tab shown: its entry in the explorer, if the setting says
       so (not on every redraw of the same tab). */
    if (m_proj != m_expshown)
    {
        m_expshown = m_proj;
        ExplorerShowTab();
    }
}

/* Open: an icon (.info) or an icon saved with layers (.iced), by name;
   a picture (an image tab), by its contents, whatever its name; a file
   with an icon beside it (a tool, a project), that icon. Anything else
   is refused. An untouched "Unnamed" icon in the current tab makes
   way. */
void CGUI :: LoadIcon()
{
    struct Window *win;
    char *name, filename[256], path[1024];

    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    if ((name = RequestFile(win, FALSE, drawer, filename)) == NULL)
        return;
    /* The file as chosen (RequestFile leaves ".info" out). */
    snprintf(path, sizeof(path), "%s", drawer);
    if (!IDOS->AddPart(path, filename, sizeof(path)))
        return;
    if (HasSuffix(path, ".info") || HasSuffix(path, LAYERS_SUFFIX) || HasSuffix(path, OLDLAYERS_SUFFIX))
        OpenPath(path, FALSE);
    else if (IsPicture(path))
        OpenPicture(path, FALSE);
    else
    {
        char info[1024];
        BPTR lock;

        snprintf(info, sizeof(info), "%s.info", path);
        if ((lock = IDOS->Lock(info, SHARED_LOCK)) != ZERO)
        {
            IDOS->UnLock(lock);
            OpenPath(info, FALSE);
        }
        else
            Ask(MainWindow(), "%s\nis neither an icon nor a picture iconed can read.", "OK", filename);
    }
}

/* Opens a file in a new tab: an icon (with or without ".info"), or an
   icon saved with its layers. An untouched "Unnamed" icon in the current
   tab makes way for it. quiet: no requester when it fails. */
BOOL CGUI :: OpenPath(const char *path, BOOL quiet)
{
    CProject *newproj;
    struct Window *win;
    char name[1024];
    int old;
    BOOL untouched;
    size_t n;

    if (HasSuffix(path, LAYERS_SUFFIX) || HasSuffix(path, OLDLAYERS_SUFFIX))
        return OpenLayers(path, quiet);
    if (!HasSuffix(path, ".info") && IsPicture(path))
        return OpenPicture(path, quiet);
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    snprintf(name, sizeof(name), "%s", path);
    n = strlen(name);
    if (HasSuffix(name, ".info"))
        name[n - 5] = '\0';
    else if (n > 0 && name[n - 1] == ':')
        IDOS->AddPart(name, "Disk", sizeof(name));    /* a volume: Disk.info */
    newproj = new CProject;
    if (newproj->LoadDiskIcon(name) != SUCCESS)
    {
        if (!quiet)
        {
            struct EasyStruct es =
            {
                sizeof(struct EasyStruct), 0, "32BitIconEd",
                "Could not load the icon\n%s.info", "OK"
            };
            IIntuition->EasyRequest(win, &es, 0, name);
        }
        delete newproj;
        return FALSE;
    }
    newproj->SetName(name);
    old = m_curdoc;
    untouched = m_proj != NULL && !m_changed && strcmp(m_proj->GetName(), defname) == 0 && IsListEmpty(&m_undobuffer[0]) && IsListEmpty(&m_undobuffer[1]) &&
        m_proj->GetNumLayers() <= 1;
    if (!AddDoc(newproj))
    {
        newproj->FreeIcon();
        delete newproj;
        return FALSE;
    }
    if (untouched)
    {
        FreeDocAt(old);
        m_curdoc = m_numdocs - 1;
        ShowDoc();
    }
    return TRUE;
}

/* A picture in a new image tab (read-only). A very large one asks first. */
BOOL CGUI :: OpenPicture(const char *path, BOOL quiet)
{
    CProject *newproj;
    struct Window *win = NULL;
    int r;

    if (m_win != NULL)
        IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    newproj = new CProject;
    /* 4096 x 4096 takes 64 MB at 32 bits. */
    if ((r = newproj->LoadPicture(path, 4096 * 4096)) == TOOLARGE &&
        !PICTURE_FITS(newproj->GetWidth(), newproj->GetHeight()))
        r = FAILURE;        /* too large to open at all: no question */
    if (r == TOOLARGE)
    {
        char text[300];

        snprintf(text, sizeof(text), "%s\nis %lu x %lu pixels: it takes %lu MB of memory.",
            path, (unsigned long)newproj->GetWidth(), (unsigned long)newproj->GetHeight(),
            (unsigned long)((uint64)newproj->GetWidth() * newproj->GetHeight() * 4 >> 20));
        r = quiet ? FAILURE : (Ask(win, "%s", "Open|Cancel", text) != 0 ? newproj->LoadPicture(path, 0) : TOOLARGE);
        if (r == TOOLARGE)
        {
            delete newproj;
            return FALSE;
        }
    }
    if (r != SUCCESS)
    {
        if (!quiet && newproj->GetWidth() != 0 && !PICTURE_FITS(newproj->GetWidth(), newproj->GetHeight()))
            Ask(win, "%s\nis too large: iconed opens pictures of up to\n64 million pixels, 16383 wide and 32767 high.", "OK", (APTR)path);
        else if (!quiet)
            Ask(win, "Could not load the picture\n%s", "OK", (APTR)path);
        newproj->FreeIcon();
        delete newproj;
        return FALSE;
    }
    if (!AddDoc(newproj))
    {
        newproj->FreeIcon();
        delete newproj;
        return FALSE;
    }
    /* Its tab is the current one now: a palette picture's transparency. */
    if (PictureTransparency(newproj, quiet) && m_win != NULL)
        Redraw();
    return TRUE;
}

/* A Workbench object (started on it, or dropped on the window): its
   icon; for a picture, the picture too, in an image tab behind the
   icon's tab; a project file (.icedp) opens its project, in place of
   the one that is open. */
BOOL CGUI :: OpenObject(const char *path, BOOL quiet)
{
    char info[1024];
    BOOL ok = FALSE, picok, untouched;
    int old = m_curdoc;

    if (HasSuffix(path, PROJECT_SUFFIX))
        return OpenProjectFile(path);
    if (HasSuffix(path, ".info") || HasSuffix(path, LAYERS_SUFFIX) ||
        HasSuffix(path, OLDLAYERS_SUFFIX) || !IsPicture(path))
        return OpenPath(path, quiet);
    /* An untouched "Unnamed" tab makes way, as for an icon. */
    untouched = m_proj != NULL && !m_changed && strcmp(m_proj->GetName(), defname) == 0 &&
        IsListEmpty(&m_undobuffer[0]) && IsListEmpty(&m_undobuffer[1]) && m_proj->GetNumLayers() <= 1;
    ok = picok = OpenPicture(path, quiet);
    /* The icon: its layers (.iced) when there are any, as in the explorer. */
    snprintf(info, sizeof(info), "%s%s", path, LAYERS_SUFFIX);
    if (!Exists(info))
        snprintf(info, sizeof(info), "%s.info", path);
    if (Exists(info) && OpenPath(info, quiet))
        ok = TRUE;
    /* Only when the picture opened: otherwise OpenPath has already let
       the Unnamed tab go itself. */
    if (picok && untouched && old >= 0 && old < m_numdocs && m_curdoc != old)
    {
        FreeDocAt(old);
        if (m_curdoc > old)
            m_curdoc--;
        ShowDoc();
    }
    return ok;
}

/* A new icon in a new tab, of the type and size the user picks: the type
   gives its default icon (iconed keeps the last type, the project the
   last size). */
void CGUI :: NewIcon()
{
    CProject *newproj;
    int32 w, h;
    int type = m_cfg->GetNewType();

    w = m_newiconw;
    h = m_newiconh;
    if (w == 0)
    {
        /* The default icon's size, until a size is chosen. */
        newproj = new CProject;
        if (newproj->LoadDefaultIcon(type) == SUCCESS)
        {
            w = newproj->GetWidth();
            h = newproj->GetHeight();
            newproj->FreeIcon();
        }
        delete newproj;
        if (w == 0)
            w = h = 64;
    }
    if (!AskSize("New icon", "The new icon:", &w, &h, &type))
        return;
    if (type != m_cfg->GetNewType())
    {
        m_cfg->SetNewType(type);
        m_cfg->SaveConfig(this);
    }
    newproj = new CProject;
    if (newproj->LoadDefaultIcon(type) == SUCCESS)
    {
        m_newiconw = w;
        m_newiconh = h;
        SaveSession();
        newproj->SetWidth(w);
        newproj->SetHeight(h);
        newproj->SetName(defname);
        if (!AddDoc(newproj))
        {
            newproj->FreeIcon();
            delete newproj;
        }
    }
    else
        delete newproj;
}

/* Icon size: the size window for the current icon. Its pixels stay
   where they are; a smaller icon only shows less of them. */
void CGUI :: IconSize()
{
    int32 w, h, oldw, oldh;

    if (m_proj == NULL || m_proj->IsImage())
        return;
    w = m_proj->GetWidth();
    h = m_proj->GetHeight();
    if (!AskSize("Icon size", "The size of this icon:", &w, &h) ||
        (w == (int32)m_proj->GetWidth() && h == (int32)m_proj->GetHeight()))
        return;
    if (PolyTool())
        RestoreTemp();
    oldw = m_proj->GetWidth();
    oldh = m_proj->GetHeight();
    /* It could be outside the new size, where nothing shows it. */
    CancelStroke();
    ClearSelection();
    m_proj->SetWidth(w);
    m_proj->SetHeight(h);
    /* The icon's own pixels stay at the top left, and the shared layers
       with them on the picture. */
    if (m_proj->HasShared())
    {
        m_proj->KeepSharedPlaces(oldw, oldh, 0, 0);
        char dir[1024];

        m_proj->ReloadShared(SharedDir(dir, sizeof(dir)) ? dir : NULL);
    }
    MarkChanged();
    ShowDoc();
}

/* Ctrl+Z (undo) and Ctrl+Y (redo), from the edit window, the toolbox and
   the project window. */
/* The brush key held down (its raw code), so a held key acts once even
   when its repeats come without IEQUALIFIER_REPEAT; forgotten when the
   window goes inactive (its key-up then goes elsewhere). */
static int brushkey = -1;

void CGUI :: HandleKey(struct InputEvent *ie)
{
    struct Window *win;

    if ((ie->ie_Code & IECODE_UP_PREFIX) && (ie->ie_Code & ~IECODE_UP_PREFIX) == brushkey)
        brushkey = -1;
    if (m_proj == NULL)
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    if (!(ie->ie_Code & IECODE_UP_PREFIX))
    {
        //printf("%X\n", code);
        /* Ctrl+Shift+C: Copy merged. */
        BOOL shift = (ie->ie_Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0;

        /* An image tab: Copy only. */
        if ((ie->ie_Qualifier & IEQUALIFIER_CONTROL) && m_proj->IsImage())
        {
            if (ie->ie_Code == 0x33)
                Copy();
        }
        else if (ie->ie_Qualifier & IEQUALIFIER_CONTROL)
        {
            if (ie->ie_Code == 0x31)
                EditUndo(FALSE);
            else if (ie->ie_Code == 0x33)
            {
                if (shift)
                    CopyMerged();
                else
                    Copy();
            }
            else if (ie->ie_Code == 0x34)
                Paste();
            else if (ie->ie_Code == 0x15)
                EditUndo(TRUE);
        }
        /* Del: the selected part of the current layer made transparent. */
        else if (ie->ie_Code == 0x46 && !m_stroking &&
            !(ie->ie_Qualifier & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)))
        {
            /* Held: once (repeats may come without their qualifier). */
            if (!(ie->ie_Qualifier & IEQUALIFIER_REPEAT) && ie->ie_Code != brushkey)
            {
                brushkey = ie->ie_Code;
                DeleteSelected();
            }
        }
        else if (m_mode == GADID_BRUSH && !m_stroking &&
            !(ie->ie_Qualifier & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)))
        {
            /* The brush: X and Y flip it, Z turns it right, Shift+Z left,
               [ and ] turn it 15 degrees, - and + size it by 10%; by the
               character the keymap gives, so on any keyboard (Alt too:
               [ and ] need it on some, and Alt+Z is another character). */
            char c[4];
            struct InputEvent key = *ie;

            key.ie_NextEvent = NULL;
            if (IKeymap->MapRawKey(&key, c, sizeof(c), NULL) == 1)
            {
                if ((ie->ie_Qualifier & IEQUALIFIER_REPEAT) || ie->ie_Code == brushkey)
                    ;   /* a held key: each change works the brush out anew */
                else if (c[0] != '\0' && strchr("xXyYzZ[]-+=", c[0]) != NULL)
                {
                    brushkey = ie->ie_Code;
                    if (c[0] == 'x' || c[0] == 'X')
                        TurnBrush(BTURN_FLIPX);
                    else if (c[0] == 'y' || c[0] == 'Y')
                        TurnBrush(BTURN_FLIPY);
                    else if (c[0] == 'z' || c[0] == 'Z')
                        /* By Shift, not the letter's case: Caps Lock too. */
                        TurnBrush((ie->ie_Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? BTURN_LEFT : BTURN_RIGHT);
                    else if (c[0] == '[')
                        SetBrush(-15, 0, TRUE);
                    else if (c[0] == ']')
                        SetBrush(15, 0, TRUE);
                    else if (c[0] == '-')
                        SetBrush(0, -10, TRUE);
                    else
                        SetBrush(0, 10, TRUE);
                }
            }
        }
    }
}

int CGUI :: Handle()
{
    int returncode=0;
    int16 code;
    uint32 result;
    CProject *newproj, *oldproj;
    struct Window *win;
    struct MyMessage *mymsg;
    int refresh, redrawpreview;
    int menu, menunum, itemnum;
    struct InputEvent *ie;

    /* A project opened or closed: the window with or without the
       explorer. */
    if (!SyncExplorer())
    {
        ProgressDone();
        SaveSession();
        return CLOSE_APP;
    }
    /* A project opened: its explorer is filled now. */
    ProgressDone();
    if (m_sigmask == 0)
        return 0;
    /* A modal window (colour, effects) may have taken the signal of
       messages that are still waiting. */
    if (IsListEmpty(&m_port->mp_MsgList) && (m_appport == NULL || IsListEmpty(&m_appport->mp_MsgList)))
        IExec->Wait(m_sigmask);
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    refresh = 0;
    redrawpreview = 0;
    AppMessages();
    while ((mymsg = (struct MyMessage *)IExec->GetMsg(m_port)) != NULL)
    {
        if (mymsg->type == MYMSG_ZOOM)
            Zoom(mymsg->value);
        else if (mymsg->type == MYMSG_TEXT)
            TextTool(mymsg->value & 0x7FFF, (mymsg->value >> 16) & 0x7FFF,
                (mymsg->value & TEXTMSG_SHIFT) ? TEXTTOOL_NEW : TEXTTOOL_CLICK);
        else if (mymsg->type == MYMSG_REDRAW)
            refresh = 1;
        else if (mymsg->type == MYMSG_REDRAW_PREVIEW)
            redrawpreview = 1;
        IExec->FreeMem(mymsg, sizeof(struct MyMessage));
    }
    if (m_ctxselnode != NULL)
        ContextSelect();
    if (m_tabsel)
    {
        int t = TabAt(m_tabmx, m_tabmy);

        m_tabsel = FALSE;
        if (t >= 0 && t != m_curdoc)
        {
            SwitchDoc(t);
            UpdateTabs();
        }
    }
    if (refresh)
    {
        SelectPending();
        IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
        UpdateCoords(m_coordvx, m_coordvy, m_coordin);
    }
    if (redrawpreview)
    {
        if (m_alphamode && m_proj != NULL)
            CopyAlphaToARGB();
        RedrawPreview();
    }
    /* Once a quit is confirmed, the rest of the input is not acted on. */
    while (returncode != CLOSE_APP && (result = RA_HandleInput(m_win, &code)) != WMHI_LASTMSG)
    {
        switch (result & WMHI_CLASSMASK)
        {
        case WMHI_CLOSEWINDOW:
            if (ConfirmQuit())
            {
                SaveSession();
                returncode = CLOSE_APP;
            }
            break;
        case WMHI_INACTIVE:
            brushkey = -1;      /* its key-up goes to another window */
            break;
        case WMHI_RAWKEY:
            IIntuition->GetAttr(WINDOW_InputEvent, m_win, (uint32 *)&ie);
            if (ie == NULL || ExplorerKey(ie))
                break;
            HandleKey(ie);
            break;
        case WMHI_INTUITICK:
            /* Ten times a second: the Airbrush while it is held still. */
            AirHeld();
            break;
        case WMHI_MOUSEMOVE:
            /* The brush or the pen follows the pointer over the view. */
            if (PreviewTool() || m_bpvalid)
                BrushPreview(TRUE, win->MouseX, win->MouseY);
            {
                struct IBox *box = NULL;

                IIntuition->GetAttr(SPACE_AreaBox, (Object *)m_spacegad, (uint32 *)&box);
                if (box != NULL)
                    UpdateCoords(win->MouseX - box->Left, win->MouseY - box->Top,
                        win->MouseX >= box->Left && win->MouseX < box->Left + box->Width / m_scale * m_scale &&
                        win->MouseY >= box->Top && win->MouseY < box->Top + box->Height / m_scale * m_scale);
            }
            break;
        case WMHI_GADGETUP:
            /* Keys go to the explorer only while it was clicked last. */
            SetExpFocus((result & WMHI_GADGETMASK) == GADID_EXPLORER);
            if (SetPreviewFlip(-1))
                RedrawPreview();
            if (m_proj == NULL && NeedsIcon(result & WMHI_GADGETMASK))
                break;
            if (IsImageTab() && !ImageGadget(result & WMHI_GADGETMASK))
                break;
            switch (result & WMHI_GADGETMASK)
            {
            case GADID_PALETTE:
                SelectPen(code);
                break;
            case GADID_NEW:
                NewIcon();
                break;
            case GADID_PROJNEW:
                ProjectMenu(PCMD_NEW);
                break;
            case GADID_PROJOPEN:
                ProjectMenu(PCMD_OPEN);
                break;
            case GADID_BUILD:
                if (m_projfile[0] != '\0')
                    ProjectMenu(PCMD_BUILD);
                break;
            case GADID_OPEN:
                LoadIcon();
                break;
            case GADID_SAVEAS:
                SaveDoc(TRUE);
                break;
            case GADID_SAVE:
                SaveDoc(FALSE);
                break;
            case GADID_SAVELAYERS:
                SaveLayers(FALSE);
                break;
            case GADID_SAVELAYERSAS:
                SaveLayers(TRUE);
                break;
            case GADID_LAYERADD:
                AddLayerMenu();
                break;
            case GADID_LAYERREM:
                RemoveLayer();
                break;
            case GADID_LAYERMERGE:
                MergeLayer();
                break;
            case GADID_LAYERNAME:
                EditLayer();
                break;
            case GADID_LAYERUP:
                MoveLayer(1);
                break;
            case GADID_LAYERDOWN:
                MoveLayer(-1);
                break;
            case GADID_LAYERLIST:
                LayerClicked();
                break;
            case GADID_EXPLORER:
                ExplorerEvent();
                break;
            case GADID_TABS:
                {
                    uint32 closed = ~0, current = 0;

                    IIntuition->GetAttr(CLICKTAB_Closed, (Object *)m_tabsgad, &closed);
                    if (closed != (uint32)~0)
                    {
                        SwitchDoc(closed);
                        CloseDoc(TRUE);
                    }
                    else
                    {
                        IIntuition->GetAttr(CLICKTAB_Current, (Object *)m_tabsgad, &current);
                        SwitchDoc(current);
                    }
                    UpdateTabs();
                }
                break;
            case GADID_EFFECTS:
                Effects();
                break;
            case GADID_TRANSFORM:
                Transform();
                break;
            case GADID_ZOOMIN:
                Zoom(1);
                break;
            case GADID_ZOOMOUT:
                Zoom(-1);
                break;
            case GADID_STATE:
            case GADID_STATERADIO:
                SetState(code);
                break;
            case GADID_TRANSPARENCY:
                CancelStroke();
                if (PolyTool())
                    RestoreTemp();
                if (m_alphamode == 0 && code == 1)
                    CopyARGBToAlpha();
                else if (m_alphamode == 1 && code == 0)
                    CopyAlphaToARGB();
                m_alphamode = code;
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                break;
            case GADID_PALTRANSP:
                ChooseTransparency();
                break;
            case GADID_GRID:
                m_grid = code;
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                break;
            case GADID_SYMX:
            case GADID_SYMY:
                m_sym[(result & WMHI_GADGETMASK) == GADID_SYMY ? 1 : 0] = code != 0;
                SymChanged();
                break;
            case GADID_ARROWUP:
                if (MoveShared(0, -1) || MoveText(0, -1))
                    break;
                if (PolyTool())
                    RestoreTemp();
                if (m_alphamode == 1)
                    CopyAlphaToARGB();
                m_proj->MoveUp(m_state);
                MarkChanged();
                CopyARGBToAlpha();
                CopyBuffer(m_state);
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                RedrawPreview();
                break;
            case GADID_ARROWDOWN:
                if (MoveShared(0, 1) || MoveText(0, 1))
                    break;
                if (PolyTool())
                    RestoreTemp();
                if (m_alphamode == 1)
                    CopyAlphaToARGB();
                m_proj->MoveDown(m_state);
                MarkChanged();
                CopyARGBToAlpha();
                CopyBuffer(m_state);
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                RedrawPreview();
                break;
            case GADID_ARROWLEFT:
                if (MoveShared(-1, 0) || MoveText(-1, 0))
                    break;
                if (PolyTool())
                    RestoreTemp();
                if (m_alphamode == 1)
                    CopyAlphaToARGB();
                m_proj->MoveLeft(m_state);
                MarkChanged();
                CopyARGBToAlpha();
                CopyBuffer(m_state);
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                RedrawPreview();
                break;
            case GADID_ARROWRIGHT:
                if (MoveShared(1, 0) || MoveText(1, 0))
                    break;
                if (PolyTool())
                    RestoreTemp();
                if (m_alphamode == 1)
                    CopyAlphaToARGB();
                m_proj->MoveRight(m_state);
                MarkChanged();
                CopyARGBToAlpha();
                CopyBuffer(m_state);
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                RedrawPreview();
                break;
            case GADID_FREEHAND:
            case GADID_POINTS:
            case GADID_LINE:
            case GADID_RECTANGLE:
            case GADID_FILLED_RECTANGLE:
            case GADID_ELLIPSE:
            case GADID_FILLED_ELLIPSE:
            case GADID_FILLED_POLYGON:
            case GADID_POLYGON:
            case GADID_PIPETTE:
            case GADID_SELECT:
            case GADID_ERASER:
            case GADID_BRUSH:
            case GADID_TEXT:
            case GADID_FLOOD:
            case GADID_GRADTOOL:
            case GADID_RETOUCH:
                CancelStroke();
                BrushPreview(FALSE, 0, 0);
                if (PolyTool())
                {
                    RestoreTemp();
                    IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                        RedrawPreview();
                    }
                if ((result & WMHI_GADGETMASK) == GADID_FILLED_POLYGON)
                    StoreTemp();
                m_begin = FALSE;
                m_polycount = 0;
                IIntuition->SetGadgetAttrs(m_gad[m_mode], win, NULL, GA_Selected, FALSE, TAG_DONE);
                m_mode = result & WMHI_GADGETMASK;
                m_flooddown = FALSE;
                IIntuition->SetGadgetAttrs(m_gad[m_mode], win, NULL, GA_Selected, TRUE, TAG_DONE);
                UpdatePenPanel();
                break;
            case GADID_COPY:
                Copy();
                break;
            case GADID_PASTE:
                Paste();
                break;
            case GADID_BRUSHLEFT:
                TurnBrush(BTURN_LEFT);
                break;
            case GADID_BRUSHRIGHT:
                TurnBrush(BTURN_RIGHT);
                break;
            case GADID_BRUSHFLIPX:
                TurnBrush(BTURN_FLIPX);
                break;
            case GADID_BRUSHFLIPY:
                TurnBrush(BTURN_FLIPY);
                break;
            case GADID_BRUSHANGLE:
            case GADID_BRUSHSIZE:
                {
                    uint32 a = 0, sz = 100;

                    IIntuition->GetAttr(INTEGER_Number, (Object *)m_gad[GADID_BRUSHANGLE], &a);
                    IIntuition->GetAttr(INTEGER_Number, (Object *)m_gad[GADID_BRUSHSIZE], &sz);
                    SetBrush((int)(int32)a, (int)(int32)sz, FALSE);
                }
                break;
            case GADID_BRUSHRESET:
                ResetBrush();
                break;
            case GADID_BRUSHMODE:
                {
                    uint32 v = 0;
                    IIntuition->GetAttr(CHOOSER_Selected, (Object *)m_gad[GADID_BRUSHMODE], &v);
                    if (v < BRUSHM_NUM)
                        m_brushmode = (int)v;
                }
                break;
            case GADID_PENTYPE:
            case GADID_PENSIZE:
            case GADID_PENVALUE:
            case GADID_CORNER:
            case GADID_ANTIALIAS:
                PenGadget(result & WMHI_GADGETMASK);
                break;
            case GADID_SELTYPE:
                {
                    uint32 v = 0;
                    IIntuition->GetAttr(CHOOSER_Selected, (Object *)m_seltypegad[m_seltype == SEL_WAND ? 1 : 0], &v);
                    if (v < SEL_NUM)
                    {
                        CancelStroke();
                        m_seltype = (int)v;
                    }
                    UpdatePenPanel();
                }
                break;
            case GADID_WANDTOL:
                {
                    uint32 v;
                    IIntuition->GetAttr(SLIDER_Level, (Object *)m_wandtolgad, &v);
                    m_wandtol = (int)v;
                }
                break;
            case GADID_TOLERANCE:
                {
                    uint32 v;
                    IIntuition->GetAttr(SLIDER_Level, (Object *)m_tolerancegad, &v);
                    m_tolerance = (int)v;
                }
                break;
            case GADID_GRADSHAPE:
                {
                    uint32 v;
                    IIntuition->GetAttr(CHOOSER_Selected, (Object *)m_gradshapegad, &v);
                    m_gradradial = v != 0;
                }
                break;
            case GADID_GRADEND:
                CancelStroke();
                if (OtherColour(&m_gradend))
                    ObtainGradPen();
                break;
            case GADID_UNDO:
                EditUndo(FALSE);
                break;
            case GADID_REDO:
                EditUndo(TRUE);
                break;
            case GADID_CLEAR:
                if (PolyTool())
                    RestoreTemp();
                ClearIcon(m_state);
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                RedrawPreview();
                break;
            case GADID_ICONSIZE:
                IconSize();
                break;
            case GADID_CROPSEL:
                CropToSelection();
                break;
            case GADID_ICONFROMSEL:
                NewIconFromSelection();
                break;
            case GADID_SELCLEAR:
                /* The outline only: no pixel changes. */
                ClearSelection();
                ShowDoc();
                break;
            }
            break;
        case WMHI_MENUPICK:
            {
                uint32 mtype = IMT_DEFAULT;

                IIntuition->GetAttr(WINDOW_MenuType, m_win, &mtype);
                if (mtype == IMT_CONTEXT_WINDOW)
                {
                    /* The explorer's context menu. */
                    Object *strip = NULL;
                    APTR context = NULL;
                    uint32 id;

                    IIntuition->GetAttr(WINDOW_MenuAddress, m_win, (uint32 *)&strip);
                    IIntuition->GetAttr(WINDOW_MenuContext, m_win, (uint32 *)&context);
                    if (strip != NULL && (id = IIntuition->IDoMethod(strip, MM_NEXTSELECT, 0, NO_MENU_ID)) != NO_MENU_ID)
                    {
                        if (context == &m_prevctx[0] || context == &m_prevctx[1])
                        {
                            if (id == PREVM_COPY)
                                CopyToOtherImage(context == &m_prevctx[0] ? 0 : 1);
                            else if (id == PREVM_SWAP)
                                SwapImages();
                            else
                                SetPreviewBackground(id - 1);
                        }
                        else if (context == &m_tabctx)
                            TabCommand(id);
                        else if (context == &m_layerctx)
                        {
                            if (id == LAYM_MAKEPIXELS)
                                MakePixels();
                            else if (id == LAYM_MAKELOCAL)
                                MakeLocal();
                        }
                        else
                            ExplorerCommand(id, context);
                    }
                    break;
                }
            }
            menu = result & WMHI_MENUMASK;
            menunum = MENUNUM(menu);
            itemnum = ITEMNUM(menu);
            if (menunum == MENU_PROJECT)
            {
                struct MenuItem *item = IIntuition->ItemAddress(win->MenuStrip, menu);

                if (item != NULL && ProjectMenu((uint32)GTMENUITEM_USERDATA(item)))
                    returncode = CLOSE_APP;
                break;
            }
            if (menunum == MENU_SETTINGS)
            {
                if (itemnum == ITEM_SETTINGS)
                    SettingsWindow();
                break;
            }
            /* Cut, Copy, Paste while the explorer has the focus: its
               entries. */
            if (menunum == MENU_EDIT && (itemnum == ITEM_CUT || itemnum == ITEM_COPY || itemnum == ITEM_PASTE) &&
                ExplorerEdit(itemnum == ITEM_CUT ? 0 : itemnum == ITEM_COPY ? 1 : 2))
                break;
            if (m_proj == NULL && !(menunum == MENU_ICON &&
                (itemnum == ITEM_NEW || itemnum == ITEM_OPEN)))
                break;
            if (menunum == MENU_EDIT)
            {
                if (itemnum == ITEM_UNDO || itemnum == ITEM_REDO)
                {
                    if (!m_proj->IsImage())
                        EditUndo(itemnum == ITEM_REDO);
                }
                else if (itemnum == ITEM_COPY)
                    Copy();
                else if (itemnum == ITEM_COPYMERGED)
                    CopyMerged();
                else if (itemnum == ITEM_PASTE)
                    Paste();
            }
            if (menunum == MENU_ICON)
            {
                if (itemnum == ITEM_NEW)
                    NewIcon();
                else if (itemnum == ITEM_NEWFROMPIC)
                    NewIconFromPicture(FALSE);
                else if (itemnum == ITEM_OPEN)
                    LoadIcon();
                else if (itemnum == ITEM_SAVE)
                    SaveDoc(FALSE);
                else if (itemnum == ITEM_SAVEAS)
                    SaveDoc(TRUE);
                else if (itemnum == ITEM_CLOSE)
                    CloseDoc(TRUE);
                else if (itemnum == ITEM_SAVELAYERS)
                    SaveLayers(FALSE);
                else if (itemnum == ITEM_SAVELAYERSAS)
                    SaveLayers(TRUE);
                else if (itemnum == ITEM_EXPORT)
                    ExportCurrent();
                else if (itemnum == ITEM_ICONSIZE)
                    IconSize();
                else if (itemnum == ITEM_TRIM)
                    Trim();
                else if (itemnum == ITEM_CENTRE)
                    Centre();
                else if (itemnum == ITEM_ICONDATA)
                    EditIconData();
            }
            break;
        }
    }
    if (m_tabchanged)
    {
        UpdateTabs();
        SetTitle();
    }
    /* Own Screen: the window is closed and opened again, so only after
       its input is done. */
    if (m_switchscreen)
    {
        m_switchscreen = FALSE;
        if (returncode != CLOSE_APP && !SwitchScreen())
        {
            int n = 0;
            struct EasyStruct es =
            {
                sizeof(struct EasyStruct), 0, "32BitIconEd",
                "32BitIconEd could not open its window again,\n"
                "on its own screen nor on Workbench, and quits.\n"
                "%ld icon(s) had changes that were not saved.", "OK"
            };

            for (int i = 0; i < m_numdocs; i++)
                if (i == m_curdoc ? m_changed : m_docs[i].changed)
                    n++;
            /* The project's tabs as they were, for the next start. */
            SaveSession();
            IIntuition->EasyRequest(NULL, &es, 0, n);
            returncode = CLOSE_APP;
        }
    }
    /* For the explorer's menu (on Intuition's task): whether exactly
       two pictures are selected. */
    if (returncode != CLOSE_APP)
        CountSelectedPictures();
    return returncode;
}

/* Undo or Redo, and the view and previews shown again. */
void CGUI :: EditUndo(BOOL redo)
{
    struct Window *win;

    if (m_proj == NULL || m_proj->IsImage())
        return;
    if (redo)
    {
        if (PolyTool())
            RestoreTemp();
        Redo();
    }
    else
        Undo();
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
    RedrawPreview();
}

/* A toolbar button with an AISS image (or the one in PROGDIR:Images/). */
/* A button of the Select tool's panel: its image, or (no image) its
   name as text. */
struct Gadget *CGUI :: SelectButton(int id, const char *image, const char *hint)
{
    char selimage[32];
    Object *img;

    strcpy(selimage, image);
    strcat(selimage, "_s");
    img = MakeImage(TBImage(image), TBImage(selimage));
    return (struct Gadget *)ButtonObject,
        GA_ID, id,
        GA_RelVerify, TRUE,
        GA_HintInfo, hint,
        img != NULL ? GA_Image : GA_Text, img != NULL ? (uint32)img : (uint32)hint,
    EndObject;
}

/* A small image button of the Layers panel. */
struct Gadget *CGUI :: LayerButton(int id, const char *image, const char *hint)
{
    char selimage[32];

    strcpy(selimage, image);
    strcat(selimage, "_s");
    return (struct Gadget *)ButtonObject,
        GA_ID, id,
        GA_RelVerify, TRUE,
        GA_HintInfo, hint,
        GA_Image, MakeImage(TBImage(image), TBImage(selimage)),
    EndObject;
}

/* selected: for a push button, whether it is down now. The window is built
   again when iconed changes screens, with the tool and views in use. */
Object *CGUI :: ImageButton(int id, const char *image, const char *hint, BOOL push, BOOL selected)
{
        char selimage[32];

        static char fallback[GADID_NUMGADS][4];     /* kept: the button points at it */
        Object *img;

        strcpy(selimage, image);
        strcat(selimage, "_s");
        img = MakeImage(TBImage(image), TBImage(selimage));
        /* Without its picture a button shows the first letter of its hint. */
        if (img == NULL && id < GADID_NUMGADS)
                snprintf(fallback[id], sizeof(fallback[id]), " %c ", hint[0]);
        m_gad[id] = (struct Gadget *)ButtonObject,
                GA_ID, id,
                GA_HintInfo, hint,
                GA_RelVerify, TRUE,
                BUTTON_PushButton, push,
                GA_Selected, selected,
                img != NULL ? GA_Image : GA_Text, img != NULL ? (uint32)img : (uint32)fallback[id],
        EndObject;
        return (Object *)m_gad[id];
}

/* The brush modes, in the order of BRUSHM_... */
static const char *brushmodes[] = {"Normal", "Replace", "Colour", "Erase", "Behind", NULL};
static const char *gradshapes[] = {"Linear", "Radial", NULL};
/* As PEN_... (pens.h). */
static const char *pentypes[] = {"Pen", "Soft pen", "Airbrush", "Marker", "Calligraphy pen", "Dither pen"};

/* A small picture for a chooser's entry; NULL when there is no memory. */
#define SAMPLE_W 40
#define SAMPLE_H 16
Object *CGUI :: SampleImage(const uint32 *argb)
{
    struct BitMap *bm;

    if ((bm = IGraphics->AllocBitMapTags(SAMPLE_W, SAMPLE_H, 32,
        BMATags_PixelFormat, PIXF_A8R8G8B8,
        BMATags_Clear, TRUE,
    TAG_DONE)) == NULL)
        return NULL;
    IGraphics->BltBitMapTags(
        BLITA_Source, argb,
        BLITA_SrcType, BLITT_ARGB32,
        BLITA_SrcBytesPerRow, SAMPLE_W * 4,
        BLITA_Dest, bm,
        BLITA_DestType, BLITT_BITMAP,
        BLITA_Width, SAMPLE_W,
        BLITA_Height, SAMPLE_H,
    TAG_DONE);
    return AddImage(bm, NULL, SAMPLE_W, SAMPLE_H);
}

/* A stroke of the pen in the text's colour. */
Object *CGUI :: PenSample(int pen)
{
    static const struct Pen pens[PEN_NUM] =
    {
        {PEN_PEN, 4, TRUE, 0}, {PEN_SOFT, 8, TRUE, 100}, {PEN_AIR, 13, TRUE, 60},
        {PEN_MARKER, 5, TRUE, 45}, {PEN_CALLIGRAPHY, 9, TRUE, 45}, {PEN_DITHER, 7, TRUE, 0}
    };
    unsigned char mask[2][SAMPLE_W * SAMPLE_H];
    uint32 argb[SAMPLE_W * SAMPLE_H], rgb[3];
    double x0 = 6, y0 = 7.5;
    int i, box[4];

    memset(mask, 0, sizeof(mask));
    for (i = 1; i <= 28; i++)
    {
        double x = 6 + i, y = 7.5 - 3.5 * sin(i * 2 * M_PI / 28);

        PenSegment(mask[0], SAMPLE_W, SAMPLE_W, SAMPLE_H, &pens[pen], x0, y0, x, y, box);
        x0 = x;
        y0 = y;
    }
    /* The marker is known by a second stroke over the first. */
    if (pen == PEN_MARKER)
        PenSegment(mask[1], SAMPLE_W, SAMPLE_W, SAMPLE_H, &pens[pen], 6, 7, 34, 7, box);
    IGraphics->GetRGB32(m_s->ViewPort.ColorMap, UIPen(TEXTPEN), 1, rgb);
    for (i = 0; i < SAMPLE_W * SAMPLE_H; i++)
    {
        uint32 a = mask[0][i] + (255 - mask[0][i]) * mask[1][i] / 255;

        argb[i] = (a << 24) | ((rgb[0] >> 24) << 16) | ((rgb[1] >> 24) << 8) | (rgb[2] >> 24);
    }
    return SampleImage(argb);
}

/* As RET_... (retouch.h). */
static const char *rettypes[] = {"Smudge", "Blur", "Sharpen", "Lighten", "Darken"};

/* What the Retouch tool does, done to a small picture. */
Object *CGUI :: RetouchSample(int type)
{
    uint32 src[SAMPLE_W * SAMPLE_H], argb[SAMPLE_W * SAMPLE_H];
    unsigned char mask[SAMPLE_W * SAMPLE_H];
    static const struct Pen pen = {PEN_AIR, 9, FALSE, 60};
    int x, y, box[4];

    /* Two colours, stripes, or one colour. */
    for (y = 0; y < SAMPLE_H; y++)
        for (x = 0; x < SAMPLE_W; x++)
        {
            uint32 c = 0xFF3A6EC8;

            if (type == RET_SMUDGE)
                c = x < 16 ? 0xFF3A6EC8 : 0xFFF0B040;
            else if (type == RET_BLUR || type == RET_SHARPEN)
                c = (x / 4) & 1 ? 0xFF3A6EC8 : 0xFFF0F0F0;
            src[y * SAMPLE_W + x] = y < 1 || y > 14 || x < 1 || x > 38 ? 0 : c;
        }
    memcpy(argb, src, sizeof(argb));
    memset(mask, 0, sizeof(mask));
    switch (type)
    {
    case RET_SMUDGE:
        {
            static struct Smudge smudge;

            SmudgeStart(&smudge, (const uint32_t *)argb, SAMPLE_W, SAMPLE_W, SAMPLE_H, 10, 8, 7);
            SmudgeMove(&smudge, (uint32_t *)argb, SAMPLE_W, SAMPLE_W, SAMPLE_H, 10, 95, 8, 7, 28, 7, FALSE, box);
        }
        break;
    case RET_BLUR:
    case RET_SHARPEN:
        /* The right half is done; for Sharpen the left is the soft one. */
        if (!RetouchFull((const uint32_t *)src, (uint32_t *)argb, SAMPLE_W, SAMPLE_W, SAMPLE_H, RET_BLUR, 8, FALSE))
            return NULL;
        for (y = 1; y < 15; y++)
            for (x = 1; x < 39; x++)
                argb[y * SAMPLE_W + x] = ((x >= 20) == (type == RET_BLUR) ? argb : src)[y * SAMPLE_W + x] | 0xFF000000;
        for (y = 0; y < SAMPLE_H; y++)
            for (x = 0; x < SAMPLE_W; x++)
                if (y < 1 || y > 14 || x < 1 || x > 38)
                    argb[y * SAMPLE_W + x] = 0;
        break;
    default:
        PenSegment(mask, SAMPLE_W, SAMPLE_W, SAMPLE_H, &pen, 9, 7, 30, 7, box);
        if (!RetouchFull((const uint32_t *)src, (uint32_t *)argb, SAMPLE_W, SAMPLE_W, SAMPLE_H, type, 9, FALSE))
            return NULL;
        for (x = 0; x < SAMPLE_W * SAMPLE_H; x++)
            argb[x] = RetouchMix(src[x], argb[x], mask[x], FALSE);
    }
    return SampleImage(argb);
}

/* As SEL_... (select.h). */
static const char *seltypes[] = {"Rectangle", "Ellipse", "Free", "Magic wand"};

/* The outline the Select tool draws, dashed, in the text's colour; the
   Magic wand as a wand. */
Object *CGUI :: SelectSample(int type)
{
    static const int fx[] = {8, 14, 21, 30, 33, 27, 20, 12, 6}, fy[] = {4, 1, 4, 2, 9, 14, 11, 14, 10};
    static const signed char star[][2] = {{0, -4}, {0, -3}, {0, 3}, {0, 4}, {-4, 0}, {-3, 0}, {3, 0}, {4, 0},
        {-2, -2}, {2, -2}, {2, 2}, {0, 0}, {0, -1}, {0, 1}, {-1, 0}, {1, 0}};
    uint32 argb[SAMPLE_W * SAMPLE_H], rgb[3], c;
    struct SelArea a;
    int x, y, i;

    IGraphics->GetRGB32(m_s->ViewPort.ColorMap, UIPen(TEXTPEN), 1, rgb);
    c = 0xFF000000 | ((rgb[0] >> 24) << 16) | ((rgb[1] >> 24) << 8) | (rgb[2] >> 24);
    memset(argb, 0, sizeof(argb));
    if (type == SEL_WAND)
    {
        for (i = 0; i < (int)(sizeof(star) / sizeof(star[0])); i++)
            argb[(5 + star[i][1]) * SAMPLE_W + 22 + star[i][0]] = c;
        for (i = 0; i < 9; i++)
            argb[(7 + i) * SAMPLE_W + 20 - i] = argb[(7 + i) * SAMPLE_W + 19 - i] = c;
        return SampleImage(argb);
    }
    if (!(type == SEL_RECT ? SelRect(&a, 5, 1, 34, 14) : type == SEL_ELLIPSE ? SelEllipse(&a, 5, 1, 34, 14) :
        SelPath(&a, fx, fy, sizeof(fx) / sizeof(fx[0]))))
        return NULL;
    for (y = 0; y < SAMPLE_H; y++)
        for (x = 0; x < SAMPLE_W; x++)
            if (SelHas(&a, x, y) && ((x + y) / 2 % 2 == 0) &&
                !(SelHas(&a, x - 1, y) && SelHas(&a, x + 1, y) && SelHas(&a, x, y - 1) && SelHas(&a, x, y + 1)))
                argb[y * SAMPLE_W + x] = c;
    SelFree(&a);
    return SampleImage(argb);
}

/* The choosers' entries, all pages use them; made with each window, in
   its screen's colours. */
void CGUI :: MakePenLabels()
{
    struct Node *node;
    int i;

    FreePenLabels();
    for (i = 0; i < PEN_NUM; i++)
    {
        Object *img = PenSample(i);

        if ((node = IChooser->AllocChooserNode(
            CNA_Text, pentypes[i],
            img != NULL ? CNA_Image : TAG_IGNORE, img,
        TAG_DONE)) == NULL)
            break;      /* the places in the list are the pens' numbers */
        IExec->AddTail(&m_penlabels, node);
    }
    for (i = 0; i < RET_NUM; i++)
    {
        Object *img = RetouchSample(i);

        if ((node = IChooser->AllocChooserNode(
            CNA_Text, rettypes[i],
            img != NULL ? CNA_Image : TAG_IGNORE, img,
        TAG_DONE)) == NULL)
            break;
        IExec->AddTail(&m_retlabels, node);
    }
    for (i = 0; i < SEL_NUM; i++)
    {
        Object *img = SelectSample(i);

        if ((node = IChooser->AllocChooserNode(
            CNA_Text, seltypes[i],
            img != NULL ? CNA_Image : TAG_IGNORE, img,
        TAG_DONE)) == NULL)
            break;
        IExec->AddTail(&m_sellabels, node);
    }
}

/* After the window object. */
void CGUI :: FreePenLabels()
{
    struct Node *node;

    while ((node = IExec->RemHead(&m_penlabels)) != NULL)
        IChooser->FreeChooserNode(node);
    while ((node = IExec->RemHead(&m_retlabels)) != NULL)
        IChooser->FreeChooserNode(node);
    while ((node = IExec->RemHead(&m_sellabels)) != NULL)
        IChooser->FreeChooserNode(node);
}

/* One of the pages with the drawing tools' settings (PENPAGES). */
Object *CGUI :: PenPage(int page)
{
    /* What a pen's own slider is called, does and goes from and to. */
    static const struct {const char *label, *hint; int min, max;} values[PEN_NUM] =
    {
        {NULL, NULL, 0, 0},
        {"Softness", "How far the paint fades out: 0 only at the edge, 100 from the middle on", 0, 100},
        {"Strength", "How strong the paint is where you pass once; it builds up", 1, 100},
        {"Strength", "How much ink it gives; a new stroke on top gives more", 1, 100},
        {"Angle", "How the flat tip is turned, in degrees: 0 lying, 90 standing", 0, 180},
        {NULL, NULL, 0, 0}
    };
    struct PenGads *g = &m_pengads[page];
    BOOL rect = page > PEN_NUM;
    int pen = page % (PEN_NUM + 1);     /* PEN_NUM: the filled shapes, without one */
    BOOL none = pen == PEN_NUM, smooth = none || pen == PEN_PEN || pen == PEN_CALLIGRAPHY;
    Object *aa = NULL, *top = NULL, *value = NULL, *corner = NULL;

    memset(g, 0, sizeof(*g));
    if (smooth)
        aa = CheckBoxObject,
            GA_ID, GADID_ANTIALIAS,
            GA_RelVerify, TRUE,
            GA_Text, "Anti-alias",
            GA_Selected, m_antialias,
        EndObject;
    if (!none)
        top = HGroupObject,
            LAYOUT_AddChild, g->type = (struct Gadget *)ChooserObject,
                GA_ID, GADID_PENTYPE,
                GA_RelVerify, TRUE,
                GA_HintInfo, "What the tool paints with",
                CHOOSER_Labels, &m_penlabels,
                CHOOSER_Selected, pen,
            EndObject,
            smooth ? LAYOUT_AddChild : TAG_IGNORE, aa,
            smooth ? CHILD_WeightedWidth : TAG_IGNORE, 0,
        EndGroup;
    if (!none && values[pen].label != NULL)
        value = SliderObject,
            GA_ID, GADID_PENVALUE,
            GA_RelVerify, TRUE,
            GA_HintInfo, values[pen].hint,
            SLIDER_Min, values[pen].min,
            SLIDER_Max, values[pen].max,
            SLIDER_Level, m_penvalue[pen],
            SLIDER_Orientation, SORIENT_HORIZ,
            SLIDER_LevelFormat, "%ld",
            SLIDER_LevelPlace, PLACETEXT_RIGHT,
            SLIDER_LevelMaxLen, 3,
        EndObject;
    if (rect)
        corner = SliderObject,
            GA_ID, GADID_CORNER,
            GA_RelVerify, TRUE,
            GA_HintInfo, "Rounds the corners: the radius in pixels, 0 for square ones",
            SLIDER_Min, 0,
            SLIDER_Max, CORNER_MAX,
            SLIDER_Level, m_corner,
            SLIDER_Orientation, SORIENT_HORIZ,
            SLIDER_LevelFormat, "%ld",
            SLIDER_LevelPlace, PLACETEXT_RIGHT,
            SLIDER_LevelMaxLen, 3,
        EndObject;
    g->aa = (struct Gadget *)aa;
    g->value = (struct Gadget *)value;
    g->corner = (struct Gadget *)corner;
    return VGroupObject,
        LAYOUT_BevelStyle, BVS_GROUP,
        LAYOUT_VertAlignment, LALIGN_TOP,
        top != NULL ? LAYOUT_AddChild : TAG_IGNORE, top,
        top != NULL ? CHILD_WeightedHeight : TAG_IGNORE, 0,
        LAYOUT_AddChild, g->size = (struct Gadget *)SliderObject,
            GA_ID, GADID_PENSIZE,
            GA_RelVerify, TRUE,
            /* The filled shapes have no pen. */
            GA_Disabled, none,
            SLIDER_Min, 1,
            SLIDER_Max, PENSIZE_MAX,
            SLIDER_Level, m_pensize,
            SLIDER_Orientation, SORIENT_HORIZ,
            SLIDER_LevelFormat, "%ld",
            SLIDER_LevelPlace, PLACETEXT_RIGHT,
            SLIDER_LevelMaxLen, 3,
        EndObject,
        CHILD_Label, LabelObject, LABEL_Text, "Pen size", LabelEnd,
        CHILD_WeightedHeight, 0,
        value != NULL ? LAYOUT_AddChild : TAG_IGNORE, value,
        value != NULL ? CHILD_Label : TAG_IGNORE, value != NULL ? LabelObject, LABEL_Text, values[pen].label, LabelEnd : NULL,
        value != NULL ? CHILD_WeightedHeight : TAG_IGNORE, 0,
        corner != NULL ? LAYOUT_AddChild : TAG_IGNORE, corner,
        corner != NULL ? CHILD_Label : TAG_IGNORE, corner != NULL ? LabelObject, LABEL_Text, "Corner radius", LabelEnd : NULL,
        corner != NULL ? CHILD_WeightedHeight : TAG_IGNORE, 0,
        none ? LAYOUT_AddChild : TAG_IGNORE, aa,
        none ? CHILD_WeightedHeight : TAG_IGNORE, 0,
        /* The rest of the page: the pages have different numbers of rows. */
        LAYOUT_AddChild, SpaceObject, EndObject,
    EndObject;
}

/* The Select tool's page; page 1 the one for the Magic wand. */
Object *CGUI :: SelectPage(int page)
{
    Object *tol = NULL;

    if (page == 1)
        tol = (Object *)(m_wandtolgad = (struct Gadget *)SliderObject,
            GA_ID, GADID_WANDTOL,
            GA_RelVerify, TRUE,
            GA_HintInfo, "How different a colour may be to be selected too: 0 only the same colour, 100 any",
            SLIDER_Min, 0,
            SLIDER_Max, 100,
            SLIDER_Level, m_wandtol,
            SLIDER_Orientation, SORIENT_HORIZ,
            SLIDER_LevelFormat, "%ld",
            SLIDER_LevelPlace, PLACETEXT_RIGHT,
            SLIDER_LevelMaxLen, 3,
        EndObject);
    return VGroupObject,
        LAYOUT_BevelStyle, BVS_GROUP,
        LAYOUT_VertAlignment, LALIGN_TOP,
        LAYOUT_AddChild, m_seltypegad[page] = (struct Gadget *)ChooserObject,
            GA_ID, GADID_SELTYPE,
            GA_RelVerify, TRUE,
            GA_HintInfo, "How you select; hold Shift to add to the selection, Ctrl to take away from it",
            CHOOSER_Labels, &m_sellabels,
            CHOOSER_Selected, m_seltype,
        EndObject,
        CHILD_WeightedHeight, 0,
        tol != NULL ? LAYOUT_AddChild : TAG_IGNORE, tol,
        tol != NULL ? CHILD_Label : TAG_IGNORE, tol != NULL ? LabelObject, LABEL_Text, "Tolerance", LabelEnd : NULL,
        tol != NULL ? CHILD_WeightedHeight : TAG_IGNORE, 0,
        /* A row of equal buttons, as the Layers panel's. */
        LAYOUT_AddChild, HGroupObject,
            LAYOUT_EvenSize, TRUE,
            LAYOUT_AddChild, m_cropgad[page] = SelectButton(GADID_CROPSEL, "cropsel", "Crop to selection"),
            LAYOUT_AddChild, SelectButton(GADID_ICONFROMSEL, "iconfromsel", "New icon from selection"),
            LAYOUT_AddChild, SelectButton(GADID_SELCLEAR, "selclear", "Clear selection"),
        EndGroup,
        CHILD_WeightedHeight, 0,
    EndObject;
}

/* The Retouch tool's page. */
Object *CGUI :: RetouchPage()
{
    struct PenGads *g = &m_pengads[RETPAGE];

    memset(g, 0, sizeof(*g));
    return VGroupObject,
        LAYOUT_BevelStyle, BVS_GROUP,
        LAYOUT_VertAlignment, LALIGN_TOP,
        LAYOUT_AddChild, g->type = (struct Gadget *)ChooserObject,
            GA_ID, GADID_PENTYPE,
            GA_RelVerify, TRUE,
            GA_HintInfo, "What the tool does to the layer",
            CHOOSER_Labels, &m_retlabels,
            CHOOSER_Selected, m_rettype,
        EndObject,
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, g->size = (struct Gadget *)SliderObject,
            GA_ID, GADID_PENSIZE,
            GA_RelVerify, TRUE,
            SLIDER_Min, 1,
            SLIDER_Max, PENSIZE_MAX,
            SLIDER_Level, m_pensize,
            SLIDER_Orientation, SORIENT_HORIZ,
            SLIDER_LevelFormat, "%ld",
            SLIDER_LevelPlace, PLACETEXT_RIGHT,
            SLIDER_LevelMaxLen, 3,
        EndObject,
        CHILD_Label, LabelObject, LABEL_Text, "Pen size", LabelEnd,
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, g->value = (struct Gadget *)SliderObject,
            GA_ID, GADID_PENVALUE,
            GA_RelVerify, TRUE,
            GA_HintInfo, "How much one stroke does; a new stroke on top does more",
            SLIDER_Min, 1,
            SLIDER_Max, 100,
            SLIDER_Level, m_retvalue[m_rettype],
            SLIDER_Orientation, SORIENT_HORIZ,
            SLIDER_LevelFormat, "%ld",
            SLIDER_LevelPlace, PLACETEXT_RIGHT,
            SLIDER_LevelMaxLen, 3,
        EndObject,
        CHILD_Label, LabelObject, LABEL_Text, "Strength", LabelEnd,
        CHILD_WeightedHeight, 0,
        LAYOUT_AddChild, SpaceObject, EndObject,
    EndObject;
}

/* One of the gadgets on the page shown was used. */
void CGUI :: PenGadget(int id)
{
    struct PenGads *g;
    uint32 v = 0;

    if (m_penshown < 0)
        return;
    g = &m_pengads[m_penshown];
    switch (id)
    {
    case GADID_PENTYPE:
        if (g->type == NULL)
            return;
        IIntuition->GetAttr(CHOOSER_Selected, (Object *)g->type, &v);
        if (m_penshown == RETPAGE)
        {
            if (v < RET_NUM)
                m_rettype = (int)v;
        }
        else if (v < PEN_NUM)
            m_pentype[m_mode == GADID_ERASER ? 1 : 0] = (int)v;
        UpdatePenPanel();
        break;
    case GADID_PENSIZE:
        IIntuition->GetAttr(SLIDER_Level, (Object *)g->size, &v);
        m_pensize = (int)v;
        break;
    case GADID_PENVALUE:
        if (g->value == NULL)
            return;
        IIntuition->GetAttr(SLIDER_Level, (Object *)g->value, &v);
        if (m_penshown == RETPAGE)
            m_retvalue[m_rettype] = (int)v;
        else
            m_penvalue[m_penshown % (PEN_NUM + 1)] = (int)v;
        break;
    case GADID_CORNER:
        if (g->corner == NULL)
            return;
        IIntuition->GetAttr(SLIDER_Level, (Object *)g->corner, &v);
        m_corner = (int)v;
        break;
    case GADID_ANTIALIAS:
        if (g->aa == NULL)
            return;
        IIntuition->GetAttr(GA_Selected, (Object *)g->aa, &v);
        m_antialias = v != 0;
        break;
    }
}

/* The main toolbar at the top: the icon file, then the view, then moving
   the image. The gaps are small, as the brush's fields need their
   room too: the bar sets the window's smallest width, which
   has to stay below 1280. */
Object *CGUI :: CreateToolbar()
{
        return HGroupObject,
                LAYOUT_SpaceInner, FALSE,
                LAYOUT_AddChild, ImageButton(GADID_PROJNEW, "projectnew", "New project...", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_PROJOPEN, "projectopen", "Open project...", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_BUILD, "build", "Build the project (Amiga+B)", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, SPACE_MinWidth, 4, EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_NEW, "new", "New icon", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_OPEN, "open", "Open (an icon, or one saved with layers)...", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_SAVE, "save", "Save icon", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_SAVEAS, "saveas", "Save icon as...", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, SPACE_MinWidth, 4, EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_SAVELAYERS, "savelayers", "Save with layers (.iced)", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_SAVELAYERSAS, "savelayersas", "Save with layers as...", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, SPACE_MinWidth, 4, EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_ZOOMIN, "zoom_in", "Zoom in", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_ZOOMOUT, "zoom_out", "Zoom out", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_STATE, "images", "Switch normal/selected image", TRUE, m_state != 0),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_TRANSPARENCY, "transparence", "Edit colours/alpha channel", TRUE, m_alphamode != 0),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_GRID, "grid", "Grid on/off", TRUE, m_grid != 0),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_PALTRANSP, "palettetransparency",
                    "Transparent colours of a palette picture...", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, SPACE_MinWidth, 4, EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_ICONSIZE, "iconsize", "Icon size...", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, SPACE_MinWidth, 4, EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_ARROWUP, "arrowup", "Move image up", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_ARROWDOWN, "arrowdown", "Move image down", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_ARROWLEFT, "arrowleft", "Move image left", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_ARROWRIGHT, "arrowright", "Move image right", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_SYMX, "symleftright", "Symmetry: paint on the left and the right side", TRUE, m_sym[0]),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_SYMY, "symupdown", "Symmetry: paint above and below", TRUE, m_sym[1]),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, SPACE_MinWidth, 4, EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_COPY, "copy", "Copy (the selection or the whole image)", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ImageButton(GADID_PASTE, "paste", "Paste", FALSE, FALSE),
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, SPACE_MinWidth, 6, EndObject,
                CHILD_WeightedWidth, 0,
                /* The brush: shown with the Brush tool (UpdatePenPanel). */
                LAYOUT_AddChild, m_brushpage = (struct Gadget *)PageObject,
                        GA_ID, GADID_BRUSHPAGE,
                        PAGE_Add, SpaceObject, EndObject,
                        PAGE_Add, HGroupObject,
                                LAYOUT_SpaceInner, FALSE,
                                LAYOUT_AddChild, ImageButton(GADID_BRUSHLEFT, "rotateleft", "Turn the brush left (Shift+Z)", FALSE, FALSE),
                                CHILD_WeightedWidth, 0,
                                LAYOUT_AddChild, ImageButton(GADID_BRUSHRIGHT, "rotateright", "Turn the brush right (Z)", FALSE, FALSE),
                                CHILD_WeightedWidth, 0,
                                LAYOUT_AddChild, ImageButton(GADID_BRUSHFLIPX, "flipx", "Flip the brush left to right (X)", FALSE, FALSE),
                                CHILD_WeightedWidth, 0,
                                LAYOUT_AddChild, ImageButton(GADID_BRUSHFLIPY, "flipy", "Flip the brush upside down (Y)", FALSE, FALSE),
                                CHILD_WeightedWidth, 0,
                                LAYOUT_AddChild, SpaceObject, SPACE_MinWidth, 3, EndObject,
                                CHILD_WeightedWidth, 0,
                                LAYOUT_AddChild, m_gad[GADID_BRUSHMODE] = (struct Gadget *)ChooserObject,
                                        GA_ID, GADID_BRUSHMODE,
                                        GA_RelVerify, TRUE,
                                        GA_HintInfo, "How the brush paints",
                                        CHOOSER_LabelArray, brushmodes,
                                        CHOOSER_Selected, m_brushmode,
                                EndObject,
                                CHILD_WeightedWidth, 0,
                                LAYOUT_AddChild, SpaceObject, SPACE_MinWidth, 3, EndObject,
                                CHILD_WeightedWidth, 0,
                                LAYOUT_AddChild, m_gad[GADID_BRUSHANGLE] = (struct Gadget *)IntegerObject,
                                        GA_ID, GADID_BRUSHANGLE,
                                        GA_RelVerify, TRUE,
                                        GA_HintInfo, "The brush's angle in degrees, clockwise ([ and ] turn it 15 degrees)",
                                        INTEGER_Minimum, -FX_ANGLE_MAX + 1,
                                        INTEGER_Maximum, FX_ANGLE_MAX,
                                        INTEGER_Number, 0,
                                        INTEGER_MaxChars, 4,
                                EndObject,
                                CHILD_Label, LabelObject, LABEL_Text, "Angle", LabelEnd,
                                CHILD_WeightedWidth, 0,
                                LAYOUT_AddChild, SpaceObject, SPACE_MinWidth, 3, EndObject,
                                CHILD_WeightedWidth, 0,
                                LAYOUT_AddChild, m_gad[GADID_BRUSHSIZE] = (struct Gadget *)IntegerObject,
                                        GA_ID, GADID_BRUSHSIZE,
                                        GA_RelVerify, TRUE,
                                        GA_HintInfo, "The brush's size in percent of the copy (- and + change it by 10)",
                                        INTEGER_Minimum, FX_SIZE_MIN,
                                        INTEGER_Maximum, FX_SIZE_MAX,
                                        INTEGER_Number, 100,
                                        INTEGER_MaxChars, 3,
                                EndObject,
                                CHILD_Label, LabelObject, LABEL_Text, "Size %", LabelEnd,
                                CHILD_WeightedWidth, 0,
                                LAYOUT_AddChild, m_gad[GADID_BRUSHRESET] = (struct Gadget *)ButtonObject,
                                        GA_ID, GADID_BRUSHRESET,
                                        GA_RelVerify, TRUE,
                                        GA_Text, "Reset",
                                        GA_HintInfo, "The brush as it was copied (angle 0, 100%, no flips)",
                                EndObject,
                                CHILD_WeightedWidth, 0,
                        EndGroup,
                        PAGE_Current, m_mode == GADID_BRUSH ? 1 : 0,
                EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
        EndGroup;
}

/* The paint tools on the left. */
Object *CGUI :: CreateToolbox()
{
        return VGroupObject,
                LAYOUT_SpaceInner, FALSE,
                LAYOUT_AddChild, ImageButton(GADID_SELECT, "select", "Select", TRUE, m_mode == GADID_SELECT),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_FREEHAND, "freehand", "Freehand", TRUE, m_mode == GADID_FREEHAND),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_POINTS, "freehandpoints", "Freehand dots", TRUE, m_mode == GADID_POINTS),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_ERASER, "eraser", "Eraser", TRUE, m_mode == GADID_ERASER),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_LINE, "line", "Line", TRUE, m_mode == GADID_LINE),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_RECTANGLE, "quadrat", "Rectangle", TRUE, m_mode == GADID_RECTANGLE),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_FILLED_RECTANGLE, "quadratfilled", "Filled rectangle", TRUE, m_mode == GADID_FILLED_RECTANGLE),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_ELLIPSE, "elypse", "Ellipse", TRUE, m_mode == GADID_ELLIPSE),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_FILLED_ELLIPSE, "elypsefilled", "Filled ellipse", TRUE, m_mode == GADID_FILLED_ELLIPSE),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_POLYGON, "hexagon", "Polygon", TRUE, m_mode == GADID_POLYGON),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_FILLED_POLYGON, "hexagonfilled", "Filled polygon", TRUE, m_mode == GADID_FILLED_POLYGON),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_FLOOD, "fill", "Fill (an area of one colour)", TRUE, m_mode == GADID_FLOOD),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_GRADTOOL, "gradient", "Gradient (drag from its start to its end)", TRUE, m_mode == GADID_GRADTOOL),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_RETOUCH, "retouch", "Retouch (smudge, blur, sharpen, lighten, darken)", TRUE, m_mode == GADID_RETOUCH),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_BRUSH, "brush", "Brush (paints with the copy)", TRUE, m_mode == GADID_BRUSH),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_PIPETTE, "pipette", "Pick colour", TRUE, m_mode == GADID_PIPETTE),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_TEXT, "text", "Text (click a text to change it)", TRUE, m_mode == GADID_TEXT),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, SpaceObject, SPACE_MinHeight, 12, EndObject,
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_UNDO, "undo", "Undo", FALSE, FALSE),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_REDO, "redo", "Redo", FALSE, FALSE),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, ImageButton(GADID_CLEAR, "delete", "Clear image", FALSE, FALSE),
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
        EndGroup;
}

/* The middle: the zoomed image with its scrollers, and the preview of
   both images at their real size. */
Object *CGUI :: CreateView()
{
        /* The layer list: a checkbox (shown or hidden), the name, and
           "fx" for a layer with effects. */
        if (m_layercols == NULL)
                m_layercols = IListBrowser->AllocLBColumnInfo(3,
                        LBCIA_Column, 0, LBCIA_Weight, 0, LBCIA_Width, 24,
                        LBCIA_Column, 1, LBCIA_Weight, 85,
                        LBCIA_Column, 2, LBCIA_Weight, 15,
                TAG_DONE);
        return HGroupObject,
                LAYOUT_AddChild, HGroupObject,
                        LAYOUT_SpaceInner, FALSE,
                        LAYOUT_AddChild, VGroupObject,
                                LAYOUT_SpaceInner, FALSE,
                                LAYOUT_AddChild, m_spacegad = (struct Gadget *)SpaceObject,
                                        GA_ID, GADID_SPACE,
                                        SPACE_Transparent, TRUE,
                                        GA_ReadOnly, FALSE,
                                        SPACE_MinWidth, 160,
                                        SPACE_MinHeight, 160,
                                        SPACE_RenderHook, &edithook,
                                        SPACE_BevelStyle, BVS_BOX,
                                EndObject,
                                LAYOUT_AddChild, m_horizprop = (struct Gadget *)ScrollerObject,
                                        GA_ID, GADID_HORIZPROP,
                                        GA_RelVerify, TRUE,
                                        SCROLLER_Orientation, SORIENT_HORIZ,
                                        SCROLLER_Arrows, TRUE,
                                EndObject,
                                CHILD_WeightedHeight, 0,
                        EndGroup,
                        LAYOUT_AddChild, VGroupObject,
                                LAYOUT_SpaceInner, FALSE,
                                LAYOUT_AddChild, m_vertprop = (struct Gadget *)ScrollerObject,
                                        GA_ID, GADID_VERTPROP,
                                        GA_RelVerify, TRUE,
                                        SCROLLER_Orientation, SORIENT_VERT,
                                        SCROLLER_Arrows, TRUE,
                                EndObject,
                        EndGroup,
                        CHILD_WeightedWidth, 0,
                EndGroup,
                LAYOUT_AddChild, VGroupObject,
                        LAYOUT_AddChild, m_stateradio = (struct Gadget *)RadioButtonObject,
                                GA_ID, GADID_STATERADIO,
                                GA_RelVerify, TRUE,
                                RADIOBUTTON_Labels, &m_statelabels,
                                RADIOBUTTON_Selected, m_state,
                        EndObject,
                        CHILD_WeightedHeight, 0,
                        LAYOUT_AddChild, m_previewgad[0] = (struct Gadget *)SpaceObject,
                                GA_ID, GADID_PREVIEW0,
                                SPACE_Transparent, TRUE,
                                GA_ReadOnly, FALSE,
                                SPACE_MinWidth, 256,
                                SPACE_MinHeight, 256,
                                SPACE_RenderHook, &previewhook,
                                SPACE_BevelStyle, BVS_BOX,
                                SPACE_DomainBevel, TRUE,
                        EndObject,
                        CHILD_WeightedWidth, 0,
                        CHILD_WeightedHeight, 0,
                        LAYOUT_AddChild, m_previewgad[1] = (struct Gadget *)SpaceObject,
                                GA_ID, GADID_PREVIEW1,
                                SPACE_Transparent, TRUE,
                                GA_ReadOnly, FALSE,
                                SPACE_MinWidth, 256,
                                SPACE_MinHeight, 256,
                                SPACE_RenderHook, &previewhook,
                                SPACE_BevelStyle, BVS_BOX,
                                SPACE_DomainBevel, TRUE,
                        EndObject,
                        CHILD_WeightedWidth, 0,
                        CHILD_WeightedHeight, 0,
                        /* The settings of the tool in use (UpdatePenPanel). */
                        LAYOUT_AddChild, m_penpage = (struct Gadget *)PageObject,
                                GA_ID, GADID_PENPAGE,
                                PAGE_Add, SpaceObject, EndObject,
                                /* The Select tool's. */
                                PAGE_Add, SelectPage(0),
                                /* The Fill tool's. */
                                PAGE_Add, VGroupObject,
                                        LAYOUT_BevelStyle, BVS_GROUP,
                                        LAYOUT_VertAlignment, LALIGN_TOP,
                                        LAYOUT_AddChild, m_tolerancegad = (struct Gadget *)SliderObject,
                                                GA_ID, GADID_TOLERANCE,
                                                GA_RelVerify, TRUE,
                                                GA_HintInfo, "How different a colour may be to be filled too: 0 only the same colour, 100 any",
                                                SLIDER_Min, 0,
                                                SLIDER_Max, 100,
                                                SLIDER_Level, m_tolerance,
                                                SLIDER_Orientation, SORIENT_HORIZ,
                                                SLIDER_LevelFormat, "%ld",
                                                SLIDER_LevelPlace, PLACETEXT_RIGHT,
                                                SLIDER_LevelMaxLen, 3,
                                        EndObject,
                                        CHILD_Label, LabelObject, LABEL_Text, "Tolerance", LabelEnd,
                                        CHILD_WeightedHeight, 0,
                                EndObject,
                                /* The Gradient tool's. */
                                PAGE_Add, VGroupObject,
                                        LAYOUT_BevelStyle, BVS_GROUP,
                                        LAYOUT_VertAlignment, LALIGN_TOP,
                                        LAYOUT_AddChild, m_gradshapegad = (struct Gadget *)ChooserObject,
                                                GA_ID, GADID_GRADSHAPE,
                                                GA_RelVerify, TRUE,
                                                GA_HintInfo, "Linear: along the line you drag. Radial: around its start",
                                                CHOOSER_LabelArray, gradshapes,
                                                CHOOSER_Selected, m_gradradial ? 1 : 0,
                                        EndObject,
                                        CHILD_Label, LabelObject, LABEL_Text, "Shape", LabelEnd,
                                        CHILD_WeightedHeight, 0,
                                        LAYOUT_AddChild, m_gradendgad = (struct Gadget *)ButtonObject,
                                                GA_ID, GADID_GRADEND,
                                                GA_RelVerify, TRUE,
                                                GA_Text, "",
                                                GA_HintInfo, "The colour the gradient ends in, with its alpha; it starts in the current colour",
                                                m_gradpen >= 0 ? BUTTON_BackgroundPen : TAG_IGNORE, m_gradpen,
                                                m_gradpen >= 0 ? BUTTON_FillPen : TAG_IGNORE, m_gradpen,
                                        EndObject,
                                        CHILD_Label, LabelObject, LABEL_Text, "End colour", LabelEnd,
                                        CHILD_WeightedHeight, 0,
                                EndObject,
                                /* The drawing tools': the pens, without and with the corners. */
                                PAGE_Add, PenPage(0),
                                PAGE_Add, PenPage(1),
                                PAGE_Add, PenPage(2),
                                PAGE_Add, PenPage(3),
                                PAGE_Add, PenPage(4),
                                PAGE_Add, PenPage(5),
                                PAGE_Add, PenPage(6),
                                PAGE_Add, PenPage(7),
                                PAGE_Add, PenPage(8),
                                PAGE_Add, PenPage(9),
                                PAGE_Add, PenPage(10),
                                PAGE_Add, PenPage(11),
                                PAGE_Add, PenPage(12),
                                PAGE_Add, PenPage(13),
                                PAGE_Add, RetouchPage(),
                                PAGE_Add, SelectPage(1),
                                PAGE_Current, 0,
                        EndObject,
                        CHILD_WeightedHeight, 0,
                        LAYOUT_AddChild, VGroupObject,
                                LAYOUT_BevelStyle, BVS_GROUP,
                                LAYOUT_Label, "Layers",
                                LAYOUT_AddChild, HGroupObject,
                                        LAYOUT_EvenSize, TRUE,
                                        /* No space between them: the row is as wide as the previews. */
                                        LAYOUT_SpaceInner, FALSE,
                                        LAYOUT_AddChild, m_layergad[0] = LayerButton(GADID_LAYERADD, "layeradd", "Adds a layer, a text layer or a shared layer"),
                                        LAYOUT_AddChild, m_layergad[1] = LayerButton(GADID_LAYERREM, "layerremove", "Removes the current layer"),
                                        LAYOUT_AddChild, m_layergad[2] = LayerButton(GADID_LAYERMERGE, "layermerge", "Merges the current layer into the one below"),
                                        LAYOUT_AddChild, m_layergad[3] = LayerButton(GADID_LAYERNAME, "layerrename", "Edits the current layer: its name, its text or its shared file"),
                                        /* Effects and Transform work on the layers: with the layer buttons. */
                                        LAYOUT_AddChild, ImageButton(GADID_EFFECTS, "effects", "Opens the effects for the current layer...", FALSE, FALSE),
                                        LAYOUT_AddChild, ImageButton(GADID_TRANSFORM, "transform", "Size, rotation and flips of the layers...", FALSE, FALSE),
                                        LAYOUT_AddChild, m_layergad[4] = LayerButton(GADID_LAYERUP, "layerup", "Moves the current layer up"),
                                        LAYOUT_AddChild, m_layergad[5] = LayerButton(GADID_LAYERDOWN, "layerdown", "Moves the current layer down"),
                                EndGroup,
                                CHILD_WeightedHeight, 0,
                                LAYOUT_AddChild, m_layerlist = (struct Gadget *)ListBrowserObject,
                                        GA_ID, GADID_LAYERLIST,
                                        GA_RelVerify, TRUE,
                                        LISTBROWSER_Labels, &m_layerlabels,
                                        LISTBROWSER_ColumnInfo, m_layercols,
                                        LISTBROWSER_ShowSelected, TRUE,
                                        LISTBROWSER_AutoFit, TRUE,
                                EndObject,
                                /* Low: the window must fit a screen 1050 pixels high. */
                                CHILD_MinHeight, 32,
                        EndGroup,
                EndGroup,
                CHILD_WeightedWidth, 0,
        EndGroup;
}

/* The colours at the bottom of the main window and in the colour window:
   palette, brightness, colour wheel and the RGBA sliders, made into g[]. */
Object *CGUI :: CreateColors(struct Gadget **g)
{
        uint32 triplet[3];

        IGraphics->GetRGB32(m_s->ViewPort.ColorMap, m_pens[m_activepen], 1, triplet);
        SetRedComponent(triplet[0] >> 24);
        SetGreenComponent(triplet[1] >> 24);
        SetBlueComponent(triplet[2] >> 24);
        return HGroupObject,
                        StartMember, g[GADID_PALETTE] = (struct Gadget *)PaletteObject,
                                GA_ID, GADID_PALETTE,
                                PALETTE_NumColors, COLORS,
                                PALETTE_ColorTable, m_pens,
                                PALETTE_Colour, m_activepen,
                                GA_RelVerify, TRUE,
                        EndMember,
                        CHILD_MinWidth, 212,
                        StartMember, g[GADID_GRADIENT] = (struct Gadget *)GradientObject,
                                GA_ID,                                  GADID_GRADIENT,
                                GRAD_KnobPixels,                20,
                                PGA_Freedom,                     LORIENT_VERT,
                        EndMember,
                        CHILD_WeightedWidth, 0,
                        CHILD_MinWidth, 24,
                        StartMember, g[GADID_COLORWHEEL] = (struct Gadget *)ColorWheelObject,
                                GA_ID, GADID_COLORWHEEL,
                                WHEEL_Screen, m_s,
                                WHEEL_GradientSlider,   g[ GADID_GRADIENT ],
                                WHEEL_KeepAspect, TRUE,
                                WHEEL_Red, triplet[0],
                                WHEEL_Green, triplet[1],
                                WHEEL_Blue, triplet[2],
                                GA_FollowMouse, TRUE,
                                GA_Previous, g[ GADID_GRADIENT ],
                                GA_RelVerify, TRUE,
                        EndMember,
                        CHILD_WeightedWidth, 0,
                        CHILD_MinWidth, 110,
                        CHILD_MaxWidth, 110,
                        StartMember, VGroupObject,
                        LAYOUT_SpaceInner, FALSE,
                        LAYOUT_VertAlignment, LALIGN_CENTER,
                        StartMember, g[ GADID_RED ] = (struct Gadget *)SliderObject,
                                GA_ID,                                  GADID_RED,
                                GA_RelVerify,                   TRUE,
                                SLIDER_Level,                   m_red,
                                SLIDER_Orientation,     SORIENT_HORIZ,
                                SLIDER_Max,                     255,
                                SLIDER_LevelFormat,     "%3ld",
                                SLIDER_LevelHook,             &levelhook,
                                SLIDER_DispHook,              &sliderdisphook,
                                SLIDER_Ticks,                   16,
                                SLIDER_TickSize,                2,
                        EndMember,
                        Label("Red"),
                        CHILD_WeightedHeight,   0,
                        CHILD_MinWidth,                 128,
                        CHILD_MaxWidth,                 256,
                        StartMember, g[ GADID_GREEN ] = (struct Gadget *)SliderObject,
                                GA_ID,                                  GADID_GREEN,
                                GA_RelVerify,                   TRUE,
                                SLIDER_Level,                         m_green,
                                SLIDER_Orientation,     SORIENT_HORIZ,
                                SLIDER_Max,                     255,
                                SLIDER_LevelFormat,     "%3ld",
                                SLIDER_LevelHook,             &levelhook,
                                SLIDER_DispHook,              &sliderdisphook,
                                SLIDER_Ticks,                   16,
                                SLIDER_TickSize,                2,
                        EndMember,
                        Label("Green"),
                        CHILD_WeightedHeight,   0,
                        CHILD_MaxWidth,                 256,
                        StartMember, g[ GADID_BLUE ] = (struct Gadget *)SliderObject,
                                GA_ID,                                  GADID_BLUE,
                                GA_RelVerify,                   TRUE,
                                SLIDER_Level,                         m_blue,
                                SLIDER_Orientation,     SORIENT_HORIZ,
                                SLIDER_Max,                     255,
                                SLIDER_LevelFormat,     "%3ld",
                                SLIDER_LevelHook,             &levelhook,
                                SLIDER_DispHook,              &sliderdisphook,
                                SLIDER_Ticks,                   16,
                                SLIDER_TickSize,                2,
                        EndMember,
                        Label("Blue"),
                        CHILD_WeightedHeight,   0,
                        CHILD_MaxWidth,                 256,
                        StartMember, g[ GADID_ALPHA ] = (struct Gadget *)SliderObject,
                                GA_ID,                                  GADID_ALPHA,
                                SLIDER_Level,                   m_alpha,
                                SLIDER_Orientation,     SORIENT_HORIZ,
                                SLIDER_Max,                     255,
                                SLIDER_LevelFormat,     "%3ld",
                                SLIDER_LevelHook,             &levelhook,
                                SLIDER_DispHook,              &sliderdisphook,
                                GA_RelVerify,                   TRUE,
                                SLIDER_Ticks,                   16,
                                SLIDER_TickSize,                2,
                        EndMember,
                        Label("Alpha"),
                        CHILD_WeightedHeight,   0,
                        CHILD_MaxWidth,                 256,
                        EndVGroup,
                EndHGroup;
}

/* The 32 palette pens, from the settings. */
BOOL CGUI :: ObtainPens(CConfig *cfg)
{
    int i;

    for (i = 0; i < COLORS; i++)
    {
        /* Exclusive: iconed changes their colours, and on Workbench other
           programs must not get them. */
        if ((m_pens[i] = IGraphics->ObtainPen(m_s->ViewPort.ColorMap, -1, cfg->colors[i * 3], cfg->colors[(i * 3) + 1], cfg->colors[(i * 3) + 2], PEN_EXCLUSIVE)) == -1)
           break;
    }
    if (i < COLORS)
    {
        while (--i >= 0)
            IGraphics->ReleasePen(m_s->ViewPort.ColorMap, m_pens[i]);
        return FALSE;
    }
    m_haspens = TRUE;
    /* A missing shared layer's name in the Layers panel: red, lighter on
       a dark screen. */
    ObtainRedPen();
    ObtainGradPen();
    return TRUE;
}

/* The pen of the Gradient tool's end colour, and its button in it. */
void CGUI :: ObtainGradPen()
{
    struct Window *win = NULL;
    LONG pen = IGraphics->ObtainBestPen(m_s->ViewPort.ColorMap, ((m_gradend >> 16) & 0xFF) * 0x01010101,
        ((m_gradend >> 8) & 0xFF) * 0x01010101, (m_gradend & 0xFF) * 0x01010101,
        OBP_Precision, PRECISION_EXACT, TAG_DONE);

    if (pen < 0)
        return;
    if (m_win != NULL && m_gradendgad != NULL)
    {
        IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
        IIntuition->RefreshSetGadgetAttrs(m_gradendgad, win, NULL, BUTTON_BackgroundPen, pen, BUTTON_FillPen, pen, TAG_DONE);
    }
    if (m_gradpen >= 0)
        IGraphics->ReleasePen(m_s->ViewPort.ColorMap, m_gradpen);
    m_gradpen = pen;
}

/* The pen of a missing shared layer's name: the explorer's red
   (Settings), the light or the dark one. */
void CGUI :: ObtainRedPen()
{
    uint32 c;

    if (m_redpen >= 0)
        IGraphics->ReleasePen(m_s->ViewPort.ColorMap, m_redpen);
    c = g_uicol.rgb[DarkBackground(m_s) ? UIC_BAD_DARK : UIC_BAD];
    m_redpen = IGraphics->ObtainBestPen(m_s->ViewPort.ColorMap, ((c >> 16) & 0xFF) * 0x01010101,
        ((c >> 8) & 0xFF) * 0x01010101, (c & 0xFF) * 0x01010101, OBP_Precision, PRECISION_GUI, TAG_DONE);
}

/* Draw the zoomed image and the preview again. */
void CGUI :: Redraw()
{
    struct Window *win;

    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
    RedrawPreview();
    UpdateCoords(m_coordvx, m_coordvy, m_coordin);
}

/* ---- Images ---------------------------------------------------------------

   bitmap.image keeps the picture's datatype object, and with it the file,
   for as long as the image exists. iconed reads each picture once into a
   bitmap of its own and disposes the datatype object at once, so no file
   stays locked; FreeImages() frees the images and bitmaps at the end. */

struct BitMap *CGUI :: ReadImage(const char *name, uint32 *width, uint32 *height)
{
    Object *dto;
    struct BitMapHeader *bmh = NULL;
    struct BitMap *bm = NULL;
    uint32 *argb, i, alpha = FALSE;
    APTR oldwin;

    oldwin = IDOS->SetProcWindow((APTR)-1);
    dto = IDataTypes->NewDTObject(name,
        DTA_GroupID, GID_PICTURE,
        PDTA_DestMode, PMODE_V43,
        PDTA_Remap, FALSE,
    TAG_DONE);
    IDOS->SetProcWindow(oldwin);
    if (dto == NULL)
        return NULL;
    IDataTypes->GetDTAttrs(dto, PDTA_AlphaChannel, &alpha, TAG_DONE);
    if (IDataTypes->GetDTAttrs(dto, PDTA_BitMapHeader, &bmh, TAG_DONE) == 1 && bmh != NULL)
    {
        *width = bmh->bmh_Width;
        *height = bmh->bmh_Height;
        if ((argb = (uint32 *)calloc(*width * *height, 4)) != NULL)
        {
            IIntuition->IDoMethod(dto, PDTM_READPIXELARRAY, argb, PBPAFMT_ARGB, *width * 4, 0, 0, *width, *height);
            if (!alpha)     /* no alpha channel: opaque */
                for (i = 0; i < *width * *height; i++)
                    argb[i] |= 0xFF000000;
            if ((bm = IGraphics->AllocBitMapTags(*width, *height, 32,
                BMATags_PixelFormat, PIXF_A8R8G8B8,
                BMATags_Clear, TRUE,
            TAG_DONE)) != NULL)
                IGraphics->BltBitMapTags(
                    BLITA_Source, argb,
                    BLITA_SrcType, BLITT_ARGB32,
                    BLITA_SrcBytesPerRow, *width * 4,
                    BLITA_Dest, bm,
                    BLITA_DestType, BLITT_BITMAP,
                    BLITA_Width, *width,
                    BLITA_Height, *height,
                TAG_DONE);
            free(argb);
        }
    }
    IDataTypes->DisposeDTObject(dto);
    return bm;
}

/* The images for the Effects and Transform windows: Undo (0), Redo (1),
   the arrows up, down, left, right (2-5), turn left, right, half (6-8)
   and the centre (9); made once and kept until FreeImages(); NULL when
   there is none. */
Object *CGUI :: ToolbarImage(int which)
{
    static const char *names[10][2] =
    {
        {"undo", "undo_s"}, {"redo", "redo_s"}, {"arrowup", "arrowup_s"},
        {"arrowdown", "arrowdown_s"}, {"arrowleft", "arrowleft_s"}, {"arrowright", "arrowright_s"},
        {"rotateleft", "rotateleft_s"}, {"rotateright", "rotateright_s"},
        {"rotatehalf", "rotatehalf_s"}, {"transformcentre", "transformcentre_s"}
    };

    if (m_fximage[which] == NULL)
        m_fximage[which] = MakeImage(TBImage(names[which][0]), TBImage(names[which][1]));
    return m_fximage[which];
}

/* An image from a picture file, with a second picture for the selected
   (pressed) state; NULL when the first picture cannot be read. */
Object *CGUI :: MakeImage(const char *name, const char *selname)
{
    struct BitMap *bm, *selbm = NULL;
    uint32 w, h, sw = 0, sh = 0;

    if (m_numimages >= MAXIMAGES)
        return NULL;
    if ((bm = ReadImage(name, &w, &h)) == NULL)
        return NULL;
    if (selname != NULL && (selbm = ReadImage(selname, &sw, &sh)) != NULL && (sw != w || sh != h))
    {
        IGraphics->FreeBitMap(selbm);
        selbm = NULL;
    }
    return AddImage(bm, selbm, w, h);
}

/* An image of bm, and selbm (or NULL) for the selected state; both are
   freed with it (FreeImages), or here when there is none (NULL). */
Object *CGUI :: AddImage(struct BitMap *bm, struct BitMap *selbm, uint32 w, uint32 h)
{
    Object *img = NULL;

    if (m_numimages < MAXIMAGES)
        img = (Object *)IIntuition->NewObject(IBitMap->BITMAP_GetClass(), NULL,
        BITMAP_Screen, m_s,
        BITMAP_BitMap, bm,
        BITMAP_Width, w,
        BITMAP_Height, h,
        selbm != NULL ? BITMAP_SelectBitMap : TAG_IGNORE, selbm,
        BITMAP_SelectWidth, w,
        BITMAP_SelectHeight, h,
        BITMAP_Masking, TRUE,
        BITMAP_HasAlpha, TRUE,
    TAG_DONE);
    if (img == NULL)
    {
        IGraphics->FreeBitMap(bm);
        if (selbm != NULL)
            IGraphics->FreeBitMap(selbm);
        return NULL;
    }
    m_images[m_numimages] = img;
    m_imagebm[m_numimages][0] = bm;
    m_imagebm[m_numimages][1] = selbm;
    m_numimages++;
    return img;
}

/* After the window object (button.gadget and clicktab.gadget do not
   dispose of their images). */
void CGUI :: FreeImages()
{
    while (m_numimages > 0)
    {
        m_numimages--;
        IIntuition->DisposeObject(m_images[m_numimages]);
        IGraphics->FreeBitMap(m_imagebm[m_numimages][0]);
        if (m_imagebm[m_numimages][1] != NULL)
            IGraphics->FreeBitMap(m_imagebm[m_numimages][1]);
    }
    m_closeimage = NULL;
    m_splash = NULL;
    memset(m_fximage, 0, sizeof(m_fximage));
}

void CGUI :: FreeStateLabels()
{
    struct Node *node;

    while ((node = IExec->RemHead(&m_statelabels)) != NULL)
        IRadioButton->FreeRadioButtonNode(node);
}

/* Which image is edited: 0 normal, 1 selected. The toolbar button and
   the radio buttons above the previews follow. */
void CGUI :: SetState(int state)
{
    struct Window *win;

    CancelStroke();
    EndPolygon();
    /* The alpha image is the true one while the alpha channel is edited. */
    if (m_alphamode)
        CopyAlphaToARGB();
    m_state = state ? 1 : 0;
    if (m_alphamode)
        CopyARGBToAlpha();
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    IIntuition->RefreshSetGadgetAttrs(m_gad[GADID_STATE], win, NULL, GA_Selected, m_state, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(m_stateradio, win, NULL, RADIOBUTTON_Selected, m_state, TAG_DONE);
    /* The layer may be text in one image only: the tools follow. */
    LayersChanged();
}

void CGUI :: RedrawPreview()
{
    struct Window *win;

    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    IIntuition->DoGadgetMethod(m_previewgad[0], win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
    IIntuition->DoGadgetMethod(m_previewgad[1], win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
}

int CGUI :: Setup(CConfig *cfg, CProject *proj, BOOL shown)
{
        if (proj == NULL)
        {
            proj = new CProject;
            proj->LoadDefaultIcon(WBPROJECT);
            proj->SetName(defname);
        }
        m_proj  = proj;
        m_cfg   = cfg;
        if (!OpenScreenPart(cfg->GetOwnScreen() || cfg->GetDark()))
            return FAILURE;
        edithook.h_Data = this;
        ctxhook.h_Data = this;
        CreateContextMenus();
        previewhook.h_Data = this;
        idcmphook.h_Data = this;
        sliderdisphook.h_Data = this;
        {
            static const char *statenames[] = { "Normal image", "Selected image" };
            struct Node *node;

            for (int i = 0; i < 2; i++)
                if ((node = IRadioButton->AllocRadioButtonNode(0, RBNA_Label, statenames[i], TAG_DONE)) != NULL)
                    IExec->AddTail(&m_statelabels, node);
        }
        m_appport = IExec->CreateMsgPort();
        if ((m_port = IExec->CreateMsgPort()) != NULL)
        {
            m_tempbm = AllocARGB(256, 256);
            if (m_tempbm != NULL && AddDoc(proj))
            {
                m_hidden = !shown;
                if (OpenMainWindow())
                {
                    if (shown)
                        ScreenNote();
                    return SUCCESS;
                }
                m_hidden = FALSE;
            }
            m_stateradio = NULL;
            m_previewgad[0] = m_previewgad[1] = NULL;
            m_tabsgad = NULL;
            {
                struct Node *node;

                while ((node = IExec->RemHead(&m_tablabels)) != NULL)
                    IClickTab->FreeClickTabNode(node);
            }
            if (m_curdoc >= 0)
            {
                StoreDoc();
                while (m_numdocs > 0)
                    FreeDocAt(m_numdocs - 1);
                m_curdoc = -1;
            }
            else
            {
                proj->FreeIcon();
                delete proj;
            }
            m_proj = NULL;
            if (m_tempbm != NULL)
                IGraphics->FreeBitMap(m_tempbm);
            m_tempbm = NULL;
            IExec->DeleteMsgPort(m_port);
            m_port = NULL;
        }
        if (m_appport != NULL)
        {
            IExec->DeleteMsgPort(m_appport);
            m_appport = NULL;
        }
        FreeImages();
        FreeStateLabels();
        FreePenLabels();
        IListBrowser->FreeListBrowserList(&m_layerlabels);
        if (m_layercols != NULL)
            IListBrowser->FreeLBColumnInfo(m_layercols);
        m_layercols = NULL;
        FreeContextMenus();
        CloseScreenPart();
        return FAILURE;
}

/* Opens the main window on m_s, with the open icons; FALSE when it
   can't (nothing of it is left then but the images, for FreeImages). */
BOOL CGUI :: OpenMainWindow()
{
    struct Window *win;
    struct IBox box;
    uint32 sigmask;
    Object *work, *body;

    box = *m_cfg->GetWinBox(m_ownscreen);
    if (box.Width == 0 || box.Height == 0)
    {
        box.Left = 0;
        box.Top = m_s->BarHeight + 1;
        box.Width = m_s->Width;
        box.Height = m_s->Height - box.Top;
    }
    /* A place kept from a bigger screen. */
    if (box.Width > m_s->Width)
        box.Width = m_s->Width;
    if (box.Height > m_s->Height)
        box.Height = m_s->Height;
    if (box.Left < 0 || box.Left + box.Width > m_s->Width)
        box.Left = m_s->Width - box.Width;
    if (box.Top < 0 || box.Top + box.Height > m_s->Height)
        box.Top = m_s->Height - box.Height;
    /* The close button of the tabs: a black X. */
    m_closeimage = MakeImage("PROGDIR:Images/tabclose", "PROGDIR:Images/tabclose_s");
    MakePenLabels();
    /* The toolbox, the tabs, the view and the colours. */
    work = HGroupObject,
        LAYOUT_AddChild, CreateToolbox(),
        CHILD_WeightedWidth, 0,
        LAYOUT_AddChild, VGroupObject,
            LAYOUT_SpaceInner, FALSE,
            LAYOUT_AddChild, m_tabsgad = (struct Gadget *)ClickTabObject,
                GA_ID, GADID_TABS,
                GA_RelVerify, TRUE,
                CLICKTAB_Labels, &m_tablabels,
                CLICKTAB_Current, m_curdoc,
                GA_Underscore, 0,       /* a "_" in the name is just that */
                CLICKTAB_LabelTruncate, TRUE,
                CLICKTAB_AutoFit, TRUE,
                CLICKTAB_CloseImage, m_closeimage,
            EndObject,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, CreateView(),
            LAYOUT_AddChild, CreateColors(m_gad),
            CHILD_WeightedHeight, 0,
            CHILD_MinHeight, 110,
        EndGroup,
    EndGroup;
    /* With a project, the explorer at the left, and a bar to drag
       between it and the rest. */
    m_hasexplorer = m_projfile[0] != '\0';
    m_expgad = NULL;
    m_expwork = (struct Gadget *)work;
    m_bodygad = m_rootgad = NULL;
    if (m_hasexplorer && work != NULL)
    {
        /* Weights are percentages (layout.gadget takes no more than
           100). Rounded, so the share measured back gives the same
           weight and the width does not drift. */
        int32 pct = (m_expshare + 5) / 10;

        if (pct < 5)
            pct = 5;
        if (pct > 60)
            pct = 60;
        body = HGroupObject,
            LAYOUT_AddChild, CreateExplorer(),
            CHILD_WeightedWidth, pct,
            CHILD_MinWidth, 60,
            LAYOUT_WeightBar, TRUE,
            LAYOUT_AddChild, work,
            CHILD_WeightedWidth, 100 - pct,
        EndGroup;
    }
    else
        /* In a group of its own, so that opening a project can put the
           explorer beside it (AddExplorer) without a new window. */
        body = work == NULL ? NULL : HGroupObject,
            LAYOUT_AddChild, work,
        EndGroup;
    m_bodygad = body;
    m_win = WindowObject,
        WA_Left,        box.Left,
        WA_Top,         box.Top,
        WA_Width,       box.Width,
        WA_Height,      box.Height,
        WA_Title,       m_proj != NULL ? m_proj->GetName() : scrname,
        WA_ScreenTitle, scrname,
        WA_CloseGadget, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar,     TRUE,
        WA_SizeGadget,  TRUE,
        WA_Activate,    !m_hidden,
        WA_Hidden,      m_hidden,
        WA_ReportMouse, TRUE,
        WA_IDCMP,       IDCMP_CLOSEWINDOW | IDCMP_IDCMPUPDATE | IDCMP_NEWSIZE | IDCMP_RAWKEY | IDCMP_MOUSEMOVE | IDCMP_INTUITICKS | IDCMP_EXTENDEDMOUSE | IDCMP_INACTIVEWINDOW | IDCMP_ACTIVEWINDOW,
        ScreenTag(),    m_s,
        WINDOW_GadgetHelp,      TRUE,
        WINDOW_IDCMPHook,       &idcmphook,
        /* The wheel over the explorer scrolls it (its GM_HANDLESCROLL). */
        WINDOW_BuiltInScroll,   TRUE,
        WINDOW_IDCMPHookBits,   IDCMP_IDCMPUPDATE | IDCMP_NEWSIZE | IDCMP_EXTENDEDMOUSE,
        WINDOW_MenuStrip,       m_menustrip,
        WINDOW_AppPort,         m_appport,
        WINDOW_AppWindow,       m_appport != NULL,
        WA_ContextMenuHook,     &ctxhook,
        WINDOW_Layout, m_rootgad = VGroupObject,
            LAYOUT_DeferLayout, TRUE,
            LAYOUT_AddChild, CreateToolbar(),
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, body,
        EndGroup,
    EndObject;
    if (m_win != NULL && (win = RA_OpenWindow(m_win)) != NULL)
    {
        IIntuition->SetGadgetAttrs(m_gad[GADID_COLORWHEEL], win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
        IIntuition->SetGadgetAttrs(m_gad[GADID_GRADIENT], win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
        IIntuition->SetGadgetAttrs(m_horizprop, win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
        IIntuition->SetGadgetAttrs(m_vertprop, win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
        IIntuition->SetGadgetAttrs(m_spacegad, win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
        IIntuition->SetGadgetAttrs(m_previewgad[0], win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
        IIntuition->SetGadgetAttrs(m_previewgad[1], win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
        IIntuition->GetAttr(WINDOW_SigMask, m_win, &sigmask);
        m_sigmask = sigmask | (1L << m_port->mp_SigBit);
        if (m_appport != NULL)
            m_sigmask |= 1L << m_appport->mp_SigBit;
        m_gadsoff = 2;      /* a new menu strip: set its items */
        m_expfresh = FALSE;
        /* New scrollers are at 0: the margins of the window before
           would put the icon out of view. */
        m_marginx = m_marginy = 0;
        ShowDoc();
        UpdatePenPanel();
        return TRUE;
    }
    /* No context-menu hook may reach the tree or the previews while
       they go. */
    m_expgad = NULL;
    m_previewgad[0] = m_previewgad[1] = NULL;
    if (m_win != NULL)
    {
        IExec->ObtainSemaphore(&m_expsem);
        IIntuition->DisposeObject(m_win);
        IExec->ReleaseSemaphore(&m_expsem);
    }
    m_win = NULL;
    m_stateradio = NULL;
    m_previewgad[0] = m_previewgad[1] = NULL;
    m_tabsgad = NULL;
    m_expgad = NULL;
    m_expwork = NULL;
    m_bodygad = m_rootgad = NULL;
    return FALSE;
}

void CGUI :: Shutdown()
{
    struct MyMessage *mymsg;
    struct Node *node;

        /* The progress window (a project opening when a quit came). */
        ProgressDone();
        /* No context-menu hook may reach the tree or the previews while
           they go. */
        m_expgad = NULL;
        m_previewgad[0] = m_previewgad[1] = NULL;
        if (m_win != NULL)
        {
            IExec->ObtainSemaphore(&m_expsem);
            IIntuition->DisposeObject(m_win);
            IExec->ReleaseSemaphore(&m_expsem);
        }
        m_win = NULL;
        m_tabsgad = NULL;
        m_expgad = NULL;
        m_expwork = NULL;
    m_bodygad = m_rootgad = NULL;
        IExec->ObtainSemaphore(&m_expsem);
        FreeExplorerList();
        IExec->ReleaseSemaphore(&m_expsem);
        FreeContextMenus();
        while ((node = IExec->RemHead(&m_tablabels)) != NULL)
            IClickTab->FreeClickTabNode(node);
        FreeImages();
        FreeStateLabels();
        FreePenLabels();
        IListBrowser->FreeListBrowserList(&m_layerlabels);
        if (m_layercols != NULL)
            IListBrowser->FreeLBColumnInfo(m_layercols);
        m_layercols = NULL;
        ClearSelection();
        free(m_selx); free(m_sely);
        m_selx = m_sely = NULL;
        m_selmax = 0;
        free(m_sbase); free(m_sbuf); free(m_slayer); free(m_smask); free(m_air); free(m_bpsave);
        m_sbase = m_sbuf = m_slayer = NULL;
        m_smask = NULL;
        FreeClipboard();
        if (m_curdoc >= 0)
        {
            StoreDoc();
            while (m_numdocs > 0)
                FreeDocAt(m_numdocs - 1);
            m_curdoc = -1;
            m_proj = NULL;
        }
        CloseScreenPart();
        while ((mymsg = (struct MyMessage *)IExec->GetMsg(m_port)) != NULL)
            IExec->FreeMem(mymsg, sizeof(struct MyMessage));
        IExec->DeleteMsgPort(m_port);
        if (m_appport != NULL)
        {
            /* The window (and so the AppWindow) is gone: answer what is left. */
            struct Message *am;

            while ((am = IExec->GetMsg(m_appport)) != NULL)
                IExec->ReplyMsg(am);
            IExec->DeleteMsgPort(m_appport);
            m_appport = NULL;
        }
        IGraphics->FreeBitMap(m_tempbm);
}
