
#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdio.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <intuition/icclass.h>
#include <utility/tagitem.h>
#include <libraries/gadtools.h>
#include <gadgets/colorwheel.h>
#include <gadgets/gradientslider.h>
#include <intuition/gadgetclass.h>
#include <graphics/gfxmacros.h>
#include <graphics/blitattr.h>

#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/colorwheel.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/wb.h>
#include <proto/Picasso96API.h>
#include "editor.h"
#include "gui.h"
#include "errors.h"

#define min(a,b) ((a)<=(b)?(a):(b))
#define max(a,b) ((a)>=(b)?(a):(b))

ULONG renderfunc(struct Hook *hook, APTR space, struct gpRender *gpr);
ULONG idcmpfunc(struct Hook *hook, APTR window, struct IntuiMessage *msg);
ULONG levelfunc(struct Hook *hook, APTR slider, struct TagItem *tags);
ULONG sliderdispfunc(struct Hook *hook, APTR slider, struct TagItem *tags);
ULONG previewfunc(struct Hook *hook, APTR space, struct gpRender *gpr);

extern struct BitMap *friendbm;
extern ULONG colortable[];

struct Hook renderhook=
{{NULL,NULL},(ULONG(*)())&renderfunc, NULL, NULL},
idcmphook=
{{NULL,NULL},(ULONG(*)())&idcmpfunc, NULL, NULL},
levelhook=
{{NULL,NULL},(ULONG(*)())&levelfunc, NULL, NULL},
sliderdisphook=
{{NULL,NULL},(ULONG(*)())&sliderdispfunc, NULL, NULL},
previewhook=
{{NULL, NULL},(ULONG(*)())&previewfunc, NULL, NULL};

struct NewMenu mymenu[]=
{
	{NM_TITLE, "Project", 0, 0, 0, 0},
	{NM_ITEM, "New Icon", "N", 0, 0, 0},
	{NM_ITEM, NM_BARLABEL, 0, 0, 0, 0},
	{NM_ITEM, "Load Icon...", "O", 0, 0, 0},
	{NM_ITEM, NM_BARLABEL, 0, 0, 0, 0},
	{NM_ITEM, "Save Icon", "S", 0, 0, 0},
	{NM_ITEM, "Save Icon As...", "A", 0, 0, 0},
	{NM_ITEM, NM_BARLABEL, 0, 0, 0, 0},
	{NM_ITEM, "Quit", "Q", 0, 0, 0},
	{NM_TITLE, "Icon type", 0, 0, 0, 0},
	{NM_ITEM, "Disk", 0, CHECKIT, 30, 0},		// 1
	{NM_ITEM, "Drawer", 0, CHECKIT, 29, 0},	// 2
	{NM_ITEM, "Tool", 0, CHECKIT, 27, 0},		// 4
	{NM_ITEM, "Project", 0, CHECKIT | CHECKED, 23, 0},	// 8
	{NM_ITEM, "Garbage", 0, CHECKIT, 15, 0},	// 16
	{NM_TITLE, "Sketchboard", 0, 0, 0, 0},
	{NM_ITEM, "Auto Top Left", 0, 0, 0, 0},
	{NM_ITEM, NM_BARLABEL, 0, 0, 0, 0},	
	{NM_ITEM, "Minimize sketchboard", 0, 0, 0, 0},
	{NM_TITLE, "Images", 0, 0, 0, 0},
	{NM_ITEM, "Copy Image", 0, 0, 0, 0},
	{NM_ITEM, NM_BARLABEL, 0, 0, 0, 0},
	{NM_ITEM, "Load Image", 0, 0, 0, 0},
	{NM_END}
};

char *states[]={"Normal state", "Selected state", NULL};
char *modes[]={"Normal view", "Alpha view", NULL};

CONST_STRPTR zoominkey="z", zoomoutkey="x", freehandkey="f", linekey="h", pipettekey="g",
undokey="u", redokey="r", palettekey="p", brushsizekey="b", statekey="s", modekey="a";

UWORD areapt[]={0xF0F0, 0xF0F0, 0xF0F0, 0xF0F0, 0x0F0F, 0x0F0F, 0x0F0F, 0x0F0F};

void ScaleIconPart(struct IconEditor *ie, uint32 x1, uint32 y1, uint32 width, uint32 height, BOOL temp)
{
	struct BitScaleArgs bsa;
	struct IBox *box;	
	struct BitMap *tempbm;
	struct RastPort rp;
	uint32 x, y, color;
	
	IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
	if (x1 + width > min(ie->proj->width, (box->Width / ie->scale) + ie->xoffset))
		width = min(ie->proj->width, (box->Width / ie->scale) + ie->xoffset) - x1;
	if (y1 + height > min(ie->proj->height, (box->Height / ie->scale) + ie->yoffset))
		height = min(ie->proj->height, (box->Height / ie->scale) + ie->yoffset) - y1;

	//IGraphics->InitRastPort(&rp);
	//rp.BitMap = ie->gui->scaledbm;
	//IGraphics->SetAPen(&rp, 0);
	//IGraphics->RectFill(&rp, box->Left + ((x1 - ie->xoffset) * ie->scale), box->Top + ((y1 - ie->yoffset) * ie->scale), box->Left + ((x1 - ie->xoffset) * ie->scale) + (width * ie->scale) - 1, box->Top + ((y1 - ie->yoffset) * ie->scale) + (height * ie->scale) - 1);
	if (temp) {
		if (ie->alphamode) {
			for (y = y1; y < (y1 + height); y++)
				for (x = x1; x < (x1 + width); x++) {
					color = IP96->p96ReadPixel(&ie->rp, x, y);
					ie->proj->alphamask[ie->state][(y * 256) + x] = color >> 24;
				}
		}
		tempbm = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, friendbm);
		IGraphics->BltBitMapTags(
			BLITA_SrcX, x1,
			BLITA_SrcY, y1,
			BLITA_DestX, x1,
			BLITA_DestY, y1,
			BLITA_Width, width,
			BLITA_Height, height,
			BLITA_Source, (ie->alphamode==0)?((ULONG)ie->proj->bm[ie->state]):((ULONG)ie->proj->alphamask[ie->state]),
			BLITA_Dest, tempbm,
			BLITA_SrcType, (ie->alphamode==0)?(BLITT_BITMAP):(BLITT_CHUNKY),
			BLITA_DestType, BLITT_BITMAP,
			BLITA_UseSrcAlpha, (ie->alphamode==0)?(TRUE):(FALSE),
			BLITA_SrcBytesPerRow, (ie->alphamode==0)?(0):(256),
			BLITA_CLUT, (ie->alphamode==0)?(NULL):(colortable),
		TAG_DONE);		
		bsa.bsa_SrcX 		= x1;
		bsa.bsa_SrcY 		= y1;
		bsa.bsa_SrcWidth 	= width;
		bsa.bsa_SrcHeight 	= height;
		bsa.bsa_DestX 		= (x1 - ie->xoffset) * ie->scale;
		bsa.bsa_DestY 		= (y1 - ie->yoffset) * ie->scale;
		bsa.bsa_XSrcFactor 	= 1;
		bsa.bsa_XDestFactor = ie->scale;
		bsa.bsa_YSrcFactor 	= 1;
		bsa.bsa_YDestFactor = ie->scale;
		bsa.bsa_SrcBitMap 	= tempbm;
		bsa.bsa_DestBitMap	= ie->gui->scaledbm;
		bsa.bsa_Flags 		= 0;
		IGraphics->BitMapScale(&bsa);
		IGraphics->FreeBitMap(tempbm);
	}
	if (!temp) {
		IGraphics->InitRastPort(&rp);
		rp.BitMap = ie->gui->scaledbm;
		if (ie->scale == 8) {
			IGraphics->SetAPen(&rp, 0);
			for (y = ie->scale - 1; y < height * ie->scale; y += ie->scale) {
				IGraphics->Move(&rp, (x1 - ie->xoffset) * ie->scale, ((y1 - ie->yoffset) * ie->scale) + y);
				IGraphics->Draw(&rp, ((x1 - ie->xoffset + width) * ie->scale) - 1, ((y1 - ie->yoffset) * ie->scale) + y);
			}
			for (x = ie->scale - 1; x < width * ie->scale; x += ie->scale) {
				IGraphics->Move(&rp, ((x1 - ie->xoffset) * ie->scale) + x, (y1 - ie->yoffset) * ie->scale);
				IGraphics->Draw(&rp, ((x1 - ie->xoffset) * ie->scale) + x, (((y1 - ie->yoffset) + height) * ie->scale) - 1);
			}
		}
		IGraphics->BltBitMapTags(
			BLITA_SrcX,	(x1 - ie->xoffset) * ie->scale,
			BLITA_SrcY,	(y1 - ie->yoffset) * ie->scale,
			BLITA_DestX,	box->Left + ((x1 - ie->xoffset) * ie->scale),
			BLITA_DestY,	box->Top + ((y1 - ie->yoffset) * ie->scale),
			BLITA_Width,	width * ie->scale,
			BLITA_Height,	height * ie->scale,
			BLITA_Source,	ie->gui->scaledbm,
			BLITA_Dest,		ie->gui->win->RPort,
			BLITA_SrcType,	BLITT_BITMAP,
			BLITA_DestType,	BLITT_RASTPORT,
		TAG_DONE);
	}
	//IGraphics->BltBitMapRastPort(ie->gui->scaledbm, (x1 - ie->xoffset) * ie->scale, (y1 - ie->yoffset) * ie->scale, ie->gui->win->RPort, box->Left + ((x1 - ie->xoffset)  * ie->scale), box->Top + ((y1 - ie->yoffset) * ie->scale), width * ie->scale, height * ie->scale, 0xC0);
}

ULONG renderfunc(struct Hook *hook, APTR space, struct gpRender *gpr) 
{
	struct IBox *box;
	struct IconEditor *ie;
	struct Project *proj;
	struct BitMap *tempbm;
	struct RastPort rp;
	struct BitScaleArgs bsa;
	uint32 width, height;
	uint32 x, y, color;

	IIntuition->GetAttr(SPACE_AreaBox, (Object *)space, (uint32 *)&box);

	if ((ie = (struct IconEditor *)hook->h_Data) != NULL) {
		if (ie->proj == NULL)
			return 0;
		if (ie->gui->scaledbm != NULL) {
			IGraphics->FreeBitMap(ie->gui->scaledbm);
			IGraphics->FreeBitMap(ie->gui->tempscaledbm);
			ie->gui->scaledbm = NULL;
		}
		ie->gui->scaledbm = IGraphics->AllocBitMap(box->Width, box->Height, 32, BMF_CLEAR, friendbm);
		ie->gui->tempscaledbm = IGraphics->AllocBitMap(box->Width, box->Height, 32, BMF_CLEAR, friendbm);
		IIntuition->GetAttr(SCROLLER_Top, (Object *)ie->gui->gad[GAD_VSCROLL], &ie->yoffset);
		IIntuition->GetAttr(SCROLLER_Top, (Object *)ie->gui->gad[GAD_HSCROLL], &ie->xoffset);
		proj = ie->proj;
		width = min(proj->width - ie->xoffset, box->Width / ie->scale);
		height = min(proj->height - ie->yoffset, box->Height / ie->scale);
		tempbm = IGraphics->AllocBitMap(width, height, 32, BMF_CLEAR, proj->bm[0]);
		if (ie->alphamode) {
			for (y = ie->yoffset; y < (ie->yoffset + height); y++)
				for (x = ie->xoffset; x < (ie->xoffset + width); x++) {
					color = IP96->p96ReadPixel(&ie->rp, x, y);
					proj->alphamask[ie->state][(y * 256) + x] = color >> 24;
				}
		}
		IGraphics->BltBitMapTags(
			BLITA_SrcX,	ie->xoffset,
			BLITA_SrcY,	ie->yoffset,
			BLITA_DestX,	0,
			BLITA_DestY,	0,
			BLITA_Width,	width,
			BLITA_Height,	height,
			BLITA_Source,	(ie->alphamode==0)?((ULONG)proj->bm[ie->state]):((ULONG)proj->alphamask[ie->state]),
			BLITA_Dest,		tempbm,
			BLITA_SrcType,	(ie->alphamode==0)?(BLITT_BITMAP):(BLITT_CHUNKY),
			BLITA_DestType,	BLITT_BITMAP,
			BLITA_UseSrcAlpha,	(ie->alphamode==0)?(TRUE):(FALSE),
			BLITA_SrcBytesPerRow, (ie->alphamode==0)?(0):(256),
			BLITA_CLUT, (ie->alphamode==0)?(NULL):(colortable),
		TAG_DONE);
		IGraphics->InitRastPort(&rp);
		rp.BitMap = ie->gui->scaledbm;
		IGraphics->SetAPen(&rp, 1);
		IGraphics->SetBPen(&rp, 3);
		IGraphics->SetDrMd(&rp, JAM2);
		SetAfPt(&rp, areapt, 3);
		IGraphics->RectFill(&rp, 0, 0, box->Width - 1, box->Height - 1);
		bsa.bsa_SrcX = 0;
		bsa.bsa_SrcY = 0;
		bsa.bsa_SrcWidth = width;
		bsa.bsa_SrcHeight = height;
		bsa.bsa_DestX = 0;
		bsa.bsa_DestY = 0;
		bsa.bsa_XSrcFactor = 1;
		bsa.bsa_XDestFactor = ie->scale;
		bsa.bsa_YSrcFactor = 1;
		bsa.bsa_YDestFactor = ie->scale;
		bsa.bsa_SrcBitMap = tempbm;
		bsa.bsa_DestBitMap = ie->gui->scaledbm;
		bsa.bsa_Flags = 0;
		IGraphics->BitMapScale(&bsa);
		if (ie->scale == 8) {
			IGraphics->SetAPen(&rp, (ie->alphamode==0)?(0):(0));
			for (y = ie->scale - 1; y < height * ie->scale; y += ie->scale) {
				IGraphics->Move(&rp, 0, y);
				IGraphics->Draw(&rp, (width * ie->scale) - 1, y);
			}
			for (x = ie->scale - 1; x < width * ie->scale; x += ie->scale) {
				IGraphics->Move(&rp, x, 0);
				IGraphics->Draw(&rp, x, (height * ie->scale) - 1);
			}
		}
		IGraphics->BltBitMapRastPort(ie->gui->scaledbm, 0, 0, gpr->gpr_RPort, box->Left, box->Top, box->Width, box->Height, 0xC0);
		IGraphics->FreeBitMap(tempbm);				
	}
	return 0;
}

ULONG previewfunc(struct Hook *hook, APTR space, struct gpRender *gpr)
{
	struct IBox *box;
	struct IconEditor *ie;
	struct Project *proj;
	uint32 left, top;
	struct BitMap *tempbm;
	
	IIntuition->GetAttr(SPACE_AreaBox, (Object *)space, (uint32 *)&box);
	if ((ie = (struct IconEditor *)hook->h_Data) != NULL) {
		if ((proj = ie->proj) == NULL)
			return 0;	
		left = ((box->Width - proj->width) / 2);
		top = ((box->Height - proj->height) / 2);
		tempbm = IGraphics->AllocBitMap(box->Width, box->Height, 32, BMF_CLEAR, friendbm);
		IGraphics->BltBitMapTags(
			BLITA_SrcX,		0,
			BLITA_SrcY,		0,
			BLITA_DestX,	left,
			BLITA_DestY,	top,
			BLITA_Width,	proj->width,
			BLITA_Height,	proj->height,
			BLITA_Source,	proj->bm[ie->state],
			BLITA_Dest,		tempbm,
			BLITA_SrcType,	BLITT_BITMAP,
			BLITA_DestType,	BLITT_BITMAP,
			BLITA_UseSrcAlpha,	TRUE,
		TAG_DONE);		
		IGraphics->BltBitMapRastPort(tempbm, 0, 0, gpr->gpr_RPort, box->Left, box->Top, box->Width, box->Height, 0xC0);
		IGraphics->FreeBitMap(tempbm);
	}
}

ULONG idcmpfunc(struct Hook *hook, APTR window, struct IntuiMessage *msg)
{
	struct IconEditor *ie;
	struct TagItem *tags, *tag;
	struct IBox *box;
	int16 x, y;
	struct ColorWheelRGB rgb;
	struct ColorWheelHSB hsb;
	uint32 brightness;
	struct gpRender gpr;
	int32 mx, my;
	uint32 posx, posy;
	struct Project *proj;
	struct MyMessage *mymsg;
	uint32 triplet[3], color;
		
	if ((ie = (struct IconEditor *)hook->h_Data) != NULL) {		
		switch (msg->Class)
		{
			case IDCMP_NEWSIZE:	
				IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);				
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->xoffset, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->yoffset, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);

				break;
			case IDCMP_IDCMPUPDATE:
				tags = (struct TagItem *)msg->IAddress;			
				if ((tag = IUtility->FindTagItem(GA_ID, tags)) != NULL) {				
					if (tag->ti_Data == GAD_COLORWHEEL || tag->ti_Data == GAD_GRADIENT) {					
						IIntuition->GetAttr(WHEEL_HSB, (Object *)ie->gui->gad[GAD_COLORWHEEL], (uint32 *)&hsb);			
						IColorWheel->ConvertHSBToRGB(&hsb, &rgb);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_RED], ie->gui->win, NULL, SLIDER_Level, rgb.cw_Red >> 24, TAG_DONE);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_GREEN], ie->gui->win, NULL, SLIDER_Level, rgb.cw_Green >> 24, TAG_DONE);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_BLUE], ie->gui->win, NULL, SLIDER_Level, rgb.cw_Blue >> 24, TAG_DONE);												
					}			
					else if (tag->ti_Data == GAD_VSCROLL) {
						if ((tag = IUtility->FindTagItem(SCROLLER_Top, tags)) != NULL) {
							ie->yoffset = tag->ti_Data;
							gpr.gpr_RPort = ie->gui->win->RPort;
							renderfunc(&renderhook, ie->gui->gad[GAD_SPACE], &gpr);							
						}
					}					
					else if (tag->ti_Data == GAD_HSCROLL) {
						if ((tag = IUtility->FindTagItem(SCROLLER_Top, tags)) != NULL) {
							ie->xoffset = tag->ti_Data;
							gpr.gpr_RPort = ie->gui->win->RPort;
							renderfunc(&renderhook, ie->gui->gad[GAD_SPACE], &gpr);								
						}
					}
					else if (tag->ti_Data == GAD_SPACE) {						
						if ((tag = IUtility->FindTagItem(SPACE_MouseX, tags)) != NULL) {
							ie->mx = tag->ti_Data - 2;
							if ((tag = IUtility->FindTagItem(SPACE_MouseY, tags)) != NULL) {
								ie->my = tag->ti_Data - 2;
								IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
								proj = ie->proj;
								if (proj == NULL)
									return 0;	
								x = (ie->mx / ie->scale);
								y = (ie->my / ie->scale);								
								if ((tag = IUtility->FindTagItem(GA_Selected, tags)) != NULL) {
									mymsg = IExec->AllocMem(sizeof(struct MyMessage), MEMF_PRIVATE|MEMF_CLEAR);
									mymsg->mx = x;
									mymsg->my = y;
									mymsg->selected = (BOOL)tag->ti_Data;
									mymsg->box = box;
									mymsg->checkpoint = FALSE;
									IExec->PutMsg(ie->port, (struct Message *)mymsg);
									//PaintFunc(ie, x, y, (BOOL)tag->ti_Data, box);								
								}								
							}
						}
					}												
				}
				break;
			case IDCMP_MOUSEMOVE:
				mx = msg->MouseX;
				my = msg->MouseY;
				IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
				if (mx >= box->Left && mx < (box->Left + box->Width) && my >= box->Top && my <= (box->Top + box->Height)) {
					posx = ((mx - box->Left) / ie->scale) + ie->xoffset;
					posy = ((my - box->Top) / ie->scale) + ie->yoffset;
				}
				else {
					posx = posy = 0;
				}				
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_COORDX], ie->gui->win, NULL, STRINGA_LongVal, posx, TAG_DONE);
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_COORDY], ie->gui->win, NULL, STRINGA_LongVal, posy, TAG_DONE);			
				break;
		}
	}
	return 0;
}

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
	struct IconEditor *ie;
	struct Message *mymsg;
	
	if ((ie = (struct IconEditor *)hook->h_Data) == NULL)
		return 0;
	if ((tag = IUtility->FindTagItem(GA_ID, tags)) != NULL) {
		if ((leveltag = IUtility->FindTagItem(SLIDER_Level, tags)) != NULL) {
			IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->activepen, 1, triplet);
			if (tag->ti_Data == GAD_RED)
			{
				ie->red = ((leveltag->ti_Data & 0xF0) << 24) | ((leveltag->ti_Data & 0xF) * 0x01111111);
				ie->green = triplet[1];
				ie->blue = triplet[2];
				IGraphics->SetRGB32(&ie->pubs->ViewPort, ie->activepen, ie->red, ie->green, ie->blue);
				if ((tag = IUtility->FindTagItem(GA_UserInput, tags)) != NULL) {
					if (tag->ti_Data) {	
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_COLORWHEEL], ie->gui->win, NULL, WHEEL_Red, ie->red, WHEEL_Green, ie->green, WHEEL_Blue, ie->blue, TAG_DONE);
					}
				}
				IIntuition->RefreshGList(ie->gui->gad[GAD_PALETTE], ie->gui->win, NULL, 1);
			}
			else if (tag->ti_Data == GAD_GREEN)
			{
				ie->red = triplet[0];
				ie->green = ((leveltag->ti_Data & 0xF0) << 24) | ((leveltag->ti_Data & 0xF) * 0x01111111);
				ie->blue = triplet[2];
				IGraphics->SetRGB32(&ie->pubs->ViewPort, ie->activepen, ie->red, ie->green, ie->blue);
				if ((tag = IUtility->FindTagItem(GA_UserInput, tags)) != NULL) {
					if (tag->ti_Data) {	
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_COLORWHEEL], ie->gui->win, NULL, WHEEL_Red, ie->red, WHEEL_Green, ie->green, WHEEL_Blue, ie->blue, TAG_DONE);
					}
				}
				IIntuition->RefreshGList(ie->gui->gad[GAD_PALETTE], ie->gui->win, NULL, 1);
			}
			else if (tag->ti_Data == GAD_BLUE)
			{			
				ie->red = triplet[0];
				ie->green = triplet[1];
				ie->blue = ((leveltag->ti_Data & 0xF0) << 24) | ((leveltag->ti_Data & 0xF) * 0x01111111);
				IGraphics->SetRGB32(&ie->pubs->ViewPort, ie->activepen, ie->red, ie->green, ie->blue);
				if ((tag = IUtility->FindTagItem(GA_UserInput, tags)) != NULL) {
					if (tag->ti_Data) {	
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_COLORWHEEL], ie->gui->win, NULL, WHEEL_Red, ie->red, WHEEL_Green, ie->green, WHEEL_Blue, ie->blue, TAG_DONE);
					}
				}
				IIntuition->RefreshGList(ie->gui->gad[GAD_PALETTE], ie->gui->win, NULL, 1);				
			}
		}
	}
	return 0;
};

/* Opens GUI for that IconEditor. IconEditor struct must be initialised */

int OpenGUI(struct IconEditor *ie)
{
	struct GUI *gui;
	int error=0;
	ULONG triplet[3];
	struct IBox *box;
	struct ColorWheelRGB rgb;
	struct ColorWheelHSB hsb;

	if ((gui = ie->gui = IExec->AllocMem(sizeof(struct GUI), MEMF_PRIVATE|MEMF_CLEAR)) != NULL) {
		gui->win = NULL;
		
		/* Set current color data */
		IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->pens[0], 1, triplet);
		rgb.cw_Red = triplet[0];
		rgb.cw_Green = triplet[1];
		rgb.cw_Blue = triplet[2];
		IColorWheel->ConvertRGBToHSB(&rgb, &hsb);		
		
		ie->red 	= triplet[0] >> 24;
		ie->green 	= triplet[1] >> 24;
		ie->blue 	= triplet[2] >> 24;
		
		/* Init Hook structures */
		renderhook.h_Data 		= ie;
		idcmphook.h_Data		= ie;
		sliderdisphook.h_Data 	= ie;
		previewhook.h_Data		= ie;
		
		gui->appport = IExec->CreateMsgPort();
		
		/* Create window.class object */
		if ((gui->win_obj = WindowObject,
			WINDOW_Position,		WPOS_CENTERSCREEN,
			WA_Width,				800,
			WA_Height,				480,
			WA_DragBar,				TRUE,
			WA_CloseGadget,			TRUE,
			WA_DepthGadget,			TRUE,
			WA_SizeGadget,			TRUE,
			WA_ReportMouse,			TRUE,
			WA_IDCMP,				IDCMP_CLOSEWINDOW | IDCMP_IDCMPUPDATE | IDCMP_MENUPICK | IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_NEWSIZE,
			WA_Title,				"Icon Editor",
			WA_Activate,			TRUE,
			WINDOW_NewMenu,			&mymenu,
			WINDOW_IDCMPHook,		&idcmphook,
			WINDOW_IDCMPHookBits,	IDCMP_NEWSIZE | IDCMP_IDCMPUPDATE | IDCMP_MOUSEMOVE,
			WINDOW_AppPort, 		gui->appport,

			/* Main window layout */			
			WINDOW_Layout, gui->gad[ GAD_LAYOUT ] = (struct Gadget *)HGroupObject,
				StartMember, VGroupObject,
					LAYOUT_FixedHoriz, 		FALSE,
					LAYOUT_FixedVert, 		FALSE,
					LAYOUT_BevelStyle, 		BVS_GROUP,
					//LAYOUT_Label, 		"Toolbar",
					StartMember, HGroupObject,
						LAYOUT_FixedHoriz, 		FALSE,
						StartMember, ButtonObject,
							GA_ID, 					ID_ZOOM_IN,							
							GA_ActivateKey, 		zoominkey,
							GA_Image, gui->img[ IMG_ZOOMIN ] = (struct Image *)BitMapObject,
								BITMAP_Screen, 				ie->pubs,
								BITMAP_SourceFile, 			"TBImages:zoom_in",
								BITMAP_SelectSourceFile, 	"TBImages:zoom_in_s",
								BITMAP_Masking, 			TRUE,
							EndObject,
							GA_RelVerify, TRUE,
						EndMember,
						StartMember, ButtonObject,
							GA_ID, ID_ZOOM_OUT,							
							GA_ActivateKey, 		zoomoutkey,
							GA_Image, gui->img[ IMG_ZOOMOUT ] = (struct Image *)BitMapObject,
								BITMAP_Screen, 				ie->pubs,
								BITMAP_SourceFile, 			"TBImages:zoom_out",
								BITMAP_SelectSourceFile, 	"TBImages:zoom_out_s",
								BITMAP_Masking, 			TRUE,
							EndObject,
							GA_RelVerify, TRUE,
						EndMember,
					EndHGroup,
					StartMember, HGroupObject,
						LAYOUT_FixedHoriz, 		FALSE,
						StartMember, gui->gad[ ID_FREEHAND ] = (struct Gadget *)ButtonObject,
							GA_ID,				ID_FREEHAND,							
							GA_ActivateKey,  	freehandkey,
							GA_Image, gui->img[ IMG_FREEHAND ] = (struct Image *)BitMapObject,
								BITMAP_Screen, 				ie->pubs,
								BITMAP_SourceFile,  		"TBImages:freehandpoints",
								BITMAP_SelectSourceFile, 	"TBImages:freehandpoints_s",
								BITMAP_Masking, 			TRUE,
							EndObject,
							GA_RelVerify, 		TRUE,
							BUTTON_PushButton, 	TRUE,
							GA_Selected, 		TRUE,
						EndMember,
					EndHGroup,
					StartMember, HGroupObject,
						LAYOUT_FixedHoriz, 		FALSE,
						StartMember, gui->gad[ ID_PIPETTE ] = (struct Gadget *)ButtonObject,
							GA_ID, 				ID_PIPETTE,							
							GA_ActivateKey, 	pipettekey,
							GA_Image, gui->img[ IMG_PIPETTE ] = (struct Image *)BitMapObject,
								BITMAP_Screen, 				ie->pubs,
								BITMAP_SourceFile, 			"TBImages:pipette",
								BITMAP_SelectSourceFile, 	"TBImages:pipette_s",
								BITMAP_Masking, 			TRUE,
							EndObject,
							GA_RelVerify, 		TRUE,
							BUTTON_PushButton, 	TRUE,						
						EndMember,
					EndHGroup,				
					StartMember, HGroupObject,
						LAYOUT_FixedHoriz, FALSE,
						StartMember, gui->gad[ ID_LINE ] = (struct Gadget *)ButtonObject,
							GA_ID, 				ID_LINE,							
							GA_ActivateKey, 	linekey,
							GA_Image, gui->img[ IMG_LINE ] = (struct Image *)BitMapObject,
								BITMAP_Screen, 				ie->pubs,
								BITMAP_SourceFile, 			"TBImages:line",
								BITMAP_SelectSourceFile, 	"TBImages:line_s",
								BITMAP_Masking, 			TRUE,
							EndObject,
							GA_RelVerify, TRUE,
							BUTTON_PushButton, TRUE,
						EndMember,
					EndHGroup,
					StartMember, SliderObject,
						GA_ID, 				ID_BRUSHSIZE,
						GA_ActivateKey, 	brushsizekey,
						SLIDER_Orientation, SORIENT_HORIZ,					
						SLIDER_Max, 		3,
						SLIDER_Min, 		1,
						SLIDER_Level, 		2,
						SLIDER_LevelFormat, "%1ld",
						SLIDER_LevelHook, 	&levelhook,						
						GA_RelVerify, 		TRUE,
						SLIDER_Ticks, 		3,
					EndMember,
					Label("Brush"),
					StartMember, HGroupObject,
						LAYOUT_FixedHoriz, FALSE,
						StartMember, ButtonObject,
							GA_ID,				ID_UNDO,
							GA_ActivateKey, 	undokey,							
							GA_Image, gui->img[ IMG_UNDO ] = (struct Image *)BitMapObject,
								BITMAP_Screen, 				ie->pubs,
								BITMAP_SourceFile, 			"TBImages:undo",
								BITMAP_SelectSourceFile, 	"TBImages:undo_s",
								BITMAP_Masking, 			TRUE,
							EndObject,
							GA_RelVerify,		TRUE,
						EndMember,					
						StartMember, ButtonObject,
							GA_ID,				ID_REDO,							
							GA_ActivateKey, redokey,
							GA_Image, gui->img[ IMG_REDO ] = (struct Image *)BitMapObject,
								BITMAP_Screen, 				ie->pubs,
								BITMAP_SourceFile, 			"TBImages:redo",
								BITMAP_SelectSourceFile,	"TBImages:redo_s",
								BITMAP_Masking, 			TRUE,
							EndObject,
							GA_RelVerify,		TRUE,
						EndMember,
					EndHGroup,
					StartHGroup,
						LAYOUT_FixedHoriz, 		FALSE,
						StartMember, ButtonObject,
							GA_ID, ID_CLEAR,							
							GA_Image, gui->img[ IMG_CLEAR ] = (struct Image *)BitMapObject,
								BITMAP_Screen, 				ie->pubs,
								BITMAP_SourceFile, 			"TBImages:delete",
								BITMAP_SelectSourceFile, 	"TBImages:delete_s",
								BITMAP_Masking, 			TRUE,
							EndObject,
							GA_RelVerify,		TRUE,
						EndMember,
					EndHGroup,
					StartHGroup,
						LAYOUT_FixedHoriz, 		FALSE,
						StartMember, gui->gad[ GAD_COORDX ] = (struct Gadget *)StringObject,
							GA_ID,				GAD_COORDX,
							GA_ReadOnly, 		TRUE,
							STRINGA_LongVal, 	0,
						EndMember,
						StartMember, gui->gad[ GAD_COORDY ] = (struct Gadget *)StringObject,
							GA_ID,				GAD_COORDY,
							GA_ReadOnly,		TRUE,
							STRINGA_LongVal,	0,
						EndMember,
					EndHGroup,
					Label("Coords"),
					StartHGroup,
						LAYOUT_FixedHoriz,	FALSE,
						StartMember, gui->gad[ GAD_WIDTH ] = (struct Gadget *)IntegerObject,
							GA_ID,				GAD_WIDTH,							
							INTEGER_Number,	ie->proj->width,
							INTEGER_Minimum,		32,
							INTEGER_Maximum,		256,
							GA_RelVerify,		TRUE,
						EndMember,
						StartMember, gui->gad[ GAD_HEIGHT ] = (struct Gadget *)IntegerObject,
							GA_ID,				GAD_HEIGHT,							
							INTEGER_Number,	ie->proj->height,
							INTEGER_Minimum,		32,
							INTEGER_Maximum,		256,
							GA_RelVerify,		TRUE,
						EndMember,
					EndHGroup,
					Label("Size"),
					StartMember, gui->gad[ GAD_PREVIEW ] = (struct Gadget *)SpaceObject,
						GA_ID,				GAD_PREVIEW,
						SPACE_BevelStyle,			BVS_BOX,
						SPACE_RenderHook,			&previewhook,
						SPACE_Transparent,			TRUE,
						GA_ReadOnly,				TRUE,
					EndMember,
					CHILD_MinWidth, 256,
					CHILD_MaxWidth, 256,
					CHILD_MinHeight, 256,
					CHILD_MaxHeight, 256,
				EndVGroup,
				StartMember, VGroupObject,
					LAYOUT_BevelStyle, BVS_GROUP,
					//LAYOUT_Label, "Icon",
					StartMember, HGroupObject,								
						StartMember, gui->gad[ GAD_SPACE ] = (struct Gadget *)SpaceObject,
							GA_ID,					GAD_SPACE,
							SPACE_BevelStyle,		BVS_BOX,
							SPACE_RenderHook, 		&renderhook,
							SPACE_Transparent,		TRUE,
							GA_ReadOnly,			FALSE,
						EndMember,				
						StartMember, gui->gad[ GAD_VSCROLL ] = (struct Gadget *)ScrollerObject,
							GA_ID,					GAD_VSCROLL,
							SCROLLER_Orientation, 	SORIENT_VERT,
						EndMember,
					EndHGroup,
					StartMember, gui->gad[ GAD_HSCROLL ] = (struct Gadget *)ScrollerObject,
						GA_ID,					GAD_HSCROLL,
						SCROLLER_Orientation, 	SORIENT_HORIZ,
					EndMember,			
				EndVGroup,
				StartMember, VGroupObject,
					LAYOUT_FixedVert, 		FALSE,
					LAYOUT_FixedHoriz, 		FALSE,
					LAYOUT_BevelStyle, 		BVS_GROUP,
					//LAYOUT_Label, 		"Control",
					StartMember, (struct Gadget *)RadioButtonObject,
						GA_ID,				ID_STATES,
						GA_Text, 			states,
						GA_RelVerify, 		TRUE,
						GA_ActivateKey, 	statekey,
					EndMember,
					StartMember, (struct Gadget *)RadioButtonObject,
						GA_ID,				ID_MODES,
						GA_Text, 			modes,
						GA_RelVerify, 		TRUE,
						GA_ActivateKey, 	modekey,
					EndMember,
					StartMember, HGroupObject,
						LAYOUT_FixedHoriz, FALSE,
						StartMember, ButtonObject,
							GA_ID, 			ID_MOVEUP,							
							GA_Image, gui->img[IMG_MOVEUP] = (struct Image *)BitMapObject,
								BITMAP_Screen, 				ie->pubs,
								BITMAP_SourceFile, 			"TBImages:arrowup",
								BITMAP_SelectSourceFile, 	"TBImages:arrowup_s",
								BITMAP_Masking, 			TRUE,
							EndObject,
							GA_RelVerify, 	TRUE,
						EndMember,						
						StartMember, ButtonObject,
							GA_ID, 			ID_MOVELEFT,							
							GA_Image, gui->img[IMG_MOVELEFT] = (struct Image *)BitMapObject,
								BITMAP_Screen, 				ie->pubs,
								BITMAP_SourceFile, 			"TBImages:arrowleft",
								BITMAP_SelectSourceFile, 	"TBImages:arrowleft_s",
								BITMAP_Masking, 			TRUE,
							EndObject,
							GA_RelVerify, 	TRUE,
						EndMember,
						StartMember, ButtonObject,
							GA_ID,			ID_MOVERIGHT,							
							GA_Image, gui->img[IMG_MOVERIGHT] = (struct Image *)BitMapObject,
								BITMAP_Screen, 				ie->pubs,
								BITMAP_SourceFile, 			"TBImages:arrowright",
								BITMAP_SelectSourceFile, 	"TBImages:arrowright_s",
								BITMAP_Masking, 			TRUE,
							EndObject,
							GA_RelVerify,	TRUE,
						EndMember,					
						StartMember, ButtonObject,
							GA_ID, 			ID_MOVEDOWN,							
							GA_Image, gui->img[IMG_MOVEDOWN] = (struct Image *)BitMapObject,
								BITMAP_Screen, 				ie->pubs,
								BITMAP_SourceFile, 			"TBImages:arrowdown",
								BITMAP_SelectSourceFile, 	"TBImages:arrowdown_s",
								BITMAP_Masking, 			TRUE,
							EndObject,
							GA_RelVerify, 	TRUE,
						EndMember,
					EndHGroup,
					StartMember, gui->gad[ GAD_PALETTE ] = (struct Gadget *)PaletteObject,
						GA_ID,					GAD_PALETTE,
						GA_ActivateKey, 		palettekey,
						PALETTE_ColorTable, 	ie->pens,
						PALETTE_NumColors, 		COLORS,
						GA_RelVerify, 			TRUE,
					EndMember,
					CHILD_MinWidth, 			128,
					CHILD_MaxWidth, 			256,
					CHILD_MinHeight, 			128,
					CHILD_MaxHeight, 			256,
					StartMember, gui->gad[ GAD_GRADIENT ] = (struct Gadget *)GradientObject,
						GA_ID,					GAD_GRADIENT,
						GRAD_KnobPixels,		20,
						//GRAD_CurVal,			hsb.cw_Brightness >> 16,
						//PGA_Freedom,			FREEVERT,
					EndMember,							
					StartMember, gui->gad[ GAD_COLORWHEEL ] = (struct Gadget *)ColorWheelObject,
						GA_ID,					GAD_COLORWHEEL,
						GA_RelVerify,			TRUE,
						WHEEL_Red,				triplet[0],
						WHEEL_Green,			triplet[1],
						WHEEL_Blue,				triplet[2],
						WHEEL_Screen,			ie->pubs,
						WHEEL_GradientSlider,	gui->gad[ GAD_GRADIENT ],
						WHEEL_KeepAspect,		TRUE,
					EndMember,										
					StartMember, gui->gad[ GAD_RED ] = (struct Gadget *)SliderObject,
						GA_ID, 					GAD_RED,
						GA_RelVerify,			TRUE,
						SLIDER_Level, 			triplet[0] >> 24,
						SLIDER_Orientation, 	SORIENT_HORIZ,
						SLIDER_Max, 			255,
						SLIDER_LevelFormat, 	"%3ld",
						SLIDER_LevelHook, 		&levelhook,
						SLIDER_DispHook, 		&sliderdisphook,
						SLIDER_Ticks, 			16,
						SLIDER_TickSize, 		2,
					EndMember,
					Label("Red"),
					CHILD_WeightedHeight, 	0,
					CHILD_MaxWidth, 		256,
					StartMember, gui->gad[ GAD_GREEN ] = (struct Gadget *)SliderObject,
						GA_ID, 					GAD_GREEN,
						GA_RelVerify,			TRUE,
						SLIDER_Level, 			triplet[1] >> 24,
						SLIDER_Orientation, 	SORIENT_HORIZ,
						SLIDER_Max, 			255,
						SLIDER_LevelFormat, 	"%3ld",
						SLIDER_LevelHook, 		&levelhook,
						SLIDER_DispHook, 		&sliderdisphook,
						SLIDER_Ticks, 			16,
						SLIDER_TickSize, 		2,
					EndMember,
					Label("Green"),
					CHILD_WeightedHeight, 	0,
					CHILD_MaxWidth, 		256,
					StartMember, gui->gad[ GAD_BLUE ] = (struct Gadget *)SliderObject,
						GA_ID, 					GAD_BLUE,
						GA_RelVerify,			TRUE,
						SLIDER_Level, 			triplet[2] >> 24,
						SLIDER_Orientation, 	SORIENT_HORIZ,
						SLIDER_Max, 			255,
						SLIDER_LevelFormat, 	"%3ld",
						SLIDER_LevelHook, 		&levelhook,
						SLIDER_DispHook, 		&sliderdisphook,
						SLIDER_Ticks, 			16,
						SLIDER_TickSize, 		2,
					EndMember,
					Label("Blue"),
					CHILD_WeightedHeight, 	0,
					CHILD_MaxWidth, 		256,
					StartMember, gui->gad[ GAD_ALPHA ] = (struct Gadget *)SliderObject,
						GA_ID, 					GAD_ALPHA,
						SLIDER_Level, 			255,
						SLIDER_Orientation, 	SORIENT_HORIZ,
						SLIDER_Max, 			255,
						SLIDER_LevelFormat, 	"%3ld",
						SLIDER_LevelHook, 		&levelhook,
						GA_RelVerify, 			TRUE,
						SLIDER_Ticks, 			16,
						SLIDER_TickSize, 		2,
					EndMember,
					Label("Alpha"),				
				EndVGroup,
			EndHGroup,
		EndObject) != NULL)
		{				
			/* Open ReAction window */
			if ((gui->win = RA_OpenWindow(gui->win_obj)) != NULL)
			{
			
				/* Allocate scaled bitmap */
				IIntuition->GetAttr(SPACE_AreaBox, (Object *)gui->gad[GAD_SPACE], (uint32 *)&box);			
				
				/* Set gadget attributes */
				IIntuition->SetGadgetAttrs(gui->gad[GAD_HSCROLL], gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
				IIntuition->SetGadgetAttrs(gui->gad[GAD_VSCROLL], gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
				IIntuition->SetGadgetAttrs(gui->gad[GAD_SPACE], gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
				IIntuition->SetGadgetAttrs(gui->gad[GAD_COLORWHEEL], gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
				IIntuition->SetGadgetAttrs(gui->gad[GAD_GRADIENT], gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);				
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->xoffset, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->yoffset, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);
				
				/* Add this window to AppWindow list */
				gui->appwin = IWorkbench->AddAppWindow(0, 0, gui->win, gui->appport);
				return 0;
			}
			else
				error = CANT_OPEN_WINDOW;
			IIntuition->DisposeObject(gui->win_obj);
		}
		else
			error = CANT_OPEN_WINDOW;
		IExec->FreeMem(gui, sizeof(struct GUI));
	}	
	else
		error = NOT_ENOUGH_MEM;
	return error;
}

int CloseGUI(struct GUI *gui)
{
	int error=0;
	int i;	
	struct Message *appmsg;
	
	while ((appmsg = IExec->GetMsg(gui->appport)) != NULL)
		IExec->ReplyMsg(appmsg);
	IWorkbench->RemoveAppWindow(gui->appwin);	
	IIntuition->DisposeObject(gui->win_obj);
	IExec->DeleteMsgPort(gui->appport);
	IGraphics->FreeBitMap(gui->scaledbm);	
	for (i = 0; i < MAX_IMGS; i++)
		if (gui->img[i] != NULL)
			IIntuition->DisposeObject((Object *)gui->img[i]);
	IExec->FreeMem(gui, sizeof(struct GUI));
		
	return error;
}
