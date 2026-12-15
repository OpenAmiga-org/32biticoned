/*
	32-bit Icon Editor main function
	
	Functions:
	
	int main( void ); - main program function
*/

/* Includes */

#include <stdio.h>
#include <proto/exec.h>
#include "editor.h"
#include "editor_protos.h"
#include "gui_protos.h"

/* The color table used for alpha mask */

extern ULONG colortable[256];

int main()
{
	struct IconEditor *ie;
	int error;
	int i;
	struct Message *msg;

	/* Generate color table */
	
	for (i = 0; i < 256; i++)		
		colortable[i] = i | (i << 8) | (i << 16);
	if (ie = InitEditor(&error))
	{
		if ((error = OpenGUI(ie)) == 0)
		{
			HandleGUI(ie);
			while ((msg = IExec->GetMsg(ie->appport)) != NULL)
				IExec->ReplyMsg(msg);
			if ((error = CloseGUI(ie->gui)) != 0)
				printf("CloseGUI returned error: %d\n", error);
		}
		else
			printf("OpenGUI returned error: %d\n", error);
		FreeEditor(ie);
	}
	else
		printf("Unable to init icon editor. Error: %d\n", error);
		
	return 0;
}
