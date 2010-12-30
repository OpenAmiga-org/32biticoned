
#include <gadgets/slider.h>
#include <proto/graphics.h>
#include <proto/Picasso96API.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include "editor.h"
#include "gui.h"

#define min(a,b) ((a)<=(b)?(a):(b))
#define max(a,b) ((a)>=(b)?(a):(b))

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
								proj->alphamask[ie->state][(256 * (my + y - ie->brush.centery)) + mx + x - ie->brush.centerx] = ie->alpha;		
							}
						}
					}
				}
				else {
					for (y = ie->brush.centery - (ie->brush.brushsize / 2); y <= ie->brush.centery + (ie->brush.brushsize / 2); y++) {
						for (x = ie->brush.centerx - (ie->brush.brushsize / 2); x <= ie->brush.centerx + (ie->brush.brushsize / 2); x++) {	
							if (ie->brush.brushdata[y][x]) {		
								color = IP96->p96ReadPixel(&ie->rp, mx + x - ie->brush.centerx, my + y - ie->brush.centery);
								proj->alphamask[ie->state][(256 * (my + y - ie->brush.centery)) + mx + x - ie->brush.centerx] = ie->alpha;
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
					proj->alphamask[ie->state][(256 * my) + mx]--;					
				}
			}
			else if (ie->mode == ID_DECREASE_TRANSPARENCY) {										
				color = IP96->p96ReadPixel(&ie->rp, mx, my);
				if ((color & 0xFF000000) != 0xFF000000) {
					color += 0x01000000;
					IP96->p96WritePixel(&ie->rp, mx, my, color);
					proj->alphamask[ie->state][(256 * my) + mx]++;					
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
