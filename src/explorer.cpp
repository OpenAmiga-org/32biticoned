/* The project explorer (docs/workspace.md): the tree of the project's
   drawers, icons and pictures at the left of the window, its context
   menu, and what it does with the files: New icon, New drawer, Rename,
   Move, Delete and Export. Also Add to project, for an icon opened from
   outside the project. */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <gadgets/listbrowser.h>
#include <intuition/menuclass.h>
#include <intuition/sghooks.h>
#include <devices/inputevent.h>
#include <datatypes/datatypes.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/listbrowser.h>
#include <proto/layout.h>
#include <proto/datatypes.h>
#include <proto/graphics.h>
#include "gui.h"
#include "config.h"
#include "project.h"
#include "workspace.h"

extern char defname[];

/* Context menu items. */
enum {CTX_NONE, CTX_OPEN, CTX_EXPORT, CTX_NEWICON, CTX_NEWDRAWER, CTX_RENAME, CTX_MOVE, CTX_DELETE};

#define NAMELEN 108     /* a file name, as AmigaOS allows */

static struct ExpEntry *Entry(struct Node *node)
{
    struct ExpEntry *e = NULL;

    IListBrowser->GetListBrowserNodeAttrs(node, LBNA_UserData, &e, TAG_DONE);
    return e;
}

static int32 Generation(struct Node *node)
{
    uint32 gen = 0;

    IListBrowser->GetListBrowserNodeAttrs(node, LBNA_Generation, &gen, TAG_DONE);
    return (int32)gen;
}

static uint32 NodeFlags(struct Node *node)
{
    uint32 flags = 0;

    IListBrowser->GetListBrowserNodeAttrs(node, LBNA_Flags, &flags, TAG_DONE);
    return flags;
}

/* dir/name, or name in the root. */
static void RelJoin(const char *dir, const char *name, char *out, size_t size)
{
    snprintf(out, size, "%s%s%s", dir, dir[0] != '\0' ? "/" : "", name);
}

/* The drawer an entry is in ("" for the root). */
static void RelParent(const char *rel, char *out, size_t size)
{
    const char *s = strrchr(rel, '/');

    snprintf(out, size, "%.*s", s != NULL ? (int)(s - rel) : 0, rel);
}

static const char *RelName(const char *rel)
{
    const char *s = strrchr(rel, '/');

    return s != NULL ? s + 1 : rel;
}

/* A name typed for a new entry: not empty, no drawer in it. */
static BOOL GoodName(const char *name)
{
    return name[0] != '\0' && strpbrk(name, ":/") == NULL;
}

/* The project's drawer + rel + suffix. */
BOOL CGUI :: ProjPath(const char *rel, const char *suffix, char *out, size_t size)
{
    snprintf(out, size, "%s", m_projroot);
    if (rel[0] != '\0' && !IDOS->AddPart(out, rel, size))
        return FALSE;
    if (strlen(out) + strlen(suffix) >= size)
        return FALSE;
    strcat(out, suffix);
    return TRUE;
}

/* Whether a tab's icon lies in the open project's drawers (build/ is
   not one of them); rel gets its name from the project's drawer, without
   .info or .iced. */
BOOL CGUI :: InProject(CProject *p, char *rel, size_t size)
{
    char dir[1024], full[1024];
    const char *name, *sub;
    size_t n, rl;

    if (m_projfile[0] == '\0' || p == NULL || strcmp(p->GetName(), defname) == 0)
        return FALSE;
    name = p->GetName();
    n = IDOS->PathPart(name) - name;
    if (n >= sizeof(dir))
        return FALSE;
    memcpy(dir, name, n);
    dir[n] = '\0';
    if (!FullName(dir, full, sizeof(full)))
        return FALSE;
    rl = strlen(m_projroot);
    if (strncasecmp(full, m_projroot, rl) != 0)
        return FALSE;
    if (full[rl] == '\0')
        sub = "";
    else if (m_projroot[rl - 1] == ':')
        sub = full + rl;
    else if (full[rl] == '/')
        sub = full + rl + 1;
    else
        return FALSE;
    if (strncasecmp(sub, "build", 5) == 0 && (sub[5] == '\0' || sub[5] == '/'))
        return FALSE;
    if (rel != NULL)
        snprintf(rel, size, "%s%s%s", sub, sub[0] != '\0' ? "/" : "", IDOS->FilePart(name));
    return TRUE;
}

/* The tab of a project icon, or -1. */
int CGUI :: FindTab(const char *rel)
{
    char r[EXP_RELLEN];
    int i;

    for (i = 0; i < m_numdocs; i++)
        if (InProject(i == m_curdoc ? m_proj : m_docs[i].proj, r, sizeof(r)) && strcasecmp(r, rel) == 0)
            return i;
    return -1;
}

/* ---- The tree --------------------------------------------------------- */

/* A name found in a drawer. */
struct ScanItem
{
    char name[NAMELEN];
    uint8 kind, hasinfo, hasiced;
};

/* Drawers first, then by name; a picture before its icon. */
static int CmpItems(const void *a, const void *b)
{
    const struct ScanItem *x = (const struct ScanItem *)a, *y = (const struct ScanItem *)b;
    int c;

    if ((x->kind == EXP_DRAWER) != (y->kind == EXP_DRAWER))
        return x->kind == EXP_DRAWER ? -1 : 1;
    if ((c = strcasecmp(x->name, y->name)) != 0)
        return c;
    return (int)x->kind - (int)y->kind == 0 ? 0 : (x->kind == EXP_PICTURE ? -1 : 1);
}

/* Whether datatypes reads a file as a picture. */
static BOOL IsPicture(const char *path)
{
    BPTR lock;
    struct DataType *dt;
    BOOL pic = FALSE;

    if ((lock = QuietLock(path)) == 0)
        return FALSE;
    if ((dt = IDataTypes->ObtainDataTypeA(DTST_FILE, (APTR)lock, NULL)) != NULL)
    {
        pic = dt->dtn_Header->dth_GroupID == GID_PICTURE;
        IDataTypes->ReleaseDataType(dt);
    }
    IDOS->UnLock(lock);
    return pic;
}

/* What a drawer holds, for the explorer: its drawers (not build/ in the
   root), one icon per name (foo.info, foo.iced or both) and its
   pictures. Returns the number of items in *out (malloc'd). */
static int ScanDir(const char *path, BOOL root, struct ScanItem **out)
{
    APTR ctx;
    struct ExamineData *ed;
    struct ScanItem *items = NULL, *it;
    int n = 0, max = 0, i;
    char base[NAMELEN], file[1024];
    size_t len;
    BOOL info;

    *out = NULL;
    if ((ctx = IDOS->ObtainDirContextTags(EX_StringNameInput, path,
            EX_DataFields, EXF_NAME | EXF_TYPE, TAG_DONE)) == NULL)
        return 0;
    while ((ed = IDOS->ExamineDir(ctx)) != NULL)
    {
        it = NULL;
        if (EXD_IS_LINK(ed))
            continue;
        if (n == max)
        {
            struct ScanItem *more = (struct ScanItem *)realloc(items, (max + 32) * sizeof(*items));

            if (more == NULL)
                break;
            items = more;
            max += 32;
        }
        if (EXD_IS_DIRECTORY(ed))
        {
            if (root && strcasecmp(ed->Name, "build") == 0)
                continue;
            it = &items[n++];
            snprintf(it->name, sizeof(it->name), "%s", ed->Name);
            it->kind = EXP_DRAWER;
            it->hasinfo = it->hasiced = 0;
            continue;
        }
        if (!EXD_IS_FILE(ed))
            continue;
        len = strlen(ed->Name);
        if ((info = HasSuffix(ed->Name, ".info")) || HasSuffix(ed->Name, LAYERS_SUFFIX))
        {
            len -= info ? 5 : strlen(LAYERS_SUFFIX);
            if (len == 0 || len >= sizeof(base))
                continue;
            memcpy(base, ed->Name, len);
            base[len] = '\0';
            for (i = 0; i < n; i++)
                if (items[i].kind == EXP_ICON && strcasecmp(items[i].name, base) == 0)
                {
                    it = &items[i];
                    break;
                }
            if (it == NULL)
            {
                it = &items[n++];
                strcpy(it->name, base);
                it->kind = EXP_ICON;
                it->hasinfo = it->hasiced = 0;
            }
            if (info)
                it->hasinfo = 1;
            else
                it->hasiced = 1;
            continue;
        }
        if (HasSuffix(ed->Name, PROJECT_SUFFIX) || HasSuffix(ed->Name, ".tmp") ||
            HasSuffix(ed->Name, OLDLAYERS_SUFFIX) || len >= NAMELEN)
            continue;
        snprintf(file, sizeof(file), "%s", path);
        if (!IDOS->AddPart(file, ed->Name, sizeof(file)) || !IsPicture(file))
            continue;
        it = &items[n++];
        strcpy(it->name, ed->Name);
        it->kind = EXP_PICTURE;
        it->hasinfo = it->hasiced = 0;
    }
    IDOS->ReleaseDirContext(ctx);
    if (n > 1)
        qsort(items, n, sizeof(*items), CmpItems);
    *out = items;
    return n;
}

/* Puts the entries of the drawer rel into the list: after parent (its
   node), or at the end for the root. Returns how many. */
int CGUI :: ScanInto(struct Node *parent, const char *rel, int gen)
{
    struct ScanItem *items;
    struct ExpEntry *e;
    struct Node *node, *pred = parent;
    char path[1024], label[NAMELEN + 8];
    int n, i, j, added = 0;

    if (!ProjPath(rel, "", path, sizeof(path)))
        return 0;
    n = ScanDir(path, rel[0] == '\0', &items);
    for (i = 0; i < n; i++)
    {
        if ((e = (struct ExpEntry *)malloc(sizeof(*e))) == NULL)
            break;
        RelJoin(rel, items[i].name, e->rel, sizeof(e->rel));
        e->kind = items[i].kind;
        e->hasinfo = items[i].hasinfo;
        e->hasiced = items[i].hasiced;
        e->scanned = 0;
        /* logo.png and its icon: the icon as logo.png.info. */
        snprintf(label, sizeof(label), "%s", items[i].name);
        if (e->kind == EXP_ICON)
            for (j = 0; j < n; j++)
                if (items[j].kind == EXP_PICTURE && strcasecmp(items[j].name, items[i].name) == 0)
                {
                    snprintf(label, sizeof(label), "%s.info", items[i].name);
                    break;
                }
        if ((node = IListBrowser->AllocListBrowserNode(1,
                LBNA_Generation, gen,
                LBNA_Flags, e->kind == EXP_DRAWER ? LBFLG_HASCHILDREN : 0,
                LBNA_UserData, e,
                LBNA_Column, 0, LBNCA_CopyText, TRUE, LBNCA_Text, label,
                TAG_DONE)) == NULL)
        {
            free(e);
            break;
        }
        if (pred != NULL)
            IExec->Insert(&m_explabels, node, pred);
        else
            IExec->AddTail(&m_explabels, node);
        pred = node;
        added++;
    }
    free(items);
    return added;
}

void CGUI :: FreeExplorerList()
{
    struct Node *node;

    for (node = m_explabels.lh_Head; node->ln_Succ != NULL; node = node->ln_Succ)
        free(Entry(node));
    IListBrowser->FreeListBrowserList(&m_explabels);
    IExec->NewList(&m_explabels);
    /* New entries may get the addresses of the old ones. */
    m_expgen++;
}

/* The list is taken off the gadget while it changes. */
void CGUI :: ExpDetach()
{
    struct Window *win = MainWindow();

    m_expbusy = TRUE;
    if (m_expgad != NULL && win != NULL)
        IIntuition->SetGadgetAttrs(m_expgad, win, NULL, LISTBROWSER_Labels, ~0, TAG_DONE);
}

void CGUI :: ExpAttach(struct Node *sel, int32 top)
{
    struct Window *win = MainWindow();

    if (m_expgad != NULL && win != NULL)
    {
        IIntuition->SetGadgetAttrs(m_expgad, win, NULL,
            LISTBROWSER_Labels, &m_explabels,
            /* No entry to select: none, not the old row number. */
            sel != NULL ? LISTBROWSER_SelectedNode : LISTBROWSER_Selected, sel != NULL ? (uint32)sel : (uint32)-1,
            top >= 0 ? LISTBROWSER_Top : TAG_IGNORE, top,
            TAG_DONE);
        if (sel != NULL)
            IIntuition->SetGadgetAttrs(m_expgad, win, NULL, LISTBROWSER_MakeNodeVisible, sel, TAG_DONE);
        IIntuition->RefreshGList(m_expgad, win, NULL, 1);
    }
    m_expbusy = FALSE;
}

/* Visible: every drawer above it is open. */
static BOOL ListedOpen(char (*open)[EXP_RELLEN], int n, const char *rel)
{
    int i;

    for (i = 0; i < n; i++)
        if (strcasecmp(open[i], rel) == 0)
            return TRUE;
    return FALSE;
}

/* Builds the tree again from the disk: after a project is opened, or the
   files changed. The drawers that were open stay open, and so do those
   that lead to selrel, which is selected (selkind: its kind; any kind
   when -1). */
void CGUI :: BuildExplorer(const char *selrel, int selkind)
{
    char (*open)[EXP_RELLEN] = NULL;
    struct Node *node, *sel = NULL;
    struct ExpEntry *e;
    int nopen = 0, maxopen = 0;
    int32 cut = 0, gen, top = -1;
    const char *s;

    if (m_expgad != NULL)
        IIntuition->GetAttr(LISTBROWSER_Top, (Object *)m_expgad, (uint32 *)&top);
    /* The open drawers, and the drawers above selrel. */
    maxopen = 64;
    open = (char (*)[EXP_RELLEN])malloc(maxopen * EXP_RELLEN);
    for (node = m_explabels.lh_Head; open != NULL && node->ln_Succ != NULL; node = node->ln_Succ)
    {
        gen = Generation(node);
        if (cut != 0 && gen > cut)
            continue;
        cut = 0;
        if ((NodeFlags(node) & LBFLG_HASCHILDREN) != 0)
        {
            if ((NodeFlags(node) & LBFLG_SHOWCHILDREN) == 0)
                cut = gen;
            else if ((e = Entry(node)) != NULL && nopen < maxopen)
                strcpy(open[nopen++], e->rel);
        }
    }
    for (s = selrel != NULL ? strchr(selrel, '/') : NULL; open != NULL && s != NULL && nopen < maxopen; s = strchr(s + 1, '/'))
        snprintf(open[nopen++], EXP_RELLEN, "%.*s", (int)(s - selrel), selrel);
    ExpDetach();
    FreeExplorerList();
    if (m_projfile[0] != '\0')
    {
        ScanInto(NULL, "", 1);
        /* The children follow their drawer, so this loop goes on into
           them. */
        for (node = m_explabels.lh_Head; node->ln_Succ != NULL; node = node->ln_Succ)
        {
            e = Entry(node);
            if (e->kind == EXP_DRAWER && open != NULL && ListedOpen(open, nopen, e->rel))
            {
                IListBrowser->SetListBrowserNodeAttrs(node, LBNA_Flags, LBFLG_HASCHILDREN | LBFLG_SHOWCHILDREN, TAG_DONE);
                ScanInto(node, e->rel, Generation(node) + 1);
                e->scanned = 1;
            }
            if (selrel != NULL && selrel[0] != '\0' && sel == NULL && strcasecmp(e->rel, selrel) == 0 &&
                (selkind < 0 || selkind == e->kind))
                sel = node;
        }
    }
    free(open);
    ExpAttach(sel, sel != NULL ? -1 : top);
}

/* A drawer opened in the tree for the first time: its entries. */
void CGUI :: ScanOpenDrawers()
{
    struct Node *node, *sel = NULL;
    struct ExpEntry *e;
    int32 cut = 0, gen, top = 0;
    BOOL any = FALSE;

    for (node = m_explabels.lh_Head; node->ln_Succ != NULL; node = node->ln_Succ)
        if ((NodeFlags(node) & LBFLG_SHOWCHILDREN) != 0 && (e = Entry(node)) != NULL &&
            e->kind == EXP_DRAWER && !e->scanned)
            any = TRUE;
    if (!any)
        return;
    IIntuition->GetAttr(LISTBROWSER_Top, (Object *)m_expgad, (uint32 *)&top);
    IIntuition->GetAttr(LISTBROWSER_SelectedNode, (Object *)m_expgad, (uint32 *)&sel);
    ExpDetach();
    for (node = m_explabels.lh_Head; node->ln_Succ != NULL; node = node->ln_Succ)
    {
        gen = Generation(node);
        if (cut != 0 && gen > cut)
            continue;
        cut = 0;
        if ((NodeFlags(node) & LBFLG_HASCHILDREN) == 0)
            continue;
        if ((NodeFlags(node) & LBFLG_SHOWCHILDREN) == 0)
        {
            cut = gen;
            continue;
        }
        e = Entry(node);
        if (!e->scanned)
        {
            ScanInto(node, e->rel, gen + 1);
            e->scanned = 1;
        }
    }
    ExpAttach(sel, top);
}

/* The explorer gadget, at the left of the window. */
Object *CGUI :: CreateExplorer()
{
    m_expgad = (struct Gadget *)ListBrowserObject,
        GA_ID, GADID_EXPLORER,
        GA_RelVerify, TRUE,
        LISTBROWSER_Labels, &m_explabels,
        LISTBROWSER_Hierarchical, TRUE,
        LISTBROWSER_ShowSelected, TRUE,
        LISTBROWSER_AutoVirtualWidth, TRUE,
    EndObject;
    return (Object *)m_expgad;
}

struct ExpEntry *CGUI :: SelectedEntry()
{
    struct Node *node = NULL;

    if (m_expgad == NULL)
        return NULL;
    IIntuition->GetAttr(LISTBROWSER_SelectedNode, (Object *)m_expgad, (uint32 *)&node);
    return node != NULL ? Entry(node) : NULL;
}

/* Double-click: an icon opens in a tab (or its tab comes to the front);
   a drawer opens or closes. */
void CGUI :: OpenEntry(struct ExpEntry *e)
{
    char path[1024];
    int i;

    if (e->kind == EXP_ICON)
    {
        if ((i = FindTab(e->rel)) >= 0)
        {
            SwitchDoc(i);
            UpdateTabs();
            return;
        }
        if (ProjPath(e->rel, e->hasiced ? LAYERS_SUFFIX : ".info", path, sizeof(path)))
            OpenPath(path, FALSE);
        UpdateTabs();
    }
    else if (e->kind == EXP_DRAWER)
    {
        struct Node *node = NULL;
        struct Window *win = MainWindow();

        IIntuition->GetAttr(LISTBROWSER_SelectedNode, (Object *)m_expgad, (uint32 *)&node);
        if (node == NULL || win == NULL)
            return;
        /* The messages have a 16-bit depth: built, not passed as
           arguments. */
        if ((NodeFlags(node) & LBFLG_SHOWCHILDREN) != 0)
        {
            struct lbHideChildren m = {LBM_HIDECHILDREN, NULL, node, 1};

            IIntuition->DoGadgetMethodA(m_expgad, win, NULL, (Msg)&m);
        }
        else
        {
            struct lbShowChildren m = {LBM_SHOWCHILDREN, NULL, node, 1};

            IIntuition->DoGadgetMethodA(m_expgad, win, NULL, (Msg)&m);
            ScanOpenDrawers();
        }
    }
    /* Pictures open in image tabs (step 7). */
}

void CGUI :: ExplorerEvent()
{
    uint32 event = LBRE_NORMAL;
    struct ExpEntry *e;

    IIntuition->GetAttr(LISTBROWSER_RelEvent, (Object *)m_expgad, &event);
    if (event == LBRE_SHOWCHILDREN)
        ScanOpenDrawers();
    else if (event == LBRE_DOUBLECLICK && (e = SelectedEntry()) != NULL)
        OpenEntry(e);
}

/* ---- The context menu ------------------------------------------------- */

static Object *MenuItem(const char *label, uint32 id, BOOL disabled)
{
    return (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_ITEM,
        MA_Label, label, MA_ID, id, MA_Disabled, disabled, TAG_DONE);
}

static Object *ContextMenu(const uint32 *ids, int n, BOOL noexport)
{
    static const char *labels[] =
    {
        "", "Open", "Export", "New icon...", "New drawer...", "Rename...", "Move...", "Delete..."
    };
    Object *strip, *title, *item;
    int i;

    if ((strip = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_ROOT, TAG_DONE)) == NULL)
        return NULL;
    if ((title = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_MENU,
            MA_Label, "Explorer", TAG_DONE)) == NULL)
    {
        IIntuition->DisposeObject(strip);
        return NULL;
    }
    IIntuition->SetAttrs(strip, MA_AddChild, title, TAG_DONE);
    for (i = 0; i < n; i++)
        if ((item = MenuItem(labels[ids[i]], ids[i], ids[i] == CTX_EXPORT && noexport)) != NULL)
            IIntuition->SetAttrs(title, MA_AddChild, item, TAG_DONE);
    return strip;
}

/* The menus that pop up over the tree (made once; the hook only picks
   one). Items that need a later step come with it. */
void CGUI :: CreateContextMenus()
{
    static const uint32 drawer[] = {CTX_NEWICON, CTX_NEWDRAWER, CTX_RENAME, CTX_MOVE, CTX_DELETE};
    static const uint32 icon[] = {CTX_OPEN, CTX_EXPORT, CTX_RENAME, CTX_MOVE, CTX_DELETE};
    static const uint32 picture[] = {CTX_RENAME, CTX_MOVE, CTX_DELETE};
    static const uint32 root[] = {CTX_NEWICON, CTX_NEWDRAWER};

    m_ctxmenu[CTXM_DRAWER] = ContextMenu(drawer, 5, FALSE);
    m_ctxmenu[CTXM_ICON] = ContextMenu(icon, 5, FALSE);
    m_ctxmenu[CTXM_ICONNOEXPORT] = ContextMenu(icon, 5, TRUE);
    m_ctxmenu[CTXM_PICTURE] = ContextMenu(picture, 3, FALSE);
    m_ctxmenu[CTXM_ROOT] = ContextMenu(root, 2, FALSE);
}

void CGUI :: FreeContextMenus()
{
    int i;

    for (i = 0; i < CTXM_NUM; i++)
    {
        if (m_ctxmenu[i] != NULL)
            IIntuition->DisposeObject(m_ctxmenu[i]);
        m_ctxmenu[i] = NULL;
    }
}

/* Called by Intuition (not on iconed's task) when the menus are about to
   open: over the tree, the menu for the entry under the pointer (the
   root's below the last entry); elsewhere the window's menus. */
void CGUI :: ContextQuery(struct Window *win, struct ContextMenuMsg *msg)
{
    struct Gadget *g = m_expgad;
    struct Node *node, *hit = NULL;
    struct ExpEntry *e;
    int32 mx = win->MouseX, my = win->MouseY, row, rowh, gen, cut = 0, index = 0;
    uint32 top = 0;

    msg->Menu = NULL;
    msg->Context = NULL;
    if (g == NULL || !m_hasexplorer || m_expbusy || m_projfile[0] == '\0' ||
        mx < g->LeftEdge || mx >= g->LeftEdge + g->Width ||
        my < g->TopEdge || my >= g->TopEdge + g->Height)
        return;
    /* Only for a menu given: a right-click elsewhere leaves a pick
       still queued as it was. */
    m_ctxgen = m_expgen;
    /* The row: the font's height per entry, under a frame of 2. */
    rowh = win->RPort->Font != NULL ? win->RPort->Font->tf_YSize : 8;
    if (rowh < 1)
        rowh = 8;
    row = (my - g->TopEdge - 2) / rowh;
    IIntuition->GetAttr(LISTBROWSER_Top, (Object *)g, &top);
    row += top;
    for (node = m_explabels.lh_Head; row >= 0 && node->ln_Succ != NULL; node = node->ln_Succ)
    {
        gen = Generation(node);
        if (cut != 0 && gen > cut)
            continue;
        cut = 0;
        if ((NodeFlags(node) & (LBFLG_HASCHILDREN | LBFLG_SHOWCHILDREN)) == LBFLG_HASCHILDREN)
            cut = gen;
        if (index++ == row)
        {
            hit = node;
            break;
        }
    }
    if (hit == NULL || (e = Entry(hit)) == NULL)
    {
        msg->Menu = m_ctxmenu[CTXM_ROOT];
        msg->Context = &m_exproot;
        return;
    }
    msg->Context = e;
    if (e->kind == EXP_DRAWER)
        msg->Menu = m_ctxmenu[CTXM_DRAWER];
    else if (e->kind == EXP_PICTURE)
        msg->Menu = m_ctxmenu[CTXM_PICTURE];
    else
        msg->Menu = m_ctxmenu[e->hasiced ? CTXM_ICON : CTXM_ICONNOEXPORT];
}

/* A pick in the explorer's context menu. context: the entry it popped up
   for (checked: the tree may have been built again since). */
void CGUI :: ExplorerCommand(uint32 id, APTR context)
{
    struct Node *node;
    struct ExpEntry *e = NULL, copy;

    /* A menu from before the tree was built again. */
    if (m_projfile[0] == '\0' || m_ctxgen != m_expgen)
        return;
    if (context == &m_exproot)
        e = &m_exproot;
    else
        for (node = m_explabels.lh_Head; node->ln_Succ != NULL; node = node->ln_Succ)
            if (Entry(node) == context)
            {
                e = (struct ExpEntry *)context;
                break;
            }
    if (e == NULL)
        return;
    /* The tree is built again by most commands: work on a copy. */
    copy = *e;
    switch (id)
    {
    case CTX_OPEN:
        OpenEntry(&copy);
        break;
    case CTX_EXPORT:
        if (ExportEntry(copy.rel))
            BuildExplorer(copy.rel, EXP_ICON);
        break;
    case CTX_NEWICON:
        ExpNewIcon(copy.rel);
        break;
    case CTX_NEWDRAWER:
        ExpNewDrawer(copy.rel);
        break;
    case CTX_RENAME:
        ExpRename(&copy);
        break;
    case CTX_MOVE:
        ExpMove(&copy);
        break;
    case CTX_DELETE:
        ExpDelete(&copy);
        break;
    }
}

/* ---- Small windows ---------------------------------------------------- */

enum {DLG_OK = 1, DLG_CANCEL, DLG_STRING, DLG_LIST, DLG_CHECK, DLG_W, DLG_H};

/* The name field's edit hook: Esc ends the editing with the code 0x1B,
   so the dialog can tell it from Return (the gadget gives no code of
   its own for Esc). */
static uint32 escfunc(struct Hook *hook, struct SGWork *sgw, uint32 *msg)
{
    if (*msg != SGH_KEY)
        return 0;
    if (sgw->IEvent != NULL && sgw->IEvent->ie_Class == IECLASS_RAWKEY &&
        sgw->IEvent->ie_Code == 0x45)
    {
        sgw->Actions = SGA_END;     /* the text stays as it was */
        sgw->Code = 0x1b;
    }
    return 1;
}

static struct Hook eschook = {{NULL, NULL}, (HOOKFUNC)escfunc, NULL, NULL};

/* Runs a small window over the main one until OK (the button, or Return
   in the text field, or a double-click in list) or Cancel (the button,
   Esc or the close gadget). The caller reads the gadgets and disposes of dlg. */
BOOL CGUI :: RunDialog(Object *dlg, struct Gadget *activate, struct Gadget *list)
{
    struct Window *win;
    Object *layout = NULL;
    uint32 sigmask = 0, othersig = 0, result;
    uint16 code;
    BOOL done = FALSE, ok = FALSE;

    if (dlg == NULL || (win = RA_OpenWindow(dlg)) == NULL)
        return FALSE;
    IIntuition->SetAttrs(m_win, WA_BusyPointer, TRUE, TAG_DONE);
    if (activate != NULL)
    {
        IIntuition->GetAttr(WINDOW_Layout, dlg, (uint32 *)&layout);
        if (layout == NULL || !ILayout->ActivateLayoutGadget((struct Gadget *)layout, win, NULL, (uint32)activate))
            IIntuition->ActivateGadget(activate, win, NULL);
    }
    IIntuition->GetAttr(WINDOW_SigMask, dlg, &sigmask);
    IIntuition->GetAttr(WINDOW_SigMask, m_win, &othersig);
    while (!done)
    {
        IExec->Wait(sigmask | othersig);
        /* Keep the main window's messages flowing (refreshes). */
        while (IIntuition->IDoMethod(m_win, WM_HANDLEINPUT, &code) != WMHI_LASTMSG)
            ;
        while (!done && (result = IIntuition->IDoMethod(dlg, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG)
        {
            switch (result & WMHI_CLASSMASK)
            {
            case WMHI_CLOSEWINDOW:
                done = TRUE;
                break;
            case WMHI_RAWKEY:
                if ((result & WMHI_KEYMASK) == 0x45)            /* Esc */
                    done = TRUE;
                else if ((result & WMHI_KEYMASK) == 0x44 || (result & WMHI_KEYMASK) == 0x43)
                    done = ok = TRUE;                           /* Return, Enter */
                break;
            case WMHI_GADGETUP:
                switch (result & WMHI_GADGETMASK)
                {
                case DLG_OK:
                    done = ok = TRUE;
                    break;
                case DLG_CANCEL:
                    done = TRUE;
                    break;
                case DLG_STRING:
                    /* The key that ended the editing: Return confirms,
                       Esc (from eschook) cancels, Tab only moves on. */
                    if (code == 0x1b)
                        done = TRUE;
                    else if (code != 0x09)
                        done = ok = TRUE;
                    break;
                case DLG_LIST:
                    {
                        uint32 event = 0;

                        if (list != NULL)
                            IIntuition->GetAttr(LISTBROWSER_RelEvent, (Object *)list, &event);
                        if (event == LBRE_DOUBLECLICK)
                            done = ok = TRUE;
                    }
                    break;
                }
                break;
            }
        }
    }
    IIntuition->SetAttrs(m_win, WA_BusyPointer, FALSE, TAG_DONE);
    IIntuition->IDoMethod(dlg, WM_CLOSE);
    return ok;
}

/* A dialog window: title, a line of text, then the given content. */
#define DIALOG(title) \
    WindowObject, \
        WA_Title, (title), \
        WA_ScreenTitle, "32BitIconEd", \
        ScreenTag(), m_s, \
        WA_CloseGadget, TRUE, \
        WA_DepthGadget, TRUE, \
        WA_DragBar, TRUE, \
        WA_Activate, TRUE, \
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_RAWKEY | IDCMP_GADGETUP, \
        WINDOW_RefWindow, MainWindow(), \
        WINDOW_Position, WPOS_CENTERWINDOW

static Object *Buttons(const char *ok)
{
    return HGroupObject,
        LAYOUT_AddChild, ButtonObject, GA_ID, DLG_OK, GA_RelVerify, TRUE, GA_Text, ok, EndObject,
        CHILD_WeightedWidth, 0,
        LAYOUT_AddChild, SpaceObject, EndObject,
        LAYOUT_AddChild, ButtonObject, GA_ID, DLG_CANCEL, GA_RelVerify, TRUE, GA_Text, "_Cancel", EndObject,
        CHILD_WeightedWidth, 0,
    EndGroup;
}

/* Asks for a name (and, with w and h, a size). FALSE: cancelled. */
BOOL CGUI :: AskName(const char *title, const char *text, char *name, size_t size, int32 *w, int32 *h)
{
    struct Gadget *str = NULL, *wg = NULL, *hg = NULL;
    Object *dlg, *sizes = NULL;
    STRPTR s = NULL;
    uint32 v;
    BOOL ok;

    if (w != NULL && h != NULL)
        sizes = HGroupObject,
            LAYOUT_AddChild, wg = (struct Gadget *)IntegerObject,
                GA_ID, DLG_W, GA_TabCycle, TRUE,
                INTEGER_Number, *w, INTEGER_Minimum, 16, INTEGER_Maximum, 256,
            EndObject,
            Label("Width"),
            LAYOUT_AddChild, hg = (struct Gadget *)IntegerObject,
                GA_ID, DLG_H, GA_TabCycle, TRUE,
                INTEGER_Number, *h, INTEGER_Minimum, 16, INTEGER_Maximum, 256,
            EndObject,
            Label("Height"),
        EndGroup;
    dlg = DIALOG(title),
        WINDOW_Layout, VGroupObject,
            LAYOUT_AddImage, LabelObject, LABEL_Text, text, LabelEnd,
            LAYOUT_AddChild, str = (struct Gadget *)StringObject,
                GA_ID, DLG_STRING, GA_RelVerify, TRUE, GA_TabCycle, TRUE,
                STRINGA_EditHook, &eschook,
                STRINGA_TextVal, name, STRINGA_MaxChars, NAMELEN - 1,
            EndObject,
            CHILD_MinWidth, 260,
            sizes != NULL ? LAYOUT_AddChild : TAG_IGNORE, sizes,
            LAYOUT_AddChild, Buttons("_OK"),
            CHILD_WeightedHeight, 0,
        EndGroup,
    EndObject;
    if (dlg == NULL)
        return FALSE;
    ok = RunDialog(dlg, str);
    if (ok)
    {
        IIntuition->GetAttr(STRINGA_TextVal, (Object *)str, (uint32 *)&s);
        snprintf(name, size, "%s", s != NULL ? (const char *)s : "");
        if (wg != NULL && hg != NULL)
        {
            IIntuition->GetAttr(INTEGER_Number, (Object *)wg, &v);
            *w = (int32)v;
            IIntuition->GetAttr(INTEGER_Number, (Object *)hg, &v);
            *h = (int32)v;
        }
    }
    IIntuition->DisposeObject(dlg);
    return ok;
}

/* Export over an existing icon: Replace or Cancel, and Don't ask again
   (kept in the project file). */
BOOL CGUI :: AskReplace(const char *name)
{
    struct Gadget *check = NULL;
    Object *dlg;
    char text[NAMELEN + 32];
    uint32 v = 0;
    BOOL ok;

    snprintf(text, sizeof(text), "%s exists. Replace it?", name);
    dlg = DIALOG("Export icon"),
        WINDOW_Layout, VGroupObject,
            LAYOUT_AddImage, LabelObject, LABEL_Text, text, LabelEnd,
            LAYOUT_AddChild, check = (struct Gadget *)CheckBoxObject,
                GA_ID, DLG_CHECK, GA_Text, "_Don't ask again", GA_Selected, FALSE,
            EndObject,
            LAYOUT_AddChild, Buttons("_Replace"),
            CHILD_WeightedHeight, 0,
        EndGroup,
    EndObject;
    if (dlg == NULL)
        return FALSE;
    ok = RunDialog(dlg, NULL);
    IIntuition->GetAttr(GA_Selected, (Object *)check, &v);
    IIntuition->DisposeObject(dlg);
    if (ok && v != 0)
    {
        m_projflags |= PROJF_NOEXPORTASK;
        SaveSession();
    }
    return ok;
}

/* The project's drawers, as a tree for PickDrawer; each node's user data
   is its rel (malloc'd). */
static void AddDrawers(struct List *list, const char *path, const char *rel, int gen, int depth)
{
    APTR ctx;
    struct ExamineData *ed;
    char (*names)[NAMELEN] = NULL, child[1024], crel[EXP_RELLEN];
    int n = 0, max = 0, i;
    struct Node *node;
    char *r;

    if (depth > 16 || (ctx = IDOS->ObtainDirContextTags(EX_StringNameInput, path,
            EX_DataFields, EXF_NAME | EXF_TYPE, TAG_DONE)) == NULL)
        return;
    while ((ed = IDOS->ExamineDir(ctx)) != NULL)
    {
        if (!EXD_IS_DIRECTORY(ed) || EXD_IS_LINK(ed) || strlen(ed->Name) >= NAMELEN ||
            (gen == 2 && strcasecmp(ed->Name, "build") == 0))
            continue;
        if (n == max)
        {
            char (*more)[NAMELEN] = (char (*)[NAMELEN])realloc(names, (max + 16) * NAMELEN);

            if (more == NULL)
                break;
            names = more;
            max += 16;
        }
        strcpy(names[n++], ed->Name);
    }
    IDOS->ReleaseDirContext(ctx);
    if (n > 1)
        qsort(names, n, NAMELEN, (int (*)(const void *, const void *))strcasecmp);
    for (i = 0; i < n; i++)
    {
        RelJoin(rel, names[i], crel, sizeof(crel));
        snprintf(child, sizeof(child), "%s", path);
        if (!IDOS->AddPart(child, names[i], sizeof(child)) || (r = strdup(crel)) == NULL)
            continue;
        if ((node = IListBrowser->AllocListBrowserNode(1,
                LBNA_Generation, gen,
                LBNA_Flags, LBFLG_HASCHILDREN | LBFLG_SHOWCHILDREN,
                LBNA_UserData, r,
                LBNA_Column, 0, LBNCA_CopyText, TRUE, LBNCA_Text, names[i],
                TAG_DONE)) == NULL)
        {
            free(r);
            continue;
        }
        IExec->AddTail(list, node);
        AddDrawers(list, child, crel, gen + 1, depth + 1);
    }
    free(names);
}

/* Picks one of the project's drawers (not a file requester: nothing can
   leave the project). start: the drawer selected first. */
BOOL CGUI :: PickDrawer(const char *title, const char *start, char *out, size_t size)
{
    struct List list;
    struct Node *node, *sel = NULL;
    struct Gadget *lb = NULL;
    Object *dlg;
    char pname[NAMELEN], *r;
    const char *f = IDOS->FilePart(m_projfile);
    BOOL ok = FALSE;

    IExec->NewList(&list);
    snprintf(pname, sizeof(pname), "%.*s", (int)(strlen(f) - (HasSuffix(f, PROJECT_SUFFIX) ? strlen(PROJECT_SUFFIX) : 0)), f);
    if ((r = strdup("")) != NULL &&
        (node = IListBrowser->AllocListBrowserNode(1,
            LBNA_Generation, 1,
            LBNA_Flags, LBFLG_HASCHILDREN | LBFLG_SHOWCHILDREN,
            LBNA_UserData, r,
            LBNA_Column, 0, LBNCA_CopyText, TRUE, LBNCA_Text, pname,
            TAG_DONE)) != NULL)
        IExec->AddTail(&list, node);
    else
        free(r);
    AddDrawers(&list, m_projroot, "", 2, 0);
    for (node = list.lh_Head; node->ln_Succ != NULL; node = node->ln_Succ)
    {
        r = NULL;
        IListBrowser->GetListBrowserNodeAttrs(node, LBNA_UserData, &r, TAG_DONE);
        if (r != NULL && strcasecmp(r, start) == 0)
        {
            sel = node;
            break;
        }
    }
    dlg = DIALOG(title),
        WINDOW_Layout, VGroupObject,
            LAYOUT_AddChild, lb = (struct Gadget *)ListBrowserObject,
                GA_ID, DLG_LIST,
                GA_RelVerify, TRUE,
                LISTBROWSER_Labels, &list,
                LISTBROWSER_Hierarchical, TRUE,
                LISTBROWSER_ShowSelected, TRUE,
                LISTBROWSER_SelectedNode, sel != NULL ? sel : list.lh_Head,
                LISTBROWSER_AutoVirtualWidth, TRUE,
            EndObject,
            CHILD_MinWidth, 260,
            CHILD_MinHeight, 200,
            LAYOUT_AddChild, Buttons("_OK"),
            CHILD_WeightedHeight, 0,
        EndGroup,
    EndObject;
    if (dlg != NULL)
    {
        if (sel != NULL)
            IIntuition->SetAttrs((Object *)lb, LISTBROWSER_MakeNodeVisible, sel, TAG_DONE);
        if (RunDialog(dlg, NULL, lb))
        {
            node = NULL;
            IIntuition->GetAttr(LISTBROWSER_SelectedNode, (Object *)lb, (uint32 *)&node);
            r = NULL;
            if (node != NULL)
                IListBrowser->GetListBrowserNodeAttrs(node, LBNA_UserData, &r, TAG_DONE);
            if (r != NULL)
            {
                snprintf(out, size, "%s", r);
                ok = TRUE;
            }
        }
        IIntuition->DisposeObject(dlg);
    }
    for (node = list.lh_Head; node->ln_Succ != NULL; node = node->ln_Succ)
    {
        r = NULL;
        IListBrowser->GetListBrowserNodeAttrs(node, LBNA_UserData, &r, TAG_DONE);
        free(r);
    }
    IListBrowser->FreeListBrowserList(&list);
    return ok;
}

/* ---- What the context menu does --------------------------------------- */

/* A name typed for an icon: foo.info and foo.iced are foo. */
static void IconName(char *name)
{
    size_t n = strlen(name);

    if (HasSuffix(name, ".info"))
        name[n - 5] = '\0';
    else if (HasSuffix(name, LAYERS_SUFFIX))
        name[n - strlen(LAYERS_SUFFIX)] = '\0';
}

/* Whether an icon of that name is there: rel.info or rel.iced. */
BOOL CGUI :: IconExists(const char *rel)
{
    char path[1024];

    /* Also a drawer or picture of that name: its .info would become
       theirs. */
    return (ProjPath(rel, "", path, sizeof(path)) && Exists(path)) ||
        (ProjPath(rel, ".info", path, sizeof(path)) && Exists(path)) ||
        (ProjPath(rel, LAYERS_SUFFIX, path, sizeof(path)) && Exists(path));
}

/* New icon...: its name and size; the .iced file is made at once, and
   the icon opens in a tab. The Icon Type menu gives its type. */
void CGUI :: ExpNewIcon(const char *dirrel)
{
    CProject *p = new CProject;
    char name[NAMELEN] = "", rel[EXP_RELLEN], path[1024];
    int32 w, h;

    if (p->LoadDefaultIcon(m_type) != SUCCESS)
    {
        delete p;
        return;
    }
    w = p->GetWidth();
    h = p->GetHeight();
    for (;;)
    {
        if (!AskName("New icon", "Name of the new icon:", name, sizeof(name), &w, &h))
        {
            p->FreeIcon();
            delete p;
            return;
        }
        IconName(name);
        RelJoin(dirrel, name, rel, sizeof(rel));
        if (!GoodName(name))
            Ask(MainWindow(), "Type a name, without : or /.", "OK", NULL);
        else if (IconExists(rel))
            Ask(MainWindow(), "There is something called\n%s\nhere already.", "OK", name);
        else
            break;
    }
    p->SetWidth(w < 16 ? 16 : w > 256 ? 256 : w);
    p->SetHeight(h < 16 ? 16 : h > 256 ? 256 : h);
    ProjPath(rel, "", path, sizeof(path));
    p->SetName(path);
    if (!AddDoc(p))
    {
        p->FreeIcon();
        delete p;
        return;
    }
    if (ProjPath(rel, LAYERS_SUFFIX, path, sizeof(path)))
        SaveLayers(FALSE, path);
    BuildExplorer(rel, EXP_ICON);
}

/* New drawer...: no icon is made for it. */
void CGUI :: ExpNewDrawer(const char *dirrel)
{
    char name[NAMELEN] = "", rel[EXP_RELLEN], path[1024];
    BPTR lock;

    for (;;)
    {
        if (!AskName("New drawer", "Name of the new drawer:", name, sizeof(name), NULL, NULL))
            return;
        RelJoin(dirrel, name, rel, sizeof(rel));
        if (!GoodName(name) || !ProjPath(rel, "", path, sizeof(path)))
            Ask(MainWindow(), "Type a name, without : or /.", "OK", NULL);
        else if (IconExists(rel))
            Ask(MainWindow(), "There is something called\n%s\nhere already.", "OK", name);
        else
            break;
    }
    if ((lock = IDOS->CreateDir(path)) == 0)
    {
        Ask(MainWindow(), "Could not make the drawer\n%s", "OK", path);
        return;
    }
    IDOS->UnLock(lock);
    BuildExplorer(rel, EXP_DRAWER);
}

/* What belongs to an entry: a drawer or picture itself, then its icon
   (.info) and its layers (.iced). An icon has only the last two. */
static const char *const entryparts[] = {"", ".info", LAYERS_SUFFIX};

/* Renames or moves an entry with everything that belongs to it; open tabs
   follow. FALSE (said already) when it cannot. */
BOOL CGUI :: MoveEntry(struct ExpEntry *e, const char *dirrel, const char *name)
{
    char newrel[EXP_RELLEN], from[3][1024], to[3][1024], tabrel[MAXDOCS][EXP_RELLEN], path[1024];
    BOOL has[3], tab[MAXDOCS], same;
    size_t rl = strlen(e->rel);
    int i, k, first = e->kind == EXP_ICON ? 1 : 0;
    CProject *p;

    RelJoin(dirrel, name, newrel, sizeof(newrel));
    if (strcmp(newrel, e->rel) == 0)
        return TRUE;
    same = strcasecmp(newrel, e->rel) == 0;     /* only the case changes */
    if (e->kind == EXP_DRAWER && (strcasecmp(dirrel, e->rel) == 0 ||
        (strncasecmp(dirrel, e->rel, rl) == 0 && dirrel[rl] == '/')))
    {
        Ask(MainWindow(), "A drawer cannot go into itself\nor into one of its own drawers.", "OK", NULL);
        return FALSE;
    }
    for (i = first; i < 3; i++)
    {
        if (!ProjPath(e->rel, entryparts[i], from[i], sizeof(from[i])) ||
            !ProjPath(newrel, entryparts[i], to[i], sizeof(to[i])))
            return FALSE;
        has[i] = Exists(from[i]);
        if (!same && Exists(to[i]))
        {
            Ask(MainWindow(), "%s\nexists already.", "OK", to[i]);
            return FALSE;
        }
    }
    /* An icon may not take the name of a drawer or picture. */
    if (first == 1 && !same && ProjPath(newrel, "", path, sizeof(path)) && Exists(path))
    {
        Ask(MainWindow(), "%s\nexists already.", "OK", path);
        return FALSE;
    }
    /* The tabs, before the files move (InProject looks at the disk). */
    for (i = 0; i < m_numdocs; i++)
        tab[i] = InProject(i == m_curdoc ? m_proj : m_docs[i].proj, tabrel[i], sizeof(tabrel[i]));
    for (i = first; i < 3; i++)
        if (has[i] && !IDOS->Rename(from[i], to[i]))
        {
            for (k = first; k < i; k++)
                if (has[k])
                    IDOS->Rename(to[k], from[k]);
            Ask(MainWindow(), "Could not rename\n%s", "OK", from[i]);
            return FALSE;
        }
    for (i = 0; i < m_numdocs; i++)
    {
        if (!tab[i])
            continue;
        p = i == m_curdoc ? m_proj : m_docs[i].proj;
        if (strcasecmp(tabrel[i], e->rel) == 0)
            snprintf(tabrel[i], sizeof(tabrel[i]), "%s", newrel);
        else if (e->kind == EXP_DRAWER && strncasecmp(tabrel[i], e->rel, rl) == 0 && tabrel[i][rl] == '/')
        {
            char rest[EXP_RELLEN];

            snprintf(rest, sizeof(rest), "%s", tabrel[i] + rl);
            snprintf(tabrel[i], sizeof(tabrel[i]), "%s%s", newrel, rest);
        }
        else
            continue;
        if (ProjPath(tabrel[i], "", path, sizeof(path)))
            p->SetName(path);
        if (p->GetProjName()[0] != '\0' && ProjPath(tabrel[i], LAYERS_SUFFIX, path, sizeof(path)))
            p->SetProjName(path);
    }
    UpdateTabs();
    SetTitle();
    BuildExplorer(newrel, e->kind);
    return TRUE;
}

void CGUI :: ExpRename(struct ExpEntry *e)
{
    char name[NAMELEN], dir[EXP_RELLEN], text[NAMELEN + 24];

    snprintf(name, sizeof(name), "%s", RelName(e->rel));
    snprintf(text, sizeof(text), "New name for %s:", RelName(e->rel));
    RelParent(e->rel, dir, sizeof(dir));
    for (;;)
    {
        if (!AskName("Rename", text, name, sizeof(name), NULL, NULL))
            return;
        if (e->kind == EXP_ICON)
            IconName(name);
        if (GoodName(name))
            break;
        Ask(MainWindow(), "Type a name, without : or /.", "OK", NULL);
    }
    MoveEntry(e, dir, name);
}

void CGUI :: ExpMove(struct ExpEntry *e)
{
    char dir[EXP_RELLEN], to[EXP_RELLEN], title[NAMELEN + 16];

    RelParent(e->rel, dir, sizeof(dir));
    snprintf(title, sizeof(title), "Move %s to", RelName(e->rel));
    if (!PickDrawer(title, dir, to, sizeof(to)) || strcasecmp(to, dir) == 0)
        return;
    MoveEntry(e, to, RelName(e->rel));
}

/* The files in a drawer and the drawers in it. */
static int32 CountFiles(const char *path, int depth)
{
    APTR ctx;
    struct ExamineData *ed;
    char child[1024];
    int32 n = 0;

    if (depth > 32 || (ctx = IDOS->ObtainDirContextTags(EX_StringNameInput, path,
            EX_DataFields, EXF_NAME | EXF_TYPE, TAG_DONE)) == NULL)
        return 0;
    while ((ed = IDOS->ExamineDir(ctx)) != NULL)
    {
        if (EXD_IS_DIRECTORY(ed) && !EXD_IS_LINK(ed))
        {
            snprintf(child, sizeof(child), "%s", path);
            if (IDOS->AddPart(child, ed->Name, sizeof(child)))
                n += CountFiles(child, depth + 1);
        }
        else
            n++;
    }
    IDOS->ReleaseDirContext(ctx);
    return n;
}

/* Deletes a drawer with everything in it. */
static BOOL DeleteTree(const char *path, int depth)
{
    APTR ctx;
    struct ExamineData *ed;
    char (*names)[NAMELEN] = NULL, child[1024];
    uint8 *dirs = NULL;
    int n = 0, max = 0, i;
    BOOL ok = TRUE;

    if (depth > 32)
        return FALSE;
    if ((ctx = IDOS->ObtainDirContextTags(EX_StringNameInput, path,
            EX_DataFields, EXF_NAME | EXF_TYPE, TAG_DONE)) != NULL)
    {
        while ((ed = IDOS->ExamineDir(ctx)) != NULL)
        {
            if (n == max)
            {
                char (*more)[NAMELEN] = (char (*)[NAMELEN])realloc(names, (max + 32) * NAMELEN);
                uint8 *mored = (uint8 *)realloc(dirs, max + 32);

                if (more != NULL)
                    names = more;
                if (mored != NULL)
                    dirs = mored;
                if (more == NULL || mored == NULL)
                {
                    ok = FALSE;
                    break;
                }
                max += 32;
            }
            if (strlen(ed->Name) >= NAMELEN)
            {
                ok = FALSE;
                continue;
            }
            strcpy(names[n], ed->Name);
            dirs[n++] = EXD_IS_DIRECTORY(ed) && !EXD_IS_LINK(ed);
        }
        IDOS->ReleaseDirContext(ctx);
    }
    for (i = 0; i < n; i++)
    {
        snprintf(child, sizeof(child), "%s", path);
        if (!IDOS->AddPart(child, names[i], sizeof(child)))
            ok = FALSE;
        else if (dirs[i] ? !DeleteTree(child, depth + 1) : !IDOS->Delete(child))
            ok = FALSE;
    }
    free(names);
    free(dirs);
    return ok && IDOS->Delete(path);
}

/* Delete...: always asks; open tabs of what goes are closed. */
void CGUI :: ExpDelete(struct ExpEntry *e)
{
    char text[NAMELEN + 200], parts[3][1024], tabrel[EXP_RELLEN], dir[EXP_RELLEN];
    size_t rl = strlen(e->rel), l;
    int i, first = e->kind == EXP_ICON ? 1 : 0, changed = 0;
    BOOL affected[MAXDOCS], ok = TRUE;

    for (i = first; i < 3; i++)
        if (!ProjPath(e->rel, entryparts[i], parts[i], sizeof(parts[i])))
            return;
    for (i = 0; i < m_numdocs; i++)
    {
        affected[i] = InProject(i == m_curdoc ? m_proj : m_docs[i].proj, tabrel, sizeof(tabrel)) &&
            (strcasecmp(tabrel, e->rel) == 0 ||
             (e->kind == EXP_DRAWER && strncasecmp(tabrel, e->rel, rl) == 0 && tabrel[rl] == '/'));
        if (affected[i] && (i == m_curdoc ? m_changed : m_docs[i].changed))
            changed++;
    }
    if (e->kind == EXP_DRAWER)
        snprintf(text, sizeof(text), "Delete the drawer \"%s\"\nwith the %ld file(s) in it?",
            RelName(e->rel), (long)CountFiles(parts[0], 0));
    else if (e->kind == EXP_PICTURE)
        snprintf(text, sizeof(text), "Delete the picture \"%s\"%s?", RelName(e->rel),
            Exists(parts[1]) || Exists(parts[2]) ? " and its icon" : "");
    else
        snprintf(text, sizeof(text), "Delete the icon \"%s\"?", RelName(e->rel));
    if (changed > 0)
    {
        l = strlen(text);
        if (e->kind == EXP_DRAWER)
            snprintf(text + l, sizeof(text) - l, "\n%ld of its open icons have changes that are not saved.", (long)changed);
        else
            snprintf(text + l, sizeof(text) - l, "\nIts open tab has changes that are not saved.");
    }
    if (Ask(MainWindow(), "%s", "Delete|Cancel", text) == 0)
        return;
    for (i = m_numdocs - 1; i >= 0; i--)
        if (affected[i])
        {
            SwitchDoc(i);
            CloseDoc(FALSE);
        }
    for (i = first; i < 3; i++)
    {
        if (!Exists(parts[i]))
            continue;
        if (i == 0 && e->kind == EXP_DRAWER ? !DeleteTree(parts[i], 0) : !IDOS->Delete(parts[i]))
            ok = FALSE;
    }
    if (!ok)
        Ask(MainWindow(), "Not everything of\n%s\ncould be deleted.", "OK", (APTR)e->rel);
    UpdateTabs();
    RelParent(e->rel, dir, sizeof(dir));
    BuildExplorer(dir, EXP_DRAWER);
}

/* The current tab's pictures as they are shown, for saving. */
void CGUI :: SyncCurrent()
{
    CancelStroke();
    EndPolygon();
    if (m_alphamode == 0)
        CopyARGBToAlpha();
    else
        CopyAlphaToARGB();
}

/* Export: writes rel.info from the visible layers: those of its open tab,
   else of its .iced file. Asks before it replaces an icon, unless the
   project says not to. */
BOOL CGUI :: ExportEntry(const char *rel)
{
    char base[1024], info[1024], iced[1024];
    CProject *p;
    BOOL ok;
    int i;

    if (!ProjPath(rel, "", base, sizeof(base)) || !ProjPath(rel, ".info", info, sizeof(info)) ||
        !ProjPath(rel, LAYERS_SUFFIX, iced, sizeof(iced)))
        return FALSE;
    if (Exists(info) && (m_projflags & PROJF_NOEXPORTASK) == 0 && !AskReplace(IDOS->FilePart(info)))
        return FALSE;
    if ((i = FindTab(rel)) >= 0)
    {
        if (i == m_curdoc)
        {
            SyncCurrent();
            p = m_proj;
        }
        else
            p = m_docs[i].proj;
        ok = p->SaveIcon(base) != 0;
    }
    else
    {
        p = new CProject;
        if (p->LoadProject(iced) != SUCCESS)
        {
            delete p;
            Ask(MainWindow(), "Could not open\n%s", "OK", iced);
            return FALSE;
        }
        ok = p->SaveIcon(base) != 0;
        FreeLayersUndo(p);
        p->FreeIcon();
        delete p;
    }
    if (!ok)
        Ask(MainWindow(), "Could not export the icon\n%s", "OK", info);
    return ok;
}

/* Icon/Export icon: the current tab, a project icon with an .iced file. */
void CGUI :: ExportCurrent()
{
    char rel[EXP_RELLEN];

    if (m_proj == NULL || m_proj->GetProjName()[0] == '\0' || !InProject(m_proj, rel, sizeof(rel)))
        return;
    if (ExportEntry(rel))
        BuildExplorer(rel, EXP_ICON);
}

/* Project/Add to project: the current tab's icon, from outside the
   project, copied into a drawer of it; the tab then is the copy. */
void CGUI :: AddToProject()
{
    char start[EXP_RELLEN] = "", dir[EXP_RELLEN], name[NAMELEN], rel[EXP_RELLEN], path[1024], oldpn[1024];
    struct ExpEntry *e;
    BOOL frominfo, ok, wrote;

    if (m_projfile[0] == '\0' || m_proj == NULL || InProject(m_proj, NULL, 0))
        return;
    if ((e = SelectedEntry()) != NULL)
    {
        if (e->kind == EXP_DRAWER)
            snprintf(start, sizeof(start), "%s", e->rel);
        else
            RelParent(e->rel, start, sizeof(start));
    }
    if (!PickDrawer("Add to project: choose the drawer", start, dir, sizeof(dir)))
        return;
    frominfo = m_proj->GetProjName()[0] == '\0' && strcmp(m_proj->GetName(), defname) != 0;
    snprintf(oldpn, sizeof(oldpn), "%s", m_proj->GetProjName());
    snprintf(name, sizeof(name), "%s", strcmp(m_proj->GetName(), defname) == 0 ? "" : IDOS->FilePart(m_proj->GetName()));
    for (;;)
    {
        RelJoin(dir, name, rel, sizeof(rel));
        if (GoodName(name) && !IconExists(rel))
            break;
        if (!AskName("Add to project", GoodName(name) ? "There is something of that name there already.\nName of the icon in the project:" :
                "Name of the icon in the project:", name, sizeof(name), NULL, NULL))
            return;
        IconName(name);
    }
    SyncCurrent();
    ok = wrote = ProjPath(rel, LAYERS_SUFFIX, path, sizeof(path)) && m_proj->SaveProject(path) == SUCCESS;
    /* From a .info: the icon goes along, so the source stays as it was. */
    if (ok && frominfo)
    {
        ok = ProjPath(rel, "", path, sizeof(path)) && m_proj->SaveIcon(path) != 0;
        strncat(path, ".info", sizeof(path) - strlen(path) - 1);   /* for the message */
    }
    if (!ok)
    {
        Ask(MainWindow(), "Could not write the icon into the project:\n%s", "OK", path);
        /* The tab stays as it was, and no half copy is left (neither
           file was there before). */
        if (wrote)
        {
            if (ProjPath(rel, LAYERS_SUFFIX, path, sizeof(path)))
                IDOS->Delete(path);
            if (frominfo && ProjPath(rel, ".info", path, sizeof(path)))
                IDOS->Delete(path);
            m_proj->SetProjName(oldpn);
        }
        return;
    }
    if (ProjPath(rel, "", path, sizeof(path)))
        m_proj->SetName(path);
    m_changed = FALSE;
    m_tabchanged = TRUE;
    ShowDoc();
    BuildExplorer(rel, EXP_ICON);
}

/* Project/Project settings: for now only the Export question. */
void CGUI :: ProjectSettings()
{
    int r;

    if (m_projfile[0] == '\0')
        return;
    r = Ask(MainWindow(), (m_projflags & PROJF_NOEXPORTASK) != 0 ?
        "Export replaces an existing icon (.info) without asking." :
        "Export asks before it replaces an existing icon (.info).",
        "Ask first|Don't ask|Cancel", NULL);
    if (r == 1)
        m_projflags &= ~PROJF_NOEXPORTASK;
    else if (r == 2)
        m_projflags |= PROJF_NOEXPORTASK;
    if (r != 0)
        SaveSession();
}

/* After a save: a file written into the project shows in the tree. */
void CGUI :: ExplorerSaved(BOOL iced, BOOL chosen)
{
    char rel[EXP_RELLEN];
    struct Node *node;
    struct ExpEntry *e;

    if (m_projfile[0] == '\0' || m_proj == NULL)
        return;
    /* Saved with layers under a name the user chose: the file may be a
       new entry anywhere in the project, whatever the icon's name. */
    if (chosen)
    {
        if (InProject(m_proj, rel, sizeof(rel)))
            BuildExplorer(rel, EXP_ICON);
        else
            BuildExplorer(NULL, -1);
        return;
    }
    if (!InProject(m_proj, rel, sizeof(rel)))
        return;
    /* Nothing to show when the entry had the file just written. */
    for (node = m_explabels.lh_Head; node->ln_Succ != NULL; node = node->ln_Succ)
        if ((e = Entry(node)) != NULL && e->kind == EXP_ICON && strcasecmp(e->rel, rel) == 0)
        {
            if (iced ? e->hasiced : e->hasinfo)
                return;
            break;
        }
    BuildExplorer(rel, EXP_ICON);
}

/* ---- The window with and without the explorer ------------------------- */

void CGUI :: StoreExplorerWidth()
{
    /* Not while the width of a project just opened waits for the
       window. */
    if (m_expfresh)
        return;
    /* The share of the room the two get, as the weights give it. */
    if (m_expgad != NULL && m_expwork != NULL && m_hasexplorer)
    {
        int32 all = m_expgad->Width + m_expwork->Width;

        if (all > 0)
            m_expshare = (m_expgad->Width * 1000 + all / 2) / all;
        if (m_expshare < 50)
            m_expshare = 50;
        if (m_expshare > 600)
            m_expshare = 600;
    }
}

/* The window built again, on the same screen. */
BOOL CGUI :: ReopenWindow()
{
    CancelStroke();
    EndPolygon();
    m_bpvalid = FALSE;
    StoreExplorerWidth();
    m_cfg->StoreWindow(this);
    if (m_win != NULL)
        IIntuition->DisposeObject(m_win);
    m_win = NULL;
    m_sigmask = 0;
    m_stateradio = NULL;
    m_previewgad[0] = m_previewgad[1] = NULL;
    m_tabsgad = NULL;
    m_expgad = NULL;
    m_expwork = NULL;
    FreeImages();
    return OpenMainWindow();
}

/* The explorer is there while a project is open: opening or closing one
   builds the window again (after the input, as it closes the window). */
BOOL CGUI :: SyncExplorer()
{
    if (m_win == NULL || ((m_projfile[0] != '\0') == m_hasexplorer && !m_expfresh))
        return TRUE;
    return ReopenWindow();
}

static ULONG ctxfunc(struct Hook *hook, struct Window *win, struct ContextMenuMsg *msg)
{
    if (msg->State == CM_QUERY)
        ((CGUI *)hook->h_Data)->ContextQuery(win, msg);
    return 0;
}

struct Hook ctxhook = {{NULL, NULL}, (HOOKFUNC)ctxfunc, NULL, NULL};
