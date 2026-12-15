
#ifndef CONFIG_H
#define CONFIG_H

#include <intuition/intuition.h>

#define VERSION 1

class CGUI;

extern const UBYTE defaultpalette[];

struct config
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
        struct IBox editwinbox;
        struct IBox previewwinbox;
        struct IBox toolbarwinbox;
        struct IBox toolboxwinbox;
        struct IBox palettewinbox;
        uint32 colors[32*3];
public:
        CConfig()
        {
                int i;

                toolbarwinbox.Left = 0;
                toolbarwinbox.Top = 35;
                toolbarwinbox.Width = 730;
                toolbarwinbox.Height = 70;
                editwinbox.Left = 70;
                editwinbox.Top  = 110;
                editwinbox.Width = 680;
                editwinbox.Height = 480;
                previewwinbox.Left = 760;
                previewwinbox.Top  = 35;
                previewwinbox.Width = 256;
                previewwinbox.Height = 512;
                toolboxwinbox.Left = 0;
                toolboxwinbox.Top = 110;
                toolboxwinbox.Width = 85;
                toolboxwinbox.Height = 480;
                palettewinbox.Left = 70;
                palettewinbox.Top = 600;
                palettewinbox.Width = 680;
                palettewinbox.Height = 75;
                for (i = 0; i < 32 * 3; i++)
                        colors[i] = (uint32)defaultpalette[i] * 0x01010101;
        }
        struct IBox *GetEditWinBox()
        {
                return &editwinbox;
        }
        struct IBox *GetPreviewWinBox()
        {
                return &previewwinbox;
        }
        struct IBox *GetToolbarWinBox()
        {
                return &toolbarwinbox;
        }
        struct IBox *GetToolboxWinBox()
        {
                return &toolboxwinbox;
        }
        struct IBox *GetPaletteWinBox()
        {
            return &palettewinbox;
        }
        void LoadConfig();
        void SaveConfig(CGUI *gui);
};

#endif
