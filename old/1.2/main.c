
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <workbench/workbench.h>
#include <reaction/reaction_macros.h>
#include <classes/window.h>
#include <gadgets/slider.h>
#include <gadgets/colorwheel.h>
#include <gadgets/gradientslider.h>
#include <gadgets/scroller.h>
#include <gadgets/space.h>
#include <gadgets/integer.h>
#include <workbench/startup.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/colorwheel.h>
#include <proto/Picasso96API.h>
#include <proto/dos.h>
#include "editor.h"
#include "editor_protos.h"
#include "gui_protos.h"
#include "project_protos.h"
#include "paint_protos.h"
#include "file_protos.h"

#define min(a,b) ((a)<=(b)?(a):(b))
#define max(a,b) ((a)>=(b)?(a):(b))

extern BOOL checkpoint;
ULONG colortable[256];
int types[]={WBDISK, WBDRAWER, WBTOOL, WBPROJECT, WBGARBAGE};

int main()
{
	struct IconEditor *ie;
	int error;
	int i;

	for (i = 0; i < 256; i++)
		colortable[i] = i | (i << 8) | (i << 16);
	IExec->OpenLibrary("gadgets/colorwheel.gadget", 0L);
	IExec->OpenLibrary("gadgets/gradientslider.gadget", 0L);
	if ((ie = InitEditor(&error)) != NULL) {		
		if (OpenGUI(ie) == 0) {
			HandleGUI(ie);
			CloseGUI(ie->gui);
		}
		else
			printf("Unable to open GUI.\n");
		FreeEditor(ie);
	}
	else
		printf("Unable to init Icon Editor.\n");
	
	return 0;
}

void HandleGUI(struct IconEditor *ie)
{
	uint32 sigmask, signal;
	uint32 result;
	uint16 code;
	BOOL done=FALSE;
	struct AppMessage *appmsg;
	ULONG triplet[3];
	struct ColorWheelRGB rgb;
	struct ColorWheelHSB hsb;
	ULONG brightness;
	struct IBox *box;
	char *iconname=malloc(1024), *name=malloc(1024), *newname, *picname, *drawer=malloc(1024);
	struct Project *save, *newproj;
	struct MenuItem *item;
	uint16 menunum, itemnum;
	struct MyMessage *mymsg, msgcopy;
	
	strcpy(name, "RAM:Unnamed");
	strcpy(drawer, "");
	IIntuition->GetAttr(WINDOW_SigMask, ie->gui->win_obj, &sigmask);
	sigmask |= (1L << ie->port->mp_SigBit) | (1L << ie->gui->appport->mp_SigBit);
	do
	{
		signal = IExec->Wait(sigmask);		
		if (signal & (1L << ie->port->mp_SigBit)) {			
			while (mymsg = (struct MyMessage *)IExec->GetMsg(ie->port)) {
				msgcopy.selected = FALSE;
				if (!mymsg->checkpoint) {
					msgcopy.mx = mymsg->mx;
					msgcopy.my = mymsg->my;
					msgcopy.box = mymsg->box;
					msgcopy.selected = mymsg->selected;
					if (!msgcopy.selected) {
						PaintFunc(ie, msgcopy.mx, msgcopy.my, msgcopy.selected, msgcopy.box);
						IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
					}
				}
				else if (ie->started) {
					StoreCheckpoint(ie);
					ie->started = FALSE;
				}				
				IExec->FreeMem(mymsg, sizeof(struct MyMessage));				
			}
			if (msgcopy.selected)
				PaintFunc(ie, msgcopy.mx, msgcopy.my, msgcopy.selected, msgcopy.box);
		}
		if (signal & (1L << ie->gui->appport->mp_SigBit)) {
			while (appmsg = (struct AppMessage *)IExec->GetMsg(ie->gui->appport)) {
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
					IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_WIDTH], ie->gui->win, NULL, INTEGER_Number, ie->proj->width, TAG_DONE);
					IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HEIGHT], ie->gui->win, NULL, INTEGER_Number, ie->proj->height, TAG_DONE);
					IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);		
					IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
					strcpy(name, iconname);
				}						
			}			
		}			
		while ((result = RA_HandleInput(ie->gui->win_obj, &code)) != WMHI_LASTMSG)
		{
			switch (result & WMHI_CLASSMASK) {
				case WMHI_GADGETUP:
					switch (result & WMHI_GADGETMASK) {
						case ID_STATES:
							ie->state = code;
							ie->rp.BitMap = ie->proj->bm[ie->state];
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							FlushBuffer(ie);
							CopyBuffer(ie);
							break;
						case ID_MODES:
							ie->alphamode = code;
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							FlushBuffer(ie);
							CopyBuffer(ie);
							break;
						case ID_BRUSHSIZE:
							SetupBrush(&ie->brush, code - 1);
							break;
						case ID_ZOOM_IN:
							if (ie->scale < 8) {
								ie->scale *= 2;							
								IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);	
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);
								IIntuition->GetAttr(SCROLLER_Top, (Object *)ie->gui->gad[GAD_VSCROLL], &ie->yoffset);
								IIntuition->GetAttr(SCROLLER_Top, (Object *)ie->gui->gad[GAD_HSCROLL], &ie->xoffset);
								IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
								IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							}
							break;				
						case ID_ZOOM_OUT:
							if (ie->scale > 4) {
								ie->scale /= 2;							
								IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);
								IIntuition->GetAttr(SCROLLER_Top, (Object *)ie->gui->gad[GAD_VSCROLL], &ie->yoffset);
								IIntuition->GetAttr(SCROLLER_Top, (Object *)ie->gui->gad[GAD_HSCROLL], &ie->xoffset);
								IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
								IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							}
							break;
						case GAD_PALETTE:
							ie->activepen = ie->pens[code];
							IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->activepen, 1, triplet);				
							IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_RED], ie->gui->win, NULL, SLIDER_Level, triplet[0] >> 24, TAG_DONE);
							IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_GREEN], ie->gui->win, NULL, SLIDER_Level, triplet[1] >> 24, TAG_DONE);
							IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_BLUE], ie->gui->win, NULL, SLIDER_Level, triplet[2] >> 24, TAG_DONE);
							IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_COLORWHEEL], ie->gui->win, NULL, WHEEL_Red, triplet[0], WHEEL_Green, triplet[1], WHEEL_Blue, triplet[2], TAG_DONE);
							break;				
						case GAD_ALPHA:
							ie->alpha = code;
							break;
						case ID_FREEHAND:
						case ID_PIPETTE:
						case ID_LINE:
							IIntuition->SetGadgetAttrs(ie->gui->gad[ie->mode], ie->gui->win, NULL, GA_Selected, FALSE, TAG_DONE);
							ie->mode = result & WMHI_GADGETMASK;
							IIntuition->SetGadgetAttrs(ie->gui->gad[ie->mode], ie->gui->win, NULL, GA_Selected, TRUE, TAG_DONE);
							break;
						case ID_UNDO:
							Undo(ie);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							break;
						case ID_REDO:
							Redo(ie);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							break;
						case ID_CLEAR:
							IP96->p96RectFill(&ie->rp, 0, 0, 255, 255, 0x00000000);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							StoreOperation(ie, ID_CLEAR, 0, 0, 0, 0);
							StoreCheckpoint(ie);
							break;
						case GAD_WIDTH:
							ie->proj->width = code;
							IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
							IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
							IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);	
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							break;
						case GAD_HEIGHT:
							ie->proj->height = code;
							IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
							IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
							IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							break;
						case ID_MOVELEFT:
							MoveLeft(ie);
							FlushBuffer(ie);
							CopyBuffer(ie);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);	
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							break;
						case ID_MOVERIGHT:
							MoveRight(ie);
							FlushBuffer(ie);
							CopyBuffer(ie);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);	
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							break;
						case ID_MOVEUP:
							MoveUp(ie);
							FlushBuffer(ie);
							CopyBuffer(ie);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);	
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							break;							
						case ID_MOVEDOWN:
							MoveDown(ie);
							FlushBuffer(ie);
							CopyBuffer(ie);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);	
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							break;	
					}
					break;
				case WMHI_CLOSEWINDOW:
					done = TRUE;
					break;
				case WMHI_MENUPICK:
					item = IIntuition->ItemAddress(ie->gui->win->MenuStrip, code);
					menunum = MENUNUM(code);
					itemnum = ITEMNUM(code);
					if (menunum == 0 && itemnum == 0) // New Icon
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
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_WIDTH], ie->gui->win, NULL, INTEGER_Number, ie->proj->width, TAG_DONE);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HEIGHT], ie->gui->win, NULL, INTEGER_Number, ie->proj->height, TAG_DONE);
						IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);			
						IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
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
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_WIDTH], ie->gui->win, NULL, INTEGER_Number, ie->proj->width, TAG_DONE);
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HEIGHT], ie->gui->win, NULL, INTEGER_Number, ie->proj->height, TAG_DONE);
								IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);	
								IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							}
						}
					}
					else if (menunum == 0 && itemnum == 4)
					{						
						StoreProject(ie->proj, name);
					}
					else if (menunum == 0 && itemnum == 5)
					{
						if ((newname = RequestFile(ie->gui->win, TRUE, drawer)) != NULL) {
							StoreProject(ie->proj, newname);
							strcpy(name, newname);
						}							
					}
					else if (menunum == 0 && itemnum == 7)
					{
						done = TRUE;
					}
					else if (menunum == 1)
					{
						ie->type = types[itemnum];
					}	
					else if (menunum == 2 && itemnum == 0) {
						MoveTopLeft(ie);
						FlushBuffer(ie);
						CopyBuffer(ie);
						IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);			
						IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
					}
					else if (menunum == 2 && itemnum == 2) {
						MinimizeSketchboard(ie);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_WIDTH], ie->gui->win, NULL, INTEGER_Number, ie->proj->width, TAG_DONE);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HEIGHT], ie->gui->win, NULL, INTEGER_Number, ie->proj->height, TAG_DONE);
						IIntuition->GetAttr(SPACE_AreaBox, (Object *)ie->gui->gad[GAD_SPACE], (uint32 *)&box);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HSCROLL], ie->gui->win, NULL, SCROLLER_Visible, box->Width / ie->scale, SCROLLER_Total, max(ie->proj->width, box->Width / ie->scale), TAG_DONE);
						IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_VSCROLL], ie->gui->win, NULL, SCROLLER_Visible, box->Height / ie->scale, SCROLLER_Total, max(ie->proj->height, box->Height / ie->scale), TAG_DONE);
						IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
						IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
					}
					else if (menunum == 3 && itemnum == 0) /* Copy image */
					{
						IGraphics->BltBitMap(ie->proj->bm[0], 0, 0, ie->proj->bm[1], 0, 0, 256, 256, 0xC0, 0xFF, NULL);
						if (ie->state == 1) {
							FlushBuffer(ie);
							CopyBuffer(ie);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
							IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
						}												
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
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_WIDTH], ie->gui->win, NULL, INTEGER_Number, ie->proj->width, TAG_DONE);
								IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_HEIGHT], ie->gui->win, NULL, INTEGER_Number, ie->proj->height, TAG_DONE);
								IIntuition->DoGadgetMethod(ie->gui->gad[GAD_SPACE], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
								IIntuition->DoGadgetMethod(ie->gui->gad[GAD_PREVIEW], ie->gui->win, NULL, GM_RENDER, 0, 0, GREDRAW_REDRAW);		
							}
						}
					}
					break;
			}
		}
	}
	while (!done);
}
