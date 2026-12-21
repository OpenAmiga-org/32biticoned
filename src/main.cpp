
#include "gui.h"
#include "config.h"
#include "project.h"
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <workbench/workbench.h>
#include <workbench/startup.h>
#include <graphics/rastport.h>
#include <graphics/gfx.h>
#include <proto/graphics.h>

static const char __attribute__((used)) stackcookie[] = "$STACK:65536";
static const char __attribute__((used)) verstag[] = "\0$VER: iconed 2.0 (16.12.2026)";

uint32 colortable[256];
struct RastPort arearp;
struct AreaInfo areaInfo;
UWORD areaBuffer[200];
PLANEPTR buffer;
struct TmpRas tmpRas;

void InitAreaRastPort()
{
        IGraphics->InitRastPort(&arearp);
        IGraphics->InitArea(&areaInfo, areaBuffer, 80);
        buffer = IGraphics->AllocRaster(256, 256);
        if (buffer != NULL)
            IGraphics->InitTmpRas(&tmpRas, buffer, RASSIZE(256, 256));
        arearp.AreaInfo = &areaInfo;
        if (buffer != NULL)
            arearp.TmpRas = &tmpRas;
}

void FreeAreaRastPort()
{
        if (buffer != NULL)
            IGraphics->FreeRaster(buffer, 256, 256);
}

int main(int argc, char **argv)
{
        CGUI gui;
        CConfig *cfg;
        int i;

        InitAreaRastPort();
        for (i = 0; i < 256; i++)
            colortable[i] = i * 0x00010101;
        IExec->OpenLibrary("gadgets/colorwheel.gadget", 0);
        IExec->OpenLibrary("gadgets/gradientslider.gadget", 0);
        cfg = new CConfig;

        cfg->LoadConfig();
        /* Started on files (Workbench or Shell): the main window at once.
           Without: the start window first; the main window is shown once
           the user has chosen there, as the choice made it. */
        BOOL files = argc == 0 ? argv != NULL && ((struct WBStartup *)argv)->sm_NumArgs > 1 : argc > 1;

        if (gui.Setup(cfg, NULL, files) == SUCCESS)
        {
            /* On a file: quick mode at once. */
            if (!files || !gui.OpenArgs(argc, argv))
                gui.StartWindow();
            if (gui.ShowMainWindow())
                while (gui.Handle() != CLOSE_APP);
            cfg->SaveConfig(&gui);
            gui.Shutdown();
        }
        else
           printf("GUI Setup failure.\n");
        delete cfg;
        /* FreeType and the font file it holds open. */
        TextCleanup();
        FreeAreaRastPort();
        return 0;
}
