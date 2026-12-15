
#include "brush.h"

void ClearBrush(struct Brush *brush)
{
	int x, y;
	
	for (y = 0; y < 5; y++)
		for (x = 0; x < 5; x++)
			brush->brushdata[y][x] = 0;
}

void SetupBrush(struct Brush *brush, int type)
{
	int x, y;

	brush->type = type;
	switch (type)
	{
		case 0:
		default:
			ClearBrush(brush);
			brush->brushdata[0][0] = 1;
			brush->brushsize = 1;
			brush->centerx = 0;
			brush->centery = 0;
			brush->leftedge = brush->topedge = brush->rightedge = brush->bottomedge = 0;
			break;
		case 1:
			ClearBrush(brush);
			for (y = 0; y <= 1; y++)
				for (x = 0; x <= 1; x++)
					brush->brushdata[y][x] = 1;
			brush->brushsize = 2;
			brush->centerx = 0;
			brush->centery = 0;
			brush->leftedge = brush->topedge = 0;
			brush->rightedge = brush->bottomedge = 1;
			break;
		case 2:
			ClearBrush(brush);
			for (y = 0; y <= 2; y++)
				for (x = 0; x <= 2; x++)
					brush->brushdata[y][x] = 1;
			brush->brushsize = 3;
			brush->centerx = 0;
			brush->centery = 0;			
			brush->leftedge = brush->topedge = 0;
			brush->rightedge = brush->bottomedge = 2;
			break;				
	}		
}
