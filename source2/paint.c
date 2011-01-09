
#include <stdlib.h>
#include <exec/types.h>
#include <gadgets/space.h>
#include <gadgets/colorwheel.h>
#include <proto/graphics.h>
#include <proto/Picasso96API.h>
#include <proto/intuition.h>
#include <proto/exec.h>
#include "editor.h"
#include "gui.h"
#include "gui_protos.h"
#include "paint_protos.h"

#define min(a,b) ((a<=b)?(a):(b))
#define max(a,b) ((a>=b)?(a):(b))
#define abs(a) ((a>=0)?(a):(-(a)))

BOOL checkpoint=FALSE;

void FreeHandTool(struct IconEditor *ie, uint32 mx, uint32 my, BOOL selected, struct IBox *box);
void PipetteTool(struct IconEditor *ie, uint32 mx, uint32 my, BOOL selected, struct IBox *box);
void LineTool(struct IconEditor *ie, uint32 mx, uint32 my, BOOL selected, struct IBox *box);

void (*toolsfuncs[3])(struct IconEditor *ie, uint32 mx, uint32 my, BOOL selected, struct IBox *box) = 
	{FreeHandTool, PipetteTool, LineTool};

struct Point
{
	int x, y;
	struct Point *next;
};

void CreateLine(struct Point *start, struct Point *end, int interval)
{
	struct Point *mid;

	if (interval < 1)
		return;	
	if (abs(end->x - start->x) <= interval && abs(end->y - start->y) <= interval)
		return;
	mid = malloc(sizeof(struct Point));
	mid->x = (start->x + end->x) / 2;
	mid->y = (start->y + end->y) / 2;
	start->next = mid;
	mid->next = end;
	CreateLine(start, mid, interval);
	CreateLine(mid, end, interval);
}

void PaintFunc(struct IconEditor *ie, uint32 mx, uint32 my, BOOL selected, struct IBox *box)
{
	uint32 triplet[3], color;

	if (mx >= 0 && mx < (box->Width / ie->scale) && my >= 0 && my < (box->Height / ie->scale)) {
		mx += ie->xoffset;
		my += ie->yoffset;
		if (mx >= 0 && mx < ie->proj->width && my >= 0 && my < ie->proj->height) {
			if (ie->mode == ID_FREEHAND && selected)
				toolsfuncs[0](ie, mx, my, selected, box);		
			else if (ie->mode == ID_PIPETTE && selected)
				toolsfuncs[1](ie, mx, my, selected, box);
			else if (ie->mode == ID_LINE)
				toolsfuncs[2](ie, mx, my, selected, box);
		}	
	}
	if (!selected) {
		if (ie->started) {
			if (ie->mode == ID_LINE) {			
				IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->activepen, 1, triplet);
				ie->red = triplet[0] >> 24;
				ie->green = triplet[1] >> 24;
				ie->blue = triplet[2] >> 24;
				color = (ie->alpha << 24) | (ie->red << 16) | (ie->green << 8) | (ie->blue);			
				StoreOperation(ie, ID_LINE, mx, my, color, ie->brush.type);			
			}		
			StoreCheckpoint(ie);
			ie->started = FALSE;
		}
	}		
}

void FreeHandTool(struct IconEditor *ie, uint32 mx, uint32 my, BOOL selected, struct IBox *box)
{
	uint32 triplet[3], color;
	uint32 x, y;

	ie->started = TRUE;
	ie->startx = ie->endx = mx;
	ie->starty = ie->endy = my;
	IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->activepen, 1, triplet);
	ie->red = triplet[0] >> 24;
	ie->green = triplet[1] >> 24;
	ie->blue = triplet[2] >> 24;
	color = (ie->alpha << 24) | (ie->red << 16) | (ie->green << 8) | (ie->blue);
	for (y = ie->brush.topedge; y <= ie->brush.bottomedge; y++) {
		for (x = ie->brush.leftedge; x <= ie->brush.rightedge; x++) {			
			if ((mx + x) < ie->proj->width && (my + y) < ie->proj->height && ie->brush.brushdata[y][x]) {
				if (ie->alphamode) {
					color = IP96->p96ReadPixel(&ie->rp, mx + x, my + y);
					color &= 0x00FFFFFF;
					color |= ie->alpha << 24;
				}
				IP96->p96WritePixel(&ie->rp, mx + x, my + y, color);
			}
		}
	}
	ScaleIconPart(ie, mx, my, ie->brush.brushsize, ie->brush.brushsize, TRUE);
	ScaleIconPart(ie, mx, my, ie->brush.brushsize, ie->brush.brushsize, FALSE);
	StoreOperation(ie, ID_FREEHAND, mx, my, color, ie->brush.type);
}

void FreeHandRedoTool(struct IconEditor *ie, struct Operation *op)
{
	uint32 color;
	uint32 x, y;
	struct Brush brush;	
	uint8 alpha;
	
	color = op->color;
	alpha = color >> 24;
	SetupBrush(&brush, op->brushtype);
	for (y = brush.topedge; y <= brush.bottomedge; y++) {
		for (x = brush.leftedge; x <= brush.rightedge; x++) {			
			if ((op->startx + x) < ie->proj->width && (op->starty + y) < ie->proj->height && brush.brushdata[y][x]) {
				if (ie->alphamode) {
					color = IP96->p96ReadPixel(&ie->rp, op->startx + x, op->starty + y);
					color &= 0x00FFFFFF;
					color |= alpha << 24;
				}
				IP96->p96WritePixel(&ie->rp, op->startx + x, op->starty + y, color);
			}
		}
	}	
}

void PipetteTool(struct IconEditor *ie, uint32 mx, uint32 my, BOOL selected, struct IBox *box)
{
	ULONG color;

	color = IP96->p96ReadPixel(&ie->rp, mx, my);
	ie->red = (color >> 16) & 0xFF;
	ie->green = (color >> 8) & 0xFF;
	ie->blue = color & 0xFF;
	ie->red = ((ie->red & 0xF0) << 24) | ((ie->red & 0xF) * 0x01111111);
	ie->green = ((ie->green & 0xF0) << 24) | ((ie->green & 0xF) * 0x01111111);
	ie->blue = ((ie->blue & 0xF0) << 24) | ((ie->blue & 0xF) * 0x01111111);
	IIntuition->SetGadgetAttrs(ie->gui->gad[GAD_COLORWHEEL], ie->gui->win, NULL, WHEEL_Red, ie->red, WHEEL_Green, ie->green, WHEEL_Blue, ie->blue, TAG_DONE);
}

void DrawLine(struct IconEditor *ie, BOOL temp)
{
	struct Point *start=malloc(sizeof(struct Point)), *end=malloc(sizeof(struct Point));
	struct Point *p, *next;
	uint32 triplet[3], color;	
	struct RastPort rp;
	uint32 x, y;

	IGraphics->GetRGB32(ie->pubs->ViewPort.ColorMap, ie->activepen, 1, triplet);
	ie->red = triplet[0] >> 24;
	ie->green = triplet[1] >> 24;
	ie->blue = triplet[2] >> 24;
	color = (ie->alpha << 24) | (ie->red << 16) | (ie->green << 8) | (ie->blue);

	IGraphics->InitRastPort(&rp);
	rp.BitMap = ie->tempbm;

	start->x = ie->startx;
	start->y = ie->starty;
	start->next = end;
	end->x = ie->endx;
	end->y = ie->endy;
	end->next = NULL;
	CreateLine(start, end, 1);
	p = start;	
	while (p != NULL)
	{
		for (y = ie->brush.topedge; y <= ie->brush.bottomedge; y++) {
			for (x = ie->brush.leftedge; x <= ie->brush.rightedge; x++) {			
				if ((p->x + x) < ie->proj->width && (p->x + y) < ie->proj->height && ie->brush.brushdata[y][x]) {
					if (temp || (ie->alphamode == 0)) {
						if (temp) {
							color = IP96->p96ReadPixel(&rp, p->x + x, p->y + y);
						}
						IP96->p96WritePixel(&ie->rp, p->x + x, p->y + y, color);
					}
					else {
						color = IP96->p96ReadPixel(&ie->rp, p->x + x, p->y + y);
						color &= 0x00FFFFFF;
						color |= ie->alpha << 24;
						IP96->p96WritePixel(&ie->rp, p->x + x, p->y + y, color);
					}
				}
			}
		}
		next = p->next;
		free(p);
		p = next;
	}
}

void LineTool(struct IconEditor *ie, uint32 mx, uint32 my, BOOL selected, struct IBox *box)
{
	uint32 top, left, right, bottom;
	uint32 triplet[3];
	uint32 color;
	
	if (selected) {
		if (!ie->started) {
			ie->started = TRUE;
			IGraphics->BltBitMap(ie->proj->bm[ie->state], 0, 0, ie->tempbm, 0, 0, 256, 256, 0xC0, 0xFF, NULL);
			ie->startx = ie->endx = mx;
			ie->starty = ie->endy = my;
		}
		else
			DrawLine(ie, TRUE);
		top = min(min(ie->starty, ie->endy), my);
		left = min(min(ie->startx, ie->endx), mx);
		right = max(max(ie->startx, ie->endx), mx) + ie->brush.brushsize - 1;
		bottom = max(max(ie->starty, ie->endy), my) + ie->brush.brushsize - 1;
		ie->endx = mx;
		ie->endy = my;
		DrawLine(ie, FALSE);
		ScaleIconPart(ie, left, top, right - left + 1, bottom - top + 1, TRUE);
		ScaleIconPart(ie, left, top, right - left + 1, bottom - top + 1, FALSE);	
	}	
}

void LineRedoTool(struct IconEditor *ie, struct Operation *op)
{
	struct Point *start=malloc(sizeof(struct Point)), *end=malloc(sizeof(struct Point));
	struct Point *p, *next;
	uint32 color;	
	uint32 x, y;
	struct Brush brush;
	uint8 alpha;
	
	SetupBrush(&brush, op->brushtype);	
	color = op->color;
	alpha = color >> 24;

	start->x = op->startx;
	start->y = op->starty;
	start->next = end;
	end->x = op->endx;
	end->y = op->endy;
	end->next = NULL;
	CreateLine(start, end, 1);
	p = start;	
	while (p != NULL)
	{
		for (y = brush.topedge; y <= brush.bottomedge; y++) {
			for (x = brush.leftedge; x <= brush.rightedge; x++) {			
				if ((p->x + x) < ie->proj->width && (p->x + y) < ie->proj->height && ie->brush.brushdata[y][x]) {
					if (ie->alphamode) {
						color = IP96->p96ReadPixel(&ie->rp, p->x + x, p->y + y);
						color &= 0x00FFFFFF;
						color |= alpha << 24;
					}
					IP96->p96WritePixel(&ie->rp, p->x + x, p->y + y, color);
				}
			}
		}
		next = p->next;
		free(p);
		p = next;
	}
}

void CopyBuffer(struct IconEditor *ie)
{
	IGraphics->BltBitMap(ie->proj->bm[ie->state], 0, 0, ie->undobm, 0, 0, 256, 256, 0xC0, 0xFF, NULL);
	//IExec->CopyMem(ie->proj->alphamask[ie->state], ie->undoalpha, 256 * 256);
}

void StoreOperation(struct IconEditor *ie, int mode, int16 mx, int16 my, ULONG color, int brushtype)
{
	struct Operation *op;
	
	op = (struct Operation *)ie->UndoBuffer.lh_Head;
	if (op->mode == mode && op->startx == ie->startx && op->endx == ie->endx && op->starty == ie->starty && op->endy == ie->endy && op->color == color && op->brushtype == brushtype)
	{
		return;
	}
	if ((op = IExec->AllocMem(sizeof(struct Operation), MEMF_SHARED|MEMF_CLEAR)) != NULL) {
		op->mode 		= mode;
		op->startx 		= ie->startx;
		op->endx 		= ie->endx;
		op->starty 		= ie->starty;
		op->endy 		= ie->endy;
		op->color 		= color;
		op->brushtype 	= brushtype;
		op->checkpoint = FALSE;
		FlushTop(ie);
		IExec->AddHead(&ie->UndoBuffer, (struct Node *)op);
		ie->current = op;		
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
	}
}

void Redo(struct IconEditor *ie)
{
	struct Operation *op;
	struct Project *proj=ie->proj;

	if (ie->current == NULL) {
		if (IsListEmpty(&ie->UndoBuffer)) {
			return;
		}		
		ie->current = (struct Operation *)ie->UndoBuffer.lh_TailPred;
	}
	else if (ie->current == (struct Operation *)ie->UndoBuffer.lh_Head) {
		return;
	}
	else 
		ie->current = (struct Operation *)ie->current->node.ln_Pred;
	for (op = (struct Operation *)ie->current; (op != (struct Operation *)ie->UndoBuffer.lh_Head) && (!(op->checkpoint)); op = (struct Operation *)op->node.ln_Pred) {
		if (op->mode == ID_FREEHAND) {
			FreeHandRedoTool(ie, op);
		}
		else if (op->mode == ID_CLEAR)
			IP96->p96RectFill(&ie->rp, 0, 0, 255, 255, 0x00000000);
		else if (op->mode == ID_LINE) {
			LineRedoTool(ie, op);
		}
	}
	ie->current = op;
}

void Undo(struct IconEditor *ie)
{
	struct Operation *op, *checkpoint;
	struct Project *proj=ie->proj;

	if (ie->current == NULL) {
		return;
	}	
	IGraphics->BltBitMap(ie->undobm, 0, 0, ie->proj->bm[ie->state], 0, 0, 256, 256, 0xC0, 0xFF, NULL);
	//IExec->CopyMem(ie->undoalpha, ie->proj->alphamask[ie->state], 256 * 256);
	/* Seeking previous checkpoint */
	checkpoint = (struct Operation *)ie->current->node.ln_Succ;
	while (checkpoint->node.ln_Succ != NULL) {
		if (checkpoint->checkpoint)
			break;
		checkpoint = (struct Operation *)checkpoint->node.ln_Succ;
	}
	/* checkpoint now points to last checkpoint or last node */	
	ie->current = (struct Operation *)checkpoint;
	if (ie->current->node.ln_Succ == NULL) {		
		ie->current = NULL;
		return;
	}
	for (op = (struct Operation *)ie->UndoBuffer.lh_TailPred; op != ie->current; op = (struct Operation *)op->node.ln_Pred) {		
		if (op->mode == ID_FREEHAND) {
			FreeHandRedoTool(ie, op);
		}
		else if (op->mode == ID_CLEAR)
			IP96->p96RectFill(&ie->rp, 0, 0, 255, 255, 0x00000000);
		else if (op->mode == ID_LINE) {
			LineRedoTool(ie, op);			
		}
	}
}

void FlushTop(struct IconEditor *ie)
{
	struct Node *node, *prev;

	node = (struct Node *)ie->current;
	if (node == NULL) {
		FlushBuffer(ie);
		return;
	}
	prev = node->ln_Pred;
	while (prev->ln_Pred != NULL)
	{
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

	ie->current = NULL;
	node = ie->UndoBuffer.lh_Head;
	next = node->ln_Succ;	
	while (next != NULL) {
		op = (struct Operation *)node;
		IExec->Remove(node);
		IExec->FreeMem(node, sizeof(struct Operation));
		node = next;
		next = next->ln_Succ;
	}
}

void MoveLeft(struct IconEditor *ie)
{
	int i;

	IGraphics->BltBitMap(ie->proj->bm[ie->state], 1, 0, ie->proj->bm[ie->state], 0, 0, 255, 256, 0xC0, 0xFF, NULL);
	for (i = 0; i < 256; i++)
		IP96->p96WritePixel(&ie->rp, 255, i, 0x00000000);
}

void MoveRight(struct IconEditor *ie)
{
	int i;
	
	IGraphics->BltBitMap(ie->proj->bm[ie->state], 0, 0, ie->proj->bm[ie->state], 1, 0, 255, 256, 0xC0, 0xFF, NULL);
	for (i = 0; i < 256; i++)
		IP96->p96WritePixel(&ie->rp, 0, i, 0x00000000);
}

void MoveUp(struct IconEditor *ie)
{
	int i;
	
	IGraphics->BltBitMap(ie->proj->bm[ie->state], 0, 1, ie->proj->bm[ie->state], 0, 0, 256, 255, 0xC0, 0xFF, NULL);
	for (i = 0; i < 256; i++)
		IP96->p96WritePixel(&ie->rp, i, 255, 0x00000000);
}

void MoveDown(struct IconEditor *ie)
{
	int i;
	
	IGraphics->BltBitMap(ie->proj->bm[ie->state], 0, 0, ie->proj->bm[ie->state], 0, 1, 256, 255, 0xC0, 0xFF, NULL);
	for (i = 0; i < 256; i++)
		IP96->p96WritePixel(&ie->rp, i, 0, 0x00000000);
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
	if (right < 31)
		right = 31;
	if (bottom < 31)
		bottom = 31;
	ie->proj->width = right + 1;
	ie->proj->height = bottom + 1;
}
