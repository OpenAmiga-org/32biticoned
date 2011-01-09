
/*
	32-bit Icon Editor project management
*/

#include <reaction/reaction_macros.h>
#include <stdio.h>
#include <stdlib.h>
#include <workbench/icon.h>
#include <images/bitmap.h>
#include <graphics/blitattr.h>
#include <images/bitmap.h>
#include <proto/icon.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/picasso96api.h>
#include <proto/bitmap.h>
#include "project.h"

extern struct BitMap *friendbm;

/* SetDefProject - loads icon and prepares all graphics buffers for it */

struct Project *SetDefProject(char *name, LONG type)
{
	struct Project *proj;
	struct DiskObject *dobj;	
	ULONG format;
	UBYTE *imagedata1, *imagedata2, *image, *alpha;
	int x, y;
	struct BitMap *bm;
	struct RastPort rp;
	ULONG color;
	
	IGraphics->InitRastPort(&rp);
	if ((proj = IExec->AllocMem(sizeof(struct Project), MEMF_SHARED|MEMF_CLEAR)) != NULL) {
		if ((dobj = (name==NULL?IIcon->GetIconTags(NULL, 
		ICONGETA_GetDefaultType, 		type, 
		ICONGETA_GetPaletteMappedIcon, 	TRUE, 
		TAG_DONE):
		IIcon->GetIconTags(name, 
		ICONGETA_GetPaletteMappedIcon, 	TRUE, 
		TAG_DONE))) != NULL) {
			IIcon->IconControl(dobj, ICONCTRLA_GetImageDataFormat, &format);			
			if (format == IDFMT_BITMAPPED) {
				IIcon->FreeDiskObject(dobj);
				dobj = (name==NULL?IIcon->GetIconTags(NULL, 
				ICONGETA_GetDefaultType, 		type, 
				ICONGETA_GetPaletteMappedIcon, 	FALSE, 
				TAG_DONE):
				IIcon->GetIconTags(name, 
				ICONGETA_GetPaletteMappedIcon, 	FALSE));
			}
			if (format != IDFMT_BITMAPPED) {				
				IIcon->IconControl(dobj, 
				ICONCTRLA_GetBitMap1, 		&proj->bm[0],
				ICONCTRLA_GetBitMap2, 		&proj->bm[1], 
				ICONCTRLA_GetImageData1, 	&imagedata1,
				ICONCTRLA_GetImageData2, 	&imagedata2, 
				ICONCTRLA_GetWidth, 		&proj->width,
				ICONCTRLA_GetHeight, 		&proj->height,
				ICONCTRLA_UseFriendBitMap, (format == IDFMT_DIRECTMAPPED?TRUE:FALSE), TAG_DONE);
			}
			else {
				IIcon->IconControl(dobj, 
				ICONCTRLA_GetBitMap1, 		&proj->bm[0],
				ICONCTRLA_GetBitMap2, 		&proj->bm[1], 
				TAG_DONE);
			}
			if (format == IDFMT_BITMAPPED) {
				proj->width = IGraphics->GetBitMapAttr(proj->bm[0], BMA_WIDTH);
				proj->height = IGraphics->GetBitMapAttr(proj->bm[0], BMA_HEIGHT);
			}
			proj->depth = IGraphics->GetBitMapAttr(proj->bm[0], BMA_DEPTH);
			proj->dobj = dobj;			
			if (format == IDFMT_DIRECTMAPPED) {
				proj->bm[0] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, proj->bm[0]);
				rp.BitMap = proj->bm[0];
				IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00000000);
				proj->bm[1] = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, proj->bm[1]);
				rp.BitMap = proj->bm[1];
				IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00000000);
				IGraphics->BltBitMapTags(
					BLITA_SrcX, 	0,
					BLITA_SrcY, 	0, 
					BLITA_DestX,	0,
					BLITA_DestY,	0,
					BLITA_Width,	proj->width,
					BLITA_Height,	proj->height,
					BLITA_Source, 	imagedata1,
					BLITA_SrcBytesPerRow, proj->width * 4,
					BLITA_Dest, 	proj->bm[0],
					BLITA_SrcType, 	BLITT_ARGB32,
					BLITA_DestType, BLITT_BITMAP,
					BLITA_UseSrcAlpha, FALSE,
				TAG_DONE);
				IGraphics->BltBitMapTags(
					BLITA_SrcX, 	0,
					BLITA_SrcY, 	0,
					BLITA_DestX, 	0,
					BLITA_DestY, 	0,
					BLITA_Width, 	proj->width,
					BLITA_Height, 	proj->height,
					BLITA_Source, 	imagedata2,
					BLITA_SrcBytesPerRow, proj->width * 4,
					BLITA_Dest, 	proj->bm[1],
					BLITA_SrcType, 	BLITT_ARGB32,
					BLITA_DestType, BLITT_BITMAP,
					BLITA_UseSrcAlpha, FALSE,
				TAG_DONE);
			}
			else
			{				
				bm = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, friendbm);
				rp.BitMap = bm;
				IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00000000);
				IGraphics->BltBitMapTags(
					BLITA_SrcX, 	0,
					BLITA_SrcY, 	0, 
					BLITA_DestX, 	0,
					BLITA_DestY, 	0,
					BLITA_Width, 	proj->width,
					BLITA_Height, 	proj->height,
					BLITA_Source, 	proj->bm[0],
					BLITA_Dest, 	bm,
					BLITA_SrcType, 	BLITT_BITMAP,
					BLITA_DestType, BLITT_BITMAP,					
				TAG_DONE);
				proj->bm[0] = bm;
				bm = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, friendbm);
				rp.BitMap = bm;
				IP96->p96RectFill(&rp, 0, 0, 255, 255, 0x00000000);
				IGraphics->BltBitMapTags(
					BLITA_SrcX, 	0,
					BLITA_SrcY, 	0, 
					BLITA_DestX, 	0,
					BLITA_DestY, 	0,
					BLITA_Width, 	proj->width,
					BLITA_Height,	proj->height,
					BLITA_Source,	proj->bm[1],
					BLITA_Dest, 	bm,
					BLITA_SrcType, 	BLITT_BITMAP,
					BLITA_DestType, BLITT_BITMAP,					
				TAG_DONE);
				proj->bm[1] = bm;				
			}
			proj->alphamask[0] = IExec->AllocMem(256 * 256, MEMF_SHARED|MEMF_CLEAR);
			proj->alphamask[1] = IExec->AllocMem(256 * 256, MEMF_SHARED|MEMF_CLEAR);			
			if (format == IDFMT_DIRECTMAPPED)
			{
				image = imagedata1;
				alpha = proj->alphamask[0];
				for (y = 0; y < proj->height; y++) {
					for (x = 0; x < proj->width; x++) {
						*alpha++ = *image;
						image += 4;
					}
					alpha += (256 - proj->width);
				}						
				image = imagedata2;
				alpha = proj->alphamask[1];
				for (y = 0; y < proj->height; y++) {
					for (x = 0; x < proj->width; x++) {
						*alpha++ = *image;
						image += 4;
					}
					alpha += (256 - proj->width);
				}	
			}
			else {
				for (y = 0; y < 256; y++)	{
					for (x = 0; x < 256; x++) {
						rp.BitMap = proj->bm[0];
						color = IP96->p96ReadPixel(&rp, x, y);
						proj->alphamask[0][(y * 256) + x] = 0xFF;
						rp.BitMap = proj->bm[1];
						color = IP96->p96ReadPixel(&rp, x, y);
						proj->alphamask[1][(y * 256) + x] = 0xFF;
					}
				}
			}									
			return proj;
		}
		IExec->FreeMem(proj, sizeof(struct Project));
	}
	return NULL;
}

void FreeProject(struct Project *proj)
{
	if (proj != NULL) {
		if (proj->dobj != NULL) {
			IIcon->FreeDiskObject(proj->dobj);
			IGraphics->FreeBitMap(proj->bm[0]);
			IGraphics->FreeBitMap(proj->bm[1]);
			IExec->FreeMem(proj->alphamask[0], 256 * 256);
			IExec->FreeMem(proj->alphamask[1], 256 * 256);
		}
	}
}

int StoreProject(struct Project *proj, char *name)
{
	int result=0;
	UBYTE *data, *data2;	
	
	if ((data = IExec->AllocMem(proj->width * proj->height * 4, MEMF_SHARED|MEMF_CLEAR)) != NULL) {
		if ((data2 = IExec->AllocMem(proj->width * proj->height * 4, MEMF_SHARED|MEMF_CLEAR)) != NULL) {
			IGraphics->BltBitMapTags(
				BLITA_SrcX, 			0,
				BLITA_SrcY, 			0, 
				BLITA_DestX, 			0,
				BLITA_DestY,			0,
				BLITA_Width, 			proj->width,
				BLITA_Height, 			proj->height,
				BLITA_Source, 			proj->bm[0],
				BLITA_DestBytesPerRow, 	proj->width * 4,
				BLITA_Dest, 			data,
				BLITA_SrcType, 			BLITT_BITMAP,
				BLITA_DestType, 		BLITT_ARGB32,				
			TAG_DONE);
			IGraphics->BltBitMapTags(
				BLITA_SrcX, 			0,
				BLITA_SrcY, 			0, 
				BLITA_DestX, 			0,
				BLITA_DestY, 			0,
				BLITA_Width, 			proj->width,
				BLITA_Height, 			proj->height,
				BLITA_Source, 			proj->bm[1],
				BLITA_DestBytesPerRow, 	proj->width * 4,
				BLITA_Dest, 			data2,
				BLITA_SrcType, 			BLITT_BITMAP,
				BLITA_DestType, 		BLITT_ARGB32,
			TAG_DONE);
			IIcon->IconControl(proj->dobj, ICONCTRLA_SetImageDataFormat, IDFMT_DIRECTMAPPED,
				ICONCTRLA_SetImageData1, data, ICONCTRLA_SetImageData2, data2,
				ICONCTRLA_SetWidth, proj->width, ICONCTRLA_SetHeight, proj->height, TAG_DONE);			
			result = IIcon->PutIconTags(name, proj->dobj, TAG_DONE);	
			IExec->FreeMem(data2, proj->width * proj->height * 4);
		}
		IExec->FreeMem(data, proj->width * proj->height * 4);
	}
	return result;
}

int LoadImage(struct Project *proj, char *name, int state, struct Screen *pubs)
{
	struct Image *img;
	struct RastPort rp;
	struct BitMap *bm, *alphabm;
	uint32 width, height, depth;
	int x, y;
	ULONG alpha, color;
	
	img = (struct Image *)BitMapObject,
		BITMAP_SourceFile, name,
		BITMAP_Screen, pubs,
		BITMAP_Masking, TRUE,
		BITMAP_Precision, PRECISION_ICON,
	EndObject;
	if (img != NULL)
	{
		IGraphics->InitRastPort(&rp);
		rp.BitMap = proj->bm[state];
		IGraphics->SetRast(&rp, 0);
		IIntuition->GetAttr(BITMAP_BitMap, (Object *)img, (uint32 *)&bm);
		IIntuition->GetAttr(BITMAP_AlphaBitMap, (Object *)img, (uint32 *)&alphabm);
		IIntuition->GetAttr(BITMAP_Width, (Object *)img, &width);
		IIntuition->GetAttr(BITMAP_Height, (Object *)img, &height);
		if (width > 256)
			width =  256;
		if (height > 256)
			height = 256;
		proj->width = width;
		proj->height = height;
		if (alphabm != NULL) {					
			for (y = 0; y < height; y++) {
				for (x = 0; x < width; x++) {
					rp.BitMap = alphabm;
					alpha = IP96->p96ReadPixel(&rp, x, y);
					proj->alphamask[state][(y * 256) + x] = alpha;
					rp.BitMap = bm;
					color = IP96->p96ReadPixel(&rp, x, y);
					color &= 0x00FFFFFF;
					color |= alpha << 24;
					rp.BitMap = proj->bm[state];
					IP96->p96WritePixel(&rp, x, y, color);
				}
			}		
		}
		else {			
			rp.BitMap = proj->bm[state];
			IIntuition->DrawImage(&rp, img, 0, 0);
			for (y = 0; y < 256; y++)	{
				for (x = 0; x < 256; x++) {
					proj->alphamask[state][(y * 256) + x] = 0xFF;
				}
			}
		}
		//IIntuition->DrawImage(&rp, img, 0, 0);	
		IIntuition->DisposeObject((Object *)img);
		return 0;
	}
	return -1;
}
