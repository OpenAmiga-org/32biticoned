
#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdlib.h>
#include <string.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <intuition/icclass.h>
#include <libraries/gadtools.h>
#include <graphics/blitattr.h>
#include <workbench/workbench.h>
#include <workbench/startup.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/intuition.h>
#include <proto/picasso96api.h>
#include <proto/wb.h>
#include <proto/dos.h>
#include "gui.h"
#include "editor.h"
#include "project_protos.h"
#include "paint_protos.h"
#include "errors.h"

#define min(a,b) ((a)<=(b)?(a):(b))
#define max(a,b) ((a)>=(b)?(a):(b))

char *RequestFile(struct Window *parentwin, BOOL savemode, char *drawer);
char *RequestPicFile(struct Window *parentwin, BOOL savemode, char *drawer);
void PaintFunc(struct IconEditor *ie, int16 mx, int16 my, BOOL selected, struct IBox *box);
void StoreOperation(struct IconEditor *ie, int mode, int16 mx, int16 my, ULONG color, int brushtype);

ULONG renderfunc(struct Hook *hook, APTR space, struct gpRender *gpr);
ULONG idcmpfunc(struct Hook *hook, APTR window, struct IntuiMessage *msg);
ULONG levelfunc(struct Hook *hook, APTR slider, struct TagItem *tags);
ULONG sliderdispfunc(struct Hook *hook, APTR slider, struct TagItem *tags);

struct Hook renderhook=
{{NULL,NULL},(ULONG(*)())&renderfunc, NULL, NULL},
idcmphook=
{{NULL,NULL},(ULONG(*)())&idcmpfunc, NULL, NULL},
levelhook=
{{NULL,NULL},(ULONG(*)())&levelfunc, NULL, NULL},
sliderdisphook=
{{NULL,NULL},(ULONG(*)())&sliderdispfunc, NULL, NULL};

ULONG colortable[256];
char drawer[1024];
extern struct BitMap *friendbm;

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
	{NM_ITEM, "Bigger sketchboard", 0, 0, 0, 0},
	{NM_ITEM, "Smaller sketchboard", 0, 0, 0, 0},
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
				mymsg = IExec->AllocMem(sizeof(struct Message), MEMF_SHARED|MEMF_CLEAR);
				IExec->PutMsg(ie->port, mymsg);
			}
			else if (tag->ti_Data == GAD_GREEN)
			{
				ie->red = triplet[0] >> 24;
				ie->green = leveltag->ti_Data;
				ie->blue = triplet[2] >> 24;
				IGraphics->SetRGB32(&ie->pubs->ViewPort, ie->activepen, ie->red << 24, ie->green << 24, ie->blue << 24);
				mymsg = IExec->AllocMem(sizeof(struct Message), MEMF_SHARED|MEMF_CLEAR);
				IExec->PutMsg(ie->port, mymsg);
			}
			else if (tag->ti_Data == GAD_BLUE)
			{
				ie->red = triplet[0] >> 24;
				ie->green = triplet[1] >> 24;
				ie->blue = leveltag->ti_Data;
				IGraphics->SetRGB32(&ie->pubs->ViewPort, ie->activepen, ie->red << 24, ie->green << 24, ie->blue << 24);
				mymsg = IExec->AllocMem(sizeof(struct Message), MEMF_SHARED|MEMF_CLEAR);
				IExec->PutMsg(ie->port, mymsg);
			}
		}
	}
	return 0;
};

int types[]={WBDISK, WBDRAWER, WBTOOL, WBPROJECT, WBGARBAGE};

ULONG idcmpfunc(struct Hook *hook, APTR window, struct IntuiMessage *msg)
{
	struct IconEditor *ie;
	struct TagItem *tags, *tag;
	struct Message *mymsg;
	struct IBox *box;
	struct Project *proj;
	int16 x, y;
	struct gpRender gpr;
		
	if ((ie = (struct IconEditor *)hook->h_Data) != NULL) {
		gpr.gpr_RPort = ie->gui->win->RPort;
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
					if (tag->ti_Data == GAD_VSCROLL) {
						if ((tag = IUtility->FindTagItem(SCROLLER_Top, tags)) != NULL) {
							ie->yoffset = tag->ti_Data;
							mymsg = IExec->AllocMem(sizeof(struct Message), MEMF_SHARED|MEMF_CLEAR);
							IExec->PutMsg(ie->port, mymsg);
						}
					}					
					else if (tag->ti_Data == GAD_HSCROLL) {
						if ((tag = IUtility->FindTagItem(SCROLLER_Top, tags)) != NULL) {
							ie->xoffset = tag->ti_Data;
							mymsg = IExec->AllocMem(sizeof(struct Message), MEMF_SHARED|MEMF_CLEAR);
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
				IIntuition->GetAttr(SCROLLER_Top, (Object *)ie->gui->gad[GAD_HSCROLL], &xoffset);
				IIntuition->GetAttr(SCROLLER_Top, (Object *)ie->gui->gad[GAD_VSCROLL], &yoffset);
			}
			width = min(proj->width - xoffset, box->Width / ie->scale);
			height = min(proj->height - yoffset, box->Height / ie->scale);
			//IGraphics->BltBitMapRastPort(proj->bm1, 0, 0, gpr->gpr_RPort, box->Left, box->Top, width, height, 0xC0);
			tempbm = IGraphics->AllocBitMap(width, height, 32, BMF_CLEAR, proj->bm[0]);
			IGraphics->BltBitMapTags(
				BLITA_SrcX, xoffset, 
				BLITA_SrcY, yoffset, 
				BLITA_DestX, 0,
				BLITA_DestY, 0,
				BLITA_Width, width,
				BLITA_Height, height,
				BLITA_Source, ie->alphamode==0?proj->bm[ie->state]:(APTR)proj->alphamask[ie->state],
				BLITA_Dest, tempbm,
				BLITA_SrcType, ie->alphamode==0?BLITT_BITMAP:BLITT_CHUNKY,
				BLITA_SrcBytesPerRow, ie->alphamode==0?0:256,
				BLITA_DestType, BLITT_BITMAP,
				BLITA_UseSrcAlpha, ie->alphamode==0?TRUE:FALSE,
				BLITA_CLUT, ie->alphamode==0?NULL:colortable,
			TAG_DONE);
			bm = IGraphics->AllocBitMap(width * ie->scale, height * ie->scale, 32, BMF_CLEAR, proj->bm[0]);
			ie->xoffset = xoffset;
			ie->yoffset = yoffset;
			if (ie->scale != 1) {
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
			}
			else {
				IGraphics->BltBitMapRastPort(tempbm, 0, 0, gpr->gpr_RPort, box->Left, box->Top, width, height, 0xC0);
			}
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
				//BLITA_UseSrcAlpha, TRUE,
			TAG_DONE);
			*/
			IGraphics->FreeBitMap(bm);
			IGraphics->FreeBitMap(tempbm);
		}
	}
	return 0;
}

int OpenGUI(struct IconEditor *ie)
{
	struct GUI *gui;
	int error=0;
	ULONG triplet[3];
	
	if ((gui = ie->gui = IExec->AllocMem(sizeof(struct GUI), MEMF_PRIVATE|MEMF_CLEAR)) != NULL) {
		gui->win = NULL;
		IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->pens[0], 1, triplet);
		ie->red = triplet[0] >> 24;
		ie->green = triplet[1] >> 24;
		ie->blue = triplet[2] >> 24;
		renderhook.h_Data 		= ie;		
		idcmphook.h_Data		= ie;
		sliderdisphook.h_Data 	= ie;
		if ((gui->win_obj = WindowObject,
			WINDOW_Position,	WPOS_CENTERSCREEN,
			WA_Width,			800,
			WA_Height,			480,
			WA_DragBar,			TRUE,
			WA_CloseGadget,		TRUE,
			WA_DepthGadget,		TRUE,
			//WA_SizeGadget,		TRUE,
			WA_ReportMouse,		TRUE,
			WA_IDCMP,			IDCMP_CLOSEWINDOW | IDCMP_IDCMPUPDATE | IDCMP_MENUPICK |
				IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE,
			WA_Title,			"Icon Editor",
			WA_Activate,		TRUE,
			WINDOW_NewMenu,		&mymenu,
			WINDOW_IDCMPHook,	&idcmphook,
			WINDOW_IDCMPHookBits,	IDCMP_IDCMPUPDATE,
			WINDOW_AppPort, 	ie->appport,
			WINDOW_Layout, gui->gad[ GAD_LAYOUT ] = (struct Gadget *)HGroupObject,
				StartMember, VGroupObject,					
					LAYOUT_FixedHoriz, FALSE,
					LAYOUT_FixedVert, FALSE,
					LAYOUT_BevelStyle, BVS_GROUP,
					LAYOUT_Label, "Toolbar",					
					StartMember, HGroupObject,
						LAYOUT_FixedHoriz, FALSE,
						StartMember, ButtonObject,
							GA_ID, ID_ZOOM_IN,
							//GA_Text, "Zoom in",
							GA_ActivateKey, zoominkey,
							GA_Image, gui->img[IMG_ZOOMIN] = (struct Image *)BitMapObject,
								BITMAP_Screen, ie->pubs,
								BITMAP_SourceFile, "TBImages:zoom_in",
								BITMAP_SelectSourceFile, "TBImages:zoom_in_s",
								BITMAP_Masking, TRUE,								
							EndObject,
							GA_RelVerify, TRUE,
						EndMember,
						StartMember, ButtonObject,
							GA_ID, ID_ZOOM_OUT,
							//GA_Text, "Zoom out",
							GA_ActivateKey, zoomoutkey,
							GA_Image, gui->img[IMG_ZOOMOUT] = (struct Image *)BitMapObject,
								BITMAP_Screen, ie->pubs,
								BITMAP_SourceFile, "TBImages:zoom_out",
								BITMAP_SelectSourceFile, "TBImages:zoom_out_s",
								BITMAP_Masking, TRUE,
							EndObject,
							GA_RelVerify, TRUE,
						EndMember,
					EndHGroup,
					StartMember, HGroupObject,
						LAYOUT_FixedHoriz, FALSE,
						StartMember, gui->gad[ ID_FREEHAND ] = (struct Gadget *)ButtonObject,
							GA_ID, ID_FREEHAND,
							//GA_Text, "Freehand",
							GA_ActivateKey, freehandkey,
							GA_Image, gui->img[IMG_FREEHAND] = (struct Image *)BitMapObject,
								BITMAP_Screen, ie->pubs,
								BITMAP_SourceFile, "TBImages:freehandpoints",
								BITMAP_SelectSourceFile, "TBImages:freehandpoints_s",
								BITMAP_Masking, TRUE,
							EndObject,
							GA_RelVerify, TRUE,
							BUTTON_PushButton, TRUE,
							GA_Selected, TRUE,
						EndMember,
					EndHGroup,
					StartMember, HGroupObject,
						LAYOUT_FixedHoriz, FALSE,
						StartMember, gui->gad[ ID_PIPETTE ] = (struct Gadget *)ButtonObject,
							GA_ID, ID_PIPETTE,
							//GA_Text, "Pipette",
							GA_ActivateKey, pipettekey,
							GA_Image, gui->img[IMG_PIPETTE] = (struct Image *)BitMapObject,
								BITMAP_Screen, ie->pubs,
								BITMAP_SourceFile, "TBImages:pipette",
								BITMAP_SelectSourceFile, "TBImages:pipette_s",
								BITMAP_Masking, TRUE,
							EndObject,
							GA_RelVerify, TRUE,
							BUTTON_PushButton, TRUE,						
						EndMember,
					EndHGroup,
					/*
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
					*/
					StartMember, HGroupObject,
						LAYOUT_FixedHoriz, FALSE,
						StartMember, gui->gad[ ID_LINE ] = (struct Gadget *)ButtonObject,
							GA_ID, ID_LINE,
							//GA_Text, "Line",
							GA_ActivateKey, linekey,
							GA_Image, gui->img[IMG_LINE] = (struct Image *)BitMapObject,
								BITMAP_Screen, ie->pubs,
								BITMAP_SourceFile, "TBImages:line",
								BITMAP_SelectSourceFile, "TBImages:line_s",
								BITMAP_Masking, TRUE,
							EndObject,
							GA_RelVerify, TRUE,
							BUTTON_PushButton, TRUE,
						EndMember,
					EndHGroup,
					StartMember, SliderObject,
						GA_ID, ID_BRUSHSIZE,
						GA_ActivateKey, brushsizekey,
						SLIDER_Orientation, SORIENT_HORIZ,					
						SLIDER_Max, 3,
						SLIDER_Min, 1,
						SLIDER_Level, 2,
						SLIDER_LevelFormat, "%1ld",
						SLIDER_LevelHook, &levelhook,						
						GA_RelVerify, TRUE,
						SLIDER_Ticks, 3,
					EndMember,
					Label("Brush"),
					StartMember, HGroupObject,
						LAYOUT_FixedHoriz, FALSE,
						StartMember, ButtonObject,
							GA_ID,	ID_UNDO,
							GA_ActivateKey, undokey,
							//GA_Text,	"Undo",
							GA_Image, gui->img[IMG_UNDO] = (struct Image *)BitMapObject,
								BITMAP_Screen, ie->pubs,
								BITMAP_SourceFile, "TBImages:undo",
								BITMAP_SelectSourceFile, "TBImages:undo_s",
								BITMAP_Masking, TRUE,
							EndObject,
							GA_RelVerify,	TRUE,
						EndMember,					
						StartMember, ButtonObject,
							GA_ID,	ID_REDO,
							//GA_Text,	"Redo",
							GA_ActivateKey, redokey,
							GA_Image, gui->img[IMG_REDO] = (struct Image *)BitMapObject,
								BITMAP_Screen, ie->pubs,
								BITMAP_SourceFile, "TBImages:redo",
								BITMAP_SelectSourceFile, "TBImages:redo_s",
								BITMAP_Masking, TRUE,
							EndObject,
							GA_RelVerify,	TRUE,
						EndMember,
					EndHGroup,
					StartHGroup,
						LAYOUT_FixedHoriz, FALSE,
						StartMember, ButtonObject,
							GA_ID, ID_CLEAR,
							//GA_Text, "Clear",
							GA_Image, gui->img[IMG_CLEAR] = (struct Image *)BitMapObject,
								BITMAP_Screen, ie->pubs,
								BITMAP_SourceFile, "TBImages:delete",
								BITMAP_SelectSourceFile, "TBImages:delete_s",
								BITMAP_Masking, TRUE,
							EndObject,
							GA_RelVerify, TRUE,
						EndMember,
					EndHGroup,				
				EndVGroup,
				StartMember, VGroupObject,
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
						GA_ActivateKey, statekey,
					EndMember,
					StartMember, (struct Gadget *)RadioButtonObject,
						GA_ID,	ID_MODES,
						GA_Text, modes,
						GA_RelVerify, TRUE,
						GA_ActivateKey, modekey,
					EndMember,
					StartMember, HGroupObject,
						LAYOUT_FixedHoriz, FALSE,
						StartMember, ButtonObject,
							GA_ID, ID_MOVEUP,
							//GA_Text, "Move up",
							GA_Image, gui->img[IMG_MOVEUP] = (struct Image *)BitMapObject,
								BITMAP_Screen, ie->pubs,
								BITMAP_SourceFile, "TBImages:arrowup",
								BITMAP_SelectSourceFile, "TBImages:arrowup_s",
								BITMAP_Masking, TRUE,
							EndObject,
							GA_RelVerify, TRUE,
						EndMember,						
						StartMember, ButtonObject,
							GA_ID, ID_MOVELEFT,
							//GA_Text, "Move left",
							GA_Image, gui->img[IMG_MOVELEFT] = (struct Image *)BitMapObject,
								BITMAP_Screen, ie->pubs,
								BITMAP_SourceFile, "TBImages:arrowleft",
								BITMAP_SelectSourceFile, "TBImages:arrowleft_s",
								BITMAP_Masking, TRUE,
							EndObject,
							GA_RelVerify, TRUE,
						EndMember,
						StartMember, ButtonObject,
							GA_ID, ID_MOVERIGHT,
							//GA_Text, "Move right",
							GA_Image, gui->img[IMG_MOVERIGHT] = (struct Image *)BitMapObject,
								BITMAP_Screen, ie->pubs,
								BITMAP_SourceFile, "TBImages:arrowright",
								BITMAP_SelectSourceFile, "TBImages:arrowright_s",
								BITMAP_Masking, TRUE,
							EndObject,
							GA_RelVerify, TRUE,
						EndMember,					
						StartMember, ButtonObject,
							GA_ID, ID_MOVEDOWN,
							//GA_Text, "Move down",
								GA_Image, gui->img[IMG_MOVEDOWN] = (struct Image *)BitMapObject,
								BITMAP_Screen, ie->pubs,
								BITMAP_SourceFile, "TBImages:arrowdown",
								BITMAP_SelectSourceFile, "TBImages:arrowdown_s",
								BITMAP_Masking, TRUE,
							EndObject,
							GA_RelVerify, TRUE,
						EndMember,
					EndHGroup,
					StartMember, gui->gad[ GAD_PALETTE ] = (struct Gadget *)PaletteObject,
						GA_ID,	GAD_PALETTE,
						GA_ActivateKey, palettekey,
						PALETTE_ColorTable, ie->pens,
						PALETTE_NumColors, COLORS,
						GA_RelVerify, TRUE,
					EndMember,
					CHILD_MinWidth, 128,
					CHILD_MaxWidth, 128,
					CHILD_MinHeight, 128,
					CHILD_MaxHeight, 128,
					StartMember, gui->gad[ GAD_RED ] = (struct Gadget *)SliderObject,
						GA_ID, GAD_RED,
						SLIDER_Level, triplet[0] >> 24,
						SLIDER_Orientation, SORIENT_HORIZ,
						SLIDER_Max, 255,
						SLIDER_LevelFormat, "%3ld",
						SLIDER_LevelHook, &levelhook,
						SLIDER_DispHook, &sliderdisphook,
						SLIDER_Ticks, 16,
						SLIDER_TickSize, 2,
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
						SLIDER_Ticks, 16,
						SLIDER_TickSize, 2,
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
						SLIDER_Ticks, 16,
						SLIDER_TickSize, 2,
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
						SLIDER_Ticks, 16,
						SLIDER_TickSize, 2,
					EndMember,
					Label("Alpha"),				
				EndVGroup,
			EndHGroup,
		EndObject) != NULL)
		{	
			if ((gui->win = RA_OpenWindow(gui->win_obj)) != NULL)
			{								
				IIntuition->SetGadgetAttrs(gui->gad[GAD_HSCROLL], gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
				IIntuition->SetGadgetAttrs(gui->gad[GAD_VSCROLL], gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
				IIntuition->SetGadgetAttrs(gui->gad[GAD_SPACE], gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
				IIntuition->SetGadgetAttrs(gui->gad[GAD_RED], gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
				IIntuition->SetGadgetAttrs(gui->gad[GAD_GREEN], gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
				IIntuition->SetGadgetAttrs(gui->gad[GAD_BLUE], gui->win, NULL, ICA_TARGET, ICTARGET_IDCMP, TAG_DONE);
				gui->appwin = IWorkbench->AddAppWindow(0, 0, gui->win, ie->appport);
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

void HandleGUI(struct IconEditor *ie)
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
	struct IconEditor *saveie;
	char *name=malloc(1024), *picname, *iconname=malloc(1024);
	int i, res;
	struct IBox *box;
	struct gpRender gpr;
	struct AppMessage *appmsg;
	
	strcpy(name, "RAM:Unnamed");
	gpr.gpr_RPort  = ie->gui->win->RPort;
	IIntuition->GetAttr(WINDOW_SigMask, ie->gui->win_obj, &sigmask);
	sigmask |= (1L << ie->port->mp_SigBit) | (1L << ie->appport->mp_SigBit);
	do
	{
		signal = IExec->Wait(sigmask);			
		if (signal & (1L << ie->port->mp_SigBit)) {
			while (msg = IExec->GetMsg(ie->port)) {
				IExec->FreeMem(msg, sizeof(struct Message));
			}
			IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
			//renderfunc(&renderhook, ie->gui->gad[GAD_SPACE], &gpr);
			IIntuition->RefreshGList(ie->gui->gad[GAD_PALETTE], ie->gui->win, NULL, 1);
			IGraphics->SetRGB32(&ie->pubs->ViewPort, ie->activepen, ie->red << 24, ie->green << 24, ie->blue << 24);
			IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_RED], ie->gui->win, NULL, SLIDER_Level, ie->red, TAG_DONE);
			IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_GREEN], ie->gui->win, NULL, SLIDER_Level, ie->green, TAG_DONE);
			IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_BLUE], ie->gui->win, NULL, SLIDER_Level, ie->blue, TAG_DONE);
		}
		if (signal & (1L << ie->appport->mp_SigBit)) {
			while (appmsg = (struct AppMessage *)IExec->GetMsg(ie->appport)) {
				IDOS->NameFromLock(appmsg->am_ArgList[0].wa_Lock, iconname, 1024);
				IDOS->AddPart(iconname, appmsg->am_ArgList[0].wa_Name, 1024);
				if (strlen(iconname) > 0)
					if (iconname[strlen(iconname) - 1] == '/')
						iconname[strlen(iconname) - 1] = '\0';
				IExec->ReplyMsg((struct Message *)appmsg);				
				if ((newproj = SetDefProject(iconname, 0)) != NULL)
				{								
					save = ie->proj;
					ie->proj = NULL;
					FreeProject(save);								
					IGraphics->InitRastPort(&ie->rp);
					ie->rp.BitMap = newproj->bm[ie->state];
					ie->proj = newproj;
					FlushBuffer(ie);
					CopyBuffer(ie);
					IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
					IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->xoffset, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
					IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->yoffset, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);			
					ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
					strcpy(name, iconname);
				}		
			}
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
						save = SetDefProject(NULL, ie->type);						
						IGraphics->InitRastPort(&ie->rp);
						ie->rp.BitMap = save->bm[ie->state];
						ie->proj = save;
						FlushBuffer(ie);
						CopyBuffer(ie);
						IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->xoffset, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->yoffset, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);			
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
								IGraphics->InitRastPort(&ie->rp);
								ie->rp.BitMap = newproj->bm[ie->state];
								ie->proj = newproj;
								FlushBuffer(ie);
								CopyBuffer(ie);
								IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->xoffset, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->yoffset, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);			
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
					else if (menunum == 0 && itemnum == 7)
					{
						done = TRUE;
					}
					else if (menunum == 1)
					{
						ie->type = types[itemnum];
					}	
					else if (menunum == 2 && itemnum == 0) /* Auto top-left */
					{
						MoveTopLeft(ie);
						FlushBuffer(ie);
						CopyBuffer(ie);
						ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
					}
					else if (menunum == 2 && itemnum == 1) /* Bigger sketchboard */
					{
						if (ie->proj->width <= (256 - 16))
							ie->proj->width += 16;
						else
							ie->proj->width = 256;
						if (ie->proj->height <= (256 - 16))
							ie->proj->height += 16;
						else
							ie->proj->height = 256;
						IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->xoffset, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->yoffset, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);			
						ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
					}
					else if (menunum == 2 && itemnum == 2) /* Smaller sketchboard */
					{
						if (ie->proj->width >= 48)
							ie->proj->width -= 16;
						else
							ie->proj->width = 32;
						if (ie->proj->height >= 48)
							ie->proj->height -= 16;
						else
							ie->proj->height = 32;
						IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->xoffset, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->yoffset, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);			
						ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
					}
					else if (menunum == 2 && itemnum == 3) /* Minimize sketchboard */
					{
						MinimizeSketchboard(ie);
						IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->xoffset, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->yoffset, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);			
						ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
					}
					else if (menunum == 3 && itemnum == 0) /* Copy image */
					{
						IGraphics->BltBitMap(ie->proj->bm[0], 0, 0, ie->proj->bm[1], 0, 0, 256, 256, 0xC0, 0xFF, NULL);
						IExec->CopyMem(ie->proj->alphamask[0], ie->proj->alphamask[1], 256 * 256);
						if (ie->state == 1) {
							FlushBuffer(ie);
							CopyBuffer(ie);
						}						
						ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
					}
					else if (menunum == 3 && itemnum == 2) /* Load image */
					{
						if ((picname = RequestPicFile(ie->gui->win, FALSE, drawer)) != NULL) {
							if (LoadImage(ie->proj, picname, ie->state, ie->pubs) == 0) {
								FlushBuffer(ie);
								CopyBuffer(ie);
								IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->xoffset, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->yoffset, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);			
								ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							}
						}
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
							if (ie->scale < 16) {								
								ie->scale *= 2;	
								IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->xoffset, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->yoffset, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);			
								ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							}
							break;
						case ID_ZOOM_OUT:
							if (ie->scale > 4) {								
								ie->scale /= 2;	
								IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->xoffset, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Top, ie->yoffset, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);			
								ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							}							
							break;
						case ID_STATES:
							ie->rp.BitMap = ie->proj->bm[code];
							if (ie->state != code) {							
								ie->state = code;
								FlushBuffer(ie);
								CopyBuffer(ie);
							}
							ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);		
							break;
						case ID_MODES:							
							if (ie->alphamode != code) {
								ie->alphamode = code;
								FlushBuffer(ie);
								CopyBuffer(ie);
							}
							ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							break;							
						case ID_FREEHAND:				
						case ID_PIPETTE:			
						case ID_INCREASE_TRANSPARENCY:
						case ID_DECREASE_TRANSPARENCY:
						case ID_LINE:
							IIntuition->SetGadgetAttrs(ie->gui->gad[ie->mode], ie->gui->win, NULL, GA_Selected, FALSE, TAG_DONE);
							ie->mode = result & WMHI_GADGETMASK;
							IIntuition->SetGadgetAttrs(ie->gui->gad[ie->mode], ie->gui->win, NULL, GA_Selected, TRUE, TAG_DONE);
							break;
						case ID_CLEAR:
							IP96->p96RectFill(&ie->rp, 0, 0, 255, 255, 0x00000000);
							for (i = 0; i < (256*256); i++) {
								ie->proj->alphamask[ie->state][i] = 0;							
							}							
							ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							StoreOperation(ie, ID_CLEAR, 0, 0, 0, 0);
							StoreCheckpoint(ie);
							break;
						case ID_UNDO:
							renderhook.h_Data 		= NULL;
							idcmphook.h_Data		= NULL;
							sliderdisphook.h_Data 	= NULL;
							Undo(ie);
							renderhook.h_Data 		= ie;
							idcmphook.h_Data		= ie;
							sliderdisphook.h_Data 	= ie;						
							ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							break;
						case ID_REDO:
							renderhook.h_Data 		= NULL;
							idcmphook.h_Data		= NULL;
							sliderdisphook.h_Data 	= NULL;
							Redo(ie);
							renderhook.h_Data 		= ie;
							idcmphook.h_Data		= ie;
							sliderdisphook.h_Data 	= ie;
							ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							break;
						case ID_MOVELEFT:
							MoveLeft(ie);
							FlushBuffer(ie);
							CopyBuffer(ie);
							ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							break;
						case ID_MOVERIGHT:
							MoveRight(ie);
							FlushBuffer(ie);
							CopyBuffer(ie);
							ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							break;
						case ID_MOVEUP:	
							MoveUp(ie);
							FlushBuffer(ie);
							CopyBuffer(ie);
							ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							break;
						case ID_MOVEDOWN:
							MoveDown(ie);
							FlushBuffer(ie);
							CopyBuffer(ie);
							ILayout->RethinkLayout(ie->gui->gad[GAD_LAYOUT], ie->gui->win, NULL, 1);
							break;						
					}
					break;
			}
		}
	}
	while (!done);	
}

int CloseGUI(struct GUI *gui)
{
	int error=0;
	int i;	
	
	if (gui != NULL) {
		if (gui->win_obj != NULL) {		
			IWorkbench->RemoveAppWindow(gui->appwin);
			IIntuition->DisposeObject(gui->win_obj);		
		}
		else
			error = NULL_POINTER;
		for (i = 0; i < MAX_IMGS; i++)
			if (gui->img[i] != NULL)
				IIntuition->DisposeObject((Object *)gui->img[i]);
		IExec->FreeMem(gui, sizeof(struct GUI));
	}
	else
		error = GUI_NOT_OPENED;
	return error;
}
