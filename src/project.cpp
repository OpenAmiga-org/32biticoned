
#include <stdio.h>
#include <stdlib.h>
#include "project.h"
#include <proto/icon.h>
#include <proto/graphics.h>
#include <images/bitmap.h>
#include <reaction/reaction_macros.h>
#include <graphics/blitattr.h>
#include <graphics/rpattr.h>
#include <proto/Picasso96API.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/bitmap.h>

extern struct BitMap *g_friendbm;
extern uint32 colortable[256];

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
        IIcon->FreeDiskObject(m_dobj);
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
        IIcon->FreeDiskObject(m_dobj);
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
                IIcon->FreeDiskObject(m_dobj);
                if ((m_dobj = IIcon->GetIconTags(name, ICONGETA_GetPaletteMappedIcon, FALSE, TAG_DONE)) != NULL)
                {
                        if (LoadBitMappedIcon() == SUCCESS)
                                return SUCCESS;
                }
        }
        else if (format == IDFMT_PALETTEMAPPED)
        {
                IIcon->FreeDiskObject(m_dobj);
                if ((m_dobj = IIcon->GetIconTags(name, ICONGETA_GetPaletteMappedIcon, TRUE, TAG_DONE)) != NULL)
                {
                        if (LoadPaletteMappedIcon() == SUCCESS)
                                return SUCCESS;
                }
        }
        else if (LoadIcon() == SUCCESS)
            return SUCCESS;
        IIcon->FreeDiskObject(m_dobj);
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
        m_width = IGraphics->GetBitMapAttr(bm[0], BMA_WIDTH);
        m_height = IGraphics->GetBitMapAttr(bm[0], BMA_HEIGHT);
        if ((m_bm[0] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, g_friendbm)) != NULL)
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
                if ((m_bm[1] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, g_friendbm)) != NULL)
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
                         if ((m_alphabm[0] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, g_friendbm)) != NULL)
                         {
                                rp.BitMap = m_alphabm[0];
                                IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00FFFFFF);
                                if ((m_alphabm[1] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, g_friendbm)) != NULL)
                                {
                                        rp.BitMap = m_alphabm[1];
                                        IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00FFFFFF);
                                        return SUCCESS;
                                }
                                IGraphics->FreeBitMap(m_alphabm[0]);
                        }
                        IGraphics->FreeBitMap(m_bm[1]);
                }
                IGraphics->FreeBitMap(m_bm[0]);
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
        if ((m_bm[0] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, g_friendbm)) != NULL)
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
                if ((m_bm[1] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, g_friendbm)) != NULL)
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
                         if ((m_alphabm[0] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, g_friendbm)) != NULL)
                         {
                                rp.BitMap = m_alphabm[0];
                                IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00FFFFFF);
                                if ((m_alphabm[1] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, g_friendbm)) != NULL)
                                {
                                        rp.BitMap = m_alphabm[1];
                                        IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00FFFFFF);
                                        return SUCCESS;
                                }
                                IGraphics->FreeBitMap(m_alphabm[0]);
                        }
                        IGraphics->FreeBitMap(m_bm[1]);
                }
                IGraphics->FreeBitMap(m_bm[0]);
        }
        return FAILURE;
}


int CProject :: LoadIcon()
{
    uint32 format;
    struct BitMap *bm;
    uint8 *imagedata[2], *image;
    struct RastPort rp;
    int x, y;

        IIcon->IconControl(m_dobj, ICONCTRLA_GetImageDataFormat, &format, TAG_DONE);
        //if (format == IDFMT_DIRECTMAPPED)
        {
            IIcon->IconControl(m_dobj,
                ICONCTRLA_GetBitMap1,   &bm,
                ICONCTRLA_GetImageData1, &imagedata[0],
                ICONCTRLA_GetImageData2, &imagedata[1],
                ICONCTRLA_GetWidth,     &m_width,
                ICONCTRLA_GetHeight,    &m_height,
                ICONCTRLA_UseFriendBitMap,  TRUE,
            TAG_DONE);
            if ((m_bm[0] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, bm)) != NULL)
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
                if ((m_bm[1] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, bm)) != NULL)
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
                    if ((m_alphabm[0] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, bm)) != NULL)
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
                                                if ((m_alphabm[1] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, bm)) != NULL)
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
                                                IGraphics->FreeBitMap(m_alphabm[0]);
                    }
                    IGraphics->FreeBitMap(m_bm[1]);
                }
                IGraphics->FreeBitMap(m_bm[0]);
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
                                BLITA_Source,                   m_bm[0],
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
                                BLITA_Source,                   m_bm[1],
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

int CProject :: LoadImage(char *name, int state, struct Screen *pubs)
{
        struct Image *img;
        struct RastPort rp;
        struct BitMap *bm, *alphabm;
        uint32 width, height;
        struct RenderInfo ri={NULL, 256, 0, RGBFB_ALPHA8};

        img = (struct Image *)BitMapObject,
                BITMAP_SourceFile, name,
                BITMAP_Screen, pubs,
                BITMAP_Masking, TRUE,
                BITMAP_Precision, PRECISION_EXACT,
        EndObject;
        if (img != NULL)
        {
                IGraphics->InitRastPort(&rp);
                rp.BitMap = m_bm[state];
                IGraphics->SetRast(&rp, 0);
                alphabm = NULL;
                IIntuition->GetAttr(BITMAP_BitMap, (Object *)img, (uint32 *)&bm);
                IIntuition->GetAttr(BITMAP_Width, (Object *)img, &width);
                IIntuition->GetAttr(BITMAP_Height, (Object *)img, &height);
                IIntuition->GetAttr(BITMAP_AlphaBitMap, (Object *)img, (uint32 *)&alphabm);
                if (width > 256)
                        width =  256;
                if (height > 256)
                        height = 256;
                m_width = width;
                m_height = height;
                IGraphics->BltBitMap(bm, 0, 0, m_bm[state], 0, 0, width, height, 0xC0, 0xFF, NULL);
                if (alphabm != NULL)
                {
                        rp.BitMap = m_alphabm[state];
                        IP96->p96RectFill(&rp, 0, 0, 255, 255, 0);
                        rp.BitMap = alphabm;
                        if ((ri.Memory = malloc(256 * 256)) != NULL)
                        {
                                IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, width, height);
                                IGraphics->BltBitMapTags(
                                        BLITA_SrcX,     0,
                                        BLITA_SrcY,     0,
                                        BLITA_DestX,    0,
                                        BLITA_DestY,    0,
                                        BLITA_Width,    width,
                                        BLITA_Height,   height,
                                        BLITA_Source,   ri.Memory,
                                        BLITA_Dest,     m_alphabm[state],
                                        BLITA_SrcType,  BLITT_CHUNKY,
                                        BLITA_DestType, BLITT_BITMAP,
                                        BLITA_SrcBytesPerRow, 256,
                                        BLITA_CLUT,     colortable,
                                TAG_DONE);
                                free(ri.Memory);
                        }
                }
                else
                {
                        rp.BitMap = m_alphabm[state];
                        IGraphics->SetRPAttrs(&rp, RPTAG_APenColor, 0x00FFFFFF, TAG_DONE);
                        IGraphics->RectFill(&rp, 0, 0, 255, 255);
                }
                IIntuition->DisposeObject((Object *)img);
                return 0;
        }
        return -1;
}

void CProject :: CopyImage(int state)
{
    IGraphics->BltBitMap(m_bm[state], 0, 0, m_bm[state ^ 1], 0, 0, 256, 256, 0xC0, 0xFF, NULL);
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
