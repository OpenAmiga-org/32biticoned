
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <gadgets/slider.h>
#include <libraries/picasso96.h>
#include <proto/graphics.h>
#include <proto/Picasso96API.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include "editor.h"
#include "gui.h"

#define min(a,b) ((a)<=(b)?(a):(b))
#define max(a,b) ((a)>=(b)?(a):(b))
#define abs(a) ((a)>=0?(a):-(a))

#define FORCE_ALPHA	1
#define SET_ALPHA	2
#define WRITE_NORMAL	4

void FlushTop(struct IconEditor *ie);
void FlushBuffer(struct IconEditor *ie);
void DrawLine(struct IconEditor *ie, int16 x1, int16 y1, int16 x2, int16 y2, int forcealpha, int brushtype);

int sign(int a)
{
	if (a == 0)
		return 0;
	else if (a > 0)
		return 1;
	else
		return -1;
}

void CopyBuffer(struct IconEditor *ie)
{
	IGraphics->BltBitMap(ie->proj->bm[ie->state], 0, 0, ie->undobm, 0, 0, 256, 256, 0xC0, 0xFF, NULL);
	IExec->CopyMem(ie->proj->alphamask[ie->state], ie->undoalpha, 256 * 256);
}

int count=0;

void StoreOperation(struct IconEditor *ie, int mode, int16 mx, int16 my, ULONG color, int brushtype)
{
	struct Operation *op;
	
	op = (struct Operation *)ie->UndoBuffer.lh_Head;
	if (op->mode == mode && op->startx == ie->startx && op->endx == ie->endx && op->starty == ie->starty && op->endy == ie->endy && op->color == color && op->brushtype == brushtype)
	{
		return;
	}
	if ((op = IExec->AllocMem(sizeof(struct Operation), MEMF_SHARED|MEMF_CLEAR)) != NULL) {
		op->mode = mode;
		op->startx = ie->startx;
		op->endx = ie->endx;
		op->starty = ie->starty;
		op->endy = ie->endy;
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
	struct Project *proj=ie->proj;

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
		//printf("%d. Redoing (%d/%d)-(%d/%d)...\n", i, op->startx, op->starty, op->endx, op->endy);
		i++;
		SetupBrush(&brush, op->brushtype);
		mx = op->startx;
		my = op->starty;		
		if (op->mode == ID_FREEHAND) {
			for (y = brush.centery - (brush.brushsize / 2); y <= brush.centery + (brush.brushsize / 2); y++) {
				for (x = brush.centerx - (brush.brushsize / 2); x <= brush.centerx + (brush.brushsize / 2); x++) {												
					if (brush.brushdata[y][x]) {
						IP96->p96WritePixel(&ie->rp, mx + x - brush.centerx, my + y - brush.centery, op->color);
						proj->alphamask[ie->state][(256 * (my + y - ie->brush.centery)) + mx + x - ie->brush.centerx] = op->color >> 24;
					}					
				}
			}
		}
		else if (op->mode == ID_CLEAR)
			IP96->p96RectFill(&ie->rp, 0, 0, 255, 255, 0x00000000);
		else if (op->mode == ID_LINE)
		{
			ie->red = (op->color >> 16) & 0xFF;
			ie->green = (op->color >> 8) & 0xFF;
			ie->blue = op->color & 0xFF;
			ie->alpha = op->color >> 24;
			DrawLine(ie, op->startx, op->starty, op->endx, op->endy, ie->alphamode?FORCE_ALPHA|SET_ALPHA:WRITE_NORMAL|SET_ALPHA, op->brushtype);
		}
	}
	ie->current = op;
}

void Undo(struct IconEditor *ie)
{
	struct Operation *op, *checkpoint;
	int i=1;
	struct Brush brush;
	int x, y, mx, my;
	struct Project *proj=ie->proj;

	if (ie->current == NULL) {
		//printf("Current not set.\n");
		return;
	}	
	IGraphics->BltBitMap(ie->undobm, 0, 0, ie->proj->bm[ie->state], 0, 0, 256, 256, 0xC0, 0xFF, NULL);
	IExec->CopyMem(ie->undoalpha, ie->proj->alphamask[ie->state], 256 * 256);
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
						proj->alphamask[ie->state][(256 * (my + y - ie->brush.centery)) + mx + x - ie->brush.centerx] = op->color >> 24;
					}					
				}
			}
		}
		else if (op->mode == ID_CLEAR)
			IP96->p96RectFill(&ie->rp, 0, 0, 255, 255, 0x00000000);
		else if (op->mode == ID_LINE)
		{
			ie->red = (op->color >> 16) & 0xFF;
			ie->green = (op->color >> 8) & 0xFF;
			ie->blue = op->color & 0xFF;
			ie->alpha = op->color >> 24;
			DrawLine(ie, op->startx, op->starty, op->endx, op->endy, ie->alphamode?FORCE_ALPHA|SET_ALPHA:WRITE_NORMAL|SET_ALPHA, op->brushtype);
		}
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

struct Point
{
	int x, y;
	struct Point *next;
};

void CreateLine(struct Point *start, struct Point *end)
{
	struct Point *mid;
	
	if (abs(end->x - start->x) <= 1 && abs(end->y - start->y) <= 1)
		return;
	mid = malloc(sizeof(struct Point));
	mid->x = (start->x + end->x) / 2;
	mid->y = (start->y + end->y) / 2;
	start->next = mid;
	mid->next = end;
	CreateLine(start, mid);
	CreateLine(mid, end);
}

void DrawLine(struct IconEditor *ie, int16 x1, int16 y1, int16 x2, int16 y2, int forcealpha, int brushtype)
{
	struct Point *start, *end, *p, *next;
	int x, y;
	ULONG color;
	struct Brush brush;
	
	SetupBrush(&brush, brushtype);
	
	start = malloc(sizeof(struct Point));
	end = malloc(sizeof(struct Point));
	start->x = x1;
	start->y = y1;
	start->next = end;
	end->x = x2;
	end->y = y2;
	end->next = NULL;
	
	CreateLine(start, end);
	p = start;	
	while (p != NULL)
	{		
		for (y = - (brush.brushsize / 2); y <= (brush.brushsize / 2); y++) {
			for (x = - (brush.brushsize / 2); x <= (brush.brushsize / 2); x++) {								
				if (brush.brushdata[y + brush.centery][x + brush.centerx]) {
					if (forcealpha & WRITE_NORMAL) {
						color = (ie->alpha << 24) | (ie->red << 16) | (ie->green << 8) | (ie->blue);
						IP96->p96WritePixel(&ie->rp, (int)x + p->x, (int)y + p->y, color);
					}
					else if (forcealpha & FORCE_ALPHA) {
						color = IP96->p96ReadPixel(&ie->rp, (int)x + p->x, (int)y + p->y);
						color &= 0x00FFFFFF;
						color |= ie->alpha << 24;
						IP96->p96WritePixel(&ie->rp, (int)x + p->x, (int)y + p->y, color);
					}
					if (forcealpha & SET_ALPHA)
						ie->proj->alphamask[ie->state][(256 * ((int)y + p->y)) + (int)x + p->x] = ie->alpha;
				}
			}
		}
		next = p->next;
		free(p);
		p = next;
	}	
}

void DrawLine2(struct IconEditor *ie, int16 x1, int16 y1, int16 x2, int16 y2, int forcealpha)
{
	float factor;
	int i;
	ULONG color;
	float x, y, maxy;
	int factorx;
	
	if ((x1-x2) != 0) {
		factor = (float)(y2-y1)/abs(x1-x2);
		y = y1;
		factorx = sign(x2-x1);
		x = x1;		
		for (i = 0; i <= abs(x1-x2); i++) {
			if (factor > 0) {
				maxy = min(y2 + factor, y + factor);
				if (factor > 1)
					y = (float)ceil(y);				
				while (y < maxy) {
					if (forcealpha & WRITE_NORMAL) {
						color = (ie->alpha << 24) | (ie->red << 16) | (ie->green << 8) | (ie->blue);
						IP96->p96WritePixel(&ie->rp, (int)x, (int)y, color);
					}
					else if (forcealpha & FORCE_ALPHA) {
						color = IP96->p96ReadPixel(&ie->rp, (int)x, (int)y);
						color &= 0x00FFFFFF;
						color |= ie->alpha << 24;
						IP96->p96WritePixel(&ie->rp, (int)x, (int)y, color);
					}
					if (forcealpha & SET_ALPHA)
						ie->proj->alphamask[ie->state][(256 * (int)y) + (int)x] = ie->alpha;					
					y++;
				}
				y = maxy;	
			} 
			else if (factor < 0) {
				maxy = max(y2 - factor, y + factor);
				if (factor < -1)
					y = (float)floor(y);				
				while (y > maxy) {
					if (forcealpha & WRITE_NORMAL) {
						color = (ie->alpha << 24) | (ie->red << 16) | (ie->green << 8) | (ie->blue);
						IP96->p96WritePixel(&ie->rp, (int)x, (int)y, color);
					}
					else if (forcealpha & FORCE_ALPHA) {
						color = IP96->p96ReadPixel(&ie->rp, (int)x, (int)y);
						color &= 0x00FFFFFF;
						color |= ie->alpha << 24;
						IP96->p96WritePixel(&ie->rp, (int)x, (int)y, color);
					}
					if (forcealpha & SET_ALPHA)
						ie->proj->alphamask[ie->state][(256 * (int)y) + (int)x] = ie->alpha;					
					y--;
				}		
				y = maxy;
			}
			else {
				if (forcealpha & WRITE_NORMAL) {
					color = (ie->alpha << 24) | (ie->red << 16) | (ie->green << 8) | (ie->blue);
					IP96->p96WritePixel(&ie->rp, (int)x, (int)y, color);
				}
				else if (forcealpha & FORCE_ALPHA) {
					color = IP96->p96ReadPixel(&ie->rp, (int)x, (int)y);
					color &= 0x00FFFFFF;
					color |= ie->alpha << 24;
					IP96->p96WritePixel(&ie->rp, (int)x, (int)y, color);
				}
				if (forcealpha & SET_ALPHA)
					ie->proj->alphamask[ie->state][(256 * (int)y) + (int)x] = ie->alpha;
			}
			x += factorx;
		}
	}
	else {
		x = x1;
		y = min(y1,y2);
		for (i = 0; i <= abs(y1-y2); i++) {
			if (forcealpha & WRITE_NORMAL) {
				color = (ie->alpha << 24) | (ie->red << 16) | (ie->green << 8) | (ie->blue);
				IP96->p96WritePixel(&ie->rp, (int)x, (int)y, color);
			}
			else if (forcealpha & FORCE_ALPHA) {
				color = IP96->p96ReadPixel(&ie->rp, (int)x, (int)y);
				color &= 0x00FFFFFF;
				color |= ie->alpha << 24;
				IP96->p96WritePixel(&ie->rp, (int)x, (int)y, color);
			}
			if (forcealpha & SET_ALPHA)
				ie->proj->alphamask[ie->state][(256 * (int)y) + (int)x] = ie->alpha;
			y++;
		}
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
					/*
					IGraphics->Move(&ie->rp, ie->startx, ie->starty);
					IGraphics->SetAPen(&ie->rp, ie->activepen);
					IGraphics->Draw(&ie->rp, mx, my);
					*/
					DrawLine(ie, ie->startx, ie->starty, mx, my, WRITE_NORMAL, ie->brush.type);
					ie->endx = mx;
					ie->endy = my;
				}
				else {
					if (!ie->started) {
						IExec->CopyMem(ie->proj->alphamask[ie->state], ie->tempalpha, 256 * 256);
						ie->startx = ie->endx = mx;
						ie->starty = ie->endy = my;
						ie->started = TRUE;
					}
					else
						IExec->CopyMem(ie->tempalpha, ie->proj->alphamask[ie->state], 256 * 256);
					DrawLine(ie, ie->startx, ie->starty, mx, my, SET_ALPHA, ie->brush.type);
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
					ie->startx = ie->endx = mx;
					ie->starty = ie->endy = my;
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
					ie->startx = ie->endx = mx;
					ie->starty = ie->endy = my;
					StoreOperation(ie, ID_FREEHAND, mx, my, color, ie->brush.type);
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
			else if (ie->mode == ID_PIPETTE)
			{
				color = IP96->p96ReadPixel(&ie->rp, mx, my);
				ie->blue = color & 0xFF;
				ie->green = (color >> 8) & 0xFF;
				ie->red = (color >> 16) & 0xFF;			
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
			/*
				IGraphics->Move(&ie->rp, ie->startx, ie->starty);
				IGraphics->SetAPen(&ie->rp, ie->activepen);
				IGraphics->Draw(&ie->rp, ie->endx, ie->endy);
			*/
				if (ie->alphamode)
					DrawLine(ie, ie->startx, ie->starty, ie->endx, ie->endy, FORCE_ALPHA | SET_ALPHA, ie->brush.type);
				else
					DrawLine(ie, ie->startx, ie->starty, ie->endx, ie->endy, WRITE_NORMAL | SET_ALPHA, ie->brush.type);
				IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->activepen, 1, triplet);
				ie->red = triplet[0] >> 24;
				ie->green = triplet[1] >> 24;
				ie->blue = triplet[2] >> 24;
				color = (ie->alpha << 24) | (ie->red << 16) | (ie->green << 8) | (ie->blue);
				StoreOperation(ie, ID_LINE, ie->startx, ie->starty, color, ie->brush.type);
				StoreCheckpoint(ie);
				mymsg = IExec->AllocMem(sizeof(struct Message), MEMF_SHARED|MEMF_CLEAR);
				IExec->PutMsg(ie->port, mymsg);				
			}
		}
	}
}

void MoveLeft(struct IconEditor *ie)
{
	UBYTE *mem=IExec->AllocMem(256 * 256, MEMF_PRIVATE|MEMF_CLEAR);
	int i;

	IGraphics->BltBitMap(ie->proj->bm[ie->state], 1, 0, ie->proj->bm[ie->state], 0, 0, 255, 256, 0xC0, 0xFF, NULL);
	for (i = 0; i < 256; i++)
		IP96->p96WritePixel(&ie->rp, 255, i, 0x00000000);
	IExec->CopyMem(ie->proj->alphamask[ie->state] + 1, mem, ((256 - 0) * 256) - 1);
	IExec->CopyMem(mem, ie->proj->alphamask[ie->state], ((256 - 0) * 256) - 1);
	IExec->FreeMem(mem, 256 * 256);
}

void MoveRight(struct IconEditor *ie)
{
	UBYTE *mem=IExec->AllocMem(256 * 256, MEMF_PRIVATE|MEMF_CLEAR);
	int i;
	
	IGraphics->BltBitMap(ie->proj->bm[ie->state], 0, 0, ie->proj->bm[ie->state], 1, 0, 255, 256, 0xC0, 0xFF, NULL);
	for (i = 0; i < 256; i++)
		IP96->p96WritePixel(&ie->rp, 0, i, 0x00000000);
	IExec->CopyMem(ie->proj->alphamask[ie->state], mem + 1, ((256 - 0) * 256) - 1);		
	IExec->CopyMem(mem, ie->proj->alphamask[ie->state], ((256 - 0) * 256) - 1);
	IExec->FreeMem(mem, 256 * 256);
}

void MoveUp(struct IconEditor *ie)
{
	UBYTE *mem=IExec->AllocMem(256 * 256, MEMF_PRIVATE|MEMF_CLEAR);
	int i;
	
	IGraphics->BltBitMap(ie->proj->bm[ie->state], 0, 1, ie->proj->bm[ie->state], 0, 0, 256, 255, 0xC0, 0xFF, NULL);
	for (i = 0; i < 256; i++)
		IP96->p96WritePixel(&ie->rp, i, 255, 0x00000000);
	IExec->CopyMem(ie->proj->alphamask[ie->state] + 256, mem, ((256 - 1) * 256) - 0);
	IExec->CopyMem(mem, ie->proj->alphamask[ie->state], ((256 - 1) * 256) - 0);
	IExec->FreeMem(mem, 256 * 256);
}

void MoveDown(struct IconEditor *ie)
{
	UBYTE *mem=IExec->AllocMem(256 * 256, MEMF_PRIVATE|MEMF_CLEAR);
	int i;
	
	IGraphics->BltBitMap(ie->proj->bm[ie->state], 0, 0, ie->proj->bm[ie->state], 0, 1, 256, 255, 0xC0, 0xFF, NULL);
	for (i = 0; i < 256; i++)
		IP96->p96WritePixel(&ie->rp, i, 0, 0x00000000);
	IExec->CopyMem(ie->proj->alphamask[ie->state], mem + 256, ((256 - 1) * 256) - 0);
	IExec->CopyMem(mem, ie->proj->alphamask[ie->state], ((256 - 1) * 256) - 0);
	IExec->FreeMem(mem, 256 * 256);
}

void MoveTopLeft(struct IconEditor *ie)
{
	int x, y, left, top;

	/* Seek for Top */	
	for (y = 0; y < ie->proj->height; y++)
		for (x = 0; x < ie->proj->width; x++)
			if (IP96->p96ReadPixel(&ie->rp, x, y) != 0)
				goto found1;
	return;
	found1:
	top = y;
	for (x = 0; x < ie->proj->width; x++)
		for (y = 0; y < ie->proj->height; y++)
			if (IP96->p96ReadPixel(&ie->rp, x, y) != 0)
				goto found2;
	return;
	found2:
	left = x;
	IGraphics->BltBitMap(ie->proj->bm[ie->state], left, top, ie->proj->bm[ie->state], 0, 0, 256 - left, 256 - top, 0xC0, 0xFF, NULL);
	IExec->CopyMem(ie->proj->alphamask[ie->state] + (top * 256) + left, ie->proj->alphamask[ie->state], ((256 - top) * 256) - left);
}

void MinimizeSketchboard(struct IconEditor *ie)
{
	int x, y, right, bottom;

	/* Seek for Bottom */	
	for (y = ie->proj->height - 1; y >= 0; y--)
		for (x = ie->proj->width - 1; x >= 0; x--)
			if (IP96->p96ReadPixel(&ie->rp, x, y) != 0)
				goto found1;
	ie->proj->width = ie->proj->height = 32;
	return;
	found1:
	bottom = y;
	for (x = ie->proj->width - 1; x >= 0; x--)
		for (y = ie->proj->height - 1; y >= 0; y--)
			if (IP96->p96ReadPixel(&ie->rp, x, y) != 0)
				goto found2;
	ie->proj->width = ie->proj->height = 32;
	return;
	found2:
	right = x;
	ie->proj->width = right + 1;
	ie->proj->height = bottom + 1;
}
