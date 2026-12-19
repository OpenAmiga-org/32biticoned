/* Batch actions in the explorer (its menu's Batch submenu): on the
   icons of the selection, as Build takes them (a drawer: all the icons
   in it and its drawers; below the last entry: the whole project). They
   change the files on disk and cannot be undone: iconed says how many
   icons will change and asks once. An icon open in a tab with changes
   that are not saved is left out; an open tab without changes is loaded
   again afterwards. At the end iconed says what it did and lists the
   icons it left out or could not change. */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <gadgets/listbrowser.h>
#include <workbench/workbench.h>
#include <workbench/icon.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/listbrowser.h>
#include <proto/dos.h>
#include "gui.h"
#include "project.h"
#include "workspace.h"

/* RunDialog's ids: 1 OK, 2 Cancel, 3 and 4 its text field and list. */
#define BID_OK      1
#define BID_CANCEL  2
#define BID_LIST    4
enum
{
    BID_MODE = 20,
    BID_TYPEON, BID_TYPE, BID_TOOLON, BID_TOOL, BID_STACKON, BID_STACK,
    BID_SETON, BID_SET, BID_REMON, BID_REM, BID_POSON, BID_FRAMEON, BID_FRAME,
    BID_NUM
};

/* What is left out or failed, for the report: the first lines, then a
   count of the rest. */
#define NOTELINES 10
struct BatchNotes
{
    char text[NOTELINES * 160];
    int listed, more;
};

static void Note(struct BatchNotes *bn, const char *rel, const char *why)
{
    size_t l = strlen(bn->text);

    if (bn->listed >= NOTELINES)
    {
        bn->more++;
        return;
    }
    snprintf(bn->text + l, sizeof(bn->text) - l, "\n%.100s: %s", rel[0] != '\0' ? rel : "(project)", why);
    bn->listed++;
}

/* One icon of the batch: its files and its tab. */
struct BatchIcon
{
    char base[1024];        /* without .info */
    char info[1024], iced[1024];
    BOOL hasinfo, hasiced;
    int tab;                /* -1: not open (else its first tab) */
    BOOL unsaved;           /* a tab of it has changes not saved */
};

BOOL CGUI :: BatchIconState(const char *rel, struct BatchIcon *bi)
{
    if (!ProjPath(rel, "", bi->base, sizeof(bi->base)) || !ProjPath(rel, ".info", bi->info, sizeof(bi->info)) ||
        !ProjPath(rel, LAYERS_SUFFIX, bi->iced, sizeof(bi->iced)))
        return FALSE;
    bi->hasinfo = Exists(bi->info);
    bi->hasiced = Exists(bi->iced);
    bi->tab = FindTab(rel);
    bi->unsaved = FALSE;
    for (int i = 0; i < m_numdocs; i++)
        if (TabOf(i, rel) && (i == m_curdoc ? m_changed : m_docs[i].changed))
            bi->unsaved = TRUE;
    return TRUE;
}

/* Tab i shows the project icon rel. */
BOOL CGUI :: TabOf(int i, const char *rel)
{
    CProject *p = i == m_curdoc ? m_proj : m_docs[i].proj;
    char r[EXP_RELLEN];

    return !p->IsImage() && InProject(p, r, sizeof(r)) && strcasecmp(r, rel) == 0;
}

/* After a batch changed icon rel on disk: each tab of it loaded again
   (none has changes, or the icon was left out). FALSE when one could
   not be: said in the report. */
BOOL CGUI :: ReloadTabs(const char *rel, struct BatchNotes *bn)
{
    BOOL ok = TRUE;

    for (int i = 0; i < m_numdocs; i++)
        if (TabOf(i, rel) && !ReloadTab(i))
            ok = FALSE;
    if (!ok)
        Note(bn, rel, "changed, but its open tab could not be loaded again:\n  close it without saving");
    return ok;
}

/* A tab without changes, its icon changed on disk: loaded again (from
   the .iced file, else the .info), in its place. Its undo goes. */
BOOL CGUI :: ReloadTab(int i)
{
    CProject *p, *old;
    char name[1024], iced[1024], shared[1024];
    struct Node *node;
    int cur = m_curdoc, s;

    if (i < 0 || i >= m_numdocs)
        return FALSE;
    old = i == m_curdoc ? m_proj : m_docs[i].proj;
    if (old->IsImage())
        return TRUE;
    snprintf(name, sizeof(name), "%s", old->GetName());
    if (strlen(name) + strlen(LAYERS_SUFFIX) >= sizeof(iced))
        return FALSE;
    snprintf(iced, sizeof(iced), "%s" LAYERS_SUFFIX, name);
    p = new CProject;
    if (Exists(iced) ? p->LoadProject(iced, SharedDir(shared, sizeof(shared)) ? shared : NULL) != SUCCESS :
        p->LoadDiskIcon(name) != SUCCESS)
    {
        delete p;
        return FALSE;       /* it stays as it was */
    }
    p->SetName(name);
    /* The explorer's selection stays: the tabs it would follow are
       only passed through. */
    m_expshown = old;
    SwitchDoc(i);
    CancelStroke();
    EndPolygon();
    ClearSelection();
    for (s = 0; s < 2; s++)
        while ((node = IExec->RemHead(&m_undobuffer[s])) != NULL)
            FreeOperation(node);
    m_currentop[0] = m_currentop[1] = NULL;
    FreeLayersUndo(m_proj);
    m_proj->FreeIcon();
    delete m_proj;
    m_proj = m_docs[m_curdoc].proj = p;
    m_expshown = p;
    m_changed = FALSE;
    m_begin = FALSE;
    CopyARGBToAlpha();
    CopyBuffer(0);
    CopyBuffer(1);
    SetupLayers();
    ShowDoc();
    if (cur != m_curdoc)
        m_expshown = m_docs[cur].proj;
    SwitchDoc(cur);
    return TRUE;
}

/* The icons the batch works on: the selection with e in it (else e
   alone), or the whole project for the root. */
int CGUI :: BatchIcons(struct ExpEntry *e, char (**rels)[EXP_RELLEN])
{
    struct ExpEntry *list, root;
    int n, count;

    *rels = NULL;
    if (e == &m_exproot)
    {
        memset(&root, 0, sizeof(root));
        root.kind = EXP_DRAWER;
        return CollectIcons(&root, 1, rels);
    }
    if ((n = CollectEntries(e, &list)) <= 0)
        return 0;
    count = CollectIcons(list, n, rels);
    free(list);
    return count;
}

/* The report at the end. */
void CGUI :: BatchReport(const char *done, struct BatchNotes *bn)
{
    char text[sizeof(bn->text) + 240];

    snprintf(text, sizeof(text), "%s%s%s", done, bn->listed > 0 ? "\n" : "", bn->text);
    if (bn->more > 0)
    {
        size_t l = strlen(text);

        snprintf(text + l, sizeof(text) - l, "\n... and %ld more.", (long)bn->more);
    }
    Ask(MainWindow(), "%s", "OK", (APTR)text);
}

static void Busy(Object *win, BOOL on)
{
    IIntuition->SetAttrs(win, WA_BusyPointer, on, TAG_DONE);
}

/* ---- 1. Export -------------------------------------------------------- */

/* Each icon with a .iced file: its .info written from its visible
   layers, beside it. */
void CGUI :: BatchExport(char (*rels)[EXP_RELLEN], int n)
{
    struct BatchNotes bn = {"", 0, 0};
    struct BatchIcon bi;
    char text[300], shared[1024];
    BOOL haveshared = SharedDir(shared, sizeof(shared)), skipold = FALSE;
    int i, m, todo = 0, existing = 0, a, done = 0, kept = 0;
    CProject *p;

    for (i = 0; i < n; i++)
        if (BatchIconState(rels[i], &bi) && bi.hasiced && !bi.unsaved)
        {
            todo++;
            if (bi.hasinfo)
                existing++;
        }
    if (todo == 0)
    {
        Ask(MainWindow(), "None of these icons can be exported:\n"
            "an icon needs its .iced file, saved.", "OK", NULL);
        return;
    }
    if (existing > 0 && (m_projflags & PROJF_NOEXPORTASK) == 0)
    {
        snprintf(text, sizeof(text), "Export %ld icon(s)?\n%ld of them have an icon (.info) already.",
            (long)todo, (long)existing);
        if ((a = Ask(MainWindow(), "%s", "Replace all|Skip existing|Cancel", (APTR)text)) == 0)
            return;
        skipold = a == 2;
    }
    else
    {
        snprintf(text, sizeof(text), "Export %ld icon(s)?", (long)todo);
        if (Ask(MainWindow(), "%s", "Export|Cancel", (APTR)text) == 0)
            return;
    }
    Busy(m_win, TRUE);
    for (i = 0; i < n; i++)
    {
        if (!BatchIconState(rels[i], &bi))
        {
            Note(&bn, rels[i], "name too long");
            continue;
        }
        if (!bi.hasiced)
        {
            Note(&bn, rels[i], "no .iced file");
            continue;
        }
        if (bi.unsaved)
        {
            Note(&bn, rels[i], "changes not saved");
            continue;
        }
        if (bi.hasinfo && skipold)
        {
            kept++;
            continue;
        }
        p = new CProject;
        if (p->LoadProject(bi.iced, haveshared ? shared : NULL) != SUCCESS)
        {
            delete p;
            Note(&bn, rels[i], "could not be read");
            continue;
        }
        if ((m = p->FirstMissing()) >= 0)
        {
            char why[SHAREDNAMELEN + 32];

            snprintf(why, sizeof(why), "shared layer %s is missing", p->GetLayer(m)->shared);
            Note(&bn, rels[i], why);
        }
        else if (p->SaveIcon(bi.base) != 0)
            done++;
        else
        {
            Note(&bn, rels[i], "could not be written");
        }
        FreeLayersUndo(p);
        p->FreeIcon();
        delete p;
    }
    Busy(m_win, FALSE);
    BuildExplorer(NULL, -1);
    if (kept > 0)
        snprintf(text, sizeof(text), "%ld icon(s) exported, %ld kept as they were.", (long)done, (long)kept);
    else
        snprintf(text, sizeof(text), "%ld icon(s) exported.", (long)done);
    BatchReport(text, &bn);
}

/* ---- 3. Make layered -------------------------------------------------- */

/* Each icon with only a .info gets a .iced file, its images as the
   first layer (as opening and saving it does); the .info stays. */
void CGUI :: BatchLayered(char (*rels)[EXP_RELLEN], int n)
{
    struct BatchNotes bn = {"", 0, 0};
    struct BatchIcon bi;
    char text[200];
    int i, todo = 0, done = 0;
    CProject *p;
    BOOL ok;

    for (i = 0; i < n; i++)
        if (BatchIconState(rels[i], &bi) && bi.hasinfo && !bi.hasiced && !bi.unsaved)
            todo++;
    if (todo == 0)
    {
        Ask(MainWindow(), "These icons all have their .iced file already\n"
            "(or are open with changes that are not saved).", "OK", NULL);
        return;
    }
    snprintf(text, sizeof(text), "Make %ld icon(s) layered?\nEach gets a .iced file; the .info files stay as they are.", (long)todo);
    if (Ask(MainWindow(), "%s", "Go ahead|Cancel", (APTR)text) == 0)
        return;
    Busy(m_win, TRUE);
    for (i = 0; i < n; i++)
    {
        if (!BatchIconState(rels[i], &bi) || bi.hasiced || !bi.hasinfo)
            continue;       /* layered already */
        if (bi.unsaved)
        {
            Note(&bn, rels[i], "changes not saved");
            continue;
        }
        p = new CProject;
        if (p->LoadDiskIcon(bi.base) != SUCCESS)
        {
            delete p;
            Note(&bn, rels[i], "could not be read");
            continue;
        }
        ok = p->InitLayers() && p->SaveProject(bi.iced) == SUCCESS;
        FreeLayersUndo(p);
        p->FreeIcon();
        delete p;
        if (!ok)
        {
            Note(&bn, rels[i], "could not be written");
            continue;
        }
        done++;
        if (bi.tab >= 0)
            ReloadTabs(rels[i], &bn);
    }
    Busy(m_win, FALSE);
    BuildExplorer(NULL, -1);
    snprintf(text, sizeof(text), "%ld icon(s) made layered.", (long)done);
    BatchReport(text, &bn);
}

/* ---- 6. A shared layer in many icons ------------------------------------ */

enum {SHM_BOTTOM, SHM_TOP, SHM_REMOVE};

/* Which shared layer, and whether to add it (at the bottom or the top)
   or remove it. FALSE: cancelled, or there are none. */
BOOL CGUI :: AskBatchShared(char *name, size_t size, int *mode)
{
    static CONST_STRPTR modes[] = {"Add at the bottom", "Add at the top", "Remove", NULL};
    struct List list;
    struct Node *node;
    struct Gadget *lb = NULL, *ch = NULL;
    char dir[1024], *r;
    Object *dlg;
    BOOL ok = FALSE;

    if (!SharedDir(dir, sizeof(dir)))
        return FALSE;
    if (SharedLayerList(dir, &list) == 0)
    {
        Ask(MainWindow(), "This project has no shared layers yet.\n"
            "Make one with New shared layer... in the explorer.", "OK", NULL);
        return FALSE;
    }
    dlg = WindowObject,
        WA_Title, "Shared layer in many icons",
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
            LAYOUT_AddChild, lb = (struct Gadget *)ListBrowserObject,
                GA_ID, BID_LIST,
                GA_RelVerify, TRUE,
                LISTBROWSER_Labels, &list,
                LISTBROWSER_ShowSelected, TRUE,
                LISTBROWSER_SelectedNode, list.lh_Head,
            EndObject,
            CHILD_MinWidth, 300,
            CHILD_MinHeight, 160,
            LAYOUT_AddChild, ch = (struct Gadget *)ChooserObject,
                GA_ID, BID_MODE, GA_RelVerify, TRUE,
                CHOOSER_LabelArray, modes,
                CHOOSER_Selected, *mode,
            EndObject,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, ButtonObject, GA_ID, BID_OK, GA_RelVerify, TRUE, GA_Text, "_OK", EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
                LAYOUT_AddChild, ButtonObject, GA_ID, BID_CANCEL, GA_RelVerify, TRUE, GA_Text, "_Cancel", EndObject,
                CHILD_WeightedWidth, 0,
            EndGroup,
            CHILD_WeightedHeight, 0,
        EndGroup,
    EndObject;
    name[0] = '\0';
    if (dlg != NULL)
    {
        if (RunDialog(dlg, NULL, lb))
        {
            uint32 sel = 0;

            node = NULL;
            r = NULL;
            IIntuition->GetAttr(LISTBROWSER_SelectedNode, (Object *)lb, (uint32 *)&node);
            if (node != NULL)
                IListBrowser->GetListBrowserNodeAttrs(node, LBNA_UserData, &r, TAG_DONE);
            IIntuition->GetAttr(CHOOSER_Selected, (Object *)ch, &sel);
            if (r != NULL)
            {
                snprintf(name, size, "%s", r);
                *mode = (int)sel;
                ok = TRUE;
            }
        }
        IIntuition->DisposeObject(dlg);
    }
    FreeSharedLayerList(&list);
    return ok;
}

/* The shared layer name in each icon with a .iced file: added (at the
   bottom or the top) where it is not, or removed where it is. */
void CGUI :: BatchShared(char (*rels)[EXP_RELLEN], int n)
{
    static int mode = SHM_BOTTOM;
    struct BatchNotes bn = {"", 0, 0};
    struct BatchIcon bi;
    char name[SHAREDNAMELEN], shared[1024], text[SHAREDNAMELEN + 200];
    int i, j, todo = 0, done = 0, same = 0;
    struct IconLayer *l;
    CProject *p;
    BOOL ok;

    if (!AskBatchShared(name, sizeof(name), &mode) || !SharedDir(shared, sizeof(shared)))
        return;
    for (i = 0; i < n; i++)
        if (BatchIconState(rels[i], &bi) && bi.hasiced && !bi.unsaved)
            todo++;
    if (todo == 0)
    {
        Ask(MainWindow(), "None of these icons has a .iced file, saved:\n"
            "use Make layered first.", "OK", NULL);
        return;
    }
    snprintf(text, sizeof(text), mode == SHM_REMOVE ? "Remove the shared layer \"%s\"\nfrom %ld icon(s)?" :
        mode == SHM_TOP ? "Add the shared layer \"%s\"\nat the top of %ld icon(s)?" :
        "Add the shared layer \"%s\"\nat the bottom of %ld icon(s)?", name, (long)todo);
    if (Ask(MainWindow(), "%s\nThis cannot be undone.", "Go ahead|Cancel", (APTR)text) == 0)
        return;
    Busy(m_win, TRUE);
    for (i = 0; i < n; i++)
    {
        if (!BatchIconState(rels[i], &bi))
            continue;
        if (!bi.hasiced)
        {
            Note(&bn, rels[i], "no .iced file");
            continue;
        }
        if (bi.unsaved)
        {
            Note(&bn, rels[i], "changes not saved");
            continue;
        }
        p = new CProject;
        if (p->LoadProject(bi.iced, shared) != SUCCESS)
        {
            delete p;
            Note(&bn, rels[i], "could not be read");
            continue;
        }
        for (j = 0; j < p->GetNumLayers(); j++)
            if (p->IsShared(j) && strcasecmp(p->GetLayer(j)->shared, name) == 0)
                break;
        ok = FALSE;
        if (mode == SHM_REMOVE)
        {
            if (j == p->GetNumLayers())
                same++;     /* does not use it */
            else
            {
                /* Every copy of it, unless that leaves no layer. */
                int left = 0;

                for (int k = 0; k < p->GetNumLayers(); k++)
                    if (!(p->IsShared(k) && strcasecmp(p->GetLayer(k)->shared, name) == 0))
                        left++;
                if (left == 0)
                    Note(&bn, rels[i], "it has no other layer");
                else
                    for (j = p->GetNumLayers() - 1; j >= 0; j--)
                        if (p->IsShared(j) && strcasecmp(p->GetLayer(j)->shared, name) == 0)
                        {
                            if (j == p->GetCurLayer())
                            {
                                int k = 0;

                                while (p->IsShared(k) && strcasecmp(p->GetLayer(k)->shared, name) == 0)
                                    k++;
                                p->SetCurLayer(k);
                            }
                            if ((l = p->RemoveLayer(j)) != NULL)
                            {
                                p->FreeLayer(l);
                                ok = TRUE;
                            }
                        }
            }
        }
        else if (j < p->GetNumLayers())
            same++;         /* has it already */
        else if (p->GetNumLayers() >= MAXLAYERS)
            Note(&bn, rels[i], "it has the most layers an icon can have");
        else if ((l = p->NewSharedLayer(name)) != NULL)
        {
            if (p->InsertLayer(mode == SHM_TOP ? p->GetNumLayers() : 0, l))
            {
                p->ReloadShared(shared, name);
                ok = TRUE;
            }
            else
                p->FreeLayer(l);
        }
        if (ok)
        {
            if (p->SaveProject(bi.iced) == SUCCESS)
                done++;
            else
                Note(&bn, rels[i], "could not be written");
        }
        FreeLayersUndo(p);
        p->FreeIcon();
        delete p;
        if (ok && bi.tab >= 0)
            ReloadTabs(rels[i], &bn);
    }
    Busy(m_win, FALSE);
    BuildExplorer(NULL, -1);
    snprintf(text, sizeof(text), "%ld icon(s) changed, %ld %s.", (long)done, (long)same,
        mode == SHM_REMOVE ? "did not use it" : "had it already");
    BatchReport(text, &bn);
}

/* ---- 5. Icon data ----------------------------------------------------- */

/* The types, in Workbench's order (WBDISK is 1), as in Edit Icon Data. */
static CONST_STRPTR batchtypes[] =
{
    "Disk", "Drawer", "Tool", "Project", "Garbage", "Device", "Kick", NULL
};

/* What to set in every icon: only the parts that are ticked. */
struct BatchSet
{
    BOOL typeon, toolon, stackon, seton, remon, poson, frameon;
    int type;
    int32 stack;
    BOOL frameless;
    char tool[TOOLTYPELEN], set[TOOLTYPELEN], rem[TOOLTYPELEN];
};

static uint32 GetG(struct Gadget *g, uint32 attr)
{
    uint32 v = 0;

    IIntuition->GetAttr(attr, (Object *)g, &v);
    return v;
}

/* Changing a value ticks its box. */
/* The tick boxes the user clicked: a field typed into does not tick
   them again at Use. */
static BOOL datatouched[BID_NUM];

static int DataGadget(struct Window *win, uint32 id, uint16, void *data)
{
    struct Gadget **g = (struct Gadget **)data;
    uint32 on = 0;

    switch (id)
    {
    case BID_TYPEON: case BID_TOOLON: case BID_STACKON: case BID_SETON:
    case BID_REMON: case BID_POSON: case BID_FRAMEON:
        datatouched[id] = TRUE;
        break;
    case BID_TYPE: on = BID_TYPEON; break;
    case BID_TOOL: on = BID_TOOLON; break;
    case BID_STACK: on = BID_STACKON; break;
    case BID_SET: on = BID_SETON; break;
    case BID_REM: on = BID_REMON; break;
    case BID_FRAME: on = BID_FRAMEON; break;
    }
    if (on != 0)
        IIntuition->RefreshSetGadgetAttrs(g[on], win, NULL, GA_Selected, TRUE, TAG_DONE);
    return 0;
}

BOOL CGUI :: AskBatchData(struct BatchSet *bd)
{
    struct Gadget *g[BID_NUM];
    Object *dlg;
    BOOL ok;

    memset(g, 0, sizeof(g));
    dlg = WindowObject,
        WA_Title, "Icon data for many icons",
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
                LAYOUT_Label, "Only what is ticked is set",
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, VGroupObject,
                        LAYOUT_AddChild, g[BID_TYPEON] = (struct Gadget *)CheckBoxObject,
                            GA_ID, BID_TYPEON, GA_RelVerify, TRUE, GA_Text, "_Type", EndObject,
                        LAYOUT_AddChild, g[BID_TOOLON] = (struct Gadget *)CheckBoxObject,
                            GA_ID, BID_TOOLON, GA_RelVerify, TRUE, GA_Text, "Default t_ool", EndObject,
                        LAYOUT_AddChild, g[BID_STACKON] = (struct Gadget *)CheckBoxObject,
                            GA_ID, BID_STACKON, GA_RelVerify, TRUE, GA_Text, "_Stack", EndObject,
                        LAYOUT_AddChild, g[BID_SETON] = (struct Gadget *)CheckBoxObject,
                            GA_ID, BID_SETON, GA_RelVerify, TRUE, GA_Text, "S_et tool type",
                            GA_HintInfo, "NAME=value: changed where the icon has NAME, added where it has not", EndObject,
                        LAYOUT_AddChild, g[BID_REMON] = (struct Gadget *)CheckBoxObject,
                            GA_ID, BID_REMON, GA_RelVerify, TRUE, GA_Text, "_Remove tool type",
                            GA_HintInfo, "NAME: taken out wherever it is (with or without a value)", EndObject,
                        LAYOUT_AddChild, g[BID_FRAMEON] = (struct Gadget *)CheckBoxObject,
                            GA_ID, BID_FRAMEON, GA_RelVerify, TRUE, GA_Text, "_Frame", EndObject,
                    EndGroup,
                    CHILD_WeightedWidth, 0,
                    LAYOUT_AddChild, VGroupObject,
                        LAYOUT_AddChild, g[BID_TYPE] = (struct Gadget *)ChooserObject,
                            GA_ID, BID_TYPE, GA_RelVerify, TRUE,
                            CHOOSER_LabelArray, batchtypes,
                            CHOOSER_Selected, bd->type - 1,
                        EndObject,
                        LAYOUT_AddChild, g[BID_TOOL] = (struct Gadget *)StringObject,
                            GA_ID, BID_TOOL, GA_RelVerify, TRUE, GA_TabCycle, TRUE,
                            STRINGA_MaxChars, TOOLTYPELEN - 1,
                            STRINGA_TextVal, bd->tool,
                        EndObject,
                        LAYOUT_AddChild, g[BID_STACK] = (struct Gadget *)IntegerObject,
                            GA_ID, BID_STACK, GA_RelVerify, TRUE, GA_TabCycle, TRUE,
                            INTEGER_Minimum, 0, INTEGER_Maximum, 0x7FFFFFFF,
                            INTEGER_Number, bd->stack,
                        EndObject,
                        LAYOUT_AddChild, g[BID_SET] = (struct Gadget *)StringObject,
                            GA_ID, BID_SET, GA_RelVerify, TRUE, GA_TabCycle, TRUE,
                            STRINGA_MaxChars, TOOLTYPELEN - 1,
                            STRINGA_TextVal, bd->set,
                        EndObject,
                        LAYOUT_AddChild, g[BID_REM] = (struct Gadget *)StringObject,
                            GA_ID, BID_REM, GA_RelVerify, TRUE, GA_TabCycle, TRUE,
                            STRINGA_MaxChars, TOOLTYPELEN - 1,
                            STRINGA_TextVal, bd->rem,
                        EndObject,
                        LAYOUT_AddChild, g[BID_FRAME] = (struct Gadget *)CheckBoxObject,
                            GA_ID, BID_FRAME, GA_RelVerify, TRUE, GA_Text, "Frameless",
                            GA_Selected, bd->frameless,
                        EndObject,
                    EndGroup,
                    CHILD_MinWidth, 280,
                EndGroup,
                LAYOUT_AddChild, g[BID_POSON] = (struct Gadget *)CheckBoxObject,
                    GA_ID, BID_POSON, GA_RelVerify, TRUE, GA_Text, "Clear the fixed _position",
                    GA_HintInfo, "Workbench places the icons itself", EndObject,
            EndGroup,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, ButtonObject, GA_ID, BID_OK, GA_RelVerify, TRUE, GA_Text, "_Use", EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
                LAYOUT_AddChild, ButtonObject, GA_ID, BID_CANCEL, GA_RelVerify, TRUE, GA_Text, "_Cancel", EndObject,
                CHILD_WeightedWidth, 0,
            EndGroup,
            CHILD_WeightedHeight, 0,
        EndGroup,
    EndObject;
    if (dlg == NULL)
        return FALSE;
    memset(datatouched, 0, sizeof(datatouched));
    if ((ok = RunDialog(dlg, NULL, NULL, DataGadget, g)))
    {
        STRPTR s;

        bd->typeon = GetG(g[BID_TYPEON], GA_Selected) != 0;
        bd->toolon = GetG(g[BID_TOOLON], GA_Selected) != 0;
        bd->stackon = GetG(g[BID_STACKON], GA_Selected) != 0;
        bd->seton = GetG(g[BID_SETON], GA_Selected) != 0;
        bd->remon = GetG(g[BID_REMON], GA_Selected) != 0;
        bd->poson = GetG(g[BID_POSON], GA_Selected) != 0;
        bd->frameon = GetG(g[BID_FRAMEON], GA_Selected) != 0;
        bd->type = (int)GetG(g[BID_TYPE], CHOOSER_Selected) + 1;
        bd->frameless = GetG(g[BID_FRAME], GA_Selected) != 0;
        int32 oldstack = bd->stack;

        /* A field typed into counts as ticked (Tab or a click elsewhere
           sends no message of its own), unless its box was clicked. */
        bd->stack = (int32)GetG(g[BID_STACK], INTEGER_Number);
        if (bd->stack != oldstack && !datatouched[BID_STACKON])
            bd->stackon = TRUE;
        s = (STRPTR)GetG(g[BID_TOOL], STRINGA_TextVal);
        if (strcmp(bd->tool, s != NULL ? s : "") != 0 && !datatouched[BID_TOOLON])
            bd->toolon = TRUE;
        snprintf(bd->tool, sizeof(bd->tool), "%s", s != NULL ? s : "");
        s = (STRPTR)GetG(g[BID_SET], STRINGA_TextVal);
        if (strcmp(bd->set, s != NULL ? s : "") != 0 && !datatouched[BID_SETON])
            bd->seton = TRUE;
        snprintf(bd->set, sizeof(bd->set), "%s", s != NULL ? s : "");
        s = (STRPTR)GetG(g[BID_REM], STRINGA_TextVal);
        if (strcmp(bd->rem, s != NULL ? s : "") != 0 && !datatouched[BID_REMON])
            bd->remon = TRUE;
        snprintf(bd->rem, sizeof(bd->rem), "%s", s != NULL ? s : "");
    }
    IIntuition->DisposeObject(dlg);
    return ok;
}

/* A tool type's name: up to '=' (or all of it). */
static size_t TTNameLen(const char *tt)
{
    const char *eq = strchr(tt, '=');

    return eq != NULL ? (size_t)(eq - tt) : strlen(tt);
}

static BOOL SameTTName(const char *tt, const char *name, size_t nl)
{
    return TTNameLen(tt) == nl && strncasecmp(tt, name, nl) == 0;
}

/* The ticked parts into ii. FALSE: a new tool type would not fit. */
static BOOL ApplyData(struct IconInfo *ii, const struct BatchSet *bd)
{
    int i, j;
    size_t nl;
    BOOL fits = TRUE;

    if (bd->typeon)
        ii->type = bd->type;
    if (bd->toolon)
        snprintf(ii->deftool, sizeof(ii->deftool), "%s", bd->tool);
    if (bd->stackon)
        ii->stack = bd->stack;
    if (bd->poson)
        ii->fixed = FALSE;
    if (bd->frameon)
        ii->frameless = bd->frameless;
    if (bd->remon && (nl = TTNameLen(bd->rem)) > 0)
    {
        for (i = j = 0; i < ii->numtt; i++)
            if (!SameTTName(ii->tt[i], bd->rem, nl))
            {
                if (j != i)
                    memcpy(ii->tt[j], ii->tt[i], TOOLTYPELEN);
                j++;
            }
        ii->numtt = j;
    }
    if (bd->seton && (nl = TTNameLen(bd->set)) > 0)
    {
        for (i = 0; i < ii->numtt; i++)
            if (SameTTName(ii->tt[i], bd->set, nl))
            {
                snprintf(ii->tt[i], TOOLTYPELEN, "%s", bd->set);
                break;
            }
        if (i == ii->numtt)
        {
            if (ii->numtt < MAXTOOLTYPES)
                snprintf(ii->tt[ii->numtt++], TOOLTYPELEN, "%s", bd->set);
            else
                fits = FALSE;
        }
    }
    return fits;
}

/* The ticked parts of the icon data in each icon: into its .iced file
   (Export or Build then writes the .info), or, for an icon with only a
   .info, into that file itself (its images as they are). */
void CGUI :: BatchIconData(char (*rels)[EXP_RELLEN], int n)
{
    static struct BatchSet bd;
    static BOOL started = FALSE;
    struct BatchNotes bn = {"", 0, 0};
    struct BatchIcon bi;
    struct IconInfo *ii;
    char text[200], shared[1024];
    BOOL haveshared = SharedDir(shared, sizeof(shared)), ok;
    int i, todo = 0, done = 0;
    CProject *p;

    if (!started)
    {
        memset(&bd, 0, sizeof(bd));
        bd.type = WBPROJECT;
        bd.stack = 4096;
        started = TRUE;
    }
    if (!AskBatchData(&bd))
        return;
    if (!bd.typeon && !bd.toolon && !bd.stackon && !bd.seton && !bd.remon && !bd.poson && !bd.frameon)
    {
        Ask(MainWindow(), "Nothing is ticked, so nothing changes.", "OK", NULL);
        return;
    }
    for (i = 0; i < n; i++)
        if (BatchIconState(rels[i], &bi) && (bi.hasiced || bi.hasinfo) && !bi.unsaved)
            todo++;
    if (todo == 0)
    {
        Ask(MainWindow(), "These icons are all open with changes\nthat are not saved.", "OK", NULL);
        return;
    }
    snprintf(text, sizeof(text), "Change the icon data of %ld icon(s)?\nThis cannot be undone.", (long)todo);
    if (Ask(MainWindow(), "%s", "Go ahead|Cancel", (APTR)text) == 0)
        return;
    if ((ii = (struct IconInfo *)malloc(sizeof(*ii))) == NULL)
        return;
    Busy(m_win, TRUE);
    for (i = 0; i < n; i++)
    {
        if (!BatchIconState(rels[i], &bi) || (!bi.hasiced && !bi.hasinfo))
            continue;
        if (bi.unsaved)
        {
            Note(&bn, rels[i], "changes not saved");
            continue;
        }
        p = new CProject;
        if (bi.hasiced ? p->LoadProject(bi.iced, haveshared ? shared : NULL) != SUCCESS :
            p->LoadDiskIcon(bi.base) != SUCCESS)
        {
            delete p;
            Note(&bn, rels[i], "could not be read");
            continue;
        }
        ok = FALSE;
        if (!p->GetIconInfo(ii))
            Note(&bn, rels[i], "has no icon data");
        else if (ii->cut)
            Note(&bn, rels[i], "its tool types or default tool are too many or too long to keep");
        else if (!ApplyData(ii, &bd))
            Note(&bn, rels[i], "no room for another tool type");
        else if (!p->SetIconInfo(ii))
            Note(&bn, rels[i], "not enough memory");
        else if (bi.hasiced ? p->SaveProject(bi.iced) != SUCCESS : !p->PutInfo(bi.base))
            Note(&bn, rels[i], "could not be written");
        else
            ok = TRUE;
        if (ok)
            done++;
        FreeLayersUndo(p);
        p->FreeIcon();
        delete p;
        if (ok && bi.tab >= 0)
            ReloadTabs(rels[i], &bn);
    }
    Busy(m_win, FALSE);
    free(ii);
    BuildExplorer(NULL, -1);
    snprintf(text, sizeof(text), "The icon data of %ld icon(s) changed.", (long)done);
    BatchReport(text, &bn);
}

/* The Batch submenu's items. */
void CGUI :: Batch(struct ExpEntry *e, int what)
{
    char (*rels)[EXP_RELLEN];
    int n = BatchIcons(e, &rels);

    if (n == 0)
    {
        free(rels);
        Ask(MainWindow(), "There are no icons in the selection.", "OK", NULL);
        return;
    }
    switch (what)
    {
    case BATCH_EXPORT:
        BatchExport(rels, n);
        break;
    case BATCH_LAYERED:
        BatchLayered(rels, n);
        break;
    case BATCH_SHARED:
        BatchShared(rels, n);
        break;
    case BATCH_DATA:
        BatchIconData(rels, n);
        break;
    }
    free(rels);
}
