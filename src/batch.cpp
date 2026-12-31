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
#include <proto/graphics.h>
#include <graphics/blitattr.h>
#include "gui.h"
#include "project.h"
#include "workspace.h"
#include "effects.h"

/* RunDialog's ids: 1 OK, 2 Cancel, 3 and 4 its text field and list. */
#define BID_OK      1
#define BID_CANCEL  2
#define BID_LIST    4
enum
{
    BID_MODE = 20,
    BID_TYPEON, BID_TYPE, BID_TOOLON, BID_TOOL, BID_STACKON, BID_STACK,
    BID_SETON, BID_SET, BID_REMON, BID_REM, BID_POSON, BID_FRAMEON, BID_FRAME,
    BID_FXBRIGHTM, BID_FXBRIGHT, BID_FXGLOWM, BID_FXGLOW, BID_FXSHADOWM, BID_FXSX, BID_FXSY,
    BID_FXSOFT, BID_FXCOLOUR, BID_FXIMAGE, BID_FXLAYER, BID_FXNAME,
    BID_FXOUTLINEM, BID_FXOUTLINE, BID_FXOCOLOUR, BID_FXOPACITYM, BID_FXOPACITY,
    BID_FXTINTM, BID_FXTINT, BID_FXTCOLOUR,
    BID_FXBEVELM, BID_FXBEVEL, BID_FXBSTRENGTH, BID_FXBANGLE, BID_FXBIN,
    BID_FXCOLOURSM, BID_FXHUE, BID_FXSATURATION, BID_FXCONTRAST,
    BID_FXINNERM, BID_FXINNER, BID_FXIX, BID_FXIY, BID_FXISOFT, BID_FXICOLOUR,
    BID_FXGLOSSM, BID_FXGLOSS, BID_FXGSIZE, BID_FXGCURVE, BID_FXBLEND,
    BID_XFSIZE, BID_XFANGLE, BID_XFFLIPX, BID_XFFLIPY, BID_XFDX, BID_XFDY, BID_XFSKEWX, BID_XFSKEWY, BID_XFPERSPX, BID_XFPERSPY, BID_XFIMAGE, BID_XFSHARP,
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
    struct RelList rels = {NULL, 0, 0};
    struct TreeNode *first = NULL;
    struct Gadget *ch = NULL;
    Object *dlg, *tree;
    BOOL ok = FALSE;

    if ((tree = SharedTree(&rels, &first)) == NULL)
        return FALSE;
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
            LAYOUT_AddChild, tree,
            CHILD_MinWidth, 300,
            CHILD_MinHeight, 200,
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
    /* The tree goes with the window, or went when it failed. */
    if (dlg != NULL && RunDialog(dlg, NULL, (struct Gadget *)tree, NULL, NULL, first) &&
        SharedPicked(tree, name, size))
    {
        uint32 sel = 0;

        IIntuition->GetAttr(CHOOSER_Selected, (Object *)ch, &sel);
        *mode = (int)sel;
        ok = TRUE;
    }
    IIntuition->DisposeObject(dlg);
    FreeRels(&rels);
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

/* Changing a value ticks its box. The tick boxes the user clicked: a
   field typed into does not tick them again at Use. */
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

/* ---- 4. Icon size ------------------------------------------------------ */

/* An image moved by dx, dy within its 256 x 256 bitmap: what goes over
   the edge is lost, what comes in is transparent. Only its first w x h
   pixels are taken (an icon's: not what is hidden beyond its size). */
static BOOL ShiftBitMap(struct BitMap *bm, int dx, int dy, int w = 256, int h = 256)
{
    uint32 *in, *out;

    if (bm == NULL || (dx == 0 && dy == 0 && w == 256 && h == 256))
        return TRUE;
    in = (uint32 *)malloc(256 * 256 * 4);
    out = (uint32 *)calloc(256 * 256, 4);
    if (in == NULL || out == NULL)
    {
        free(in);
        free(out);
        return FALSE;
    }
    IGraphics->BltBitMapTags(BLITA_Source, bm, BLITA_SrcType, BLITT_BITMAP,
        BLITA_Dest, in, BLITA_DestType, BLITT_ARGB32, BLITA_DestBytesPerRow, 256 * 4,
        BLITA_Width, 256, BLITA_Height, 256, TAG_DONE);
    for (int y = 0; y < 256; y++)
    {
        int sy = y - dy;

        if (sy < 0 || sy >= h)
            continue;
        for (int x = 0; x < 256; x++)
        {
            int sx = x - dx;

            if (sx >= 0 && sx < w)
                out[y * 256 + x] = in[sy * 256 + sx];
        }
    }
    IGraphics->BltBitMapTags(BLITA_Source, out, BLITA_SrcType, BLITT_ARGB32, BLITA_SrcBytesPerRow, 256 * 4,
        BLITA_Dest, bm, BLITA_DestType, BLITT_BITMAP, BLITA_UseSrcAlpha, FALSE,
        BLITA_Width, 256, BLITA_Height, 256, TAG_DONE);
    free(in);
    free(out);
    return TRUE;
}

/* One width and height for all: icons with a .iced file get it there
   (Export afterwards), icons with only a .info get the .info written
   anew. Centre keeps the pixels around the middle, Top left where they
   are (as Icon Size); shared layers keep their own size, centred.
   BATCH_TRIM: instead, each cut to what is seen of it, and BATCH_CENTRE:
   that moved to its middle (as Icon > Trim and Centre). */
void CGUI :: BatchSize(char (*rels)[EXP_RELLEN], int n, int what)
{
    BOOL square = FALSE;
    static int32 w = 64, h = 64;
    static int anchor = ANCHOR_CENTRE;
    struct BatchNotes bn = {"", 0, 0};
    struct BatchIcon bi;
    char text[200], shared[1024];
    BOOL haveshared = SharedDir(shared, sizeof(shared));
    int i, todo = 0, done = 0, same = 0;
    CProject *p;
    BOOL ok;

    for (i = 0; i < n; i++)
        if (BatchIconState(rels[i], &bi) && (bi.hasiced || bi.hasinfo) && !bi.unsaved)
            todo++;
    if (todo == 0)
    {
        Ask(MainWindow(), "All of these icons are open with changes that are not saved.", "OK", NULL);
        return;
    }
    if (what == BATCH_TRIM)
    {
        int how;

        snprintf(text, sizeof(text), "Trim %ld icon(s), each to its own drawing?\n"
            "Trim square makes each as wide as it is high.", (long)todo);
        if ((how = Ask(MainWindow(), "%s\nThis cannot be undone.", "Trim|Trim square|Cancel", (APTR)text)) == 0)
            return;
        square = how == 2;
    }
    else if (what == BATCH_CENTRE)
    {
        snprintf(text, sizeof(text), "Move the drawing of each of %ld icon(s)\nto the middle of its icon?", (long)todo);
        if (Ask(MainWindow(), "%s\nThis cannot be undone.", "Go ahead|Cancel", (APTR)text) == 0)
            return;
    }
    else
    {
        snprintf(text, sizeof(text), "The size of %ld icon(s):", (long)todo);
        if (!AskSize("Icon size for many icons", text, &w, &h, NULL, &anchor))
            return;
        snprintf(text, sizeof(text), "Make %ld icon(s) %ld x %ld (%s)?", (long)todo, (long)w, (long)h,
            anchor == ANCHOR_CENTRE ? "centred" : "from the top left");
        if (Ask(MainWindow(), "%s\nThis cannot be undone.", "Go ahead|Cancel", (APTR)text) == 0)
            return;
    }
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
        if ((bi.hasiced ? p->LoadProject(bi.iced, haveshared ? shared : NULL) :
            p->LoadDiskIcon(bi.base)) != SUCCESS)
        {
            delete p;
            Note(&bn, rels[i], "could not be read");
            continue;
        }
        ok = FALSE;
        int32 ow = p->GetWidth(), oh = p->GetHeight(), nw = w, nh = h;
        int dx = 0, dy = 0, box[4];

        if (what == BATCH_SIZE && ow == w && oh == h)
            same++;
        else if (!p->InitLayers())
            Note(&bn, rels[i], "not enough memory");
        else if (what != BATCH_SIZE && p->FirstMissing() >= 0)
            Note(&bn, rels[i], "a shared layer is missing");    /* not seen: not measured */
        else if (what != BATCH_SIZE && !p->ContentBox(box))
            Note(&bn, rels[i], "nothing to see in it");
        else
        {
            BOOL moved = TRUE, own = what != BATCH_SIZE;

            if (what == BATCH_TRIM)
            {
                int r[4];

                FxTrim(box, square, r);
                nw = r[2];
                nh = r[3];
                if (nw != ow || nh != oh)
                {
                    dx = -r[0];
                    dy = -r[1];
                }
            }
            else if (what == BATCH_CENTRE)
            {
                nw = ow;
                nh = oh;
                FxCentre(box, ow, oh, &dx, &dy);
            }
            else if (anchor == ANCHOR_CENTRE)
            {
                dx = (w - ow) / 2;
                dy = (h - oh) / 2;
            }
            if (nw == ow && nh == oh && dx == 0 && dy == 0)
            {
                same++;
                FreeLayersUndo(p);
                p->FreeIcon();
                delete p;
                continue;
            }

            for (int j = 0; j < p->GetNumLayers(); j++)
                if (!p->IsShared(j))
                    for (int st = 0; st < 2; st++)
                        if (!(own ? ShiftBitMap(p->LayerBitMap(j, st), dx, dy, ow, oh) :
                            ShiftBitMap(p->LayerBitMap(j, st), dx, dy)))
                            moved = FALSE;
            /* The texts move with their pixels (whole pixels: the
               same as drawing them again there). */
            p->MoveTexts(dx, dy);
            if (own)
                p->RenderTexts();   /* also a part that was over the edge */
            if (!moved)
                Note(&bn, rels[i], "not enough memory");
            else
            {
                p->SetWidth(nw);
                p->SetHeight(nh);
                /* Shared layers stay with the pixels on the picture. */
                p->KeepSharedPlaces(ow, oh, dx, dy);
                if (p->HasShared())
                    p->ReloadShared(haveshared ? shared : NULL);
                p->FxDirty(-1);
                /* SaveIcon gives TRUE when it wrote the icon. */
                if (bi.hasiced ? p->SaveProject(bi.iced) == SUCCESS : p->SaveIcon(bi.base) != 0)
                {
                    done++;
                    ok = TRUE;
                }
                else
                    Note(&bn, rels[i], "could not be written");
            }
        }
        FreeLayersUndo(p);
        p->FreeIcon();
        delete p;
        if (ok && bi.tab >= 0)
            ReloadTabs(rels[i], &bn);
    }
    Busy(m_win, FALSE);
    BuildExplorer(NULL, -1);
    snprintf(text, sizeof(text), what == BATCH_TRIM ? "%ld icon(s) trimmed, %ld had nothing to trim." :
        what == BATCH_CENTRE ? "%ld icon(s) centred, %ld were centred already." :
        "%ld icon(s) changed, %ld had that size already.", (long)done, (long)same);
    BatchReport(text, &bn);
}

/* ---- 8. Effects on many icons --------------------------------------------- */

/* FXM_FILE: a shared layer shows its file's effect again. */
enum {FXM_LEAVE, FXM_SET, FXM_OFF, FXM_FILE};
/* FXL_PICKED: the one chosen from the list of the icons' layers. */
enum {FXL_TOP, FXL_BOTTOM, FXL_PICKED};
enum {FXI_NORMAL, FXI_SELECTED, FXI_BOTH};
#define BFX_NUM 10      /* brightness, glow, shadow, outline, opacity, tint, bevel, colours,
                           inner shadow, gloss */

struct BatchFx
{
    int mode[BFX_NUM];  /* FXM_... */
    int32 bright, glow, sx, sy, soft;
    uint32 colour;      /* the shadow's, 0x00RRGGBB */
    int32 outline;
    uint32 ocolour;     /* the outline's */
    int32 opacity;      /* percent */
    int32 tint;         /* percent */
    uint32 tcolour;     /* the tint's */
    int32 bevel, bstrength, bangle, bin;
    int32 hue, saturation, contrast;
    int32 inner, ix, iy, isoft;
    uint32 icolour;     /* the inner shadow's */
    int32 gloss, gsize, gcurve;
    int32 blend;        /* 0 = left as it is, else the mode + 1 */
    int image;          /* FXI_... */
    int layer;          /* FXL_... */
    /* FXL_PICKED: a shared layer's file, or an ordinary one's name. */
    char name[SHAREDNAMELEN];
    BOOL shared;
    int icons;          /* how many of the icons have it */
};

/* The layers of the chosen icons: each once, with how many icons have
   it. */
struct FoundLayer
{
    char name[SHAREDNAMELEN];
    BOOL shared;
    int icons, last;    /* last: the icon it was last counted in */
};

struct FoundLayers
{
    struct FoundLayer *l;
    int n, max;
    int icons, icon;    /* the icons read; the one being read */
    BOOL failed;        /* out of memory */
};

static void FoundLayerIn(void *data, const char *name, BOOL shared)
{
    struct FoundLayers *fl = (struct FoundLayers *)data;
    struct FoundLayer *l;
    int i;

    for (i = 0; i < fl->n; i++)
        if (fl->l[i].shared == shared && strcasecmp(fl->l[i].name, name) == 0)
        {
            if (fl->l[i].last != fl->icon)
                fl->l[i].icons++;
            fl->l[i].last = fl->icon;
            return;
        }
    if (fl->n == fl->max)
    {
        if ((l = (struct FoundLayer *)realloc(fl->l, (fl->max + 32) * sizeof(*l))) == NULL)
        {
            fl->failed = TRUE;
            return;
        }
        fl->l = l;
        fl->max += 32;
    }
    l = &fl->l[fl->n++];
    snprintf(l->name, sizeof(l->name), "%s", name);
    l->shared = shared;
    l->icons = 1;
    l->last = fl->icon;
}

/* Those in most icons first, then by name. */
static int CompareFound(const void *pa, const void *pb)
{
    const struct FoundLayer *a = (const struct FoundLayer *)pa, *b = (const struct FoundLayer *)pb;
    int c;

    if (a->icons != b->icons)
        return b->icons - a->icons;
    if ((c = strcasecmp(a->name, b->name)) != 0)
        return c;
    return (b->shared != FALSE) - (a->shared != FALSE);
}

/* The window's state for BatchFxGadget. */
struct FxDlg
{
    CGUI *gui;
    Object *dlg;
    struct Gadget **g;
    uint32 colour, ocolour, tcolour, icolour;   /* the shadow's, the outline's, the tint's, the inner shadow's */
    char coltext[16], ocoltext[16], tcoltext[16], icoltext[16];
    BOOL touched[BFX_NUM];  /* its chooser was set by the user */
    char (*rels)[EXP_RELLEN];   /* the icons */
    int n;
    int layer;              /* FXL_...; FXL_PICKED: */
    char name[SHAREDNAMELEN];
    BOOL shared;
    int icons;
    char laytext[48];       /* the button's */
};

/* The layer button's text: the layer chosen from the list. */
static void LayerText(struct FxDlg *d)
{
    if (d->layer == FXL_PICKED)
        snprintf(d->laytext, sizeof(d->laytext), strlen(d->name) > 30 ? "%.28s...%s" : "%s%s", d->name,
            d->shared ? " - shared" : "");
    else
        d->laytext[0] = '\0';
}

/* The chooser and the button show the layer. */
static void ShowLayer(struct FxDlg *d, struct Window *win)
{
    LayerText(d);
    IIntuition->RefreshSetGadgetAttrs(d->g[BID_FXLAYER], win, NULL, CHOOSER_Selected, d->layer, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(d->g[BID_FXNAME], win, NULL, GA_Text, d->laytext,
        GA_Disabled, d->layer != FXL_PICKED, TAG_DONE);
}

/* The layers of the icons a batch works on (with a .iced file and no
   changes not saved), read from their files. */
void CGUI :: FindLayers(char (*rels)[EXP_RELLEN], int n, struct FoundLayers *fl)
{
    struct BatchIcon bi;

    memset(fl, 0, sizeof(*fl));
    for (int i = 0; i < n; i++)
    {
        if (!BatchIconState(rels[i], &bi) || !bi.hasiced || bi.unsaved)
            continue;
        fl->icon = i + 1;
        if (CProject::ListLayers(bi.iced, FoundLayerIn, fl))
            fl->icons++;
    }
    if (fl->n > 1)
        qsort(fl->l, fl->n, sizeof(fl->l[0]), CompareFound);
}

/* The list of the icons' layers, over the batch window: TRUE when one
   was chosen (into d). */
BOOL CGUI :: PickLayer(struct FxDlg *d, struct Window *win)
{
    struct FoundLayers fl;
    struct ColumnInfo *ci;
    struct List list;
    struct Requester req;
    struct Gadget *lb = NULL;
    struct Node *node;
    Object *dlg;
    int32 sel = 0;
    BOOL ok = FALSE, blocked;
    int i;

    IIntuition->SetAttrs(d->dlg, WA_BusyPointer, TRUE, TAG_DONE);
    IIntuition->InitRequester(&req);
    blocked = IIntuition->Request(&req, win);
    FindLayers(d->rels, d->n, &fl);
    IExec->NewList(&list);
    ci = IListBrowser->AllocLBColumnInfo(2,
        LBCIA_Column, 0, LBCIA_Title, "Layer", LBCIA_Weight, 75,
        LBCIA_Column, 1, LBCIA_Title, "In icons", LBCIA_Weight, 25,
        TAG_DONE);
    for (i = 0; i < fl.n; i++)
    {
        char label[SHAREDNAMELEN + 16], count[32];

        snprintf(label, sizeof(label), fl.l[i].shared ? "%s - shared" : "%s", fl.l[i].name);
        snprintf(count, sizeof(count), "%ld of %ld", (long)fl.l[i].icons, (long)fl.icons);
        if ((node = IListBrowser->AllocListBrowserNode(2,
            LBNA_UserData, &fl.l[i],
            LBNA_Column, 0,
                LBNCA_CopyText, TRUE, LBNCA_Text, label,
                LBNCA_SoftStyle, fl.l[i].shared ? FSF_ITALIC : FS_NORMAL,
            LBNA_Column, 1,
                LBNCA_CopyText, TRUE, LBNCA_Text, count,
            TAG_DONE)) == NULL)
        {
            fl.failed = TRUE;
            break;
        }
        IExec->AddTail(&list, node);
        if (d->layer == FXL_PICKED && d->shared == fl.l[i].shared && strcasecmp(d->name, fl.l[i].name) == 0)
            sel = i;
    }
    if (ci == NULL || fl.failed || fl.n == 0)
        Ask(win, ci == NULL || fl.failed ? "Not enough memory for the list of layers." :
            "The .iced files of these icons could not be read.", "OK", NULL);
    else
    {
        dlg = WindowObject,
            WA_Title, "Layers of these icons",
            WA_ScreenTitle, "32BitIconEd",
            ScreenTag(), m_s,
            WA_CloseGadget, TRUE,
            WA_DepthGadget, TRUE,
            WA_DragBar, TRUE,
            WA_SizeGadget, TRUE,
            WA_Activate, TRUE,
            WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_RAWKEY | IDCMP_GADGETUP,
            WINDOW_RefWindow, win,
            WINDOW_Position, WPOS_CENTERWINDOW,
            WINDOW_Layout, VGroupObject,
                LAYOUT_AddChild, lb = (struct Gadget *)ListBrowserObject,
                    GA_ID, BID_LIST, GA_RelVerify, TRUE,
                    LISTBROWSER_ColumnInfo, ci,
                    LISTBROWSER_ColumnTitles, TRUE,
                    LISTBROWSER_Labels, &list,
                    LISTBROWSER_ShowSelected, TRUE,
                    LISTBROWSER_Selected, sel,
                    LISTBROWSER_MakeVisible, sel,
                EndObject,
                CHILD_MinWidth, 380,
                CHILD_MinHeight, 220,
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
        m_under = d->dlg;
        if (dlg != NULL && RunDialog(dlg, NULL, lb))
        {
            struct FoundLayer *l = NULL;

            node = NULL;
            IIntuition->GetAttr(LISTBROWSER_SelectedNode, (Object *)lb, (uint32 *)&node);
            if (node != NULL)
                IListBrowser->GetListBrowserNodeAttrs(node, LBNA_UserData, &l, TAG_DONE);
            if (l != NULL)
            {
                d->layer = FXL_PICKED;
                snprintf(d->name, sizeof(d->name), "%s", l->name);
                d->shared = l->shared;
                d->icons = l->icons;
                ok = TRUE;
            }
        }
        m_under = NULL;
        if (dlg != NULL)
            IIntuition->DisposeObject(dlg);
    }
    IListBrowser->FreeListBrowserList(&list);
    if (ci != NULL)
        IListBrowser->FreeLBColumnInfo(ci);
    free(fl.l);
    if (blocked)
        IIntuition->EndRequest(&req, win);
    IIntuition->SetAttrs(d->dlg, WA_BusyPointer, FALSE, TAG_DONE);
    IIntuition->ActivateWindow(win);
    return ok;
}

static void ColourText(struct FxDlg *d)
{
    snprintf(d->coltext, sizeof(d->coltext), "#%06lX", (unsigned long)(d->colour & 0xFFFFFF));
    snprintf(d->ocoltext, sizeof(d->ocoltext), "#%06lX", (unsigned long)(d->ocolour & 0xFFFFFF));
    snprintf(d->tcoltext, sizeof(d->tcoltext), "#%06lX", (unsigned long)(d->tcolour & 0xFFFFFF));
    snprintf(d->icoltext, sizeof(d->icoltext), "#%06lX", (unsigned long)(d->icolour & 0xFFFFFF));
}

/* An effect's values changed: its chooser to Set, unless the user chose
   for it. */
static void FxModeSet(struct FxDlg *d, struct Window *win, int k)
{
    static const uint32 ids[BFX_NUM] = {BID_FXBRIGHTM, BID_FXGLOWM, BID_FXSHADOWM, BID_FXOUTLINEM, BID_FXOPACITYM, BID_FXTINTM, BID_FXBEVELM,
        BID_FXCOLOURSM, BID_FXINNERM, BID_FXGLOSSM};

    if (!d->touched[k])
        IIntuition->RefreshSetGadgetAttrs(d->g[ids[k]], win, NULL, CHOOSER_Selected, FXM_SET, TAG_DONE);
}

int CGUI :: BatchFxGadget(struct Window *win, uint32 id, uint16, void *data)
{
    struct FxDlg *d = (struct FxDlg *)data;

    switch (id)
    {
    case BID_FXBRIGHTM: d->touched[0] = TRUE; break;
    case BID_FXGLOWM: d->touched[1] = TRUE; break;
    case BID_FXSHADOWM: d->touched[2] = TRUE; break;
    case BID_FXOUTLINEM: d->touched[3] = TRUE; break;
    case BID_FXOPACITYM: d->touched[4] = TRUE; break;
    case BID_FXTINTM: d->touched[5] = TRUE; break;
    case BID_FXTINT: FxModeSet(d, win, 5); break;
    case BID_FXBEVELM: d->touched[6] = TRUE; break;
    case BID_FXCOLOURSM: d->touched[7] = TRUE; break;
    case BID_FXINNERM: d->touched[8] = TRUE; break;
    case BID_FXGLOSSM: d->touched[9] = TRUE; break;
    case BID_FXGLOSS: case BID_FXGSIZE: case BID_FXGCURVE: FxModeSet(d, win, 9); break;
    case BID_FXINNER: case BID_FXIX: case BID_FXIY: case BID_FXISOFT: FxModeSet(d, win, 8); break;
    case BID_FXHUE: case BID_FXSATURATION: case BID_FXCONTRAST: FxModeSet(d, win, 7); break;
    case BID_FXBEVEL: case BID_FXBSTRENGTH: case BID_FXBANGLE: case BID_FXBIN: FxModeSet(d, win, 6); break;
    case BID_FXOUTLINE: FxModeSet(d, win, 3); break;
    case BID_FXOPACITY: FxModeSet(d, win, 4); break;
    case BID_FXBRIGHT: FxModeSet(d, win, 0); break;
    case BID_FXGLOW: FxModeSet(d, win, 1); break;
    case BID_FXSX: case BID_FXSY: case BID_FXSOFT: FxModeSet(d, win, 2); break;
    case BID_FXLAYER:
        {
            uint32 v = 0;

            IIntuition->GetAttr(CHOOSER_Selected, (Object *)d->g[BID_FXLAYER], &v);
            /* The list; cancelled: as it was. */
            if (v != FXL_PICKED)
                d->layer = (int)v;
            else
                d->gui->PickLayer(d, win);
            ShowLayer(d, win);
        }
        break;
    case BID_FXNAME:
        d->gui->PickLayer(d, win);
        ShowLayer(d, win);
        break;
    case BID_FXCOLOUR:
        /* The colour window (it becomes the current colour too). */
        if (d->gui->ColourWindow(d->dlg))
        {
            d->colour = (uint32)(d->gui->m_red & 0xFF) << 16 | (uint32)(d->gui->m_green & 0xFF) << 8 |
                (uint32)(d->gui->m_blue & 0xFF);
            ColourText(d);
            IIntuition->RefreshSetGadgetAttrs(d->g[BID_FXCOLOUR], win, NULL, GA_Text, d->coltext, TAG_DONE);
            FxModeSet(d, win, 2);
        }
        break;
    case BID_FXOCOLOUR:
        if (d->gui->ColourWindow(d->dlg))
        {
            d->ocolour = (uint32)(d->gui->m_red & 0xFF) << 16 | (uint32)(d->gui->m_green & 0xFF) << 8 |
                (uint32)(d->gui->m_blue & 0xFF);
            ColourText(d);
            IIntuition->RefreshSetGadgetAttrs(d->g[BID_FXOCOLOUR], win, NULL, GA_Text, d->ocoltext, TAG_DONE);
            FxModeSet(d, win, 3);
        }
        break;
    case BID_FXTCOLOUR:
        if (d->gui->ColourWindow(d->dlg))
        {
            d->tcolour = (uint32)(d->gui->m_red & 0xFF) << 16 | (uint32)(d->gui->m_green & 0xFF) << 8 |
                (uint32)(d->gui->m_blue & 0xFF);
            ColourText(d);
            IIntuition->RefreshSetGadgetAttrs(d->g[BID_FXTCOLOUR], win, NULL, GA_Text, d->tcoltext, TAG_DONE);
            FxModeSet(d, win, 5);
        }
        break;
    case BID_FXICOLOUR:
        if (d->gui->ColourWindow(d->dlg))
        {
            d->icolour = (uint32)(d->gui->m_red & 0xFF) << 16 | (uint32)(d->gui->m_green & 0xFF) << 8 |
                (uint32)(d->gui->m_blue & 0xFF);
            ColourText(d);
            IIntuition->RefreshSetGadgetAttrs(d->g[BID_FXICOLOUR], win, NULL, GA_Text, d->icoltext, TAG_DONE);
            FxModeSet(d, win, 8);
        }
        break;
    }
    return 0;
}

static Object *FxInt(struct Gadget **g, uint32 id, int32 min, int32 max, int32 v)
{
    return (Object *)(g[id] = (struct Gadget *)IntegerObject,
        GA_ID, id, GA_RelVerify, TRUE, GA_TabCycle, TRUE,
        INTEGER_Minimum, min, INTEGER_Maximum, max, INTEGER_Number, v,
        INTEGER_MaxChars, 5,
    EndObject);
}

static Object *FxMode(struct Gadget **g, uint32 id, int v)
{
    static CONST_STRPTR modes[] = {"Leave as it is", "Set", "Turn off", "Use the shared file's", NULL};

    return (Object *)(g[id] = (struct Gadget *)ChooserObject,
        GA_ID, id, GA_RelVerify, TRUE,
        CHOOSER_LabelArray, modes,
        CHOOSER_Selected, v,
    EndObject);
}

BOOL CGUI :: AskBatchEffects(struct BatchFx *bf, char (*rels)[EXP_RELLEN], int n)
{
    static CONST_STRPTR blends[] = {"Leave as it is", "Normal", "Multiply", "Screen", "Overlay", NULL};
    static CONST_STRPTR images[] = {"Normal image", "Selected image", "Both images", NULL};
    static CONST_STRPTR layers[] = {"The top layer", "The bottom layer", "Choose a layer...", NULL};
    struct Gadget *g[BID_NUM];
    struct FxDlg d;
    Object *dlg;
    BOOL ok;

    memset(g, 0, sizeof(g));
    memset(&d, 0, sizeof(d));
    d.gui = this;
    d.g = g;
    d.colour = bf->colour;
    d.ocolour = bf->ocolour;
    d.tcolour = bf->tcolour;
    d.icolour = bf->icolour;
    ColourText(&d);
    d.rels = rels;
    d.n = n;
    d.layer = bf->layer;
    snprintf(d.name, sizeof(d.name), "%s", bf->name);
    d.shared = bf->shared;
    /* The layer chosen last time: only when these icons have it. */
    if (d.layer == FXL_PICKED)
    {
        struct FoundLayers fl;
        int i;

        Busy(m_win, TRUE);
        FindLayers(rels, n, &fl);
        Busy(m_win, FALSE);
        for (i = 0; i < fl.n; i++)
            if (fl.l[i].shared == d.shared && strcasecmp(fl.l[i].name, d.name) == 0)
                break;
        if (i == fl.n)
            d.layer = FXL_TOP;
        else
            d.icons = fl.l[i].icons;
        free(fl.l);
    }
    LayerText(&d);
    dlg = WindowObject,
        WA_Title, "Effects on many icons",
        WA_ScreenTitle, "32BitIconEd",
        ScreenTag(), m_s,
        WA_CloseGadget, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar, TRUE,
        WA_Activate, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_RAWKEY | IDCMP_GADGETUP |
            IDCMP_ACTIVEWINDOW,     /* RunDialog, for the list over it */
        WINDOW_RefWindow, MainWindow(),
        WINDOW_Position, WPOS_CENTERWINDOW,
        WINDOW_Layout, VGroupObject,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Colours",
                LAYOUT_AddChild, FxMode(g, BID_FXCOLOURSM, bf->mode[7]),
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxInt(g, BID_FXHUE, -FX_ANGLE_MAX, FX_ANGLE_MAX, bf->hue),
                    CHILD_Label, LabelObject, LABEL_Text, "_Hue", LabelEnd,
                    LAYOUT_AddChild, FxInt(g, BID_FXSATURATION, -100, 100, bf->saturation),
                    CHILD_Label, LabelObject, LABEL_Text, "Saturation", LabelEnd,
                    LAYOUT_AddChild, FxInt(g, BID_FXCONTRAST, -100, 100, bf->contrast),
                    CHILD_Label, LabelObject, LABEL_Text, "Contrast", LabelEnd,
                EndGroup,
            EndGroup,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Tint",
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxMode(g, BID_FXTINTM, bf->mode[5]),
                    LAYOUT_AddChild, FxInt(g, BID_FXTINT, 0, 100, bf->tint),
                    CHILD_Label, LabelObject, LABEL_Text, "S_trength %", LabelEnd,
                    LAYOUT_AddChild, g[BID_FXTCOLOUR] = (struct Gadget *)ButtonObject,
                        GA_ID, BID_FXTCOLOUR, GA_RelVerify, TRUE, GA_Text, d.tcoltext,
                        GA_HintInfo, "The tint's colour, chosen in the colour window", EndObject,
                    CHILD_Label, LabelObject, LABEL_Text, "Colour", LabelEnd,
                EndGroup,
            EndGroup,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Brightness",
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxMode(g, BID_FXBRIGHTM, bf->mode[0]),
                    LAYOUT_AddChild, FxInt(g, BID_FXBRIGHT, FX_BRIGHT_MIN, FX_BRIGHT_MAX, bf->bright),
                    CHILD_Label, LabelObject, LABEL_Text, "_Brightness", LabelEnd,
                EndGroup,
            EndGroup,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Bevel",
                LAYOUT_AddChild, FxMode(g, BID_FXBEVELM, bf->mode[6]),
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxInt(g, BID_FXBSTRENGTH, 0, 100, bf->bstrength),
                    CHILD_Label, LabelObject, LABEL_Text, "Str_ength %", LabelEnd,
                    LAYOUT_AddChild, FxInt(g, BID_FXBEVEL, 1, FX_BEVEL_MAX, bf->bevel),
                    CHILD_Label, LabelObject, LABEL_Text, "Si_ze", LabelEnd,
                    LAYOUT_AddChild, FxInt(g, BID_FXBANGLE, -FX_ANGLE_MAX + 1, FX_ANGLE_MAX, bf->bangle),
                    CHILD_Label, LabelObject, LABEL_Text, "Light _angle", LabelEnd,
                    LAYOUT_AddChild, g[BID_FXBIN] = (struct Gadget *)CheckBoxObject,
                        GA_ID, BID_FXBIN, GA_RelVerify, TRUE, GA_Text, "Pressed _in",
                        GA_Selected, bf->bin != 0, EndObject,
                    CHILD_WeightedWidth, 0,
                EndGroup,
            EndGroup,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Inner shadow",
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxMode(g, BID_FXINNERM, bf->mode[8]),
                    LAYOUT_AddChild, FxInt(g, BID_FXINNER, 0, 100, bf->inner),
                    CHILD_Label, LabelObject, LABEL_Text, "Strength %", LabelEnd,
                EndGroup,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxInt(g, BID_FXIX, -FX_SHADOW_MAX, FX_SHADOW_MAX, bf->ix),
                    CHILD_Label, LabelObject, LABEL_Text, "X", LabelEnd,
                    LAYOUT_AddChild, FxInt(g, BID_FXIY, -FX_SHADOW_MAX, FX_SHADOW_MAX, bf->iy),
                    CHILD_Label, LabelObject, LABEL_Text, "Y", LabelEnd,
                    LAYOUT_AddChild, FxInt(g, BID_FXISOFT, 0, FX_SOFT_MAX, bf->isoft),
                    CHILD_Label, LabelObject, LABEL_Text, "Softness", LabelEnd,
                    LAYOUT_AddChild, g[BID_FXICOLOUR] = (struct Gadget *)ButtonObject,
                        GA_ID, BID_FXICOLOUR, GA_RelVerify, TRUE, GA_Text, d.icoltext,
                        GA_HintInfo, "The inner shadow's colour, chosen in the colour window", EndObject,
                    CHILD_Label, LabelObject, LABEL_Text, "Colour", LabelEnd,
                EndGroup,
            EndGroup,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Gloss",
                LAYOUT_AddChild, FxMode(g, BID_FXGLOSSM, bf->mode[9]),
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxInt(g, BID_FXGLOSS, 0, 100, bf->gloss),
                    CHILD_Label, LabelObject, LABEL_Text, "Strength %", LabelEnd,
                    LAYOUT_AddChild, FxInt(g, BID_FXGSIZE, 1, 100, bf->gsize),
                    CHILD_Label, LabelObject, LABEL_Text, "Size %", LabelEnd,
                    LAYOUT_AddChild, FxInt(g, BID_FXGCURVE, -100, 100, bf->gcurve),
                    CHILD_Label, LabelObject, LABEL_Text, "Curve", LabelEnd,
                EndGroup,
            EndGroup,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Outline",
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxMode(g, BID_FXOUTLINEM, bf->mode[3]),
                    LAYOUT_AddChild, FxInt(g, BID_FXOUTLINE, 0, FX_OUTLINE_MAX, bf->outline),
                    CHILD_Label, LabelObject, LABEL_Text, "_Width", LabelEnd,
                    LAYOUT_AddChild, g[BID_FXOCOLOUR] = (struct Gadget *)ButtonObject,
                        GA_ID, BID_FXOCOLOUR, GA_RelVerify, TRUE, GA_Text, d.ocoltext,
                        GA_HintInfo, "The outline's colour, chosen in the colour window", EndObject,
                    CHILD_Label, LabelObject, LABEL_Text, "Colou_r", LabelEnd,
                EndGroup,
            EndGroup,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Glow",
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxMode(g, BID_FXGLOWM, bf->mode[1]),
                    LAYOUT_AddChild, FxInt(g, BID_FXGLOW, 0, FX_GLOW_MAX, bf->glow),
                    CHILD_Label, LabelObject, LABEL_Text, "_Glow", LabelEnd,
                EndGroup,
            EndGroup,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Shadow",
                LAYOUT_AddChild, FxMode(g, BID_FXSHADOWM, bf->mode[2]),
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxInt(g, BID_FXSX, -FX_SHADOW_MAX, FX_SHADOW_MAX, bf->sx),
                    CHILD_Label, LabelObject, LABEL_Text, "_X", LabelEnd,
                    LAYOUT_AddChild, FxInt(g, BID_FXSY, -FX_SHADOW_MAX, FX_SHADOW_MAX, bf->sy),
                    CHILD_Label, LabelObject, LABEL_Text, "_Y", LabelEnd,
                    LAYOUT_AddChild, FxInt(g, BID_FXSOFT, 0, FX_SOFT_MAX, bf->soft),
                    CHILD_Label, LabelObject, LABEL_Text, "_Softness", LabelEnd,
                    LAYOUT_AddChild, g[BID_FXCOLOUR] = (struct Gadget *)ButtonObject,
                        GA_ID, BID_FXCOLOUR, GA_RelVerify, TRUE, GA_Text, d.coltext,
                        GA_HintInfo, "The shadow's colour, chosen in the colour window", EndObject,
                    CHILD_Label, LabelObject, LABEL_Text, "C_olour", LabelEnd,
                EndGroup,
                LAYOUT_AddImage, LabelObject, LABEL_Text, "Softness is in tenths (0 to 40), of the inner shadow too.", LabelEnd,
            EndGroup,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Opacity",
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxMode(g, BID_FXOPACITYM, bf->mode[4]),
                    LAYOUT_AddChild, FxInt(g, BID_FXOPACITY, 0, 100, bf->opacity),
                    CHILD_Label, LabelObject, LABEL_Text, "O_pacity %", LabelEnd,
                    LAYOUT_AddChild, g[BID_FXBLEND] = (struct Gadget *)ChooserObject,
                        GA_ID, BID_FXBLEND, GA_RelVerify, TRUE,
                        CHOOSER_LabelArray, blends,
                        CHOOSER_Selected, bf->blend,
                    EndObject,
                    CHILD_Label, LabelObject, LABEL_Text, "Blend", LabelEnd,
                EndGroup,
            EndGroup,
            LAYOUT_AddChild, g[BID_FXIMAGE] = (struct Gadget *)ChooserObject,
                GA_ID, BID_FXIMAGE, GA_RelVerify, TRUE,
                CHOOSER_LabelArray, images,
                CHOOSER_Selected, bf->image,
            EndObject,
            CHILD_Label, LabelObject, LABEL_Text, "O_n", LabelEnd,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, g[BID_FXLAYER] = (struct Gadget *)ChooserObject,
                    GA_ID, BID_FXLAYER, GA_RelVerify, TRUE,
                    CHOOSER_LabelArray, layers,
                    CHOOSER_Selected, d.layer,
                EndObject,
                LAYOUT_AddChild, g[BID_FXNAME] = (struct Gadget *)ButtonObject,
                    GA_ID, BID_FXNAME, GA_RelVerify, TRUE,
                    GA_Underscore, 0,       /* a "_" in the name is just that */
                    GA_Text, d.laytext,
                    GA_Disabled, d.layer != FXL_PICKED,
                    GA_HintInfo, "The chosen layer: click for the list of these icons' layers",
                EndObject,
                CHILD_MinWidth, 240,
            EndGroup,
            CHILD_Label, LabelObject, LABEL_Text, "_Layer", LabelEnd,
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
    d.dlg = dlg;
    if ((ok = RunDialog(dlg, NULL, NULL, BatchFxGadget, &d)))
    {
        static const uint32 mids[BFX_NUM] = {BID_FXBRIGHTM, BID_FXGLOWM, BID_FXSHADOWM, BID_FXOUTLINEM, BID_FXOPACITYM, BID_FXTINTM, BID_FXBEVELM,
        BID_FXCOLOURSM, BID_FXINNERM, BID_FXGLOSSM};
        int32 v[23];
        BOOL changed[BFX_NUM];

        v[0] = (int32)GetG(g[BID_FXBRIGHT], INTEGER_Number);
        v[1] = (int32)GetG(g[BID_FXGLOW], INTEGER_Number);
        v[2] = (int32)GetG(g[BID_FXSX], INTEGER_Number);
        v[3] = (int32)GetG(g[BID_FXSY], INTEGER_Number);
        v[4] = (int32)GetG(g[BID_FXSOFT], INTEGER_Number);
        v[5] = (int32)GetG(g[BID_FXOUTLINE], INTEGER_Number);
        v[6] = (int32)GetG(g[BID_FXOPACITY], INTEGER_Number);
        v[7] = (int32)GetG(g[BID_FXTINT], INTEGER_Number);
        v[8] = (int32)GetG(g[BID_FXBEVEL], INTEGER_Number);
        v[9] = (int32)GetG(g[BID_FXBSTRENGTH], INTEGER_Number);
        v[10] = (int32)GetG(g[BID_FXBANGLE], INTEGER_Number);
        v[11] = GetG(g[BID_FXBIN], GA_Selected) != 0;
        v[12] = (int32)GetG(g[BID_FXHUE], INTEGER_Number);
        v[13] = (int32)GetG(g[BID_FXSATURATION], INTEGER_Number);
        v[14] = (int32)GetG(g[BID_FXCONTRAST], INTEGER_Number);
        v[15] = (int32)GetG(g[BID_FXINNER], INTEGER_Number);
        v[16] = (int32)GetG(g[BID_FXIX], INTEGER_Number);
        v[17] = (int32)GetG(g[BID_FXIY], INTEGER_Number);
        v[18] = (int32)GetG(g[BID_FXISOFT], INTEGER_Number);
        v[19] = (int32)GetG(g[BID_FXGLOSS], INTEGER_Number);
        v[20] = (int32)GetG(g[BID_FXGSIZE], INTEGER_Number);
        v[21] = (int32)GetG(g[BID_FXGCURVE], INTEGER_Number);
        v[22] = (int32)GetG(g[BID_FXBLEND], CHOOSER_Selected);
        /* A value typed into (Tab or a click elsewhere sends no message
           of its own) counts as Set, unless the user chose for it. */
        changed[0] = v[0] != bf->bright;
        changed[1] = v[1] != bf->glow;
        changed[2] = v[2] != bf->sx || v[3] != bf->sy || v[4] != bf->soft || d.colour != bf->colour;
        changed[3] = v[5] != bf->outline || d.ocolour != bf->ocolour;
        changed[4] = v[6] != bf->opacity;
        changed[5] = v[7] != bf->tint || d.tcolour != bf->tcolour;
        changed[6] = v[8] != bf->bevel || v[9] != bf->bstrength || v[10] != bf->bangle || v[11] != bf->bin;
        changed[7] = v[12] != bf->hue || v[13] != bf->saturation || v[14] != bf->contrast;
        changed[8] = v[15] != bf->inner || v[16] != bf->ix || v[17] != bf->iy || v[18] != bf->isoft || d.icolour != bf->icolour;
        changed[9] = v[19] != bf->gloss || v[20] != bf->gsize || v[21] != bf->gcurve;
        for (int k = 0; k < BFX_NUM; k++)
        {
            bf->mode[k] = (int)GetG(g[mids[k]], CHOOSER_Selected);
            if (changed[k] && !d.touched[k] && bf->mode[k] == FXM_LEAVE)
                bf->mode[k] = FXM_SET;
        }
        bf->bright = v[0];
        bf->glow = v[1];
        bf->sx = v[2];
        bf->sy = v[3];
        bf->soft = v[4];
        bf->colour = d.colour;
        bf->outline = v[5];
        bf->ocolour = d.ocolour;
        bf->opacity = v[6];
        bf->tint = v[7];
        bf->tcolour = d.tcolour;
        bf->bevel = v[8];
        bf->bstrength = v[9];
        bf->bangle = v[10];
        bf->bin = v[11];
        bf->hue = v[12];
        bf->saturation = v[13];
        bf->contrast = v[14];
        bf->inner = v[15];
        bf->ix = v[16];
        bf->iy = v[17];
        bf->isoft = v[18];
        bf->icolour = d.icolour;
        bf->gloss = v[19];
        bf->gsize = v[20];
        bf->gcurve = v[21];
        bf->blend = v[22];
        bf->image = (int)GetG(g[BID_FXIMAGE], CHOOSER_Selected);
        bf->layer = d.layer;
        snprintf(bf->name, sizeof(bf->name), "%s", d.name);
        bf->shared = d.shared;
        bf->icons = d.icons;
    }
    IIntuition->DisposeObject(dlg);
    return ok;
}

/* The effects on one layer's image: TRUE when they changed. shared: f
   is a shared layer's own effects in the icon, where off is on at 0,
   instead of its file's (file). seen: the effects it is drawn with. */
static BOOL ApplyFx(struct LayerFx *f, const struct BatchFx *bf, BOOL shared, const struct LayerFx *seen, const struct LayerFx *file)
{
    struct LayerFx old = *f;
    static const uint32 bits[BFX_NUM] = {LFX_BRIGHT, LFX_GLOW, LFX_SHADOW, LFX_OUTLINE, LFX_OPACITY, LFX_TINT, LFX_BEVEL,
        LFX_COLOURS, LFX_INNER, LFX_GLOSS};

    for (int k = 0; k < BFX_NUM; k++)
        if (shared && (bf->mode[k] == FXM_OFF || bf->mode[k] == FXM_FILE))
        {
            f->on &= ~bits[k];
            LayerFxClean(f);
            if (bf->mode[k] == FXM_OFF)
                f->on |= bits[k];
        }
        else if (bf->mode[k] == FXM_OFF)
            f->on &= ~bits[k];
        else if (bf->mode[k] == FXM_SET)
        {
            f->on |= bits[k];
            if (k == 0)
                f->p.brightness = bf->bright;
            else if (k == 1)
                f->p.glow = bf->glow;
            else if (k == 3)
            {
                f->p.outline = bf->outline;
                f->p.outlinecolor = bf->ocolour;
            }
            else if (k == 4)
            {
                /* The blend mode under the same switch: as it is seen. */
                f->p.fade = 100 - bf->opacity;
                f->p.blend = LayerFxBlend(seen);
            }
            else if (k == 5)
            {
                f->p.tint = bf->tint;
                f->p.tintcolor = bf->tcolour;
            }
            else if (k == 6)
            {
                f->p.bevel = bf->bevel;
                f->p.bevelstrength = bf->bstrength;
                f->p.bevelangle = bf->bangle;
                f->p.bevelin = bf->bin;
            }
            else if (k == 7)
            {
                f->p.hue = bf->hue;
                f->p.saturation = bf->saturation;
                f->p.contrast = bf->contrast;
            }
            else if (k == 8)
            {
                f->p.inner = bf->inner;
                f->p.innerx = bf->ix;
                f->p.innery = bf->iy;
                f->p.innersoft = bf->isoft;
                f->p.innercolor = bf->icolour;
            }
            else if (k == 9)
            {
                f->p.gloss = bf->gloss;
                f->p.glosssize = bf->gsize;
                f->p.glosscurve = bf->gcurve;
            }
            else
            {
                f->p.shadowx = bf->sx;
                f->p.shadowy = bf->sy;
                f->p.shadowsoft = bf->soft;
                f->p.shadowcolor = bf->colour;
            }
        }
    /* The blend mode, with the opacity as it is after that. */
    if (bf->blend != 0 && (bf->mode[4] != FXM_LEAVE || LayerFxBlend(seen) != bf->blend - 1))
    {
        const struct LayerFx *s = bf->mode[4] == FXM_FILE && shared ? file : seen;

        if (bf->mode[4] == FXM_OFF)
            f->p.fade = 0;
        else if (bf->mode[4] != FXM_SET)
            f->p.fade = (s->on & LFX_OPACITY) ? s->p.fade : 0;
        f->p.blend = bf->blend - 1;
        f->on |= LFX_OPACITY;
        /* Nothing left of it: off (a shared layer's own stays, over its
           file's). */
        if (!shared && f->p.fade == 0 && f->p.blend == FX_BLEND_NORMAL)
            f->on &= ~LFX_OPACITY;
    }
    return memcmp(&old, f, sizeof(old)) != 0;
}

/* Live effects on one layer of many icons (they need a .iced file):
   only the effects set or turned off change, on the image(s) chosen. A
   shared layer (its own effects in each icon) only when it was chosen
   from the list, never as the top or bottom layer. */
void CGUI :: BatchEffects(char (*rels)[EXP_RELLEN], int n)
{
    static struct BatchFx bf = {{FXM_LEAVE, FXM_LEAVE, FXM_LEAVE, FXM_LEAVE, FXM_LEAVE, FXM_LEAVE, FXM_LEAVE, FXM_LEAVE,
        FXM_LEAVE, FXM_LEAVE}, 0, 0, 2, 2, 10,
        0x000000, 1, 0x000000, 100, 100, 0x808080, FX_BEVEL_SIZE, 75, 0, 0, 0, 0, 0,
        75, FX_INNER_MOVE, FX_INNER_MOVE, FX_INNER_SOFT, 0x000000, 60, FX_GLOSS_SIZE, FX_GLOSS_CURVE, 0,
        FXI_BOTH, FXL_TOP, "", FALSE, 0};
    struct BatchNotes bn = {"", 0, 0};
    struct BatchIcon bi;
    char text[SHAREDNAMELEN + 200], shared[1024];
    BOOL haveshared = SharedDir(shared, sizeof(shared)), any = FALSE, anyset = FALSE;
    int i, todo = 0, done = 0, same = 0;
    CProject *p;
    BOOL ok;

    for (i = 0; i < n; i++)
        if (BatchIconState(rels[i], &bi) && bi.hasiced && !bi.unsaved)
            todo++;
    if (todo == 0)
    {
        Ask(MainWindow(), "None of these icons has a .iced file, saved:\n"
            "use Make layered first.", "OK", NULL);
        return;
    }
    if (!AskBatchEffects(&bf, rels, n))
        return;
    for (i = 0; i < BFX_NUM; i++)
    {
        any = any || bf.mode[i] != FXM_LEAVE;
        anyset = anyset || bf.mode[i] == FXM_SET || bf.mode[i] == FXM_OFF;
    }
    if (bf.blend != 0)
        any = anyset = TRUE;
    if (!any)
    {
        Ask(MainWindow(), "Every effect is left as it is, so nothing changes.", "OK", NULL);
        return;
    }
    if (!anyset && !(bf.layer == FXL_PICKED && bf.shared))
    {
        Ask(MainWindow(), "\"Use the shared file's\" is for a shared layer\n"
            "chosen from the list, so nothing changes.", "OK", NULL);
        return;
    }
    if (bf.layer == FXL_PICKED)
        snprintf(text, sizeof(text), "Change the effects of the %s \"%s\"\nin %ld icon(s)?",
            bf.shared ? "shared layer" : "layer", bf.name, (long)bf.icons);
    else
        snprintf(text, sizeof(text), "Change the effects of the %s layer\nin %ld icon(s)?",
            bf.layer == FXL_TOP ? "top" : "bottom", (long)todo);
    if (Ask(MainWindow(), "%s\nThis cannot be undone.", "Go ahead|Cancel", (APTR)text) == 0)
        return;
    Busy(m_win, TRUE);
    for (i = 0; i < n; i++)
    {
        int j;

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
        if (p->LoadProject(bi.iced, haveshared ? shared : NULL) != SUCCESS)
        {
            delete p;
            Note(&bn, rels[i], "could not be read");
            continue;
        }
        ok = FALSE;
        if (bf.layer == FXL_TOP)
            j = p->GetNumLayers() - 1;
        else if (bf.layer == FXL_BOTTOM)
            j = 0;
        else
            for (j = p->GetNumLayers() - 1; j >= 0; j--)
                if ((p->IsShared(j) != FALSE) == (bf.shared != FALSE) &&
                    strcasecmp(bf.shared ? p->GetLayer(j)->shared : p->GetLayer(j)->name, bf.name) == 0)
                    break;
        if (j < 0)
            Note(&bn, rels[i], "does not have that layer");
        else if (p->IsShared(j) && bf.layer != FXL_PICKED)
            Note(&bn, rels[i], bf.layer == FXL_TOP ? "its top layer is a shared layer\n  (choose it from the list to change it)" :
                "its bottom layer is a shared layer\n  (choose it from the list to change it)");
        else
        {
            BOOL changed = FALSE;

            /* An icon can have a shared layer more than once: all of
               them. */
            for (int k = j; k >= (p->IsShared(j) ? 0 : j); k--)
                for (int st = 0; st < 2; st++)
                {
                    BOOL sh = p->IsShared(k);
                    struct LayerFx f = sh ? p->GetLayer(k)->ownval[st] : *p->GetLayerFx(k, st);

                    if ((bf.image != FXI_BOTH && bf.image != st) ||
                        (k != j && (!sh || strcasecmp(p->GetLayer(k)->shared, bf.name) != 0)))
                        continue;
                    if (ApplyFx(&f, &bf, sh, p->GetLayerFx(k, st), &p->GetLayer(k)->filefx[st]))
                    {
                        p->SetLayerFx(k, st, &f);
                        changed = TRUE;
                    }
                }
            if (!changed)
                same++;
            else if (p->SaveProject(bi.iced) == SUCCESS)
            {
                done++;
                ok = TRUE;
            }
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
    snprintf(text, sizeof(text), "%ld icon(s) changed, %ld had those effects already.", (long)done, (long)same);
    BatchReport(text, &bn);
}

/* ---- 9. Transform many icons ------------------------------------------ */

struct BatchXf
{
    struct FxXform t;   /* about the middle of each icon */
    int image;          /* FXI_... */
};

/* One image of a layer transformed in its 256 x 256 bitmap, the icon
   w x h: FALSE when out of memory. */
static BOOL XformBitMap(struct BitMap *bm, int w, int h, const struct FxXform *t)
{
    uint32 *in, *out;

    if (bm == NULL)
        return TRUE;
    in = (uint32 *)malloc(256 * 256 * 4);
    out = (uint32 *)calloc(256 * 256, 4);
    if (in == NULL || out == NULL)
    {
        free(in);
        free(out);
        return FALSE;
    }
    IGraphics->BltBitMapTags(BLITA_Source, bm, BLITA_SrcType, BLITT_BITMAP,
        BLITA_Dest, in, BLITA_DestType, BLITT_ARGB32, BLITA_DestBytesPerRow, 256 * 4,
        BLITA_Width, 256, BLITA_Height, 256, TAG_DONE);
    FxTransform((const uint32_t *)in, (uint32_t *)out, w, h, 256, t);
    IGraphics->BltBitMapTags(BLITA_Source, out, BLITA_SrcType, BLITT_ARGB32, BLITA_SrcBytesPerRow, 256 * 4,
        BLITA_Dest, bm, BLITA_DestType, BLITT_BITMAP, BLITA_UseSrcAlpha, FALSE,
        BLITA_Width, 256, BLITA_Height, 256, TAG_DONE);
    free(in);
    free(out);
    return TRUE;
}

static Object *XfCheck(struct Gadget **g, uint32 id, const char *text, BOOL on)
{
    return (Object *)(g[id] = (struct Gadget *)CheckBoxObject,
        GA_ID, id, GA_RelVerify, TRUE, GA_Text, text, GA_Selected, on,
    EndObject);
}

BOOL CGUI :: AskBatchTransform(struct BatchXf *bx)
{
    static CONST_STRPTR images[] = {"Normal image", "Selected image", "Both images", NULL};
    static CONST_STRPTR scalings[] = {"Smooth", "Sharp pixels", NULL};
    struct Gadget *g[BID_NUM];
    Object *dlg;
    BOOL ok;

    memset(g, 0, sizeof(g));
    dlg = WindowObject,
        WA_Title, "Transform many icons",
        WA_ScreenTitle, "32BitIconEd",
        ScreenTag(), m_s,
        WA_CloseGadget, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar, TRUE,
        WA_Activate, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_RAWKEY | IDCMP_GADGETUP,
        WINDOW_RefWindow, MainWindow(),
        WINDOW_Position, WPOS_CENTERWINDOW,
        WINDOW_Layout, VGroupObject,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_AddChild, FxInt(g, BID_XFSIZE, FX_XFSIZE_MIN, FX_XFSIZE_MAX, bx->t.size),
                CHILD_Label, LabelObject, LABEL_Text, "_Size (%)", LabelEnd,
                LAYOUT_AddChild, g[BID_XFSHARP] = (struct Gadget *)ChooserObject,
                    GA_ID, BID_XFSHARP, GA_RelVerify, TRUE,
                    CHOOSER_LabelArray, scalings,
                    CHOOSER_Selected, bx->t.sharp ? 1 : 0,
                EndObject,
                CHILD_Label, LabelObject, LABEL_Text, "Sca_ling", LabelEnd,
                LAYOUT_AddChild, FxInt(g, BID_XFANGLE, -FX_ANGLE_MAX + 1, FX_ANGLE_MAX, bx->t.angle),
                CHILD_Label, LabelObject, LABEL_Text, "_Rotate (degrees)", LabelEnd,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, XfCheck(g, BID_XFFLIPX, "Hori_zontally", bx->t.flipx),
                    LAYOUT_AddChild, XfCheck(g, BID_XFFLIPY, "_Vertically", bx->t.flipy),
                EndGroup,
                CHILD_Label, LabelObject, LABEL_Text, "Flip", LabelEnd,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxInt(g, BID_XFSKEWX, -FX_SKEW_MAX, FX_SKEW_MAX, bx->t.skewx),
                    CHILD_Label, LabelObject, LABEL_Text, "_Horizontal", LabelEnd,
                    LAYOUT_AddChild, FxInt(g, BID_XFSKEWY, -FX_SKEW_MAX, FX_SKEW_MAX, bx->t.skewy),
                    CHILD_Label, LabelObject, LABEL_Text, "V_ertical", LabelEnd,
                EndGroup,
                CHILD_Label, LabelObject, LABEL_Text, "Skew (degrees)", LabelEnd,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxInt(g, BID_XFPERSPX, -FX_PERSP_MAX, FX_PERSP_MAX, bx->t.perspx),
                    CHILD_Label, LabelObject, LABEL_Text, "Hor_izontal", LabelEnd,
                    LAYOUT_AddChild, FxInt(g, BID_XFPERSPY, -FX_PERSP_MAX, FX_PERSP_MAX, bx->t.perspy),
                    CHILD_Label, LabelObject, LABEL_Text, "Ver_tical", LabelEnd,
                EndGroup,
                CHILD_Label, LabelObject, LABEL_Text, "Perspective (%)", LabelEnd,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, FxInt(g, BID_XFDX, -256, 256, bx->t.dx),
                    CHILD_Label, LabelObject, LABEL_Text, "_X", LabelEnd,
                    LAYOUT_AddChild, FxInt(g, BID_XFDY, -256, 256, bx->t.dy),
                    CHILD_Label, LabelObject, LABEL_Text, "_Y", LabelEnd,
                EndGroup,
                CHILD_Label, LabelObject, LABEL_Text, "Move (pixels)", LabelEnd,
                LAYOUT_AddImage, LabelObject, LABEL_Text,
                    "About the middle of each icon; positive angles\nturn clockwise, X moves right and Y down.\n"
                    "Skew leans the top to the right and lifts the right\n"
                    "side; Perspective makes the right side and the top\n"
                    "smaller. Negative: the other way.", LabelEnd,
            EndGroup,
            LAYOUT_AddChild, g[BID_XFIMAGE] = (struct Gadget *)ChooserObject,
                GA_ID, BID_XFIMAGE, GA_RelVerify, TRUE,
                CHOOSER_LabelArray, images,
                CHOOSER_Selected, bx->image,
            EndObject,
            CHILD_Label, LabelObject, LABEL_Text, "_On", LabelEnd,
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
    if ((ok = RunDialog(dlg, NULL)))
    {
        bx->t.size = (int)(int32)GetG(g[BID_XFSIZE], INTEGER_Number);
        /* Typed: not always held to the limits yet. */
        if (bx->t.size < FX_XFSIZE_MIN) bx->t.size = FX_XFSIZE_MIN;
        if (bx->t.size > FX_XFSIZE_MAX) bx->t.size = FX_XFSIZE_MAX;
        bx->t.sharp = GetG(g[BID_XFSHARP], CHOOSER_Selected) == 1;
        bx->t.angle = (int)(int32)GetG(g[BID_XFANGLE], INTEGER_Number);
        bx->t.flipx = GetG(g[BID_XFFLIPX], GA_Selected) != 0;
        bx->t.flipy = GetG(g[BID_XFFLIPY], GA_Selected) != 0;
        bx->t.skewx = (int)(int32)GetG(g[BID_XFSKEWX], INTEGER_Number);
        bx->t.skewy = (int)(int32)GetG(g[BID_XFSKEWY], INTEGER_Number);
        bx->t.perspx = (int)(int32)GetG(g[BID_XFPERSPX], INTEGER_Number);
        bx->t.perspy = (int)(int32)GetG(g[BID_XFPERSPY], INTEGER_Number);
        bx->t.dx = (int)(int32)GetG(g[BID_XFDX], INTEGER_Number);
        bx->t.dy = (int)(int32)GetG(g[BID_XFDY], INTEGER_Number);
        bx->image = (int)GetG(g[BID_XFIMAGE], CHOOSER_Selected);
    }
    IIntuition->DisposeObject(dlg);
    return ok;
}

/* Size, rotation, flips, skew, perspective and a move for all the own layers of many icons
   (hidden ones too), about each icon's middle, on the image(s) chosen.
   Shared layers stay as they are. As Icon size: icons with a .iced file
   get it there (Export afterwards), icons with only a .info get the
   .info written anew. */
void CGUI :: BatchTransform(char (*rels)[EXP_RELLEN], int n)
{
    static struct BatchXf bx = {{100, 0, 0, 0, FX_MIDDLE, FX_MIDDLE, 0, 0}, FXI_BOTH};
    struct BatchNotes bn = {"", 0, 0};
    struct BatchIcon bi;
    char text[500], what[260], shared[1024];
    BOOL haveshared = SharedDir(shared, sizeof(shared));
    int i, todo = 0, done = 0;
    CProject *p;
    BOOL ok;

    for (i = 0; i < n; i++)
        if (BatchIconState(rels[i], &bi) && (bi.hasiced || bi.hasinfo) && !bi.unsaved)
            todo++;
    if (todo == 0)
    {
        Ask(MainWindow(), "All of these icons are open with changes that are not saved.", "OK", NULL);
        return;
    }
    if (!AskBatchTransform(&bx))
        return;
    bx.t.cx2 = bx.t.cy2 = FX_MIDDLE;
    if (!FxXformChanges(&bx.t))
    {
        Ask(MainWindow(), "Size 100%%, no rotation, flip, skew, perspective\nor move: nothing changes.", "OK", NULL);
        return;
    }
    what[0] = '\0';
    if (bx.t.size != 100)
        snprintf(what + strlen(what), sizeof(what) - strlen(what), ", size %ld%%", (long)bx.t.size);
    if (bx.t.sharp && (bx.t.size != 100 || bx.t.angle % 90 != 0 || FxXformWarps(&bx.t)))
        snprintf(what + strlen(what), sizeof(what) - strlen(what), ", sharp pixels");
    if (bx.t.angle != 0)
        snprintf(what + strlen(what), sizeof(what) - strlen(what), ", turned %ld degrees", (long)bx.t.angle);
    if (bx.t.flipx)
        snprintf(what + strlen(what), sizeof(what) - strlen(what), ", flipped horizontally");
    if (bx.t.flipy)
        snprintf(what + strlen(what), sizeof(what) - strlen(what), ", flipped vertically");
    if (bx.t.skewx != 0 || bx.t.skewy != 0)
        snprintf(what + strlen(what), sizeof(what) - strlen(what), ", skewed %ld, %ld degrees", (long)bx.t.skewx, (long)bx.t.skewy);
    if (bx.t.perspx != 0 || bx.t.perspy != 0)
        snprintf(what + strlen(what), sizeof(what) - strlen(what), ", perspective %ld%%, %ld%%", (long)bx.t.perspx, (long)bx.t.perspy);
    if (bx.t.dx != 0 || bx.t.dy != 0)
        snprintf(what + strlen(what), sizeof(what) - strlen(what), ", moved %ld, %ld", (long)bx.t.dx, (long)bx.t.dy);
    snprintf(text, sizeof(text), "Transform %ld icon(s) (%s)%s?\nPixels moved outside an icon are lost.%s",
        (long)todo, bx.image == FXI_BOTH ? "both images" : bx.image == FXI_NORMAL ? "normal image" : "selected image",
        what, FxXformWarps(&bx.t) ? "\nText layers become pixels: their text can then not be edited." : "");
    if (Ask(MainWindow(), "%s\nThis cannot be undone.", "Go ahead|Cancel", (APTR)text) == 0)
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
        if ((bi.hasiced ? p->LoadProject(bi.iced, haveshared ? shared : NULL) :
            p->LoadDiskIcon(bi.base)) != SUCCESS)
        {
            delete p;
            Note(&bn, rels[i], "could not be read");
            continue;
        }
        ok = FALSE;
        if (!p->InitLayers())
            Note(&bn, rels[i], "not enough memory");
        else
        {
            BOOL any = FALSE, mem = TRUE, nofont = FALSE;

            for (int j = 0; j < p->GetNumLayers(); j++)
                if (!p->IsShared(j))
                {
                    any = TRUE;
                    for (int st = 0; st < 2; st++)
                        if (bx.image == FXI_BOTH || bx.image == st)
                        {
                            /* A text stays text: drawn again with the
                               change (without its font, it is left as
                               it was, as in the Transform window). With a
                               skew or a perspective it becomes pixels. */
                            if (FxXformWarps(&bx.t))
                                p->SetLayerText(j, st, NULL);
                            if (p->IsText(j, st))
                            {
                                struct TextParams *tp = p->GetLayer(j)->text[st], old = *tp;
                                int err;

                                TextXformFx(tp, &bx.t, p->GetWidth(), p->GetHeight());
                                if ((err = p->RenderText(j, st)) != 0)
                                {
                                    *tp = old;
                                    if (err == 2)
                                        mem = FALSE;
                                    else
                                        nofont = TRUE;
                                }
                                continue;
                            }
                            if (!XformBitMap(p->LayerBitMap(j, st), p->GetWidth(), p->GetHeight(), &bx.t))
                                mem = FALSE;
                        }
                }
            if (nofont)
                Note(&bn, rels[i], "a text left as it was (its font is missing)");
            if (!any)
                Note(&bn, rels[i], "only shared layers");
            else if (!mem)
                Note(&bn, rels[i], "not enough memory");
            else
            {
                p->FxDirty(-1);
                /* SaveIcon gives TRUE when it wrote the icon. */
                if (bi.hasiced ? p->SaveProject(bi.iced) == SUCCESS : p->SaveIcon(bi.base) != 0)
                {
                    done++;
                    ok = TRUE;
                }
                else
                    Note(&bn, rels[i], "could not be written");
            }
        }
        FreeLayersUndo(p);
        p->FreeIcon();
        delete p;
        if (ok && bi.tab >= 0)
            ReloadTabs(rels[i], &bn);
    }
    Busy(m_win, FALSE);
    BuildExplorer(NULL, -1);
    snprintf(text, sizeof(text), "%ld icon(s) transformed.", (long)done);
    BatchReport(text, &bn);
}

/* ---- 2. New icons from pictures --------------------------------------- */

/* A picture's icon: its path without the ending (logo.png -> logo). */
static BOOL PictureBase(const char *path, char *base, size_t size)
{
    const char *file = IDOS->FilePart(path);
    const char *dot = strrchr(file, '.');

    if (strlen(path) >= size)
        return FALSE;
    strcpy(base, path);
    if (dot != NULL && dot != file)
        base[dot - path] = '\0';
    return TRUE;
}

/* Each picture of the selection (with e in it) an icon: one size and fit
   for all (kept for each picture), saved at once as name.iced beside
   it, not opened. */
void CGUI :: BatchPictures(struct ExpEntry *e)
{
    struct BatchNotes bn = {"", 0, 0};
    struct ExpEntry *list = NULL;
    char path[1024], base[1024], iced[1024], info[1024], text[200];
    char (*made)[1024] = NULL;
    int i, k, n, pics = 0, taken = 0, done = 0, kept = 0, nmade = 0, a;
    int32 w = 64, h = 64, fit = FIT_FIT;
    int type = m_cfg->GetNewType();
    uint32 *img;

    n = CollectEntries(e, &list);
    for (i = 0; i < n; i++)
        if (list[i].kind == EXP_PICTURE && ProjPath(list[i].rel, "", path, sizeof(path)) &&
            PictureBase(path, base, sizeof(base)))
        {
            pics++;
            snprintf(iced, sizeof(iced), "%s" LAYERS_SUFFIX, base);
            snprintf(info, sizeof(info), "%s.info", base);
            if (Exists(iced) || Exists(info))
                taken++;
            if (pics == 1)
                GetPicSize(list[i].rel, &w, &h, &fit);
        }
    if (pics == 0)
    {
        free(list);
        Ask(MainWindow(), "There are no pictures in the selection.", "OK", NULL);
        return;
    }
    snprintf(text, sizeof(text), "New icons from %ld picture(s):", (long)pics);
    if (!AskIconSize(0, 0, &w, &h, &fit, text))
    {
        free(list);
        return;
    }
    a = 1;
    if (taken > 0)
    {
        snprintf(text, sizeof(text), "Make %ld icon(s)?\n%ld of the names have an icon already.", (long)pics, (long)taken);
        a = Ask(MainWindow(), "%s", "Replace all|Skip existing|Cancel", (APTR)text);
    }
    else
    {
        snprintf(text, sizeof(text), "Make %ld icon(s), each beside its picture?", (long)pics);
        a = Ask(MainWindow(), "%s", "Go ahead|Cancel", (APTR)text);
    }
    if (a == 0 || (made = (char (*)[1024])malloc(pics * sizeof(*made))) == NULL)
    {
        free(list);
        return;
    }
    Busy(m_win, TRUE);
    for (i = 0; i < n; i++)
    {
        CProject *pic, *p;
        struct BatchIcon bi;
        char rel[EXP_RELLEN];
        BOOL exists, dup = FALSE, written = FALSE;
        int32 iw, ih;
        int r;

        if (list[i].kind != EXP_PICTURE || !ProjPath(list[i].rel, "", path, sizeof(path)) ||
            !PictureBase(path, base, sizeof(base)))
            continue;
        snprintf(iced, sizeof(iced), "%s" LAYERS_SUFFIX, base);
        snprintf(info, sizeof(info), "%s.info", base);
        for (k = 0; k < nmade; k++)
            if (strcasecmp(made[k], base) == 0)
                dup = TRUE;
        if (dup)
        {
            Note(&bn, list[i].rel, "another picture made that icon");
            continue;
        }
        exists = Exists(iced) || Exists(info);
        if (exists && taken > 0 && a == 2)
        {
            kept++;
            continue;
        }
        /* The icon's own state: open with changes, or open to load again. */
        snprintf(rel, sizeof(rel), "%s", list[i].rel);
        PictureBase(list[i].rel, rel, sizeof(rel));
        bi.tab = -1;
        if (exists && BatchIconState(rel, &bi) && bi.unsaved)
        {
            Note(&bn, list[i].rel, "its icon is open with changes not saved");
            continue;
        }
        pic = new CProject;
        r = pic->LoadPicture(path, 4096 * 4096);
        if (r != SUCCESS)
        {
            pic->FreeIcon();
            delete pic;
            Note(&bn, list[i].rel, r == TOOLARGE ? "too large" : "could not be read");
            continue;
        }
        pic->SetName(path);
        PictureTransparency(pic, TRUE);
        iw = w;
        ih = h;
        if (fit & FIT_OWNSIZE)
            PictureIconSize(pic->GetWidth(), pic->GetHeight(), &iw, &ih);
        img = (uint32 *)malloc(iw * ih * 4);
        if (img == NULL || !MakeIconImage(pic->GetPicture(), 0, 0, pic->GetWidth(), pic->GetHeight(), img, iw, ih, fit & (FIT_MODE | FIT_SHARP)))
        {
            free(img);
            pic->FreeIcon();
            delete pic;
            Note(&bn, list[i].rel, "not enough memory");
            continue;
        }
        pic->FreeIcon();
        delete pic;
        p = new CProject;
        r = p->LoadDefaultIcon(type);
        if (r == SUCCESS && p->InitLayers() && p->SetImageARGB(img, iw, ih, 0) && p->SetImageARGB(img, iw, ih, 1) &&
            p->SaveProject(iced) == SUCCESS)
        {
            done++;
            written = TRUE;
            strcpy(made[nmade++], base);
            SetPicSize(list[i].rel, w, h, fit);
        }
        else
            Note(&bn, list[i].rel, "the icon could not be made or written");
        free(img);
        if (r == SUCCESS)
        {
            FreeLayersUndo(p);
            p->FreeIcon();
        }
        delete p;
        if (written && bi.tab >= 0)
            ReloadTabs(rel, &bn);
    }
    Busy(m_win, FALSE);
    free(made);
    free(list);
    SaveSession();
    BuildExplorer(NULL, -1);
    if (kept > 0)
        snprintf(text, sizeof(text), "%ld icon(s) made, %ld kept as they were.", (long)done, (long)kept);
    else
        snprintf(text, sizeof(text), "%ld icon(s) made.", (long)done);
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
    case BATCH_SIZE:
    case BATCH_TRIM:
    case BATCH_CENTRE:
        BatchSize(rels, n, what);
        break;
    case BATCH_EFFECTS:
        BatchEffects(rels, n);
        break;
    case BATCH_TRANSFORM:
        BatchTransform(rels, n);
        break;
    }
    free(rels);
}
