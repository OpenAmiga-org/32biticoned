
#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <intuition/intuition.h>
#include <intuition/classes.h>
#include <intuition/icclass.h>
#include <classes/window.h>
#include <workbench/workbench.h>
#include <graphics/blitattr.h>
#include <libraries/gadtools.h>
#include <graphics/scale.h>
#include <reaction/reaction_macros.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/window.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/Picasso96API.h>
#include "window.h"
#include "project_protos.h"

#define min(a,b) ((a)<=(b)?(a):(b))
#define max(a,b) ((a)>=(b)?(a):(b))

char *RequestFile(struct Window *parentwin, BOOL savemode, char *drawer);
void PaintFunc(struct IconEditor *ie, int16 mx, int16 my, BOOL selected, struct IBox *box);

ULONG renderfunc(struct Hook *hook, APTR space, struct gpRender *gpr);
ULONG idcmpfunc(struct Hook *hook, APTR window, struct IntuiMessage *msg);
ULONG levelfunc(struct Hook *hook, APTR slider, struct TagItem *tags);
ULONG sliderdispfunc(struct Hook *hook, APTR slider, struct TagItem *tags);

ULONG colortable[256];
char drawer[1024];
struct BitMap *friendbm;

struct NewMenu mymenu[]=
{
	{NM_TITLE, "Project", 0, 0, 0, 0},
	{NM_ITEM, "New Icon", 0, 0, 0, 0},
	{NM_ITEM, NM_BARLABEL, 0, 0, 0, 0},
	{NM_ITEM, "Load Icon...", 0, 0, 0, 0},
	{NM_ITEM, NM_BARLABEL, 0, 0, 0, 0},
	{NM_ITEM, "Save Icon", 0, 0, 0, 0},
	{NM_ITEM, "Save Icon As...", 0, 0, 0, 0},
	{NM_ITEM, NM_BARLABEL, 0, 0, 0, 0},
	{NM_ITEM, "Quit", 0, 0, 0, 0},
	{NM_TITLE, "Icon type", 0, 0, 0, 0},
	{NM_ITEM, "Disk", 0, CHECKIT, 30, 0},		// 1
	{NM_ITEM, "Drawer", 0, CHECKIT | CHECKED, 29, 0},	// 2
	{NM_ITEM, "Tool", 0, CHECKIT, 27, 0},		// 4
	{NM_ITEM, "Project", 0, CHECKIT, 23, 0},	// 8
	{NM_ITEM, "Garbage", 0, CHECKIT, 15, 0},	// 16
	{NM_END}
};

char *states[]={"Normal state", "Selected state", NULL};
char *modes[]={"Normal view", "Alpha view", NULL};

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
			IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->activepen, 1, triplet);					if (tag->ti_Data == GAD_RED)
			{
				ie->red = leveltag->ti_Data;
				ie->green = triplet[1] >> 24;
				ie->blue = triplet[2] >> 24;
				IGraphics->SetRGB32(&ie->pubs->ViewPort, ie->activepen, ie->red << 24, ie->green << 24, ie->blue << 24);
				mymsg = IExec->AllocMem(sizeof(struct Message), 0);
				IExec->PutMsg(ie->port, mymsg);
			}
			else if (tag->ti_Data == GAD_GREEN)
			{
				ie->red = triplet[0] >> 24;
				ie->green = leveltag->ti_Data;
				ie->blue = triplet[2] >> 24;
				IGraphics->SetRGB32(&ie->pubs->ViewPort, ie->activepen, ie->red << 24, ie->green << 24, ie->blue << 24);
				mymsg = IExec->AllocMem(sizeof(struct Message), 0);
				IExec->PutMsg(ie->port, mymsg);
			}
			else if (tag->ti_Data == GAD_BLUE)
			{
				ie->red = triplet[0] >> 24;
				ie->green = triplet[1] >> 24;
				ie->blue = leveltag->ti_Data;
				IGraphics->SetRGB32(&ie->pubs->ViewPort, ie->activepen, ie->red << 24, ie->green << 24, ie->blue << 24);
				mymsg = IExec->AllocMem(sizeof(struct Message), 0);
				IExec->PutMsg(ie->port, mymsg);
			}
		}
	}
	return 0;
};

int types[]={WBDISK, WBDRAWER, WBTOOL, WBPROJECT, WBGARBAGE};

/* renderhook - rysuje ikonkê do edycji */

struct Hook renderhook=
{{NULL,NULL},(ULONG(*)())&renderfunc, NULL, NULL},
idcmphook=
{{NULL,NULL},(ULONG(*)())&idcmpfunc, NULL, NULL},
levelhook=
{{NULL,NULL},(ULONG(*)())&levelfunc, NULL, NULL},
sliderdisphook=
{{NULL,NULL},(ULONG(*)())&sliderdispfunc, NULL, NULL};

ULONG idcmpfunc(struct Hook *hook, APTR window, struct IntuiMessage *msg)
{
	struct IconEditor *ie;
	struct TagItem *tags, *tag;
	struct Message *mymsg;
	struct IBox *box;
	struct Project *proj;
	int16 x, y;
	
	if ((ie = (struct IconEditor *)hook->h_Data) != NULL) {
		switch (msg->Class)
		{
			case IDCMP_IDCMPUPDATE:
				tags = (struct TagItem *)msg->IAddress;			
				if ((tag = IUtility->FindTagItem(GA_ID, tags)) != NULL) {
					if (tag->ti_Data == GAD_VSCROLL) {
						if ((tag = IUtility->FindTagItem(SCROLLER_Top, tags)) != NULL) {
							ie->yoffset = tag->ti_Data;
							mymsg = IExec->AllocMem(sizeof(struct Message), 0);
							IExec->PutMsg(ie->port, mymsg);
						}
					}					
					else if (tag->ti_Data == GAD_HSCROLL) {
						if ((tag = IUtility->FindTagItem(SCROLLER_Top, tags)) != NULL) {
							ie->xoffset = tag->ti_Data;
							mymsg = IExec->AllocMem(sizeof(struct Message), 0);
							IExec->PutMsg(ie->port, mymsg);
						}
					}
					else if (tag->ti_Data == GAD_SPACE) {
						if ((tag = IUtility->FindTagItem(SPACE_MouseX, tags)) != NULL) {
							ie->mx = tag->ti_Data;
							if ((tag = IUtility->FindTagItem(SPACE_MouseY, tags)) != NULL) {
								ie->my = tag->ti_Data;
								IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
								proj = ie->proj;
								if (proj == NULL)
									return 0;
								x = (ie->mx / ie->scale) + ie->xoffset;
								y = (ie->my / ie->scale) + ie->yoffset;	
								if ((tag = IUtility->FindTagItem(GA_Selected, tags)) != NULL) {
									PaintFunc(ie, x, y, (BOOL)tag->ti_Data, box);
								}
							}
						}
					}												
				}
				break;			
		}
	}
	return 0;
}

void PaintFunc(struct IconEditor *ie, int16 mx, int16 my, BOOL selected, struct IBox *box)
{
	int16 x, y;
	struct Project *proj=ie->proj;
	ULONG triplet[3];
	ULONG color;
	struct Message *mymsg;

	if (selected) {
		if (ie->mx >= ie->brush.leftedge * ie->scale && 
		ie->mx < min(box->Width, (proj->width + ie->xoffset - ie->brush.rightedge) * ie->scale) && 
		ie->my >= ie->brush.topedge * ie->scale && 
		ie->my < min(box->Height, (proj->height + ie->yoffset - ie->brush.bottomedge) * ie->scale)) {
			if (ie->mode == ID_LINE)	{
				if (ie->alphamode == 0) {
					if (!ie->started) {
						IGraphics->BltBitMap(ie->rp.BitMap, 0, 0, ie->tempbm, 0, 0, 256, 256, 0xC0, 0xFF, NULL);
						ie->startx = ie->endx = mx;
						ie->starty = ie->endy = my;
						ie->started = TRUE;
					}
					else
						IGraphics->BltBitMapRastPort(ie->tempbm, 0, 0, &ie->rp, 0, 0, 256, 256, 0xC0);
					IGraphics->Move(&ie->rp, ie->startx, ie->starty);
					IGraphics->SetAPen(&ie->rp, ie->activepen);
					IGraphics->Draw(&ie->rp, mx, my);
					ie->endx = mx;
					ie->endy = my;
				}
			} 
			else if (ie->mode == ID_FREEHAND)	{
				if (ie->alphamode == 0) {
					IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->activepen, 1, triplet);
					ie->red = triplet[0] >> 24;
					ie->green = triplet[1] >> 24;
					ie->blue = triplet[2] >> 24;
					IGraphics->SetAPen(&ie->rp, ie->activepen);
					color = (ie->alpha << 24) | (ie->red << 16) | (ie->green << 8) | (ie->blue);
					for (y = ie->brush.centery - (ie->brush.brushsize / 2); y <= ie->brush.centery + (ie->brush.brushsize / 2); y++) {
						for (x = ie->brush.centerx - (ie->brush.brushsize / 2); x <= ie->brush.centerx + (ie->brush.brushsize / 2); x++) {												
							if (ie->brush.brushdata[y][x]) {
								IP96->p96WritePixel(&ie->rp, mx + x - ie->brush.centerx, my + y - ie->brush.centery, color);																							
								if (ie->state == 0)
									proj->alphamask1[(256 * (my + y - ie->brush.centery)) + mx + x - ie->brush.centerx] = ie->alpha;
								else
									proj->alphamask2[(256 * (my + y - ie->brush.centery)) + mx + x - ie->brush.centerx] = ie->alpha;
							}
						}
					}
				}
				else {
					for (y = ie->brush.centery - (ie->brush.brushsize / 2); y <= ie->brush.centery + (ie->brush.brushsize / 2); y++) {
						for (x = ie->brush.centerx - (ie->brush.brushsize / 2); x <= ie->brush.centerx + (ie->brush.brushsize / 2); x++) {	
							if (ie->brush.brushdata[y][x]) {		
								color = IP96->p96ReadPixel(&ie->rp, mx + x - ie->brush.centerx, my + y - ie->brush.centery);
								if (ie->state == 0)
									proj->alphamask1[(256 * (my + y - ie->brush.centery)) + mx + x - ie->brush.centerx] = ie->alpha;
								else
									proj->alphamask2[(256 * (my + y - ie->brush.centery)) + mx + x - ie->brush.centerx] = ie->alpha;
								color &= 0x00FFFFFF;
								color |= ie->alpha << 24;
								IP96->p96WritePixel(&ie->rp, mx + x - ie->brush.centerx, my + y - ie->brush.centery, color);
							}
						}
					}	
				}
			}
			else if (ie->mode == ID_INCREASE_TRANSPARENCY) {										
				color = IP96->p96ReadPixel(&ie->rp, mx, my);
				if ((color & 0xFF000000) != 0) {
					color -= 0x01000000;
					IP96->p96WritePixel(&ie->rp, mx, my, color);
					if (ie->state == 0)
						proj->alphamask1[(256 * my) + mx]--;
					else
						proj->alphamask2[(256 * my) + mx]--;
				}
			}
			else if (ie->mode == ID_DECREASE_TRANSPARENCY) {										
				color = IP96->p96ReadPixel(&ie->rp, mx, my);
				if ((color & 0xFF000000) != 0xFF000000) {
					color += 0x01000000;
					IP96->p96WritePixel(&ie->rp, mx, my, color);
					if (ie->state == 0)
						proj->alphamask1[(256 * my) + mx]++;
					else
						proj->alphamask2[(256 * my) + mx]++;
				}
			}
			else if (ie->mode == ID_PIPPETE)
			{
				color = IP96->p96ReadPixel(&ie->rp, mx, my);
				ie->blue = color & 0xFF;
				ie->green = (color >> 8) & 0xFF;
				ie->red = (color >> 16) & 0xFF;
				IGraphics->SetRGB32(&ie->pubs->ViewPort, ie->activepen, ie->red << 24, ie->green << 24, ie->blue << 24);
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_RED], ie->gui->win, NULL, SLIDER_Level, ie->red, TAG_DONE);
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_GREEN], ie->gui->win, NULL, SLIDER_Level, ie->green, TAG_DONE);
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_BLUE], ie->gui->win, NULL, SLIDER_Level, ie->blue, TAG_DONE);
			}
			mymsg = IExec->AllocMem(sizeof(struct Message), 0);
			IExec->PutMsg(ie->port, mymsg);
		}									
	}
	else if (ie->started)	{
		ie->started = FALSE;
		if (ie->mode == ID_LINE) {												
			IGraphics->Move(&ie->rp, ie->startx, ie->starty);
			IGraphics->SetAPen(&ie->rp, ie->activepen);
			IGraphics->Draw(&ie->rp, ie->endx, ie->endy);
			mymsg = IExec->AllocMem(sizeof(struct Message), 0);
			IExec->PutMsg(ie->port, mymsg);
		}
	}
}

ULONG renderfunc(struct Hook *hook, APTR space, struct gpRender *gpr)
{
	struct IconEditor *ie;
	struct Project *proj;
	struct IBox *box;
	uint16 width, height;
	struct BitScaleArgs bsa;
	struct BitMap *bm, *tempbm;
	uint32 xoffset=0, yoffset=0;
	
	if ((ie = (struct IconEditor *)hook->h_Data) != NULL) {
		if ((proj = ie->proj) != NULL) {
			IIntuition->GetAttr(SPACE_AreaBox, (Object *)space, (uint32 *)&box);
			if (ie->gui->win != NULL) {
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->xoffset, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(proj->width, box->Width / ie->scale));
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->yoffset, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(proj->height, box->Height / ie->scale));
				IIntuition->GetAttr(SCROLLER_Top, (Object *)ie->gui->gad[GAD_HSCROLL], &xoffset);
				IIntuition->GetAttr(SCROLLER_Top, (Object *)ie->gui->gad[GAD_VSCROLL], &yoffset);
			}
			width = min(proj->width - xoffset, box->Width / ie->scale);
			height = min(proj->height - yoffset, box->Height / ie->scale);
			//IGraphics->BltBitMapRastPort(proj->bm1, 0, 0, gpr->gpr_RPort, box->Left, box->Top, width, height, 0xC0);
			tempbm = IGraphics->AllocBitMap(width, height, 32, BMF_CLEAR, proj->bm1);
			IGraphics->BltBitMapTags(
				BLITA_SrcX, xoffset, 
				BLITA_SrcY, yoffset, 
				BLITA_DestX, 0,
				BLITA_DestY, 0,
				BLITA_Width, width,
				BLITA_Height, height,
				BLITA_Source, ie->alphamode==0?proj->bm1:ie->state==0?(APTR)proj->alphamask1:(APTR)proj->alphamask2,
				BLITA_Dest, tempbm,
				BLITA_SrcType, ie->alphamode==0?BLITT_BITMAP:BLITT_CHUNKY,
				BLITA_SrcBytesPerRow, ie->alphamode==0?0:256,
				BLITA_DestType, BLITT_BITMAP,
				BLITA_UseSrcAlpha, ie->alphamode==0?TRUE:FALSE,
				BLITA_CLUT, ie->alphamode==0?NULL:colortable,
			TAG_DONE);
			bm = IGraphics->AllocBitMap(width * ie->scale, height * ie->scale, 32, BMF_CLEAR, proj->bm1);
			ie->xoffset = xoffset;
			ie->yoffset = yoffset;
			bsa.bsa_SrcX = 0; // ie->xoffset = xoffset;
			bsa.bsa_SrcY = 0; // ie->yoffset = yoffset;
			bsa.bsa_SrcWidth = width;
			bsa.bsa_SrcHeight = height;
			bsa.bsa_DestX = 0;
			bsa.bsa_DestY = 0;
			bsa.bsa_XSrcFactor = 1;
			bsa.bsa_XDestFactor = ie->scale;
			bsa.bsa_YSrcFactor = 1;
			bsa.bsa_YDestFactor = ie->scale;
			bsa.bsa_SrcBitMap = tempbm;
			bsa.bsa_DestBitMap = bm;
			bsa.bsa_Flags = 0;			
			IGraphics->BitMapScale(&bsa);
			IGraphics->BltBitMapRastPort(bm, 0, 0, gpr->gpr_RPort, box->Left, box->Top, width * ie->scale, height * ie->scale, 0xC0);
			/*
			IGraphics->BltBitMapTags(
				BLITA_SrcX, 0, 
				BLITA_SrcY, 0, 
				BLITA_DestX, box->Left,
				BLITA_DestY, box->Top,
				BLITA_Width, width * ie->scale,
				BLITA_Height, height * ie->scale,
				BLITA_Source, bm,
				BLITA_Dest, gpr->gpr_RPort,
				BLITA_SrcType, BLITT_BITMAP,
				BLITA_DestType, BLITT_RASTPORT,
				BLITA_UseSrcAlpha, TRUE,
			TAG_DONE);
			*/
			IGraphics->FreeBitMap(bm);
			IGraphics->FreeBitMap(tempbm);
		}
	}
	return 0;
}



/* IconEd_OpenGUI

Otwiera interfejs u¿ytkownika edytora ikon na podstawie podanej konfiguracji.
Pobiera wska¼nik do zainicjowanego edytora ikon. Zwraca rezultat operacji.

*/

int IconEd_OpenGUI(struct IconEditor *ie)
{
	struct GUI *gui;
	int error=0;
	ULONG triplet[3];

	if (ie == NULL)
		return NULL_POINTER;
	if (ie->gui != NULL)
		return GUI_ALREADY_OPENED;
	if ((gui = ie->gui = malloc(sizeof(struct GUI))) != NULL)
	{
		gui->win = NULL;
		IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->pens[0], 1, triplet);
		ie->red = triplet[0] >> 24;
		ie->green = triplet[1] >> 24;
		ie->blue = triplet[2] >> 24;
		renderhook.h_Data = ie;
		idcmphook.h_Data = ie;
		sliderdisphook.h_Data = ie;
		if ((gui->win_obj = WindowObject,
			WINDOW_Position,	WPOS_CENTERSCREEN,
			WA_Width,			640,
			WA_Height,			480,
			WA_DragBar,			TRUE,
			WA_CloseGadget,		TRUE,
			WA_DepthGadget,		TRUE,
			WA_SizeGadget,		TRUE,
			WA_IDCMP,			IDCMP_CLOSEWINDOW | IDCMP_IDCMPUPDATE | IDCMP_MENUPICK,
			WA_Title,			"Icon Editor",
			WA_Activate,		TRUE,
			WINDOW_NewMenu,		&mymenu,
			WINDOW_IDCMPHook,	&idcmphook,
			WINDOW_IDCMPHookBits,	IDCMP_IDCMPUPDATE,
			WINDOW_Layout, HGroupObject,
				StartMember, VGroupObject,					
					LAYOUT_FixedHoriz, FALSE,
					LAYOUT_FixedVert, FALSE,
					LAYOUT_BevelStyle, BVS_GROUP,
					LAYOUT_Label, "Toolbar",
					StartMember, ButtonObject,
						GA_ID, ID_ZOOM_IN,
						GA_Text, "Zoom in",
						GA_RelVerify, TRUE,
					EndMember,
					StartMember, ButtonObject,
						GA_ID, ID_ZOOM_OUT,
						GA_Text, "Zoom out",
						GA_RelVerify, TRUE,
					EndMember,
					StartMember, gui->gad[ ID_FREEHAND ] = (struct Gadget *)ButtonObject,
						GA_ID, ID_FREEHAND,
						GA_Text, "Freehand",
						GA_RelVerify, TRUE,
						BUTTON_PushButton, TRUE,
						GA_Selected, TRUE,
					EndMember,
					StartMember, gui->gad[ ID_PIPPETE ] = (struct Gadget *)ButtonObject,
						GA_ID, ID_PIPPETE,
						GA_Text, "Pippete",
						GA_RelVerify, TRUE,
						BUTTON_PushButton, TRUE,						
					EndMember,
					StartMember, gui->gad[ ID_INCREASE_TRANSPARENCY ] = (struct Gadget *)ButtonObject,
						GA_ID, ID_INCREASE_TRANSPARENCY,
						GA_Text, "Transparency +",
						GA_RelVerify, TRUE,
						BUTTON_PushButton, TRUE,
					EndMember,
					StartMember, gui->gad[ ID_DECREASE_TRANSPARENCY ] = (struct Gadget *)ButtonObject,
						GA_ID, ID_DECREASE_TRANSPARENCY,
						GA_Text, "Transparency -",
						GA_RelVerify, TRUE,
						BUTTON_PushButton, TRUE,
					EndMember,
					StartMember, gui->gad[ ID_LINE ] = (struct Gadget *)ButtonObject,
						GA_ID, ID_LINE,
						GA_Text, "Line",
						GA_RelVerify, TRUE,
						BUTTON_PushButton, TRUE,
					EndMember,
					StartMember, SliderObject,
						GA_ID, ID_BRUSHSIZE,
						SLIDER_Orientation, SORIENT_HORIZ,					
						SLIDER_Max, 3,
						SLIDER_Min, 1,
						SLIDER_Level, 2,
						SLIDER_LevelFormat, "%1ld",
						SLIDER_LevelHook, &levelhook,
						GA_RelVerify, TRUE,
					EndMember,
					Label("Brush"),
					StartMember, ButtonObject,
						GA_ID, ID_CLEAR,
						GA_Text, "Clear",
						GA_RelVerify, TRUE,
					EndMember,
				EndVGroup,
				StartMember, gui->gad[ GAD_LAYOUT] = (struct Gadget *)VGroupObject,
					LAYOUT_BevelStyle, BVS_GROUP,
					LAYOUT_Label, "Icon",	
					StartMember, HGroupObject,								
						StartMember, gui->gad[ GAD_SPACE ] = (struct Gadget *)SpaceObject,
							GA_ID,	GAD_SPACE,
							SPACE_BevelStyle,	BVS_BOX,
							SPACE_RenderHook, &renderhook,
							GA_ReadOnly,	FALSE,
						EndMember,				
						StartMember, gui->gad[ GAD_VSCROLL ] = (struct Gadget *)ScrollerObject,
							GA_ID,	GAD_VSCROLL,
							SCROLLER_Orientation, SORIENT_VERT,
						EndMember,
					EndHGroup,
					StartMember, gui->gad[ GAD_HSCROLL ] = (struct Gadget *)ScrollerObject,
						GA_ID,	GAD_HSCROLL,
						SCROLLER_Orientation, SORIENT_HORIZ,
					EndMember,
					StartMember, gui->gad[ GAD_PALETTE ] = (struct Gadget *)PaletteObject,
						GA_ID,	GAD_PALETTE,
						PALETTE_ColorTable, ie->pens,
						PALETTE_NumColors, COLORS,
						GA_RelVerify, TRUE,
					EndMember,
					CHILD_MinWidth, 256,
					CHILD_MaxWidth, 512,
					CHILD_MinHeight, 64,
					CHILD_MaxHeight, 64,
					StartMember, gui->gad[ GAD_RED ] = (struct Gadget *)SliderObject,
						GA_ID, GAD_RED,
						SLIDER_Level, triplet[0] >> 24,
						SLIDER_Orientation, SORIENT_HORIZ,
						SLIDER_Max, 255,
						SLIDER_LevelFormat, "%3ld",
						SLIDER_LevelHook, &levelhook,
						SLIDER_DispHook, &sliderdisphook,
					EndMember,
					Label("Red"),
					CHILD_WeightedHeight, 0,
					CHILD_MaxWidth, 128,
					StartMember, gui->gad[ GAD_GREEN ] = (struct Gadget *)SliderObject,
						GA_ID, GAD_GREEN,
						SLIDER_Level, triplet[1] >> 24,
						SLIDER_Orientation, SORIENT_HORIZ,
						SLIDER_Max, 255,
						SLIDER_LevelFormat, "%3ld",
						SLIDER_LevelHook, &levelhook,
						SLIDER_DispHook, &sliderdisphook,
					EndMember,
					Label("Green"),
					CHILD_WeightedHeight, 0,
					CHILD_MaxWidth, 128,
					StartMember, gui->gad[ GAD_BLUE ] = (struct Gadget *)SliderObject,
						GA_ID, GAD_BLUE,
						SLIDER_Level, triplet[2] >> 24,
						SLIDER_Orientation, SORIENT_HORIZ,
						SLIDER_Max, 255,
						SLIDER_LevelFormat, "%3ld",
						SLIDER_LevelHook, &levelhook,
						SLIDER_DispHook, &sliderdisphook,
					EndMember,
					Label("Blue"),
					CHILD_WeightedHeight, 0,
					CHILD_MaxWidth, 128,
					StartMember, gui->gad[ GAD_ALPHA ] = (struct Gadget *)SliderObject,
						GA_ID, GAD_ALPHA,
						SLIDER_Level, 255,
						SLIDER_Orientation, SORIENT_HORIZ,
						SLIDER_Max, 255,
						SLIDER_LevelFormat, "%3ld",
						SLIDER_LevelHook, &levelhook,
						GA_RelVerify, TRUE,
					EndMember,
					Label("Alpha"),
					CHILD_WeightedHeight, 0,
					CHILD_MaxWidth, 128,
				EndVGroup,
				StartMember, VGroupObject,
					LAYOUT_FixedVert, FALSE,
					LAYOUT_FixedHoriz, FALSE,
					LAYOUT_BevelStyle, BVS_GROUP,
					LAYOUT_Label, "Control",	
					StartMember, (struct Gadget *)RadioButtonObject,
						GA_ID,	ID_STATES,
						GA_Text, states,
						GA_RelVerify, TRUE,
					EndMember,
					StartMember, (struct Gadget *)RadioButtonObject,
						GA_ID,	ID_MODES,
						GA_Text, modes,
						GA_RelVerify, TRUE,
					EndMember,
				EndVGroup,						
			EndHGroup,
		EndObject) != NULL)
		{	
			if ((gui->win = RA_OpenWindow(gui->win_obj)) != NULL)
			{
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP);
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP);
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP);
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_RED], ie->gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP);
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_GREEN], ie->gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP);
				IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_BLUE], ie->gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP);
				IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
				return 0;
			}
			else
				error = CANT_OPEN_WINDOW;
			IIntuition->DisposeObject(gui->win_obj);
		}
		else
			error = CANT_OPEN_WINDOW;
		free(gui);
	}	
	else
		error = NOT_ENOUGH_MEM;
	return error;
}

void IconEd_HandleGUI(struct IconEditor *ie)
{
	uint32 result;
	uint16 code;
	uint32 sigmask, signal;
	BOOL done=FALSE;
	struct Message *msg;
	struct MenuItem *item;
	uint16 menunum, itemnum;
	ULONG triplet[3];
	struct BitMap *bm;
	struct Project *save, *newproj;
	char *name;
	int i, res;
	
	name = strdup("RAM:Unnamed");
	IIntuition->GetAttr(WINDOW_SigMask, ie->gui->win_obj, &sigmask);
	sigmask |= 1L << ie->port->mp_SigBit;
	do
	{
		signal = IExec->Wait(sigmask);	
		if (signal & (1L << ie->port->mp_SigBit)) {
			while (msg = IExec->GetMsg(ie->port)) {
				IExec->FreeMem(msg, sizeof(struct Message));
			}
			IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
			IIntuition->RefreshGList(ie->gui->gad[GAD_PALETTE], ie->gui->win, NULL, 1);
		}
		while ((result = RA_HandleInput(ie->gui->win_obj, &code)) != WMHI_LASTMSG)
		{
			switch (result & WMHI_CLASSMASK)
			{
				case WMHI_MENUPICK:
					item = IIntuition->ItemAddress(ie->gui->win->MenuStrip, code);
					menunum = MENUNUM(code);
					itemnum = ITEMNUM(code);
					if (menunum == 0 && itemnum == 0)
					{
						save = ie->proj;
						ie->proj = NULL;
						FreeProject(save);
						free(save);
						save = SetDefProject(NULL, ie->type);
						if (ie->state == 1)
						{
							bm = save->bm2;
							save->bm2 = save->bm1;
							save->bm1 = bm;							
						}
						IGraphics->InitRastPort(&ie->rp);
						ie->rp.BitMap = save->bm1;
						ie->proj = save;
						//IIntuition->RefreshGList(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, 1);
						ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
					}
					else if (menunum == 0 && itemnum == 2)
					{
						if ((name = RequestFile(ie->gui->win, FALSE, drawer)) != NULL) {
							if ((newproj = SetDefProject(name, 0)) != NULL)
							{
								save = ie->proj;
								ie->proj = NULL;
								FreeProject(save);
								free(save);
								if (ie->state == 1)
								{
									bm = newproj->bm2;
									newproj->bm2 = newproj->bm1;
									newproj->bm1 = bm;
								}
								IGraphics->InitRastPort(&ie->rp);
								ie->rp.BitMap = newproj->bm1;
								ie->proj = newproj;
								//IIntuition->RefreshGList(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, 1);
								ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);					
							}
						}
					}
					else if (menunum == 0 && itemnum == 4)
					{
						if (name == NULL)
							name = strdup("RAM:Unnamed");
						StoreProject(ie->proj, name);
					}
					else if (menunum == 0 && itemnum == 5)
					{
						if ((name = RequestFile(ie->gui->win, TRUE, drawer)) != NULL)
							StoreProject(ie->proj, name);
					}
					else if (menunum == 1)
					{
						ie->type = types[itemnum];
					}					
					break;
				case WMHI_CLOSEWINDOW:
					done = TRUE;
					break;
				case WMHI_GADGETUP:
					switch (result & WMHI_GADGETMASK)
					{					
						case ID_BRUSHSIZE:							
							SetupBrush(&ie->brush, code - 1);
							break;
						case GAD_ALPHA:
							ie->alpha = code;
							break;
						case GAD_RED:						
							IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->activepen, 1, triplet);					
							ie->red = code;
							ie->green = triplet[1] >> 24;
							ie->blue = triplet[2] >> 24;
							IGraphics->SetRGB32(&ie->pubs->ViewPort, ie->activepen, ie->red << 24, ie->green << 24, ie->blue << 24);
							IIntuition->RefreshGList(ie->gui->gad[GAD_PALETTE], ie->gui->win, NULL, 1);
							break;										
						case GAD_GREEN:
							IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->activepen, 1, triplet);					
							ie->red = triplet[0] >> 24;
							ie->green = code;
							ie->blue = triplet[2] >> 24;						
							IGraphics->SetRGB32(&ie->pubs->ViewPort, ie->activepen, ie->red << 24, ie->green << 24, ie->blue << 24);
							IIntuition->RefreshGList(ie->gui->gad[GAD_PALETTE], ie->gui->win, NULL, 1);
							break;
						case GAD_BLUE:
							IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->activepen, 1, triplet);					
							ie->red = triplet[0] >> 24;
							ie->green = triplet[1] >> 24;						
							ie->blue = code;
							IGraphics->SetRGB32(&ie->pubs->ViewPort, ie->activepen, ie->red << 24, ie->green << 24, ie->blue << 24);
							IIntuition->RefreshGList(ie->gui->gad[GAD_PALETTE], ie->gui->win, NULL, 1);
							break;
						case GAD_PALETTE:
							ie->activepen = ie->pens[code];
							IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->activepen, 1, triplet);							
							IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_RED], ie->gui->win, NULL, SLIDER_Level, triplet[0] >> 24, TAG_DONE);
							IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_GREEN], ie->gui->win, NULL, SLIDER_Level, triplet[1] >> 24, TAG_DONE);
							IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_BLUE], ie->gui->win, NULL, SLIDER_Level, triplet[2] >> 24, TAG_DONE);
							break;
						case ID_ZOOM_IN:
							if (ie->scale < 16)
							{
								ie->scale *= 2;
								//IIntuition->RefreshGList(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, 1);
								ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							}
							break;
						case ID_ZOOM_OUT:
							if (ie->scale > 4)
							{
								ie->scale /= 2;
								//IIntuition->RefreshGList(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, 1);
								ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							}					
							break;
						case ID_STATES:							
							if (ie->state != code)
							{
								save = ie->proj;
								ie->proj = NULL;
								ie->state = code;
								bm = save->bm2;
								save->bm2 = save->bm1;
								save->bm1 = bm;
								ie->rp.BitMap = bm;
								ie->proj = save;
								//IIntuition->RefreshGList(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, 1);
								ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							}
							break;
						case ID_MODES:
							save = ie->proj;
							ie->proj = NULL;
							ie->alphamode = code;
							ie->proj = save;
							//IIntuition->RefreshGList(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, 1);
							ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							break;							
						case ID_FREEHAND:				
						case ID_PIPPETE:			
						case ID_INCREASE_TRANSPARENCY:
						case ID_DECREASE_TRANSPARENCY:
						case ID_LINE:
							IIntuition->SetGadgetAttrs(ie->gui->gad[ie->mode], ie->gui->win, NULL, GA_Selected, FALSE);
							ie->mode = result & WMHI_GADGETMASK;
							IIntuition->SetGadgetAttrs(ie->gui->gad[ie->mode], ie->gui->win, NULL, GA_Selected, TRUE);
							break;
						case ID_CLEAR:
							IP96->p96RectFill(&ie->rp, 0, 0, 255, 255, 0x00000000);
							for (i = 0; i < (256*256); i++) {
								if (ie->state == 0)
									ie->proj->alphamask1[i] = 0;
								else
									ie->proj->alphamask2[i] = 0;
							}
							//IIntuition->RefreshGList(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, 1);
							ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							break;
					}
					break;
			}
		}
	}
	while (!done);	
}

int IconEd_CloseGUI(struct IconEditor *ie)
{
	int error=0;
	
	if (ie == NULL)
		return NULL_POINTER;
	if (ie->gui != NULL)
	{
		if (ie->gui->win_obj != NULL)
		{
			IIntuition->DisposeObject(ie->gui->win_obj);
			return 0;
		}
		else
			error = NULL_POINTER;
	}
	else
		error = GUI_NOT_OPENED;
	return error;
}
