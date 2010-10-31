
/*
** 32-bit Icon Editor
**
** screen.cpp
*/

// Defines

#define ALL_REACTION_CLASSES

// Includes

#include <stdio.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <intuition/intuition.h>
#include <intuition/gui.h>
#include <classes/window.h>
#include <libraries/asl.h>
#include <libraries/gadtools.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/asl.h>
#include "config.h"

// Global variables

struct Screen	*g_screen = NULL;		// Global screen
struct BitMap	*g_friendBM = NULL;	// Friend bitmap
Object			*g_backwindowobj = NULL;	// Backdrop window object
struct Window	*g_backwindow = NULL;		// Backdrop window structure

char g_scrtitle[]="BitMapTool v0.1";	// Screen's name

struct NewMenu g_mymenu[]=	// Main menu
{
	{NM_TITLE, (char *)"Project", 0, 0, 0, 0},
	{NM_ITEM,  (char *)"New Image", 0, 0, 0, 0},
	{NM_ITEM,  (char *)"Load Image", 0, 0, 0, 0},
	{NM_ITEM,  (char *)"Save Image", 0, 0, 0, 0},
	{NM_ITEM,  NM_BARLABEL, 0, 0, 0, 0},
	{NM_ITEM,  (char *)"Quit", 0, 0, 0, 0},
	{NM_END}
};

struct TagItem g_scrtags[]=
{
	SA_Left,		0,
	SA_Top,			0,
	SA_Width,		0, 
	SA_Height,		0, 
	SA_Depth,		0,
	SA_DisplayID,	0,
	SA_Title,		(ULONG)g_scrtitle,
	SA_Draggable,	FALSE,
	SA_SharePens,	TRUE,
	SA_Pens,		~0,
	SA_LikeWorkbench,	TRUE,
	TAG_DONE
};

struct TagItem g_guiattrstags[]=
{
	GUIA_SizeGadgetWidth,	16,
	GUIA_SizeGadgetHeight,	16,
	GUIA_WindowBarGadgetSize,	16,
    TAG_DONE
};

struct TagItem aslreqtags[]=
{
	ASLSM_TitleText,	(ULONG)"Select BitMapTool Screen Mode",
	ASLSM_InitialDisplayWidth,	640,
	ASLSM_InitialDisplayHeight,	480,
	ASLSM_InitialDisplayDepth,	32,
	ASLSM_MinDepth,				24,
	ASLSM_MaxDepth,				32,
	TAG_DONE
};

struct TagItem bestmodetags[]=
{
	BIDTAG_SourceID,		0,
	BIDTAG_NominalWidth,	0,
	BIDTAG_NominalHeight,	0,
	BIDTAG_Depth,			0,
	TAG_DONE
};

// openDisplay - opens screen with given attributes

BOOL openDisplay( ULONG width, ULONG height, ULONG depth, ULONG modeID )
{
	struct DrawInfo *dri;

	g_scrtags[2].ti_Data = width;
	g_scrtags[3].ti_Data = height;
	g_scrtags[4].ti_Data = depth;
	g_scrtags[5].ti_Data = modeID;	
	if ((g_screen = IIntuition->OpenScreenTagList( NULL, g_scrtags )) != NULL)
	{
	/*
		if (dri = IIntuition->GetScreenDrawInfo( g_screen ))
		{
			IIntuition->SetGUIAttrsA( NULL, dri, g_guiattrstags );          
			IIntuition->FreeScreenDrawInfo(g_screen, dri);
		}
	*/
		g_friendBM = g_screen->RastPort.BitMap;
		printf( "Screen opened: %d/%d/%d Mode: $%X\n", width, height, depth, modeID );
		if ((g_backwindowobj = WindowObject,
			WA_Left,		0,
			WA_Top,			g_screen->BarHeight,
			WA_Width,		width,
			WA_Height,		height - g_screen->BarHeight,
			WA_Backdrop,	TRUE,
			WA_Borderless,	TRUE,
			WA_Activate,	TRUE,
			WINDOW_NewMenu,	g_mymenu,
			WA_IDCMP,		IDCMP_MENUPICK,
			WA_CustomScreen,	g_screen,
		EndWindow) != NULL)
		{
			if ((g_backwindow = (struct Window *)RA_OpenWindow( g_backwindowobj )) != NULL)
				return TRUE;
			IIntuition->DisposeObject(g_backwindowobj);
		}
		IIntuition->CloseScreen(g_screen);
	}
	else
		printf("Unable to open Screen.\n");
	return FALSE;
}

// closeDisplay - closes screen

VOID closeDisplay()
{
	if (g_backwindowobj != NULL)
		IIntuition->DisposeObject( g_backwindowobj );
	if (g_screen != NULL)
		IIntuition->CloseScreen( g_screen );
}

// getScreenMode - gets screen mode and writes into configuration

BOOL getScreenMode( struct Config *config )
{
	struct ScreenModeRequester *smr;
	BOOL result=FALSE;
	ULONG mymode;

	if ((smr = (struct ScreenModeRequester *)IAsl->AllocAslRequest( ASL_ScreenModeRequest, NULL )) != NULL)
	{
		if (IAsl->AslRequest( smr, aslreqtags ) != NULL)
		{
			bestmodetags[0].ti_Data = smr->sm_DisplayID;
			bestmodetags[1].ti_Data = smr->sm_DisplayWidth;
			bestmodetags[2].ti_Data = smr->sm_DisplayHeight;
			bestmodetags[3].ti_Data = 32;
			mymode = IGraphics->BestModeIDA( bestmodetags );
			if (mymode == INVALID_ID)
				mymode = smr->sm_DisplayID;
			config->DisplayID   = mymode;
 			config->ScreenWidth = smr->sm_DisplayWidth;
 			config->ScreenHeight = smr->sm_DisplayHeight;
 			config->ScreenDepth = smr->sm_DisplayDepth;
 			result = TRUE;
 		}
 		else
 			printf("Error: Unable to AslRequest()\n");
 		IAsl->FreeAslRequest(smr);
 	}
 	else
 		printf("Error: Unable to AllocAslRequest()\n");
 	return result;
}
