
#ifndef ICONED_GUI_H
#define ICONED_GUI_H

#include <intuition/intuition.h>
#include <intuition/classes.h>

enum {	GAD_LAYOUT=0, 
		GAD_SPACE, 
		GAD_VSCROLL, 
		GAD_HSCROLL, 
		GAD_PALETTE, 
		GAD_RED, GAD_GREEN, GAD_BLUE, GAD_ALPHA, 
		ID_FREEHAND, 
		ID_PIPPETE, 
		ID_INCREASE_TRANSPARENCY, 
		ID_DECREASE_TRANSPARENCY, 
		ID_LINE, 
		MAX_GADS, 
		
		ID_ZOOM_IN, 
		ID_ZOOM_OUT, 
		ID_STATES, 
		ID_MODES, 
		ID_CLEAR,
		ID_BRUSHSIZE,
		ID_UNDO,
		ID_REDO
	};

struct GUI {
	struct Window 	*win;
	Object			*win_obj;
	struct Gadget	*gad[ MAX_GADS ];
};

#endif
