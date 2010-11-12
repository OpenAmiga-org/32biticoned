
#include <stdio.h>
#include <intuition/intuition.h>
#include <intuition/classes.h>
#include <classes/window.h>
#include <reaction/reaction_macros.h>
#include <gadgets/space.h>
#include <gadgets/layout.h>
#include <workbench/icon.h>
#include <proto/window.h>
#include <proto/intuition.h>
#include <proto/exec.h>
#include <proto/space.h>
#include <proto/layout.h>
#include <proto/graphics.h>
#include <proto/icon.h>
#include "env.h"

ULONG previewfunc( struct Hook *hook, APTR space, struct gpRender *msg );
ULONG previewfunc2( struct Hook *hook, APTR space, struct gpRender *msg );
ULONG editfunc( struct Hook *hook, APTR space, struct gpRender *msg );
struct BitMap *GetScaledBitMap( struct BitMap *bm, struct IBox *box, int xoffset, int yoffset, int scale );

void Preview( CProject *proj, struct RastPort *rp, struct IBox *box, int state );

struct Hook previewhook={{NULL, NULL}, (ULONG (*)())previewfunc, NULL, NULL};
struct Hook previewhook2={{NULL, NULL}, (ULONG (*)())previewfunc2, NULL, NULL};
struct Hook edithook={{NULL, NULL}, (ULONG (*)())editfunc, NULL, NULL};

ULONG previewfunc( struct Hook *hook, APTR space, struct gpRender *msg )
{
	struct RastPort *rp=msg->gpr_RPort;
	struct IBox *box;
	CProject *proj;
	
	if ((proj = (CProject *)hook->h_Data) != NULL)
	{	
		IIntuition->GetAttr( SPACE_AreaBox, (Object *)space, (uint32 *)&box );
		Preview( proj, rp, box, IDS_NORMAL );
	}
	return 0;
}
	
ULONG previewfunc2( struct Hook *hook, APTR space, struct gpRender *msg )
{
	struct RastPort *rp=msg->gpr_RPort;
	struct IBox *box;
	CProject *proj;
	
	if ((proj = (CProject *)hook->h_Data) != NULL)
	{	
		IIntuition->GetAttr( SPACE_AreaBox, (Object *)space, (uint32 *)&box );
		Preview( proj, rp, box, IDS_SELECTED );
	}
	return 0;
}

ULONG editfunc( struct Hook *hook, APTR space, struct gpRender *msg )
{
	struct RastPort *rp=msg->gpr_RPort;
	struct IBox *box;
	CProject *proj;
	struct BitMap *iconbm, *scaledbm;
	
	if ((proj = (CProject *)hook->h_Data) != NULL)
	{	
		IIntuition->GetAttr( SPACE_AreaBox, (Object *)space, (uint32 *)&box );
		IIcon->IconControl( proj->m_diskob, ICONCTRLA_GetBitMap1, (uint32)&iconbm, TAG_DONE );
		scaledbm = GetScaledBitMap( iconbm, box, 0, 0, 8 );
		
		IGraphics->BltBitMapRastPort( scaledbm, 0, 0, rp, box->Left, box->Top, box->Width, box->Height, 0xC0 );
		IGraphics->FreeBitMap( scaledbm );
	}
	return 0;
}

int CProject :: Load( uint32 type, char *name )
{	
	if ((m_diskob = IIcon->GetIconTags( name,
		ICONGETA_UseFriendBitMap, TRUE,
		ICONGETA_GenerateImageMasks, FALSE,
	TAG_DONE )) != NULL)
	{		
		return 0;
	}
	return ERR_CANT_LOAD_ICON;
}

void Preview( CProject *proj, struct RastPort *rp, struct IBox *box, int state )
{		
	IIcon->DrawIconState( rp, proj->m_diskob, NULL, box->Left, box->Top, state, TAG_DONE );
}

struct BitMap *GetScaledBitMap( struct BitMap *bm, struct IBox *box, int xoffset, int yoffset, int scale )
{	
	struct BitScaleArgs bsa;
	int width, height;
	struct BitMap *destbm;
	
	width = IGraphics->GetBitMapAttr( bm, BMA_WIDTH );
	height = IGraphics->GetBitMapAttr( bm, BMA_HEIGHT );
	
	destbm = IGraphics->AllocBitMap(box->Width, box->Height, 32, BMF_CLEAR | BMF_MINPLANES, bm );
	
	bsa.bsa_SrcX 		= xoffset;
	bsa.bsa_SrcY 		= yoffset;
	bsa.bsa_SrcWidth 	= box->Width / scale;
	bsa.bsa_SrcHeight	= box->Height / scale;
	bsa.bsa_DestX 		= 0;
	bsa.bsa_DestY 		= 0;
	bsa.bsa_XSrcFactor 	= 1;
	bsa.bsa_XDestFactor = scale;
	bsa.bsa_YSrcFactor 	= 1;
	bsa.bsa_YDestFactor = scale;
	bsa.bsa_SrcBitMap 	= bm;
	bsa.bsa_DestBitMap 	= destbm;
	bsa.bsa_Flags 		= 0;
	IGraphics->BitMapScale( &bsa );
	
	return destbm;
}

void CProject :: Unload()
{
	printf("CProject :: Unloading icon...\n");
	IIcon->FreeDiskObject( m_diskob );
}

int CGUI :: Create()
{
	printf("CGUI :: Creating GUI...\n");
	if ((m_winob = WindowObject,
		WINDOW_Position, 	WPOS_CENTERSCREEN,
		WA_Width,			WIN_WIDTH,
		WA_Height,			WIN_HEIGHT,
		WA_Title, (uint32)	"Icon Editor",
		WA_CloseGadget,		TRUE,
		WA_DepthGadget,		TRUE,
		WA_SizeGadget,		TRUE,
		WA_DragBar,			TRUE,
		WA_Activate,		TRUE,
		WINDOW_HorizProp,	1,
		WINDOW_VertProp,	1,
		WINDOW_ParentGroup,	VGroupObject,
			//LAYOUT_SpaceOuter, TRUE,
			StartMember, m_gad[ GAD_SPACE ] = (struct Gadget *)SpaceObject,
				GA_ID,	GAD_SPACE,
				SPACE_BevelStyle, BVS_BOX,
				SPACE_RenderHook, &edithook,
			EndMember,
			CHILD_MinWidth, 512,
			CHILD_MinHeight, 512,
			StartMember, HGroupObject,
				LAYOUT_FixedVert, FALSE,
				LAYOUT_FixedHoriz, FALSE,
				StartMember, m_gad[ GAD_PREVIEW_1 ] = (struct Gadget *)SpaceObject,
					GA_ID,	GAD_PREVIEW_1,
					SPACE_BevelStyle, BVS_BOX,
					SPACE_RenderHook, &previewhook,
				EndMember,
				CHILD_MinWidth, 256,
				CHILD_MaxWidth, 256,
				CHILD_MinHeight, 256,
				CHILD_MaxHeight, 256,
				StartMember, m_gad[ GAD_PREVIEW_2 ] = (struct Gadget *)SpaceObject,
					GA_ID,	GAD_PREVIEW_2,
					SPACE_BevelStyle, BVS_BOX,
					SPACE_RenderHook, &previewhook2,
				EndMember,
				CHILD_MinWidth, 256,
				CHILD_MaxWidth, 256,
				CHILD_MinHeight, 256,
				CHILD_MaxHeight, 256,
			EndMember,
		EndVGroup,
	EndWindow) != NULL)
	{
		if ((m_win = RA_OpenWindow( m_winob )) != NULL)
		{
			return 0;
		}
		IIntuition->DisposeObject( m_winob );
	}
	return ERR_CANT_CREATE_GUI;
}

void CGUI :: WaitInput()
{
	uint32 signal;

	IIntuition->GetAttr( WINDOW_SigMask, m_winob, &signal );
	IExec->Wait( signal );
}

uint32 CGUI :: HandleInput( uint16 *code )
{
	return RA_HandleInput( m_winob, code );
}

void CGUI :: Dispose()
{
	printf("CGUI :: Disposing GUI...\n");
	IIntuition->DisposeObject( m_winob );
}

int CEnvironment :: Open() // Open window etc.
{
	int error;

	printf("CEnvironment :: Opening environment...\n");
	m_project = new CProject;
	m_project->Load( 0, "AmigaOS4.1:Utilities/IconEdit");
	previewhook.h_Data = m_project;
	previewhook2.h_Data = m_project;
	edithook.h_Data = m_project;
	error = m_gui.Create();

	return error;
}

void CEnvironment :: HandleInput() // Handles input from window etc.
{
	uint16 code;
	uint32 result;
	BOOL done=FALSE;

	printf("CEnvironment :: Handling input...\n");
	do
	{
		m_gui.WaitInput();
		while ((result = m_gui.HandleInput( &code )) != WMHI_LASTMSG)
		{		
			switch (result & WMHI_CLASSMASK)
			{
				case WMHI_CLOSEWINDOW:
					done = TRUE;
					break;
				default:
					break;
			}
		}
	}
	while (!done);
}

void CEnvironment :: Close() // Close window etc.
{
	printf("CEnvironment :: Closing environment...\n");
	m_gui.Dispose();
	m_project->Unload();
	delete m_project;
}

CEnvironment *SetupEnvironment()
{
	CEnvironment *env;

	printf("Seting up environment...\n");
	env = new CEnvironment;
	if (env->Open() == 0)
	{
		return env;
	}
	delete env;
	return NULL;
}

void ShutdownEnvironment( CEnvironment *env )
{
	printf("Shutting down environment...\n");
	env->Close();	
	delete env;
}
