
#ifndef CONFIG_H
#define CONFIG_H

#include <intuition/intuition.h>

#define VERSION 3
#define MAXRECENT 10      /* recent projects kept */
#define RECENTLEN 512     /* longest path of a project file */

class CGUI;

extern const UBYTE defaultpalette[];

/* Version 3 (iconed 2.0 beta 2): adds the recent projects (paths of
   their .icedp files, newest first; empty strings after the last). */
struct config
{
    int version;
    struct IBox winbox;
    uint32 colors[32*3];
    char recent[MAXRECENT][RECENTLEN];
};

/* Version 2 (iconed 2.0 beta 1): one window. */
struct config_v2
{
    int version;
    struct IBox winbox;
    uint32 colors[32*3];
};

/* Version 1 (iconed 1.0-1.6): five windows; only the palette is taken over. */
struct config_v1
{
    int version;
    struct IBox editwinbox;
    struct IBox previewwinbox;
    struct IBox toolbarwinbox;
    struct IBox toolboxwinbox;
    struct IBox palettewinbox;
    uint32 colors[32*3];
};

class CConfig
{
        friend class CGUI;
private:
        struct IBox winbox;
        uint32 colors[32*3];
        char recent[MAXRECENT][RECENTLEN];
        int numrecent;
public:
        CConfig()
        {
                int i;

                /* Width 0: the window fills the screen. */
                winbox.Left = winbox.Top = winbox.Width = winbox.Height = 0;
                numrecent = 0;
                for (i = 0; i < 32 * 3; i++)
                        colors[i] = (uint32)defaultpalette[i] * 0x01010101;
        }
        struct IBox *GetWinBox()
        {
                return &winbox;
        }
        int GetNumRecent()
        {
                return numrecent;
        }
        const char *GetRecent(int i)
        {
                return recent[i];
        }
        void AddRecent(const char *path);
        void RemoveRecent(int i);
        void LoadConfig();
        void SaveConfig(CGUI *gui);
};

#endif
