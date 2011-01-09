
#ifndef ICONED_GUI_H
#define ICONED_GUI_H

#include <intuition/intuition.h>
#include <intuition/classes.h>

enum {	GAD_LAYOUT=0, 
		GAD_SPACE, GAD_PREVIEW,		
		GAD_VSCROLL, 
		GAD_HSCROLL, 
		GAD_PALETTE, 
		GAD_GRADIENT,
		GAD_COLORWHEEL,
		GAD_RED, GAD_GREEN, GAD_BLUE, GAD_ALPHA, 
		GAD_COORDX, GAD_COORDY, GAD_WIDTH, GAD_HEIGHT,
		ID_FREEHAND, 
		ID_PIPETTE,
		ID_LINE, 
		MAX_GADS, 
		
		ID_ZOOM_IN, 
		ID_ZOOM_OUT, 
		ID_STATES, 
		ID_MODES, 
		ID_CLEAR,
		ID_BRUSHSIZE,
		ID_UNDO,
		ID_REDO,
		ID_MOVELEFT, ID_MOVERIGHT, ID_MOVEUP, ID_MOVEDOWN,
	};

enum { IMG_ZOOMIN, IMG_ZOOMOUT, IMG_FREEHAND, IMG_PIPETTE, IMG_LINE, IMG_CLEAR, IMG_UNDO, IMG_REDO, 
       IMG_MOVELEFT, IMG_MOVERIGHT, IMG_MOVEUP, IMG_MOVEDOWN, MAX_IMGS };

struct GUI {
	struct Window 		*win;
	struct AppWindow	*appwin;
	struct MsgPort		*appport;
	Object				*win_obj;
	struct Image		*img[ MAX_IMGS ];
	struct Gadget		*gad[ MAX_GADS ];
	struct BitMap		*scaledbm, *tempscaledbm;
};

#endif
