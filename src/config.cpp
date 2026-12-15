
#include "config.h"
#include <stdio.h>
#include <intuition/intuition.h>
#include <classes/window.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include "gui.h"

#define COLORS 32

void CConfig :: LoadConfig()
{
    FILE *f;
    struct config cfg;
    int i;

    if ((f = fopen("S:IconEditor.config", "r")) != NULL)
    {
        fread(&cfg, sizeof(struct config), 1, f);
        fclose(f);
        if (cfg.version == VERSION)
        {
            editwinbox = cfg.editwinbox;
            toolboxwinbox = cfg.toolboxwinbox;
            previewwinbox = cfg.previewwinbox;
            toolbarwinbox = cfg.toolbarwinbox;
            palettewinbox = cfg.palettewinbox;
            for (i = 0; i < COLORS * 3; i++)
                colors[i] = cfg.colors[i];
        }
    }
}

void CConfig :: SaveConfig(CGUI *gui)
{
    FILE *f;
    struct config cfg;
    struct Window *win;
    int i;

    IIntuition->GetAttr(WINDOW_Window, gui->m_editwin, (uint32 *)&win);
    IIntuition->GetWindowAttr(win, WA_WindowBox, &cfg.editwinbox, sizeof(struct IBox));
    IIntuition->GetAttr(WINDOW_Window, gui->m_previewwin, (uint32 *)&win);
    IIntuition->GetWindowAttr(win, WA_WindowBox, &cfg.previewwinbox, sizeof(struct IBox));
    IIntuition->GetAttr(WINDOW_Window, gui->m_toolboxwin, (uint32 *)&win);
    IIntuition->GetWindowAttr(win, WA_WindowBox, &cfg.toolboxwinbox, sizeof(struct IBox));
    IIntuition->GetAttr(WINDOW_Window, gui->m_toolbarwin, (uint32 *)&win);
    IIntuition->GetWindowAttr(win, WA_WindowBox, &cfg.toolbarwinbox, sizeof(struct IBox));
    IIntuition->GetAttr(WINDOW_Window, gui->m_palettewin, (uint32 *)&win);
    IIntuition->GetWindowAttr(win, WA_WindowBox, &cfg.palettewinbox, sizeof(struct IBox));
    for (i = 0; i < COLORS; i++)
    {
        IGraphics->GetRGB32(gui->m_s->ViewPort.ColorMap, gui->m_pens[i], 1, &cfg.colors[i * 3]);
    }
    cfg.version = VERSION;
    if ((f = fopen("S:IconEditor.config", "w")) != NULL)
    {
        fwrite(&cfg, sizeof(struct config), 1, f);
        fclose(f);
    }
}

