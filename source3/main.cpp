
#include "gui.h"
#include "config.h"
#include "project.h"
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <workbench/workbench.h>

uint32 colortable[256];

int main()
{
        CGUI gui;
        CConfig *cfg;
        int i;

        for (i = 0; i < 256; i++)
            colortable[i] = i * 0x00010101;
        IExec->OpenLibrary("gadgets/colorwheel.gadget", 0);
        IExec->OpenLibrary("gadgets/gradientslider.gadget", 0);
        cfg = new CConfig;

        cfg->LoadConfig();
        if (gui.Setup(cfg, NULL) == SUCCESS)
        {
            while (gui.Handle() != CLOSE_APP);
            cfg->SaveConfig(&gui);
            gui.Shutdown();
        }
        else
           printf("GUI Setup failure.\n");
        delete cfg;
        return 0;
}
