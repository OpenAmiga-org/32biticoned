
#include "config.h"
#include <stdio.h>
#include <intuition/intuition.h>
#include <classes/window.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/dos.h>
#include "gui.h"

#define COLORS 32

/* The settings are kept in ENV:/ENVARC:32biticoned.config. 1.5 kept them in
   PROGDIR:IconEditor.config and earlier versions in S:IconEditor.config;
   those are read when ENV: has none. */
#define CONFIG_ENV      "ENV:32biticoned.config"
#define CONFIG_ENVARC   "ENVARC:32biticoned.config"
#define CONFIG_OLD      "PROGDIR:IconEditor.config"
#define CONFIG_OLDER    "S:IconEditor.config"

/* The default palette (R, G, B of 32 pens): the colours of the
   IconEditor.config that came with 1.5. */
const UBYTE defaultpalette[COLORS * 3] =
{
    0xFA, 0xFF, 0xFF, 0xC4, 0xC4, 0xC4, 0x93, 0x93, 0x93, 0xFF, 0x03, 0x00,
    0xFF, 0x93, 0x00, 0xFF, 0xE5, 0x00, 0x1B, 0xFF, 0x04, 0x7B, 0x2A, 0x96,
    0x00, 0x76, 0xFF, 0x00, 0x0D, 0xFF, 0x45, 0xC3, 0xFF, 0xCE, 0x02, 0xFF,
    0xFE, 0x5E, 0xFF, 0xE9, 0x6D, 0xFF, 0xBC, 0xFF, 0x09, 0x83, 0x26, 0x19,
    0x76, 0x29, 0x2F, 0x65, 0x5B, 0x30, 0xA0, 0x7F, 0x00, 0x4E, 0x9D, 0x4F,
    0x3E, 0x73, 0x7C, 0x00, 0x1A, 0x86, 0x64, 0x3A, 0x9A, 0xA4, 0x39, 0x84,
    0xFF, 0x3E, 0x00, 0x72, 0x4B, 0x19, 0x72, 0x6A, 0xFF, 0xFF, 0xCB, 0xA9,
    0xDC, 0xFF, 0xC1, 0x5B, 0xA2, 0xFF, 0xFF, 0x00, 0x79, 0x00, 0x00, 0x00
};

static BOOL ReadConfig(const char *name, struct config *cfg)
{
    FILE *f;
    BOOL ok = FALSE;

    if ((f = fopen(name, "r")) != NULL)
    {
        if (fread(cfg, sizeof(struct config), 1, f) == 1 && cfg->version == VERSION)
            ok = TRUE;
        fclose(f);
    }
    return ok;
}

static void WriteConfig(const char *name, struct config *cfg)
{
    FILE *f;

    if ((f = fopen(name, "w")) != NULL)
    {
        fwrite(cfg, sizeof(struct config), 1, f);
        fclose(f);
    }
}

void CConfig :: LoadConfig()
{
    struct config cfg;
    int i;

    if (ReadConfig(CONFIG_ENV, &cfg) || ReadConfig(CONFIG_OLD, &cfg) || ReadConfig(CONFIG_OLDER, &cfg))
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

void CConfig :: SaveConfig(CGUI *gui)
{
    struct config cfg;
    struct Window *win;
    APTR oldwin;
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
    oldwin = IDOS->SetProcWindow((APTR)-1);
    WriteConfig(CONFIG_ENV, &cfg);
    WriteConfig(CONFIG_ENVARC, &cfg);
    IDOS->SetProcWindow(oldwin);
}

