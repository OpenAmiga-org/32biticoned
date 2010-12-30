
#include <stdio.h>
#include <gadgets/slider.h>
#include <proto/graphics.h>
#include <proto/Picasso96API.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include "editor.h"
#include "gui.h"

#define min(a,b) ((a)<=(b)?(a):(b))
#define max(a,b) ((a)>=(b)?(a):(b))

void FlushTop(struct IconEditor *ie);
void FlushBuffer(struct IconEditor *ie);

void CopyBuffer(struct IconEditor *ie)
{
	IGraphics->BltBitMap(ie->proj->bm[ie->state], 0, 0, ie->undobm, 0, 0, ie->proj->width, ie->proj->height, 0xC0, 0xFF, NULL);
}

int count=0;

void StoreOperation(struct IconEditor *ie, int mode, int16 mx, int16 my, ULONG color, int brushtype)
{
	struct Operation *op;
	
	op = (struct Operation *)ie->UndoBuffer.lh_Head;
	if (op->mode == mode && op->startx == mx && op->endx == mx && op->starty == my && op->endy == my && op->color == color && op->brushtype == brushtype)
	{
		return;
	}
	if ((op = IExec->AllocMem(sizeof(struct Operation), MEMF_SHARED|MEMF_CLEAR)) != NULL) {
		op->mode = mode;
		op->startx = op->endx = mx;
		op->starty = op->endy = my;
		op->color = color;
		op->brushtype = brushtype;
		op->checkpoint = FALSE;
		FlushTop(ie);
		IExec->AddHead(&ie->UndoBuffer, (struct Node *)op);
		ie->current = op;
		count++;
	}
}

void StoreCheckpoint(struct IconEditor *ie)
{
	struct Operation *op;

	if ((op = IExec->AllocMem(sizeof(struct Operation), MEMF_SHARED|MEMF_CLEAR)) != NULL) {
		op->checkpoint = TRUE;
		FlushTop(ie);
		IExec->AddHead(&ie->UndoBuffer, (struct Node *)op);
		ie->current = op;
		count++;
	}
}

void Redo(struct IconEditor *ie)
{
	struct Operation *op;
	int i=1;
	struct Brush brush;
	int x, y, mx, my;	

	if (ie->current == NULL) {
		if (IsListEmpty(&ie->UndoBuffer)) {
			//printf("List is empty. Nothing to Redo\n");
			return;
		}		
		ie->current = (struct Operation *)ie->UndoBuffer.lh_TailPred;
	}
	else if (ie->current == (struct Operation *)ie->UndoBuffer.lh_Head) {
		//printf("On top. Nothing to Redo\n");
		return;
	}
	else 
		ie->current = (struct Operation *)ie->current->node.ln_Pred;
	for (op = (struct Operation *)ie->current; (op != (struct Operation *)ie->UndoBuffer.lh_Head) && (!(op->checkpoint)); op = (struct Operation *)op->node.ln_Pred) {
		//printf("%d. Redoing (%d/%d)...\n", i, op->startx, op->starty);
		i++;
		SetupBrush(&brush, op->brushtype);
		mx = op->startx;
		my = op->starty;		
		if (op->mode == ID_FREEHAND)	{																
			for (y = brush.centery - (brush.brushsize / 2); y <= brush.centery + (brush.brushsize / 2); y++) {
				for (x = brush.centerx - (brush.brushsize / 2); x <= brush.centerx + (brush.brushsize / 2); x++) {												
					if (brush.brushdata[y][x]) {
						IP96->p96WritePixel(&ie->rp, mx + x - brush.centerx, my + y - brush.centery, op->color);
					}					
				}
			}
		}
		else if (op->mode == ID_CLEAR)
			IP96->p96RectFill(&ie->rp, 0, 0, 255, 255, 0x00000000);
	}
	ie->current = op;
}

void Undo(struct IconEditor *ie)
{
	struct Operation *op, *checkpoint;
	int i=1;
	struct Brush brush;
	int x, y, mx, my;

	if (ie->current == NULL) {
		//printf("Current not set.\n");
		return;
	}	
	IGraphics->BltBitMap(ie->undobm, 0, 0, ie->proj->bm[ie->state], 0, 0, 256, 256, 0xC0, 0xFF, NULL);
	/* Seeking previous checkpoint */
	checkpoint = (struct Operation *)ie->current->node.ln_Succ;
	while (checkpoint->node.ln_Succ != NULL)
	{
		if (checkpoint->checkpoint)
			break;
		checkpoint = (struct Operation *)checkpoint->node.ln_Succ;
	}
	/* checkpoint now points to last checkpoint or last node */	
	ie->current = (struct Operation *)checkpoint;
	if (ie->current->node.ln_Succ == NULL)
	{
		//printf("No operations to redo.\n");
		ie->current = NULL;
		return;
	}
	for (op = (struct Operation *)ie->UndoBuffer.lh_TailPred; op != ie->current; op = (struct Operation *)op->node.ln_Pred) {
		//printf("%d. Redoing (%d/%d)...\n", i, op->startx, op->starty);
		i++;
		SetupBrush(&brush, op->brushtype);
		mx = op->startx;
		my = op->starty;		
		if (op->mode == ID_FREEHAND)	{																
			for (y = brush.centery - (brush.brushsize / 2); y <= brush.centery + (brush.brushsize / 2); y++) {
				for (x = brush.centerx - (brush.brushsize / 2); x <= brush.centerx + (brush.brushsize / 2); x++) {												
					if (brush.brushdata[y][x]) {
						IP96->p96WritePixel(&ie->rp, mx + x - brush.centerx, my + y - brush.centery, op->color);
					}					
				}
			}
		}
		else if (op->mode == ID_CLEAR)
			IP96->p96RectFill(&ie->rp, 0, 0, 255, 255, 0x00000000);
	}
}

void FlushTop(struct IconEditor *ie)
{
	struct Node *node, *prev;

	//printf("Flushing top...\n");
	node = (struct Node *)ie->current;
	if (node == NULL) {
		FlushBuffer(ie);
		return;
	}
	prev = node->ln_Pred;
	while (prev->ln_Pred != NULL)
	{
		//printf("Removing entry...\n");
		IExec->Remove(node);
		IExec->FreeMem(node, sizeof(struct Operation));
		node = prev;
		prev = prev->ln_Pred;
	}	
}

void FlushBuffer(struct IconEditor *ie)
{
	struct Node *node, *next;
	struct Operation *op;
	int i;

	ie->current = NULL;
	//printf("Saved operations: %d\n", count);	
	node = ie->UndoBuffer.lh_Head;
	next = node->ln_Succ;
	i = 1;
	while (next != NULL) {
		op = (struct Operation *)node;
		/*
		if (op->checkpoint)
			printf("%d. Checkpoint\n", i);
		else
			printf("%d. Freeing operation node (%d/%d) - (%d/%d) %d $%X %d %d).\n", i, op->startx, op->starty, op->endx, op->endy, op->mode, op->color, op->brushtype, ID_FREEHAND);
		*/
		i++;
		IExec->Remove(node);
		IExec->FreeMem(node, sizeof(struct Operation));
		node = next;
		next = next->ln_Succ;
	}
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
				ie->started = TRUE;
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
					StoreOperation(ie, ID_FREEHAND, mx, my, color, ie->brush.type);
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
				for (y = ie->brush.centery - (ie->brush.brushsize / 2); y <= ie->brush.centery + (ie->brush.brushsize / 2); y++) {
					for (x = ie->brush.centerx - (ie->brush.brushsize / 2); x <= ie->brush.centerx + (ie->brush.brushsize / 2); x++) {
						color = IP96->p96ReadPixel(&ie->rp, mx + x - ie->brush.centerx, my + y - ie->brush.centery);
						if ((color & 0xFF000000) != 0) {
							color -= 0x01000000;
							IP96->p96WritePixel(&ie->rp, mx + x - ie->brush.centerx, my + y - ie->brush.centery, color);
							proj->alphamask[ie->state][(256 * (my + y - ie->brush.centery)) + mx + ie->brush.centerx]--;
						}
					}
				}
			}
			else if (ie->mode == ID_DECREASE_TRANSPARENCY) {
				for (y = ie->brush.centery - (ie->brush.brushsize / 2); y <= ie->brush.centery + (ie->brush.brushsize / 2); y++) {
					for (x = ie->brush.centerx - (ie->brush.brushsize / 2); x <= ie->brush.centerx + (ie->brush.brushsize / 2); x++) {										
						color = IP96->p96ReadPixel(&ie->rp, mx + x - ie->brush.centerx, my + y - ie->brush.centery);
						if ((color & 0xFF000000) != 0xFF000000) {
							color += 0x01000000;
							IP96->p96WritePixel(&ie->rp, mx + x - ie->brush.centerx, my + y - ie->brush.centery, color);
							proj->alphamask[ie->state][(256 * (my + y - ie->brush.centery)) + mx + ie->brush.centerx]++;
						}
					}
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
			mymsg = IExec->AllocMem(sizeof(struct Message), MEMF_SHARED|MEMF_CLEAR);
			IExec->PutMsg(ie->port, mymsg);
		}									
	}
	else {
		if (ie->mode == ID_FREEHAND) {
			if (ie->started) {			
				StoreCheckpoint(ie);
				ie->started = FALSE;
			}
		}
		else if (ie->started)	{
			ie->started = FALSE;
			if (ie->mode == ID_LINE) {												
				IGraphics->Move(&ie->rp, ie->startx, ie->starty);
				IGraphics->SetAPen(&ie->rp, ie->activepen);
				IGraphics->Draw(&ie->rp, ie->endx, ie->endy);
				mymsg = IExec->AllocMem(sizeof(struct Message), MEMF_SHARED|MEMF_CLEAR);
				IExec->PutMsg(ie->port, mymsg);
			}
		}
	}
}
