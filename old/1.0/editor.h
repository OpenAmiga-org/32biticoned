
#ifndef ICONED_EDITOR_H
#define ICONED_EDITOR_H

#include "gui.h"
#include "project.h"
#include "brush.h"

#define DEF_SCALE	4
#define COLORS		64

struct Operation {
	struct Node node;
	int 	mode;
	uint32 	startx, starty, endx, endy;
	uint32 	color;
	uint16 	brushtype;
	BOOL	checkpoint;
};

struct IconEditor {
	struct GUI 		*gui;
	struct Project 	*proj;
	/* Image representation */
	uint8 			scale;
	uint32 			xoffset;
	uint32 			yoffset;
	struct MsgPort 	*port, *appport;
	struct ColorMap *cm;
	int16 			pens[256+1];
	struct Screen 	*pubs;
	int16 			mx, my;
	struct RastPort rp;
	uint16 			type;
	uint16 			activepen;
	uint32 			red, green, blue;
	int 			state;
	int 			mode;
	int 			alphamode;
	int 			alpha;
	struct BitMap 	*tempbm, *undobm;
	uint32 			startx, starty, endx, endy;
	BOOL 			started;
	struct Brush 	brush;
	struct List		UndoBuffer;
	UBYTE			*tempalpha, *undoalpha;
	struct Operation	*current;
};

#endif
