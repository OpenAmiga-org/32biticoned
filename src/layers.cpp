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
    Redraw();
    RedrawPreview();
}

void CGUI :: AddLayer()
{
    struct Window *win;
    struct IconLayer *l;
    int cur, s;

    if (m_proj == NULL)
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
    if (IIntuition->EasyRequest(win, &es, 0, m_proj->GetLayer(cur)->name) == 0)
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
    int cur, s, oldstate, oldalpha, x, y, w, h;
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

    /* Both layers must be shown: merging changes what is seen. */
    if (m_proj == NULL || (cur = m_proj->GetCurLayer()) == 0 ||
        m_proj->GetLayer(cur)->hidden || m_proj->GetLayer(cur - 1)->hidden)
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    upperfx = m_proj->LayerHasFx(cur);
    lowerfx = m_proj->LayerHasFx(cur - 1);
    fxtext = upperfx && lowerfx ?
        "The effects of the upper layer are written into its pixels;\n"
        "those of the lower layer then work on the merged pixels." :
        upperfx ? "The effects of the upper layer are written into its pixels." :
        "The effects of the lower layer then work on the merged pixels.";
    if (IIntuition->EasyRequest(win, upperfx || lowerfx ? &esfx : &es, 0,
        m_proj->GetLayer(cur)->name, m_proj->GetLayer(cur - 1)->name,
        m_proj->GetLayer(cur - 1)->name, m_proj->GetLayer(cur)->name, fxtext) == 0)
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
    w = m_proj->GetWidth();
    h = m_proj->GetHeight();
    oldstate = m_state;
    oldalpha = m_alphamode;
    m_alphamode = 0;
    IGraphics->InitRastPort(&rp);
    for (s = 0; s < 2; s++)
    {
        m_state = s;
        ri.Memory = upper;
        rp.BitMap = m_proj->LayerBitMap(cur, s);
        IP96->p96ReadPixelArray(&ri, 0, 0, &rp, 0, 0, SIZE, SIZE);
        /* The upper layer goes on as it looks: with its effects. */
        m_proj->LayerFxPixels(cur, s, upper);
        ReadCurrent(lower);
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                lower[y * SIZE + x] = OverPixel(lower[y * SIZE + x], upper[y * SIZE + x]);
        if (StoreRegion(lower, SIZE, 0, 0, w, h))
            WriteRegion(lower, SIZE, 0, 0, w, h);
        else
            ok = FALSE;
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
    MarkChanged();
    LayersChanged();
}

/* Writes the current layer's effects on the current image into its
   pixels and turns them off: two undo steps, the effects first. */
void CGUI :: ApplyEffects()
{
    struct LayerFx none, old;
    uint32 *buf;
    int cur;

    if (m_proj == NULL || m_proj->IsImage() || m_proj->GetNumLayers() == 0)
        return;
    cur = m_proj->GetCurLayer();
    if (!LayerFxActive(m_proj->GetLayerFx(cur, m_state)))
    {
        IIntuition->DisplayBeep(NULL);
        return;
    }
    CancelStroke();
    if (m_mode == GADID_FILLED_POLYGON)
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
    if (StoreEffects(&old, &none))
    {
        /* Without memory for the pixels' undo step the effects come back. */
        if (!ApplyImage(buf))
        {
            Undo();
            m_proj->SetLayerFx(cur, m_state, &old);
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
    if (m_mode == GADID_FILLED_POLYGON)
        RestoreTemp();
    /* The alpha painted in alpha mode is in the pixels that are copied. */
    if (m_alphamode)
        CopyAlphaToARGB();
    for (i = 0; i < m_proj->GetNumLayers(); i++)
    {
        struct IconLayer *l = m_proj->GetLayer(i);
        struct Node *node;

        IGraphics->BltBitMap(m_proj->LayerBitMap(i, from), 0, 0, m_proj->LayerBitMap(i, to),
            0, 0, SIZE, SIZE, 0xC0, 0xFF, NULL);
        fx = *m_proj->GetLayerFx(i, from);
        m_proj->SetLayerFx(i, to, &fx);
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

void CGUI :: RenameLayer()
{
    struct Window *win;
    struct IconLayer *l;
    Object *req;
    char buf[LAYERNAMELEN];
    uint32 result;

    if (m_proj == NULL || m_proj->GetNumLayers() == 0)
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
    BOOL off;

    if (m_win == NULL || m_layerlist == NULL)
        return;
    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    IIntuition->SetGadgetAttrs(m_layerlist, win, NULL, LISTBROWSER_Labels, ~0, TAG_DONE);
    IListBrowser->FreeListBrowserList(&m_layerlabels);
    /* A picture (image tab) has no layers to show. */
    n = m_proj != NULL && !m_proj->IsImage() ? m_proj->GetNumLayers() : 0;
    cur = m_proj != NULL ? m_proj->GetCurLayer() : 0;
    for (i = n - 1; i >= 0; i--)
        if (m_layercols == NULL)
        {
            /* No columns: the names only. */
            if ((node = IListBrowser->AllocListBrowserNode(1, LBNCA_CopyText, TRUE, LBNCA_Text, m_proj->GetLayer(i)->name, TAG_DONE)) != NULL)
                IExec->AddTail(&m_layerlabels, node);
        }
        else if ((node = IListBrowser->AllocListBrowserNode(3,
            LBNA_CheckBox, TRUE,
            LBNA_Checked, !m_proj->GetLayer(i)->hidden,
            LBNA_Column, 0,
                LBNCA_Text, "",
            LBNA_Column, 1,
                LBNCA_CopyText, TRUE,
                LBNCA_Text, m_proj->GetLayer(i)->name,
            LBNA_Column, 2,
                LBNCA_Text, m_proj->LayerHasFx(i) ? "fx" : "",
            TAG_DONE)) != NULL)
            IExec->AddTail(&m_layerlabels, node);
    IIntuition->SetGadgetAttrs(m_layerlist, win, NULL,
        LISTBROWSER_Labels, &m_layerlabels,
        LISTBROWSER_Selected, n > 0 ? n - 1 - cur : -1,
        LISTBROWSER_MakeVisible, n > 0 ? n - 1 - cur : 0,
        GA_Disabled, n == 0,
    TAG_DONE);
    IIntuition->RefreshGList(m_layerlist, win, NULL, 1);
    off = (m_proj == NULL || m_proj->GetNumLayers() == 0 || m_proj->IsImage());
    IIntuition->RefreshSetGadgetAttrs(m_layergad[0], win, NULL, GA_Disabled, off || n >= MAXLAYERS, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(m_layergad[1], win, NULL, GA_Disabled, off || n <= 1, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(m_layergad[2], win, NULL, GA_Disabled, off || cur == 0 ||
        m_proj->GetLayer(cur)->hidden || m_proj->GetLayer(cur - 1)->hidden, TAG_DONE);
    IIntuition->RefreshSetGadgetAttrs(m_layergad[3], win, NULL, GA_Disabled, off, TAG_DONE);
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
    char name[1024];
    int old;
    BOOL untouched;
    size_t n;

    IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    newproj = new CProject;
    strncpy(name, path, sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    if (newproj->LoadProject(name) != SUCCESS)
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
