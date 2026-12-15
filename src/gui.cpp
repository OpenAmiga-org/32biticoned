
#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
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
#include "gui.h"
#include "config.h"
#include "project.h"
#include <stdio.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <string.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/colorwheel.h>
#include <proto/Picasso96API.h>

#define min(a,b) ((a)<(b)?(a):(b))
#define max(a,b) ((a)>(b)?(a):(b))

ULONG editfunc(struct Hook *hook, APTR space, struct gpRender *gpr);
ULONG previewfunc(struct Hook *hook, APTR space, struct gpRender *gpr);
ULONG idcmpfunc(struct Hook *hook, APTR window, struct IntuiMessage *msg);
ULONG sliderdispfunc(struct Hook *hook, APTR slider, struct TagItem *tags);
ULONG levelfunc(struct Hook *hook, APTR slider, struct TagItem *tags);

char *RequestFile(struct Window *parentwin, BOOL savemode, char *drawer, char *iconname);
char *RequestPicFile(struct Window *parentwin, BOOL savemode, char *drawer);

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
char scrname[]="Icon Editor NG (C)2010-2011 Robert Szacki";

UWORD areapt[]={0xF0F0, 0xF0F0, 0xF0F0, 0xF0F0, 0x0F0F, 0x0F0F, 0x0F0F, 0x0F0F,
0xF0F0, 0xF0F0, 0xF0F0, 0xF0F0, 0x0F0F, 0x0F0F, 0x0F0F, 0x0F0F};

int icontypes[]={WBDISK, WBDRAWER, WBTOOL, WBPROJECT, WBGARBAGE};

extern uint32 colortable[256];
struct BitMap *g_friendbm;

struct NewMenu mymenu[]=
{
    {NM_TITLE, "Project", 0, 0, 0, 0},
    {NM_ITEM,  "New Icon       ", "N", 0, 0, 0},
    {NM_ITEM, NM_BARLABEL, 0, 0, 0, 0},
    {NM_ITEM,  "Load Icon...   ", "O", 0, 0, 0},
    {NM_ITEM, NM_BARLABEL, 0, 0, 0, 0},
    {NM_ITEM,  "Save Icon      ", "S", 0, 0, 0},
    {NM_ITEM,  "Save Icon as...", "A", 0, 0, 0},
    {NM_ITEM, NM_BARLABEL, 0, 0, 0, 0},
    {NM_ITEM,  "Quit           ", "Q", 0, 0, 0},
    {NM_TITLE, "Icon Type", 0, 0, 0, 0},
    {NM_ITEM,  "Disk   ", "1", CHECKIT, 30, 0}, // 1
    {NM_ITEM,  "Drawer ", "2", CHECKIT, 29, 0}, // 2
    {NM_ITEM,  "Tool   ", "3", CHECKIT, 27, 0}, // 4
    {NM_ITEM,  "Project", "4", CHECKIT|CHECKED, 23, 0}, // 8
    {NM_ITEM,  "Garbage", "5", CHECKIT, 15, 0}, // 16
    {NM_TITLE, "Sketchboard", 0, 0, 0, 0},
    {NM_ITEM,  "Set sketchboard", "K", 0, 0, 0},
    {NM_TITLE, "Images", 0, 0, 0, 0},
    {NM_ITEM, "Copy Image   ", "C", 0, 0, 0},
    {NM_ITEM, NM_BARLABEL, 0, 0, 0, 0},
    {NM_ITEM, "Load Image...", "J", 0, 0, 0},
    {NM_END}
};

char drawer[1024]="", picdrawer[1024]="", wintitle[256];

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

        IIntuition->GetAttr(WHEEL_HSB, (Object *)m_gad[GADID_COLORWHEEL], (uint32 *)&hsb);
        IIntuition->GetAttr(WINDOW_Window, m_palettewin, (uint32 *)&win);
        IColorWheel->ConvertHSBToRGB(&hsb, &rgb);
        IIntuition->SetGadgetAttrs((struct Gadget *)m_gad[GADID_RED], win, NULL, SLIDER_Level, rgb.cw_Red >> 24, TAG_DONE);
        IIntuition->SetGadgetAttrs((struct Gadget *)m_gad[GADID_GREEN], win, NULL, SLIDER_Level, rgb.cw_Green >> 24, TAG_DONE);
        IIntuition->SetGadgetAttrs((struct Gadget *)m_gad[GADID_BLUE], win, NULL, SLIDER_Level, rgb.cw_Blue >> 24, TAG_DONE);
        IIntuition->SetGadgetAttrs((struct Gadget *)m_gad[GADID_ALPHA], win, NULL, SLIDER_Level, m_alpha, TAG_DONE);
        /*
        for (int i = 0; i < 4; i++)
        {
                hsb.cw_Brightness = 0xffffffff - ((0xffffffff / 4) * i);
                IColorWheel->ConvertHSBToRGB(&hsb,&rgb);
                IGraphics->SetRGB32(&m_screen->ViewPort, m_gradpens[i], rgb.cw_Red, rgb.cw_Green, rgb.cw_Blue);
        }
    IIntuition->RefreshGList((struct Gadget *)m_gad[GAD_GRADIENT], m_win, NULL, 1);
    */
}

void CGUI :: UpdateColorWheel()
{
    struct Window *win;

    IIntuition->GetAttr(WINDOW_Window, m_palettewin, (uint32 *)&win);
    IIntuition->SetGadgetAttrs((struct Gadget *)m_gad[GADID_COLORWHEEL], win, NULL, WHEEL_Red, ((m_red & 0xF0) << 24) | ((m_red & 0xF) * 0x1111111), WHEEL_Green, ((m_green & 0xF0) << 24) | ((m_green & 0xF) * 0x1111111), WHEEL_Blue, ((m_blue & 0xF0) << 24) | ((m_blue & 0xF) * 0x1111111));
        //LoadGradientColors();
}

void CGUI :: RefreshPalette()
{
    struct Window *win;

    IIntuition->GetAttr(WINDOW_Window, m_palettewin, (uint32 *)&win);
    IIntuition->RefreshGList((struct Gadget *)m_gad[GADID_PALETTE], win, NULL, 1);
}

void CGUI :: RedrawIconPart(int32 x1, int32 y1, int32 x2, int32 y2)
{
    struct IBox *box;
    struct BitMap *bm, *bm2, *friendbm;
    struct RastPort rp;
    int32 width, height, x, y, left_src, top_src, left_dest, top_dest, maxwidth, maxheight;
    struct Window *win;
    struct BitScaleArgs bsa;
    struct RenderInfo ri={NULL, 256, 0, RGBFB_CLUT};

    IIntuition->GetAttr(SPACE_AreaBox, (Object *)m_spacegad, (uint32 *)&box);
    IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
    width = x2 - x1 + 1;
    height = y2 - y1 + 1;
    if (m_alphamode == 0)
        friendbm = m_proj->GetBitMap(m_state);
    else
        friendbm = m_proj->GetAlphaBitMap(m_state);
    if ((bm = IGraphics->AllocBitMap(width, height, 32, BMF_CLEAR, friendbm)) == NULL)
        return;
    if ((bm2 = IGraphics->AllocBitMap(width * m_scale, height * m_scale, 32, 0, friendbm)) == NULL)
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
        IGraphics->SetAPen(&rp, 1);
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
    left_src = top_src = 0;
    left_dest = x1 - m_xoffset;
    if (left_dest < 0)
    {
        width += left_dest;
        left_src = -left_dest;
        left_dest = 0;
    }
    maxwidth = min(box->Width / m_scale, m_proj->GetWidth());
    if ((left_dest + width) > maxwidth)
        width = maxwidth - left_dest;
    top_dest = y1 - m_yoffset;
    if (top_dest < 0)
    {
        height += top_dest;
        top_src = -top_dest;
        top_dest = 0;
    }
    maxheight = min(box->Height / m_scale, m_proj->GetHeight());
    if ((top_dest + height) > maxheight)
        height = maxheight - top_dest;
    IGraphics->BltBitMapTags(
        BLITA_SrcX, left_src * m_scale,
        BLITA_SrcY, top_src * m_scale,
        BLITA_DestX, box->Left + (left_dest * m_scale),
        BLITA_DestY, box->Top + (top_dest * m_scale),
        BLITA_Source, bm2,
        BLITA_SrcType, BLITT_BITMAP,
        BLITA_Dest, win->RPort,
        BLITA_DestType, BLITT_RASTPORT,
        BLITA_Width, width * m_scale,
        BLITA_Height, height * m_scale,
    TAG_DONE);
    IGraphics->FreeBitMap(bm);
    IGraphics->FreeBitMap(bm2);
    //free(ri.Memory);
}

ULONG editfunc(struct Hook *hook, APTR space, struct gpRender *gpr)
{
    CGUI *gui;
    CProject *proj;
    struct IBox *box;
    uint32 width, height;
    struct BitMap *bm, *bm2, *friendbm;
    struct RastPort rp;
    int scale;
    struct BitScaleArgs bsa;
    uint32 xoffset, yoffset;
    int x, y;
    struct RenderInfo ri={NULL, 256, 0, (RGBFTYPE)(RGBFB_CLUT)};
    int alphamode;

    if ((gui = (CGUI *)hook->h_Data) == NULL)
        return 0;
    if ((proj = gui->GetProject()) == NULL)
        return 0;
    IIntuition->GetAttr(SPACE_AreaBox, (Object *)space, (uint32 *)&box);
    if ((alphamode = gui->GetAlphaMode()) == 0)
        friendbm = proj->GetBitMap(gui->GetState());
    else
        friendbm = proj->GetAlphaBitMap(gui->GetState());
    if ((bm = IGraphics->AllocBitMap(box->Width, box->Height, 32, BMF_CLEAR, friendbm)) == NULL)
        return 0;
    scale = gui->GetScale();
    width = min(proj->GetWidth(), box->Width / scale);
    height = min(proj->GetHeight(), box->Height / scale);
    gui->GetOffsets(&xoffset, &yoffset);
    if ((bm2 = IGraphics->AllocBitMap(width, height, 32, BMF_CLEAR, friendbm)) == NULL)
    {
        IGraphics->FreeBitMap(bm);
        return 0;
    }
    IGraphics->InitRastPort(&rp);
    /*
    ri.Memory = malloc(256 * 256);
    rp.BitMap = proj->GetAlphaBitMap(gui->GetState());;
    IP96->p96ReadPixelArray(&ri, xoffset, yoffset, &rp, xoffset, yoffset, width, height);
    */
    rp.BitMap = bm2;
    /*
    IGraphics->SetAPen(&rp, 255);
    IGraphics->SetBPen(&rp, 254);
    IGraphics->SetDrMd(&rp, JAM2);
    SetAfPt(&rp, areapt, 3);
    IGraphics->RectFill(&rp, 0, 0, width - 1, height - 1);
    */
    IGraphics->BltBitMapTags(
        BLITA_SrcX, xoffset,
        BLITA_SrcY, yoffset,
        BLITA_DestX, 0,
        BLITA_DestY, 0,
        BLITA_Source, friendbm,
        BLITA_SrcType, BLITT_BITMAP,
        BLITA_Dest, bm2,
        BLITA_DestType, BLITT_BITMAP,
        BLITA_Width, width,
        BLITA_Height, height,
        BLITA_UseSrcAlpha, (alphamode == 0)?(TRUE):(FALSE),
        //BLITA_AlphaMask, (alphamode == 0)?(ri.Memory):(NULL),
        //BLITA_CLUT, (alphamode == 0)?(NULL):(colortable),
    TAG_DONE);
    bsa.bsa_SrcX = 0;
    bsa.bsa_SrcY = 0;
    bsa.bsa_DestX = 0;
    bsa.bsa_DestY = 0;
    bsa.bsa_SrcWidth = min(width, box->Width / scale);
    bsa.bsa_SrcHeight = min(height, box->Height / scale);
    bsa.bsa_XSrcFactor = 1;
    bsa.bsa_XDestFactor = scale;
    bsa.bsa_YSrcFactor = 1;
    bsa.bsa_YDestFactor = scale;
    bsa.bsa_SrcBitMap = bm2;
    bsa.bsa_DestBitMap = bm;
    bsa.bsa_Flags = 0;
    IGraphics->BitMapScale(&bsa);
    if (gui->GetGrid())
    {
        rp.BitMap = bm;
        IGraphics->SetAPen(&rp, 1);
        for (x = 0; x < min(width, box->Width / scale); x++)
        {
            IGraphics->Move(&rp, ((x + 1) * scale) - 1, 0);
            IGraphics->Draw(&rp, ((x + 1) * scale) - 1, min(height * scale, box->Height) - 1);
        }
        for (y = 0; y < min(height, box->Height / scale); y++)
        {
            IGraphics->Move(&rp, 0, ((y + 1) * scale) - 1);
            IGraphics->Draw(&rp, min(width * scale, box->Width) - 1, ((y + 1) * scale) - 1);
        }
    }
    else
    {
        rp.BitMap = bm;
        IGraphics->SetAPen(&rp, 1);
        IGraphics->Move(&rp, 0, min(height * scale, box->Height));
        IGraphics->Draw(&rp, min(width * scale, box->Width), min(height * scale, box->Height));
        IGraphics->Move(&rp, min(width * scale, box->Width), 0);
        IGraphics->Draw(&rp, min(width * scale, box->Width), min(height * scale, box->Height));
    }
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
    IGraphics->FreeBitMap(bm2);
    //free(ri.Memory);
    return 0;
}

ULONG previewfunc(struct Hook *hook, APTR space, struct gpRender *gpr)
{
    CGUI *gui;
    CProject *proj;
    struct IBox *box;
    uint32 width, height;
    struct BitMap *bm2, *friendbm;
    struct RastPort rp;
    struct BitScaleArgs bsa;
    int state;

    if ((gui = (CGUI *)hook->h_Data) == NULL)
        return 0;
    if ((proj = gui->GetProject()) == NULL)
        return 0;
    IIntuition->GetAttr(SPACE_AreaBox, (Object *)space, (uint32 *)&box);
    for (state = 0; state < 2; state++)
    {
        friendbm = proj->GetBitMap(state);
        width = box->Width;
        height = box->Height / 2;
        if ((bm2 = IGraphics->AllocBitMap(width, height, 32, BMF_CLEAR, friendbm)) == NULL)
           break;
        IGraphics->InitRastPort(&rp);
        rp.BitMap = bm2;
        IGraphics->SetAPen(&rp, 0);
        IGraphics->RectFill(&rp, 0, 0, width - 1, height - 1);
        IGraphics->SetAPen(&rp, 255);
        IGraphics->SetBPen(&rp, 254);
        IGraphics->SetDrMd(&rp, JAM2);
        SetAfPt(&rp, areapt, 3);
        IGraphics->RectFill(&rp, 0, 0, proj->GetWidth() - 1, proj->GetHeight() - 1);
        IGraphics->BltBitMapTags(
            BLITA_SrcX, 0,
            BLITA_SrcY, 0,
            BLITA_DestX, 0,
            BLITA_DestY, 0,
            BLITA_Source, friendbm,
            BLITA_SrcType, BLITT_BITMAP,
            BLITA_Dest, bm2,
            BLITA_DestType, BLITT_BITMAP,
            BLITA_Width, proj->GetWidth(),
            BLITA_Height, proj->GetHeight(),
            BLITA_UseSrcAlpha, TRUE,
        TAG_DONE);
        IGraphics->BltBitMapTags(
            BLITA_SrcX, 0,
            BLITA_SrcY, 0,
            BLITA_DestX, box->Left,
            BLITA_DestY, box->Top + (state << 8),
            BLITA_Source, bm2,
            BLITA_SrcType, BLITT_BITMAP,
            BLITA_Dest, gpr->gpr_RPort,
            BLITA_DestType, BLITT_RASTPORT,
            BLITA_Width, box->Width,
            BLITA_Height, box->Height / 2,
        TAG_DONE);
        IGraphics->FreeBitMap(bm2);
    }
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
            switch (tag->ti_Data)
            {
            case 0xFFFD: /* Vertical prop */
            case 0xFFFC: /* Horizontal prop */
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
                                gui->Paint(mx, my, selected, box);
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
    }
    return 0;
}

void CGUI :: GetOffsets(uint32 *xoffset, uint32 *yoffset)
{
    if (m_horizprop == NULL || m_vertprop == NULL)
    {
        *xoffset = 0;
        *yoffset = 0;
        return;
    }
    IIntuition->GetAttr(SCROLLER_Top, (Object *)m_horizprop, xoffset);
    IIntuition->GetAttr(SCROLLER_Top, (Object *)m_vertprop, yoffset);
}

void CGUI :: SetProps()
{
    struct IBox *box;
    struct Window *win;

    if (m_horizprop == NULL || m_vertprop == NULL)
        return;
    IIntuition->GetAttr(SPACE_AreaBox, (Object *)m_spacegad, (uint32 *)&box);
    IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
    IIntuition->SetGadgetAttrs((struct Gadget *)m_horizprop, win, NULL, SCROLLER_Visible, box->Width / m_scale, SCROLLER_Total, max(m_proj->GetWidth(), box->Width / m_scale), TAG_DONE);
    IIntuition->SetGadgetAttrs((struct Gadget *)m_vertprop, win, NULL, SCROLLER_Visible, box->Height / m_scale, SCROLLER_Total, max(m_proj->GetHeight(), box->Height / m_scale), TAG_DONE);
}

void CGUI :: LoadImage()
{
    struct Window *win;
    char *name;

    IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
    if ((name = RequestPicFile(win, FALSE, picdrawer)) == NULL)
        return;
    if (m_proj->LoadImage(name, m_state, m_s) == 0)
    {
        CopyAlphaToARGB();
        SetProps();
        IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
        IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
        IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
        CopyBuffer(0);
        CopyBuffer(1);
    }
}

void CGUI :: LoadIcon()
{
    CProject *newproj, *oldproj;
    struct Window *win;
    char *name, filename[256];

    IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
    if ((name = RequestFile(win, FALSE, drawer, filename)) == NULL)
        return;
    newproj = new CProject;
    if (newproj->LoadDiskIcon(name) == SUCCESS)
    {
        newproj->SetName(name);
        strcpy(wintitle, filename);
        IIntuition->SetWindowTitles(win, wintitle, scrname);
        oldproj = m_proj;
        m_proj = newproj;
        oldproj->FreeIcon();
        delete oldproj;
        SetProps();
        CopyARGBToAlpha();
        IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
        IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
        IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
        CopyBuffer(0);
        CopyBuffer(1);
    }
    else
    {
        delete newproj;
    }
}

void CGUI :: SaveIcon()
{
    struct Window *win;
    char *name, filename[256];

    IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
    if ((name = RequestFile(win, TRUE, drawer, filename)) == NULL)
        return;
    m_proj->SetName(name);
    strcpy(wintitle, filename);
    IIntuition->SetWindowTitles(win, wintitle, scrname);
    m_proj->SaveIcon(name);
}

void CGUI :: NewIcon()
{
    CProject *newproj, *oldproj;
    struct Window *win;
    struct EasyStruct es=
    {
        sizeof(struct EasyStruct),
        0,
        "Confirmation",
        "Are you sure you want to create new icon?",
        "Yes, create new|No, cancel"
    };
    IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
    if (IIntuition->EasyRequest(win, &es, 0, TAG_DONE) == 0)
        return;
    newproj = new CProject;
    if (newproj->LoadDefaultIcon(m_type) == SUCCESS)
    {
        newproj->SetName(defname);
        IIntuition->SetWindowTitles(win, defname, scrname);
        oldproj = m_proj;
        m_proj = newproj;
        oldproj->FreeIcon();
        delete oldproj;
        SetProps();
        IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
        IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
        IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
        CopyBuffer(0);
        CopyBuffer(1);
    }
    else
        delete newproj;
}

void CGUI :: SetSketchboard()
{
    Object *winobj;
    uint32 result, sigmask;
    int16 code;
    BOOL quit=FALSE;

    if ((winobj = WindowObject,
        WA_Title, "Sketchboard size",
        WA_DragBar, TRUE,
        WA_CloseGadget, TRUE,
        //WA_DepthGadget, TRUE,
        WA_Activate, TRUE,
        WA_CustomScreen, m_s,
        WINDOW_Position, WPOS_CENTERSCREEN,
        WINDOW_ParentGroup, VGroupObject,
            LAYOUT_AddChild, IntegerObject,
                GA_ID, 1,
                INTEGER_Number, m_proj->GetWidth(),
                INTEGER_Minimum, 16,
                INTEGER_Maximum, 256,
                GA_RelVerify, TRUE,
            EndObject,
            Label("Icon Width"),
            LAYOUT_AddChild, IntegerObject,
                GA_ID, 2,
                INTEGER_Number, m_proj->GetHeight(),
                INTEGER_Minimum, 16,
                INTEGER_Maximum, 256,
                GA_RelVerify, TRUE,
            EndObject,
            Label("Icon Height"),
       EndHGroup,
    EndObject) != NULL)
    {
        if (RA_OpenWindow(winobj) != NULL)
        {
            IIntuition->GetAttr(WINDOW_SigMask, winobj, &sigmask);
            do
            {
                IExec->Wait(sigmask);
                while ((result = RA_HandleInput(winobj, &code)) != WMHI_LASTMSG)
                {
                    switch (result & WMHI_CLASSMASK)
                    {
                    case WMHI_CLOSEWINDOW:
                        quit = TRUE;
                        break;
                    case WMHI_GADGETUP:
                        switch (result & WMHI_GADGETMASK)
                        {
                        case 1:
                            m_proj->SetWidth(code);
                            break;
                        case 2:
                            m_proj->SetHeight(code);
                            break;
                        }
                    }
                }
            }
            while (!quit);
        }
        IIntuition->DisposeObject(winobj);
    }
}

/* Ctrl+Z (undo) and Ctrl+Y (redo), from the edit window, the toolbox and
   the project window. */
void CGUI :: HandleKey(struct InputEvent *ie)
{
    struct Window *win;

    IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
    if (!(ie->ie_Code & IECODE_UP_PREFIX))
    {
        //printf("%X\n", code);
        if (ie->ie_Qualifier & IEQUALIFIER_CONTROL)
        {
            if (ie->ie_Code == 0x31)
            {
                Undo();
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
                IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
            }
            else if (ie->ie_Code == 0x15)
            {
                if (m_mode == GADID_FILLED_POLYGON)
                    RestoreTemp();
                Redo();
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
                IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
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
    uint32 triplet[3];
    struct InputEvent *ie;

    if (m_sigmask == 0)
        return 0;
    IExec->Wait(m_sigmask);
    IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
    refresh = 0;
    redrawpreview = 0;
    while ((mymsg = (struct MyMessage *)IExec->GetMsg(m_port)) != NULL)
    {
        if (mymsg->type == MYMSG_REDRAW)
            refresh = 1;
        else if (mymsg->type == MYMSG_REDRAW_PREVIEW);
            redrawpreview = 1;
        IExec->FreeMem(mymsg, sizeof(struct MyMessage));
    }
    if (refresh)
        IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
    if (redrawpreview)
    {
        if (m_alphamode)
            CopyAlphaToARGB();
        IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
        IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
        IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
    }
    while ((result = RA_HandleInput(m_palettewin, &code)) != WMHI_LASTMSG)
    {
        switch (result & WMHI_CLASSMASK)
        {
        case WMHI_GADGETUP:
            switch (result & WMHI_GADGETMASK)
            {
            case GADID_PALETTE:
                m_activepen = code;
                IGraphics->GetRGB32(m_s->ViewPort.ColorMap, m_pens[m_activepen], 1, triplet);
                SetRedComponent(triplet[0] >> 24);
                SetGreenComponent(triplet[1] >> 24);
                SetBlueComponent(triplet[2] >> 24);
                UpdateColorWheel();
                UpdateColorSliders();
                break;
            }
            break;
        }
    }
    while ((result = RA_HandleInput(m_toolbarwin, &code)) != WMHI_LASTMSG)
    {
        switch (result & WMHI_CLASSMASK)
        {
        case WMHI_RAWKEY:
            IIntuition->GetAttr(WINDOW_InputEvent, m_toolbarwin, (uint32 *)&ie);
            HandleKey(ie);
            break;
        case WMHI_GADGETUP:
            switch (result & WMHI_GADGETMASK)
            {
            case GADID_NEW:
                if (m_mode == GADID_FILLED_POLYGON)
                    RestoreTemp();
                NewIcon();
                break;
            case GADID_OPEN:
                if (m_mode == GADID_FILLED_POLYGON)
                    RestoreTemp();
                LoadIcon();
                break;
            case GADID_SAVEAS:
                if (m_mode == GADID_FILLED_POLYGON)
                {
                    RestoreTemp();
                    IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                }
                if (m_alphamode == 0)
                    CopyARGBToAlpha();
                else if (m_alphamode == 1)
                    CopyAlphaToARGB();
                SaveIcon();
                break;
            case GADID_SAVE:
                if (m_mode == GADID_FILLED_POLYGON)
                {
                    RestoreTemp();
                    IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                }
                if (m_alphamode == 0)
                    CopyARGBToAlpha();
                else if (m_alphamode == 1)
                    CopyAlphaToARGB();
                m_proj->SaveIcon(m_proj->GetName());
                break;
            }
            break;
        }
    }
    while ((result = RA_HandleInput(m_editwin, &code)) != WMHI_LASTMSG)
    {
        switch (result & WMHI_CLASSMASK)
        {
        case WMHI_CLOSEWINDOW:
            returncode = CLOSE_APP;
            break;
        case WMHI_GADGETUP:
            switch (result & WMHI_GADGETMASK)
            {
            case GADID_ZOOMIN:
                if (m_scale < 16)
                {
                    m_scale++;
                    SetProps();
                    IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                }
                break;
            case GADID_ZOOMOUT:
                if (m_scale > 6)
                {
                    m_scale--;
                    SetProps();
                    IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                }
                break;
            case GADID_STATE:
                if (m_mode == GADID_FILLED_POLYGON)
                    RestoreTemp();
                m_state = code;
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                break;
            case GADID_TRANSPARENCY:
                if (m_mode == GADID_FILLED_POLYGON)
                    RestoreTemp();
                if (m_alphamode == 0 && code == 1)
                    CopyARGBToAlpha();
                else if (m_alphamode == 1 && code == 0)
                    CopyAlphaToARGB();
                m_alphamode = code;
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                break;
            case GADID_GRID:
                m_grid = code;
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                break;
            case GADID_ARROWUP:
                if (m_mode == GADID_FILLED_POLYGON)
                    RestoreTemp();
                if (m_alphamode == 1)
                    CopyAlphaToARGB();
                m_proj->MoveUp(m_state);
                CopyARGBToAlpha();
                CopyBuffer(m_state);
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
                IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
                break;
            case GADID_ARROWDOWN:
                if (m_mode == GADID_FILLED_POLYGON)
                    RestoreTemp();
                if (m_alphamode == 1)
                    CopyAlphaToARGB();
                m_proj->MoveDown(m_state);
                CopyARGBToAlpha();
                CopyBuffer(m_state);
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
                IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
                break;
            case GADID_ARROWLEFT:
                if (m_mode == GADID_FILLED_POLYGON)
                    RestoreTemp();
                if (m_alphamode == 1)
                    CopyAlphaToARGB();
                m_proj->MoveLeft(m_state);
                CopyARGBToAlpha();
                CopyBuffer(m_state);
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
                IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
                break;
            case GADID_ARROWRIGHT:
                if (m_mode == GADID_FILLED_POLYGON)
                    RestoreTemp();
                if (m_alphamode == 1)
                    CopyAlphaToARGB();
                m_proj->MoveRight(m_state);
                CopyARGBToAlpha();
                CopyBuffer(m_state);
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
                IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
                break;
            }
            break;
        case WMHI_MENUPICK:
            menu = result & WMHI_MENUMASK;
            menunum = MENUNUM(menu);
            itemnum = ITEMNUM(menu);
            if (menunum == MENU_PROJECT)
            {
                if (itemnum == ITEM_NEW)
                {
                    if (m_mode == GADID_FILLED_POLYGON)
                        RestoreTemp();
                    NewIcon();
                }
                else if (itemnum == ITEM_OPEN)
                {
                    if (m_mode == GADID_FILLED_POLYGON)
                        RestoreTemp();
                    LoadIcon();
                }
                else if (itemnum == ITEM_SAVE)
                {
                    if (m_mode == GADID_FILLED_POLYGON)
                    {
                        RestoreTemp();
                        IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                    }
                    if (m_alphamode == 0)
                        CopyARGBToAlpha();
                    else if (m_alphamode == 1)
                        CopyAlphaToARGB();
                    m_proj->SaveIcon(m_proj->GetName());
                }
                else if (itemnum == ITEM_SAVEAS)
                {
                    if (m_mode == GADID_FILLED_POLYGON)
                    {
                        RestoreTemp();
                        IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                    }
                    if (m_alphamode == 0)
                        CopyARGBToAlpha();
                    else if (m_alphamode == 1)
                        CopyAlphaToARGB();
                    SaveIcon();
                }
                else if (itemnum == ITEM_QUIT)
                {
                    returncode = CLOSE_APP;
                }
            }
            else if (menunum == MENU_ICONTYPE)
            {
                m_type = icontypes[itemnum];
            }
            else if (menunum == MENU_SKETCHBOARD)
            {
                if (itemnum == ITEM_SET_SKETCHBOARD)
                {
                    if (m_mode == GADID_FILLED_POLYGON)
                        RestoreTemp();
                    SetSketchboard();
                    SetProps();
                    IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                    IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
                    IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                    IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
                }
            }
            else if (menunum == MENU_IMAGES)
            {
                if (itemnum == ITEM_COPY_IMAGE)
                {
                    if (m_mode == GADID_FILLED_POLYGON)
                        RestoreTemp();
                    m_proj->CopyImage(m_state);
                    CopyBuffer(m_state ^ 1);
                    IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
                    IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                    IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
                }
                else if (itemnum == ITEM_LOAD_IMAGE)
                {
                    if (m_mode == GADID_FILLED_POLYGON)
                        RestoreTemp();
                    LoadImage();
                }
            }
            break;
        case WMHI_RAWKEY:
            IIntuition->GetAttr(WINDOW_InputEvent, m_editwin, (uint32 *)&ie);
            HandleKey(ie);
            break;
        }
    }
    while ((result = RA_HandleInput(m_toolboxwin, &code)) != WMHI_LASTMSG)
    {
        switch (result & WMHI_CLASSMASK)
        {
        case WMHI_RAWKEY:
            IIntuition->GetAttr(WINDOW_InputEvent, m_toolboxwin, (uint32 *)&ie);
            HandleKey(ie);
            break;
        case WMHI_GADGETUP:
            switch (result & WMHI_GADGETMASK)
            {
            case GADID_FREEHAND:
            case GADID_POINTS:
            case GADID_LINE:
            case GADID_RECTANGLE:
            case GADID_FILLED_RECTANGLE:
            case GADID_ELLIPSE:
            case GADID_FILLED_ELLIPSE:
            case GADID_FILLED_POLYGON:
            case GADID_PIPETTE:
                if (m_mode == GADID_FILLED_POLYGON)
                {
                    RestoreTemp();
                    IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                    IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
                    IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                    IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
                }
                if ((result & WMHI_GADGETMASK) == GADID_FILLED_POLYGON)
                    StoreTemp();
                m_begin = FALSE;
                m_polycount = 0;
                IIntuition->GetAttr(WINDOW_Window, m_toolboxwin, (uint32 *)&win);
                IIntuition->SetGadgetAttrs(m_gad[m_mode], win, NULL, GA_Selected, FALSE, TAG_DONE);
                m_mode = result & WMHI_GADGETMASK;
                IIntuition->SetGadgetAttrs(m_gad[m_mode], win, NULL, GA_Selected, TRUE, TAG_DONE);
                IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
                break;
            case GADID_UNDO:
                Undo();
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
                IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
                break;
            case GADID_REDO:
                if (m_mode == GADID_FILLED_POLYGON)
                    RestoreTemp();
                Redo();
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
                IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
                break;
            case GADID_CLEAR:
                if (m_mode == GADID_FILLED_POLYGON)
                    RestoreTemp();
                ClearIcon(m_state);
                IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_previewwin, (uint32 *)&win);
                IIntuition->DoGadgetMethod(m_previewgad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
                IIntuition->GetAttr(WINDOW_Window, m_editwin, (uint32 *)&win);
                break;
            }
            break;
        }
    }
    return returncode;
}

Object *CGUI :: SetupPaletteWin(CConfig *cfg)
{
   struct Window *win;
   Object *winobj;
   struct IBox *box;
   uint32 triplet[3];
   int i;

    for (i = 0; i < COLORS; i++)
    {
        if ((m_pens[i] = IGraphics->ObtainPen(m_s->ViewPort.ColorMap, -1, cfg->colors[i * 3], cfg->colors[(i * 3) + 1], cfg->colors[(i * 3) + 2], 0)) == -1)
           break;
    }
    if (i < COLORS)
    {
        while (--i >= 0)
            IGraphics->ReleasePen(m_s->ViewPort.ColorMap, m_pens[i]);
        return NULL;
    }
    IGraphics->GetRGB32(m_s->ViewPort.ColorMap, m_pens[m_activepen], 1, triplet);
    SetRedComponent(triplet[0] >> 24);
    SetGreenComponent(triplet[1] >> 24);
    SetBlueComponent(triplet[2] >> 24);
    box = cfg->GetPaletteWinBox();
    sliderdisphook.h_Data = this;
    if ((winobj = WindowObject,
       WA_Left,        box->Left,
       WA_Top,         box->Top,
       WA_Width,       box->Width,
       WA_Height,      box->Height,
       WA_Title,       "Palette",
       //WA_CloseGadget, TRUE,
       WA_DepthGadget, TRUE,
       WA_SizeGadget,  TRUE,
       WA_DragBar,             TRUE,
       WA_IDCMP,               IDCMP_CLOSEWINDOW | IDCMP_IDCMPUPDATE | IDCMP_MOUSEMOVE,
       WINDOW_IDCMPHook,            &idcmphook,
       WINDOW_IDCMPHookBits,        IDCMP_IDCMPUPDATE,
       WA_CustomScreen,        m_s,
       WA_ToolBox,     TRUE,
       WINDOW_Layout, HGroupObject,
                        StartMember, m_gad[GADID_PALETTE] = (struct Gadget *)PaletteObject,
                                GA_ID, GADID_PALETTE,
                                PALETTE_NumColors, COLORS,
                                PALETTE_ColorTable, m_pens,
                                GA_RelVerify, TRUE,
                        EndMember,
                        StartMember, m_gad[GADID_GRADIENT] = (struct Gadget *)GradientObject,
                                GA_ID,                                  GADID_GRADIENT,
                                GRAD_KnobPixels,                20,
                                //GRAD_PenArray,                        m_gradpens,
                                //GRAD_CurVal,                  brightness >> 16,
                                PGA_Freedom,                     LORIENT_VERT,
                        EndMember,
                        StartMember, m_gad[GADID_COLORWHEEL] = (struct Gadget *)ColorWheelObject,
                                GA_ID, GADID_COLORWHEEL,
                                WHEEL_Screen, m_s,
                                WHEEL_GradientSlider,   m_gad[ GADID_GRADIENT ],
                                WHEEL_KeepAspect, FALSE,
                                WHEEL_Red, triplet[0],
                                WHEEL_Green, triplet[1],
                                WHEEL_Blue, triplet[2],
                                GA_FollowMouse, TRUE,
                                GA_Previous, m_gad[ GADID_GRADIENT ],
                                GA_RelVerify, TRUE,
                        EndMember,
                        StartMember, VGroupObject,
                        LAYOUT_SpaceInner, FALSE,
                        LAYOUT_VertAlignment, LALIGN_CENTER,
                        StartMember, m_gad[ GADID_RED ] = (struct Gadget *)SliderObject,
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
                        StartMember, m_gad[ GADID_GREEN ] = (struct Gadget *)SliderObject,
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
                        StartMember, m_gad[ GADID_BLUE ] = (struct Gadget *)SliderObject,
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
                        StartMember, m_gad[ GADID_ALPHA ] = (struct Gadget *)SliderObject,
                                GA_ID,                                  GADID_ALPHA,
                                SLIDER_Level,                   255,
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
                EndHGroup,
        EndObject) != NULL)
        {
                if ((win = RA_OpenWindow(winobj)) != NULL)
        {
            IIntuition->SetGadgetAttrs(m_gad[GADID_COLORWHEEL], win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
            IIntuition->SetGadgetAttrs(m_gad[GADID_GRADIENT], win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
            return winobj;
        }
        IIntuition->DisposeObject(winobj);
    }
    return NULL;
}

Object *CGUI :: SetupToolbarWin(CConfig *cfg)
{
        struct Window *win;
        Object *winobj;
        struct IBox *box;

        box = cfg->GetToolbarWinBox();
        if ((winobj = WindowObject,
                WA_Left,        box->Left,
                WA_Top,         box->Top,
                //WA_Width,       box->Width,
                //WA_Height,      box->Height,
                WA_Title,       "Project",
                //WA_CloseGadget, TRUE,
                //WA_DepthGadget, TRUE,
                WA_DragBar,             TRUE,
                WA_IDCMP,               IDCMP_CLOSEWINDOW | IDCMP_RAWKEY,
                WA_CustomScreen,        m_s,
                WINDOW_GadgetHelp,      TRUE,
                WINDOW_Layout, HGroupObject,
                    LAYOUT_ShrinkWrap, FALSE,
                    LAYOUT_AddChild, m_gad[GADID_NEW] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_NEW,
                        GA_HintInfo, "New icon",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("new"),
                            BITMAP_SelectSourceFile, TBImage("new_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                    LAYOUT_AddChild, m_gad[GADID_OPEN] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_OPEN,
                        GA_HintInfo, "Open icon...",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("open"),
                            BITMAP_SelectSourceFile, TBImage("open_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                    LAYOUT_AddChild, m_gad[GADID_SAVE] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_SAVE,
                        GA_HintInfo, "Save icon",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("save"),
                            BITMAP_SelectSourceFile, TBImage("save_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                    LAYOUT_AddChild, m_gad[GADID_SAVEAS] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_SAVEAS,
                        GA_HintInfo, "Save icon as...",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("saveas"),
                            BITMAP_SelectSourceFile, TBImage("saveas_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                EndHGroup,
        TAG_DONE)) != NULL)
        {
                if (RA_OpenWindow(winobj) != NULL)
                {
                        return winobj;
                }
                IIntuition->DisposeObject(winobj);
        }
        return NULL;
}

Object *CGUI :: SetupToolboxWin(CConfig *cfg)
{
        struct Window *win;
        Object *winobj;
        struct IBox *box;

        box = cfg->GetToolboxWinBox();
        if ((winobj = WindowObject,
                WA_Left,        box->Left,
                WA_Top,         box->Top,
                //WA_Width,       box->Width,
                //WA_Height,      box->Height,
                WA_Title,       "Toolbox",
                //WA_CloseGadget, TRUE,
                //WA_DepthGadget, TRUE,
                WA_DragBar,             TRUE,
                WA_IDCMP,               IDCMP_CLOSEWINDOW | IDCMP_RAWKEY,
                WA_CustomScreen,        m_s,
                WINDOW_GadgetHelp,      TRUE,
                WINDOW_Layout, VGroupObject,
                    LAYOUT_ShrinkWrap, FALSE,
                    LAYOUT_AddChild, m_gad[GADID_FREEHAND] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_FREEHAND,
                        GA_HintInfo, "Freehand",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("freehand"),
                            BITMAP_SelectSourceFile, TBImage("freehand_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                        BUTTON_PushButton, TRUE,
                        GA_Selected, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                   LAYOUT_AddChild, m_gad[GADID_POINTS] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_POINTS,
                        GA_HintInfo, "Freehand dots",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("freehandpoints"),
                            BITMAP_SelectSourceFile, TBImage("freehandpoints_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                        BUTTON_PushButton, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                   LAYOUT_AddChild, m_gad[GADID_LINE] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_LINE,
                        GA_HintInfo, "Line",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("line"),
                            BITMAP_SelectSourceFile, TBImage("line_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                        BUTTON_PushButton, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                   LAYOUT_AddChild, m_gad[GADID_RECTANGLE] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_RECTANGLE,
                        GA_HintInfo, "Rectangle",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("quadrat"),
                            BITMAP_SelectSourceFile, TBImage("quadrat_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                        BUTTON_PushButton, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                   LAYOUT_AddChild, m_gad[GADID_FILLED_RECTANGLE] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_FILLED_RECTANGLE,
                        GA_HintInfo, "Filled rectangle",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("quadratfilled"),
                            BITMAP_SelectSourceFile, TBImage("quadratfilled_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                        BUTTON_PushButton, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                   LAYOUT_AddChild, m_gad[GADID_ELLIPSE] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_ELLIPSE,
                        GA_HintInfo, "Ellipse",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("elypse"),
                            BITMAP_SelectSourceFile, TBImage("elypse_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                        BUTTON_PushButton, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                   LAYOUT_AddChild, m_gad[GADID_FILLED_POLYGON] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_FILLED_POLYGON,
                        GA_HintInfo, "Filled polygon",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("hexagonfilled"),
                            BITMAP_SelectSourceFile, TBImage("hexagonfilled_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                        BUTTON_PushButton, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                   LAYOUT_AddChild, m_gad[GADID_PIPETTE] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_PIPETTE,
                        GA_HintInfo, "Pick colour",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("pipette"),
                            BITMAP_SelectSourceFile, TBImage("pipette_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                        BUTTON_PushButton, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                   LAYOUT_AddChild, m_gad[GADID_UNDO] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_UNDO,
                        GA_HintInfo, "Undo",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("undo"),
                            BITMAP_SelectSourceFile, TBImage("undo_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                   LAYOUT_AddChild, m_gad[GADID_REDO] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_REDO,
                        GA_HintInfo, "Redo",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("redo"),
                            BITMAP_SelectSourceFile, TBImage("redo_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                   LAYOUT_AddChild, m_gad[GADID_CLEAR] = (struct Gadget *)ButtonObject,
                        GA_ID, GADID_CLEAR,
                        GA_HintInfo, "Clear image",
                        GA_Image, BitMapObject,
                            BITMAP_Screen, m_s,
                            BITMAP_SourceFile, TBImage("delete"),
                            BITMAP_SelectSourceFile, TBImage("delete_s"),
                            BITMAP_Masking, TRUE,
                        EndObject,
                        GA_RelVerify, TRUE,
                   EndObject,
                   CHILD_WeightedWidth, 0,
                   CHILD_WeightedHeight, 0,
                EndHGroup,
        TAG_DONE)) != NULL)
        {
                if (RA_OpenWindow(winobj) != NULL)
                {
                        return winobj;
                }
                IIntuition->DisposeObject(winobj);
        }
        return NULL;
}

Object *CGUI :: SetupPreviewWin(CConfig *cfg, CProject *proj)
{
        struct Window *win;
        Object *winobj;
        struct IBox *box;

        previewhook.h_Data = this;
        box = cfg->GetPreviewWinBox();
        if ((winobj = WindowObject,
                WA_Left,        box->Left,
                WA_Top,         box->Top,
                WA_Width,       box->Width,
                WA_Height,      box->Height,
                WA_Title,       "Preview Window",
                //WA_CloseGadget, TRUE,
                WA_DepthGadget, TRUE,
                WA_DragBar,             TRUE,
                WA_SizeGadget,  FALSE,
                WA_IDCMP,               IDCMP_CLOSEWINDOW,
                WA_CustomScreen,        m_s,
                WINDOW_ParentGroup, HGroupObject,
                    LAYOUT_AddChild, m_previewgad = (struct Gadget *)SpaceObject,
                        GA_ID, 1,
                        SPACE_Transparent, TRUE,
                        GA_ReadOnly, TRUE,
                        SPACE_MinWidth, 256,
                        SPACE_MinHeight, 512,
                        SPACE_RenderHook, &previewhook,
                        SPACE_BevelStyle, BVS_BOX,
                    EndMember,
                EndHGroup,
        TAG_DONE)) != NULL)
        {
                if (RA_OpenWindow(winobj) != NULL)
                {
                        return winobj;
                }
                IIntuition->DisposeObject(winobj);
        }
        return NULL;

}

Object *CGUI :: SetupEditWin(CConfig *cfg, CProject *proj)
{
        struct Window *win;
        Object *winobj;
        struct IBox *box;

        box = cfg->GetEditWinBox();
        edithook.h_Data = this;
        idcmphook.h_Data = this;
        if ((winobj = WindowObject,
                WA_Left,        box->Left,
                WA_Top,         box->Top,
                WA_Width,       box->Width,
                WA_Height,      box->Height,
                WA_Title,       proj->GetName(),
                WA_CloseGadget, TRUE,
                WA_DepthGadget, TRUE,
                WA_DragBar,             TRUE,
                WA_SizeGadget,  TRUE,
                WA_Activate,    TRUE,
                WA_IDCMP,               IDCMP_CLOSEWINDOW | IDCMP_IDCMPUPDATE | IDCMP_NEWSIZE | IDCMP_RAWKEY,
                WA_CustomScreen,        m_s,
                WINDOW_GadgetHelp,      TRUE,
                WINDOW_VertProp,        1,
                WINDOW_HorizProp,       1,
                WINDOW_IDCMPHook,       &idcmphook,
                WINDOW_IDCMPHookBits,   IDCMP_IDCMPUPDATE | IDCMP_NEWSIZE,
                WINDOW_NewMenu,         &mymenu,
                WINDOW_ParentGroup, HGroupObject,
                    LAYOUT_DeferLayout, TRUE,
                    LAYOUT_AddChild, m_spacegad = (struct Gadget *)SpaceObject,
                        GA_ID, GADID_SPACE,
                        SPACE_Transparent, TRUE,
                        GA_ReadOnly, FALSE,
                        SPACE_MinWidth, 160,
                        SPACE_MinHeight, 160,
                        SPACE_RenderHook, &edithook,
                        SPACE_BevelStyle, BVS_BOX,
                    EndMember,
                    LAYOUT_AddChild, VGroupObject,
                        LAYOUT_ShrinkWrap, TRUE,
                        LAYOUT_FixedVert, FALSE,
                        LAYOUT_AddChild, m_gad[GADID_ZOOMIN] = (struct Gadget *)ButtonObject,
                            GA_ID, GADID_ZOOMIN,
                            GA_HintInfo, "Zoom in",
                            GA_Image, BitMapObject,
                                BITMAP_Screen, m_s,
                                BITMAP_SourceFile, TBImage("zoom_in"),
                                BITMAP_SelectSourceFile, TBImage("zoom_in_s"),
                                BITMAP_Masking, TRUE,
                            EndObject,
                            GA_RelVerify, TRUE,
                        EndObject,
                        LAYOUT_AddChild, m_gad[GADID_ZOOMOUT] = (struct Gadget *)ButtonObject,
                            GA_ID, GADID_ZOOMOUT,
                            GA_HintInfo, "Zoom out",
                            GA_Image, BitMapObject,
                                BITMAP_Screen, m_s,
                                BITMAP_SourceFile, TBImage("zoom_out"),
                                BITMAP_SelectSourceFile, TBImage("zoom_out_s"),
                                BITMAP_Masking, TRUE,
                            EndObject,
                            GA_RelVerify, TRUE,
                        EndObject,
                        LAYOUT_AddChild, m_gad[GADID_STATE] = (struct Gadget *)ButtonObject,
                            GA_ID, GADID_STATE,
                            GA_HintInfo, "Switch normal/selected image",
                            GA_Image, BitMapObject,
                                BITMAP_Screen, m_s,
                                BITMAP_SourceFile, TBImage("images"),
                                BITMAP_SelectSourceFile, TBImage("images_s"),
                                BITMAP_Masking, TRUE,
                            EndObject,
                            GA_RelVerify, TRUE,
                            BUTTON_PushButton, TRUE,
                        EndObject,
                        LAYOUT_AddChild, m_gad[GADID_TRANSPARENCY] = (struct Gadget *)ButtonObject,
                            GA_ID, GADID_TRANSPARENCY,
                            GA_HintInfo, "Edit colours/alpha channel",
                            GA_Image, BitMapObject,
                                BITMAP_Screen, m_s,
                                BITMAP_SourceFile, TBImage("transparence"),
                                BITMAP_SelectSourceFile, TBImage("transparence_s"),
                                BITMAP_Masking, TRUE,
                            EndObject,
                            GA_RelVerify, TRUE,
                            BUTTON_PushButton, TRUE,
                        EndObject,
                        LAYOUT_AddChild, m_gad[GADID_GRID] = (struct Gadget *)ButtonObject,
                            GA_ID, GADID_GRID,
                            GA_HintInfo, "Grid on/off",
                            GA_Image, BitMapObject,
                                BITMAP_Screen, m_s,
                                BITMAP_SourceFile, TBImage("grid"),
                                BITMAP_SelectSourceFile, TBImage("grid_s"),
                                BITMAP_Masking, TRUE,
                            EndObject,
                            GA_RelVerify, TRUE,
                            BUTTON_PushButton, TRUE,
                        EndObject,
                        LAYOUT_AddChild, m_gad[GADID_ARROWUP] = (struct Gadget *)ButtonObject,
                            GA_ID, GADID_ARROWUP,
                            GA_HintInfo, "Move image up",
                            GA_Image, BitMapObject,
                                BITMAP_Screen, m_s,
                                BITMAP_SourceFile, TBImage("arrowup"),
                                BITMAP_SelectSourceFile, TBImage("arrowup_s"),
                                BITMAP_Masking, TRUE,
                            EndObject,
                            GA_RelVerify, TRUE,
                        EndObject,
                        LAYOUT_AddChild, m_gad[GADID_ARROWDOWN] = (struct Gadget *)ButtonObject,
                            GA_ID, GADID_ARROWDOWN,
                            GA_HintInfo, "Move image down",
                            GA_Image, BitMapObject,
                                BITMAP_Screen, m_s,
                                BITMAP_SourceFile, TBImage("arrowdown"),
                                BITMAP_SelectSourceFile, TBImage("arrowdown_s"),
                                BITMAP_Masking, TRUE,
                            EndObject,
                            GA_RelVerify, TRUE,
                        EndObject,
                        LAYOUT_AddChild, m_gad[GADID_ARROWLEFT] = (struct Gadget *)ButtonObject,
                            GA_ID, GADID_ARROWLEFT,
                            GA_HintInfo, "Move image left",
                            GA_Image, BitMapObject,
                                BITMAP_Screen, m_s,
                                BITMAP_SourceFile, TBImage("arrowleft"),
                                BITMAP_SelectSourceFile, TBImage("arrowleft_s"),
                                BITMAP_Masking, TRUE,
                            EndObject,
                            GA_RelVerify, TRUE,
                        EndObject,
                        LAYOUT_AddChild, m_gad[GADID_ARROWRIGHT] = (struct Gadget *)ButtonObject,
                            GA_ID, GADID_ARROWRIGHT,
                            GA_HintInfo, "Move image right",
                            GA_Image, BitMapObject,
                                BITMAP_Screen, m_s,
                                BITMAP_SourceFile, TBImage("arrowright"),
                                BITMAP_SelectSourceFile, TBImage("arrowright_s"),
                                BITMAP_Masking, TRUE,
                            EndObject,
                            GA_RelVerify, TRUE,
                        EndObject,
                    EndVGroup,
                    CHILD_WeightedWidth, 0,
                EndHGroup,
        TAG_DONE)) != NULL)
        {
                if ((win = RA_OpenWindow(winobj)) != NULL)
                {
                        IIntuition->GetAttr(WINDOW_HorizObject, winobj, (uint32 *)&m_horizprop);
                        IIntuition->GetAttr(WINDOW_VertObject, winobj, (uint32 *)&m_vertprop);
                        IIntuition->SetGadgetAttrs(m_horizprop, win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
                        IIntuition->SetGadgetAttrs(m_vertprop, win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
                        IIntuition->SetGadgetAttrs(m_spacegad, win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
                        return winobj;
                }
                IIntuition->DisposeObject(winobj);
        }
        return NULL;
}

int CGUI :: Setup(CConfig *cfg, CProject *proj)
{
        struct Window *win;
        uint32 sigmask;

        if (proj == NULL)
        {
            proj = new CProject;
            proj->LoadDefaultIcon(WBPROJECT);
            proj->SetName("Unnamed");
        }
        m_proj  = proj;
        m_cfg   = cfg;
        if ((m_s = IIntuition->OpenScreenTags(NULL,
                SA_LikeWorkbench,       TRUE,
                SA_Title,                       "Icon Editor NG (C)2010-2011 Robert Szacki",
        TAG_DONE)) != NULL)
        {
                g_friendbm = m_s->RastPort.BitMap;
                if ((m_editwin = SetupEditWin(cfg, proj)) != NULL)
                {
                        SetProps();
                        IIntuition->GetAttr(WINDOW_SigMask, m_editwin, &sigmask);
                        m_sigmask = sigmask;
                        if ((m_previewwin = SetupPreviewWin(cfg, proj)) != NULL)
                        {
                                IIntuition->GetAttr(WINDOW_SigMask, m_previewwin, &sigmask);
                                m_sigmask |= sigmask;
                                if ((m_toolbarwin = SetupToolbarWin(cfg)) != NULL)
                                {
                                    IIntuition->GetAttr(WINDOW_SigMask, m_toolbarwin, &sigmask);
                                    m_sigmask |= sigmask;
                                    if ((m_toolboxwin = SetupToolboxWin(cfg)) != NULL)
                                    {
                                        IIntuition->GetAttr(WINDOW_SigMask, m_toolboxwin, &sigmask);
                                        m_sigmask |= sigmask;
                                        if ((m_port = IExec->CreateMsgPort()) != NULL)
                                        {
                                            m_sigmask |= 1L << m_port->mp_SigBit;
                                            if ((m_palettewin = SetupPaletteWin(cfg)) != NULL)
                                            {
                                                IIntuition->GetAttr(WINDOW_SigMask, m_palettewin, &sigmask);
                                                m_sigmask |= sigmask;
                                                if ((m_tempbm = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, m_s->RastPort.BitMap)) != NULL)
                                                {
                                                    if ((m_undobm[0] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, m_s->RastPort.BitMap)) != NULL)
                                                    {
                                                        if ((m_undobm[1] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, m_s->RastPort.BitMap)) != NULL)
                                                        {
                                                            if ((m_alphatempbm = IGraphics->AllocBitMap(256, 256, 8, BMF_CLEAR, m_s->RastPort.BitMap)) != NULL)
                                                            {
                                                                IExec->NewList(&m_undobuffer[0]);
                                                                IExec->NewList(&m_undobuffer[1]);
                                                                CopyBuffer(0);
                                                                CopyBuffer(1);
                                                                return SUCCESS;
                                                            }
                                                            IGraphics->FreeBitMap(m_undobm[1]);
                                                        }
                                                        IGraphics->FreeBitMap(m_undobm[0]);
                                                    }
                                                    IGraphics->FreeBitMap(m_tempbm);
                                                }
                                                IIntuition->DisposeObject(m_palettewin);
                                            }
                                            IExec->DeleteMsgPort(m_port);
                                        }
                                        IIntuition->DisposeObject(m_toolboxwin);
                                    }
                                    IIntuition->DisposeObject(m_toolbarwin);
                                }
                                IIntuition->DisposeObject(m_previewwin);
                        }
                        IIntuition->DisposeObject(m_editwin);
                }
                IIntuition->CloseScreen(m_s);
        }
        return FAILURE;
}

void CGUI :: Shutdown()
{
    struct MyMessage *mymsg;
    int i;

        if (m_toolboxwin != NULL)
            IIntuition->DisposeObject(m_toolboxwin);
        if (m_toolbarwin != NULL)
                IIntuition->DisposeObject(m_toolbarwin);
        if (m_previewwin != NULL)
                IIntuition->DisposeObject(m_previewwin);
        if (m_editwin != NULL)
                IIntuition->DisposeObject(m_editwin);
        if (m_palettewin != NULL)
                IIntuition->DisposeObject(m_palettewin);
        for (i = 0; i < COLORS; i++)
            IGraphics->ReleasePen(m_s->ViewPort.ColorMap, m_pens[i]);
        if (m_s != NULL)
                IIntuition->CloseScreen(m_s);
        if (m_proj != NULL)
        {
                m_proj->FreeIcon();
                delete m_proj;
        }
        while ((mymsg = (struct MyMessage *)IExec->GetMsg(m_port)) != NULL)
            IExec->FreeMem(mymsg, sizeof(struct MyMessage));
        IExec->DeleteMsgPort(m_port);
        IGraphics->FreeBitMap(m_tempbm);
        IGraphics->FreeBitMap(m_alphatempbm);
        IGraphics->FreeBitMap(m_undobm[0]);
        IGraphics->FreeBitMap(m_undobm[1]);
        FlushBuffer(0);
        FlushBuffer(1);
}

