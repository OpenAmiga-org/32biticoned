
#ifndef ICONED_WINDOW_H
#define ICONED_WINDOW_H

#include <exec/types.h>
#include <intuition/intuition.h>
#include <intuition/classes.h>
#include <workbench/icon.h>



#define DEF_SCALE	4
#define COLORS		64

#define BRUSHSIZEX	5
#define BRUSHSIZEY	5

enum {GAD_LAYOUT, GAD_SPACE, GAD_VSCROLL, GAD_HSCROLL, GAD_PALETTE, GAD_RED, GAD_GREEN, GAD_BLUE, GAD_ALPHA, ID_FREEHAND, ID_PIPPETE, ID_INCREASE_TRANSPARENCY, ID_DECREASE_TRANSPARENCY, ID_LINE, MAX_GADS, ID_ZOOM_IN, ID_ZOOM_OUT, ID_STATES, ID_MODES, ID_CLEAR, ID_BRUSHSIZE};

struct GUI {
	struct Window 	*win;
	Object			*win_obj;
	struct Gadget	*gad[ MAX_GADS ];
};

struct Project {
	struct DiskObject	*dobj;
	struct BitMap		*bm1, *bm2;
	UBYTE *alphamask1, *alphamask2;
	uint32	width;
	uint32	height;
	uint8 depth;
};

struct Brush {
	ULONG brushdata[BRUSHSIZEX][BRUSHSIZEY];
	int brushsize;
	int handle, centerx, centery;
	int leftedge, topedge, rightedge, bottomedge;
};

struct IconEditor {
	struct GUI *gui;
	struct Project *proj;
	uint8 scale;
	uint32 xoffset;
	uint32 yoffset;
	struct MsgPort *port;
	struct ColorMap *cm;
	int16 pens[256+1];
	struct Screen *pubs;
	int16 mx, my;
	struct RastPort rp;
	uint16 type;
	uint16 activepen;
	uint32 red, green, blue;
	int state;
	int mode;
	int alphamode;
	int alpha;
	struct BitMap *tempbm;
	uint32 startx, starty, endx, endy;
	BOOL started;
	struct Brush brush;
};

#endif
