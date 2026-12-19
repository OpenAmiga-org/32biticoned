/* Settings > Settings...: iconed's own settings in one window. The
   screen (Own Screen, Dark Mode), the background behind the previews,
   and the colours: the transparency checkerboard and its square, the
   grid, the explorer's marks and Dark Mode's screen colours. They are
   kept in the config. */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdio.h>
#include <string.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <gadgets/listbrowser.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/listbrowser.h>
#include "gui.h"
#include "config.h"
#include "workspace.h"

/* RunDialog's button ids (explorer.cpp): 1 OK, 2 Cancel; 3 and 4 are
   its text field and list, so this window's own start at 20. */
enum
{
    SWID_OWN = 20, SWID_DARK, SWID_PREVBG, SWID_LIST, SWID_SWATCH, SWID_R, SWID_G, SWID_B,
    SWID_SCREENPEN, SWID_DEFAULT, SWID_ALLDEFAULT, SWID_CHECK, SWID_SELOPEN, SWID_F6KEYS, SWID_NUM
};

/* The colours in the list, in this order (UIC_...); Dark Mode's unused
   colour 15 is left out. */
static const char *colnames[UIC_NUM - 1] =
{
    "Checkerboard: light squares",
    "Checkerboard: dark squares",
    "Grid",
    "Explorer: not exported",
    "Explorer: not exported, dark background",
    "Explorer: changed",
    "Explorer: changed, dark background",
    "Explorer: missing (shared layers)",
    "Explorer: missing, dark background",
    "Dark Mode: background",
    "Dark Mode: text",
    "Dark Mode: bright edges",
    "Dark Mode: dark edges",
    "Dark Mode: selected (fill)",
    "Dark Mode: text on fill",
    "Dark Mode: inside of gadgets",
    "Dark Mode: important text",
    "Dark Mode: disabled text",
    "Dark Mode: menus and screen bar",
    "Dark Mode: dark trim",
    "Dark Mode: half bright",
    "Dark Mode: inactive window",
    "Dark Mode: inactive text",
    "Dark Mode: half dark",
};
#define NUMCOLNAMES ((int)(sizeof(colnames) / sizeof(colnames[0])))

static CONST_STRPTR bgnames[PREVBG_NUM + 1] = {"Checkered", "Grey", "Black", "White", NULL};

struct SetDlg
{
    struct Gadget *g[SWID_NUM];
    struct List list;
    struct uicolors col;
    int sel;                /* the colour being edited (UIC_...) */
    uint32 screenpen;       /* the grid's colour by default: the screen's */
    BOOL forced;            /* Workbench can't be used */
    BOOL ownwas;            /* Own screen before Dark mode ticked it */
};

static uint32 Get(struct Gadget *g, uint32 attr)
{
    uint32 v = 0;

    IIntuition->GetAttr(attr, (Object *)g, &v);
    return v;
}

/* The colour as it shows: the grid's default is the screen's pen. */
static uint32 Shown(struct SetDlg *d, int i)
{
    return d->col.rgb[i] == UIC_SCREENPEN ? d->screenpen : d->col.rgb[i];
}

static ULONG swatchfunc(struct Hook *hook, APTR space, struct gpRender *gpr)
{
    struct SetDlg *d = (struct SetDlg *)hook->h_Data;
    struct IBox *box;

    IIntuition->GetAttr(SPACE_AreaBox, (Object *)space, (uint32 *)&box);
    IGraphics->SetRPAttrs(gpr->gpr_RPort, RPTAG_APenColor, 0xFF000000 | Shown(d, d->sel), TAG_DONE);
    IGraphics->RectFill(gpr->gpr_RPort, box->Left, box->Top, box->Left + box->Width - 1, box->Top + box->Height - 1);
    return 0;
}

/* The editor shows the colour chosen in the list. */
static void ShowColour(struct SetDlg *d, struct Window *win)
{
    uint32 c = Shown(d, d->sel);
    BOOL grid = d->sel == UIC_GRID, screen = d->col.rgb[d->sel] == UIC_SCREENPEN;

    IIntuition->SetGadgetAttrs(d->g[SWID_R], win, NULL, SLIDER_Level, (c >> 16) & 0xFF, GA_Disabled, screen, TAG_DONE);
    IIntuition->SetGadgetAttrs(d->g[SWID_G], win, NULL, SLIDER_Level, (c >> 8) & 0xFF, GA_Disabled, screen, TAG_DONE);
    IIntuition->SetGadgetAttrs(d->g[SWID_B], win, NULL, SLIDER_Level, c & 0xFF, GA_Disabled, screen, TAG_DONE);
    IIntuition->SetGadgetAttrs(d->g[SWID_SCREENPEN], win, NULL, GA_Selected, screen, GA_Disabled, !grid, TAG_DONE);
    IIntuition->RefreshGList(d->g[SWID_R], win, NULL, 1);
    IIntuition->RefreshGList(d->g[SWID_G], win, NULL, 1);
    IIntuition->RefreshGList(d->g[SWID_B], win, NULL, 1);
    IIntuition->RefreshGList(d->g[SWID_SCREENPEN], win, NULL, 1);
    IIntuition->RefreshGList(d->g[SWID_SWATCH], win, NULL, 1);
}

/* Dark Mode needs the own screen; neither can change when Workbench
   can't be used. */
static void ScreenParts(struct SetDlg *d, struct Window *win)
{
    BOOL dark = Get(d->g[SWID_DARK], GA_Selected) != 0;

    /* Dark mode off again: Own screen as it was. */
    if (dark)
        d->ownwas = Get(d->g[SWID_OWN], GA_Selected) != 0;
    IIntuition->SetGadgetAttrs(d->g[SWID_OWN], win, NULL, GA_Selected, dark || d->ownwas, TAG_DONE);
    IIntuition->SetGadgetAttrs(d->g[SWID_OWN], win, NULL, GA_Disabled, dark || d->forced, TAG_DONE);
    IIntuition->RefreshGList(d->g[SWID_OWN], win, NULL, 1);
}

static int SettingsGadget(struct Window *win, uint32 id, uint16 code, void *data)
{
    struct SetDlg *d = (struct SetDlg *)data;
    uint32 c;

    switch (id)
    {
    case SWID_DARK:
        ScreenParts(d, win);
        break;
    case SWID_LIST:
        if ((int32)(c = Get(d->g[SWID_LIST], LISTBROWSER_Selected)) >= 0 && (int)c < NUMCOLNAMES)
        {
            d->sel = (int)c;
            ShowColour(d, win);
        }
        break;
    case SWID_R:
    case SWID_G:
    case SWID_B:
        d->col.rgb[d->sel] = Get(d->g[SWID_R], SLIDER_Level) << 16 |
            Get(d->g[SWID_G], SLIDER_Level) << 8 | Get(d->g[SWID_B], SLIDER_Level);
        IIntuition->RefreshGList(d->g[SWID_SWATCH], win, NULL, 1);
        break;
    case SWID_SCREENPEN:
        /* Off: the screen's colour to start from. */
        d->col.rgb[UIC_GRID] = Get(d->g[SWID_SCREENPEN], GA_Selected) ? UIC_SCREENPEN : d->screenpen;
        ShowColour(d, win);
        break;
    case SWID_DEFAULT:
        d->col.rgb[d->sel] = uicoldefault[d->sel];
        ShowColour(d, win);
        break;
    case SWID_ALLDEFAULT:
        UiColorsDefault(&d->col);
        IIntuition->SetGadgetAttrs(d->g[SWID_CHECK], win, NULL, INTEGER_Number, d->col.checksize, TAG_DONE);
        IIntuition->RefreshGList(d->g[SWID_CHECK], win, NULL, 1);
        ShowColour(d, win);
        break;
    }
    return 0;
}

void CGUI :: SettingsWindow()
{
    static struct SetDlg d;     /* the colours: not on the stack */
    struct Hook swatchhook = {{NULL, NULL}, (HOOKFUNC)swatchfunc, NULL, NULL};
    struct ColumnInfo *ci;
    struct Node *node;
    Object *dlg;
    uint32 rgb[3];
    BOOL ok, dark, own, darkcols, selopen = m_cfg->GetSelectOpen(), f6keys = m_cfg->GetF6Keys();
    int i, bg;

    if (m_win == NULL || (ci = IListBrowser->AllocLBColumnInfo(1, LBCIA_Column, 0, TAG_DONE)) == NULL)
        return;
    memset(&d, 0, sizeof(d));
    d.col = g_uicol;
    d.forced = m_screenforced;
    d.ownwas = m_ownscreen;
    IGraphics->GetRGB32(m_s->ViewPort.ColorMap, UIPen(SHADOWPEN), 1, rgb);
    d.screenpen = (rgb[0] >> 24) << 16 | (rgb[1] >> 24) << 8 | (rgb[2] >> 24);
    IExec->NewList(&d.list);
    for (i = 0; i < NUMCOLNAMES; i++)
        if ((node = IListBrowser->AllocListBrowserNode(1, LBNA_Column, 0,
                LBNCA_Text, colnames[i], TAG_DONE)) != NULL)
            IExec->AddTail(&d.list, node);
    swatchhook.h_Data = &d;
    dlg = WindowObject,
        WA_Title, "Settings",
        WA_ScreenTitle, "32BitIconEd",
        ScreenTag(), m_s,
        WA_CloseGadget, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar, TRUE,
        WA_SizeGadget, TRUE,
        WA_Activate, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_RAWKEY | IDCMP_GADGETUP,
        WINDOW_RefWindow, MainWindow(),
        WINDOW_Position, WPOS_CENTERWINDOW,
        WINDOW_Layout, VGroupObject,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Screen",
                LAYOUT_AddChild, d.g[SWID_OWN] = (struct Gadget *)CheckBoxObject,
                    GA_ID, SWID_OWN, GA_RelVerify, TRUE,
                    GA_Text, "Own _screen",
                    GA_Selected, m_ownscreen,
                    GA_HintInfo, "iconed on a screen of its own, instead of Workbench",
                EndObject,
                LAYOUT_AddChild, d.g[SWID_DARK] = (struct Gadget *)CheckBoxObject,
                    GA_ID, SWID_DARK, GA_RelVerify, TRUE,
                    GA_Text, "_Dark mode",
                    GA_Selected, m_cfg->GetDark(),
                    GA_HintInfo, "iconed's own screen, in the Dark Mode colours below",
                EndObject,
                LAYOUT_AddChild, d.g[SWID_PREVBG] = (struct Gadget *)ChooserObject,
                    GA_ID, SWID_PREVBG, GA_RelVerify, TRUE,
                    CHOOSER_LabelArray, bgnames,
                    CHOOSER_Selected, m_cfg->GetPreviewBg(),
                EndObject,
                Label("Preview background"),
            EndGroup,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Explorer",
                LAYOUT_AddChild, d.g[SWID_SELOPEN] = (struct Gadget *)CheckBoxObject,
                    GA_ID, SWID_SELOPEN, GA_RelVerify, TRUE,
                    GA_Text, "Select the shown _tab's entry",
                    GA_Selected, m_cfg->GetSelectOpen(),
                    GA_HintInfo, "switching tabs selects the icon or picture in the explorer",
                EndObject,
                LAYOUT_AddChild, d.g[SWID_F6KEYS] = (struct Gadget *)CheckBoxObject,
                    GA_ID, SWID_F6KEYS, GA_RelVerify, TRUE,
                    GA_Text, "Shift+F6 renames, F6 _moves",
                    GA_Selected, f6keys,
                    GA_HintInfo, "Shift+F6 renames the selected entry and F6 moves the selection, as in IntelliJ IDEA",
                EndObject,
            EndGroup,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Colours",
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, d.g[SWID_LIST] = (struct Gadget *)ListBrowserObject,
                        GA_ID, SWID_LIST, GA_RelVerify, TRUE,
                        LISTBROWSER_Labels, &d.list,
                        LISTBROWSER_ColumnInfo, ci,
                        LISTBROWSER_ShowSelected, TRUE,
                        LISTBROWSER_Selected, 0,
                        LISTBROWSER_MinVisible, 12,
                    EndObject,
                    /* Room for the longest name. */
                    CHILD_MinWidth, IGraphics->TextLength(&m_s->RastPort, "Explorer: not exported, dark background", 39) + 40,
                    LAYOUT_AddChild, VGroupObject,
                        LAYOUT_AddChild, d.g[SWID_SWATCH] = (struct Gadget *)SpaceObject,
                            GA_ID, SWID_SWATCH,
                            SPACE_MinWidth, 64,
                            SPACE_MinHeight, 32,
                            SPACE_RenderHook, &swatchhook,
                            SPACE_BevelStyle, BVS_BOX,
                        EndObject,
                        LAYOUT_AddChild, d.g[SWID_R] = (struct Gadget *)SliderObject,
                            GA_ID, SWID_R, GA_RelVerify, TRUE,
                            SLIDER_Min, 0, SLIDER_Max, 255,
                            SLIDER_Orientation, SLIDER_HORIZONTAL,
                            SLIDER_LevelFormat, "%3ld", SLIDER_LevelPlace, PLACETEXT_RIGHT, SLIDER_LevelMaxLen, 3,
                        EndObject,
                        Label("Red"),
                        LAYOUT_AddChild, d.g[SWID_G] = (struct Gadget *)SliderObject,
                            GA_ID, SWID_G, GA_RelVerify, TRUE,
                            SLIDER_Min, 0, SLIDER_Max, 255,
                            SLIDER_Orientation, SLIDER_HORIZONTAL,
                            SLIDER_LevelFormat, "%3ld", SLIDER_LevelPlace, PLACETEXT_RIGHT, SLIDER_LevelMaxLen, 3,
                        EndObject,
                        Label("Green"),
                        LAYOUT_AddChild, d.g[SWID_B] = (struct Gadget *)SliderObject,
                            GA_ID, SWID_B, GA_RelVerify, TRUE,
                            SLIDER_Min, 0, SLIDER_Max, 255,
                            SLIDER_Orientation, SLIDER_HORIZONTAL,
                            SLIDER_LevelFormat, "%3ld", SLIDER_LevelPlace, PLACETEXT_RIGHT, SLIDER_LevelMaxLen, 3,
                        EndObject,
                        Label("Blue"),
                        LAYOUT_AddChild, d.g[SWID_SCREENPEN] = (struct Gadget *)CheckBoxObject,
                            GA_ID, SWID_SCREENPEN, GA_RelVerify, TRUE,
                            GA_Text, "The screen's colour",
                            GA_HintInfo, "The grid in the screen's dark edge colour",
                        EndObject,
                        LAYOUT_AddChild, ButtonObject, GA_ID, SWID_DEFAULT, GA_RelVerify, TRUE,
                            GA_Text, "D_efault", GA_HintInfo, "This colour as it was at first", EndObject,
                        LAYOUT_AddChild, SpaceObject, EndObject,
                    EndGroup,
                    CHILD_WeightedWidth, 0,
                EndGroup,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, d.g[SWID_CHECK] = (struct Gadget *)IntegerObject,
                        GA_ID, SWID_CHECK, GA_TabCycle, TRUE,
                        INTEGER_Number, d.col.checksize,
                        INTEGER_Minimum, CHECK_MIN, INTEGER_Maximum, CHECK_MAX,
                    EndObject,
                    Label("Checkerboard square (pixels)"),
                    LAYOUT_AddChild, SpaceObject, EndObject,
                    LAYOUT_AddChild, ButtonObject, GA_ID, SWID_ALLDEFAULT, GA_RelVerify, TRUE,
                        GA_Text, "_All colours default", EndObject,
                    CHILD_WeightedWidth, 0,
                EndGroup,
                CHILD_WeightedHeight, 0,
            EndGroup,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, ButtonObject, GA_ID, DLG_OK, GA_RelVerify, TRUE, GA_Text, "_OK", EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
                LAYOUT_AddChild, ButtonObject, GA_ID, DLG_CANCEL, GA_RelVerify, TRUE, GA_Text, "_Cancel", EndObject,
                CHILD_WeightedWidth, 0,
            EndGroup,
            CHILD_WeightedHeight, 0,
        EndGroup,
    EndObject;
    if (dlg == NULL)
    {
        IListBrowser->FreeListBrowserList(&d.list);
        IListBrowser->FreeLBColumnInfo(ci);
        return;
    }
    /* The first colour in the editor, the screen's parts as they may be. */
    d.sel = 0;
    {
        uint32 c = Shown(&d, 0);

        IIntuition->SetAttrs((Object *)d.g[SWID_R], SLIDER_Level, (c >> 16) & 0xFF, TAG_DONE);
        IIntuition->SetAttrs((Object *)d.g[SWID_G], SLIDER_Level, (c >> 8) & 0xFF, TAG_DONE);
        IIntuition->SetAttrs((Object *)d.g[SWID_B], SLIDER_Level, c & 0xFF, TAG_DONE);
        IIntuition->SetAttrs((Object *)d.g[SWID_SCREENPEN], GA_Disabled, TRUE, TAG_DONE);
        dark = m_cfg->GetDark();
        IIntuition->SetAttrs((Object *)d.g[SWID_OWN], GA_Disabled, dark || d.forced,
            GA_Selected, m_ownscreen || dark, TAG_DONE);
        IIntuition->SetAttrs((Object *)d.g[SWID_DARK], GA_Disabled, d.forced && !m_ownscreen, TAG_DONE);
    }
    ok = RunDialog(dlg, NULL, NULL, SettingsGadget, &d);
    if (ok)
    {
        d.col.checksize = (int32)Get(d.g[SWID_CHECK], INTEGER_Number);
        if (d.col.checksize < CHECK_MIN || d.col.checksize > CHECK_MAX)
            d.col.checksize = CHECK_DEFAULT;
        dark = Get(d.g[SWID_DARK], GA_Selected) != 0;
        own = Get(d.g[SWID_OWN], GA_Selected) != 0 || dark;
        bg = (int)Get(d.g[SWID_PREVBG], CHOOSER_Selected);
        selopen = Get(d.g[SWID_SELOPEN], GA_Selected) != 0;
        f6keys = Get(d.g[SWID_F6KEYS], GA_Selected) != 0;
    }
    IIntuition->DisposeObject(dlg);
    IListBrowser->FreeListBrowserList(&d.list);
    IListBrowser->FreeLBColumnInfo(ci);
    if (!ok)
        return;
    darkcols = memcmp(&d.col.rgb[UIC_DARK0], &g_uicol.rgb[UIC_DARK0], 16 * sizeof(uint32)) != 0;
    if (memcmp(&d.col, &g_uicol, sizeof(d.col)) != 0)
    {
        g_uicol = d.col;
        /* What shows the colours, drawn anew. */
        ObtainRedPen();
        UpdateLayerList();
        BuildExplorer(NULL, -1);
        Redraw();
    }
    SetPreviewBackground(bg);
    if (selopen != m_cfg->GetSelectOpen())
    {
        m_cfg->SetSelectOpen(selopen);
        ExplorerShowTab();
    }
    m_cfg->SetF6Keys(f6keys);
    /* The screen: after the input, as with the menu items before. */
    if (dark != m_cfg->GetDark() || (dark && darkcols))
    {
        m_cfg->SetDark(dark);
        m_wantown = own;
        m_switchscreen = m_switchdark = TRUE;
    }
    else if (own != m_ownscreen && !m_screenforced)
        m_switchscreen = TRUE;
    m_cfg->SaveConfig(this);
}
