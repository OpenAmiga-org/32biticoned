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
#include "projectexplorer.h"
#include <proto/keymap.h>
#include <proto/iffparse.h>
#include <proto/wb.h>
#include <libraries/iffparse.h>
#include <workbench/workbench.h>

extern char defname[];

/* Context menu items. */
enum {CTX_NONE, CTX_OPEN, CTX_EXPORT, CTX_NEWICON, CTX_NEWDRAWER, CTX_RENAME, CTX_MOVE, CTX_DELETE, CTX_TRANSPARENCY, CTX_NEWFROMPIC, CTX_BUILD, CTX_NEWSHARED, CTX_ADDINFO, CTX_COLLAPSEALL, CTX_EXPANDALL, CTX_SHOWWB, CTX_COPYPATH,
    CTX_CUT, CTX_COPY, CTX_PASTE, CTX_BATCH, CTX_BEXPORT, CTX_BLAYERED, CTX_BSHARED, CTX_BDATA,
    CTX_BSIZE, CTX_BTRIM, CTX_BCENTRE, CTX_BEFFECTS, CTX_BTRANSFORM, CTX_BPICTURES, CTX_NEWFROM2};

#define NAMELEN 108     /* a file name, as AmigaOS allows */

static struct ExpEntry *Entry(struct TreeNode *node)
{
    return node != NULL ? (struct ExpEntry *)node->tn_UserData : NULL;
}

/* The tree gadget class (projectexplorer.c, ProjectExplorerGadget), made with the context menus. */
static Class *treeclass;

/* dir/name, or name in the root; FALSE when it does not fit (cut). */
static BOOL RelJoin(const char *dir, const char *name, char *out, size_t size)
{
    return (size_t)snprintf(out, size, "%s%s%s", dir, dir[0] != '\0' ? "/" : "", name) < size;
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
BOOL GoodName(const char *name)
{
    return name[0] != '\0' && strpbrk(name, ":/") == NULL;
}

/* The project's drawer + rel + suffix. */
/* The shared drawer itself (rel SHARED_DIR, shown as SHARED_LABEL), an
   entry in it or in one of its drawers, and either. */
static BOOL IsSharedDrawer(const char *rel)
{
    return strcasecmp(rel, SHARED_DIR) == 0;
}

static BOOL InShared(const char *rel)
{
    size_t n = strlen(SHARED_DIR);

    return strncasecmp(rel, SHARED_DIR, n) == 0 && rel[n] == '/' && rel[n + 1] != '\0';
}

static BOOL InSharedTree(const char *rel)
{
    return IsSharedDrawer(rel) || InShared(rel);
}

/* An entry in the shared drawer: its path there, the name an icon's
   layer has for it (Badges/Round). */
static const char *SharedName(const char *rel)
{
    return rel + strlen(SHARED_DIR) + 1;
}

/* The longest path under the drawer path, from it (0: none). */
static size_t DeepestPath(const char *path, int depth)
{
    APTR ctx;
    struct ExamineData *ed;
    char child[1024];
    size_t most = 0, l;

    if (depth > 32 || (ctx = IDOS->ObtainDirContextTags(EX_StringNameInput, path,
            EX_DataFields, EXF_NAME | EXF_TYPE, TAG_DONE)) == NULL)
        return 0;
    while ((ed = IDOS->ExamineDir(ctx)) != NULL)
    {
        l = 1 + strlen(ed->Name);
        if (EXD_IS_DIRECTORY(ed) && !EXD_IS_LINK(ed))
        {
            snprintf(child, sizeof(child), "%s", path);
            if (IDOS->AddPart(child, ed->Name, sizeof(child)))
                l += DeepestPath(child, depth + 1);
        }
        if (l > most)
            most = l;
    }
    IDOS->ReleaseDirContext(ctx);
    return most;
}

/* A drawer in the shared drawer as SharedUsers takes it: "Badges/". */
static void SharedPrefix(const char *rel, char *out, size_t size)
{
    snprintf(out, size, "%s/", SharedName(rel));
}

/* An entry that is to be rel in the shared drawer: its name (a drawer:
   the names of the layers in it, path: where it is now) fits in an
   icon. FALSE: too long (said in win, unless NULL). */
static BOOL SharedFits(const char *rel, const char *path, struct Window *win)
{
    /* A drawer's deepest path has its file's .iced already. */
    size_t l = strlen(SharedName(rel)) + (path != NULL ? DeepestPath(path, 0) : strlen(LAYERS_SUFFIX));

    if (l < SHAREDNAMELEN)
        return TRUE;
    if (win != NULL)
        Ask(win, "The path of a shared layer in the shared drawer\n"
            "must be shorter than %ld characters.", "OK", (APTR)(long)(SHAREDNAMELEN - strlen(LAYERS_SUFFIX)));
    return FALSE;
}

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

/* The tab of a project icon (image: of a picture), or -1. logo.png's
   picture and its icon have the same rel. */
int CGUI :: FindTab(const char *rel, BOOL image)
{
    char r[EXP_RELLEN];
    CProject *p;
    int i;

    for (i = 0; i < m_numdocs; i++)
    {
        p = i == m_curdoc ? m_proj : m_docs[i].proj;
        if (p->IsImage() == image && InProject(p, r, sizeof(r)) && strcasecmp(r, rel) == 0)
            return i;
    }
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
BOOL IsPicture(const char *path)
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
   pictures. Returns the number of items in *out (malloc'd). With first
   set it stops at the first item: whether the drawer shows anything. */
static int ScanDir(const char *path, BOOL root, struct ScanItem **out, BOOL first = FALSE)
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
    while ((!first || n == 0) && (ed = IDOS->ExamineDir(ctx)) != NULL)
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
            /* A name too long to keep whole is left out, as other
               entries are (it would name another drawer). */
            if (strlen(ed->Name) >= sizeof(it->name))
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
    /* The shared drawer comes first. */
    for (i = 1; root && i < n; i++)
        if (items[i].kind == EXP_DRAWER && IsSharedDrawer(items[i].name))
        {
            struct ScanItem t = items[i];

            memmove(&items[1], &items[0], i * sizeof(*items));
            items[0] = t;
            break;
        }
    *out = items;
    return n;
}

/* Whether rel is one of the drawers kept open. */
static BOOL ListedOpen(char (*open)[EXP_RELLEN], int n, const char *rel)
{
    int i;

    for (i = 0; i < n; i++)
        if (strcasecmp(open[i], rel) == 0)
            return TRUE;
    return FALSE;
}

void CGUI :: AddOpenDrawer(const char *rel)
{
    if (ListedOpen(m_expopen, m_expnopen, rel))
        return;
    if (m_expnopen == m_expmaxopen)
    {
        char (*more)[EXP_RELLEN] = (char (*)[EXP_RELLEN])realloc(m_expopen, (m_expmaxopen + 32) * EXP_RELLEN);

        if (more == NULL)
            return;
        m_expopen = more;
        m_expmaxopen += 32;
    }
    snprintf(m_expopen[m_expnopen++], EXP_RELLEN, "%s", rel);
}

/* An icon entry's state, shown by its label as an IDE marks its files:
   only foo.info (imported, without layers): italic; only foo.iced (not
   exported yet): green; foo.iced newer than foo.info (changed since the
   export): blue; both, the icon as new as the layers (exported): plain.
   The colours are those of the Settings window (green, blue and red
   by default; red: not a shared layer), lighter on a dark background. */
#define MARK(c) (g_uicol.rgb[DarkBackground(m_s) ? (c) + 1 : (c)])

/* TRUE when the screen's background is dark: the marks are lighter. */
BOOL DarkBackground(struct Screen *s)
{
    uint32 rgb[3];

    if (s == NULL)
        return FALSE;
    IGraphics->GetRGB32(s->ViewPort.ColorMap, UIPen(BACKGROUNDPEN), 1, rgb);
    return ((rgb[0] >> 24) * 3 + (rgb[1] >> 24) * 6 + (rgb[2] >> 24)) < 1280;
}

/* Cut (Amiga+X) and not pasted yet: e is in the explorer's clipboard. */
BOOL CGUI :: EntryCut(const struct ExpEntry *e)
{
    if (!m_expclipcut || !ExpClipValid())
        return FALSE;
    for (int i = 0; i < m_expclipn; i++)
        if (m_expclipkind[i] == e->kind && strcasecmp(m_expclip[i], e->rel) == 0)
            return TRUE;
    return FALSE;
}

/* How the entry's name looks: its colour (or TNCOLOR_NONE), style and
   DrawInfo pen (-1 for none). A cut entry is in the disabled text pen,
   keeping its style, until it is pasted. */
void CGUI :: EntryMark(const struct ExpEntry *e, uint32 *color, uint32 *style, int32 *pen)
{
    *pen = -1;
    EntryState(e, color, style);
    if (EntryCut(e))
    {
        *color = TNCOLOR_NONE;
        *pen = DISABLEDTEXTPEN;
    }
}

void CGUI :: EntryState(const struct ExpEntry *e, uint32 *color, uint32 *style)
{
    char info[1024], iced[1024];
    struct ExamineData *ei, *ec;

    *color = TNCOLOR_NONE;
    *style = 0;
    /* The shared drawer stands out; its icons are shared layers, never
       exported: red when one is not (no .iced, or not one layer). */
    if (e->kind == EXP_DRAWER && IsSharedDrawer(e->rel))
    {
        *style = FSF_BOLD;
        return;
    }
    if (e->kind == EXP_ICON && InShared(e->rel))
    {
        BOOL shared;

        if (!e->hasiced || !ProjPath(e->rel, LAYERS_SUFFIX, iced, sizeof(iced)) ||
            CProject::IcedLayers(iced, &shared) != 1 || shared)
            *color = MARK(UIC_BAD);
        return;
    }
    if (e->kind != EXP_ICON)
        return;
    if (!e->hasiced)
    {
        *style = FSF_ITALIC;
        return;
    }
    if (!e->hasinfo)
    {
        *color = MARK(UIC_NEW);
        return;
    }
    if (!ProjPath(e->rel, ".info", info, sizeof(info)) || !ProjPath(e->rel, LAYERS_SUFFIX, iced, sizeof(iced)))
        return;
    ei = IDOS->ExamineObjectTags(EX_StringNameInput, info, TAG_DONE);
    ec = IDOS->ExamineObjectTags(EX_StringNameInput, iced, TAG_DONE);
    /* CompareDates > 0: the second is the later one. */
    if (ei != NULL && ec != NULL && IDOS->CompareDates(&ei->Date, &ec->Date) > 0)
        *color = MARK(UIC_CHANGED);
    if (ei != NULL)
        IDOS->FreeDosObject(DOS_EXAMINEDATA, ei);
    if (ec != NULL)
        IDOS->FreeDosObject(DOS_EXAMINEDATA, ec);
}

/* Puts the entries of the drawer rel under parent (NULL: the root). A
   drawer kept open is filled at once; the others when they are opened
   (TREEV_EXPAND), except empty ones, which are loaded at once. Returns
   how many. */
int CGUI :: ScanInto(struct TreeNode *parent, const char *rel, struct Window *win)
{
    struct ScanItem *items;
    struct ExpEntry *e;
    struct TreeNode *node;
    char path[1024], sub[1024], label[NAMELEN + 8];
    int n, i, j, added = 0;
    uint32 color, style;
    int32 pen;
    BOOL open, empty;

    if (m_expgad == NULL || !ProjPath(rel, "", path, sizeof(path)))
        return 0;
    n = ScanDir(path, rel[0] == '\0', &items);
    for (i = 0; i < n; i++)
    {
        if ((e = (struct ExpEntry *)malloc(sizeof(*e))) == NULL)
            break;
        /* A path too long to keep whole is left out (it would name
           something else). */
        if (!RelJoin(rel, items[i].name, e->rel, sizeof(e->rel)))
        {
            free(e);
            continue;
        }
        /* A project opening: what is being read (its thumbnail). */
        if (ProgressShown())
            Progress("Reading %s", e->rel);
        e->kind = items[i].kind;
        e->hasinfo = items[i].hasinfo;
        e->hasiced = items[i].hasiced;
        e->node = NULL;
        e->next = m_expentries;
        m_expentries = e;
        /* logo.png and its icon: the icon as logo.png.info. */
        snprintf(label, sizeof(label), "%s", e->kind == EXP_DRAWER && IsSharedDrawer(e->rel) ? SHARED_LABEL : items[i].name);
        if (e->kind == EXP_ICON)
            for (j = 0; j < n; j++)
                if (items[j].kind == EXP_PICTURE && strcasecmp(items[j].name, items[i].name) == 0)
                {
                    snprintf(label, sizeof(label), "%s.info", items[i].name);
                    break;
                }
        open = e->kind == EXP_DRAWER && ListedOpen(m_expopen, m_expnopen, e->rel);
        /* An empty drawer counts as loaded, so it shows no open mark. */
        empty = FALSE;
        if (e->kind == EXP_DRAWER && !open && ProjPath(e->rel, "", sub, sizeof(sub)))
        {
            struct ScanItem *one;

            empty = ScanDir(sub, FALSE, &one, TRUE) == 0;
            free(one);
        }
        EntryMark(e, &color, &style, &pen);
        if ((node = TreeInsert((Object *)m_expgad, win, parent, TREE_LAST,
                TRNA_Label, label,
                TRNA_UserData, e,
                TRNA_Drawer, e->kind == EXP_DRAWER,
                TRNA_Open, open,
                TRNA_Loaded, open || empty,
                TRNA_Image, EntryThumb(e),
                TRNA_Color, color,
                TRNA_Style, style,
                TRNA_Pen, pen, TAG_DONE)) == NULL)
            break;
        e->node = node;
        added++;
        if (open)
            ScanInto(node, e->rel, win);
    }
    free(items);
    return added;
}

/* The entries go with the tree's nodes (TreeClear first). */
void CGUI :: FreeExplorerList()
{
    struct ExpEntry *e;

    while ((e = m_expentries) != NULL)
    {
        m_expentries = e->next;
        free(e);
    }
    /* New entries may get the addresses of the old ones. */
    m_expgen++;
}

static void KeepOpen(CGUI *gui, struct TreeNode *node, char (*old)[EXP_RELLEN], int nold);

/* Whether e is the selected entry s of EXPL: its name, then \001 and
   its kind + 1 (none in files of older versions: any kind). */
static BOOL SelKind(const struct ExpEntry *e, const char *s)
{
    size_t l = strlen(s);
    int kind = -1;

    if (l >= 2 && s[l - 2] == '\001')
    {
        kind = (uint8)s[l - 1] - 1;
        l -= 2;
    }
    return strlen(e->rel) == l && strncasecmp(e->rel, s, l) == 0 && (kind < 0 || kind == e->kind);
}

/* What the tree shows (open drawers, selection, scroll), so that it can
   be built again the same: from the disk, or in a new window. */
void CGUI :: KeepExplorerState()
{
    struct TreeNode *root = NULL, *sel = NULL;
    struct ExpEntry *e;
    uint32 top = 0;

    /* A project just opened: its state is kept already (from its file),
       and the tree is still the last one's, empty. */
    if (m_expgad == NULL || m_expfresh)
        return;
    IIntuition->GetAttr(TREEA_Root, (Object *)m_expgad, (uint32 *)&root);
    IIntuition->GetAttr(TREEA_Selected, (Object *)m_expgad, (uint32 *)&sel);
    IIntuition->GetAttr(TREEA_Top, (Object *)m_expgad, &top);
    /* The list as it was: drawers open inside a drawer not read since
       (closed when the tree was built) stay listed. */
    char (*old)[EXP_RELLEN] = NULL;
    int nold = m_expnopen;

    if (nold > 0 && (old = (char (*)[EXP_RELLEN])malloc(nold * EXP_RELLEN)) != NULL)
        memcpy(old, m_expopen, nold * EXP_RELLEN);
    else
        nold = 0;
    m_expnopen = 0;
    if (root != NULL)
        KeepOpen(this, root->tn_First, old, nold);
    free(old);
    if ((e = Entry(sel)) != NULL)
    {
        snprintf(m_expsel, sizeof(m_expsel), "%s", e->rel);
        m_expselkind = e->kind;
    }
    else
        m_expsel[0] = '\0';
    m_exptop = (int32)top;
}

/* The open drawers, also those in a closed drawer (open again when it
   opens, as in IntelliJ); in a drawer not read yet, the ones listed in
   old. */
static void KeepOpen(CGUI *gui, struct TreeNode *node, char (*old)[EXP_RELLEN], int nold)
{
    struct ExpEntry *e;
    size_t l;
    int i;

    for (; node != NULL; node = node->tn_Next)
    {
        if ((e = Entry(node)) == NULL || e->kind != EXP_DRAWER)
            continue;
        if ((node->tn_Flags & TNF_LOADED) == 0)
        {
            l = strlen(e->rel);
            for (i = 0; i < nold; i++)
                if (strncasecmp(old[i], e->rel, l) == 0 && old[i][l] == '/')
                    gui->AddOpenDrawer(old[i]);
            continue;
        }
        if (node->tn_Flags & TNF_OPEN)
            gui->AddOpenDrawer(e->rel);
        KeepOpen(gui, node->tn_First, old, nold);
    }
}

/* The tree's state for the project file (EXPL): uint32 the first row
   shown, int32 the current entry's kind, uint32 count and the selected
   entries (the current one first), uint32 count and the open drawers;
   names relative and NUL-terminated. ExplorerStateSize() is the most
   ExplorerStateWrite() writes. */
size_t CGUI :: ExplorerStateSize()
{
    struct TreeNode *n = NULL;
    struct ExpEntry *e;
    size_t size = 16 + strlen(m_expsel) + 1;
    int i;

    if (m_expgad != NULL && !m_expfresh)
        while ((n = TreeNextSelected((Object *)m_expgad, n)) != NULL)
            if ((e = Entry(n)) != NULL)
                size += strlen(e->rel) + 3;
    for (i = 0; i < m_expnselx; i++)
        size += strlen(m_expselx[i]) + 1;
    for (i = 0; i < m_expnopen; i++)
        size += strlen(m_expopen[i]) + 1;
    return size;
}

static void PutBE(uint8 *p, uint32 v)
{
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

/* At most so many selected entries and open drawers are read back. */
#define EXPL_MAX 4096

static uint32 GetBE(const uint8 *p)
{
    return ((uint32)p[0] << 24) | ((uint32)p[1] << 16) | ((uint32)p[2] << 8) | p[3];
}

size_t CGUI :: ExplorerStateWrite(uint8 *buf)
{
    struct TreeNode *n = NULL;
    struct ExpEntry *e;
    size_t len = 12;
    uint32 nsel = 0;
    int i;

    PutBE(buf, (uint32)m_exptop);
    PutBE(buf + 4, (uint32)m_expselkind);
    if (m_expsel[0] != '\0')
    {
        strcpy((char *)buf + len, m_expsel);
        len += strlen(m_expsel) + 1;
        nsel++;
    }
    if (m_expgad != NULL && !m_expfresh)
        while ((n = TreeNextSelected((Object *)m_expgad, n)) != NULL)
            if ((e = Entry(n)) != NULL && (strcasecmp(e->rel, m_expsel) != 0 || e->kind != m_expselkind))
            {
                /* Its kind after it (SelKind). */
                len += sprintf((char *)buf + len, "%s\001%c", e->rel, (char)(e->kind + 1)) + 1;
                nsel++;
            }
    /* A project just opened, its window not built yet: as read. */
    if (m_expfresh)
        for (i = 0; i < m_expnselx; i++)
        {
            strcpy((char *)buf + len, m_expselx[i]);
            len += strlen(m_expselx[i]) + 1;
            nsel++;
        }
    PutBE(buf + 8, nsel);
    PutBE(buf + len, (uint32)m_expnopen);
    len += 4;
    for (i = 0; i < m_expnopen; i++)
    {
        strcpy((char *)buf + len, m_expopen[i]);
        len += strlen(m_expopen[i]) + 1;
    }
    return len;
}

/* Reads it back, for the window built next (after CloseAll). */
void CGUI :: ExplorerStateRead(const uint8 *data, size_t size)
{
    const char *s = (const char *)data + 12, *end = (const char *)data + size, *z;
    uint32 i, nsel, nopen;

    free(m_expselx);
    m_expselx = NULL;
    m_expnselx = 0;
    if (size < 16)
        return;
    nsel = GetBE(data + 8);
    for (i = 0; i < nsel && i < EXPL_MAX && s < end; i++)
    {
        if ((z = (const char *)memchr(s, '\0', end - s)) == NULL || z - s >= EXP_RELLEN + 2)
            break;
        if (i == 0 && z - s >= EXP_RELLEN)
            break;
        if (i == 0)
        {
            snprintf(m_expsel, sizeof(m_expsel), "%.*s", (int)(z - s), s);
            m_expselkind = (int)(int32)GetBE(data + 4);
            if (m_expselkind < -1 || m_expselkind > EXP_PICTURE)
                m_expselkind = -1;
        }
        else
        {
            char (*more)[EXP_RELLEN + 2] = m_expselx;

            /* Room for 64 more at a time. */
            if (m_expnselx % 64 == 0)
                more = (char (*)[EXP_RELLEN + 2])realloc(m_expselx, (m_expnselx + 64) * (EXP_RELLEN + 2));
            if (more != NULL)
            {
                m_expselx = more;
                strcpy(m_expselx[m_expnselx++], s);
            }
        }
        s = z + 1;
    }
    m_exptop = (int32)GetBE(data);
    if (m_exptop < 0)
        m_exptop = 0;
    if (end - s < 4)
        return;
    nopen = GetBE((const uint8 *)s);
    for (s += 4, i = 0; i < nopen && i < EXPL_MAX && s < end; i++)
    {
        if ((z = (const char *)memchr(s, '\0', end - s)) == NULL || z - s >= EXP_RELLEN)
            break;
        AddOpenDrawer(s);
        s = z + 1;
    }
}

/* Another project, or none: nothing open, nothing selected. */
void CGUI :: ForgetExplorerState()
{
    m_expnopen = 0;
    m_expsel[0] = '\0';
    m_expselkind = -1;
    m_exptop = 0;
    FillExplorer(MainWindow());
}

/* Fills the tree from the disk as the kept state says (win: NULL while
   the gadget is not in a window yet). */
void CGUI :: FillExplorer(struct Window *win)
{
    struct ExpEntry *e;
    struct TreeNode *sel = NULL;

    if (m_expgad == NULL)
    {
        IExec->ObtainSemaphore(&m_expsem);
        FreeExplorerList();
        IExec->ReleaseSemaphore(&m_expsem);
        return;
    }
    if (win != NULL)
        IIntuition->SetGadgetAttrs(m_expgad, win, NULL, TREEA_Quiet, TRUE, TAG_DONE);
    IExec->ObtainSemaphore(&m_expsem);
    TreeClear((Object *)m_expgad, win, NULL);
    FreeExplorerList();
    IExec->ReleaseSemaphore(&m_expsem);
    /* The tree shows no image now: those replaced since can go (all of
       them when no project is open). */
    FreeThumbs(m_projfile[0] == '\0');
    if (m_projfile[0] != '\0')
        ScanInto(NULL, "", win);
    if (m_expsel[0] != '\0')
        for (e = m_expentries; e != NULL && sel == NULL; e = e->next)
            if (e->node != NULL && strcasecmp(e->rel, m_expsel) == 0 &&
                (m_expselkind < 0 || m_expselkind == e->kind))
                sel = e->node;
    if (win != NULL)
        IIntuition->SetGadgetAttrs(m_expgad, win, NULL,
            TREEA_Selected, sel, TREEA_Top, m_exptop, TREEA_Quiet, FALSE, TAG_DONE);
    else
        IIntuition->SetAttrs((Object *)m_expgad, TREEA_Selected, sel, TREEA_Top, m_exptop, TAG_DONE);
    if (sel != NULL)
        TreeMakeVisible((Object *)m_expgad, win, sel);
    /* More selected entries, from the project file: once. */
    for (int i = 0; i < m_expnselx; i++)
        for (e = m_expentries; e != NULL; e = e->next)
            if (e->node != NULL && e->node != sel && SelKind(e, m_expselx[i]))
            {
                TreeSelect((Object *)m_expgad, win, e->node, TREESEL_ADD);
                break;
            }
    if (sel != NULL && m_expnselx > 0)
        TreeSelect((Object *)m_expgad, win, sel, TREESEL_ADD);
    free(m_expselx);
    m_expselx = NULL;
    m_expnselx = 0;
    /* Paste in the menus: entries of this project to paste. */
    ExpClipChanged();
}

/* A drawer was renamed or moved: when the tree is built again, it stays
   open if it was, and so do the drawers in it. */
void CGUI :: DrawerMoved(const char *oldrel, const char *newrel)
{
    char (*more)[2][EXP_RELLEN];

    if ((more = (char (*)[2][EXP_RELLEN])realloc(m_expren, (m_expnren + 1) * sizeof(*more))) == NULL)
        return;
    m_expren = more;
    snprintf(m_expren[m_expnren][0], EXP_RELLEN, "%s", oldrel);
    snprintf(m_expren[m_expnren][1], EXP_RELLEN, "%s", newrel);
    m_expnren++;
}

/* The open drawers kept, under their new names (DrawerMoved). */
void CGUI :: OpenDrawersMoved()
{
    char rest[EXP_RELLEN];
    int i, j, l;

    for (j = 0; j < m_expnren; j++)
    {
        l = strlen(m_expren[j][0]);
        for (i = 0; i < m_expnopen; i++)
            if (strncasecmp(m_expopen[i], m_expren[j][0], l) == 0 &&
                (m_expopen[i][l] == '\0' || m_expopen[i][l] == '/'))
            {
                snprintf(rest, sizeof(rest), "%s", m_expopen[i] + l);
                snprintf(m_expopen[i], EXP_RELLEN, "%s%s", m_expren[j][1], rest);
            }
    }
    free(m_expren);
    m_expren = NULL;
    m_expnren = 0;
}

/* Builds the tree again from the disk: after the files changed. The
   drawers that were open stay open, and so do those that lead to selrel,
   which is selected (selkind: its kind; any kind when -1). selrel NULL
   keeps the selection; "" clears it. */
void CGUI :: BuildExplorer(const char *selrel, int selkind)
{
    const char *s;
    char dir[EXP_RELLEN];

    KeepExplorerState();
    OpenDrawersMoved();
    if (selrel != NULL && selrel[0] != '\0')
    {
        snprintf(m_expsel, sizeof(m_expsel), "%s", selrel);
        m_expselkind = selkind;
        for (s = strchr(selrel, '/'); s != NULL; s = strchr(s + 1, '/'))
        {
            snprintf(dir, sizeof(dir), "%.*s", (int)(s - selrel), selrel);
            AddOpenDrawer(dir);
        }
    }
    else if (selrel != NULL)
        m_expsel[0] = '\0';
    /* selrel NULL: what was selected stays selected, if it is still there. */
    FillExplorer(MainWindow());
}

/* A drawer's entries, the first time it is opened, or again when it was
   empty (files may have come from outside iconed since). */
void CGUI :: LoadDrawer(struct TreeNode *node, struct Window *win)
{
    struct ExpEntry *e = Entry(node);

    if (e == NULL || e->kind != EXP_DRAWER)
        return;
    ScanInto(node, e->rel, win);
    TreeSetNode((Object *)m_expgad, win, node, TRNA_Loaded, TRUE, TAG_DONE);
}

/* The explorer gadget, at the left of the window. */
Object *CGUI :: CreateExplorer()
{
    if (treeclass == NULL)
        return NULL;
    m_expgad = (struct Gadget *)IIntuition->NewObject(treeclass, NULL,
        GA_ID, GADID_EXPLORER,
        GA_RelVerify, TRUE,
        TREEA_MultiSelect, TRUE,
        TREEA_DragOut, TRUE,        /* onto a preview: its image */
    TAG_DONE);
    FillExplorer(NULL);
    return (Object *)m_expgad;
}

struct ExpEntry *CGUI :: SelectedEntry()
{
    struct TreeNode *node = NULL;

    if (m_expgad == NULL)
        return NULL;
    IIntuition->GetAttr(TREEA_Selected, (Object *)m_expgad, (uint32 *)&node);
    return Entry(node);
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
    else if (e->kind == EXP_PICTURE)
    {
        /* An image tab, read-only. */
        if ((i = FindTab(e->rel, TRUE)) >= 0)
        {
            SwitchDoc(i);
            UpdateTabs();
            return;
        }
        if (ProjPath(e->rel, "", path, sizeof(path)))
            OpenPicture(path, FALSE);
        UpdateTabs();
    }
    else if (e->kind == EXP_DRAWER && e->node != NULL && m_expgad != NULL)
    {
        struct Window *win = MainWindow();
        struct TreeNode *node = e->node;

        if ((node->tn_Flags & TNF_OPEN) != 0)
            TreeSetNode((Object *)m_expgad, win, node, TRNA_Open, FALSE, TAG_DONE);
        else
        {
            if ((node->tn_Flags & TNF_LOADED) == 0 || node->tn_First == NULL)
                LoadDrawer(node, win);
            TreeSetNode((Object *)m_expgad, win, node, TRNA_Open, TRUE, TAG_DONE);
        }
    }
}

/* Entries dragged onto a drawer (target NULL: the project's drawer): one,
   or a whole selection. Their files move there, as with Move. */
void CGUI :: DropEntry(const struct TreeEvent *ev)
{
    struct ExpEntry *t = Entry(ev->te_Target), *e, *list;
    struct TreeNode *n;
    char dir[EXP_RELLEN];
    int count = 0;

    if (ev->te_Target != NULL && (t == NULL || t->kind != EXP_DRAWER))
        return;
    snprintf(dir, sizeof(dir), "%s", t != NULL ? t->rel : "");
    /* Copies, taken before anything moves: the tree is built again. */
    for (n = NULL; (n = TreeNextDropped((Object *)m_expgad, ev, n)) != NULL; )
        count++;
    if (count == 0 || (list = (struct ExpEntry *)malloc(count * sizeof(*list))) == NULL)
        return;
    count = 0;
    for (n = NULL; (n = TreeNextDropped((Object *)m_expgad, ev, n)) != NULL; )
        if ((e = Entry(n)) != NULL)
            list[count++] = *e;
    MoveEntries(list, count, dir);
    free(list);
}

/* Whether the selection is exactly two pictures (m_twopics), for the
   explorer's menu: worked out here, on iconed's task. */
void CGUI :: CountSelectedPictures()
{
    struct TreeNode *s;
    struct ExpEntry *x;
    int pics = 0, others = 0;

    if (m_expgad != NULL && m_hasexplorer && m_projfile[0] != '\0')
        for (s = NULL; (s = TreeNextSelected((Object *)m_expgad, s)) != NULL && pics + others <= 2; )
            if ((x = Entry(s)) != NULL && x->kind == EXP_PICTURE)
                pics++;
            else
                others++;
    m_twopics = pics == 2 && others == 0;
}

/* An icon or picture dragged out of the tree onto a preview: after
   asking, it replaces that image (normal or selected) of the current
   icon, in its current layer, as one undo step. A picture is made to
   the icon's size as New icon from picture would; of an icon, its
   normal or selected image is taken, as the user picks. */
void CGUI :: DropOnPreview(const struct TreeEvent *ev)
{
    struct ExpEntry *e = Entry(ev->te_Node), copy;
    char path[1024], shared[1024], text[NAMELEN * 2 + 200];
    CProject *p;
    uint32 *buf, *img;
    int32 w, h, iw, ih, fit = FIT_FIT;
    int to = -1, from = 0, a, r, y;
    BOOL ok = FALSE;

    for (int i = 0; i < 2; i++)
    {
        struct Gadget *g = m_previewgad[i];

        if (g != NULL && ev->te_X >= g->LeftEdge && ev->te_Y >= g->TopEdge &&
            ev->te_X < g->LeftEdge + g->Width && ev->te_Y < g->TopEdge + g->Height)
            to = i;
    }
    if (to < 0 || e == NULL || (e->kind != EXP_ICON && e->kind != EXP_PICTURE))
        return;
    copy = *e;
    if (m_proj == NULL || m_proj->IsImage())
    {
        IIntuition->DisplayBeep(m_s);
        return;
    }
    if (LockedNote())
        return;
    iw = m_proj->GetWidth();
    ih = m_proj->GetHeight();
    if (copy.kind == EXP_PICTURE)
    {
        snprintf(text, sizeof(text), "Replace the %s image of \"%s\"\nwith the picture \"%s\"?",
            to == 0 ? "normal" : "selected", IDOS->FilePart(m_proj->GetName()), RelName(copy.rel));
        a = Ask(MainWindow(), "%s", "Replace|Cancel", (APTR)text);
    }
    else
    {
        snprintf(text, sizeof(text), "Replace the %s image of \"%s\"\nwith an image of \"%s\"?",
            to == 0 ? "normal" : "selected", IDOS->FilePart(m_proj->GetName()), RelName(copy.rel));
        a = Ask(MainWindow(), "%s", "Its normal image|Its selected image|Cancel", (APTR)text);
        from = a == 2 ? 1 : 0;
    }
    if (a == 0)
        return;
    if ((buf = (uint32 *)calloc(256 * 256, 4)) == NULL)
        return;
    p = new CProject;
    if (copy.kind == EXP_PICTURE)
    {
        if (ProjPath(copy.rel, "", path, sizeof(path)) && (r = p->LoadPicture(path, 4096 * 4096)) == SUCCESS)
        {
            p->SetName(path);
            PictureTransparency(p, TRUE);
            GetPicSize(copy.rel, &w, &h, &fit);
            if ((img = (uint32 *)malloc(iw * ih * 4)) != NULL)
            {
                if (MakeIconImage(p->GetPicture(), 0, 0, p->GetWidth(), p->GetHeight(), img, iw, ih, fit & (FIT_MODE | FIT_SHARP)))
                {
                    for (y = 0; y < ih; y++)
                        memcpy(buf + y * 256, img + y * iw, iw * 4);
                    ok = TRUE;
                }
                free(img);
            }
        }
    }
    else
    {
        char iced[1024];

        if (ProjPath(copy.rel, "", path, sizeof(path)) && ProjPath(copy.rel, LAYERS_SUFFIX, iced, sizeof(iced)) &&
            (copy.hasiced ? p->LoadProject(iced, SharedDir(shared, sizeof(shared)) ? shared : NULL) :
                p->LoadDiskIcon(path)) == SUCCESS &&
            (p->GetNumLayers() > 0 || p->InitLayers()))
        {
            /* Its image as it looks, at its place from the top left. */
            p->Compose(from, 0, p->GetNumLayers(), 0, 0, 255, 255, buf);
            for (y = 0; y < 256; y++)
                if (y >= ih)
                    memset(buf + y * 256, 0, 256 * 4);
                else if (iw < 256)
                    memset(buf + y * 256 + iw, 0, (256 - iw) * 4);
            ok = TRUE;
        }
    }
    p->FreeIcon();
    delete p;
    if (!ok)
    {
        free(buf);
        Ask(MainWindow(), "\"%s\"\ncould not be read.", "OK", (APTR)RelName(copy.rel));
        return;
    }
    CancelStroke();
    if (PolyTool())
        RestoreTemp();
    if (m_state != to)
        SetState(to);
    if (!ApplyImage(buf))
        Ask(MainWindow(), "Not enough memory for the undo step.", "OK", NULL);
    free(buf);
    m_proj->FxDirty(m_proj->GetCurLayer());
    RedrawPreview();
}

/* What a context-menu command works on: the whole selection when the
   entry it was given (ctx) is part of it, else that entry alone. Copies (the tree is built again by most
   commands), without the entries inside a selected drawer (they go with
   it). Returns how many; *list is freed by the caller. */
/* A picture's own icon (logo.png.info, rel logo.png) goes with the
   picture when it is moved, copied or deleted: left out of a list that
   has the picture too. The new count. */
static int SkipPictureIcons(struct ExpEntry *list, int n)
{
    int i, j, m = 0;

    for (i = 0; i < n; i++)
    {
        BOOL skip = FALSE;

        if (list[i].kind == EXP_ICON)
            for (j = 0; j < n && !skip; j++)
                skip = list[j].kind == EXP_PICTURE && strcasecmp(list[j].rel, list[i].rel) == 0;
        if (!skip)
            list[m++] = list[i];
    }
    return m;
}

int CGUI :: CollectEntries(struct ExpEntry *ctx, struct ExpEntry **list)
{
    struct TreeNode *n, *p;
    struct ExpEntry *e;
    int count = 0;

    *list = NULL;
    if (ctx->node != NULL && m_expgad != NULL && (ctx->node->tn_Flags & TNF_SELECTED) != 0)
    {
        for (n = NULL; (n = TreeNextSelected((Object *)m_expgad, n)) != NULL; )
            count++;
        if ((*list = (struct ExpEntry *)malloc(count * sizeof(**list))) == NULL)
            return 0;
        count = 0;
        for (n = NULL; (n = TreeNextSelected((Object *)m_expgad, n)) != NULL; )
        {
            for (p = n->tn_Parent; p != NULL && (p->tn_Flags & TNF_SELECTED) == 0; p = p->tn_Parent)
                ;
            if (p == NULL && (e = Entry(n)) != NULL)
                (*list)[count++] = *e;
        }
        return count;
    }
    if ((*list = (struct ExpEntry *)malloc(sizeof(**list))) == NULL)
        return 0;
    (*list)[0] = *ctx;
    return 1;
}

/* After entries moved: all of them selected, where they are now. */
void CGUI :: SelectMoved(char (*rels)[EXP_RELLEN], const uint8 *kinds, int n)
{
    struct ExpEntry *e;
    int i;

    if (n == 0)
        return;
    /* By kind too: a drawer and its icon have the same name. */
    BuildExplorer(rels[0], kinds[0]);
    if (m_expgad == NULL || n < 2)
        return;
    for (i = 1; i < n; i++)
        for (e = m_expentries; e != NULL; e = e->next)
            if (e->node != NULL && e->kind == kinds[i] && strcasecmp(e->rel, rels[i]) == 0)
            {
                TreeSelect((Object *)m_expgad, MainWindow(), e->node, TREESEL_ADD);
                break;
            }
    /* The first stays the current one. */
    for (e = m_expentries; e != NULL; e = e->next)
        if (e->node != NULL && e->kind == kinds[0] && strcasecmp(e->rel, rels[0]) == 0)
        {
            TreeSelect((Object *)m_expgad, MainWindow(), e->node, TREESEL_ADD);
            break;
        }
}

/* The next entry shown after n (inside open drawers), NULL after the
   last. */
static struct TreeNode *NextShown(struct TreeNode *n)
{
    if ((n->tn_Flags & TNF_OPEN) && n->tn_First != NULL)
        return n->tn_First;
    for (; n != NULL; n = n->tn_Parent)
        if (n->tn_Next != NULL)
            return n->tn_Next;
    return NULL;
}

/* Keys for the explorer. The cursor keys, Space, Home, End, Page Up and
   Page Down always move and change its selection (Shift extends it),
   but the cursor keys only when it has the focus or no icon is shown:
   else they move the image. When the explorer has the focus (it
   was clicked last, not the view): Return or Enter opens the selected
   entries, Del deletes them (asking first), Shift+F6 renames and F6
   moves (unless the setting turns them off), and typing jumps to the
   first entry shown whose name starts with the letters typed (a pause
   of a second starts again). TRUE if the explorer took the key. */
BOOL CGUI :: ExplorerKey(struct InputEvent *ie)
{
    struct Window *win = MainWindow();
    struct TreeNode *node = NULL, *root = NULL;
    struct ExpEntry *e;
    uint32 ev;

    if (m_expgad == NULL || !m_hasexplorer || m_projfile[0] == '\0' || win == NULL ||
        (ie->ie_Code & IECODE_UP_PREFIX) != 0)
        return FALSE;
    /* Ctrl+X, C and V as Amiga+X, C and V (the Edit menu does those). */
    if (m_expfocus && (ie->ie_Qualifier & IEQUALIFIER_CONTROL) != 0 &&
        (ie->ie_Qualifier & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND | IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT |
        IEQUALIFIER_LALT | IEQUALIFIER_RALT)) == 0 && (ie->ie_Code == 0x32 || ie->ie_Code == 0x33 || ie->ie_Code == 0x34))
    {
        if ((ie->ie_Qualifier & IEQUALIFIER_REPEAT) == 0)
            ExplorerEdit(ie->ie_Code == 0x32 ? 0 : ie->ie_Code == 0x33 ? 1 : 2);
        return TRUE;
    }
    if ((ie->ie_Qualifier & (IEQUALIFIER_CONTROL | IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) != 0)
        return FALSE;
    switch (ie->ie_Code)
    {
    case 0x4C: case 0x4D: case 0x4E: case 0x4F:     /* cursor keys */
        /* They move the image instead, until the explorer is clicked. */
        if (!m_expfocus && m_proj != NULL && !m_proj->IsImage() &&
            (ie->ie_Qualifier & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) == 0)
            return FALSE;
        /* fall through */
    case 0x40:                                      /* Space */
    case 0x48: case 0x49:                           /* Page Up, Page Down */
    case 0x70: case 0x71:                           /* Home, End */
        m_typelen = 0;
        break;
    case 0x44: case 0x43:                           /* Return, Enter */
        if (!m_expfocus)
            return FALSE;
        m_typelen = 0;
        ExplorerOpenSelected();
        return TRUE;
    case 0x5D:                                      /* * on the keypad */
        if (m_expfocus && (e = KeyEntry()) != NULL && e->kind == EXP_DRAWER && e->node != NULL)
        {
            m_typelen = 0;
            ExpandAll(e->node);
            return TRUE;
        }
        return FALSE;
    case 0x46:                                      /* Del */
        if (!m_expfocus)
            return FALSE;
        m_typelen = 0;
        ExplorerDeleteSelected();
        return TRUE;
    case 0x55:                                      /* F6: Move, Shift+F6: Rename */
        if (!m_expfocus || !m_cfg->GetF6Keys() ||
            (ie->ie_Qualifier & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) != 0)
            return FALSE;
        m_typelen = 0;
        if ((ie->ie_Qualifier & IEQUALIFIER_REPEAT) == 0)
            ExplorerRenameMove((ie->ie_Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0);
        return TRUE;
    case 0x45:                                      /* Esc: ends typing */
        if (!m_expfocus || m_typelen == 0)
            return FALSE;
        m_typelen = 0;
        return TRUE;
    default:
        {
            char c[4];
            struct InputEvent key = *ie;
            uint32 secs = 0, micros = 0;
            int oldlen;

            if (!m_expfocus || (ie->ie_Qualifier & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) != 0)
                return FALSE;
            /* A held key: once only. */
            if ((ie->ie_Qualifier & IEQUALIFIER_REPEAT) != 0)
                return m_typelen > 0;
            key.ie_NextEvent = NULL;
            if (IKeymap->MapRawKey(&key, c, sizeof(c), NULL) != 1 || (uint8)c[0] <= ' ' ||
                ((uint8)c[0] >= 0x7F && (uint8)c[0] < 0xA0))
                return FALSE;
            /* More than a second since the last letter: a new name. */
            IIntuition->CurrentTime(&secs, &micros);
            if (m_typelen > 0 && (secs < m_typesecs || secs > m_typesecs + 1 ||
                (secs - m_typesecs) * 1000000 + micros - m_typemicros > 1000000))
                m_typelen = 0;
            m_typesecs = secs;
            m_typemicros = micros;
            oldlen = m_typelen;
            if (m_typelen < (int)sizeof(m_typebuf) - 1)
                m_typebuf[m_typelen++] = c[0];
            m_typebuf[m_typelen] = '\0';
            IIntuition->GetAttr(TREEA_Root, (Object *)m_expgad, (uint32 *)&root);
            for (node = root != NULL ? root->tn_First : NULL; node != NULL; node = NextShown(node))
                if (node->tn_Label != NULL && strncasecmp(node->tn_Label, m_typebuf, m_typelen) == 0)
                    break;
            if (node != NULL)
            {
                TreeSelect((Object *)m_expgad, win, node, TREESEL_ONLY);
                TreeMakeVisible((Object *)m_expgad, win, node);
            }
            /* A first letter no name starts with: the key is the view's
               (the brush keys X, Y, Z). */
            else if (oldlen == 0)
            {
                m_typelen = 0;
                return FALSE;
            }
            return TRUE;
        }
    }
    ev = TreeKey((Object *)m_expgad, win, ie->ie_Code, ie->ie_Qualifier);
    if (ev == TREEV_EXPAND)
    {
        /* Right on a drawer not loaded yet: its entries now. */
        IIntuition->GetAttr(TREEA_EventNode, (Object *)m_expgad, (uint32 *)&node);
        if ((e = Entry(node)) != NULL)
        {
            IIntuition->SetGadgetAttrs(m_expgad, win, NULL, TREEA_Quiet, TRUE, TAG_DONE);
            ScanInto(node, e->rel, win);
            IIntuition->SetGadgetAttrs(m_expgad, win, NULL, TREEA_Quiet, FALSE, TAG_DONE);
        }
    }
    return ev != TREEV_NONE;
}

/* The entry Return, Del and the F6 keys work on: the current one if it is selected,
   else the first selected. */
struct ExpEntry *CGUI :: KeyEntry()
{
    struct ExpEntry *e = SelectedEntry();
    struct TreeNode *n;

    if (e != NULL && e->node != NULL && (e->node->tn_Flags & TNF_SELECTED) != 0)
        return e;
    if (m_expgad == NULL || (n = TreeNextSelected((Object *)m_expgad, NULL)) == NULL)
        return NULL;
    return Entry(n);
}

/* Return or Enter: one entry selected opens as with a double-click (a
   drawer opens or closes); more: each icon and picture among them opens
   in its tab, those inside a selected drawer too. */
void CGUI :: ExplorerOpenSelected()
{
    struct ExpEntry *e = KeyEntry(), *list, copy;
    struct TreeNode *n;
    int i, count = 0;

    if (e == NULL || m_expgad == NULL)
        return;
    for (n = NULL; (n = TreeNextSelected((Object *)m_expgad, n)) != NULL; )
        count++;
    if (count <= 1)
    {
        copy = *e;
        OpenEntry(&copy);
        return;
    }
    /* Copies first: opening a tab may build the tree again. */
    if ((list = (struct ExpEntry *)malloc(count * sizeof(*list))) == NULL)
        return;
    count = 0;
    for (n = NULL; (n = TreeNextSelected((Object *)m_expgad, n)) != NULL; )
        if ((e = Entry(n)) != NULL && e->kind != EXP_DRAWER)
            list[count++] = *e;
    for (i = 0; i < count; i++)
        OpenEntry(&list[i]);
    free(list);
}

/* Del: the selected entries, as Delete... in their menu. */
void CGUI :: ExplorerDeleteSelected()
{
    struct ExpEntry *e = KeyEntry(), *list;
    int n;

    if (e == NULL || (n = CollectEntries(e, &list)) <= 0)
        return;
    ExpDelete(list, n);
    free(list);
}

/* Shift+F6 (rename): the entry the keys work on; F6 (move): the
   selection, as Move... takes it. */
void CGUI :: ExplorerRenameMove(BOOL rename)
{
    struct ExpEntry *e = KeyEntry(), *list, copy;
    int n;

    if (e == NULL || e == &m_exproot)
        return;
    if (rename)
    {
        copy = *e;
        ExpRename(&copy);
    }
    else if ((n = CollectEntries(e, &list)) > 0)
    {
        ExpMove(list, n);
        free(list);
    }
}

static void ExpandUnder(CGUI *gui, struct TreeNode *node);

/* Expand all (a drawer's menu, or * on the keypad): the drawer and all
   the drawers in it open. */
void CGUI :: ExpandAll(struct TreeNode *node)
{
    struct Window *win = MainWindow();

    if (m_expgad == NULL || (node->tn_Flags & TNF_DRAWER) == 0)
        return;
    IIntuition->SetGadgetAttrs(m_expgad, win, NULL, TREEA_Quiet, TRUE, TAG_DONE);
    ExpandUnder(this, node);
    IIntuition->SetGadgetAttrs(m_expgad, win, NULL, TREEA_Quiet, FALSE, TAG_DONE);
}

void CGUI :: ExpandNode(struct TreeNode *node)
{
    struct Window *win = MainWindow();

    if ((node->tn_Flags & TNF_LOADED) == 0 || node->tn_First == NULL)
        LoadDrawer(node, win);
    if ((node->tn_Flags & TNF_OPEN) == 0)
        TreeSetNode((Object *)m_expgad, win, node, TRNA_Open, TRUE, TAG_DONE);
}

static void ExpandUnder(CGUI *gui, struct TreeNode *node)
{
    struct TreeNode *n;

    gui->ExpandNode(node);
    for (n = node->tn_First; n != NULL; n = n->tn_Next)
        if ((n->tn_Flags & TNF_DRAWER) != 0)
            ExpandUnder(gui, n);
}

/* Collapse all (the menu below the last entry): every drawer closes. A
   selection inside one goes to its drawer at the top. */
void CGUI :: CollapseAll()
{
    char *slash;

    if (m_expgad == NULL)
        return;
    KeepExplorerState();
    m_expnopen = 0;
    m_exptop = 0;
    if ((slash = strchr(m_expsel, '/')) != NULL)
    {
        *slash = '\0';
        m_expselkind = EXP_DRAWER;
    }
    FillExplorer(MainWindow());
}

/* The file an entry is: a drawer or a picture itself; an icon's .info,
   else its .iced. */
void CGUI :: EntryFile(const struct ExpEntry *e, char *out, size_t size)
{
    out[0] = '\0';
    if (e->kind == EXP_ICON)
        ProjPath(e->rel, e->hasinfo || !e->hasiced ? ".info" : LAYERS_SUFFIX, out, size);
    else
        ProjPath(e->rel, "", out, size);
}

/* Copy path: the entry's full path as text in the clipboard (unit 0). */
void CGUI :: CopyEntryPath(const struct ExpEntry *e)
{
    char path[1024];
    struct IFFHandle *iff;
    BOOL ok = FALSE;
    int32 len;

    EntryFile(e, path, sizeof(path));
    if ((len = strlen(path)) == 0 || (iff = IIFFParse->AllocIFF()) == NULL)
        return;
    if ((iff->iff_Stream = (uint32)IIFFParse->OpenClipboard(PRIMARY_CLIP)) != 0)
    {
        IIFFParse->InitIFFasClip(iff);
        if (IIFFParse->OpenIFF(iff, IFFF_WRITE) == 0)
        {
            ok = IIFFParse->PushChunk(iff, MAKE_ID('F', 'T', 'X', 'T'), ID_FORM, IFFSIZE_UNKNOWN) == 0 &&
                IIFFParse->PushChunk(iff, 0, MAKE_ID('C', 'H', 'R', 'S'), IFFSIZE_UNKNOWN) == 0 &&
                IIFFParse->WriteChunkBytes(iff, path, len) == len &&
                IIFFParse->PopChunk(iff) == 0 && IIFFParse->PopChunk(iff) == 0;
            IIFFParse->CloseIFF(iff);
        }
        IIFFParse->CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    }
    IIFFParse->FreeIFF(iff);
    if (!ok)
        Ask(MainWindow(), "Could not put the path in the clipboard.", "OK", NULL);
}

/* Selects the icon named in the hook's data, and only it. */
static uint32 SelectOneIcon(struct Hook *hook, APTR reserved, struct IconSelectMsg *ism)
{
    (void)reserved;
    return strcasecmp(ism->ism_Name, (const char *)hook->h_Data) == 0 ? ISMACTION_Select : ISMACTION_Unselect;
}

/* Show in Workbench: the drawer the entry is in, in a Workbench window,
   with the entry's icon selected and scrolled into view. */
void CGUI :: ShowInWorkbench(const struct ExpEntry *e)
{
    char path[1024], dir[1024], info[1040], name[NAMELEN + 8];
    struct Hook hook;
    BOOL ok, hasinfo;

    /* An icon kept only as name.iced shows as that file. */
    if (!ProjPath(e->rel, e->kind == EXP_ICON && !e->hasinfo ? LAYERS_SUFFIX : "", path, sizeof(path)))
        return;
    snprintf(dir, sizeof(dir), "%s", path);
    *IDOS->PathPart(dir) = '\0';
    /* The icon's name on Workbench: the file's, without ".info". */
    snprintf(name, sizeof(name), "%s", IDOS->FilePart(path));
    snprintf(info, sizeof(info), "%s.info", path);
    hasinfo = e->kind == EXP_ICON ? e->hasinfo : Exists(info);
    /* Without a .info Workbench shows it only when it shows all files. */
    if (hasinfo)
        ok = IWorkbench->OpenWorkbenchObject(dir, TAG_DONE);
    else
        ok = IWorkbench->OpenWorkbenchObject(dir, WBOPENA_Show, DDFLAGS_SHOWALL, TAG_DONE);
    if (ok)
    {
        memset(&hook, 0, sizeof(hook));
        hook.h_Entry = (HOOKFUNC)SelectOneIcon;
        hook.h_Data = name;
        IWorkbench->ChangeWorkbenchSelection(dir, &hook, TAG_DONE);
        IWorkbench->MakeWorkbenchObjectVisible(path, TAG_DONE);
    }
    else
        Ask(MainWindow(), "Workbench could not open the drawer\n%s", "OK", dir);
}

/* The entry of the tab shown, selected in the explorer (the setting
   "Select the shown tab's entry"): its drawers open. An entry already
   in the selection keeps it. */
void CGUI :: ExplorerShowTab()
{
    char rel[EXP_RELLEN], dir[EXP_RELLEN];
    struct ExpEntry *e, *found = NULL;
    const char *s;
    int kind;

    if (!m_cfg->GetSelectOpen() || m_proj == NULL || m_expgad == NULL || !m_hasexplorer ||
        m_expfresh || m_projfile[0] == '\0' || !InProject(m_proj, rel, sizeof(rel)))
        return;
    kind = m_proj->IsImage() ? EXP_PICTURE : EXP_ICON;
    /* Its drawers loaded and open, from the top. */
    for (s = strchr(rel, '/'); s != NULL; s = strchr(s + 1, '/'))
    {
        snprintf(dir, sizeof(dir), "%.*s", (int)(s - rel), rel);
        for (e = m_expentries; e != NULL; e = e->next)
            if (e->node != NULL && e->kind == EXP_DRAWER && strcasecmp(e->rel, dir) == 0)
                break;
        if (e == NULL)
            return;
        ExpandNode(e->node);
    }
    for (e = m_expentries; e != NULL; e = e->next)
        if (e->node != NULL && e->kind == kind && strcasecmp(e->rel, rel) == 0)
        {
            found = e;
            break;
        }
    if (found == NULL)
        return;
    if ((found->node->tn_Flags & TNF_SELECTED) == 0)
        TreeSelect((Object *)m_expgad, MainWindow(), found->node, TREESEL_ONLY);
    TreeMakeVisible((Object *)m_expgad, MainWindow(), found->node);
}

/* A right-click over an entry (ContextQuery, on Intuition's task) asked
   for it to be selected: done here, on iconed's task. An entry already
   in the selection keeps the selection, so the menu works on all of
   it. */
void CGUI :: ContextSelect()
{
    struct TreeNode *node = m_ctxselnode;
    struct ExpEntry *e;

    m_ctxselnode = NULL;
    if (node == NULL || m_expgad == NULL || m_ctxselgen != m_expgen)
        return;
    for (e = m_expentries; e != NULL; e = e->next)
        if (e->node == node)
            break;
    if (e == NULL)
        return;
    SetExpFocus(TRUE);
    m_typelen = 0;
    if ((node->tn_Flags & TNF_SELECTED) == 0)
        TreeSelect((Object *)m_expgad, MainWindow(), node, TREESEL_ONLY);
}

/* The tree's events, after its WMHI_GADGETUP. */
void CGUI :: ExplorerEvent()
{
    struct Window *win = MainWindow();
    struct TreeEvent ev;
    struct ExpEntry *e, copy;

    while (m_expgad != NULL && TreeGetEvent((Object *)m_expgad, win, &ev))
    {
        switch (ev.te_Event)
        {
        case TREEV_EXPAND:
            /* The drawer is open already: one redraw, not one per entry. */
            if ((e = Entry(ev.te_Node)) != NULL)
            {
                IIntuition->SetGadgetAttrs(m_expgad, win, NULL, TREEA_Quiet, TRUE, TAG_DONE);
                ScanInto(ev.te_Node, e->rel, win);
                IIntuition->SetGadgetAttrs(m_expgad, win, NULL, TREEA_Quiet, FALSE, TAG_DONE);
            }
            break;
        case TREEV_ACTIVATE:
            if ((e = Entry(ev.te_Node)) != NULL)
            {
                copy = *e;
                OpenEntry(&copy);
            }
            break;
        case TREEV_DROP:
            DropEntry(&ev);
            break;
        case TREEV_DROPOUT:
            DropOnPreview(&ev);
            break;
        }
    }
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
        "", "Open", "Export", "New icon...", "New drawer...", "Rename...", "Move...", "Delete...",
        "Transparency...", "New icon from image...", "Build", "New shared layer...", "Shared layer from .info...", "Collapse all", "Expand all",
        "Show in Workbench", "Copy path", "Cut", "Copy", "Paste", "Batch", "Export", "Make layered",
        "Shared layer...", "Icon data...", "Icon size...", "Trim...", "Centre...", "Effects...", "Transform...", "New icons from pictures...",
        "New icon from images..."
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
        if ((item = MenuItem(labels[ids[i]], ids[i],
                (ids[i] == CTX_EXPORT && noexport) || ids[i] == CTX_PASTE || ids[i] == CTX_NEWFROM2)) != NULL)
        {
            /* Batch: a submenu of its own; over pictures, only what
               makes icons of them. */
            if (ids[i] == CTX_BATCH)
                for (uint32 b = CTX_BEXPORT; b <= CTX_BPICTURES; b++)
                {
                    BOOL pics = FALSE;

                    for (int k = 0; k < n; k++)
                        if (ids[k] == CTX_NEWFROMPIC)
                            pics = TRUE;
                    if (pics != (b == CTX_BPICTURES))
                        continue;
                    Object *sub = MenuItem(labels[b], b, FALSE);

                    if (sub != NULL)
                        IIntuition->SetAttrs(item, MA_AddChild, sub, TAG_DONE);
                }
            IIntuition->SetAttrs(title, MA_AddChild, item, TAG_DONE);
        }
    return strip;
}

/* The menu over a preview (state: its image): the background behind
   both (ids PREVBG_... + 1, the current one checked), then Copy to the
   other image (PREVM_COPY) and Swap images (PREVM_SWAP). */
static Object *PreviewMenu(int bg, int state)
{
    static const char *labels[PREVBG_NUM] = {"Checkered", "Grey", "Black", "White"};
    Object *strip, *title, *item;
    int i;

    if ((strip = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_ROOT, TAG_DONE)) == NULL)
        return NULL;
    if ((title = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_MENU,
            MA_Label, "Preview background", TAG_DONE)) == NULL)
    {
        IIntuition->DisposeObject(strip);
        return NULL;
    }
    IIntuition->SetAttrs(strip, MA_AddChild, title, TAG_DONE);
    for (i = 0; i < PREVBG_NUM; i++)
        if ((item = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_ITEM,
                MA_Label, labels[i], MA_ID, i + 1,
                MA_MX, ~(1 << i), MA_Selected, i == bg, TAG_DONE)) != NULL)
            IIntuition->SetAttrs(title, MA_AddChild, item, TAG_DONE);
    if ((item = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_ITEM,
            MA_Label, ML_SEPARATOR, TAG_DONE)) != NULL)
        IIntuition->SetAttrs(title, MA_AddChild, item, TAG_DONE);
    if ((item = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_ITEM,
            MA_Label, state == 0 ? "Copy to Selected image" : "Copy to Normal image",
            MA_ID, PREVM_COPY, MA_Disabled, TRUE, TAG_DONE)) != NULL)
        IIntuition->SetAttrs(title, MA_AddChild, item, TAG_DONE);
    if ((item = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_ITEM,
            MA_Label, "Swap images", MA_ID, PREVM_SWAP, MA_Disabled, TRUE, TAG_DONE)) != NULL)
        IIntuition->SetAttrs(title, MA_AddChild, item, TAG_DONE);
    return strip;
}

/* The menu over the tabs (TABM_...). */
static Object *TabMenu()
{
    static const char *labels[] = {"Close", "Close others", "Close all", NULL, "Show in explorer"};
    static const uint32 ids[] = {TABM_CLOSE, TABM_CLOSEOTHERS, TABM_CLOSEALL, 0, TABM_SHOW};
    Object *strip, *title, *item;
    int i;

    if ((strip = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_ROOT, TAG_DONE)) == NULL)
        return NULL;
    if ((title = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_MENU,
            MA_Label, "Tab", TAG_DONE)) == NULL)
    {
        IIntuition->DisposeObject(strip);
        return NULL;
    }
    IIntuition->SetAttrs(strip, MA_AddChild, title, TAG_DONE);
    for (i = 0; i < (int)(sizeof(ids) / sizeof(ids[0])); i++)
        if ((item = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_ITEM,
                MA_Label, labels[i] != NULL ? labels[i] : ML_SEPARATOR,
                ids[i] != 0 ? MA_ID : TAG_IGNORE, ids[i], TAG_DONE)) != NULL)
            IIntuition->SetAttrs(title, MA_AddChild, item, TAG_DONE);
    return strip;
}

static Object *LayerMenu()
{
    Object *strip, *title, *item;

    if ((strip = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_ROOT, TAG_DONE)) == NULL)
        return NULL;
    if ((title = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_MENU,
            MA_Label, "Layer", TAG_DONE)) == NULL)
    {
        IIntuition->DisposeObject(strip);
        return NULL;
    }
    IIntuition->SetAttrs(strip, MA_AddChild, title, TAG_DONE);
    if ((item = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_ITEM,
            MA_Label, "Make pixels (of a text layer)", MA_ID, LAYM_MAKEPIXELS, TAG_DONE)) != NULL)
        IIntuition->SetAttrs(title, MA_AddChild, item, TAG_DONE);
    if ((item = (Object *)IIntuition->NewObject(NULL, "menuclass", MA_Type, T_ITEM,
            MA_Label, "Make local (of a shared layer)", MA_ID, LAYM_MAKELOCAL, TAG_DONE)) != NULL)
        IIntuition->SetAttrs(title, MA_AddChild, item, TAG_DONE);
    return strip;
}

/* The menus that pop up over the tree (made once; the hook only picks
   one), and the tree gadget's class. Items that need a later step come
   with it. */
void CGUI :: CreateContextMenus()
{
    treeclass = InitProjectExplorerClass();
    static const uint32 drawer[] = {CTX_NEWICON, CTX_NEWDRAWER, CTX_CUT, CTX_COPY, CTX_PASTE, CTX_RENAME, CTX_MOVE,
        CTX_DELETE, CTX_BUILD, CTX_BATCH, CTX_EXPANDALL, CTX_SHOWWB, CTX_COPYPATH};
    static const uint32 icon[] = {CTX_OPEN, CTX_EXPORT, CTX_BUILD, CTX_BATCH, CTX_CUT, CTX_COPY, CTX_PASTE, CTX_RENAME, CTX_MOVE,
        CTX_DELETE, CTX_SHOWWB, CTX_COPYPATH};
    static const uint32 picture[] = {CTX_OPEN, CTX_NEWFROMPIC, CTX_NEWFROM2, CTX_BATCH, CTX_TRANSPARENCY, CTX_CUT, CTX_COPY, CTX_PASTE,
        CTX_RENAME, CTX_MOVE, CTX_DELETE, CTX_SHOWWB, CTX_COPYPATH};
    static const uint32 root[] = {CTX_NEWICON, CTX_NEWDRAWER, CTX_NEWSHARED, CTX_ADDINFO, CTX_PASTE, CTX_BUILD, CTX_BATCH,
        CTX_COLLAPSEALL};
    static const uint32 shared[] = {CTX_NEWSHARED, CTX_ADDINFO, CTX_NEWDRAWER, CTX_CUT, CTX_COPY, CTX_PASTE, CTX_RENAME, CTX_MOVE,
        CTX_DELETE, CTX_SHOWWB, CTX_COPYPATH};
    static const uint32 sharedicon[] = {CTX_OPEN, CTX_CUT, CTX_COPY, CTX_PASTE, CTX_RENAME, CTX_MOVE, CTX_DELETE,
        CTX_SHOWWB, CTX_COPYPATH};

#define NUMIDS(a) ((int)(sizeof(a) / sizeof((a)[0])))
    m_ctxmenu[CTXM_DRAWER] = ContextMenu(drawer, NUMIDS(drawer), FALSE);
    m_ctxmenu[CTXM_ICON] = ContextMenu(icon, NUMIDS(icon), FALSE);
    m_ctxmenu[CTXM_ICONNOEXPORT] = ContextMenu(icon, NUMIDS(icon), TRUE);
    m_ctxmenu[CTXM_PICTURE] = ContextMenu(picture, NUMIDS(picture), FALSE);
    m_ctxmenu[CTXM_ROOT] = ContextMenu(root, NUMIDS(root), FALSE);
    m_ctxmenu[CTXM_SHARED] = ContextMenu(shared, NUMIDS(shared), FALSE);
    m_ctxmenu[CTXM_SHAREDICON] = ContextMenu(sharedicon, NUMIDS(sharedicon), FALSE);
#undef NUMIDS
    m_prevmenu[0] = PreviewMenu(m_cfg->GetPreviewBg(), 0);
    m_prevmenu[1] = PreviewMenu(m_cfg->GetPreviewBg(), 1);
    m_tabmenu = TabMenu();
    m_layermenu = LayerMenu();
}

/* Shows the background bg behind the previews, keeps it in the config
   and moves the checkmarks in both menus that choose it. */
void CGUI :: SetPreviewBackground(int bg)
{
    int i;

    if (bg < 0 || bg >= PREVBG_NUM)
        return;
    for (int m = 0; m < 2; m++)
        if (m_prevmenu[m] != NULL)
            for (i = 0; i < PREVBG_NUM; i++)
            {
                Object *item = (Object *)IIntuition->IDoMethod(m_prevmenu[m], MM_FINDID, 0, i + 1);

                if (item != NULL)
                    IIntuition->SetAttrs(item, MA_Selected, i == bg, TAG_DONE);
            }
    if (bg == m_cfg->GetPreviewBg())
        return;
    m_cfg->SetPreviewBg(bg);
    RefreshMenus();
    RedrawPreview();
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
    for (i = 0; i < 2; i++)
    {
        if (m_prevmenu[i] != NULL)
            IIntuition->DisposeObject(m_prevmenu[i]);
        m_prevmenu[i] = NULL;
    }
    if (m_tabmenu != NULL)
        IIntuition->DisposeObject(m_tabmenu);
    m_tabmenu = NULL;
    if (m_layermenu != NULL)
        IIntuition->DisposeObject(m_layermenu);
    m_layermenu = NULL;
    /* After the window (and so the tree) is gone. */
    FreeThumbs(TRUE);
    if (treeclass != NULL)
        FreeProjectExplorerClass();
    treeclass = NULL;
    free(m_expopen);
    m_expopen = NULL;
    free(m_expren);
    m_expren = NULL;
    m_expnren = 0;
    free(m_expselx);
    m_expselx = NULL;
    m_expnselx = 0;
    m_expnopen = m_expmaxopen = 0;
    free(m_expclip);
    free(m_expclipkind);
    m_expclip = NULL;
    m_expclipkind = NULL;
    m_expclipn = 0;
}

/* Called by Intuition (not on iconed's task) when the menus are about to
   open: over the tree, the menu for the entry under the pointer (the
   root's below the last entry); elsewhere the window's menus. */
void CGUI :: ContextQuery(struct Window *win, struct ContextMenuMsg *msg)
{
    msg->Menu = NULL;
    msg->Context = NULL;
    /* Over a preview: the background behind them, and copying its
       image to the other one. */
    for (int i = 0; i < 2; i++)
    {
        struct Gadget *g = m_previewgad[i];

        if (g != NULL && m_prevmenu[i] != NULL && win->MouseX >= g->LeftEdge && win->MouseY >= g->TopEdge &&
            win->MouseX < g->LeftEdge + g->Width && win->MouseY < g->TopEdge + g->Height)
        {
            msg->Menu = m_prevmenu[i];
            msg->Context = &m_prevctx[i];
            return;
        }
    }
    /* Over the tabs: which one is found on iconed's task, at the pick. */
    {
        struct Gadget *g = m_tabsgad;

        if (g != NULL && m_tabmenu != NULL && m_numdocs > 0 && win->MouseX >= g->LeftEdge &&
            win->MouseY >= g->TopEdge && win->MouseX < g->LeftEdge + g->Width &&
            win->MouseY < g->TopEdge + g->Height)
        {
            m_tabmx = win->MouseX - g->LeftEdge;
            m_tabmy = win->MouseY - g->TopEdge;
            msg->Menu = m_tabmenu;
            msg->Context = &m_tabctx;
            /* The tab becomes the current one, on iconed's task. */
            m_tabsel = TRUE;
            if (m_port != NULL && m_port->mp_SigTask != NULL)
                IExec->Signal((struct Task *)m_port->mp_SigTask, 1L << m_port->mp_SigBit);
            return;
        }
    }
    /* Over the layer list: for the current layer. */
    {
        struct Gadget *g = m_layerlist;

        if (g != NULL && m_layermenu != NULL && win->MouseX >= g->LeftEdge && win->MouseY >= g->TopEdge &&
            win->MouseX < g->LeftEdge + g->Width && win->MouseY < g->TopEdge + g->Height)
        {
            msg->Menu = m_layermenu;
            msg->Context = &m_layerctx;
            return;
        }
    }
    if (m_expgad == NULL || !m_hasexplorer || m_projfile[0] == '\0')
        return;
    /* The tree being built again on iconed's task: no menu this time. */
    if (!IExec->AttemptSemaphore(&m_expsem))
        return;
    ContextQueryTree(win, msg);
    IExec->ReleaseSemaphore(&m_expsem);
}

/* ContextQuery over the tree, while the tree cannot be freed. */
void CGUI :: ContextQueryTree(struct Window *win, struct ContextMenuMsg *msg)
{
    struct TreeNode *node;
    struct ExpEntry *e;
    uint32 where = TREEHIT_OUTSIDE;

    if (m_expgad == NULL)
        return;
    /* The tree says what is under the pointer, safely on this task. */
    node = TreeNodeAt((Object *)m_expgad, win->MouseX, win->MouseY, &where);
    if (where != TREEHIT_NODE && where != TREEHIT_ROOT)
        return;
    /* Only for a menu given: a right-click elsewhere leaves a pick
       still queued as it was. */
    m_ctxgen = m_expgen;
    if (where == TREEHIT_ROOT || (e = Entry(node)) == NULL)
    {
        msg->Menu = m_ctxmenu[CTXM_ROOT];
        msg->Context = &m_exproot;
        return;
    }
    msg->Context = e;
    /* Selected now, on iconed's task (this one may not change the tree). */
    m_ctxselgen = m_expgen;
    m_ctxselnode = node;
    if (m_port != NULL && m_port->mp_SigTask != NULL)
        IExec->Signal((struct Task *)m_port->mp_SigTask, 1L << m_port->mp_SigBit);
    if (e->kind == EXP_DRAWER && InSharedTree(e->rel))
        msg->Menu = m_ctxmenu[CTXM_SHARED];
    else if (e->kind == EXP_ICON && InShared(e->rel))
        msg->Menu = m_ctxmenu[CTXM_SHAREDICON];
    else if (e->kind == EXP_DRAWER)
        msg->Menu = m_ctxmenu[CTXM_DRAWER];
    else if (e->kind == EXP_PICTURE)
    {
        /* New icon from images: exactly two pictures selected, and the
           menu over one of them. */
        /* The count is kept on iconed's task (CountSelectedPictures);
           over an entry not selected, the selection becomes that one. */
        Object *item;

        if ((item = (Object *)IIntuition->IDoMethod(m_ctxmenu[CTXM_PICTURE], MM_FINDID, 0, CTX_NEWFROM2)) != NULL)
            IIntuition->SetAttrs(item, MA_Disabled, (node->tn_Flags & TNF_SELECTED) == 0 || !m_twopics, TAG_DONE);
        msg->Menu = m_ctxmenu[CTXM_PICTURE];
    }
    else
        msg->Menu = m_ctxmenu[e->hasiced ? CTXM_ICON : CTXM_ICONNOEXPORT];
}

/* A pick in the explorer's context menu. context: the entry it popped up
   for (checked: the tree may have been built again since). */
void CGUI :: ExplorerCommand(uint32 id, APTR context)
{
    struct ExpEntry *e = NULL, *x, copy;

    /* A menu from before the tree was built again. */
    if (m_projfile[0] == '\0' || m_ctxgen != m_expgen)
        return;
    if (context == &m_exproot)
        e = &m_exproot;
    else
        for (x = m_expentries; x != NULL; x = x->next)
            if (x == context && x->node != NULL)
            {
                e = x;
                break;
            }
    if (e == NULL)
        return;
    /* A command over an entry outside the selection: that entry alone. */
    if (e != &m_exproot && e->node != NULL && m_expgad != NULL && (e->node->tn_Flags & TNF_SELECTED) == 0)
        TreeSelect((Object *)m_expgad, MainWindow(), e->node, TREESEL_ONLY);
    /* The tree is built again by most commands: work on a copy. */
    copy = *e;
    switch (id)
    {
    case CTX_OPEN:
        OpenEntry(&copy);
        break;
    case CTX_TRANSPARENCY:
        PictureTransparencyEntry(&copy);
        break;
    case CTX_BUILD:
        /* The selection, as Move... and Delete... take it. */
        if (e == &m_exproot)
            BuildProject(&copy, 1, FALSE);
        else
        {
            struct ExpEntry *list;
            int n = CollectEntries(e, &list);

            if (n > 0)
            {
                BuildProject(list, n, FALSE);
                free(list);
            }
        }
        break;
    case CTX_NEWFROM2:
        {
            struct ExpEntry *list;
            int n = CollectEntries(e, &list);

            if (n == 2 && list[0].kind == EXP_PICTURE && list[1].kind == EXP_PICTURE)
                NewIconFromImages(list[0].rel, list[1].rel);
            free(list);
        }
        break;
    case CTX_NEWFROMPIC:
        /* The picture's tab (opened if need be), then all of it. */
        OpenEntry(&copy);
        if (m_proj != NULL && m_proj->IsImage() && FindTab(copy.rel, TRUE) == m_curdoc)
            NewIconFromPicture(TRUE);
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
    /* From the root's menu: into the shared drawer itself. */
    case CTX_NEWSHARED:
        ExpNewShared(InSharedTree(copy.rel) ? copy.rel : SHARED_DIR);
        break;
    case CTX_ADDINFO:
        ExpAddInfo(InSharedTree(copy.rel) ? copy.rel : SHARED_DIR);
        break;
    case CTX_COLLAPSEALL:
        CollapseAll();
        break;
    case CTX_SHOWWB:
        ShowInWorkbench(&copy);
        break;
    case CTX_COPYPATH:
        CopyEntryPath(&copy);
        break;
    case CTX_CUT:
    case CTX_COPY:
        if (e != &m_exproot)
            ExpClipboard(e, id == CTX_CUT);
        break;
    case CTX_PASTE:
        ExpPaste(&copy);
        break;
    case CTX_EXPANDALL:
        if (copy.node != NULL)
            ExpandAll(copy.node);
        break;
    case CTX_RENAME:
        ExpRename(&copy);
        break;
    case CTX_BEXPORT:
    case CTX_BLAYERED:
    case CTX_BSHARED:
    case CTX_BDATA:
    case CTX_BSIZE:
    case CTX_BTRIM:
    case CTX_BCENTRE:
    case CTX_BEFFECTS:
    case CTX_BTRANSFORM:
        Batch(e, id == CTX_BEXPORT ? BATCH_EXPORT : id == CTX_BLAYERED ? BATCH_LAYERED :
            id == CTX_BSHARED ? BATCH_SHARED : id == CTX_BDATA ? BATCH_DATA :
            id == CTX_BSIZE ? BATCH_SIZE : id == CTX_BTRIM ? BATCH_TRIM : id == CTX_BCENTRE ? BATCH_CENTRE : id == CTX_BEFFECTS ? BATCH_EFFECTS : BATCH_TRANSFORM);
        break;
    case CTX_BPICTURES:
        BatchPictures(e);
        break;
    case CTX_MOVE:
    case CTX_DELETE:
        {
            struct ExpEntry *list;
            int n = e == &m_exproot ? 0 : CollectEntries(e, &list);

            if (n > 0)
            {
                if (id == CTX_MOVE)
                    ExpMove(list, n);
                else
                    ExpDelete(list, n);
            }
            if (e != &m_exproot)
                free(list);
        }
        break;
    }
}

/* Transparency... on a picture: its tab (opened if need be), then the
   transparency window, unless opening it has just shown the window. */
void CGUI :: PictureTransparencyEntry(struct ExpEntry *e)
{
    int shown = m_tpcount;

    OpenEntry(e);
    if (m_proj == NULL || !m_proj->IsImage() || FindTab(e->rel, TRUE) != m_curdoc)
        return;             /* it did not open */
    if (!m_proj->HasPalette())
        Ask(MainWindow(), "%s\nhas no palette: its transparency\ncomes from the picture itself.", "OK",
            (APTR)IDOS->FilePart(m_proj->GetName()));
    else if (m_tpcount == shown)
        ChooseTransparency();
}

/* ---- Small windows ---------------------------------------------------- */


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

struct Hook eschook = {{NULL, NULL}, (HOOKFUNC)escfunc, NULL, NULL};

/* The same for number fields that the window's own code watches. A
   number field's message carries its number, not a key, so the key
   that ended the editing is noted here: 0x1B Esc, 0x0D Return or Enter
   (which keep the number), 0 any other way. */
static uint16 numend;

static uint32 numfunc(struct Hook *hook, struct SGWork *sgw, uint32 *msg)
{
    if (*msg != SGH_KEY || sgw->IEvent == NULL || sgw->IEvent->ie_Class != IECLASS_RAWKEY)
        return 0;
    if (sgw->IEvent->ie_Code == 0x45)
    {
        sgw->Actions = SGA_END;
        numend = 0x1b;
    }
    else if (sgw->IEvent->ie_Code == 0x44 || sgw->IEvent->ie_Code == 0x43)
        numend = 0x0d;
    return 1;
}

static struct Hook numhook = {{NULL, NULL}, (HOOKFUNC)numfunc, NULL, NULL};

/* Runs a small window over the main one until OK (the button, or Return
   in the text field, or a double-click in list) or Cancel (the button,
   Esc or the close gadget). list may be a listbrowser or the explorer's
   tree gadget; the tree also gets the keys, and show is scrolled into
   view. The caller reads the gadgets and disposes of dlg. */
BOOL CGUI :: RunDialog(Object *dlg, struct Gadget *activate, struct Gadget *list,
    int (*other)(struct Window *, uint32, uint16, void *), void *data, struct TreeNode *show)
{
    struct Window *win;
    Object *layout = NULL;
    uint32 sigmask = 0, othersig = 0, undersig = 0, result, qual;
    uint16 code;
    BOOL done = FALSE, ok = FALSE;
    Object *under = m_under;
    BOOL istree = list != NULL && treeclass != NULL && OCLASS((Object *)list) == treeclass;
    struct TreeEvent ev;

    if (dlg == NULL || (win = RA_OpenWindow(dlg)) == NULL)
        return FALSE;
    if (istree && show != NULL)
        TreeMakeVisible((Object *)list, win, show);
    Block(TRUE);
    if (activate != NULL)
    {
        IIntuition->GetAttr(WINDOW_Layout, dlg, (uint32 *)&layout);
        if (layout == NULL || !ILayout->ActivateLayoutGadget((struct Gadget *)layout, win, NULL, (uint32)activate))
            IIntuition->ActivateGadget(activate, win, NULL);
    }
    IIntuition->GetAttr(WINDOW_SigMask, dlg, &sigmask);
    IIntuition->GetAttr(WINDOW_SigMask, m_win, &othersig);
    if (under != NULL)
        IIntuition->GetAttr(WINDOW_SigMask, under, &undersig);
    while (!done)
    {
        IExec->Wait(sigmask | othersig | undersig);
        /* Keep the main window's messages flowing (refreshes), and those
           of the dialog under this one; clicked, it gives way to this. */
        DrainBlocked(dlg);
        while (under != NULL && (result = IIntuition->IDoMethod(under, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG)
            if ((result & WMHI_CLASSMASK) == WMHI_ACTIVE)
            {
                IIntuition->WindowToFront(win);
                IIntuition->ActivateWindow(win);
            }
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
                else if (istree)
                {
                    /* Cursor keys, Home, End, Page Up and Down move
                       through the drawers. */
                    qual = 0;
                    IIntuition->GetAttr(WINDOW_Qualifier, dlg, &qual);
                    TreeKey((Object *)list, win, result & WMHI_KEYMASK, qual);
                }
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

                        if (istree)
                        {
                            /* A double-click picks an entry; one without
                               user data is no choice (a drawer of the
                               shared layers). */
                            while (TreeGetEvent((Object *)list, win, &ev))
                                if (ev.te_Event == TREEV_ACTIVATE && ev.te_Node != NULL &&
                                    ev.te_Node->tn_UserData != NULL)
                                    done = ok = TRUE;
                            break;
                        }
                        if (list != NULL)
                            IIntuition->GetAttr(LISTBROWSER_RelEvent, (Object *)list, &event);
                        if (event == LBRE_DOUBLECLICK)
                            done = ok = TRUE;
                    }
                    break;
                default:
                    /* The window's own gadgets: 1 is OK, -1 Cancel. */
                    if (other != NULL)
                        switch (other(win, result & WMHI_GADGETMASK, code, data))
                        {
                        case 1:
                            done = ok = TRUE;
                            break;
                        case -1:
                            done = TRUE;
                            break;
                        }
                    break;
                }
                break;
            }
            /* OK on a tree entry that is no choice (a drawer of the
               shared layers): the window stays. */
            if (done && ok && istree)
            {
                struct TreeNode *sel = NULL;

                IIntuition->GetAttr(TREEA_Selected, (Object *)list, (uint32 *)&sel);
                if (sel == NULL || sel->tn_UserData == NULL)
                {
                    IIntuition->DisplayBeep(m_s);
                    done = ok = FALSE;
                }
            }
        }
    }
    Block(FALSE);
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

/* The types a new icon can have (WBDISK is 1), as Edit Icon Data shows
   them. */
static CONST_STRPTR newtypes[] = {"Disk", "Drawer", "Tool", "Project", "Garbage", NULL};

static Object *TypeChooser(struct Gadget **g, int type)
{
    return (Object *)(*g = (struct Gadget *)ChooserObject,
        GA_ID, DLG_TYPE,
        CHOOSER_LabelArray, newtypes,
        CHOOSER_Selected, type >= WBDISK && type <= WBGARBAGE ? type - WBDISK : WBPROJECT - WBDISK,
    EndObject);
}

/* Asks for a name (and, with w and h, a size; with type, a type).
   FALSE: cancelled. */
BOOL CGUI :: AskName(const char *title, const char *text, char *name, size_t size, int32 *w, int32 *h, int *type)
{
    struct Gadget *str = NULL, *wg = NULL, *hg = NULL, *tg = NULL;
    Object *dlg, *sizes = NULL, *types = NULL;
    STRPTR s = NULL;
    uint32 v;
    BOOL ok;

    if (type != NULL)
        types = HGroupObject,
            LAYOUT_AddChild, TypeChooser(&tg, *type),
            Label("Type"),
        EndGroup;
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
            LAYOUT_AddImage, LabelObject, LABEL_Underscore, 0, LABEL_Text, text, LabelEnd,
            LAYOUT_AddChild, str = (struct Gadget *)StringObject,
                GA_ID, DLG_STRING, GA_RelVerify, TRUE, GA_TabCycle, TRUE,
                STRINGA_EditHook, &eschook,
                STRINGA_TextVal, name, STRINGA_MaxChars, NAMELEN - 1,
            EndObject,
            CHILD_MinWidth, 260,
            types != NULL ? LAYOUT_AddChild : TAG_IGNORE, types,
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
        if (tg != NULL)
        {
            IIntuition->GetAttr(CHOOSER_Selected, (Object *)tg, &v);
            *type = (int)v + WBDISK;
        }
    }
    IIntuition->DisposeObject(dlg);
    return ok;
}

/* The size window's sizes: a choice sets both numbers; numbers that
   are none of them show Other. */
static const int32 presets[] = {16, 24, 32, 48, 64, 96, 128, 256};
#define NUMPRESETS ((int32)(sizeof(presets) / sizeof(presets[0])))
static CONST_STRPTR presetnames[] =
{
    "16 x 16", "24 x 24", "32 x 32", "48 x 48", "64 x 64", "96 x 96", "128 x 128", "256 x 256", "Other", NULL
};

struct SizeGads
{
    struct Gadget *preset, *w, *h;
};

static int32 PresetOf(int32 w, int32 h)
{
    int32 i;

    for (i = 0; i < NUMPRESETS; i++)
        if (w == presets[i] && h == presets[i])
            return i;
    return NUMPRESETS;          /* Other */
}

static int SizeGadget(struct Window *win, uint32 id, uint16 code, void *data)
{
    struct SizeGads *sg = (struct SizeGads *)data;
    uint32 v, w = 0, h = 0;
    uint16 end = numend;

    /* Return or Esc in a number (numhook): Use or Cancel. */
    numend = 0;
    if ((id == DLG_W || id == DLG_H) && end == 0x1b)
        return -1;

    if (id == DLG_PRESET)
    {
        IIntuition->GetAttr(CHOOSER_Selected, (Object *)sg->preset, &v);
        if ((int32)v < NUMPRESETS)
        {
            IIntuition->RefreshSetGadgetAttrs(sg->w, win, NULL, INTEGER_Number, presets[v], TAG_DONE);
            IIntuition->RefreshSetGadgetAttrs(sg->h, win, NULL, INTEGER_Number, presets[v], TAG_DONE);
        }
    }
    else if (id == DLG_W || id == DLG_H)
    {
        IIntuition->GetAttr(INTEGER_Number, (Object *)sg->w, &w);
        IIntuition->GetAttr(INTEGER_Number, (Object *)sg->h, &h);
        IIntuition->RefreshSetGadgetAttrs(sg->preset, win, NULL, CHOOSER_Selected, PresetOf(w, h), TAG_DONE);
        if (end == 0x0d)
            return 1;
    }
    return 0;
}

/* The size window: a choice of common sizes, or any width and height
   from 16 to 256, then Use or Cancel; with type (New Icon), the type
   first, as in Edit Icon Data. FALSE: cancelled. */
BOOL CGUI :: AskSize(const char *title, const char *text, int32 *w, int32 *h, int *type, int *anchor)
{
    static CONST_STRPTR anchors[] = {"Centre", "Top left", NULL};
    struct Gadget *ag = NULL;
    struct SizeGads sg;
    struct Gadget *tg = NULL;
    Object *dlg, *tc = NULL;
    uint32 v;
    BOOL ok;

    if (type != NULL)
        tc = TypeChooser(&tg, *type);
    dlg = DIALOG(title),
        WINDOW_Layout, VGroupObject,
            LAYOUT_AddImage, LabelObject, LABEL_Underscore, 0, LABEL_Text, text, LabelEnd,
            tc != NULL ? LAYOUT_AddChild : TAG_IGNORE, tc,
            tc != NULL ? CHILD_Label : TAG_IGNORE, tc != NULL ? LabelObject, LABEL_Text, "Type", LabelEnd : NULL,
            LAYOUT_AddChild, sg.preset = (struct Gadget *)ChooserObject,
                GA_ID, DLG_PRESET, GA_RelVerify, TRUE,
                CHOOSER_LabelArray, presetnames,
                CHOOSER_Selected, PresetOf(*w, *h),
            EndObject,
            Label("Size"),
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, sg.w = (struct Gadget *)IntegerObject,
                    GA_ID, DLG_W, GA_RelVerify, TRUE, GA_TabCycle, TRUE, STRINGA_EditHook, &numhook,
                    INTEGER_Number, *w, INTEGER_Minimum, 16, INTEGER_Maximum, 256,
                EndObject,
                Label("Width"),
                LAYOUT_AddChild, sg.h = (struct Gadget *)IntegerObject,
                    GA_ID, DLG_H, GA_RelVerify, TRUE, GA_TabCycle, TRUE, STRINGA_EditHook, &numhook,
                    INTEGER_Number, *h, INTEGER_Minimum, 16, INTEGER_Maximum, 256,
                EndObject,
                Label("Height"),
            EndGroup,
            anchor != NULL ? LAYOUT_AddChild : TAG_IGNORE, anchor != NULL ? ag = (struct Gadget *)ChooserObject,
                GA_ID, DLG_ANCHOR,
                GA_HintInfo, "Where the pixels stay: around the middle, or at the top left corner",
                CHOOSER_LabelArray, anchors,
                CHOOSER_Selected, *anchor,
            EndObject : NULL,
            anchor != NULL ? CHILD_Label : TAG_IGNORE, anchor != NULL ? LabelObject, LABEL_Text, "_Anchor", LabelEnd : NULL,
            LAYOUT_AddChild, Buttons("_Use"),
            CHILD_WeightedHeight, 0,
        EndGroup,
    EndObject;
    if (dlg == NULL)
        return FALSE;
    numend = 0;
    ok = RunDialog(dlg, NULL, NULL, SizeGadget, &sg);
    if (ok)
    {
        IIntuition->GetAttr(INTEGER_Number, (Object *)sg.w, &v);
        *w = (int32)v < 16 ? 16 : (int32)v > 256 ? 256 : (int32)v;
        IIntuition->GetAttr(INTEGER_Number, (Object *)sg.h, &v);
        *h = (int32)v < 16 ? 16 : (int32)v > 256 ? 256 : (int32)v;
        if (tg != NULL)
        {
            IIntuition->GetAttr(CHOOSER_Selected, (Object *)tg, &v);
            *type = (int)v + WBDISK;
        }
        if (ag != NULL)
        {
            IIntuition->GetAttr(CHOOSER_Selected, (Object *)ag, &v);
            *anchor = v == ANCHOR_TOPLEFT ? ANCHOR_TOPLEFT : ANCHOR_CENTRE;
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
            LAYOUT_AddImage, LabelObject, LABEL_Underscore, 0, LABEL_Text, text, LabelEnd,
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

char *KeepRel(struct RelList *l, const char *rel)
{
    char **more, *r;

    if (l->n == l->max)
    {
        if ((more = (char **)realloc(l->v, (l->max + 32) * sizeof(char *))) == NULL)
            return NULL;
        l->v = more;
        l->max += 32;
    }
    if ((r = strdup(rel)) != NULL)
        l->v[l->n++] = r;
    return r;
}

void FreeRels(struct RelList *l)
{
    for (int i = 0; i < l->n; i++)
        free(l->v[i]);
    free(l->v);
    l->v = NULL;
    l->n = l->max = 0;
}

/* An entry of a drawer, for AddSharedNodes: drawers first, then by name. */
struct SharedItem
{
    char name[NAMELEN];
    BOOL dir;
};

static int CmpSharedItems(const void *a, const void *b)
{
    const struct SharedItem *x = (const struct SharedItem *)a, *y = (const struct SharedItem *)b;

    if (x->dir != y->dir)
        return x->dir ? -1 : 1;
    return strcasecmp(x->name, y->name);
}

/* The shared layers in path (pre: its path in the shared drawer, "" or
   "Badges/") as nodes under parent (NULL: the top), drawers first and
   open, as the explorer shows them. A layer's user data is its name
   (kept in rels), a drawer's NULL. Returns how many layers. */
int CGUI :: AddSharedNodes(Object *tree, struct TreeNode *parent, const char *path, const char *pre,
    int depth, struct RelList *rels, struct TreeNode **first)
{
    APTR ctx;
    struct ExamineData *ed;
    struct SharedItem *items = NULL;
    char child[1024], name[SHAREDNAMELEN];
    int n = 0, max = 0, i, count = 0;
    struct TreeNode *node;
    struct ExpEntry e;
    BOOL sh;
    char *r;

    if (depth > 16 || (ctx = IDOS->ObtainDirContextTags(EX_StringNameInput, path,
            EX_DataFields, EXF_NAME | EXF_TYPE, TAG_DONE)) == NULL)
        return 0;
    while ((ed = IDOS->ExamineDir(ctx)) != NULL)
    {
        if (EXD_IS_LINK(ed) || strlen(ed->Name) >= NAMELEN ||
            !(EXD_IS_DIRECTORY(ed) || (EXD_IS_FILE(ed) && HasSuffix(ed->Name, LAYERS_SUFFIX))))
            continue;
        if (n == max)
        {
            struct SharedItem *more = (struct SharedItem *)realloc(items, (max + 16) * sizeof(*items));

            if (more == NULL)
                break;
            items = more;
            max += 16;
        }
        strcpy(items[n].name, ed->Name);
        items[n++].dir = EXD_IS_DIRECTORY(ed);
    }
    IDOS->ReleaseDirContext(ctx);
    if (n > 1)
        qsort(items, n, sizeof(*items), CmpSharedItems);
    for (i = 0; i < n; i++)
    {
        snprintf(child, sizeof(child), "%s", path);
        if (!IDOS->AddPart(child, items[i].name, sizeof(child)))
            continue;
        memset(&e, 0, sizeof(e));
        if (items[i].dir)
        {
            /* Too long a path is no shared layer's name. */
            if (snprintf(name, sizeof(name) - 1, "%s%s", pre, items[i].name) >= (int)sizeof(name) - 1)
                continue;
            snprintf(e.rel, sizeof(e.rel), "%s/%s", SHARED_DIR, name);
            e.kind = EXP_DRAWER;
            if ((node = TreeInsert(tree, NULL, parent, TREE_LAST,
                    TRNA_Label, items[i].name,
                    TRNA_Drawer, TRUE,
                    TRNA_Open, TRUE,
                    TRNA_Loaded, TRUE,
                    TRNA_Image, EntryThumb(&e),
                    TAG_DONE)) == NULL)
                continue;
            strcat(name, "/");
            count += AddSharedNodes(tree, node, child, name, depth + 1, rels, first);
            continue;
        }
        /* A shared layer: an .iced file with one layer of its own. */
        if (CProject::IcedLayers(child, &sh) != 1 || sh)
            continue;
        items[i].name[strlen(items[i].name) - strlen(LAYERS_SUFFIX)] = '\0';
        if (snprintf(name, sizeof(name), "%s%s", pre, items[i].name) >= (int)sizeof(name))
            continue;
        snprintf(e.rel, sizeof(e.rel), "%s/%s", SHARED_DIR, name);
        e.kind = EXP_ICON;
        e.hasiced = 1;
        if ((r = KeepRel(rels, name)) == NULL ||
            (node = TreeInsert(tree, NULL, parent, TREE_LAST,
                TRNA_Label, items[i].name,
                TRNA_UserData, r,
                TRNA_Image, EntryThumb(&e),
                TAG_DONE)) == NULL)
            continue;
        if (*first == NULL)
            *first = node;
        count++;
    }
    free(items);
    return count;
}

Object *CGUI :: SharedTree(struct RelList *rels, struct TreeNode **first)
{
    char dir[1024];
    Object *tree;

    *first = NULL;
    if (!SharedDir(dir, sizeof(dir)) || treeclass == NULL ||
        (tree = (Object *)IIntuition->NewObject(treeclass, NULL,
            GA_ID, DLG_LIST,
            GA_RelVerify, TRUE,
            TREEA_DragDrop, FALSE,
            TREEA_MinRows, 10,
            TREEA_MinChars, 20,
            TAG_DONE)) == NULL)
        return NULL;
    if (AddSharedNodes(tree, NULL, dir, "", 0, rels, first) == 0)
    {
        IIntuition->DisposeObject(tree);
        FreeRels(rels);
        Ask(MainWindow(), "This project has no shared layers yet.\n"
            "Make one with New shared layer... in the explorer.", "OK", NULL);
        return NULL;
    }
    IIntuition->SetAttrs(tree, TREEA_Selected, *first, TAG_DONE);
    return tree;
}

BOOL SharedPicked(Object *tree, char *out, size_t size)
{
    struct TreeNode *n = NULL;

    IIntuition->GetAttr(TREEA_Selected, tree, (uint32 *)&n);
    if (n == NULL || n->tn_UserData == NULL)
        return FALSE;
    snprintf(out, size, "%s", (char *)n->tn_UserData);
    return TRUE;
}

/* The project's drawers under parent, for PickDrawer, all open; each
   node's user data is its rel (kept in rels). */
void CGUI :: AddDrawers(Object *tree, struct TreeNode *parent, const char *path, const char *rel,
    int depth, struct RelList *rels)
{
    APTR ctx;
    struct ExamineData *ed;
    char (*names)[NAMELEN] = NULL, child[1024], crel[EXP_RELLEN];
    int n = 0, max = 0, i;
    struct TreeNode *node;
    struct ExpEntry e;
    BOOL shared;
    char *r;

    if (depth > 16 || (ctx = IDOS->ObtainDirContextTags(EX_StringNameInput, path,
            EX_DataFields, EXF_NAME | EXF_TYPE, TAG_DONE)) == NULL)
        return;
    while ((ed = IDOS->ExamineDir(ctx)) != NULL)
    {
        if (!EXD_IS_DIRECTORY(ed) || EXD_IS_LINK(ed) || strlen(ed->Name) >= NAMELEN ||
            (depth == 0 && strcasecmp(ed->Name, "build") == 0))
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
        if (!RelJoin(rel, names[i], crel, sizeof(crel)))
            continue;
        snprintf(child, sizeof(child), "%s", path);
        if (!IDOS->AddPart(child, names[i], sizeof(child)) || (r = KeepRel(rels, crel)) == NULL)
            continue;
        /* The shared drawer as the explorer shows it: first (".shared"
           sorts first), bold, with its own symbol. */
        shared = depth == 0 && IsSharedDrawer(names[i]);
        memset(&e, 0, sizeof(e));
        snprintf(e.rel, sizeof(e.rel), "%s", crel);
        e.kind = EXP_DRAWER;
        if ((node = TreeInsert(tree, NULL, parent, TREE_LAST,
                TRNA_Label, shared ? SHARED_LABEL : names[i],
                TRNA_UserData, r,
                TRNA_Drawer, TRUE,
                TRNA_Open, TRUE,
                TRNA_Loaded, TRUE,
                TRNA_Image, EntryThumb(&e),
                TRNA_Style, shared ? FSF_BOLD : 0,
                TAG_DONE)) == NULL)
            continue;
        AddDrawers(tree, node, child, crel, depth + 1, rels);
    }
    free(names);
}

/* Picks one of the project's drawers (not a file requester: nothing can
   leave the project), in a tree like the explorer's with only the
   drawers. start: the drawer selected first. */
BOOL CGUI :: PickDrawer(const char *title, const char *start, char *out, size_t size)
{
    struct TreeNode *root, *n, *sel = NULL;
    struct ExpEntry e;
    struct RelList rels = {NULL, 0, 0};
    Object *dlg, *tree;
    char pname[NAMELEN], *r;
    const char *f = IDOS->FilePart(m_projfile);
    BOOL ok = FALSE;
    int i, width;

    if (treeclass == NULL || (tree = (Object *)IIntuition->NewObject(treeclass, NULL,
            GA_ID, DLG_LIST,
            GA_RelVerify, TRUE,
            TREEA_DragDrop, FALSE,
            TREEA_MinRows, 10,
            TREEA_MinChars, 24,
            TAG_DONE)) == NULL)
        return FALSE;
    /* The project's own drawer at the top, by the project's name. */
    snprintf(pname, sizeof(pname), "%.*s", (int)(strlen(f) - (HasSuffix(f, PROJECT_SUFFIX) ? strlen(PROJECT_SUFFIX) : 0)), f);
    memset(&e, 0, sizeof(e));
    e.kind = EXP_DRAWER;
    root = NULL;
    if ((r = KeepRel(&rels, "")) != NULL)
        root = TreeInsert(tree, NULL, NULL, TREE_LAST,
            TRNA_Label, pname,
            TRNA_UserData, r,
            TRNA_Drawer, TRUE,
            TRNA_Open, TRUE,
            TRNA_Loaded, TRUE,
            TRNA_Image, EntryThumb(&e),
            TAG_DONE);
    if (root != NULL)
        AddDrawers(tree, root, m_projroot, "", 0, &rels);
    for (n = root; n != NULL; n = TreeNextNode(n))
        if ((r = (char *)n->tn_UserData) != NULL && strcasecmp(r, start) == 0)
        {
            sel = n;
            break;
        }
    if ((sel = sel != NULL ? sel : root) != NULL)
        IIntuition->SetAttrs(tree, TREEA_Selected, sel, TAG_DONE);
    /* Wide enough for the title, which names what moves. */
    width = 260;
    if (m_s != NULL)
    {
        i = IGraphics->TextLength(&m_s->RastPort, title, strlen(title)) + 80;
        if (i > m_s->Width / 2)
            i = m_s->Width / 2;
        if (i > width)
            width = i;
    }
    dlg = DIALOG(title),
        WINDOW_Layout, VGroupObject,
            LAYOUT_AddChild, tree,
            CHILD_MinWidth, width,
            CHILD_MinHeight, 200,
            LAYOUT_AddChild, Buttons("_OK"),
            CHILD_WeightedHeight, 0,
        EndGroup,
    EndObject;
    if (dlg != NULL)
    {
        if (RunDialog(dlg, NULL, (struct Gadget *)tree, NULL, NULL, sel))
        {
            n = NULL;
            IIntuition->GetAttr(TREEA_Selected, tree, (uint32 *)&n);
            if (n != NULL && (r = (char *)n->tn_UserData) != NULL)
            {
                snprintf(out, size, "%s", r);
                ok = TRUE;
            }
        }
    }
    /* The tree goes with the window; when the window could not be made,
       ReAction has disposed of it already. */
    IIntuition->DisposeObject(dlg);
    FreeRels(&rels);
    return ok;
}

/* ---- What the context menu does --------------------------------------- */

/* A name typed for an icon: foo.info and foo.iced are foo. */
void IconName(char *name)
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
    int type = m_cfg->GetNewType(), loaded = type;

    if (p->LoadDefaultIcon(type) != SUCCESS)
    {
        delete p;
        return;
    }
    w = m_newiconw != 0 ? m_newiconw : (int32)p->GetWidth();
    h = m_newiconh != 0 ? m_newiconh : (int32)p->GetHeight();
    for (;;)
    {
        if (!AskName("New icon", "Name of the new icon:", name, sizeof(name), &w, &h, &type))
        {
            p->FreeIcon();
            delete p;
            return;
        }
        IconName(name);
        if (!RelJoin(dirrel, name, rel, sizeof(rel)))
            Ask(MainWindow(), "The name is too long in this drawer.", "OK", NULL);
        else if (!GoodName(name))
            Ask(MainWindow(), "Type a name, without : or /.", "OK", NULL);
        else if (IconExists(rel))
            Ask(MainWindow(), "There is something called\n%s\nhere already.", "OK", name);
        else
            break;
    }
    /* Another type: its default icon; iconed keeps the type. */
    if (type != loaded)
    {
        m_cfg->SetNewType(type);
        m_cfg->SaveConfig(this);
        p->FreeIcon();
        delete p;
        p = new CProject;
        if (p->LoadDefaultIcon(type) != SUCCESS)
        {
            delete p;
            return;
        }
    }
    w = w < 16 ? 16 : w > 256 ? 256 : w;
    h = h < 16 ? 16 : h > 256 ? 256 : h;
    p->SetWidth(w);
    p->SetHeight(h);
    m_newiconw = w;         /* New Icon starts from it too */
    m_newiconh = h;
    SaveSession();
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
        if (!RelJoin(dirrel, name, rel, sizeof(rel)))
            Ask(MainWindow(), "The name is too long in this drawer.", "OK", NULL);
        else if (!GoodName(name) || !ProjPath(rel, "", path, sizeof(path)))
            Ask(MainWindow(), "Type a name, without : or /.", "OK", NULL);
        else if (InShared(rel) && !SharedFits(rel, NULL, MainWindow()))
            ;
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

/* The shared drawer, made when it is not there; FALSE: it could not be
   (said). */
static BOOL MakeSharedDir(const char *dir, struct Window *win)
{
    BPTR lock;

    if (Exists(dir))
        return TRUE;
    if ((lock = IDOS->CreateDir(dir)) == 0)
    {
        Ask(win, "Could not make the drawer\n%s", "OK", (APTR)dir);
        return FALSE;
    }
    IDOS->UnLock(lock);
    return TRUE;
}

/* New shared layer...: a new, empty one-layer icon in the shared
   drawer or the drawer in it dirrel, opened in a tab. */
void CGUI :: ExpNewShared(const char *dirrel)
{
    CProject *p;
    char name[NAMELEN] = "", rel[EXP_RELLEN], path[1024], dir[1024];
    int32 w = m_newiconw != 0 ? m_newiconw : 64, h = m_newiconh != 0 ? m_newiconh : 64;
    int s;

    for (;;)
    {
        if (!AskName("New shared layer", "Name of the new shared layer:", name, sizeof(name), &w, &h))
            return;
        IconName(name);
        if (!RelJoin(dirrel, name, rel, sizeof(rel)))
            Ask(MainWindow(), "The name is too long in this drawer.", "OK", NULL);
        else if (!GoodName(name))
            Ask(MainWindow(), "Type a name, without : or /.", "OK", NULL);
        else if (!SharedFits(rel, NULL, MainWindow()))
            ;
        else if (IconExists(rel))
            Ask(MainWindow(), "There is something called\n%s\nhere already.", "OK", name);
        else
            break;
    }
    if (!ProjPath(SHARED_DIR, "", dir, sizeof(dir)) || !MakeSharedDir(dir, MainWindow()))
        return;
    p = new CProject;
    if (p->LoadDefaultIcon(WBPROJECT) != SUCCESS)
    {
        delete p;
        return;
    }
    w = w < 16 ? 16 : w > 256 ? 256 : w;
    h = h < 16 ? 16 : h > 256 ? 256 : h;
    p->SetWidth(w);
    p->SetHeight(h);
    /* It starts empty. */
    for (s = 0; s < 2; s++)
    {
        if (p->GetBitMap(s) != NULL)
            ClearBitMap(p->GetBitMap(s));
        if (p->GetAlphaBitMap(s) != NULL)
            ClearBitMap(p->GetAlphaBitMap(s));
    }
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

/* An icon file (info: foo.info) becomes the shared layer name (a path
   in the shared drawer): an .iced file with its images as the one
   layer. FALSE: it could not (said). */
BOOL CGUI :: MakeSharedFrom(const char *info, const char *name)
{
    CProject *p;
    char base[1024], rel[EXP_RELLEN], out[1024], dir[1024];
    BOOL ok;

    RelJoin(SHARED_DIR, name, rel, sizeof(rel));
    if (IconExists(rel))
    {
        Ask(MainWindow(), "There is something called\n%s\nthere already.", "OK", (APTR)RelName(rel));
        return FALSE;
    }
    if (!ProjPath(SHARED_DIR, "", dir, sizeof(dir)) || !MakeSharedDir(dir, MainWindow()) ||
        !ProjPath(rel, LAYERS_SUFFIX, out, sizeof(out)))
        return FALSE;
    snprintf(base, sizeof(base), "%s", info);
    if (HasSuffix(base, ".info"))
        base[strlen(base) - 5] = '\0';
    p = new CProject;
    if (p->LoadDiskIcon(base) != SUCCESS)
    {
        delete p;
        Ask(MainWindow(), "Could not read the icon\n%s", "OK", (APTR)info);
        return FALSE;
    }
    ok = p->InitLayers() && p->SaveProject(out) == SUCCESS;
    p->FreeIcon();
    delete p;
    if (!ok)
        Ask(MainWindow(), "Could not save\n%s", "OK", (APTR)out);
    return ok;
}

char *RequestInfoFile(struct Window *parentwin, char *drawer);

/* Shared layer from .info...: an icon from anywhere becomes a shared
   layer in the shared drawer or the drawer in it dirrel (the icon itself
   is left as it is). */
void CGUI :: ExpAddInfo(const char *dirrel)
{
    static char drawer[1024] = "";
    char *file, name[NAMELEN], rel[EXP_RELLEN], dir[1024];
    BOOL had;

    if ((file = RequestInfoFile(MainWindow(), drawer)) == NULL)
        return;
    snprintf(name, sizeof(name), "%s", IDOS->FilePart(file));
    IconName(name);
    if (!GoodName(name))
        return;
    if (!RelJoin(dirrel, name, rel, sizeof(rel)))
    {
        Ask(MainWindow(), "The name is too long in this drawer.", "OK", NULL);
        return;
    }
    if (!SharedFits(rel, NULL, MainWindow()))
        return;
    /* From the root's menu the shared drawer may not be there yet. */
    had = ProjPath(SHARED_DIR, "", dir, sizeof(dir)) && Exists(dir);
    if (MakeSharedFrom(file, SharedName(rel)))
    {
        SharedSaved(SharedName(rel));       /* icons that missed it show it now */
        BuildExplorer(rel, EXP_ICON);
    }
    else if (!had && Exists(dir))
        BuildExplorer(NULL, -1);    /* made, though the icon failed */
}

/* What belongs to an entry: a picture itself, then its icon (.info)
   and its layers (.iced). An icon has only the last two, a drawer only
   the first: the icon of its name is an entry of its own. */
static const char *const entryparts[] = {"", ".info", LAYERS_SUFFIX};

/* Renames or moves an entry with everything that belongs to it; open tabs
   follow. FALSE when it cannot: said already, unless rebuild is FALSE
   (one of several: MoveEntries says it once for all). */
#define Say(loud, ...) ((loud) ? (void)Ask(MainWindow(), __VA_ARGS__) : (void)0)

BOOL CGUI :: MoveEntry(struct ExpEntry *e, const char *dirrel, const char *name, BOOL rebuild)
{
    char newrel[EXP_RELLEN], from[3][1024], to[3][1024], path[1024];
    /* 16K: not on the stack (MoveEntry does not call itself). */
    static char tabrel[MAXDOCS][EXP_RELLEN];
    BOOL has[3], tab[MAXDOCS], same;
    size_t rl = strlen(e->rel);
    int i, k, first = e->kind == EXP_ICON ? 1 : 0;
    /* A drawer goes alone: the icon of its name beside it (.info,
       .iced) is an entry of its own and stays. */
    int last = e->kind == EXP_DRAWER ? 1 : 3;
    CProject *p;

    if (!RelJoin(dirrel, name, newrel, sizeof(newrel)))
    {
        Say(rebuild, "%s\nwould have too long a name there.", "OK", (APTR)name);
        return FALSE;
    }
    if (strcmp(newrel, e->rel) == 0)
        return TRUE;
    same = strcasecmp(newrel, e->rel) == 0;     /* only the case changes */
    if (e->kind == EXP_DRAWER && (strcasecmp(dirrel, e->rel) == 0 ||
        (strncasecmp(dirrel, e->rel, rl) == 0 && dirrel[rl] == '/')))
    {
        Say(rebuild, "A drawer cannot go into itself\nor into one of its own drawers.", "OK", NULL);
        return FALSE;
    }
    if (InShared(newrel) && !SharedFits(newrel, e->kind == EXP_DRAWER &&
        ProjPath(e->rel, "", path, sizeof(path)) ? path : NULL, rebuild ? MainWindow() : NULL))
        return FALSE;
    /* Into the shared drawer: icons with one layer of their own; an icon
       with only a .info becomes one. Its drawers are made there (New
       drawer) and move only within it. */
    if (InShared(newrel) && !InShared(e->rel))
    {
        BOOL sh;

        if (e->kind != EXP_ICON)
        {
            Say(rebuild, "Only icons can be shared layers.\n"
                "Drawers for them are made in the shared drawer.", "OK", NULL);
            return FALSE;
        }
        if (e->hasiced)
        {
            if (!ProjPath(e->rel, LAYERS_SUFFIX, path, sizeof(path)) || CProject::IcedLayers(path, &sh) != 1 || sh)
            {
                Say(rebuild, "A shared layer must have only one defined layer", "OK", NULL);
                return FALSE;
            }
        }
        else
        {
            if (!ProjPath(e->rel, ".info", path, sizeof(path)) || FindTab(e->rel) >= 0)
            {
                Say(rebuild, "Close the icon's tab first:\nit becomes a shared layer.", "OK", NULL);
                return FALSE;
            }
            if (!MakeSharedFrom(path, SharedName(newrel)))
                return FALSE;
            IDOS->Delete(path);
            SharedSaved(SharedName(newrel));    /* icons that missed it show it now */
            if (rebuild)
                BuildExplorer(newrel, EXP_ICON);
            return TRUE;
        }
    }
    /* Out of the shared drawer: the icons that use it (a drawer: its
       layers) miss it. */
    if (InShared(e->rel) && !InShared(newrel))
    {
        char text[EXP_RELLEN + 160], pre[EXP_RELLEN];
        int users;

        if (e->kind == EXP_DRAWER)
        {
            SharedPrefix(e->rel, pre, sizeof(pre));
            users = SharedUsers(pre, NULL);
            snprintf(text, sizeof(text), "%ld icon(s) use the shared layers in \"%s\".\n"
                "Out of the shared drawer they are missing in them.", (long)users, SharedName(e->rel));
        }
        else
        {
            users = SharedUsers(SharedName(e->rel), NULL);
            snprintf(text, sizeof(text), "%ld icon(s) use the shared layer \"%s\".\n"
                "Out of the shared drawer it is missing in them.", (long)users, SharedName(e->rel));
        }
        if (users > 0 && Ask(MainWindow(), "%s", "Move|Cancel", text) == 0)
        {
            m_movecancel = TRUE;
            return FALSE;
        }
    }
    for (i = first; i < last; i++)
    {
        if (!ProjPath(e->rel, entryparts[i], from[i], sizeof(from[i])) ||
            !ProjPath(newrel, entryparts[i], to[i], sizeof(to[i])))
            return FALSE;
        has[i] = Exists(from[i]);
        if (!same && Exists(to[i]))
        {
            Say(rebuild, "%s\nexists already.", "OK", to[i]);
            return FALSE;
        }
    }
    /* An icon may not take the name of a drawer or picture. */
    if (first == 1 && !same && ProjPath(newrel, "", path, sizeof(path)) && Exists(path))
    {
        Say(rebuild, "%s\nexists already.", "OK", path);
        return FALSE;
    }
    /* A shared layer (or a drawer of them) renamed within the shared
       drawer: only when every icon that uses it can follow. */
    if (!same && InShared(e->rel) && InShared(newrel) && (e->kind == EXP_ICON || e->kind == EXP_DRAWER))
    {
        char pre[EXP_RELLEN], newpre[EXP_RELLEN];

        if (e->kind == EXP_DRAWER)
        {
            SharedPrefix(e->rel, pre, sizeof(pre));
            SharedPrefix(newrel, newpre, sizeof(newpre));
        }
        else
        {
            snprintf(pre, sizeof(pre), "%s", SharedName(e->rel));
            snprintf(newpre, sizeof(newpre), "%s", SharedName(newrel));
        }
        if (!SharedRenameOK(pre, newpre))
        {
            m_movecancel = TRUE;
            return FALSE;
        }
    }
    /* The shared drawer elsewhere or renamed: an ordinary drawer, and
       the icons miss their shared layers. Asked even among several,
       once nothing else stops it; Cancel is not a failure. */
    if (e->kind == EXP_DRAWER && IsSharedDrawer(e->rel) && !same)
    {
        char text[200];
        int users = SharedUsers(NULL, NULL);

        snprintf(text, sizeof(text), "This is the shared drawer. Moved or renamed it is\n"
            "an ordinary drawer, and %ld icon(s) that use its\nshared layers show them as missing.", (long)users);
        if (Ask(MainWindow(), "%s", "Go ahead|Cancel", text) == 0)
        {
            m_movecancel = TRUE;
            return FALSE;
        }
    }
    /* The tabs, before the files move (InProject looks at the disk). */
    /* logo.png's icon (an icon entry) leaves logo.png's image tab alone. */
    for (i = 0; i < m_numdocs; i++)
    {
        p = i == m_curdoc ? m_proj : m_docs[i].proj;
        tab[i] = !(e->kind == EXP_ICON && p->IsImage()) && InProject(p, tabrel[i], sizeof(tabrel[i]));
    }
    for (i = first; i < last; i++)
        if (has[i] && !IDOS->Rename(from[i], to[i]))
        {
            for (k = first; k < i; k++)
                if (has[k])
                    IDOS->Rename(to[k], from[k]);
            Say(rebuild, "Could not rename\n%s", "OK", from[i]);
            return FALSE;
        }
    for (i = 0; i < m_numdocs; i++)
    {
        if (!tab[i])
            continue;
        p = i == m_curdoc ? m_proj : m_docs[i].proj;
        if (e->kind != EXP_DRAWER && strcasecmp(tabrel[i], e->rel) == 0)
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
    if (e->kind == EXP_DRAWER)
        DrawerMoved(e->rel, newrel);
    if (e->kind != EXP_ICON)
        MovePicSettings(e->rel, newrel, e->kind == EXP_DRAWER);
    /* A shared layer (or a drawer of them) renamed or moved in the shared
       drawer: the icons that use it follow; moved out: they miss it; one
       moved in: icons that missed it show it. */
    if (e->kind == EXP_ICON && InShared(e->rel))
    {
        if (InShared(newrel))
            SharedUsers(SharedName(e->rel), SharedName(newrel));
        else
            SharedSaved(SharedName(e->rel));
    }
    else if (e->kind == EXP_ICON && InShared(newrel))
        SharedSaved(SharedName(newrel));
    else if (e->kind == EXP_DRAWER && InShared(e->rel))
    {
        char pre[EXP_RELLEN], newpre[EXP_RELLEN];

        SharedPrefix(e->rel, pre, sizeof(pre));
        if (InShared(newrel))
        {
            SharedPrefix(newrel, newpre, sizeof(newpre));
            SharedUsers(pre, newpre);
        }
        else
            SharedSaved(NULL);
    }
    /* The shared drawer gone, or a drawer that becomes it. */
    if (e->kind == EXP_DRAWER && !same && (IsSharedDrawer(e->rel) || IsSharedDrawer(newrel)))
        SharedSaved(NULL);
    UpdateTabs();
    SetTitle();
    if (rebuild)
        BuildExplorer(newrel, e->kind);
    return TRUE;
}

/* Moves entries (copies, none inside another) into the drawer dirrel; the
   tree is built again once, with those that moved selected. */
void CGUI :: MoveEntries(struct ExpEntry *list, int n, const char *dirrel)
{
    char (*moved)[EXP_RELLEN], dir[EXP_RELLEN], firstfail[EXP_RELLEN];
    uint8 *kinds;
    int i, m = 0, failed = 0;

    n = SkipPictureIcons(list, n);
    if (n == 1)
    {
        MoveEntry(&list[0], dirrel, RelName(list[0].rel));
        return;
    }
    moved = (char (*)[EXP_RELLEN])malloc(n * EXP_RELLEN);
    kinds = (uint8 *)malloc(n);
    if (moved == NULL || kinds == NULL)
    {
        free(moved);
        free(kinds);
        return;
    }
    for (i = 0; i < n; i++)
    {
        RelParent(list[i].rel, dir, sizeof(dir));
        if (strcasecmp(dir, dirrel) == 0)
            continue;       /* there already */
        m_movecancel = FALSE;
        if (MoveEntry(&list[i], dirrel, RelName(list[i].rel), FALSE))
        {
            kinds[m] = (uint8)list[i].kind;
            RelJoin(dirrel, RelName(list[i].rel), moved[m++], EXP_RELLEN);
        }
        else if (m_movecancel)
            continue;
        else if (failed++ == 0)
            snprintf(firstfail, sizeof(firstfail), "%s", list[i].rel);
    }
    SelectMoved(moved, kinds, m);
    free(kinds);
    if (failed == 1)
        Ask(MainWindow(), "%s\ncould not be moved: something of that name\nis there already, or it could not be renamed.", "OK", (APTR)firstfail);
    else if (failed > 1)
        Ask(MainWindow(), "%ld entries could not be moved: something of\nthe same name is there already, or they could\nnot be renamed.", "OK", (APTR)(long)failed);
    free(moved);
}

void CGUI :: ExpRename(struct ExpEntry *e)
{
    char name[NAMELEN], dir[EXP_RELLEN], text[NAMELEN + 24];

    snprintf(name, sizeof(name), "%s", RelName(e->rel));
    snprintf(text, sizeof(text), "New name for %s:",
        e->kind == EXP_DRAWER && IsSharedDrawer(e->rel) ? SHARED_LABEL : RelName(e->rel));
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

void CGUI :: ExpMove(struct ExpEntry *list, int n)
{
    char dir[EXP_RELLEN], to[EXP_RELLEN], title[NAMELEN + 16];
    int i;

    RelParent(list[0].rel, dir, sizeof(dir));
    if (n == 1)
        snprintf(title, sizeof(title), "Move %s to",
            list[0].kind == EXP_DRAWER && IsSharedDrawer(list[0].rel) ? SHARED_LABEL : RelName(list[0].rel));
    else
        snprintf(title, sizeof(title), "Move %ld entries to", (long)n);
    if (!PickDrawer(title, dir, to, sizeof(to)) || (n == 1 && strcasecmp(to, dir) == 0))
        return;
    for (i = 0; n > 1 && i < n; i++)
    {
        size_t rl = strlen(list[i].rel);

        if (list[i].kind == EXP_DRAWER && (strcasecmp(to, list[i].rel) == 0 ||
            (strncasecmp(to, list[i].rel, rl) == 0 && to[rl] == '/')))
        {
            Ask(MainWindow(), "A drawer cannot go into itself\nor into one of its own drawers.", "OK", NULL);
            return;
        }
    }
    MoveEntries(list, n, to);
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
BOOL DeleteTree(const char *path, int depth)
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

/* Whether the tab's file is the entry, or in it (a drawer). An icon
   entry is not its picture's image tab. */
static BOOL TabIn(const char *tabrel, const struct ExpEntry *e, BOOL image)
{
    size_t rl = strlen(e->rel);

    if (e->kind == EXP_ICON && image)
        return FALSE;
    /* A drawer: what is in it, not the icon of its name beside it. */
    if (e->kind == EXP_DRAWER)
        return strncasecmp(tabrel, e->rel, rl) == 0 && tabrel[rl] == '/';
    return strcasecmp(tabrel, e->rel) == 0;
}

/* Delete...: always asks, once for all the entries (copies, none inside
   another); open tabs of what goes are closed. */
void CGUI :: ExpDelete(struct ExpEntry *list, int n)
{
    char text[NAMELEN + 200], parts[3][1024], tabrel[EXP_RELLEN], dir[EXP_RELLEN];
    size_t l;
    int i, j, first, changed = 0, drawers = 0, failed = 0;
    int32 files = 0;
    BOOL affected[MAXDOCS], ok;
    struct ExpEntry *e = &list[0];

    n = SkipPictureIcons(list, n);
    for (j = 0; j < n; j++)
    {
        if (!ProjPath(list[j].rel, "", parts[0], sizeof(parts[0])))
            return;
        if (list[j].kind == EXP_DRAWER)
        {
            drawers++;
            files += CountFiles(parts[0], 0);
        }
    }
    for (i = 0; i < m_numdocs; i++)
    {
        affected[i] = FALSE;
        if (InProject(i == m_curdoc ? m_proj : m_docs[i].proj, tabrel, sizeof(tabrel)))
            for (j = 0; j < n && !affected[i]; j++)
                affected[i] = TabIn(tabrel, &list[j], (i == m_curdoc ? m_proj : m_docs[i].proj)->IsImage());
        if (affected[i] && (i == m_curdoc ? m_changed : m_docs[i].changed))
            changed++;
    }
    if (n > 1)
    {
        snprintf(text, sizeof(text), "Delete these %ld entries?", (long)n);
        if (drawers > 0)
        {
            l = strlen(text);
            snprintf(text + l, sizeof(text) - l, "\n%ld of them are drawers, with %ld file(s) in them.",
                (long)drawers, (long)files);
        }
    }
    else if (e->kind == EXP_DRAWER)
        snprintf(text, sizeof(text), "Delete the drawer \"%s\"\nwith the %ld file(s) in it?",
            IsSharedDrawer(e->rel) ? SHARED_LABEL : RelName(e->rel), (long)files);
    else if (e->kind == EXP_PICTURE)
    {
        ProjPath(e->rel, ".info", parts[1], sizeof(parts[1]));
        ProjPath(e->rel, LAYERS_SUFFIX, parts[2], sizeof(parts[2]));
        snprintf(text, sizeof(text), "Delete the picture \"%s\"%s?", RelName(e->rel),
            Exists(parts[1]) || Exists(parts[2]) ? " and its icon" : "");
    }
    else
        snprintf(text, sizeof(text), "Delete the icon \"%s\"?", RelName(e->rel));
    /* Shared layers: the icons that use them will miss them. */
    {
        int users = 0;
        BOOL dirs = FALSE;

        for (j = 0; j < n; j++)
            if (list[j].kind == EXP_ICON && InShared(list[j].rel))
                users += SharedUsers(SharedName(list[j].rel), NULL);
            else if (list[j].kind == EXP_DRAWER && InShared(list[j].rel))
            {
                char pre[EXP_RELLEN];

                SharedPrefix(list[j].rel, pre, sizeof(pre));
                users += SharedUsers(pre, NULL);
                dirs = TRUE;
            }
        if (users > 0)
        {
            l = strlen(text);
            snprintf(text + l, sizeof(text) - l, "\n%ld icon(s) use %s; they will show %s as missing.",
                (long)users, n > 1 ? "these shared layers" : dirs ? "the shared layers in it" : "this shared layer",
                n > 1 || dirs ? "them" : "it");
        }
        /* The shared drawer itself: every shared layer goes. */
        for (j = 0; j < n; j++)
            if (list[j].kind == EXP_DRAWER && IsSharedDrawer(list[j].rel) &&
                (users = SharedUsers(NULL, NULL)) > 0)
            {
                l = strlen(text);
                snprintf(text + l, sizeof(text) - l, "\nIt is the shared drawer: %ld icon(s) use its\n"
                    "shared layers and will show them as missing.", (long)users);
            }
    }
    if (changed > 0)
    {
        l = strlen(text);
        if (n > 1)
            snprintf(text + l, sizeof(text) - l, "\n%ld of the open icons have changes that are not saved.", (long)changed);
        else if (e->kind == EXP_DRAWER)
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
    for (j = 0; j < n; j++)
    {
        e = &list[j];
        first = e->kind == EXP_ICON ? 1 : 0;
        ok = TRUE;
        /* A drawer goes alone: the icon of its name (.info, .iced) is an
           entry of its own in the tree and stays. */
        for (i = first; i < (e->kind == EXP_DRAWER ? 1 : 3); i++)
        {
            if (!ProjPath(e->rel, entryparts[i], parts[i], sizeof(parts[i])))
            {
                ok = FALSE;
                continue;
            }
            if (!Exists(parts[i]))
                continue;
            if (i == 0 && e->kind == EXP_DRAWER ? !DeleteTree(parts[i], 0) : !IDOS->Delete(parts[i]))
                ok = FALSE;
        }
        if (e->kind != EXP_ICON && !Exists(parts[0]))      /* gone indeed */
            DeletePicSettings(e->rel, e->kind == EXP_DRAWER);
        if (!ok && failed++ == 0)
            snprintf(tabrel, sizeof(tabrel), "%s", e->rel);
    }
    /* The shared drawer itself deleted: all shared layers are missing. */
    for (j = 0; j < n; j++)
        if (list[j].kind == EXP_ICON && InShared(list[j].rel))
            SharedSaved(SharedName(list[j].rel));
        else if (list[j].kind == EXP_DRAWER && InSharedTree(list[j].rel))
            SharedSaved(NULL);
    if (failed == 1)
        Ask(MainWindow(), "Not everything of\n%s\ncould be deleted.", "OK", (APTR)tabrel);
    else if (failed > 1)
        Ask(MainWindow(), "Not everything of %ld entries\ncould be deleted.", "OK", (APTR)(long)failed);
    UpdateTabs();
    RelParent(list[0].rel, dir, sizeof(dir));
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
    char base[1024], info[1024], iced[1024], shared[1024];
    CProject *p;
    BOOL ok, own = FALSE;
    int i, m;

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
    }
    else
    {
        p = new CProject;
        if (p->LoadProject(iced, SharedDir(shared, sizeof(shared)) ? shared : NULL) != SUCCESS)
        {
            delete p;
            Ask(MainWindow(), "Could not open\n%s", "OK", iced);
            return FALSE;
        }
        own = TRUE;
    }
    /* A shared layer that is missing would be left out. */
    if ((m = p->FirstMissing()) >= 0 &&
        Ask(MainWindow(), "\"%s\" is missing. Export anyway?", "Export|Cancel", p->GetLayer(m)->shared) == 0)
        ok = FALSE;
    else if (!(ok = p->SaveIcon(base) != 0))
        Ask(MainWindow(), "Could not export the icon\n%s", "OK", info);
    if (own)
    {
        FreeLayersUndo(p);
        p->FreeIcon();
        delete p;
    }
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
        BOOL fits = RelJoin(dir, name, rel, sizeof(rel));

        if (fits && GoodName(name) && !IconExists(rel))
            break;
        if (!AskName("Add to project", !fits ? "The name is too long in this drawer.\nName of the icon in the project:" :
                GoodName(name) ? "There is something of that name there already.\nName of the icon in the project:" :
                "Name of the icon in the project:", name, sizeof(name), NULL, NULL))
            return;
        IconName(name);
    }
    /* Into the shared drawer: a shared layer, so one layer of its own. */
    if (InShared(rel))
    {
        if (m_proj->GetNumLayers() != 1 || m_proj->HasShared())
        {
            Ask(MainWindow(), "A shared layer must have only one defined layer", "OK", NULL);
            return;
        }
        if (!SharedFits(rel, NULL, MainWindow()))
            return;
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
    if (InShared(rel))
        SharedSaved(SharedName(rel));       /* icons that missed it show it now */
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
    /* A shared layer: the icons that use it show it changed too. */
    if (iced && InShared(rel))
    {
        ThumbsSharedChanged();
        for (e = m_expentries; e != NULL; e = e->next)
            if (e->node != NULL && e->kind == EXP_ICON && e->hasiced && m_expgad != NULL &&
                strcasecmp(e->rel, rel) != 0)
            {
                Object *img = EntryThumb(e);

                if (img != e->node->tn_Image)
                    TreeSetNode((Object *)m_expgad, MainWindow(), e->node,
                        TRNA_Image, img, TAG_DONE);
            }
    }
    /* The entry had the file just written: only its image is new. */
    for (e = m_expentries; e != NULL; e = e->next)
        if (e->node != NULL && e->kind == EXP_ICON && strcasecmp(e->rel, rel) == 0)
        {
            if (iced ? e->hasiced : e->hasinfo)
            {
                uint32 color, style;
                int32 pen;

                EntryMark(e, &color, &style, &pen);
                if (m_expgad != NULL)
                    TreeSetNode((Object *)m_expgad, MainWindow(), e->node,
                        TRNA_Image, EntryThumb(e, TRUE),
                        TRNA_Color, color,
                        TRNA_Style, style,
                        TRNA_Pen, pen, TAG_DONE);
                return;
            }
            break;
        }
    BuildExplorer(rel, EXP_ICON);
}

/* ---- The window with and without the explorer ------------------------- */

void CGUI :: StoreExplorerWidth()
{
    /* What the tree shows goes too: the window may be built again. */
    KeepExplorerState();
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
    /* No context-menu hook may reach the tree or the previews while
       they go. */
    m_expgad = NULL;
    m_previewgad[0] = m_previewgad[1] = NULL;
    if (m_win != NULL)
    {
        IExec->ObtainSemaphore(&m_expsem);
        IIntuition->DisposeObject(m_win);
        IExec->ReleaseSemaphore(&m_expsem);
    }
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

/* The explorer is there while a project is open. Opening one puts it in
   the window as it is (AddExplorer); closing one builds the window again
   (after the input, as it closes the window). */
BOOL CGUI :: SyncExplorer()
{
    if (m_win == NULL || ((m_projfile[0] != '\0') == m_hasexplorer && !m_expfresh))
        return TRUE;
    if (m_projfile[0] != '\0' && AddExplorer())
        return TRUE;
    return ReopenWindow();
}

/* A project opened: the explorer at the window's left with the project's
   width, or the one there filled anew; the window stays (no flicker).
   FALSE: it could not be done here. */
BOOL CGUI :: AddExplorer()
{
    struct Window *win = MainWindow();
    int32 pct = (m_expshare + 5) / 10;

    if (win == NULL || m_bodygad == NULL || m_rootgad == NULL || m_expwork == NULL)
        return FALSE;
    if (pct < 5)
        pct = 5;
    if (pct > 60)
        pct = 60;
    CancelStroke();
    EndPolygon();
    m_bpvalid = FALSE;
    if (m_hasexplorer)
    {
        if (m_expgad == NULL)
            return FALSE;
        /* SetAttrs, not SetGadgetAttrs: a layout in an open window is
           not to be changed while it may render (a deadlock); the
           WM_RETHINK below lays it out and draws it. */
        IIntuition->SetAttrs(m_bodygad,
            LAYOUT_ModifyChild, m_expgad,
            CHILD_WeightedWidth, pct,
            LAYOUT_ModifyChild, m_expwork,
            CHILD_WeightedWidth, 100 - pct,
        TAG_DONE);
        FillExplorer(win);
    }
    else
    {
        Object *tree;

        /* Added at the head of the group: the bar, then the tree before
           it. */
        if ((tree = CreateExplorer()) == NULL)
            return FALSE;
        IIntuition->SetAttrs(m_bodygad,
            LAYOUT_Inverted, TRUE,
            LAYOUT_WeightBar, TRUE,
            LAYOUT_AddChild, tree,
            CHILD_WeightedWidth, pct,
            CHILD_MinWidth, 60,
            LAYOUT_ModifyChild, m_expwork,
            CHILD_WeightedWidth, 100 - pct,
            LAYOUT_Inverted, FALSE,
        TAG_DONE);
        m_hasexplorer = TRUE;
    }
    m_expfresh = FALSE;
    /* Also the window's smallest size, with the explorer in it. */
    IIntuition->IDoMethod(m_win, WM_RETHINK);
    ShowDoc();
    return TRUE;
}

static ULONG ctxfunc(struct Hook *hook, struct Window *win, struct ContextMenuMsg *msg)
{
    if (msg->State == CM_QUERY)
        ((CGUI *)hook->h_Data)->ContextQuery(win, msg);
    return 0;
}

struct Hook ctxhook = {{NULL, NULL}, (HOOKFUNC)ctxfunc, NULL, NULL};

/* ---- Copy, cut and paste of entries --------------------------------- */

BOOL CGUI :: ExplorerHasFocus()
{
    return m_expfocus && m_expgad != NULL && m_hasexplorer && m_projfile[0] != '\0';
}

/* Keys go to the explorer or the view; Cut, Copy and Paste in the Edit
   menu follow. */
void CGUI :: SetExpFocus(BOOL on)
{
    if (on == m_expfocus)
        return;
    m_expfocus = on;
    UpdateEditMenu();
}

/* Entries to paste, of the open project. */
BOOL CGUI :: ExpClipValid()
{
    return m_expclipn > 0 && m_projfile[0] != '\0' && strcmp(m_expclipproj, m_projfile) == 0;
}

/* Paste in the Edit menu and in the explorer's menus, and the cut
   entries' marks (set quietly, then the tree is drawn once). */
void CGUI :: ExpClipChanged()
{
    BOOL off = !ExpClipValid();
    int quiet = 0;          /* 1: made quiet here, 2: quiet already */
    struct Window *win = MainWindow();

    if (m_expgad != NULL)
        for (struct ExpEntry *e = m_expentries; e != NULL; e = e->next)
            if (e->node != NULL && EntryCut(e) != (e->node->tn_Pen == DISABLEDTEXTPEN))
            {
                uint32 color, style;
                int32 pen;

                if (!quiet)
                {
                    uint32 was = 0;

                    /* Already quiet: the caller draws it. */
                    IIntuition->GetAttr(TREEA_Quiet, (Object *)m_expgad, &was);
                    if (was)
                        quiet = 2;
                    else
                    {
                        IIntuition->SetGadgetAttrs(m_expgad, win, NULL, TREEA_Quiet, TRUE, TAG_DONE);
                        quiet = 1;
                    }
                }
                EntryMark(e, &color, &style, &pen);
                TreeSetNode((Object *)m_expgad, win, e->node,
                    TRNA_Color, color,
                    TRNA_Style, style,
                    TRNA_Pen, pen, TAG_DONE);
            }
    if (quiet == 1)
        IIntuition->SetGadgetAttrs(m_expgad, win, NULL, TREEA_Quiet, FALSE, TAG_DONE);

    for (int i = 0; i < CTXM_NUM; i++)
    {
        Object *item = m_ctxmenu[i] == NULL ? NULL :
            (Object *)IIntuition->IDoMethod(m_ctxmenu[i], MM_FINDID, 0, CTX_PASTE);

        if (item != NULL)
            IIntuition->SetAttrs(item, MA_Disabled, off, TAG_DONE);
    }
    UpdateEditMenu();
}

/* Amiga+X, C, V (what: 0, 1, 2) while the explorer has the focus: on the
   selected entries, pasting into the selected drawer (or the drawer of
   the selected entry; none selected: the project's drawer). FALSE: the
   explorer does not have the focus. */
BOOL CGUI :: ExplorerEdit(int what)
{
    struct ExpEntry *e;

    if (!ExplorerHasFocus())
        return FALSE;
    m_typelen = 0;
    e = KeyEntry();
    if (what == 2)
        ExpPaste(e);
    else if (e != NULL)
        ExpClipboard(e, what == 0);
    return TRUE;
}

/* Copy or Cut: the entries (the selection with e in it, else e alone)
   are kept to paste. Nothing on disk changes until Paste. */
void CGUI :: ExpClipboard(struct ExpEntry *e, BOOL cut)
{
    struct ExpEntry *list;
    char (*rels)[EXP_RELLEN];
    uint8 *kinds;
    int i, j, n;

    if ((n = CollectEntries(e, &list)) <= 0)
        return;
    n = SkipPictureIcons(list, n);
    rels = (char (*)[EXP_RELLEN])malloc(n * EXP_RELLEN);
    kinds = (uint8 *)malloc(n);
    if (rels == NULL || kinds == NULL)
    {
        free(rels);
        free(kinds);
        free(list);
        return;
    }
    for (i = j = 0; i < n; i++)
    {
        strcpy(rels[j], list[i].rel);
        kinds[j++] = list[i].kind;
    }
    free(list);
    free(m_expclip);
    free(m_expclipkind);
    m_expclip = rels;
    m_expclipkind = kinds;
    m_expclipn = j;
    m_expclipcut = cut;
    snprintf(m_expclipproj, sizeof(m_expclipproj), "%s", m_projfile);
    /* Cut: the selection goes, so the entries show greyed at once (a
       selected name keeps the selection's colours). */
    if (cut && m_expgad != NULL)
        TreeSelect((Object *)m_expgad, MainWindow(), NULL, TREESEL_CLEAR);
    ExpClipChanged();
}

/* Copies a file. */
static BOOL CopyFile(const char *from, const char *to)
{
    BPTR in, out;
    uint8 *buf;
    int32 n;
    BOOL ok = TRUE;

    if ((buf = (uint8 *)malloc(32768)) == NULL)
        return FALSE;
    if ((in = IDOS->Open(from, MODE_OLDFILE)) == ZERO)
    {
        free(buf);
        return FALSE;
    }
    if ((out = IDOS->Open(to, MODE_NEWFILE)) == ZERO)
    {
        IDOS->Close(in);
        free(buf);
        return FALSE;
    }
    while ((n = IDOS->Read(in, buf, 32768)) > 0)
        if (IDOS->Write(out, buf, n) != n)
        {
            ok = FALSE;
            break;
        }
    if (n < 0)
        ok = FALSE;
    IDOS->Close(in);
    if (!IDOS->Close(out))
        ok = FALSE;
    free(buf);
    if (!ok)
        IDOS->Delete(to);
    else
    {
        /* Its date and comment as they were: an exported icon copied
           stays exported (its .info not older than its .iced). Not its
           protection: a copy is the user's to change and delete. */
        struct ExamineData *ed = IDOS->ExamineObjectTags(EX_StringNameInput, from, TAG_END);

        if (ed != NULL)
        {
            IDOS->SetDate(to, &ed->Date);
            if (ed->Comment != NULL && ed->Comment[0] != '\0')
                IDOS->SetComment(to, ed->Comment);
            IDOS->FreeDosObject(DOS_EXAMINEDATA, ed);
        }
    }
    return ok;
}

/* Copies a drawer with everything in it (to: a new drawer). */
static BOOL CopyTree(const char *from, const char *to, int depth)
{
    APTR ctx;
    struct ExamineData *ed;
    char src[1024], dst[1024];
    BPTR lock;
    BOOL ok = TRUE;

    if (depth > 32 || (lock = IDOS->CreateDir(to)) == ZERO)
        return FALSE;
    IDOS->UnLock(lock);
    if ((ctx = IDOS->ObtainDirContextTags(EX_StringNameInput, from,
            EX_DataFields, EXF_NAME | EXF_TYPE, TAG_DONE)) == NULL)
        return FALSE;
    while (ok && (ed = IDOS->ExamineDir(ctx)) != NULL)
    {
        snprintf(src, sizeof(src), "%s", from);
        snprintf(dst, sizeof(dst), "%s", to);
        if (!IDOS->AddPart(src, ed->Name, sizeof(src)) || !IDOS->AddPart(dst, ed->Name, sizeof(dst)))
            ok = FALSE;
        else if (EXD_IS_DIRECTORY(ed))
        {
            if (!EXD_IS_LINK(ed))
                ok = CopyTree(src, dst, depth + 1);
        }
        else
            ok = CopyFile(src, dst);
    }
    IDOS->ReleaseDirContext(ctx);
    return ok;
}

/* Copies an entry with everything that belongs to it into the drawer
   dirrel; newrel: the copy. Where the name is taken (the same drawer):
   name_copy, name_copy2, ... (a picture: logo_copy.png). Into the shared
   drawer: icons only, as a new shared layer. FALSE when it cannot: said
   already when loud. */
BOOL CGUI :: CopyEntry(const struct ExpEntry *e, const char *dirrel, char *newrel, BOOL loud)
{
    char name[NAMELEN], from[1024], to[3][1024], path[1024];
    /* A copy of the shared drawer is an ordinary drawer, "Shared". */
    const char *base = e->kind == EXP_DRAWER && IsSharedDrawer(e->rel) ? SHARED_LABEL : RelName(e->rel), *ext = "";
    size_t rl = strlen(e->rel), stem;
    BOOL has[3], toshared = InSharedTree(dirrel), sh;
    int i, k, first = e->kind == EXP_ICON ? 1 : 0;

    if (e->kind == EXP_DRAWER && (strcasecmp(dirrel, e->rel) == 0 ||
        (strncasecmp(dirrel, e->rel, rl) == 0 && dirrel[rl] == '/')))
    {
        Say(loud, "A drawer cannot be copied into itself\nor into one of its own drawers.", "OK", NULL);
        return FALSE;
    }
    /* Into the shared drawer: icons, and copies of its own drawers. */
    if (toshared && e->kind != EXP_ICON && !(e->kind == EXP_DRAWER && InShared(e->rel)))
    {
        Say(loud, "Only icons can be shared layers.\n"
            "Drawers for them are made in the shared drawer.", "OK", NULL);
        return FALSE;
    }
    if (toshared && e->hasiced &&
        (!ProjPath(e->rel, LAYERS_SUFFIX, path, sizeof(path)) || CProject::IcedLayers(path, &sh) != 1 || sh))
    {
        Say(loud, "A shared layer must have only one defined layer", "OK", NULL);
        return FALSE;
    }
    /* A free name. */
    stem = strlen(base);
    if (e->kind == EXP_PICTURE && (ext = strrchr(base, '.')) != NULL && ext != base)
        stem = ext - base;
    else
        ext = "";
    snprintf(name, sizeof(name), "%s", base);
    if (!RelJoin(dirrel, name, newrel, EXP_RELLEN))
    {
        Say(loud, "%s\nwould have too long a name there.", "OK", (APTR)name);
        return FALSE;
    }
    for (k = 1; IconExists(newrel); k++)
    {
        char sfx[16];
        /* Room for the ending, and for ".info" after it. */
        size_t room = NAMELEN - 1 - 5 - strlen(ext), st = stem;

        if (k > 999 || strlen(ext) > 16)
        {
            Say(loud, "No free name for a copy of\n%s", "OK", (APTR)base);
            return FALSE;
        }
        snprintf(sfx, sizeof(sfx), k == 1 ? "_copy" : "_copy%ld", (long)k);
        if (st + strlen(sfx) > room)
            st = room - strlen(sfx);
        snprintf(name, sizeof(name), "%.*s%s%s", (int)st, base, sfx, ext);
        if (!RelJoin(dirrel, name, newrel, EXP_RELLEN))
        {
            Say(loud, "%s\nwould have too long a name there.", "OK", (APTR)name);
            return FALSE;
        }
    }
    if (toshared && !SharedFits(newrel, e->kind == EXP_DRAWER &&
        ProjPath(e->rel, "", path, sizeof(path)) ? path : NULL, loud ? MainWindow() : NULL))
        return FALSE;
    /* An icon with only a .info: it becomes a shared layer. */
    if (toshared && e->kind == EXP_ICON && !e->hasiced)
    {
        if (!ProjPath(e->rel, ".info", path, sizeof(path)) || !MakeSharedFrom(path, SharedName(newrel)))
            return FALSE;
        SharedSaved(SharedName(newrel));
        return TRUE;
    }
    /* A drawer is copied alone, as it moves (MoveEntry). */
    for (i = first; i < (e->kind == EXP_DRAWER ? 1 : 3); i++)
    {
        if (!ProjPath(e->rel, entryparts[i], from, sizeof(from)) ||
            !ProjPath(newrel, entryparts[i], to[i], sizeof(to[i])))
            return FALSE;
        has[i] = FALSE;
        if (!Exists(from))
            continue;
        if (i == 0 && e->kind == EXP_DRAWER ? !CopyTree(from, to[i], 0) : !CopyFile(from, to[i]))
        {
            if (i == 0 && e->kind == EXP_DRAWER)
                DeleteTree(to[i], 0);
            for (k = first; k < i; k++)
                if (has[k])
                {
                    if (k == 0 && e->kind == EXP_DRAWER)
                        DeleteTree(to[k], 0);
                    else
                        IDOS->Delete(to[k]);
                }
            Say(loud, "Could not copy\n%s", "OK", from);
            return FALSE;
        }
        has[i] = TRUE;
    }
    if (e->kind != EXP_ICON)
        CopyPicSettings(e->rel, newrel, e->kind == EXP_DRAWER);
    if (toshared)
        SharedSaved(e->kind == EXP_ICON ? SharedName(newrel) : NULL);
    /* A drawer that becomes the shared drawer: the icons read it. */
    if (e->kind == EXP_DRAWER && IsSharedDrawer(newrel))
        SharedSaved(NULL);
    return TRUE;
}

/* Paste: the entries copied go (cut: move) into the drawer at is, or the
   drawer at is in (at NULL: the project's drawer). The pasted entries
   are selected. After Cut the entries are pasted once. */
void CGUI :: ExpPaste(const struct ExpEntry *at)
{
    char dir[EXP_RELLEN], path[1024], (*done)[EXP_RELLEN], firstfail[EXP_RELLEN] = "";
    uint8 *donekinds;
    struct ExpEntry *list;
    int i, n = 0, m = 0, failed = 0;

    if (!ExpClipValid())
        return;
    if (at == NULL)
        dir[0] = '\0';
    else if (at->kind == EXP_DRAWER)
    {
        snprintf(dir, sizeof(dir), "%s", at->rel);
        /* A copied drawer that is still selected: the copy goes beside
           it. */
        for (i = 0; !m_expclipcut && i < m_expclipn; i++)
            if (strcasecmp(m_expclip[i], at->rel) == 0)
            {
                RelParent(at->rel, dir, sizeof(dir));
                break;
            }
    }
    else
        RelParent(at->rel, dir, sizeof(dir));
    if ((list = (struct ExpEntry *)calloc(m_expclipn, sizeof(*list))) == NULL)
        return;
    /* What is still there of them (the disk may have changed). */
    for (i = 0; i < m_expclipn; i++)
    {
        struct ExpEntry *x = &list[n];

        strcpy(x->rel, m_expclip[i]);
        x->kind = m_expclipkind[i];
        if (x->kind == EXP_ICON)
        {
            x->hasinfo = ProjPath(x->rel, ".info", path, sizeof(path)) && Exists(path);
            x->hasiced = ProjPath(x->rel, LAYERS_SUFFIX, path, sizeof(path)) && Exists(path);
            if (x->hasinfo || x->hasiced)
                n++;
        }
        else if (ProjPath(x->rel, "", path, sizeof(path)) && Exists(path))
            n++;
    }
    if (n == 0)
    {
        Ask(MainWindow(), "What was copied is not there any more.", "OK", NULL);
        free(list);
        return;
    }
    if (m_expclipcut)
    {
        for (i = 0; i < n; i++)
        {
            size_t rl = strlen(list[i].rel);

            if (list[i].kind == EXP_DRAWER && (strcasecmp(dir, list[i].rel) == 0 ||
                (strncasecmp(dir, list[i].rel, rl) == 0 && dir[rl] == '/')))
            {
                Ask(MainWindow(), "A drawer cannot go into itself\nor into one of its own drawers.", "OK", NULL);
                free(list);
                return;
            }
        }
        MoveEntries(list, n, dir);
        /* Moved once: what moved leaves the clipboard; what could not
           (refused, or Cancel) stays in it. */
        for (i = n = 0; i < m_expclipn; i++)
        {
            BOOL there;

            if (m_expclipkind[i] == EXP_ICON)
                there = (ProjPath(m_expclip[i], ".info", path, sizeof(path)) && Exists(path)) ||
                    (ProjPath(m_expclip[i], LAYERS_SUFFIX, path, sizeof(path)) && Exists(path));
            else
                there = ProjPath(m_expclip[i], "", path, sizeof(path)) && Exists(path);
            if (there)
            {
                memmove(m_expclip[n], m_expclip[i], EXP_RELLEN);
                m_expclipkind[n++] = m_expclipkind[i];
            }
        }
        m_expclipn = n;
        free(list);
        ExpClipChanged();
        return;
    }
    done = (char (*)[EXP_RELLEN])malloc(n * EXP_RELLEN);
    donekinds = (uint8 *)malloc(n);
    if (done == NULL || donekinds == NULL)
    {
        free(done);
        free(donekinds);
        free(list);
        return;
    }
    for (i = 0; i < n; i++)
        if (CopyEntry(&list[i], dir, done[m], n == 1))
            donekinds[m++] = (uint8)list[i].kind;
        else if (failed++ == 0)
            snprintf(firstfail, sizeof(firstfail), "%s", list[i].rel);
    if (m > 0)
        SelectMoved(done, donekinds, m);
    if (n > 1 && failed == 1)
        Ask(MainWindow(), "%s\ncould not be copied.", "OK", (APTR)firstfail);
    else if (n > 1 && failed > 1)
        Ask(MainWindow(), "%ld entries could not be copied.", "OK", (APTR)(long)failed);
    free(done);
    free(donekinds);
    free(list);
}
