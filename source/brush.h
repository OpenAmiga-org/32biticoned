
#ifndef ICONED_BRUSH_H
#define ICONED_BRUSH_H

#include <exec/types.h>

#define BRUSHSIZEX	5
#define BRUSHSIZEY	5

struct Brush {
	ULONG brushdata[BRUSHSIZEX][BRUSHSIZEY];
	int brushsize;
	int handle, centerx, centery;
	int leftedge, topedge, rightedge, bottomedge;
	int type;
	struct BitMap *brushbm;
};

#endif
