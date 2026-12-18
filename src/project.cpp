
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <new>
#include "project.h"
#include <proto/icon.h>
#include <proto/graphics.h>
#include <graphics/blitattr.h>
#include <graphics/rpattr.h>
#include <proto/Picasso96API.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/dos.h>
#include <proto/datatypes.h>
#include <datatypes/pictureclass.h>
#include <graphics/modeid.h>
#include <graphics/displayinfo.h>


void CProject :: FreeIcon()
{
        if (m_alphabm[0] != NULL)
                IGraphics->FreeBitMap(m_alphabm[0]);
        if (m_alphabm[1] != NULL)
                IGraphics->FreeBitMap(m_alphabm[1]);
    if (m_bm[0] != NULL)
        IGraphics->FreeBitMap(m_bm[0]);
    if (m_bm[1] != NULL)
        IGraphics->FreeBitMap(m_bm[1]);
    if (m_dobj != NULL)
    {
        FreeOwnData();
        IIcon->FreeDiskObject(m_dobj);
    }
    m_alphabm[0] = m_alphabm[1] = m_bm[0] = m_bm[1] = NULL;
    m_dobj = NULL;
    /* The other layers (their undo was freed by CGUI). */
    for (int i = 0; i < m_numlayers; i++)
    {
        if (i != m_curlayer)
        {
            for (int s = 0; s < 2; s++)
            {
                if (m_layer[i]->bm[s] != NULL)
                    IGraphics->FreeBitMap(m_layer[i]->bm[s]);
                if (m_layer[i]->alphabm[s] != NULL)
                    IGraphics->FreeBitMap(m_layer[i]->alphabm[s]);
            }
        }
        FreeFx(m_layer[i]);
        delete m_layer[i];
    }
    m_numlayers = 0;
    m_curlayer = 0;
    for (int s = 0; s < 2; s++)
        if (m_viewbm[s] != NULL)
            IGraphics->FreeBitMap(m_viewbm[s]);
    m_viewbm[0] = m_viewbm[1] = NULL;
    free(m_viewbuf);
    free(m_tmpbuf);
    m_viewbuf = m_tmpbuf = NULL;
    if (m_imgbm != NULL)
        IGraphics->FreeBitMap(m_imgbm);
    m_imgbm = NULL;
    free(m_imgidx);
    m_imgidx = NULL;
    m_numcolors = 0;
    memset(m_tmask, 0, sizeof(m_tmask));
    m_owntransp = TRANSP_NONE;
}

/* Reads a picture at its full size for an image tab: 32-bit ARGB from
   the datatype; without an alpha channel it is opaque. A palette picture
   also keeps its colour per pixel and its palette, and its own
   transparent colour (GIF, IFF) is applied. maxpixels (0: no limit): a
   larger picture is not read, TOOLARGE, so the user can be asked first. */
int CProject :: LoadPicture(const char *name, uint32 maxpixels)
{
    Object *dto;
    struct BitMapHeader *bmh = NULL;
    uint32 *argb, alpha = FALSE, w, h, i;
    APTR oldwin;
    int s;

    oldwin = IDOS->SetProcWindow((APTR)-1);
    dto = IDataTypes->NewDTObject((STRPTR)name,
        DTA_GroupID, GID_PICTURE,
        PDTA_DestMode, PMODE_V43,
        PDTA_Remap, FALSE,
    TAG_DONE);
    IDOS->SetProcWindow(oldwin);
    if (dto == NULL)
        return FAILURE;
    IDataTypes->GetDTAttrs(dto, PDTA_AlphaChannel, &alpha, TAG_DONE);
    if (IDataTypes->GetDTAttrs(dto, PDTA_BitMapHeader, &bmh, TAG_DONE) == 1 && bmh != NULL &&
        maxpixels != 0 && (uint64)bmh->bmh_Width * bmh->bmh_Height > maxpixels)
    {
        m_width = bmh->bmh_Width;
        m_height = bmh->bmh_Height;
        IDataTypes->DisposeDTObject(dto);
        return TOOLARGE;
    }
    if (bmh != NULL)
    {
        m_width = bmh->bmh_Width;       /* for the message when too large */
        m_height = bmh->bmh_Height;
    }
    if (bmh == NULL || (w = bmh->bmh_Width) == 0 || (h = bmh->bmh_Height) == 0 ||
        !PICTURE_FITS(w, h) ||
        (argb = (uint32 *)malloc(w * h * 4)) == NULL)
    {
        IDataTypes->DisposeDTObject(dto);
        return FAILURE;
    }
    IIntuition->IDoMethod(dto, PDTM_READPIXELARRAY, argb, PBPAFMT_ARGB, w * 4, 0, 0, w, h);
    if (!alpha)
        for (i = 0; i < w * h; i++)
            argb[i] |= 0xFF000000;
    ReadPalette(dto, bmh, argb, alpha);
    IDataTypes->DisposeDTObject(dto);
    /* Kept out of video memory: it is only read from. */
    if ((m_imgbm = IGraphics->AllocBitMapTags(w, h, 32,
            BMATags_PixelFormat, PIXF_A8R8G8B8,
            BMATags_UserPrivate, TRUE,
        TAG_DONE)) == NULL)
    {
        free(argb);
        return FAILURE;
    }
    IGraphics->BltBitMapTags(
        BLITA_Source, argb,
        BLITA_SrcType, BLITT_ARGB32,
        BLITA_SrcBytesPerRow, w * 4,
        BLITA_Dest, m_imgbm,
        BLITA_DestType, BLITT_BITMAP,
        BLITA_Width, w,
        BLITA_Height, h,
        BLITA_UseSrcAlpha, FALSE,
    TAG_DONE);
    free(argb);
    /* The icon bitmaps that tab code expects, empty. */
    for (s = 0; s < 2; s++)
        if ((m_bm[s] = AllocARGB(256, 256)) == NULL || (m_alphabm[s] = AllocARGB(256, 256)) == NULL)
        {
            FreeIcon();
            return FAILURE;
        }
    if (!InitLayers())
    {
        FreeIcon();
        return FAILURE;
    }
    m_width = w;
    m_height = h;
    SetName(name);
    return SUCCESS;
}

/* For LoadPicture: a picture of up to 256 colours keeps its colour per
   pixel and its palette. Its own transparency: an alpha channel from the
   datatype (the colours with fully transparent pixels count as the
   transparent ones), or one transparent colour, made transparent in argb
   here. Without memory it is simply a picture without a palette. */
void CProject :: ReadPalette(Object *dto, struct BitMapHeader *bmh, uint32 *argb, uint32 alpha)
{
    uint32 num = 0, *cregs = NULL, modeid = 0, w = bmh->bmh_Width, h = bmh->bmh_Height, i;

    /* HAM pictures have a palette, but their pixels are not colours of it. */
    IDataTypes->GetDTAttrs(dto, PDTA_ModeID, &modeid, TAG_DONE);
    if (bmh->bmh_Depth > 8 || (modeid != INVALID_ID && (modeid & HAM_KEY) != 0) ||
        IDataTypes->GetDTAttrs(dto, PDTA_NumColors, &num, PDTA_CRegs, &cregs, TAG_DONE) != 2 ||
        num == 0 || num > 256 || cregs == NULL ||
        (m_imgidx = (uint8 *)malloc(w * h)) == NULL)
        return;
    if (IIntuition->IDoMethod(dto, PDTM_READPIXELARRAY, m_imgidx, PBPAFMT_LUT8, w, 0, 0, w, h) == 0)
    {
        free(m_imgidx);
        m_imgidx = NULL;
        return;
    }
    m_numcolors = num;
    for (i = 0; i < num; i++)
        m_pal[i] = (cregs[i * 3] >> 24) << 16 | (cregs[i * 3 + 1] >> 24) << 8 | cregs[i * 3 + 2] >> 24;
    for (; i < 256; i++)
        m_pal[i] = 0;
    memset(m_tmask, 0, sizeof(m_tmask));
    if (alpha)
    {
        for (i = 0; i < w * h; i++)
            if ((argb[i] >> 24) == 0)
                m_tmask[m_imgidx[i] >> 3] |= 1 << (m_imgidx[i] & 7);
        m_owntransp = TRANSP_ALPHA;
    }
    else if (bmh->bmh_Masking == mskHasTransparentColor && bmh->bmh_Transparent < num)
    {
        m_tmask[bmh->bmh_Transparent >> 3] |= 1 << (bmh->bmh_Transparent & 7);
        for (i = 0; i < w * h; i++)
            if (m_imgidx[i] == bmh->bmh_Transparent)
                argb[i] &= 0x00FFFFFF;
        m_owntransp = TRANSP_COLOUR;
    }
}

/* A palette picture again from its colours: those in mask transparent,
   the others opaque. Row by row, so no second copy of a large picture. */
BOOL CProject :: SetTransparent(const uint8 *mask)
{
    uint32 *row, x, y, w = m_width;
    const uint8 *idx;

    if (m_imgidx == NULL || m_imgbm == NULL || (row = (uint32 *)malloc(w * 4)) == NULL)
        return FALSE;
    memcpy(m_tmask, mask, sizeof(m_tmask));
    m_owntransp = TRANSP_NONE;
    for (y = 0; y < m_height; y++)
    {
        idx = m_imgidx + y * w;
        for (x = 0; x < w; x++)
            row[x] = m_pal[idx[x]] | (MASKBIT(mask, idx[x]) ? 0 : 0xFF000000);
        IGraphics->BltBitMapTags(
            BLITA_Source, row,
            BLITA_SrcType, BLITT_ARGB32,
            BLITA_SrcBytesPerRow, w * 4,
            BLITA_Dest, m_imgbm,
            BLITA_DestType, BLITT_BITMAP,
            BLITA_DestY, y,
            BLITA_Width, w,
            BLITA_Height, 1,
            BLITA_UseSrcAlpha, FALSE,
        TAG_DONE);
    }
    free(row);
    return TRUE;
}

/* ---- The icon's Workbench data --------------------------------------- */

/* The DiskObject gets its own strings and drawer data back, and ours go. */
void CProject :: FreeOwnData()
{
    int i;

    if (!m_ownset)
        return;
    if (m_dobj != NULL)
    {
        m_dobj->do_DefaultTool = m_origtool;
        m_dobj->do_ToolTypes = m_origtt;
        m_dobj->do_DrawerData = m_origdd;
    }
    free(m_owntool);
    if (m_owntt != NULL)
    {
        for (i = 0; m_owntt[i] != NULL; i++)
            free(m_owntt[i]);
        free(m_owntt);
    }
    free(m_owndd);
    m_owntool = NULL;
    m_owntt = NULL;
    m_owndd = NULL;
    m_ownset = FALSE;
}

static BOOL DrawerType(int type)
{
    return type == WBDISK || type == WBDRAWER || type == WBGARBAGE;
}

BOOL CProject :: GetIconInfo(struct IconInfo *ii)
{
    uint32 frameless = FALSE;
    int i;

    memset(ii, 0, sizeof(*ii));
    if (m_dobj == NULL || m_imgbm != NULL)
        return FALSE;
    ii->type = m_dobj->do_Type;
    ii->stack = m_dobj->do_StackSize;
    ii->fixed = m_dobj->do_CurrentX != (LONG)NO_ICON_POSITION && m_dobj->do_CurrentY != (LONG)NO_ICON_POSITION;
    ii->x = ii->fixed ? m_dobj->do_CurrentX : 0;
    ii->y = ii->fixed ? m_dobj->do_CurrentY : 0;
    IIcon->IconControl(m_dobj, ICONCTRLA_GetFrameless, &frameless, TAG_DONE);
    ii->frameless = frameless != 0;
    if (m_dobj->do_DefaultTool != NULL)
        snprintf(ii->deftool, sizeof(ii->deftool), "%s", m_dobj->do_DefaultTool);
    if (m_dobj->do_DefaultTool != NULL && strlen(m_dobj->do_DefaultTool) >= TOOLTYPELEN)
        ii->cut = TRUE;
    if (m_dobj->do_ToolTypes != NULL)
        for (i = 0; m_dobj->do_ToolTypes[i] != NULL; i++)
        {
            if (ii->numtt == MAXTOOLTYPES || strlen(m_dobj->do_ToolTypes[i]) >= TOOLTYPELEN)
                ii->cut = TRUE;
            if (ii->numtt < MAXTOOLTYPES)
                snprintf(ii->tt[ii->numtt++], TOOLTYPELEN, "%s", m_dobj->do_ToolTypes[i]);
        }
    if (m_dobj->do_DrawerData != NULL)
    {
        struct DrawerData *dd = m_dobj->do_DrawerData;

        ii->left = dd->dd_NewWindow.LeftEdge;
        ii->top = dd->dd_NewWindow.TopEdge;
        ii->width = dd->dd_NewWindow.Width;
        ii->height = dd->dd_NewWindow.Height;
        ii->viewmode = dd->dd_ViewModes;
        ii->show = dd->dd_Flags & DDFLAGS_SHOWMASK;
    }
    else
    {
        ii->left = ii->top = 50;
        ii->width = 400;
        ii->height = 200;
    }
    return TRUE;
}

/* Puts ii into the DiskObject: written by Save, Export and Build, and
   kept in the .iced file (which holds the .info as Save writes it). */
BOOL CProject :: SetIconInfo(const struct IconInfo *ii)
{
    char *tool = NULL, **tt = NULL;
    struct DrawerData *dd = NULL;
    int i;

    if (m_dobj == NULL || m_imgbm != NULL)
        return FALSE;
    if ((tool = strdup(ii->deftool)) == NULL ||
        (tt = (char **)calloc(ii->numtt + 1, sizeof(char *))) == NULL)
    {
        free(tool);
        return FALSE;
    }
    for (i = 0; i < ii->numtt; i++)
        if ((tt[i] = strdup(ii->tt[i])) == NULL)
            break;
    if (i < ii->numtt || (DrawerType(ii->type) &&
        (dd = (struct DrawerData *)calloc(1, sizeof(*dd))) == NULL))
    {
        while (--i >= 0)
            free(tt[i]);
        free(tt);
        free(tool);
        return FALSE;
    }
    if (dd != NULL)
    {
        /* The rest of the window as it was, or as a drawer's usually is. */
        struct DrawerData *old = m_dobj->do_DrawerData;

        if (old != NULL)
            *dd = *old;
        else
        {
            dd->dd_NewWindow.DetailPen = dd->dd_NewWindow.BlockPen = (UBYTE)~0;
            dd->dd_CurrentX = dd->dd_CurrentY = 0;
        }
        dd->dd_NewWindow.LeftEdge = ii->left;
        dd->dd_NewWindow.TopEdge = ii->top;
        dd->dd_NewWindow.Width = ii->width;
        dd->dd_NewWindow.Height = ii->height;
        dd->dd_ViewModes = ii->viewmode;
        dd->dd_Flags = (dd->dd_Flags & ~DDFLAGS_SHOWMASK) | (ii->show & DDFLAGS_SHOWMASK);
    }
    /* The DiskObject's own strings stay with it (FreeOwnData). */
    if (!m_ownset)
    {
        m_origtool = m_dobj->do_DefaultTool;
        m_origtt = m_dobj->do_ToolTypes;
        m_origdd = m_dobj->do_DrawerData;
    }
    else
    {
        free(m_owntool);
        for (i = 0; m_owntt[i] != NULL; i++)
            free(m_owntt[i]);
        free(m_owntt);
        free(m_owndd);
    }
    m_owntool = tool;
    m_owntt = tt;
    m_owndd = dd;
    m_ownset = TRUE;
    m_dobj->do_Type = ii->type;
    m_dobj->do_StackSize = ii->stack;
    m_dobj->do_CurrentX = ii->fixed ? ii->x : (LONG)NO_ICON_POSITION;
    m_dobj->do_CurrentY = ii->fixed ? ii->y : (LONG)NO_ICON_POSITION;
    m_dobj->do_DefaultTool = tool[0] != '\0' ? tool : NULL;
    m_dobj->do_ToolTypes = tt;
    /* A tool or project keeps drawer data it may have; it is not used. */
    m_dobj->do_DrawerData = dd != NULL ? dd : m_origdd;
    IIcon->IconControl(m_dobj, ICONCTRLA_SetFrameless, ii->frameless, TAG_DONE);
    return TRUE;
}

int CProject :: LoadDefaultIcon(int type)
{
    if ((m_dobj = IIcon->GetIconTags(NULL,
        ICONGETA_GetDefaultType, type,
        ICONGETA_GetPaletteMappedIcon, TRUE,
    TAG_DONE)) != NULL)
    {
        if (LoadIcon() == SUCCESS)
            return SUCCESS;
        { IIcon->FreeDiskObject(m_dobj); m_dobj = NULL; }
    }
    return FAILURE;
}

int CProject :: LoadDiskIcon(char *name)
{
        uint32 format;

    if ((m_dobj = IIcon->GetIconTags(name,
        ICONGETA_GetPaletteMappedIcon, TRUE,
    TAG_DONE)) != NULL)
    {
        IIcon->IconControl(m_dobj, ICONCTRLA_GetImageDataFormat, &format, TAG_DONE);
        if (format == IDFMT_BITMAPPED)
        {
                { IIcon->FreeDiskObject(m_dobj); m_dobj = NULL; }
                if ((m_dobj = IIcon->GetIconTags(name, ICONGETA_GetPaletteMappedIcon, FALSE, TAG_DONE)) != NULL)
                {
                        if (LoadBitMappedIcon() == SUCCESS)
                                return SUCCESS;
                }
        }
        else if (format == IDFMT_PALETTEMAPPED)
        {
                { IIcon->FreeDiskObject(m_dobj); m_dobj = NULL; }
                if ((m_dobj = IIcon->GetIconTags(name, ICONGETA_GetPaletteMappedIcon, TRUE, TAG_DONE)) != NULL)
                {
                        if (LoadPaletteMappedIcon() == SUCCESS)
                                return SUCCESS;
                }
        }
        else if (LoadIcon() == SUCCESS)
            return SUCCESS;
        { IIcon->FreeDiskObject(m_dobj); m_dobj = NULL; }
    }
    return FAILURE;
}

int CProject :: LoadBitMappedIcon()
{
        struct BitMap *bm[2];
        struct RastPort rp;

        IIcon->IconControl(m_dobj,
                ICONCTRLA_GetBitMap1,           &bm[0],
                ICONCTRLA_GetBitMap2,           &bm[1],
        TAG_DONE);
        /* An icon with one image: the selected one is the same. */
        if (bm[0] == NULL)
                return FAILURE;
        if (bm[1] == NULL)
                bm[1] = bm[0];
        m_width = IGraphics->GetBitMapAttr(bm[0], BMA_WIDTH);
        m_height = IGraphics->GetBitMapAttr(bm[0], BMA_HEIGHT);
        if ((m_bm[0] = AllocARGB(256, 256)) != NULL)
        {
                IGraphics->InitRastPort(&rp);
                rp.BitMap = m_bm[0];
                IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00000000);
                IGraphics->BltBitMapTags(
                        BLITA_SrcX,     0,
                        BLITA_SrcY,     0,
                        BLITA_DestX,    0,
                        BLITA_DestY,    0,
                        BLITA_Width,    m_width,
                        BLITA_Height,   m_height,
                        BLITA_Source,   bm[0],
                        BLITA_Dest,     m_bm[0],
                        BLITA_SrcType,  BLITT_BITMAP,
                        BLITA_DestType, BLITT_BITMAP,
                TAG_DONE);
                if ((m_bm[1] = AllocARGB(256, 256)) != NULL)
                {
                        rp.BitMap = m_bm[1];
                        IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00000000);
                        IGraphics->BltBitMapTags(
                                BLITA_SrcX,     0,
                                BLITA_SrcY,     0,
                                BLITA_DestX,    0,
                                BLITA_DestY,    0,
                                BLITA_Width,    m_width,
                                BLITA_Height,   m_height,
                                BLITA_Source,   bm[1],
                                BLITA_Dest,     m_bm[1],
                                BLITA_SrcType,  BLITT_BITMAP,
                                BLITA_DestType, BLITT_BITMAP,
                        TAG_DONE);
                         if ((m_alphabm[0] = AllocARGB(256, 256)) != NULL)
                         {
                                rp.BitMap = m_alphabm[0];
                                IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00FFFFFF);
                                if ((m_alphabm[1] = AllocARGB(256, 256)) != NULL)
                                {
                                        rp.BitMap = m_alphabm[1];
                                        IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00FFFFFF);
                                        return SUCCESS;
                                }
                                { IGraphics->FreeBitMap(m_alphabm[0]); m_alphabm[0] = NULL; }
                        }
                        { IGraphics->FreeBitMap(m_bm[1]); m_bm[1] = NULL; }
                }
                { IGraphics->FreeBitMap(m_bm[0]); m_bm[0] = NULL; }
        }
        return FAILURE;
}

int CProject :: LoadPaletteMappedIcon()
{
        struct BitMap *bm[2];
        struct RastPort rp;

        IIcon->IconControl(m_dobj,
                ICONCTRLA_GetBitMap1,           &bm[0],
                ICONCTRLA_GetBitMap2,           &bm[1],
                ICONCTRLA_GetWidth,             &m_width,
                ICONCTRLA_GetHeight,            &m_height,
        TAG_DONE);
        if (bm[0] == NULL)
                return FAILURE;
        if (bm[1] == NULL)
                bm[1] = bm[0];
        if ((m_bm[0] = AllocARGB(256, 256)) != NULL)
        {
                IGraphics->InitRastPort(&rp);
                rp.BitMap = m_bm[0];
                IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00000000);
                IGraphics->BltBitMapTags(
                        BLITA_SrcX,     0,
                        BLITA_SrcY,     0,
                        BLITA_DestX,    0,
                        BLITA_DestY,    0,
                        BLITA_Width,    m_width,
                        BLITA_Height,   m_height,
                        BLITA_Source,   bm[0],
                        BLITA_Dest,     m_bm[0],
                        BLITA_SrcType,  BLITT_BITMAP,
                        BLITA_DestType, BLITT_BITMAP,
                TAG_DONE);
                if ((m_bm[1] = AllocARGB(256, 256)) != NULL)
                {
                        rp.BitMap = m_bm[1];
                        IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00000000);
                        IGraphics->BltBitMapTags(
                                BLITA_SrcX,     0,
                                BLITA_SrcY,     0,
                                BLITA_DestX,    0,
                                BLITA_DestY,    0,
                                BLITA_Width,    m_width,
                                BLITA_Height,   m_height,
                                BLITA_Source,   bm[1],
                                BLITA_Dest,     m_bm[1],
                                BLITA_SrcType,  BLITT_BITMAP,
                                BLITA_DestType, BLITT_BITMAP,
                        TAG_DONE);
                         if ((m_alphabm[0] = AllocARGB(256, 256)) != NULL)
                         {
                                rp.BitMap = m_alphabm[0];
                                IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00FFFFFF);
                                if ((m_alphabm[1] = AllocARGB(256, 256)) != NULL)
                                {
                                        rp.BitMap = m_alphabm[1];
                                        IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00FFFFFF);
                                        return SUCCESS;
                                }
                                { IGraphics->FreeBitMap(m_alphabm[0]); m_alphabm[0] = NULL; }
                        }
                        { IGraphics->FreeBitMap(m_bm[1]); m_bm[1] = NULL; }
                }
                { IGraphics->FreeBitMap(m_bm[0]); m_bm[0] = NULL; }
        }
        return FAILURE;
}


int CProject :: LoadIcon()
{
    uint32 format;
    uint8 *imagedata[2], *image;
    struct RastPort rp;
    int x, y;

        IIcon->IconControl(m_dobj, ICONCTRLA_GetImageDataFormat, &format, TAG_DONE);
        //if (format == IDFMT_DIRECTMAPPED)
        {
            IIcon->IconControl(m_dobj,
                ICONCTRLA_GetImageData1, &imagedata[0],
                ICONCTRLA_GetImageData2, &imagedata[1],
                ICONCTRLA_GetWidth,     &m_width,
                ICONCTRLA_GetHeight,    &m_height,
            TAG_DONE);
            /* An icon with one image: the selected one is the same. */
            if (imagedata[0] == NULL)
                return FAILURE;
            if (imagedata[1] == NULL)
                imagedata[1] = imagedata[0];
            if ((m_bm[0] = AllocARGB(256, 256)) != NULL)
            {
                IGraphics->InitRastPort(&rp);
                rp.BitMap = m_bm[0];
                IP96->p96RectFill(&rp, 0, 0, 255, 255, 0);
                IGraphics->BltBitMapTags(
                    BLITA_SrcX, 0,
                    BLITA_SrcY, 0,
                    BLITA_DestX,    0,
                    BLITA_DestY,    0,
                    BLITA_Width,    m_width,
                    BLITA_Height,   m_height,
                    BLITA_Source,   imagedata[0],
                    BLITA_SrcBytesPerRow, m_width * 4,
                    BLITA_Dest,     m_bm[0],
                    BLITA_SrcType,  BLITT_ARGB32,
                    BLITA_DestType, BLITT_BITMAP,
                    BLITA_UseSrcAlpha, FALSE,
                TAG_DONE);
                if ((m_bm[1] = AllocARGB(256, 256)) != NULL)
                {
                    rp.BitMap = m_bm[1];
                    IP96->p96RectFill(&rp, 0, 0, 255, 255, 0);
                    IGraphics->BltBitMapTags(
                        BLITA_SrcX, 0,
                        BLITA_SrcY, 0,
                        BLITA_DestX,    0,
                        BLITA_DestY,    0,
                        BLITA_Width,    m_width,
                        BLITA_Height,   m_height,
                        BLITA_Source,   imagedata[1],
                        BLITA_SrcBytesPerRow, m_width * 4,
                        BLITA_Dest,     m_bm[1],
                        BLITA_SrcType,  BLITT_ARGB32,
                        BLITA_DestType, BLITT_BITMAP,
                        BLITA_UseSrcAlpha, FALSE,
                    TAG_DONE);
                    if ((m_alphabm[0] = AllocARGB(256, 256)) != NULL)
                    {
                                                rp.BitMap = m_alphabm[0];
                                                IP96->p96RectFill(&rp, 0, 0, 255, 255, 0);
                                                image = imagedata[0];
                                                for (y = 0; y < m_height; y++)
                                                {
                                                        for (x = 0; x < m_width; x++)
                                                        {
                                                                IGraphics->SetRPAttrs(&rp, RPTAG_APenColor, *image * 0x00010101, TAG_DONE);
                                                                IGraphics->WritePixel(&rp, x, y);
                                                                image += 4;
                                                        }
                                                }
                                                if ((m_alphabm[1] = AllocARGB(256, 256)) != NULL)
                        {
                                                        rp.BitMap = m_alphabm[1];
                                                        IP96->p96RectFill(&rp, 0, 0, 255, 255, 0);
                                                        image = imagedata[1];
                                                        for (y = 0; y < m_height; y++)
                                                        {
                                                                for (x = 0; x < m_width; x++)
                                                                {
                                                                        IGraphics->SetRPAttrs(&rp, RPTAG_APenColor, *image * 0x00010101, TAG_DONE);
                                                                        IGraphics->WritePixel(&rp, x, y);
                                                                        image += 4;
                                                                }
                                                        }
                                                        return SUCCESS;
                                                }
                                                { IGraphics->FreeBitMap(m_alphabm[0]); m_alphabm[0] = NULL; }
                    }
                    { IGraphics->FreeBitMap(m_bm[1]); m_bm[1] = NULL; }
                }
                { IGraphics->FreeBitMap(m_bm[0]); m_bm[0] = NULL; }
            }
        }
    return FAILURE;
}


int CProject :: SaveIcon(char *name)
{
        int result=0;
        UBYTE *data, *data2;

        if ((data = (UBYTE *)IExec->AllocMem(m_width * m_height * 4, MEMF_SHARED|MEMF_CLEAR)) != NULL) {
                if ((data2 = (UBYTE *)IExec->AllocMem(m_width * m_height * 4, MEMF_SHARED|MEMF_CLEAR)) != NULL) {
                        IGraphics->BltBitMapTags(
                                BLITA_SrcX,                     0,
                                BLITA_SrcY,                     0,
                                BLITA_DestX,                    0,
                                BLITA_DestY,                    0,
                                BLITA_Width,                    m_width,
                                BLITA_Height,                   m_height,
                                BLITA_Source,                   GetViewBitMap(0),
                                BLITA_DestBytesPerRow,  m_width * 4,
                                BLITA_Dest,                     data,
                                BLITA_SrcType,                  BLITT_BITMAP,
                                BLITA_DestType,                 BLITT_ARGB32,
                        TAG_DONE);
                        IGraphics->BltBitMapTags(
                                BLITA_SrcX,                     0,
                                BLITA_SrcY,                     0,
                                BLITA_DestX,                    0,
                                BLITA_DestY,                    0,
                                BLITA_Width,                    m_width,
                                BLITA_Height,                   m_height,
                                BLITA_Source,                   GetViewBitMap(1),
                                BLITA_DestBytesPerRow,  m_width * 4,
                                BLITA_Dest,                     data2,
                                BLITA_SrcType,                  BLITT_BITMAP,
                                BLITA_DestType,                 BLITT_ARGB32,
                        TAG_DONE);
                        IIcon->IconControl(m_dobj,
                                ICONCTRLA_SetImageDataFormat, IDFMT_DIRECTMAPPED,
                                ICONCTRLA_SetImageData1, data,
                                ICONCTRLA_SetImageData2, data2,
                                ICONCTRLA_SetWidth, m_width,
                                ICONCTRLA_SetHeight, m_height,
                        TAG_DONE);
                        result = IIcon->PutIconTags(name, m_dobj, TAG_DONE);
                        IExec->FreeMem(data2, m_width * m_height * 4);
                }
                IExec->FreeMem(data, m_width * m_height * 4);
        }
        return result;
}

BOOL CProject :: SetImageARGB(const uint32 *argb, int w, int h, int state)
{
    struct RenderInfo ri = {NULL, 0, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    uint32 *grey;
    int i;

    if (w < 1 || h < 1 || w > 256 || h > 256 || (grey = (uint32 *)malloc(w * h * 4)) == NULL)
        return FALSE;
    for (i = 0; i < w * h; i++)
        grey[i] = (argb[i] >> 24) * 0x00010101;
    IGraphics->InitRastPort(&rp);
    rp.BitMap = m_bm[state];
    IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00000000);
    ri.Memory = (APTR)argb;
    ri.BytesPerRow = w * 4;
    IP96->p96WritePixelArray(&ri, 0, 0, &rp, 0, 0, w, h);
    rp.BitMap = m_alphabm[state];
    IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00000000);
    ri.Memory = grey;
    IP96->p96WritePixelArray(&ri, 0, 0, &rp, 0, 0, w, h);
    free(grey);
    m_width = w;
    m_height = h;
    return TRUE;
}

void CProject :: MoveLeft(int state)
{
        int i;
        struct RastPort rp;

        IGraphics->BltBitMap(m_bm[state], 1, 0, m_bm[state], 0, 0, 255, 256, 0xC0, 0xFF, NULL);
        IGraphics->InitRastPort(&rp);
        rp.BitMap = m_bm[state];
        for (i = 0; i < 256; i++)
                IP96->p96WritePixel(&rp, 255, i, 0x00000000);
}

void CProject :: MoveRight(int state)
{
        int i;
        struct RastPort rp;

        IGraphics->BltBitMap(m_bm[state], 0, 0, m_bm[state], 1, 0, 255, 256, 0xC0, 0xFF, NULL);
        IGraphics->InitRastPort(&rp);
        rp.BitMap = m_bm[state];
        for (i = 0; i < 256; i++)
                IP96->p96WritePixel(&rp, 0, i, 0x00000000);
}

void CProject :: MoveUp(int state)
{
        int i;
        struct RastPort rp;

        IGraphics->BltBitMap(m_bm[state], 0, 1, m_bm[state], 0, 0, 256, 255, 0xC0, 0xFF, NULL);
        IGraphics->InitRastPort(&rp);
        rp.BitMap = m_bm[state];
        for (i = 0; i < 256; i++)
                IP96->p96WritePixel(&rp, i, 255, 0x00000000);
}

void CProject :: MoveDown(int state)
{
        int i;
        struct RastPort rp;

        IGraphics->BltBitMap(m_bm[state], 0, 0, m_bm[state], 0, 1, 256, 255, 0xC0, 0xFF, NULL);
        IGraphics->InitRastPort(&rp);
        rp.BitMap = m_bm[state];
        for (i = 0; i < 256; i++)
                IP96->p96WritePixel(&rp, i, 0, 0x00000000);
}

/* ---- layers ------------------------------------------------------------ */

#define LSIZE 256

/* Makes every pixel 0x00000000. */
void ClearBitMap(struct BitMap *bm)
{
    struct RastPort rp;

    IGraphics->InitRastPort(&rp);
    rp.BitMap = bm;
    IP96->p96RectFill(&rp, 0, 0, LSIZE - 1, LSIZE - 1, 0x00000000);
}

static struct BitMap *AllocLayerBitMap()
{
    struct BitMap *bm;

    if ((bm = AllocARGB(LSIZE, LSIZE)) != NULL)
        ClearBitMap(bm);
    return bm;
}

BOOL CProject :: Buffers()
{
    if (m_viewbuf == NULL)
        m_viewbuf = (uint32 *)malloc(LSIZE * LSIZE * 4);
    if (m_tmpbuf == NULL)
        m_tmpbuf = (uint32 *)malloc(LSIZE * LSIZE * 4);
    return m_viewbuf != NULL && m_tmpbuf != NULL;
}

/* The icon's images become "Layer 0", the only layer. */
BOOL CProject :: InitLayers()
{
    struct IconLayer *l;

    if (m_numlayers > 0)
        return TRUE;
    if ((l = new (std::nothrow) IconLayer) == NULL)
        return FALSE;
    memset(l, 0, sizeof(*l));
    IExec->NewList(&l->undo[0]);
    IExec->NewList(&l->undo[1]);
    strcpy(l->name, "Layer 0");
    m_layer[0] = l;
    m_numlayers = 1;
    m_curlayer = 0;
    m_layerseq = 1;
    return TRUE;
}

/* A new, empty layer named "Layer n" (not in the list yet). */
struct IconLayer *CProject :: NewLayer()
{
    struct IconLayer *l;
    int s;

    if ((l = new (std::nothrow) IconLayer) == NULL)
        return NULL;
    memset(l, 0, sizeof(*l));
    IExec->NewList(&l->undo[0]);
    IExec->NewList(&l->undo[1]);
    snprintf(l->name, LAYERNAMELEN, "Layer %d", m_layerseq++);
    for (s = 0; s < 2; s++)
    {
        l->bm[s] = AllocLayerBitMap();
        l->alphabm[s] = AllocLayerBitMap();
        if (l->bm[s] == NULL || l->alphabm[s] == NULL)
        {
            FreeLayer(l);
            return NULL;
        }
    }
    return l;
}

/* Frees a layer that is not in the list and not the current one (its
   undo must be freed already). */
void CProject :: FreeLayer(struct IconLayer *l)
{
    int s;

    for (s = 0; s < 2; s++)
    {
        if (l->bm[s] != NULL)
            IGraphics->FreeBitMap(l->bm[s]);
        if (l->alphabm[s] != NULL)
            IGraphics->FreeBitMap(l->alphabm[s]);
    }
    FreeFx(l);
    delete l;
}

BOOL CProject :: InsertLayer(int at, struct IconLayer *l)
{
    int i;

    if (m_numlayers >= MAXLAYERS || at < 0 || at > m_numlayers)
        return FALSE;
    for (i = m_numlayers; i > at; i--)
        m_layer[i] = m_layer[i - 1];
    m_layer[at] = l;
    m_numlayers++;
    if (at <= m_curlayer && m_numlayers > 1)
        m_curlayer++;
    return TRUE;
}

/* Takes a layer that is not the current one out of the list. */
struct IconLayer *CProject :: RemoveLayer(int i)
{
    struct IconLayer *l;
    int j;

    if (i < 0 || i >= m_numlayers || i == m_curlayer)
        return NULL;
    l = m_layer[i];
    for (j = i; j < m_numlayers - 1; j++)
        m_layer[j] = m_layer[j + 1];
    m_numlayers--;
    if (i < m_curlayer)
        m_curlayer--;
    return l;
}

/* Makes layer i the current one: its images become the project's own. */
void CProject :: SetCurLayer(int i)
{
    struct IconLayer *old = m_layer[m_curlayer], *l = m_layer[i];
    int s;

    if (i == m_curlayer)
        return;
    for (s = 0; s < 2; s++)
    {
        old->bm[s] = m_bm[s];
        old->alphabm[s] = m_alphabm[s];
        m_bm[s] = l->bm[s];
        m_alphabm[s] = l->alphabm[s];
        l->bm[s] = l->alphabm[s] = NULL;
    }
    m_curlayer = i;
}

/* Swaps two layers in the stack (the current one goes with its place). */
void CProject :: SwapLayers(int a, int b)
{
    struct IconLayer *t = m_layer[a];

    m_layer[a] = m_layer[b];
    m_layer[b] = t;
    if (m_curlayer == a)
        m_curlayer = b;
    else if (m_curlayer == b)
        m_curlayer = a;
}

struct BitMap *CProject :: LayerBitMap(int i, int state)
{
    return i == m_curlayer ? m_bm[state] : m_layer[i]->bm[state];
}

void CProject :: FreeFx(struct IconLayer *l)
{
    for (int s = 0; s < 2; s++)
    {
        free(l->fxbuf[s]);
        l->fxbuf[s] = NULL;
    }
}

void CProject :: SetLayerFx(int i, int state, const struct LayerFx *f)
{
    m_layer[i]->fx[state] = *f;
    m_layer[i]->fxdirty[state] = TRUE;
}

BOOL CProject :: LayerHasFx(int i)
{
    return LayerFxActive(&m_layer[i]->fx[0]) || LayerFxActive(&m_layer[i]->fx[1]);
}

BOOL CProject :: LayerFxPixels(int i, int state, uint32 *out)
{
    uint32 *fx;
    int y;

    if ((fx = FxLook(i, state)) == NULL)
        return FALSE;
    for (y = 0; y < (int)m_height; y++)
        memcpy(out + y * LSIZE, fx + y * LSIZE, m_width * 4);
    return TRUE;
}

void CProject :: FxDirtyRect(int i, int state, int x0, int y0, int x1, int y1)
{
    struct IconLayer *l = m_layer[i];
    int r;

    if (l->fxdirty[state] || !LayerFxActive(&l->fx[state]))
        return;
    /* What the effects of those pixels reach. */
    r = LayerFxReach(&l->fx[state]);
    x0 -= r; y0 -= r; x1 += r; y1 += r;
    if (!l->fxrset[state])
    {
        l->fxr[state][0] = x0; l->fxr[state][1] = y0;
        l->fxr[state][2] = x1; l->fxr[state][3] = y1;
        l->fxrset[state] = TRUE;
        return;
    }
    if (x0 < l->fxr[state][0]) l->fxr[state][0] = x0;
    if (y0 < l->fxr[state][1]) l->fxr[state][1] = y0;
    if (x1 > l->fxr[state][2]) l->fxr[state][2] = x1;
    if (y1 > l->fxr[state][3]) l->fxr[state][3] = y1;
}

void CProject :: FxDirty(int i)
{
    for (int j = 0; j < m_numlayers; j++)
        if (i < 0 || i == j)
            m_layer[j]->fxdirty[0] = m_layer[j]->fxdirty[1] = TRUE;
}

/* Layer i's look with its effects for this image: its fxbuf, worked out
   again when it is out of date; NULL when it has no effects (or memory
   runs out: then it is drawn without them). Uses m_tmpbuf. */
uint32 *CProject :: FxLook(int i, int state)
{
    struct IconLayer *l = m_layer[i];
    struct RenderInfo ri = {m_tmpbuf, LSIZE * 4, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    struct FxParams p;

    if (!LayerFxActive(&l->fx[state]) || !Buffers())
    {
        /* Effects off: the memory goes back. */
        free(l->fxbuf[state]);
        l->fxbuf[state] = NULL;
        return NULL;
    }
    if (l->fxbuf[state] == NULL)
    {
        if ((l->fxbuf[state] = (uint32 *)calloc(LSIZE * LSIZE, 4)) == NULL)
            return NULL;
        l->fxdirty[state] = TRUE;
    }
    /* A new icon size (a picture loaded into it) changes every layer. */
    if (l->fxdirty[state] || l->fxw[state] != m_width || l->fxh[state] != m_height)
    {
        IGraphics->InitRastPort(&rp);
        rp.BitMap = LayerBitMap(i, state);
        IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, m_width, m_height);
        LayerFxParams(&l->fx[state], &p);
        FxApply((const uint32_t *)m_tmpbuf, (uint32_t *)l->fxbuf[state], m_width, m_height, LSIZE, &p);
        l->fxdirty[state] = FALSE;
        l->fxrset[state] = FALSE;
        l->fxw[state] = m_width;
        l->fxh[state] = m_height;
    }
    else if (l->fxrset[state] && !m_fxdefer)
    {
        /* Only the part that changed, from the pixels around it. */
        int *b = l->fxr[state], r, x0, y0, x1, y1;

        LayerFxParams(&l->fx[state], &p);
        r = FxReach(&p);
        x0 = b[0] - r < 0 ? 0 : b[0] - r;
        y0 = b[1] - r < 0 ? 0 : b[1] - r;
        x1 = b[2] + r > (int)m_width - 1 ? (int)m_width - 1 : b[2] + r;
        y1 = b[3] + r > (int)m_height - 1 ? (int)m_height - 1 : b[3] + r;
        if (x0 <= x1 && y0 <= y1)
        {
            IGraphics->InitRastPort(&rp);
            rp.BitMap = LayerBitMap(i, state);
            IP96->p96ReadPixelArray(&ri, x0, y0, &rp, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
            if (!FxApplyRect((const uint32_t *)m_tmpbuf, (uint32_t *)l->fxbuf[state], m_width, m_height, LSIZE, &p,
                b[0], b[1], b[2], b[3]))
            {
                /* Out of memory: all of it next time. */
                l->fxdirty[state] = TRUE;
                return l->fxbuf[state];
            }
        }
        l->fxrset[state] = FALSE;
    }
    return l->fxbuf[state];
}

/* Puts layers lo .. hi-1 together (bottom first) into out (256 pixels
   per row), for the rectangle x0, y0 - x1, y1, each with its effects. */
void CProject :: Compose(int state, int lo, int hi, int x0, int y0, int x1, int y1, uint32 *out)
{
    struct RenderInfo ri = {NULL, LSIZE * 4, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    int i, x, y, w, h;

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > LSIZE - 1) x1 = LSIZE - 1;
    if (y1 > LSIZE - 1) y1 = LSIZE - 1;
    w = x1 - x0 + 1;
    h = y1 - y0 + 1;
    if (w <= 0 || h <= 0)
        return;
    for (y = y0; y <= y1; y++)
        memset(out + y * LSIZE + x0, 0, w * 4);
    if (!Buffers())
        return;
    IGraphics->InitRastPort(&rp);
    ri.Memory = m_tmpbuf;
    for (i = lo; i < hi; i++)
    {
        const uint32 *src;

        if (m_layer[i]->hidden)
            continue;
        if ((src = FxLook(i, state)) == NULL)
        {
            rp.BitMap = LayerBitMap(i, state);
            IP96->p96ReadPixelArray(&ri, x0, y0, &rp, x0, y0, w, h);
            src = m_tmpbuf;
        }
        for (y = y0; y <= y1; y++)
            for (x = x0; x <= x1; x++)
                out[y * LSIZE + x] = OverPixel(out[y * LSIZE + x], src[y * LSIZE + x]);
    }
}

/* The image as it looks, all layers together with their effects; with
   one visible layer and no effects it is the layer itself. Only the
   rectangle given is brought up to date. */
struct BitMap *CProject :: GetViewBitMap(int state, int x0, int y0, int x1, int y1)
{
    struct RenderInfo ri = {NULL, LSIZE * 4, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;

    if (m_numlayers == 0 || (m_numlayers == 1 && !m_layer[0]->hidden && !LayerFxActive(&m_layer[0]->fx[state])))
        return m_bm[state];
    if (m_viewbm[state] == NULL && (m_viewbm[state] = AllocARGB(LSIZE, LSIZE)) == NULL)
        return m_bm[state];
    if (!Buffers())
        return m_bm[state];
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > LSIZE - 1) x1 = LSIZE - 1;
    if (y1 > LSIZE - 1) y1 = LSIZE - 1;
    if (x0 > x1 || y0 > y1)
        return m_viewbm[state];
    Compose(state, 0, m_numlayers, x0, y0, x1, y1, m_viewbuf);
    IGraphics->InitRastPort(&rp);
    rp.BitMap = m_viewbm[state];
    ri.Memory = m_viewbuf;
    IP96->p96WritePixelArray(&ri, x0, y0, &rp, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    return m_viewbm[state];
}

/* ---- project files ------------------------------------------------------

   A project keeps an icon with all its layers:
     "IEDP", version (2 or 3), width, height, number of layers, current layer,
     layer counter, length of the icon file, icon name (256 bytes),
     the icon file (.info, everything but the images: tool types, default
     tool, type, position, ...; its images are the layers together),
     then per layer: name (32 bytes), flags (version 2: 1 = hidden),
     (version 3:) the number of effect words n, n words of the normal
     image's live effects and n of the selected image's (LayerFxPack),
     normal image, selected image (width x height ARGB each). All numbers
     are 32 bit big endian. Version 3 is written only when a layer has
     effects, so that projects without them still open in older
     builds. Version 4 (only when a layer is shared): a layer with flag
     2 is a shared layer; after its flags comes the name of its file in
     the shared drawer (256 bytes), and nothing else. */

#define PROJ_MAGIC 0x49454450   /* "IEDP" */
#define PROJ_VERSION 4
#define LAYER_HIDDEN 1
#define LAYER_SHARED 2

/* A temporary icon file, named after this task so that two iconeds don't
   share it. */
static void TempName(char *buf, int len)
{
    snprintf(buf, len, "T:iconed_project_%08lx", (unsigned long)IExec->FindTask(NULL));
}

struct ProjHeader
{
    uint32 magic, version, width, height, numlayers, curlayer, layerseq, infosize;
    char iconname[256];
};

static BOOL WriteAll(BPTR fh, const void *buf, int32 len)
{
    return IDOS->Write(fh, buf, len) == len;
}

static BOOL ReadAll(BPTR fh, void *buf, int32 len)
{
    return IDOS->Read(fh, buf, len) == len;
}

int CProject :: SaveProject(char *name)
{
    struct ProjHeader hd;
    struct RenderInfo ri = {NULL, LSIZE * 4, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    BPTR fh, ifh;
    uint8 *info = NULL;
    int64 isize;
    int i, s, y;
    BOOL ok;
    char temp[64], tempinfo[72], newname[1040];
    BOOL deleted;

    if (!Buffers())
        return FAILURE;
    TempName(temp, sizeof(temp));
    snprintf(tempinfo, sizeof(tempinfo), "%s.info", temp);
    /* The icon file as Save would write it. */
    if (!SaveIcon(temp))
    {
        IDOS->Delete(tempinfo);
        return FAILURE;
    }
    if ((ifh = IDOS->Open(tempinfo, MODE_OLDFILE)) == ZERO)
    {
        IDOS->Delete(tempinfo);
        return FAILURE;
    }
    isize = IDOS->GetFileSize(ifh);
    if (isize > 0 && isize < 16 * 1024 * 1024 && (info = (uint8 *)malloc(isize)) != NULL)
        ok = ReadAll(ifh, info, (int32)isize);
    else
        ok = FALSE;
    IDOS->Close(ifh);
    IDOS->Delete(tempinfo);
    if (!ok)
    {
        free(info);
        return FAILURE;
    }
    memset(&hd, 0, sizeof(hd));
    hd.magic = PROJ_MAGIC;
    hd.version = 2;
    for (i = 0; i < m_numlayers; i++)
        if (!IsShared(i) && (LayerFxStored(&m_layer[i]->fx[0]) || LayerFxStored(&m_layer[i]->fx[1])))
            hd.version = 3;
    if (HasShared())
        hd.version = 4;
    hd.width = m_width;
    hd.height = m_height;
    hd.numlayers = m_numlayers;
    hd.curlayer = m_curlayer;
    hd.layerseq = m_layerseq;
    hd.infosize = (uint32)isize;
    strncpy(hd.iconname, m_name, sizeof(hd.iconname) - 1);
    /* Written under a new name first: a failed save leaves the old file. */
    snprintf(newname, sizeof(newname), "%s.new", name);
    if ((fh = IDOS->Open(newname, MODE_NEWFILE)) == ZERO)
    {
        free(info);
        return FAILURE;
    }
    ok = WriteAll(fh, &hd, sizeof(hd)) && WriteAll(fh, info, hd.infosize);
    free(info);
    IGraphics->InitRastPort(&rp);
    ri.Memory = m_tmpbuf;
    for (i = 0; ok && i < m_numlayers; i++)
    {
        uint32 flags = (m_layer[i]->hidden ? LAYER_HIDDEN : 0) | (IsShared(i) ? LAYER_SHARED : 0);

        ok = WriteAll(fh, m_layer[i]->name, LAYERNAMELEN) && WriteAll(fh, &flags, 4);
        /* A shared layer: only its file's name; the file has the rest. */
        if (IsShared(i))
        {
            if (ok)
                ok = WriteAll(fh, m_layer[i]->shared, SHAREDNAMELEN);
            continue;
        }
        if (ok && hd.version >= 3)
        {
            uint32 n = LFX_WORDS;
            uint8 fxw[2][LFX_WORDS * 4];

            LayerFxPack(&m_layer[i]->fx[0], fxw[0]);
            LayerFxPack(&m_layer[i]->fx[1], fxw[1]);
            ok = WriteAll(fh, &n, 4) && WriteAll(fh, fxw, sizeof(fxw));
        }
        for (s = 0; ok && s < 2; s++)
        {
            rp.BitMap = LayerBitMap(i, s);
            IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, m_width, m_height);
            for (y = 0; ok && y < (int)m_height; y++)
                ok = WriteAll(fh, m_tmpbuf + y * LSIZE, m_width * 4);
        }
    }
    if (!IDOS->Close(fh))
        ok = FALSE;
    deleted = FALSE;
    if (ok)
    {
        deleted = IDOS->Delete(name);
        ok = IDOS->Rename(newname, name);
    }
    if (!ok)
    {
        /* With the old file gone, the new one is all there is: keep it. */
        if (!deleted)
            IDOS->Delete(newname);
        return FAILURE;
    }
    strncpy(m_projname, name, sizeof(m_projname) - 1);
    m_projname[sizeof(m_projname) - 1] = '\0';
    return SUCCESS;
}

/* Writes ARGB pixels (256 per row) into an image and its grey alpha. */
static void PutPixels(uint32 *buf, uint32 *grey, struct BitMap *bm, struct BitMap *abm, uint32 w, uint32 h)
{
    struct RenderInfo ri = {buf, LSIZE * 4, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    uint32 i;

    IGraphics->InitRastPort(&rp);
    rp.BitMap = bm;
    IP96->p96WritePixelArray(&ri, 0, 0, &rp, 0, 0, w, h);
    for (i = 0; i < LSIZE * LSIZE; i++)
        grey[i] = (buf[i] >> 24) * 0x00010101;
    ri.Memory = grey;
    rp.BitMap = abm;
    IP96->p96WritePixelArray(&ri, 0, 0, &rp, 0, 0, w, h);
}

/* Loads a project into this (empty) CProject; on failure it is empty
   again. */
int CProject :: LoadProject(char *name, const char *shareddir)
{
    if (ReadProject(name) == SUCCESS)
    {
        ReloadShared(shareddir);
        return SUCCESS;
    }
    FreeIcon();
    return FAILURE;
}

int CProject :: ReadProject(char *name)
{
    struct ProjHeader hd;
    BPTR fh, ifh;
    uint8 *info;
    uint32 i, s, y;
    BOOL ok;
    char temp[64], tempinfo[72];

    TempName(temp, sizeof(temp));
    snprintf(tempinfo, sizeof(tempinfo), "%s.info", temp);

    if (!Buffers())
        return FAILURE;
    if ((fh = IDOS->Open(name, MODE_OLDFILE)) == ZERO)
        return FAILURE;
    if (!ReadAll(fh, &hd, sizeof(hd)) || hd.magic != PROJ_MAGIC || (hd.version < 1 || hd.version > PROJ_VERSION) ||
        hd.width < 1 || hd.width > LSIZE || hd.height < 1 || hd.height > LSIZE ||
        hd.numlayers < 1 || hd.numlayers > MAXLAYERS || hd.curlayer >= hd.numlayers ||
        hd.infosize == 0 || hd.infosize > 16 * 1024 * 1024 || (info = (uint8 *)malloc(hd.infosize)) == NULL)
    {
        IDOS->Close(fh);
        return FAILURE;
    }
    hd.iconname[sizeof(hd.iconname) - 1] = '\0';
    /* The icon file: everything but the layers. */
    ok = ReadAll(fh, info, hd.infosize);
    if (ok && (ifh = IDOS->Open(tempinfo, MODE_NEWFILE)) != ZERO)
    {
        ok = WriteAll(ifh, info, hd.infosize);
        IDOS->Close(ifh);
    }
    else
        ok = FALSE;
    free(info);
    if (ok)
        ok = LoadDiskIcon(temp) == SUCCESS;
    IDOS->Delete(tempinfo);
    if (!ok)
    {
        IDOS->Close(fh);
        return FAILURE;
    }
    if (m_width != hd.width || m_height != hd.height)
        ok = FALSE;
    /* The layers. */
    m_numlayers = 0;
    m_layerseq = 0;
    m_curlayer = -1;    /* until the current layer is read */
    for (i = 0; ok && i < hd.numlayers; i++)
    {
        struct IconLayer *l;

        if (i == hd.curlayer)
        {
            if ((l = new (std::nothrow) IconLayer) == NULL)
            {
                ok = FALSE;
                break;
            }
            memset(l, 0, sizeof(*l));
            IExec->NewList(&l->undo[0]);
            IExec->NewList(&l->undo[1]);
        }
        else if ((l = NewLayer()) == NULL)
        {
            ok = FALSE;
            break;
        }
        m_layer[m_numlayers++] = l;
        if (i == hd.curlayer)
            m_curlayer = i;
        ok = ReadAll(fh, l->name, LAYERNAMELEN);
        l->name[LAYERNAMELEN - 1] = '\0';
        if (ok && hd.version >= 2)
        {
            uint32 flags;

            ok = ReadAll(fh, &flags, 4);
            l->hidden = (flags & LAYER_HIDDEN) != 0;
            /* A shared layer: its pixels come from its file (LoadProject),
               until then none; the icon's own images are not its. */
            if (ok && hd.version >= 4 && (flags & LAYER_SHARED))
            {
                ok = ReadAll(fh, l->shared, SHAREDNAMELEN);
                l->shared[SHAREDNAMELEN - 1] = '\0';
                if (ok && l->shared[0] == '\0')
                    ok = FALSE;
                l->missing = TRUE;
                if (ok && i == hd.curlayer)
                    for (s = 0; s < 2; s++)
                    {
                        ClearBitMap(m_bm[s]);
                        ClearBitMap(m_alphabm[s]);
                    }
                continue;
            }
        }
        if (ok && hd.version >= 3)
        {
            uint32 n;
            uint8 fxw[64 * 4];

            /* Words this build does not know are read and left out. */
            ok = ReadAll(fh, &n, 4) && n <= 64;
            for (s = 0; ok && s < 2; s++)
            {
                if ((ok = ReadAll(fh, fxw, n * 4)))
                    LayerFxUnpack(&l->fx[s], fxw, (int)n);
                l->fxdirty[s] = TRUE;
            }
        }
        for (s = 0; ok && s < 2; s++)
        {
            memset(m_tmpbuf, 0, LSIZE * LSIZE * 4);
            for (y = 0; ok && y < hd.height; y++)
                ok = ReadAll(fh, m_tmpbuf + y * LSIZE, hd.width * 4);
            if (ok)
            {
                if (i == hd.curlayer)
                    PutPixels(m_tmpbuf, m_viewbuf, m_bm[s], m_alphabm[s], LSIZE, LSIZE);
                else
                    PutPixels(m_tmpbuf, m_viewbuf, l->bm[s], l->alphabm[s], LSIZE, LSIZE);
            }
        }
    }
    IDOS->Close(fh);
    m_layerseq = hd.layerseq > m_numlayers ? hd.layerseq : m_numlayers;
    if (!ok || m_numlayers != (int)hd.numlayers)
        return FAILURE;
    SetName(hd.iconname);  /* CGUI::OpenLayers names it after the file */
    strncpy(m_projname, name, sizeof(m_projname) - 1);
    m_projname[sizeof(m_projname) - 1] = '\0';
    return SUCCESS;
}

/* ---- shared layers ------------------------------------------------------ */

BOOL CProject :: HasShared()
{
    for (int i = 0; i < m_numlayers; i++)
        if (IsShared(i))
            return TRUE;
    return FALSE;
}

int CProject :: FirstMissing()
{
    for (int i = 0; i < m_numlayers; i++)
        if (IsShared(i) && m_layer[i]->missing)
            return i;
    return -1;
}

BOOL CProject :: SharedDate(struct DateStamp *ds)
{
    BOOL any = FALSE;

    for (int i = 0; i < m_numlayers; i++)
        if (IsShared(i) && !m_layer[i]->missing &&
            (!any || IDOS->CompareDates(ds, &m_layer[i]->shareddate) > 0))
        {
            *ds = m_layer[i]->shareddate;
            any = TRUE;
        }
    return any;
}

/* Reads an .iced file's header and skips its icon file; FALSE when it
   is not one. */
static BOOL ReadHeader(BPTR fh, struct ProjHeader *hd)
{
    return ReadAll(fh, hd, sizeof(*hd)) && hd->magic == PROJ_MAGIC &&
        hd->version >= 1 && hd->version <= PROJ_VERSION &&
        hd->width >= 1 && hd->width <= LSIZE && hd->height >= 1 && hd->height <= LSIZE &&
        hd->numlayers >= 1 && hd->numlayers <= MAXLAYERS &&
        hd->infosize > 0 && hd->infosize <= 16 * 1024 * 1024 &&
        IDOS->ChangeFilePosition(fh, hd->infosize, OFFSET_CURRENT);
}

/* Goes past one layer of an .iced file after its name and flags (a
   shared layer's name is read into shared, when given). */
static BOOL SkipLayer(BPTR fh, const struct ProjHeader *hd, uint32 flags, char *shared)
{
    char name[SHAREDNAMELEN];
    uint32 n = 0;

    if (hd->version >= 4 && (flags & LAYER_SHARED))
    {
        if (!ReadAll(fh, name, SHAREDNAMELEN))
            return FALSE;
        if (shared != NULL)
        {
            memcpy(shared, name, SHAREDNAMELEN);
            shared[SHAREDNAMELEN - 1] = '\0';
        }
        return TRUE;
    }
    if (hd->version >= 3 && (!ReadAll(fh, &n, 4) || n > 64 ||
        !IDOS->ChangeFilePosition(fh, n * 4 * 2, OFFSET_CURRENT)))
        return FALSE;
    return IDOS->ChangeFilePosition(fh, (int64)hd->width * hd->height * 4 * 2, OFFSET_CURRENT);
}

int CProject :: IcedLayers(const char *path, BOOL *shared)
{
    struct ProjHeader hd;
    BPTR fh;
    uint32 i, flags;
    char name[LAYERNAMELEN];
    int n = -1;

    if (shared != NULL)
        *shared = FALSE;
    if ((fh = IDOS->Open(path, MODE_OLDFILE)) == ZERO)
        return -1;
    if (ReadHeader(fh, &hd))
    {
        n = (int)hd.numlayers;
        /* Only version 4 can have shared layers. */
        for (i = 0; hd.version >= 4 && i < hd.numlayers; i++)
        {
            if (!ReadAll(fh, name, LAYERNAMELEN) || !ReadAll(fh, &flags, 4))
            {
                n = -1;
                break;
            }
            if ((flags & LAYER_SHARED) && shared != NULL)
                *shared = TRUE;
            if (!SkipLayer(fh, &hd, flags, NULL))
            {
                n = -1;
                break;
            }
        }
    }
    IDOS->Close(fh);
    return n;
}

int CProject :: SharedRefs(const char *path, const char *oldname, const char *newname)
{
    struct ProjHeader hd;
    BPTR fh;
    uint32 i, flags;
    char name[LAYERNAMELEN], shared[SHAREDNAMELEN], to[SHAREDNAMELEN];
    int count = 0;

    if ((fh = IDOS->Open(path, MODE_OLDFILE)) == ZERO)
        return -1;
    if (!ReadHeader(fh, &hd))
    {
        IDOS->Close(fh);
        return -1;
    }
    if (newname != NULL)
    {
        memset(to, 0, sizeof(to));
        strncpy(to, newname, SHAREDNAMELEN - 1);
    }
    for (i = 0; hd.version >= 4 && i < hd.numlayers; i++)
    {
        if (!ReadAll(fh, name, LAYERNAMELEN) || !ReadAll(fh, &flags, 4))
        {
            count = -1;
            break;
        }
        if (hd.version >= 4 && (flags & LAYER_SHARED))
        {
            if (!ReadAll(fh, shared, SHAREDNAMELEN))
            {
                count = -1;
                break;
            }
            shared[SHAREDNAMELEN - 1] = '\0';
            if (strcasecmp(shared, oldname) != 0)
                continue;
            count++;
            /* The name in place: the file stays as it is otherwise. */
            if (newname != NULL &&
                (!IDOS->ChangeFilePosition(fh, -SHAREDNAMELEN, OFFSET_CURRENT) || !WriteAll(fh, to, SHAREDNAMELEN)))
            {
                count = -1;
                break;
            }
        }
        else if (!SkipLayer(fh, &hd, flags, NULL))
        {
            count = -1;
            break;
        }
    }
    IDOS->Close(fh);
    return count;
}

/* Reads layer i's shared file into its images and effects, centred when
   the sizes differ; FALSE (and nothing drawn) when it is not there or
   not an .iced file with one layer of its own. */
BOOL CProject :: ReadShared(int i, const char *shareddir)
{
    struct IconLayer *l = m_layer[i];
    struct ProjHeader hd;
    struct ExamineData *ed;
    struct LayerFx fx[2];
    char path[1100], name[LAYERNAMELEN];
    uint32 flags = 0, n = 0, s, y, ox, oy, w, h;
    uint32 *pix = NULL;
    uint8 fxw[64 * 4];
    BPTR fh = ZERO;
    BOOL ok = FALSE;

    memset(fx, 0, sizeof(fx));
    for (s = 0; s < 2; s++)
    {
        ClearBitMap(LayerBitMap(i, s));
        ClearBitMap(i == m_curlayer ? m_alphabm[s] : l->alphabm[s]);
    }
    l->missing = TRUE;
    /* A name only, never a path (a damaged file must not point
       elsewhere). */
    if (shareddir == NULL || !Buffers() || l->shared[0] == '\0' || strpbrk(l->shared, ":/") != NULL)
        goto done;
    snprintf(path, sizeof(path), "%s", shareddir);
    if (!IDOS->AddPart(path, l->shared, sizeof(path) - 8))
        goto done;
    strcat(path, ".iced");
    if ((fh = IDOS->Open(path, MODE_OLDFILE)) == ZERO || !ReadHeader(fh, &hd) || hd.numlayers != 1 ||
        !ReadAll(fh, name, LAYERNAMELEN) || (hd.version >= 2 && !ReadAll(fh, &flags, 4)) ||
        (flags & LAYER_SHARED) || (pix = (uint32 *)malloc(hd.width * hd.height * 4)) == NULL)
        goto done;
    if (hd.version >= 3)
    {
        if (!ReadAll(fh, &n, 4) || n > 64)
            goto done;
        for (s = 0; s < 2; s++)
        {
            if (!ReadAll(fh, fxw, n * 4))
                goto done;
            LayerFxUnpack(&fx[s], fxw, (int)n);
        }
    }
    /* Centred: as much of it as the icon holds. */
    w = hd.width < m_width ? hd.width : m_width;
    h = hd.height < m_height ? hd.height : m_height;
    ox = (m_width - w) / 2;
    oy = (m_height - h) / 2;
    for (s = 0; s < 2; s++)
    {
        uint32 sx = (hd.width - w) / 2, sy = (hd.height - h) / 2;

        if (!ReadAll(fh, pix, hd.width * hd.height * 4))
            goto done;
        memset(m_tmpbuf, 0, LSIZE * LSIZE * 4);
        for (y = 0; y < h; y++)
            memcpy(m_tmpbuf + (oy + y) * LSIZE + ox, pix + (sy + y) * hd.width + sx, w * 4);
        PutPixels(m_tmpbuf, m_viewbuf, LayerBitMap(i, s), i == m_curlayer ? m_alphabm[s] : l->alphabm[s], LSIZE, LSIZE);
    }
    if ((ed = IDOS->ExamineObjectTags(EX_StringNameInput, path, TAG_DONE)) != NULL)
    {
        l->shareddate = ed->Date;
        IDOS->FreeDosObject(DOS_EXAMINEDATA, ed);
    }
    ok = TRUE;
done:
    if (fh != ZERO)
        IDOS->Close(fh);
    free(pix);
    /* Missing: no effects, and nothing of what was read before the error. */
    for (s = 0; s < 2; s++)
    {
        if (!ok)
            memset(&fx[s], 0, sizeof(fx[s]));
        l->fx[s] = fx[s];
        l->fxdirty[s] = TRUE;
    }
    if (!ok)
    {
        for (s = 0; s < 2; s++)
        {
            ClearBitMap(LayerBitMap(i, s));
            ClearBitMap(i == m_curlayer ? m_alphabm[s] : l->alphabm[s]);
        }
    }
    l->missing = !ok;
    return ok;
}

BOOL CProject :: ReloadShared(const char *shareddir, const char *only)
{
    BOOL any = FALSE;

    for (int i = 0; i < m_numlayers; i++)
        if (IsShared(i) && (only == NULL || strcasecmp(m_layer[i]->shared, only) == 0))
        {
            ReadShared(i, shareddir);
            any = TRUE;
        }
    return any;
}

struct IconLayer *CProject :: NewSharedLayer(const char *name)
{
    struct IconLayer *l;

    if ((l = NewLayer()) == NULL)
        return NULL;
    m_layerseq--;           /* it has a name of its own */
    strncpy(l->shared, name, SHAREDNAMELEN - 1);
    snprintf(l->name, LAYERNAMELEN, "%s", name);
    l->missing = TRUE;
    return l;
}
