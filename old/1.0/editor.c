/*
	32-bit Icon Editor editor function
	
	Functions:
	
	struct IconEditor *InitEditor( int *error );
*/

#include <stdio.h>
#include <exec/types.h>
#include <workbench/workbench.h>
#include <exec/lists.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include "errors.h"
#include "editor.h"
#include "project_protos.h"
#include "brush_protos.h"

struct BitMap *friendbm;

/* InitEditor - allocs all neccessary resources and inits icon editor structure */

struct IconEditor *InitEditor(int *error)
{
	struct IconEditor *ie; /* Zmienna typu IconEditor */
	int i;
	
	*error = 0;	
	/* Allocate neccessary space in memory */
	if ((ie = IExec->AllocMem(sizeof(struct IconEditor), MEMF_PRIVATE|MEMF_CLEAR)) != NULL)	{
		/* Lock public screen */
		if ((ie->pubs = IIntuition->LockPubScreen(NULL)) != NULL) {
			/* Set friend bitmap */
			friendbm = ie->pubs->RastPort.BitMap;
			/* Set colormap */
			ie->cm = ie->pubs->ViewPort.ColorMap;
			/* Allocate auxilliary bitmap */
			if ((ie->tempbm = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, friendbm)) != NULL) {
				if ((ie->undobm = IGraphics->AllocBitMap(256, 256, 32, BMF_CLEAR, friendbm)) != NULL) {
					if ((ie->undoalpha = IExec->AllocMem(256 * 256, MEMF_PRIVATE | MEMF_CLEAR)) != NULL) {				
						if ((ie->tempalpha = IExec->AllocMem(256 * 256, MEMF_PRIVATE | MEMF_CLEAR)) != NULL) {
							/* Try to obtain pens from the screen */
							for (i = 0; i < COLORS; i++) {
								if ((ie->pens[i] = IGraphics->ObtainPen(ie->cm, -1, 0, 0, 0, PENF_EXCLUSIVE | PENF_NO_SETCOLOR)) == -1) {
									for (i--; i >= 0; i--)
										IGraphics->ReleasePen(ie->cm, ie->pens[i]);
									break;
								}				
							}
							/* Continue if all pens have been obtained */
							if (i == COLORS)
							{
								ie->activepen 	= ie->pens[0];	/* Set first obtained pen as the active pen */	
								ie->proj 		= SetDefProject(NULL, WBPROJECT); 	/* Set default project */
								IExec->NewList(&ie->UndoBuffer);
								CopyBuffer(ie);
								ie->type 		= WBPROJECT;		/* Set icon type */
								ie->scale 		= DEF_SCALE;		/* Set scale */					
								ie->port 		= IExec->CreateMsgPort();	/* Create special communication port */
								ie->appport		= IExec->CreateMsgPort();
								IGraphics->InitRastPort(&ie->rp);	/* Init special rastport */
								ie->state		= 0;						/* Set to normal icon state */
								ie->rp.BitMap 	= ie->proj->bm[0];				
								ie->mode 		= ID_FREEHAND;			/* Set draw mode */
								ie->alphamode 	= 0;				/* Disable alpha mode */
								ie->alpha 		= 255;				/* Set initial alpha value */
								SetupBrush(&ie->brush, 1);			/* Setup brush properties */
								return ie;
							}
							else
								*error = CANT_OBTAIN_PENS;
							IExec->FreeMem(ie->tempalpha, 256 * 256);
						}
						else
							*error = NOT_ENOUGH_MEM;
						IExec->FreeMem(ie->undoalpha, 256 * 256);
					}
					else
						*error = NOT_ENOUGH_MEM;
					IGraphics->FreeBitMap(ie->undobm);
				}
				else
					*error = CANT_ALLOC_BITMAP;
				IGraphics->FreeBitMap(ie->tempbm);
			}
			else
				*error = CANT_ALLOC_BITMAP;
			IIntuition->UnlockPubScreen(NULL, ie->pubs);
		}
		else
			*error = CANT_LOCK_PUB_SCREEN;
		IExec->FreeMem(ie, sizeof(struct IconEditor));
	}
	else
		*error = NOT_ENOUGH_MEM;
		
	return NULL;
}

void FreeEditor(struct IconEditor *ie)
{
	int i;
	struct Message *msg;
	
	/* Release pens */
	for (i = 0; i < COLORS; i++)
		IGraphics->ReleasePen(ie->cm, ie->pens[i]);
	/* Unlock public screen */
	IIntuition->UnlockPubScreen(NULL, ie->pubs);
	/* Free project */
	FreeProject(ie->proj);
	/* Delete connection port */
	while ((msg = IExec->GetMsg(ie->port)) != NULL)
		IExec->FreeMem(msg, sizeof(struct Message));
	IExec->DeleteMsgPort(ie->port);
	IExec->DeleteMsgPort(ie->appport);
	/* Free auxilliary bitmap */
	IGraphics->FreeBitMap(ie->tempbm);
	IGraphics->FreeBitMap(ie->undobm);
	IExec->FreeMem(ie->undoalpha, 256 * 256);
	IExec->FreeMem(ie->tempalpha, 256 * 256);
	/* Flush undo buffer */
	FlushBuffer(ie);
	//if (IsListEmpty(&ie->UndoBuffer))
	//	printf("List is empty.\n");
	/* Free memory for structure */
	IExec->FreeMem(ie, sizeof(struct IconEditor));
}
