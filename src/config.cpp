
#include "config.h"
#include <stdio.h>
#include <string.h>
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

union anyconfig
{
    struct config v4;
    struct config_v3 v3;
    struct config_v2 v2;
    struct config_v1 v1;
};

/* Returns the version of the file's settings, 0 when there are none. */
static int ReadConfig(const char *name, union anyconfig *cfg)
{
    FILE *f;
    size_t len;
    int version = 0;

    if ((f = fopen(name, "r")) != NULL)
    {
        len = fread(cfg, 1, sizeof(union anyconfig), f);
        if (len == sizeof(struct config) && cfg->v4.version == 4)
            version = 4;
        else if (len == sizeof(struct config_v3) && cfg->v3.version == 3)
            version = 3;
        else if (len == sizeof(struct config_v2) && cfg->v2.version == 2)
            version = 2;
        else if (len == sizeof(struct config_v1) && cfg->v1.version == 1)
            version = 1;
        fclose(f);
    }
    return version;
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
    static union anyconfig cfg;   /* 5.5 KB: not on the stack */
    int i, version;

    if ((version = ReadConfig(CONFIG_ENV, &cfg)) == 0)
        if ((version = ReadConfig(CONFIG_OLD, &cfg)) == 0)
            version = ReadConfig(CONFIG_OLDER, &cfg);
    if (version == 4)
    {
        winbox = cfg.v4.winbox;
        wbbox = cfg.v4.wbbox;
        flags = cfg.v4.flags;
        for (i = 0; i < COLORS * 3; i++)
            colors[i] = cfg.v4.colors[i];
        numrecent = 0;
        for (i = 0; i < MAXRECENT; i++)
        {
            cfg.v4.recent[i][RECENTLEN - 1] = '\0';
            if (cfg.v4.recent[i][0] != '\0')
                strcpy(recent[numrecent++], cfg.v4.recent[i]);
        }
    }
    else if (version == 3)
    {
        winbox = cfg.v3.winbox;
        for (i = 0; i < COLORS * 3; i++)
            colors[i] = cfg.v3.colors[i];
        numrecent = 0;
        for (i = 0; i < MAXRECENT; i++)
        {
            cfg.v3.recent[i][RECENTLEN - 1] = '\0';
            if (cfg.v3.recent[i][0] != '\0')
                strcpy(recent[numrecent++], cfg.v3.recent[i]);
        }
    }
    else if (version == 2)
    {
        winbox = cfg.v2.winbox;
        for (i = 0; i < COLORS * 3; i++)
            colors[i] = cfg.v2.colors[i];
    }
    else if (version == 1)
    {
        for (i = 0; i < COLORS * 3; i++)
            colors[i] = cfg.v1.colors[i];
    }
}

/* Takes the window's place and the palette's colours from the GUI, when
   it has them. */
void CConfig :: StoreWindow(CGUI *gui)
{
    struct Window *win = NULL;
    int i;

    if (gui->m_win != NULL)
        IIntuition->GetAttr(WINDOW_Window, gui->m_win, (uint32 *)&win);
    if (win != NULL)
        IIntuition->GetWindowAttr(win, WA_WindowBox, GetWinBox(gui->m_ownscreen), sizeof(struct IBox));
    if (gui->m_s != NULL && gui->m_haspens)
        for (i = 0; i < COLORS; i++)
            IGraphics->GetRGB32(gui->m_s->ViewPort.ColorMap, gui->m_pens[i], 1, &colors[i * 3]);
}

void CConfig :: SaveConfig(CGUI *gui)
{
    static struct config cfg;   /* 5.5 KB: not on the stack */
    APTR oldwin;
    int i;

    StoreWindow(gui);
    cfg.winbox = winbox;
    cfg.wbbox = wbbox;
    cfg.flags = flags;
    for (i = 0; i < COLORS * 3; i++)
        cfg.colors[i] = colors[i];
    memset(cfg.recent, 0, sizeof(cfg.recent));
    for (i = 0; i < numrecent; i++)
        strcpy(cfg.recent[i], recent[i]);
    cfg.version = VERSION;
    oldwin = IDOS->SetProcWindow((APTR)-1);
    WriteConfig(CONFIG_ENV, &cfg);
    WriteConfig(CONFIG_ENVARC, &cfg);
    IDOS->SetProcWindow(oldwin);
}

/* Puts a project at the top of the recent list. */
void CConfig :: AddRecent(const char *path)
{
    int i;

    if (strlen(path) >= RECENTLEN)
        return;
    for (i = 0; i < numrecent; i++)
        if (strcasecmp(recent[i], path) == 0)
        {
            RemoveRecent(i);
            break;
        }
    if (numrecent == MAXRECENT)
        numrecent--;
    for (i = numrecent; i > 0; i--)
        strcpy(recent[i], recent[i - 1]);
    strcpy(recent[0], path);
    numrecent++;
}

void CConfig :: RemoveRecent(int i)
{
    if (i < 0 || i >= numrecent)
        return;
    for (; i < numrecent - 1; i++)
        strcpy(recent[i], recent[i + 1]);
    numrecent--;
}
