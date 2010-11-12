
#ifndef ICONED_ENV_H
#define ICONED_ENV_H

#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <intuition/intuition.h>
#include <intuition/classes.h>

#include "env.h"

#define GAD_SPACE	0
#define GAD_PREVIEW_1	1
#define GAD_PREVIEW_2	2
#define MAX_GADS	10
#define ERR_CANT_CREATE_GUI	-1
#define ERR_CANT_LOAD_ICON	-2
#define WIN_WIDTH	320
#define WIN_HEIGHT	240

class CGUI
{
private:
	struct Window 	*m_win;
	Object			*m_winob;
	struct Gadget	*m_gad[ MAX_GADS ];
public:
	int Create( void );
	void Dispose( void);
	uint32 HandleInput( uint16 *code );
	void WaitInput( void );
};

class CProject
{
public:
	struct DiskObject *m_diskob;

	int Load( uint32 type, char *name );
	void Unload( void );
};

class CEnvironment
{
private:
	CGUI			m_gui;	// Graphics User Interface
	CProject		*m_project;
public:
	int Open( void );
	void Close( void );
	void HandleInput( void );
};

#endif
