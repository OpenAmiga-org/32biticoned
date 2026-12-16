
#ifndef CONFIG_H
#define CONFIG_H

#include <intuition/intuition.h>

#define VERSION 2

class CGUI;

extern const UBYTE defaultpalette[];

/* Version 2 (iconed 2.0): one window. */
struct config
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
public:
        CConfig()
        {
                int i;

                /* Width 0: the window fills the screen. */
                winbox.Left = winbox.Top = winbox.Width = winbox.Height = 0;
                for (i = 0; i < 32 * 3; i++)
                        colors[i] = (uint32)defaultpalette[i] * 0x01010101;
        }
        struct IBox *GetWinBox()
        {
                return &winbox;
        }
        void LoadConfig();
        void SaveConfig(CGUI *gui);
};

#endif
