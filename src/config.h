
#ifndef CONFIG_H
#define CONFIG_H

#include <intuition/intuition.h>

#define VERSION 4
#define MAXRECENT 10      /* recent projects kept */
#define RECENTLEN 512     /* longest path of a project file */

class CGUI;

extern const UBYTE defaultpalette[];

#define CFGF_OWNSCREEN 1   /* iconed opens on a screen of its own */
/* Bits 1-3: the background behind the icon previews (PREVBG_...). */
#define CFGF_PREVBG_SHIFT 1
#define CFGF_PREVBG_MASK  (7 << CFGF_PREVBG_SHIFT)
enum {PREVBG_CHECKERED, PREVBG_GREY, PREVBG_BLACK, PREVBG_WHITE, PREVBG_NUM};
#define CFGF_DARK 16       /* Dark Mode: iconed's own screen, in dark colours */

/* Version 4 (iconed 2.0 beta 2): adds the screen choice and the window
   on Workbench (winbox is the window on iconed's own screen). */
struct config
{
    int version;
    struct IBox winbox;
    uint32 colors[32*3];
    char recent[MAXRECENT][RECENTLEN];
    uint32 flags;
    struct IBox wbbox;
};

/* Version 3 (development builds only): adds the recent projects (paths
   of their .icedp files, newest first; empty strings after the last). */
struct config_v3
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
        struct IBox winbox;     /* on iconed's own screen */
        struct IBox wbbox;      /* on Workbench */
        uint32 flags;
        uint32 colors[32*3];
        char recent[MAXRECENT][RECENTLEN];
        int numrecent;
public:
        CConfig()
        {
                int i;

                /* Width 0: the window fills the screen. */
                winbox.Left = winbox.Top = winbox.Width = winbox.Height = 0;
                wbbox = winbox;
                flags = 0;
                numrecent = 0;
                for (i = 0; i < 32 * 3; i++)
                        colors[i] = (uint32)defaultpalette[i] * 0x01010101;
        }
        struct IBox *GetWinBox(BOOL ownscreen)
        {
                return ownscreen ? &winbox : &wbbox;
        }
        BOOL GetOwnScreen()
        {
                return (flags & CFGF_OWNSCREEN) != 0;
        }
        void SetOwnScreen(BOOL own)
        {
                flags = own ? (flags | CFGF_OWNSCREEN) : (flags & ~CFGF_OWNSCREEN);
        }
        BOOL GetDark()
        {
                return (flags & CFGF_DARK) != 0;
        }
        void SetDark(BOOL dark)
        {
                flags = dark ? (flags | CFGF_DARK) : (flags & ~CFGF_DARK);
        }
        int GetPreviewBg()
        {
                int bg = (flags & CFGF_PREVBG_MASK) >> CFGF_PREVBG_SHIFT;

                return bg < PREVBG_NUM ? bg : PREVBG_CHECKERED;
        }
        void SetPreviewBg(int bg)
        {
                flags = (flags & ~CFGF_PREVBG_MASK) | (((uint32)bg << CFGF_PREVBG_SHIFT) & CFGF_PREVBG_MASK);
        }
        void StoreWindow(CGUI *gui);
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
