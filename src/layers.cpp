/* Layers: the Layers panel (Add, Remove, Merge, Rename, Move up/down and
   the list) and project files, which keep the layers. The current
   layer's images are the project's own bitmaps and its undo is in CGUI,
   so painting, undo and the effects work on the current layer only. */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <libraries/Picasso96.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/Picasso96API.h>
#include <proto/listbrowser.h>
#include <proto/requester.h>
#include <gadgets/listbrowser.h>
#include <classes/requester.h>
#include <classes/popupmenu.h>
#include <interfaces/popupmenu.h>
#include "gui.h"
#include "project.h"
#include "workspace.h"

#define SIZE 256

extern char defname[];
char *RequestLayersFile(struct Window *parentwin, char *drawer, const char *initial);
static char projdrawer[1024] = "";

/* Frees the undo of a layer that is not the current one. */
static void FreeLayerUndo(struct IconLayer *l)
{
    struct Node *node;
    int s;

    for (s = 0; s < 2; s++)
    {
        while ((node = IExec->RemHead(&l->undo[s])) != NULL)
            FreeOperation(node);
        if (l->undobm[s] != NULL)
            IGraphics->FreeBitMap(l->undobm[s]);
        l->undobm[s] = NULL;
        l->currentop[s] = NULL;
    }
}

/* Frees the undo of all layers but the current one (before FreeIcon). */
void FreeLayersUndo(CProject *proj)
{
    int i;

    for (i = 0; i < proj->GetNumLayers(); i++)
        if (i != proj->GetCurLayer())
            FreeLayerUndo(proj->GetLayer(i));
}

/* A new icon has one layer; a loaded project's other layers get their
   undo (it starts at the layer as it is). */
void CGUI :: SetupLayers()
{
    int i, s;

    m_proj->InitLayers();
    for (i = 0; i < m_proj->GetNumLayers(); i++)
    {
        struct IconLayer *l = m_proj->GetLayer(i);

        if (i == m_proj->GetCurLayer())
            continue;
        for (s = 0; s < 2; s++)
            if (l->undobm[s] == NULL &&
                (l->undobm[s] = AllocARGB(SIZE, SIZE)) != NULL)
                IGraphics->BltBitMap(l->bm[s], 0, 0, l->undobm[s], 0, 0, SIZE, SIZE, 0xC0, 0xFF, NULL);
    }
}

/* Makes layer i the current one; its undo comes with it. */
void CGUI :: SelectLayer(int i)
{
    struct IconLayer *l;
    int cur, s;

    if (m_proj == NULL || i < 0 || i >= m_proj->GetNumLayers() || i == m_proj->GetCurLayer())
        return;
    CancelStroke();
    EndPolygon();
    if (m_alphamode)
        CopyAlphaToARGB();
    cur = m_proj->GetCurLayer();
    l = m_proj->GetLayer(cur);
    for (s = 0; s < 2; s++)
    {
        l->undobm[s] = m_undobm[s];
        MoveList(&m_undobuffer[s], &l->undo[s]);
        l->currentop[s] = (struct Node *)m_currentop[s];
    }
    m_proj->SetCurLayer(i);
    l = m_proj->GetLayer(i);
    for (s = 0; s < 2; s++)
    {
        m_undobm[s] = l->undobm[s];
        MoveList(&l->undo[s], &m_undobuffer[s]);
        m_currentop[s] = (struct Operation *)l->currentop[s];
        l->undobm[s] = NULL;
        l->currentop[s] = NULL;
    }
    m_begin = FALSE;
    if (m_alphamode)
        CopyARGBToAlpha();
}

/* The image (all layers) and the previews are drawn again. */
void CGUI :: LayersChanged()
{
    UpdateLayerList();
    /* A shared layer is read-only here: the tools follow (Paste and
       Brush also need something copied). */
    UpdateGadgets();
    UpdateClipGadgets();
    ImageTools();
    Redraw();
    RedrawPreview();
}

/* ---- shared layers ------------------------------------------------------ */

/* The project's shared drawer; FALSE without a project. */
BOOL CGUI :: SharedDir(char *out, size_t size)
{
    return m_projfile[0] != '\0' && ProjPath(SHARED_DIR, "", out, size);
}

/* An entry in the shared drawer or a drawer in it: ".shared/foo". */
static BOOL SharedRel(const char *rel)
{
    size_t n = strlen(SHARED_DIR);

    return strncasecmp(rel, SHARED_DIR, n) == 0 && rel[n] == '/' && rel[n + 1] != '\0';
}

/* A tab that is a shared layer's own file: locked to one layer. */
BOOL CGUI :: IsSharedDoc(CProject *p)
{
    char rel[EXP_RELLEN];

    return p != NULL && !p->IsImage() && p->GetProjName()[0] != '\0' &&
        InProject(p, rel, sizeof(rel)) && SharedRel(rel);
}

/* The current layer is a shared one: nothing may change it here. */
BOOL CGUI :: SharedCurrentLayer()
{
    return m_proj != NULL && !m_proj->IsImage() && m_proj->GetNumLayers() > 0 &&
        m_proj->IsShared(m_proj->GetCurLayer());
}

/* The step that a held cursor key's move goes on with: the last one,
   when nothing else came after it. */
static struct Operation *heldop = NULL;

struct Operation *CGUI :: HeldStep(int mode)
{
    struct Operation *op = m_currentop[m_state];

    if (op == NULL || op != (struct Operation *)m_undobuffer[m_state].lh_Head || op->mode != OP_CHECKPOINT)
        return NULL;
    op = (struct Operation *)op->node.ln_Succ;
    return op->node.ln_Succ != NULL && op == heldop && op->mode == mode ? op : NULL;
}

/* A move of the current layer as an undo step (OP_MOVE, OP_PLACE):
   FALSE when out of memory. */
BOOL CGUI :: StoreMove(int mode, int dx, int dy)
{
    struct Operation *op;

    if ((op = (struct Operation *)IExec->AllocMem(sizeof(struct Operation), MEMF_CLEAR|MEMF_SHARED)) == NULL)
        return FALSE;
    op->mode = mode;
    op->startx = dx;
    op->starty = dy;
    FlushTop();
    IExec->AddHead(&m_undobuffer[m_state], (struct Node *)op);
    m_currentop[m_state] = op;
    StoreCheckpoint();
    heldop = op;
    return TRUE;
}

void CGUI :: MoveImage(int dx, int dy, BOOL held)
{
    struct Operation *op;
    struct Window *win;

    if (m_proj == NULL || m_proj->IsImage())
        return;
    if (!held)
    {
        CancelStroke();
        EndPolygon();
        heldop = NULL;
    }
    /* A polygon begun while the key is held: that is not moved. */
    else if (PolyTool() && m_begin)
        return;
    if (MoveShared(dx, dy, held) || MoveText(dx, dy, held))
        return;
    /* Further the same way (a key keeps its direction, Shift may come
       or go): the step's own move grows. */
    if (held)
    {
        if ((op = HeldStep(OP_MOVE)) == NULL || abs(op->startx + dx) >= 256 || abs(op->starty + dy) >= 256)
            return;
        op->startx += dx;
        op->starty += dy;
    }
    else if (!StoreMove(OP_MOVE, dx, dy))
    {
        IIntuition->DisplayBeep(NULL);
        return;
    }
    if (m_alphamode == 1)
        CopyAlphaToARGB();
    m_proj->MoveImage(m_state, dx, dy);
    MarkChanged();
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    IIntuition->DoGadgetMethod(m_spacegad, win, NULL, GM_RENDER, 0, 0, GREDRAW_UPDATE);
    RedrawPreview();
}

/* The current shared layer moved on the icon, and drawn there. */
void CGUI :: PlaceShared(int dx, int dy)
{
    struct IconLayer *l = m_proj->GetLayer(m_proj->GetCurLayer());
    char dir[1024];

    l->sharedx += dx;
    l->sharedy += dy;
    m_proj->ReloadShared(SharedDir(dir, sizeof(dir)) ? dir : NULL, l->shared);
    CopyARGBToAlpha();
}

/* The arrow buttons on a shared layer: it moves on the icon (its place
   is kept in the icon, not in the shared file). FALSE: not a shared
   layer. */
BOOL CGUI :: MoveShared(int dx, int dy, BOOL held)
{
    struct IconLayer *l;
    struct Operation *op;

    if (!SharedCurrentLayer())
        return FALSE;
    l = m_proj->GetLayer(m_proj->GetCurLayer());
    /* No further off than SIZE (a step back is always allowed). */
    if (abs(l->sharedx + dx) > SIZE && abs(l->sharedx + dx) > abs(l->sharedx))
        return TRUE;
    if (abs(l->sharedy + dy) > SIZE && abs(l->sharedy + dy) > abs(l->sharedy))
        return TRUE;
    if (held)
    {
        if ((op = HeldStep(OP_PLACE)) == NULL)
            return TRUE;
        op->startx += dx;
        op->starty += dy;
    }
    else if (!StoreMove(OP_PLACE, dx, dy))
    {
        IIntuition->DisplayBeep(NULL);
        return TRUE;
    }
    PlaceShared(dx, dy);
    MarkChanged();
    LayersChanged();
    return TRUE;
}

/* Says so when the current layer is shared (and TRUE): for what would
   change it. */
BOOL CGUI :: SharedNote()
{
    if (!SharedCurrentLayer())
        return FALSE;
    Ask(MainWindow(), "\"%s\" is a shared layer: it cannot be changed here.\n"
        "Open it with Edit in the Layers panel to change it, or\n"
        "right-click the layer list and choose Make local.\n"
        "Effects of its own in this icon: the Effects window.", "OK",
        m_proj->GetLayer(m_proj->GetCurLayer())->shared);
    return TRUE;
}

/* ---- text layers -------------------------------------------------------- */

BOOL CGUI :: TextCurrentLayer()
{
    return m_proj != NULL && !m_proj->IsImage() && m_proj->GetNumLayers() > 0 &&
        m_proj->IsText(m_proj->GetCurLayer(), m_state);
}

BOOL CGUI :: LockedCurrentLayer()
{
    return SharedCurrentLayer() || TextCurrentLayer();
}

BOOL CGUI :: LockedNote()
{
    if (SharedNote())
        return TRUE;
    if (!TextCurrentLayer())
        return FALSE;
    Ask(MainWindow(), "\"%s\" is a text layer: change it with the Text tool\n"
        "(click on it), or right-click the layer list and\n"
        "choose Make pixels to paint on it.", "OK",
        m_proj->GetLayer(m_proj->GetCurLayer())->name);
    return TRUE;
}

/* The arrow buttons on a text layer: its text moves by a pixel, in the
   image you edit, as an undo step. */
BOOL CGUI :: MoveText(int dx, int dy, BOOL held)
{
    struct TextParams t;
    struct Operation *op;
    int cur, err;

    if (!TextCurrentLayer())
        return FALSE;
    cur = m_proj->GetCurLayer();
    t = *m_proj->GetLayer(cur)->text[m_state];
    t.x += dx * 64;
    t.y += dy * 64;
    TextClamp(&t);
    if (held)
    {
        if ((op = HeldStep(OP_TEXT)) == NULL || op->textnew == NULL)
            return TRUE;
        /* Its text is replaced in place: that needs no memory. */
        m_proj->SetLayerText(cur, m_state, &t);
        if (m_proj->RenderText(cur, m_state) != 0)
        {
            m_proj->SetLayerText(cur, m_state, op->textnew);
            return TRUE;
        }
        *op->textnew = t;
        MarkChanged();
    }
    else
    {
        if ((err = StoreText(m_state, &t)) == 0)
            heldop = (struct Operation *)m_currentop[m_state]->node.ln_Succ;
        TextStoreNote(err, t.font);
    }
    ShowDoc();
    return TRUE;
}

/* Says why StoreText failed (err) with font, if it did. */
void CGUI :: TextStoreNote(int err, const char *font)
{
    if (err == 0)
        return;
    if (err == 1)
        Ask(MainWindow(), "The font \"%s\" cannot be opened: the text is\n"
            "left as it was. Choose another font in the Text window.", "OK",
            (APTR)font);
    else
        Ask(MainWindow(), "Not enough memory: the text is left as it was.", "OK", NULL);
}

void CGUI :: MakePixels()
{
    int s, oldstate = m_state;

    if (m_proj == NULL || m_proj->IsImage() || m_proj->GetNumLayers() == 0 ||
        !m_proj->IsTextLayer(m_proj->GetCurLayer()))
    {
        IIntuition->DisplayBeep(NULL);
        return;
    }
    if (Ask(MainWindow(), "Make the text layer \"%s\" an ordinary layer of pixels?\n"
            "Its text can then not be edited any more (Undo takes it back).",
            "Make pixels|Cancel", m_proj->GetLayer(m_proj->GetCurLayer())->name) == 0)
        return;
    CancelStroke();
    for (s = 0; s < 2; s++)
        if (m_proj->IsText(m_proj->GetCurLayer(), s) && StoreText(s, NULL) != 0)
        {
            Ask(MainWindow(), "Not enough memory: the layer is still text%s.", "OK",
                (APTR)(s == 1 ? " in the selected image" : ""));
            break;
        }
    m_state = oldstate;
    LayersChanged();
}

void CGUI :: MakeLocal()
{
    char dir[1024], name[SHAREDNAMELEN];
    int cur;

    if (!SharedCurrentLayer())
    {
        IIntuition->DisplayBeep(NULL);
        return;
    }
    cur = m_proj->GetCurLayer();
    snprintf(name, sizeof(name), "%s", m_proj->GetLayer(cur)->shared);
    if (!m_proj->GetLayer(cur)->missing && Ask(MainWindow(),
            "Make the shared layer \"%s\" a layer of this icon's own?\n"
            "Later changes to the shared file no longer show here.\n"
            "This cannot be undone (but the shared layer can be\n"
            "added again).", "Make local|Cancel", (APTR)name) == 0)
        return;
    CancelStroke();
    if (m_proj->GetLayer(cur)->missing || !m_proj->MakeLocal(cur, SharedDir(dir, sizeof(dir)) ? dir : NULL))
        Ask(MainWindow(), "\"%s\" cannot be made local: its shared file\n"
            "is missing or cannot be read.", "OK", (APTR)name);
    else
    {
        /* Its undo starts here. */
        CopyBuffer(0);
        CopyBuffer(1);
        MarkChanged();
    }
    LayersChanged();
    ShowDoc();
}

/* The shared layer name was saved, renamed or deleted: the open icons
   that use it read it again. */
void CGUI :: SharedSaved(const char *name)
{
    char dir[1024];
    BOOL have = SharedDir(dir, sizeof(dir)), any = FALSE;

    for (int i = 0; i < m_numdocs; i++)
    {
        CProject *p = i == m_curdoc ? m_proj : m_docs[i].proj;

        if (!p->IsImage() && p->ReloadShared(have ? dir : NULL, name) && i == m_curdoc)
            any = TRUE;
    }
    if (any)
        LayersChanged();
}

/* The .iced files that a rename could not be made in (check) or was
   not (rename): how many, and the first names. */
struct RefFails
{
    int n;
    char names[300];
};

static void RefFailed(struct RefFails *f, const char *path)
{
    size_t len = strlen(f->names);

    if (f->n++ < 4)
        snprintf(f->names + len, sizeof(f->names) - len, "%s%s", len > 0 ? ", " : "", (const char *)IDOS->FilePart(path));
}

/* The .iced files of a drawer and its drawers (not build/ nor the shared
   drawer in the root): their shared layers called oldname counted, and
   renamed to newname when given (check: only whether they could be);
   the files where that fails go in fails. */
static int RefsIn(const char *path, BOOL root, int depth, const char *oldname, const char *newname,
    BOOL check = FALSE, struct RefFails *fails = NULL)
{
    APTR ctx;
    struct ExamineData *ed;
    char child[1024];
    int n = 0, c;

    if (depth > 32 || (ctx = IDOS->ObtainDirContextTags(EX_StringNameInput, path,
            EX_DataFields, EXF_NAME | EXF_TYPE, TAG_DONE)) == NULL)
        return 0;
    while ((ed = IDOS->ExamineDir(ctx)) != NULL)
    {
        if (EXD_IS_LINK(ed))
            continue;
        snprintf(child, sizeof(child), "%s", path);
        if (!IDOS->AddPart(child, ed->Name, sizeof(child)))
            continue;
        if (EXD_IS_DIRECTORY(ed))
        {
            if (!(root && (strcasecmp(ed->Name, "build") == 0 || strcasecmp(ed->Name, SHARED_DIR) == 0)))
                n += RefsIn(child, FALSE, depth + 1, oldname, newname, check, fails);
        }
        else if (EXD_IS_FILE(ed) && HasSuffix(ed->Name, LAYERS_SUFFIX))
        {
            /* A rename: only the files that use it (one that cannot be
               read may: in the check, that stops the rename). */
            if (newname != NULL)
            {
                c = CProject::SharedRefs(child, oldname, NULL);
                if (c == 0 || (c < 0 && !check))
                    continue;
                if (c < 0)
                {
                    if (fails != NULL)
                        RefFailed(fails, child);
                    continue;
                }
            }
            if ((c = CProject::SharedRefs(child, oldname, newname, check)) > 0)
                n += oldname == NULL ? 1 : c;
            else if (c < 0 && newname != NULL && fails != NULL)
                RefFailed(fails, child);
        }
    }
    IDOS->ReleaseDirContext(ctx);
    return n;
}

/* How many of the project's icons use the shared layer name (NULL: any
   shared layer); with newname, it is renamed in them (and in the open
   tabs). */
int CGUI :: SharedUsers(const char *name, const char *newname)
{
    char dir[1024];
    struct RefFails fails = {0, ""};
    int n;

    if (m_projfile[0] == '\0' || !ProjPath("", "", dir, sizeof(dir)))
        return 0;
    n = RefsIn(dir, TRUE, 0, name, name != NULL ? newname : NULL, FALSE, &fails);
    if (fails.n > 0)
    {
        char text[600];

        snprintf(text, sizeof(text), "%ld icon(s) could not be changed to the new name of the\n"
            "shared layer (write-protected, in use or damaged): %s%s\n"
            "Their layer is missing now: give the shared layer its old\n"
            "name back, or add it to them again.", (long)fails.n, fails.names, fails.n > 4 ? ", ..." : "");
        Ask(MainWindow(), "%s", "OK", text);
    }
    if (newname != NULL && name != NULL)
    {
        for (int i = 0; i < m_numdocs; i++)
        {
            CProject *p = i == m_curdoc ? m_proj : m_docs[i].proj;

            for (int j = 0; !p->IsImage() && j < p->GetNumLayers(); j++)
            {
                struct IconLayer *l = p->GetLayer(j);
                char to[SHAREDNAMELEN];

                if (p->IsShared(j) && CProject::SharedMatch(l->shared, name, newname, to))
                {
                    snprintf(l->shared, SHAREDNAMELEN, "%s", to);
                    snprintf(l->name, LAYERNAMELEN, "%s", to);
                }
            }
        }
        /* A drawer in the shared drawer: all of its layers. */
        SharedSaved(name[0] != '\0' && name[strlen(name) - 1] == '/' ? NULL : newname);
    }
    return n;
}

/* Before a shared layer (or a drawer of them: name ends in /) is renamed
   to newname: whether every icon that uses it can follow. FALSE (said
   already) when one cannot, and nothing should be renamed. */
BOOL CGUI :: SharedRenameOK(const char *name, const char *newname)
{
    char dir[1024], text[600];
    struct RefFails fails = {0, ""};

    if (m_projfile[0] == '\0' || !ProjPath("", "", dir, sizeof(dir)))
        return TRUE;
    RefsIn(dir, TRUE, 0, name, newname, TRUE, &fails);
    if (fails.n == 0)
        return TRUE;
    snprintf(text, sizeof(text), "\"%s\" was not renamed: %ld icon(s) that use it, or\n"
        "could not be read, cannot take the new name (write-protected,\n"
        "in use, damaged, or the name is too long for them):\n%s%s", name, (long)fails.n, fails.names,
        fails.n > 4 ? ", ..." : "");
    Ask(MainWindow(), "%s", "OK", text);
    return FALSE;
}

/* A shared layer of the project (one-layer .iced files in its shared
   drawer), picked in a list, goes at the bottom (most often a base, such
   as a drawer, under the icon). The current layer stays current: a
   shared layer is not painted in the icon. */
void CGUI :: AddSharedLayer()
{
    struct RelList rels = {NULL, 0, 0};
    struct TreeNode *first = NULL;
    struct IconLayer *l;
    Object *dlg, *tree;
    char dir[1024], name[SHAREDNAMELEN];
    int s;

    if (m_proj == NULL || m_proj->IsImage() || IsSharedDoc(m_proj) || !SharedDir(dir, sizeof(dir)))
        return;
    if (m_proj->GetNumLayers() >= MAXLAYERS)
    {
        Ask(MainWindow(), "An icon can have %ld layers at most.", "OK", (APTR)(long)MAXLAYERS);
        return;
    }
    if ((tree = SharedTree(&rels, &first)) == NULL)
        return;
    dlg = WindowObject,
        WA_Title, "Add shared layer",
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
            CHILD_MinWidth, 240,
            CHILD_MinHeight, 200,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, ButtonObject, GA_ID, DLG_OK, GA_RelVerify, TRUE, GA_Text, "_Add", EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
                LAYOUT_AddChild, ButtonObject, GA_ID, DLG_CANCEL, GA_RelVerify, TRUE, GA_Text, "_Cancel", EndObject,
                CHILD_WeightedWidth, 0,
            EndGroup,
            CHILD_WeightedHeight, 0,
        EndGroup,
    EndObject;
    name[0] = '\0';
    /* The tree goes with the window, or went when it failed. */
    if (dlg != NULL && RunDialog(dlg, NULL, (struct Gadget *)tree, NULL, NULL, first))
        SharedPicked(tree, name, sizeof(name));
    IIntuition->DisposeObject(dlg);
    FreeRels(&rels);
    if (name[0] == '\0')
        return;
    CancelStroke();
    EndPolygon();
    if ((l = m_proj->NewSharedLayer(name)) == NULL)
        return;
    for (s = 0; s < 2; s++)
    {
        if ((l->undobm[s] = AllocARGB(SIZE, SIZE)) == NULL)
        {
            FreeLayerUndo(l);
            m_proj->FreeLayer(l);
            return;
        }
        ClearBitMap(l->undobm[s]);
    }
    if (!m_proj->InsertLayer(0, l))
    {
        FreeLayerUndo(l);
        m_proj->FreeLayer(l);
        return;
    }
    m_proj->ReloadShared(dir, name);
    MarkChanged();
    LayersChanged();
}

void CGUI :: AddLayer()
{
    struct Window *win;
    struct IconLayer *l;
    int cur, s;

    if (m_proj == NULL || IsSharedDoc(m_proj))
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    if (m_proj->GetNumLayers() >= MAXLAYERS)
    {
        struct EasyStruct es =
        {
            sizeof(struct EasyStruct), 0, "32BitIconEd",
            "An icon can have %ld layers at most.", "OK"
        };
        IIntuition->EasyRequest(win, &es, 0, MAXLAYERS);
        return;
    }
    if ((l = m_proj->NewLayer()) == NULL)
        return;
    for (s = 0; s < 2; s++)
    {
        if ((l->undobm[s] = AllocARGB(SIZE, SIZE)) == NULL)
        {
            FreeLayerUndo(l);
            m_proj->FreeLayer(l);
            return;
        }
        ClearBitMap(l->undobm[s]);
    }
    cur = m_proj->GetCurLayer();
    if (!m_proj->InsertLayer(cur + 1, l))
    {
        FreeLayerUndo(l);
        m_proj->FreeLayer(l);
        return;
    }
    SelectLayer(cur + 1);
    MarkChanged();
    LayersChanged();
}

/* The Add button: a menu of the kinds of layer (a requester when the
   popup menu class cannot be opened). */
void CGUI :: AddLayerMenu()
{
    struct ClassLibrary *pmbase;
    struct PopupMenuIFace *ipm = NULL;
    Class *pmclass = NULL;
    Object *menu;
    uint32 id = 0;
    Object *item;
    BOOL full, notext, noshared;

    if (m_proj == NULL || m_proj->IsImage() || m_proj->GetNumLayers() == 0)
        return;
    full = m_proj->GetNumLayers() >= MAXLAYERS;
    notext = full || IsSharedDoc(m_proj);
    noshared = notext || m_projfile[0] == '\0';
    if ((pmbase = IIntuition->OpenClass("popupmenu.class", 0, &pmclass)) != NULL &&
        (ipm = (struct PopupMenuIFace *)IExec->GetInterface((struct Library *)pmbase, "main", 1, NULL)) != NULL)
    {
        Class *itemclass = ipm->POPUPMENU_GetItemClass();

        menu = (Object *)IIntuition->NewObject(pmclass, NULL,
            PMA_AddItem, IIntuition->NewObject(itemclass, NULL, PMIA_Title, "Layer", PMIA_ID, 1,
                PMIA_Disabled, full, TAG_DONE),
            PMA_AddItem, IIntuition->NewObject(itemclass, NULL, PMIA_Title, "Text layer", PMIA_ID, 2,
                PMIA_Disabled, notext, TAG_DONE),
            PMA_AddItem, IIntuition->NewObject(itemclass, NULL, PMIA_Title, "Shared layer...", PMIA_ID, 3,
                PMIA_Disabled, noshared, TAG_DONE),
            TAG_DONE);
        if (menu != NULL)
        {
            /* The item picked, or NULL. */
            if ((item = (Object *)IIntuition->IDoMethod(menu, PM_OPEN, MainWindow())) != NULL)
                IIntuition->GetAttr(PMIA_ID, item, &id);
            IIntuition->DisposeObject(menu);
        }
    }
    else
        id = Ask(MainWindow(), "Add which layer?", "Layer|Text layer|Shared layer...|Cancel", NULL);
    if (ipm != NULL)
        IExec->DropInterface((struct Interface *)ipm);
    if (pmbase != NULL)
        IIntuition->CloseClass(pmbase);
    if (id == 1 && !full)
        AddLayer();
    else if (id == 2 && !notext)
        TextTool(-1, -1, TEXTTOOL_NEW);
    else if (id == 3 && !noshared)
        AddSharedLayer();
}

/* The Edit button: a layer's name, a text layer's text (the Text
   window), a shared layer's own file (opened in a tab). */
void CGUI :: EditLayer()
{
    int cur;

    if (m_proj == NULL || m_proj->IsImage() || m_proj->GetNumLayers() == 0)
        return;
    cur = m_proj->GetCurLayer();
    if (m_proj->IsShared(cur))
    {
        char path[1024];

        if (SharedDir(path, sizeof(path)) && IDOS->AddPart(path, m_proj->GetLayer(cur)->shared, sizeof(path) - 8))
        {
            strcat(path, LAYERS_SUFFIX);
            OpenPath(path, FALSE);
        }
    }
    else if (m_proj->IsTextLayer(cur))
        TextTool(-1, -1, TEXTTOOL_EDIT);
    else
        RenameLayer();
}

/* Takes the current layer away without asking (a new text layer that
   got no text); the one below becomes current. */
void CGUI :: DropCurrentLayer()
{
    struct IconLayer *l;
    int cur;

    if (m_proj == NULL || m_proj->GetNumLayers() <= 1)
        return;
    cur = m_proj->GetCurLayer();
    SelectLayer(cur > 0 ? cur - 1 : 1);
    if ((l = m_proj->RemoveLayer(cur)) != NULL)
    {
        FreeLayerUndo(l);
        m_proj->FreeLayer(l);
    }
    LayersChanged();
}

void CGUI :: RemoveLayer()
{
    struct Window *win;
    struct IconLayer *l;
    int cur;
    struct EasyStruct es =
    {
        sizeof(struct EasyStruct), 0, "32BitIconEd",
        "Remove the layer \"%s\"?\nThis cannot be undone.", "Remove|Cancel"
    };

    if (m_proj == NULL || m_proj->GetNumLayers() <= 1)
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    cur = m_proj->GetCurLayer();
    if (IIntuition->EasyRequest(win, &es, 0,
            m_proj->IsShared(cur) ? m_proj->GetLayer(cur)->shared : m_proj->GetLayer(cur)->name) == 0)
        return;
    /* The layer below (or above, for the bottom one) becomes current. */
    SelectLayer(cur > 0 ? cur - 1 : 1);
    if ((l = m_proj->RemoveLayer(cur)) != NULL)
    {
        FreeLayerUndo(l);
        m_proj->FreeLayer(l);
    }
    MarkChanged();
    LayersChanged();
}

/* The current layer goes onto the one below, as one undo step there. */
void CGUI :: MergeLayer()
{
    struct RenderInfo ri = {NULL, SIZE * 4, 0, RGBFB_A8R8G8B8};
    struct RastPort rp;
    struct IconLayer *l;
    struct Window *win;
    uint32 *upper, *lower;
    int cur, s, oldstate, oldalpha, x, y, w, h, blend[2];
    BOOL ok = TRUE, upperfx, lowerfx;
    struct EasyStruct es =
    {
        sizeof(struct EasyStruct), 0, "32BitIconEd",
        "Merge the layer \"%s\" into \"%s\"?\n"
        "Undo on \"%s\" takes the merge back, but the layer\n"
        "\"%s\" itself cannot be brought back.", "Merge|Cancel"
    };
    struct EasyStruct esfx =
    {
        sizeof(struct EasyStruct), 0, "32BitIconEd",
        "Merge the layer \"%s\" into \"%s\"?\n"
        "Undo on \"%s\" takes the merge back, but the layer\n"
        "\"%s\" itself cannot be brought back.\n\n"
        "%s", "Merge|Cancel"
    };
    const char *fxtext;
    char note[700];
    BOOL lowertext, blends = FALSE;

    /* Both layers must be shown: merging changes what is seen. */
    if (m_proj == NULL || (cur = m_proj->GetCurLayer()) == 0 ||
        m_proj->GetLayer(cur)->hidden || m_proj->GetLayer(cur - 1)->hidden || m_proj->IsShared(cur - 1))
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    upperfx = m_proj->LayerHasFx(cur);
    lowerfx = m_proj->LayerHasFx(cur - 1);
    /* Into a text layer: it becomes pixels first (both images). */
    lowertext = m_proj->IsTextLayer(cur - 1);
    fxtext = upperfx && lowerfx ?
        "The effects of the upper layer are written into its pixels;\n"
        "those of the lower layer then work on the merged pixels." :
        upperfx ? "The effects of the upper layer are written into its pixels." :
        lowerfx ? "The effects of the lower layer then work on the merged pixels." : "";
    snprintf(note, sizeof(note), "%s%s%s", lowertext ?
        "The text layer below becomes an ordinary layer of pixels:\n"
        "its text can no longer be edited (Undo there takes the\n"
        "merge back, then the text)." : "", lowertext && (upperfx || lowerfx) ? "\n\n" : "", fxtext);
    /* A blend mode can only go by the pixels of the layer below. */
    for (s = 0; s < cur - 1; s++)
        blends = blends || !m_proj->GetLayer(s)->hidden;
    blends = blends && (LayerFxBlend(m_proj->GetLayerFx(cur, 0)) || LayerFxBlend(m_proj->GetLayerFx(cur, 1)));
    if (blends)
        strcat(note, "\n\nThe upper layer's blend mode then only works on the layer\n"
            "below it, not on the layers under that one: where the layer\n"
            "below is see-through, the picture can look quite different.");
    if (IIntuition->EasyRequest(win, upperfx || lowerfx || lowertext ? &esfx : &es, 0,
        m_proj->GetLayer(cur)->name, m_proj->GetLayer(cur - 1)->name,
        m_proj->GetLayer(cur - 1)->name, m_proj->GetLayer(cur)->name, note) == 0)
        return;
    upper = (uint32 *)malloc(SIZE * SIZE * 4);
    lower = (uint32 *)malloc(SIZE * SIZE * 4);
    if (upper == NULL || lower == NULL)
    {
        free(upper);
        free(lower);
        return;
    }
    /* The upper layer's look must be there before anything changes. */
    for (s = 0; s < 2; s++)
        blend[s] = LayerFxBlend(m_proj->GetLayerFx(cur, s));
    for (s = 0; s < 2; s++)
        if (LayerFxActive(m_proj->GetLayerFx(cur, s)) && !m_proj->LayerFxPixels(cur, s, upper))
        {
            free(upper);
            free(lower);
            IIntuition->DisplayBeep(NULL);
            return;
        }
    SelectLayer(cur - 1);
    if (m_alphamode)
        CopyAlphaToARGB();
    if (lowertext)
    {
        int oldst = m_state;

        for (s = 0; s < 2 && ok; s++)
            if (m_proj->IsText(cur - 1, s) && StoreText(s, NULL) != 0)
                ok = FALSE;
        m_state = oldst;
        if (!ok)
        {
            free(upper);
            free(lower);
            LayersChanged();
            Ask(MainWindow(), "Not enough memory: the layers were not merged\n"
                "(the text layer may be pixels already; Undo there\n"
                "takes it back).", "OK", NULL);
            return;
        }
    }
    w = m_proj->GetWidth();
    h = m_proj->GetHeight();
    oldstate = m_state;
    oldalpha = m_alphamode;
    m_alphamode = 0;
    IGraphics->InitRastPort(&rp);
    for (s = 0; s < 2 && ok; s++)
    {
        m_state = s;
        ri.Memory = upper;
        rp.BitMap = m_proj->LayerBitMap(cur, s);
        IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, SIZE, SIZE);
        /* The upper layer goes on as it looks: with its effects. */
        m_proj->LayerFxPixels(cur, s, upper);
        ReadCurrent(lower);
        /* All of it: the pixels beyond the icon's size (kept for a
           larger size again) too; the effects only reach w x h. */
        for (y = 0; y < SIZE; y++)
            for (x = 0; x < SIZE; x++)
                lower[y * SIZE + x] = OverPixel(lower[y * SIZE + x],
                    FxBlendPixel(lower[y * SIZE + x], upper[y * SIZE + x], blend[s]));
        if (StoreRegion(lower, SIZE, 0, 0, SIZE, SIZE))
            WriteRegion(lower, SIZE, 0, 0, SIZE, SIZE);
        else
        {
            ok = FALSE;
            /* The normal image merged already: taken back, so that the
               upper layer (which stays) is not seen twice. */
            if (s == 1)
            {
                m_state = 0;
                Undo();
                FlushTop();
            }
        }
    }
    m_state = oldstate;
    m_alphamode = oldalpha;
    if (m_alphamode)
        CopyARGBToAlpha();
    free(upper);
    free(lower);
    /* Out of memory for the undo step: the upper layer stays. */
    if (ok && (l = m_proj->RemoveLayer(cur)) != NULL)
    {
        FreeLayerUndo(l);
        m_proj->FreeLayer(l);
    }
    if (!ok)
        Ask(MainWindow(), lowertext ? "Not enough memory: the layers were not merged\n"
            "(the text layer is pixels now; Undo there takes it back)." :
            "Not enough memory: the layers were not merged.", "OK", NULL);
    MarkChanged();
    LayersChanged();
}

/* Writes the current layer's effects on the current image into its
   pixels and turns them off: two undo steps, the effects first. The
   blend mode stays: it goes by the layers below. */
void CGUI :: ApplyEffects()
{
    struct LayerFx none, old;
    uint32 *buf;
    int cur;

    if (m_proj == NULL || m_proj->IsImage() || m_proj->GetNumLayers() == 0 || LockedNote())
        return;
    cur = m_proj->GetCurLayer();
    if (!LayerFxActive(m_proj->GetLayerFx(cur, m_state)))
    {
        IIntuition->DisplayBeep(NULL);
        return;
    }
    CancelStroke();
    if (PolyTool())
        RestoreTemp();
    if ((buf = (uint32 *)malloc(SIZE * SIZE * 4)) == NULL)
        return;
    /* The alpha painted in alpha mode is in the pixels the effects use. */
    if (m_alphamode)
        CopyAlphaToARGB();
    if (!ReadCurrent(buf) || !m_proj->LayerFxPixels(cur, m_state, buf))
    {
        free(buf);
        return;
    }
    memset(&none, 0, sizeof(none));
    old = *m_proj->GetLayerFx(cur, m_state);
    if (LayerFxBlend(&old))
    {
        none.on = LFX_OPACITY;
        none.p.blend = LayerFxBlend(&old);
    }
    if (StoreEffects(&old, &none))
    {
        /* Without memory for the pixels' undo step the effects come back. */
        if (!ApplyImage(buf))
        {
            /* Taken back, and no Redo of it (it would turn the effects
               off without their pixels). */
            Undo();
            FlushTop();
            m_proj->SetLayerFx(cur, m_state, &old);
            Ask(MainWindow(), "Not enough memory to write the effects into the pixels.", "OK", NULL);
        }
    }
    free(buf);
    ShowDoc();
}

/* The previews' menu: Copy to the other image. Every layer's image
   from (normal or selected) goes to its other image, with its effects;
   the undo of the image copied to starts afresh, as after Load. */
void CGUI :: CopyToOtherImage(int from)
{
    int to = from ^ 1, i;
    struct LayerFx fx;

    if (m_proj == NULL || m_proj->IsImage() ||
        Ask(MainWindow(), to == 0 ? "This will overwrite the normal image." :
            "This will overwrite the selected image.", "Copy|Cancel", NULL) == 0)
        return;
    CancelStroke();
    if (PolyTool())
        RestoreTemp();
    /* The alpha painted in alpha mode is in the pixels that are copied. */
    if (m_alphamode)
        CopyAlphaToARGB();
    for (i = 0; i < m_proj->GetNumLayers(); i++)
    {
        struct IconLayer *l = m_proj->GetLayer(i);
        struct Node *node;

        /* A shared layer has both images from its file, but its own
           effects are this icon's. */
        if (m_proj->IsShared(i))
        {
            fx = l->ownval[from];
            m_proj->SetLayerFx(i, to, &fx);
        }
        else
        {
            IGraphics->BltBitMap(m_proj->LayerBitMap(i, from), 0, 0, m_proj->LayerBitMap(i, to),
                0, 0, SIZE, SIZE, 0xC0, 0xFF, NULL);
            fx = *m_proj->GetLayerFx(i, from);
            m_proj->SetLayerFx(i, to, &fx);
            /* Its text too (out of memory: pixels there). */
            if (!m_proj->SetLayerText(i, to, l->text[from]))
                m_proj->SetLayerText(i, to, NULL);
        }
        if (i == m_proj->GetCurLayer())
            continue;
        if (l->undobm[to] != NULL)
            IGraphics->BltBitMap(l->bm[to], 0, 0, l->undobm[to], 0, 0, SIZE, SIZE, 0xC0, 0xFF, NULL);
        while ((node = IExec->RemHead(&l->undo[to])) != NULL)
            FreeOperation(node);
        l->currentop[to] = NULL;
    }
    CopyBuffer(to);         /* the current layer's undo */
    m_proj->FxDirty(-1);
    if (m_alphamode)
        CopyARGBToAlpha();
    MarkChanged();
    ShowDoc();
}

/* The previews' menu: Swap images. Every layer's normal and selected
   images change places, with their effects; the undo of both starts
   afresh, as after Load. Doing it again swaps them back. */
void CGUI :: SwapImages()
{
    struct BitMap *tmp;
    struct LayerFx fx;
    int i, s;

    if (m_proj == NULL || m_proj->IsImage() || m_proj->GetNumLayers() == 0)
        return;
    if ((tmp = IGraphics->AllocBitMapTags(SIZE, SIZE, 32,
            BMATags_Friend, m_proj->LayerBitMap(0, 0),
        TAG_DONE)) == NULL)
    {
        Ask(MainWindow(), "Not enough memory to swap the images.", "OK", NULL);
        return;
    }
    CancelStroke();
    if (PolyTool())
        RestoreTemp();
    if (m_alphamode)
        CopyAlphaToARGB();
    for (i = 0; i < m_proj->GetNumLayers(); i++)
    {
        struct IconLayer *l = m_proj->GetLayer(i);
        struct Node *node;
        struct BitMap *a = m_proj->LayerBitMap(i, 0), *b = m_proj->LayerBitMap(i, 1);

        /* A shared layer has both images from its file, but its own
           effects are this icon's. */
        if (m_proj->IsShared(i))
        {
            fx = l->ownval[0];
            m_proj->SetLayerFx(i, 0, &l->ownval[1]);
            m_proj->SetLayerFx(i, 1, &fx);
        }
        else
        {
            struct TextParams *t = l->text[0];

            IGraphics->BltBitMap(a, 0, 0, tmp, 0, 0, SIZE, SIZE, 0xC0, 0xFF, NULL);
            IGraphics->BltBitMap(b, 0, 0, a, 0, 0, SIZE, SIZE, 0xC0, 0xFF, NULL);
            IGraphics->BltBitMap(tmp, 0, 0, b, 0, 0, SIZE, SIZE, 0xC0, 0xFF, NULL);
            fx = *m_proj->GetLayerFx(i, 0);
            m_proj->SetLayerFx(i, 0, m_proj->GetLayerFx(i, 1));
            m_proj->SetLayerFx(i, 1, &fx);
            l->text[0] = l->text[1];
            l->text[1] = t;
            m_proj->NameText(i);
        }
        if (i == m_proj->GetCurLayer())
            continue;
        for (s = 0; s < 2; s++)
        {
            if (l->undobm[s] != NULL)
                IGraphics->BltBitMap(l->bm[s], 0, 0, l->undobm[s], 0, 0, SIZE, SIZE, 0xC0, 0xFF, NULL);
            while ((node = IExec->RemHead(&l->undo[s])) != NULL)
                FreeOperation(node);
            l->currentop[s] = NULL;
        }
    }
    IGraphics->FreeBitMap(tmp);
    CopyBuffer(0);          /* the current layer's undo */
    CopyBuffer(1);
    m_proj->FxDirty(-1);
    if (m_alphamode)
        CopyARGBToAlpha();
    MarkChanged();
    ShowDoc();
}

void CGUI :: RenameLayer()
{
    struct Window *win;
    struct IconLayer *l;
    Object *req;
    char buf[LAYERNAMELEN];
    uint32 result;

    /* A shared layer has its file's name, a text layer its text's. */
    if (m_proj == NULL || m_proj->GetNumLayers() == 0 || SharedCurrentLayer() ||
        m_proj->IsTextLayer(m_proj->GetCurLayer()))
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    l = m_proj->GetLayer(m_proj->GetCurLayer());
    strcpy(buf, l->name);
    if ((req = RequesterObject,
        REQ_TitleText, "Rename layer",
        REQ_BodyText, "Name of the layer:",
        REQ_Type, REQTYPE_STRING,
        REQS_Buffer, buf,
        REQS_MaxChars, LAYERNAMELEN - 1,
        REQ_GadgetText, "_Rename|_Cancel",
    EndObject) == NULL)
        return;
    result = IIntuition->IDoMethod(req, RM_OPENREQ, NULL, win, NULL);
    IIntuition->DisposeObject(req);
    if (result != 1 || buf[0] == '\0' || strcmp(buf, l->name) == 0)
        return;
    strcpy(l->name, buf);
    MarkChanged();
    UpdateLayerList();
}

/* Moves the current layer up (dir 1) or down (-1) in the stack. */
void CGUI :: MoveLayer(int dir)
{
    int cur;

    if (m_proj == NULL)
        return;
    cur = m_proj->GetCurLayer();
    if (cur + dir < 0 || cur + dir >= m_proj->GetNumLayers())
        return;
    CancelStroke();
    EndPolygon();
    m_proj->SwapLayers(cur, cur + dir);
    MarkChanged();
    LayersChanged();
}

/* The list shows the top layer first. */
void CGUI :: UpdateLayerList()
{
    struct Window *win;
    struct Node *node;
    int i, n, cur;
    BOOL off, one;

    if (m_win == NULL || m_layerlist == NULL)
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    IIntuition->SetGadgetAttrs(m_layerlist, win, NULL, LISTBROWSER_Labels, ~0, TAG_DONE);
    IListBrowser->FreeListBrowserList(&m_layerlabels);
    /* A picture (image tab) has no layers to show. */
    n = m_proj != NULL && !m_proj->IsImage() ? m_proj->GetNumLayers() : 0;
    cur = m_proj != NULL ? m_proj->GetCurLayer() : 0;
    for (i = n - 1; i >= 0; i--)
    {
        struct IconLayer *l = m_proj->GetLayer(i);
        char label[SHAREDNAMELEN + 16];
        BOOL shared = m_proj->IsShared(i);
        BOOL red = shared && l->missing && m_redpen >= 0;

        /* A shared layer: its file's name in italics, " - shared" after
           it; red when the file is missing. */
        if (shared)
            snprintf(label, sizeof(label), "%s - shared", l->shared);
        else
            snprintf(label, sizeof(label), "%s", l->name);
        if (m_layercols == NULL)
        {
            /* No columns: the names only. */
            /* LBNCA_FGPen needs LBFLG_CUSTOMPENS. */
            if ((node = IListBrowser->AllocListBrowserNode(1,
                    red ? LBNA_Flags : TAG_IGNORE, LBFLG_CUSTOMPENS,
                    LBNCA_CopyText, TRUE, LBNCA_Text, label,
                    LBNCA_SoftStyle, shared ? FSF_ITALIC : FS_NORMAL,
                    red ? LBNCA_FGPen : TAG_IGNORE, m_redpen,
                    TAG_DONE)) != NULL)
                IExec->AddTail(&m_layerlabels, node);
        }
        else if ((node = IListBrowser->AllocListBrowserNode(3,
            LBNA_CheckBox, TRUE,
            LBNA_Checked, !l->hidden,
            red ? LBNA_Flags : TAG_IGNORE, LBFLG_CUSTOMPENS,
            LBNA_Column, 0,
                LBNCA_Text, "",
            LBNA_Column, 1,
                LBNCA_CopyText, TRUE,
                LBNCA_Text, label,
                LBNCA_SoftStyle, shared ? FSF_ITALIC : FS_NORMAL,
                red ? LBNCA_FGPen : TAG_IGNORE, m_redpen,
            LBNA_Column, 2,
                red ? LBNCA_FGPen : TAG_IGNORE, m_redpen,
                LBNCA_Text, m_proj->HasOwnFx(i) ? "own fx" : m_proj->IsTextLayer(i) ? (m_proj->LayerHasFx(i) ? "text fx" : "text") :
                    m_proj->LayerHasFx(i) ? "fx" : "",
            TAG_DONE)) != NULL)
            IExec->AddTail(&m_layerlabels, node);
    }
    /* The columns fit the names again (a shared layer's is longer). */
    IIntuition->SetGadgetAttrs(m_layerlist, win, NULL,
        LISTBROWSER_Labels, &m_layerlabels,
        LISTBROWSER_AutoFit, TRUE,
        LISTBROWSER_Selected, n > 0 ? n - 1 - cur : -1,
        LISTBROWSER_MakeVisible, n > 0 ? n - 1 - cur : 0,
        GA_Disabled, n == 0,
    TAG_DONE);
    IIntuition->RefreshGList(m_layerlist, win, NULL, 1);
    off = (m_proj == NULL || m_proj->GetNumLayers() == 0 || m_proj->IsImage());
    /* A shared layer's own file gets no more layers (one copied in with
       more can lose them). */
    one = !off && IsSharedDoc(m_proj);
    IIntuition->RefreshSetGadgetAttrs(m_layergad[0], win, NULL, GA_Disabled, off || one || n >= MAXLAYERS, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(m_layergad[1], win, NULL, GA_Disabled, off || n <= 1, TAG_DONE);
    /* Not into a shared layer: it cannot change here (a text layer
       becomes pixels). */
    IIntuition->RefreshSetGadgetAttrs(m_layergad[2], win, NULL, GA_Disabled, off || cur == 0 ||
        m_proj->GetLayer(cur)->hidden || m_proj->GetLayer(cur - 1)->hidden || m_proj->IsShared(cur - 1), TAG_DONE);
    /* Edit: a shared layer's file needs the project's shared drawer. */
    IIntuition->RefreshSetGadgetAttrs(m_layergad[3], win, NULL, GA_Disabled, off ||
        (m_proj->IsShared(cur) && m_projfile[0] == '\0'), TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(m_layergad[4], win, NULL, GA_Disabled, off || cur >= n - 1, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(m_layergad[5], win, NULL, GA_Disabled, off || cur == 0, TAG_DONE);
}

/* A row of the list was clicked: its checkbox shows or hides the layer,
   anywhere else makes it the current one. */
void CGUI :: LayerClicked()
{
    struct Window *win;
    struct Node *node;
    uint32 sel = ~0, event = 0, checked;
    int i, n;
    BOOL changed = FALSE;

    if (m_proj == NULL)
        return;
    IIntuition->GetAttr(LISTBROWSER_RelEvent, (Object *)m_layerlist, &event);
    if (event & (LBRE_CHECKED | LBRE_UNCHECKED))
    {
        n = m_proj->GetNumLayers();
        i = n - 1;  /* the list has the top layer first */
        for (node = m_layerlabels.lh_Head; node->ln_Succ != NULL && i >= 0; node = node->ln_Succ, i--)
        {
            checked = TRUE;
            IListBrowser->GetListBrowserNodeAttrs(node, LBNA_Checked, &checked, TAG_DONE);
            if (m_proj->GetLayer(i)->hidden != !checked)
            {
                m_proj->GetLayer(i)->hidden = !checked;
                changed = TRUE;
            }
        }
        if (changed)
            MarkChanged();
        LayersChanged();    /* also puts the selection back on the current layer */
        return;
    }
    IIntuition->GetAttr(LISTBROWSER_Selected, (Object *)m_layerlist, &sel);
    if ((int32)sel < 0 || (int)sel >= m_proj->GetNumLayers())
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    SelectLayer(m_proj->GetNumLayers() - 1 - sel);
    LayersChanged();
}

/* ---- icons saved with layers (.iced) ------------------------------------ */

/* Saves the current icon with its layers; ask (or no .iced file yet)
   brings up the file requester; to: the file to write, without asking.
   A file of 2.0 beta 1 (.iconproject) is
   saved as .iced beside it. */
BOOL CGUI :: SaveLayers(BOOL ask, const char *to)
{
    struct Window *win;
    char *name, initial[256], path[1024];
    const char *pn;
    BOOL chosen = FALSE;    /* a file the user picked: perhaps a new entry */

    if (m_proj == NULL)
        return FALSE;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    CancelStroke();
    EndPolygon();
    if (m_alphamode == 0)
        CopyARGBToAlpha();
    else
        CopyAlphaToARGB();
    pn = m_proj->GetProjName();
    if (to != NULL)
        snprintf(path, sizeof(path), "%s", to);
    else if (ask || pn[0] == '\0')
    {
        snprintf(initial, sizeof(initial), "%s" LAYERS_SUFFIX, IDOS->FilePart(m_proj->GetName()));
        if ((name = RequestLayersFile(win, projdrawer, initial)) == NULL)
            return FALSE;
        chosen = TRUE;
        strncpy(path, name, sizeof(path) - sizeof(LAYERS_SUFFIX) - 1);
        path[sizeof(path) - sizeof(LAYERS_SUFFIX) - 1] = '\0';
        if (HasSuffix(path, OLDLAYERS_SUFFIX))
            path[strlen(path) - strlen(OLDLAYERS_SUFFIX)] = '\0';
        if (!HasSuffix(path, LAYERS_SUFFIX))
            strcat(path, LAYERS_SUFFIX);
        /* Into the shared drawer: its path there is the name the icons
           keep, which must fit. */
        {
            char dir[1024];
            size_t dl;

            if (SharedDir(dir, sizeof(dir)) && strncasecmp(path, dir, (dl = strlen(dir))) == 0 &&
                path[dl] == '/' && strlen(path + dl + 1) >= SHAREDNAMELEN)
            {
                Ask(win, "The path of a shared layer in the shared drawer\n"
                    "must be shorter than %ld characters.", "OK", (APTR)(long)(SHAREDNAMELEN - strlen(LAYERS_SUFFIX)));
                return FALSE;
            }
        }
    }
    else if (HasSuffix(pn, OLDLAYERS_SUFFIX) && strlen(pn) - strlen(OLDLAYERS_SUFFIX) + sizeof(LAYERS_SUFFIX) <= sizeof(path))
    {
        snprintf(path, sizeof(path), "%.*s" LAYERS_SUFFIX, (int)(strlen(pn) - strlen(OLDLAYERS_SUFFIX)), pn);
    }
    else
    {
        strncpy(path, pn, sizeof(path) - 1);
        path[sizeof(path) - 1] = '\0';
    }
    if (m_proj->SaveProject(path) != SUCCESS)
    {
        struct EasyStruct es =
        {
            sizeof(struct EasyStruct), 0, "32BitIconEd",
            "Could not save the icon with its layers\n%s", "OK"
        };
        IIntuition->EasyRequest(win, &es, 0, path);
        ShowDoc();
        return FALSE;
    }
    m_changed = FALSE;
    ShowDoc();
    ExplorerSaved(TRUE, chosen);
    /* A shared layer's file: the icons open with it show it as saved. */
    if (IsSharedDoc(m_proj))
    {
        char rel[EXP_RELLEN];

        if (InProject(m_proj, rel, sizeof(rel)))
            SharedSaved(rel + strlen(SHARED_DIR) + 1);     /* its path there */
    }
    return TRUE;
}

/* Opens an icon saved with its layers (path: an .iced or .iconproject
   file) in a new tab; Save then writes the icon (.info) beside it, with
   the same name. An untouched "Unnamed" icon in the current tab makes
   way for it. */
BOOL CGUI :: OpenLayers(const char *path, BOOL quiet)
{
    CProject *newproj;
    struct Window *win;
    char name[1024], shared[1024];
    int old;
    BOOL untouched;
    size_t n;

    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    newproj = new CProject;
    strncpy(name, path, sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    if (newproj->LoadProject(name, SharedDir(shared, sizeof(shared)) ? shared : NULL) != SUCCESS)
    {
        if (quiet)
        {
            delete newproj;
            return FALSE;
        }
        struct EasyStruct es =
        {
            sizeof(struct EasyStruct), 0, "32BitIconEd",
            "Could not open\n%s", "OK"
        };
        IIntuition->EasyRequest(win, &es, 0, path);
        delete newproj;
        return FALSE;
    }
    /* Save with layers as starts in the file's drawer. */
    n = IDOS->PathPart(name) - name;
    if (n < sizeof(projdrawer))
    {
        memcpy(projdrawer, name, n);
        projdrawer[n] = '\0';
    }
    /* The icon's name: the file's, without .iced. */
    n = strlen(name);
    if (HasSuffix(name, LAYERS_SUFFIX))
        name[n - strlen(LAYERS_SUFFIX)] = '\0';
    else if (HasSuffix(name, OLDLAYERS_SUFFIX))
        name[n - strlen(OLDLAYERS_SUFFIX)] = '\0';
    newproj->SetName(name);
    old = m_curdoc;
    untouched = m_proj != NULL && !m_changed && strcmp(m_proj->GetName(), defname) == 0 &&
        IsListEmpty(&m_undobuffer[0]) && IsListEmpty(&m_undobuffer[1]) && m_proj->GetNumLayers() <= 1;
    if (AddDoc(newproj))
    {
        if (untouched)
        {
            FreeDocAt(old);
            m_curdoc = m_numdocs - 1;
            ShowDoc();
        }
        return TRUE;
    }
    FreeLayersUndo(newproj);
    newproj->FreeIcon();
    delete newproj;
    return FALSE;
}
