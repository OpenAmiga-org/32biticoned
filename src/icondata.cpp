/* Icon > Edit Icon Data...: the icon's Workbench data (type, default
   tool, stack, tool types, position, frame and the drawer window). It
   goes into the icon's DiskObject, so Save, Export and Build write it
   and the .iced file keeps it; an icon opened from a .info starts with
   that file's data. */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <gadgets/listbrowser.h>
#include <workbench/workbench.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/listbrowser.h>
#include <proto/layout.h>
#include "gui.h"
#include "project.h"
#include "workspace.h"

/* RunDialog's button ids (explorer.cpp): 1 OK, 2 Cancel; 3 and 4 are
   its text field and list, so this window's own start at 20. */
#define IDD_USE      1
#define IDD_CANCEL   2
enum
{
    IDD_TYPE = 20, IDD_TOOL, IDD_STACK, IDD_TTLIST, IDD_TTTEXT, IDD_TTNEW, IDD_TTDEL,
    IDD_FIXED, IDD_X, IDD_Y, IDD_FRAMELESS, IDD_LEFT, IDD_TOP, IDD_WIDTH, IDD_HEIGHT,
    IDD_VIEW, IDD_SHOW, IDD_NUM
};

/* The types in the chooser, in Workbench's order (WBDISK is 1). Not
   WBAPPICON: Workbench makes those while it runs, and icon.library
   saves one as a project. */
static CONST_STRPTR typenames[] =
{
    "Disk", "Drawer", "Tool", "Project", "Garbage", "Device", "Kick", NULL
};
static CONST_STRPTR viewnames[] =
{
    "Default", "Icons", "Name", "Date", "Size", "Type", NULL
};
static CONST_STRPTR shownames[] =
{
    "Default", "Only icons", "All files", NULL
};

struct IconDlg
{
    struct Gadget *g[IDD_NUM];
    struct List list;
    struct Node *sel;           /* the tool type being edited, or NULL */
};

static uint32 Get(struct Gadget *g, uint32 attr)
{
    uint32 v = 0;

    IIntuition->GetAttr(attr, (Object *)g, &v);
    return v;
}

/* Only what the type uses can be changed. */
static void TypeParts(struct IconDlg *d, struct Window *win)
{
    int type = (int)Get(d->g[IDD_TYPE], CHOOSER_Selected) + WBDISK;
    BOOL drawer = type == WBDISK || type == WBDRAWER || type == WBGARBAGE;
    BOOL fixed = Get(d->g[IDD_FIXED], GA_Selected) != 0;
    int i;

    IIntuition->RefreshSetGadgetAttrs(d->g[IDD_TOOL], win, NULL, GA_Disabled,
        type != WBPROJECT && type != WBDISK, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(d->g[IDD_STACK], win, NULL, GA_Disabled,
        type != WBTOOL && type != WBPROJECT, TAG_DONE);
    for (i = IDD_LEFT; i <= IDD_SHOW; i++)
        IIntuition->RefreshSetGadgetAttrs(d->g[i], win, NULL, GA_Disabled, !drawer, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(d->g[IDD_X], win, NULL, GA_Disabled, !fixed, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(d->g[IDD_Y], win, NULL, GA_Disabled, !fixed, TAG_DONE);
}

/* The text field shows the selected tool type. */
static void ShowSelected(struct IconDlg *d, struct Window *win)
{
    STRPTR text = NULL;

    if (d->sel != NULL)
        IListBrowser->GetListBrowserNodeAttrs(d->sel, LBNA_Column, 0, LBNCA_Text, &text, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(d->g[IDD_TTTEXT], win, NULL,
        STRINGA_TextVal, text != NULL ? (char *)text : "", GA_Disabled, d->sel == NULL, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(d->g[IDD_TTDEL], win, NULL, GA_Disabled, d->sel == NULL, TAG_DONE);
}

/* The list is taken from the gadget while it changes. */
static void Detach(struct IconDlg *d, struct Window *win)
{
    IIntuition->SetGadgetAttrs(d->g[IDD_TTLIST], win, NULL, LISTBROWSER_Labels, ~0, TAG_DONE);
}

static void Attach(struct IconDlg *d, struct Window *win)
{
    IIntuition->RefreshSetGadgetAttrs(d->g[IDD_TTLIST], win, NULL, LISTBROWSER_Labels, &d->list,
        LISTBROWSER_SelectedNode, d->sel, TAG_DONE);
}

/* The text field goes back into its line: on Return, and before
   another line is chosen or a new one made. */
static void Commit(struct IconDlg *d, struct Window *win)
{
    STRPTR text, old = NULL;

    if (d->sel == NULL)
        return;
    text = (STRPTR)Get(d->g[IDD_TTTEXT], STRINGA_TextVal);
    if (text == NULL)
        text = (STRPTR)"";
    IListBrowser->GetListBrowserNodeAttrs(d->sel, LBNA_Column, 0, LBNCA_Text, &old, TAG_DONE);
    if (old != NULL && strcmp((char *)old, (char *)text) == 0)
        return;
    Detach(d, win);
    IListBrowser->SetListBrowserNodeAttrs(d->sel, LBNA_Column, 0, LBNCA_CopyText, TRUE,
        LBNCA_Text, text, TAG_DONE);
    Attach(d, win);
}

static int IconGadget(struct Window *win, uint32 id, uint16 code, void *data)
{
    struct IconDlg *d = (struct IconDlg *)data;
    struct Node *node;
    int n;

    switch (id)
    {
    case IDD_TYPE:
    case IDD_FIXED:
        TypeParts(d, win);
        break;
    case IDD_TTLIST:
        /* The line clicked, before Commit puts back the old selection. */
        node = (struct Node *)Get(d->g[IDD_TTLIST], LISTBROWSER_SelectedNode);
        Commit(d, win);
        d->sel = node;
        Attach(d, win);
        ShowSelected(d, win);
        break;
    case IDD_TTTEXT:
        /* The edited line goes into the list. */
        Commit(d, win);
        break;
    case IDD_TTNEW:
        for (n = 0, node = d->list.lh_Head; node->ln_Succ != NULL; node = node->ln_Succ)
            n++;
        Commit(d, win);
        if (n >= MAXTOOLTYPES)
        {
            IIntuition->DisplayBeep(NULL);
            break;
        }
        if ((node = IListBrowser->AllocListBrowserNode(1, LBNA_Column, 0,
                LBNCA_CopyText, TRUE, LBNCA_Text, "", TAG_DONE)) == NULL)
            break;
        Detach(d, win);
        IExec->AddTail(&d->list, node);
        d->sel = node;
        Attach(d, win);
        ShowSelected(d, win);
        IIntuition->ActivateGadget(d->g[IDD_TTTEXT], win, NULL);
        break;
    case IDD_TTDEL:
        if (d->sel == NULL)
            break;
        Detach(d, win);
        IExec->Remove(d->sel);
        IListBrowser->FreeListBrowserNode(d->sel);
        d->sel = NULL;
        Attach(d, win);
        ShowSelected(d, win);
        break;
    }
    return 0;
}

/* Edit Icon Data: Use puts the data into the icon. */
void CGUI :: EditIconData()
{
    struct IconInfo *ii;
    struct IconDlg d;
    struct Node *node;
    Object *dlg, *buttons;
    int i;
    BOOL ok;

    if (m_proj == NULL || m_proj->IsImage())
        return;
    if ((ii = (struct IconInfo *)malloc(sizeof(*ii))) == NULL)
        return;
    if (!m_proj->GetIconInfo(ii))
    {
        free(ii);
        return;
    }
    if (ii->cut)
    {
        char text[160];

        snprintf(text, sizeof(text), "This icon has more than %d tool types, or lines longer than\n"
            "%d characters. Use would keep only what the window shows.", MAXTOOLTYPES, TOOLTYPELEN - 1);
        if (Ask(MainWindow(), "%s", "Edit|Cancel", text) != 0)
            ii->cut = FALSE;
    }
    if (ii->cut)
    {
        free(ii);
        return;
    }
    memset(&d, 0, sizeof(d));
    IExec->NewList(&d.list);
    for (i = 0; i < ii->numtt; i++)
        if ((node = IListBrowser->AllocListBrowserNode(1, LBNA_Column, 0,
                LBNCA_CopyText, TRUE, LBNCA_Text, ii->tt[i], TAG_DONE)) != NULL)
            IExec->AddTail(&d.list, node);
    if (ii->type < WBDISK || ii->type > WBKICK)
        ii->type = WBPROJECT;
    if (ii->viewmode > DDVM_BYTYPE)
        ii->viewmode = DDVM_BYDEFAULT;
    if (ii->show > DDFLAGS_SHOWALL)
        ii->show = DDFLAGS_SHOWDEFAULT;
    buttons = HGroupObject,
        LAYOUT_AddChild, ButtonObject, GA_ID, IDD_USE, GA_RelVerify, TRUE, GA_Text, "_Use", EndObject,
        CHILD_WeightedWidth, 0,
        LAYOUT_AddChild, SpaceObject, EndObject,
        LAYOUT_AddChild, ButtonObject, GA_ID, IDD_CANCEL, GA_RelVerify, TRUE, GA_Text, "_Cancel", EndObject,
        CHILD_WeightedWidth, 0,
    EndGroup;
    dlg = WindowObject,
        WA_Title, "Edit icon data",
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
                LAYOUT_AddChild, d.g[IDD_TYPE] = (struct Gadget *)ChooserObject,
                    GA_ID, IDD_TYPE, GA_RelVerify, TRUE,
                    CHOOSER_LabelArray, typenames,
                    CHOOSER_Selected, ii->type - WBDISK,
                EndObject,
                Label("Type"),
                LAYOUT_AddChild, d.g[IDD_TOOL] = (struct Gadget *)StringObject,
                    GA_ID, IDD_TOOL, GA_TabCycle, TRUE,
                    STRINGA_TextVal, ii->deftool, STRINGA_MaxChars, TOOLTYPELEN,
                EndObject,
                Label("Default tool"),
                LAYOUT_AddChild, d.g[IDD_STACK] = (struct Gadget *)IntegerObject,
                    GA_ID, IDD_STACK, GA_TabCycle, TRUE,
                    INTEGER_Number, ii->stack, INTEGER_Minimum, 0, INTEGER_Maximum, 0x7FFFFFFF,
                EndObject,
                Label("Stack"),
            EndGroup,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Tool types",
                LAYOUT_AddChild, d.g[IDD_TTLIST] = (struct Gadget *)ListBrowserObject,
                    GA_ID, IDD_TTLIST, GA_RelVerify, TRUE,
                    LISTBROWSER_Labels, &d.list,
                    LISTBROWSER_ShowSelected, TRUE,
                EndObject,
                CHILD_MinHeight, 110,
                LAYOUT_AddChild, d.g[IDD_TTTEXT] = (struct Gadget *)StringObject,
                    GA_ID, IDD_TTTEXT, GA_RelVerify, TRUE, GA_Disabled, TRUE,
                    STRINGA_MaxChars, TOOLTYPELEN,
                EndObject,
                CHILD_WeightedHeight, 0,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, d.g[IDD_TTNEW] = (struct Gadget *)ButtonObject,
                        GA_ID, IDD_TTNEW, GA_RelVerify, TRUE, GA_Text, "_New",
                    EndObject,
                    LAYOUT_AddChild, d.g[IDD_TTDEL] = (struct Gadget *)ButtonObject,
                        GA_ID, IDD_TTDEL, GA_RelVerify, TRUE, GA_Text, "_Delete", GA_Disabled, TRUE,
                    EndObject,
                EndGroup,
                CHILD_WeightedHeight, 0,
            EndGroup,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "On Workbench",
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, d.g[IDD_FIXED] = (struct Gadget *)CheckBoxObject,
                        GA_ID, IDD_FIXED, GA_RelVerify, TRUE, GA_Text, "_Fixed position",
                        GA_Selected, ii->fixed,
                    EndObject,
                    CHILD_WeightedWidth, 0,
                    LAYOUT_AddChild, d.g[IDD_X] = (struct Gadget *)IntegerObject,
                        GA_ID, IDD_X, GA_TabCycle, TRUE,
                        INTEGER_Number, ii->x, INTEGER_Minimum, -32768, INTEGER_Maximum, 32767,
                    EndObject,
                    Label("X"),
                    LAYOUT_AddChild, d.g[IDD_Y] = (struct Gadget *)IntegerObject,
                        GA_ID, IDD_Y, GA_TabCycle, TRUE,
                        INTEGER_Number, ii->y, INTEGER_Minimum, -32768, INTEGER_Maximum, 32767,
                    EndObject,
                    Label("Y"),
                EndGroup,
                LAYOUT_AddChild, d.g[IDD_FRAMELESS] = (struct Gadget *)CheckBoxObject,
                    GA_ID, IDD_FRAMELESS, GA_RelVerify, TRUE, GA_Text, "Fra_meless",
                    GA_Selected, ii->frameless,
                EndObject,
            EndGroup,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Drawer window",
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, d.g[IDD_LEFT] = (struct Gadget *)IntegerObject,
                        GA_ID, IDD_LEFT, GA_TabCycle, TRUE,
                        INTEGER_Number, ii->left, INTEGER_Minimum, -32768, INTEGER_Maximum, 32767,
                    EndObject,
                    Label("Left"),
                    LAYOUT_AddChild, d.g[IDD_TOP] = (struct Gadget *)IntegerObject,
                        GA_ID, IDD_TOP, GA_TabCycle, TRUE,
                        INTEGER_Number, ii->top, INTEGER_Minimum, -32768, INTEGER_Maximum, 32767,
                    EndObject,
                    Label("Top"),
                EndGroup,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, d.g[IDD_WIDTH] = (struct Gadget *)IntegerObject,
                        GA_ID, IDD_WIDTH, GA_TabCycle, TRUE,
                        INTEGER_Number, ii->width, INTEGER_Minimum, 0, INTEGER_Maximum, 32767,
                    EndObject,
                    Label("Width"),
                    LAYOUT_AddChild, d.g[IDD_HEIGHT] = (struct Gadget *)IntegerObject,
                        GA_ID, IDD_HEIGHT, GA_TabCycle, TRUE,
                        INTEGER_Number, ii->height, INTEGER_Minimum, 0, INTEGER_Maximum, 32767,
                    EndObject,
                    Label("Height"),
                EndGroup,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, d.g[IDD_VIEW] = (struct Gadget *)ChooserObject,
                        GA_ID, IDD_VIEW, GA_RelVerify, TRUE,
                        CHOOSER_LabelArray, viewnames,
                        CHOOSER_Selected, ii->viewmode,
                    EndObject,
                    Label("View by"),
                    LAYOUT_AddChild, d.g[IDD_SHOW] = (struct Gadget *)ChooserObject,
                        GA_ID, IDD_SHOW, GA_RelVerify, TRUE,
                        CHOOSER_LabelArray, shownames,
                        CHOOSER_Selected, ii->show,
                    EndObject,
                    Label("Show"),
                EndGroup,
            EndGroup,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, buttons,
            CHILD_WeightedHeight, 0,
        EndGroup,
    EndObject;
    if (dlg == NULL)
    {
        IListBrowser->FreeListBrowserList(&d.list);
        free(ii);
        return;
    }
    /* The parts the type does not use start disabled. */
    {
        int type = ii->type;
        BOOL drawer = type == WBDISK || type == WBDRAWER || type == WBGARBAGE;

        IIntuition->SetAttrs((Object *)d.g[IDD_TOOL], GA_Disabled, type != WBPROJECT && type != WBDISK, TAG_DONE);
        IIntuition->SetAttrs((Object *)d.g[IDD_STACK], GA_Disabled, type != WBTOOL && type != WBPROJECT, TAG_DONE);
        for (i = IDD_LEFT; i <= IDD_SHOW; i++)
            IIntuition->SetAttrs((Object *)d.g[i], GA_Disabled, !drawer, TAG_DONE);
        IIntuition->SetAttrs((Object *)d.g[IDD_X], GA_Disabled, !ii->fixed, TAG_DONE);
        IIntuition->SetAttrs((Object *)d.g[IDD_Y], GA_Disabled, !ii->fixed, TAG_DONE);
    }
    ok = RunDialog(dlg, NULL, NULL, IconGadget, &d);
    if (ok)
    {
        STRPTR s;

        ii->type = (int)Get(d.g[IDD_TYPE], CHOOSER_Selected) + WBDISK;
        s = (STRPTR)Get(d.g[IDD_TOOL], STRINGA_TextVal);
        snprintf(ii->deftool, sizeof(ii->deftool), "%s", s != NULL ? (char *)s : "");
        ii->stack = (int32)Get(d.g[IDD_STACK], INTEGER_Number);
        /* A line still being typed counts too. */
        if (d.sel != NULL)
        {
            s = (STRPTR)Get(d.g[IDD_TTTEXT], STRINGA_TextVal);
            IListBrowser->SetListBrowserNodeAttrs(d.sel, LBNA_Column, 0, LBNCA_CopyText, TRUE,
                LBNCA_Text, s != NULL ? (char *)s : "", TAG_DONE);
        }
        ii->numtt = 0;
        for (node = d.list.lh_Head; node->ln_Succ != NULL && ii->numtt < MAXTOOLTYPES; node = node->ln_Succ)
        {
            s = NULL;
            IListBrowser->GetListBrowserNodeAttrs(node, LBNA_Column, 0, LBNCA_Text, &s, TAG_DONE);
            /* Empty lines are left out. */
            if (s != NULL && s[0] != '\0')
                snprintf(ii->tt[ii->numtt++], TOOLTYPELEN, "%s", (char *)s);
        }
        ii->fixed = Get(d.g[IDD_FIXED], GA_Selected) != 0;
        ii->x = (int32)Get(d.g[IDD_X], INTEGER_Number);
        ii->y = (int32)Get(d.g[IDD_Y], INTEGER_Number);
        ii->frameless = Get(d.g[IDD_FRAMELESS], GA_Selected) != 0;
        ii->left = (int32)Get(d.g[IDD_LEFT], INTEGER_Number);
        ii->top = (int32)Get(d.g[IDD_TOP], INTEGER_Number);
        ii->width = (int32)Get(d.g[IDD_WIDTH], INTEGER_Number);
        ii->height = (int32)Get(d.g[IDD_HEIGHT], INTEGER_Number);
        ii->viewmode = (uint16)Get(d.g[IDD_VIEW], CHOOSER_Selected);
        ii->show = Get(d.g[IDD_SHOW], CHOOSER_Selected);
    }
    IIntuition->DisposeObject(dlg);
    IListBrowser->FreeListBrowserList(&d.list);
    if (ok)
    {
        if (m_proj->SetIconInfo(ii))
            MarkChanged();
        else
            Ask(MainWindow(), "Not enough memory for the icon data.", "OK", NULL);
    }
    free(ii);
}
