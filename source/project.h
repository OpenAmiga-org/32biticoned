
#ifndef ICONED_PROJECT_H
#define ICONED_PROJECT_H

#include <workbench/icon.h>
#include <graphics/gfx.h>

struct Project {
	struct DiskObject	*dobj;
	struct BitMap		*bm[2];
	UBYTE 				*alphamask[2];
	uint32				width;
	uint32				height;
	uint8 				depth;
};

#endif
