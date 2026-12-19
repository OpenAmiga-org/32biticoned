/* Build: the project's icons into build/, with the same drawers. The
   source of an icon is its .iced file, else its .info file. Build makes
   those whose source (or one of its shared layers) is newer than their
   output; Rebuild all first empties build/ and makes them all. The
   shared drawer holds layers, not icons: it is not built, and an icon
   whose shared layer is missing fails. A window shows how it goes. */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/listbrowser.h>
#include <proto/dos.h>
#include "gui.h"
#include "project.h"
#include "workspace.h"

enum {BID_LIST = 1, BID_STATUS, BID_BUTTON};

#define BUILD_DIR   "build"
#define NAMELEN     108     /* a file name, as AmigaOS allows */

/* The icons to build, by their names from the project's drawer. */
struct BuildList
{
    char (*rel)[EXP_RELLEN];
    int n, max;
};

static void AddRel(struct BuildList *bl, const char *rel)
{
    int i;

    for (i = 0; i < bl->n; i++)
        if (strcasecmp(bl->rel[i], rel) == 0)
            return;             /* foo.info and foo.iced: one icon */
    if (bl->n == bl->max)
    {
        char (*more)[EXP_RELLEN] = (char (*)[EXP_RELLEN])realloc(bl->rel, (bl->max + 64) * EXP_RELLEN);

        if (more == NULL)
            return;
        bl->rel = more;
        bl->max += 64;
    }
    snprintf(bl->rel[bl->n++], EXP_RELLEN, "%s", rel);
}

/* The icons in a drawer (path; rel from the project's drawer) and in its
   drawers; build/ in the root is left out. */
static void Collect(struct BuildList *bl, const char *path, const char *rel, int depth)
{
    APTR ctx;
    struct ExamineData *ed;
    char child[1024], crel[EXP_RELLEN], base[NAMELEN];
    size_t len;
    BOOL info;

    if (depth > 32 || (ctx = IDOS->ObtainDirContextTags(EX_StringNameInput, path,
            EX_DataFields, EXF_NAME | EXF_TYPE, TAG_DONE)) == NULL)
        return;
    while ((ed = IDOS->ExamineDir(ctx)) != NULL)
    {
        if (EXD_IS_LINK(ed))
            continue;
        if (EXD_IS_DIRECTORY(ed))
        {
            if (rel[0] == '\0' && (strcasecmp(ed->Name, BUILD_DIR) == 0 || strcasecmp(ed->Name, SHARED_DIR) == 0))
                continue;
            snprintf(child, sizeof(child), "%s", path);
            snprintf(crel, sizeof(crel), "%s%s%s", rel, rel[0] != '\0' ? "/" : "", ed->Name);
            if (IDOS->AddPart(child, ed->Name, sizeof(child)) && strlen(crel) < EXP_RELLEN - 1)
                Collect(bl, child, crel, depth + 1);
            continue;
        }
        if (!EXD_IS_FILE(ed))
            continue;
        if (!(info = HasSuffix(ed->Name, ".info")) && !HasSuffix(ed->Name, LAYERS_SUFFIX))
            continue;
        len = strlen(ed->Name) - (info ? 5 : strlen(LAYERS_SUFFIX));
        if (len == 0 || len >= sizeof(base))
            continue;
        memcpy(base, ed->Name, len);
        base[len] = '\0';
        /* Not the project file's icon, nor build/'s own. */
        if (HasSuffix(base, PROJECT_SUFFIX) || (rel[0] == '\0' && strcasecmp(base, BUILD_DIR) == 0))
            continue;
        snprintf(crel, sizeof(crel), "%s%s%s", rel, rel[0] != '\0' ? "/" : "", base);
        AddRel(bl, crel);
    }
    IDOS->ReleaseDirContext(ctx);
}

/* A file's date; FALSE when it is not there. */
static BOOL FileDate(const char *path, struct DateStamp *ds)
{
    struct ExamineData *ed;

    if ((ed = IDOS->ExamineObjectTags(EX_StringNameInput, path, TAG_DONE)) == NULL)
        return FALSE;
    *ds = ed->Date;
    IDOS->FreeDosObject(DOS_EXAMINEDATA, ed);
    return TRUE;
}

/* Makes the drawers of path (a file) below base that are not there. */
static BOOL MakeDrawers(const char *base, const char *rel)
{
    char path[1024], part[EXP_RELLEN];
    const char *s = rel, *slash;
    BPTR lock;

    snprintf(path, sizeof(path), "%s", base);
    while ((slash = strchr(s, '/')) != NULL)
    {
        snprintf(part, sizeof(part), "%.*s", (int)(slash - s), s);
        if (!IDOS->AddPart(path, part, sizeof(path)))
            return FALSE;
        if (!Exists(path))
        {
            if ((lock = IDOS->CreateDir(path)) == 0)
                return FALSE;
            IDOS->UnLock(lock);
        }
        s = slash + 1;
    }
    return TRUE;
}

/* What became of one icon. */
enum {BUILT, UPTODATE, FAILED, MISSING};

/* One icon: from src (.iced, its shared layers in shareddir, or .info)
   to out (without .info); not when out (with .info) is newer than all
   of them, unless always. MISSING: a shared layer is not there (its
   name in missing). */
static int BuildIcon(const char *src, BOOL iced, const char *out, const char *shareddir, BOOL always,
    char *missing, size_t msize)
{
    char s[1024], o[1024];
    CProject *p = new CProject;
    struct DateStamp sd, od, shd;
    BOOL ok, have;
    int m;

    snprintf(s, sizeof(s), "%s", src);
    snprintf(o, sizeof(o), "%s.info", out);
    have = FileDate(o, &od);
    snprintf(o, sizeof(o), "%s", out);
    /* CompareDates >= 0: the first is not the later one. */
    if (!always && have && FileDate(src, &sd) && IDOS->CompareDates(&sd, &od) >= 0 && !iced)
    {
        delete p;
        return UPTODATE;
    }
    if (iced)
    {
        if (p->LoadProject(s, shareddir) != SUCCESS)
        {
            delete p;
            return FAILED;
        }
        if ((m = p->FirstMissing()) >= 0)
        {
            snprintf(missing, msize, "%s", p->GetLayer(m)->shared);
            FreeLayersUndo(p);
            p->FreeIcon();
            delete p;
            return MISSING;
        }
        if (!always && have && FileDate(src, &sd) && IDOS->CompareDates(&sd, &od) >= 0 &&
            (!p->SharedDate(&shd) || IDOS->CompareDates(&shd, &od) >= 0))
        {
            FreeLayersUndo(p);
            p->FreeIcon();
            delete p;
            return UPTODATE;
        }
        ok = p->SaveIcon(o) != 0;
        FreeLayersUndo(p);
    }
    else
    {
        s[strlen(s) - 5] = '\0';            /* without .info */
        if (p->LoadDiskIcon(s) != SUCCESS)
        {
            delete p;
            return FALSE;
        }
        ok = p->SaveIcon(o) != 0;
    }
    p->FreeIcon();
    delete p;
    return ok ? BUILT : FAILED;
}

/* A line in the window's list. */
static void AddLine(struct Window *win, struct Gadget *list, struct List *labels,
    const char *what, const char *rel)
{
    struct Node *node;

    if ((node = IListBrowser->AllocListBrowserNode(2,
            LBNA_Column, 0, LBNCA_CopyText, TRUE, LBNCA_Text, what,
            LBNA_Column, 1, LBNCA_CopyText, TRUE, LBNCA_Text, rel[0] != '\0' ? rel : "(project)",
        TAG_DONE)) == NULL)
        return;
    IIntuition->SetGadgetAttrs(list, win, NULL, LISTBROWSER_Labels, ~0, TAG_DONE);
    IExec->AddTail(labels, node);
    IIntuition->SetGadgetAttrs(list, win, NULL,
        LISTBROWSER_Labels, labels,
        LISTBROWSER_MakeVisible, node,
    TAG_DONE);
}

/* The icons of entries (rel "" is the whole project): icons, and the
   icons in drawers and their drawers; build/ and the shared drawer
   (layers, not icons, also when it or one of its entries is among
   them) are left out. Returns how many; *rels is freed by the caller
   (NULL when none). */
int CGUI :: CollectIcons(const struct ExpEntry *entries, int count, char (**rels)[EXP_RELLEN])
{
    struct BuildList bl = {NULL, 0, 0};
    char path[1024];
    size_t sl = strlen(SHARED_DIR);

    for (int i = 0; i < count; i++)
    {
        if (strncasecmp(entries[i].rel, SHARED_DIR, sl) == 0 &&
            (entries[i].rel[sl] == '\0' || entries[i].rel[sl] == '/'))
            continue;
        if (entries[i].kind == EXP_DRAWER || entries[i].rel[0] == '\0')
        {
            if (ProjPath(entries[i].rel, "", path, sizeof(path)))
                Collect(&bl, path, entries[i].rel, 0);
        }
        else if (entries[i].kind == EXP_ICON)
            AddRel(&bl, entries[i].rel);
    }
    *rels = bl.rel;
    return bl.n;
}

/* Project/Build (rebuild: Rebuild all, with the root alone) and the
   explorer's Build: icons and drawers (with their drawers) of the
   project; the root (rel "") is all of it. */
void CGUI :: BuildProject(const struct ExpEntry *entries, int count, BOOL rebuild)
{
    struct BuildList bl = {NULL, 0, 0};
    struct List labels;
    struct ColumnInfo *ci;
    struct Requester block;
    struct Gadget *list, *status, *button;
    struct Window *mainwin = MainWindow(), *win;
    Object *wobj;
    char build[1024], src[1024], out[1024], text[160], trel[EXP_RELLEN];
    char shared[1024], missing[SHAREDNAMELEN];
    BOOL haveshared = SharedDir(shared, sizeof(shared));
    int r;
    uint32 sigmask = 0, othersig = 0, result;
    uint16 code;
    int i, n, built = 0, uptodate = 0, failed = 0, changed = 0, cur;
    BOOL all = FALSE;
    BOOL blocked, done = FALSE, stop = FALSE, iced;

    if (m_projfile[0] == '\0' || !ProjPath("", "", build, sizeof(build)) ||
        !IDOS->AddPart(build, BUILD_DIR, sizeof(build)))
        return;

    /* What to build: drawers with their drawers, and icons. */
    bl.n = CollectIcons(entries, count, &bl.rel);
    for (i = 0; i < count; i++)
        if (entries[i].rel[0] == '\0')
            all = TRUE;
    rebuild = rebuild && all;

    /* build/ must be a drawer of its own (not a link, not a file). */
    {
        struct ExamineData *ed = IDOS->ExamineObjectTags(EX_RawStringNameInput, build, TAG_DONE);
        BOOL bad = ed != NULL && (EXD_IS_LINK(ed) || !EXD_IS_DIRECTORY(ed));

        if (ed != NULL)
            IDOS->FreeDosObject(DOS_EXAMINEDATA, ed);
        if (bad)
        {
            Ask(mainwin, "\"build\" in the project's drawer is not a drawer.\nNothing was built.", "OK", NULL);
            free(bl.rel);
            return;
        }
    }

    /* Build reads the files: changed tabs of these icons can be saved
       first. */
    for (i = 0; i < m_numdocs; i++)
    {
        CProject *p = i == m_curdoc ? m_proj : m_docs[i].proj;

        if (!p->IsImage() && (i == m_curdoc ? m_changed : m_docs[i].changed) && InProject(p, trel, sizeof(trel)))
            for (n = 0; n < bl.n; n++)
                if (strcasecmp(bl.rel[n], trel) == 0)
                {
                    changed++;
                    break;
                }
    }
    if (changed > 0)
    {
        int a = Ask(mainwin, "%ld icon(s) to build have changes that are not saved.\n"
            "Build uses the saved files.", "Save and build|Build|Cancel", (APTR)(long)changed);

        if (a == 0)
        {
            free(bl.rel);
            return;
        }
        if (a == 1)
        {
            cur = m_curdoc;
            for (i = 0; i < m_numdocs; i++)
            {
                CProject *p = i == m_curdoc ? m_proj : m_docs[i].proj;

                if (p->IsImage() || !(i == m_curdoc ? m_changed : m_docs[i].changed) || !InProject(p, trel, sizeof(trel)))
                    continue;
                for (n = 0; n < bl.n; n++)
                    if (strcasecmp(bl.rel[n], trel) == 0)
                        break;
                if (n == bl.n)
                    continue;
                SwitchDoc(i);
                if (!SaveDoc(FALSE))
                {
                    free(bl.rel);
                    return;         /* it said why */
                }
            }
            SwitchDoc(cur);
        }
    }

    IExec->NewList(&labels);
    ci = IListBrowser->AllocLBColumnInfo(2,
            LBCIA_Column, 0, LBCIA_Title, "", LBCIA_Weight, 22,
            LBCIA_Column, 1, LBCIA_Title, "Icon", LBCIA_Weight, 80,
        TAG_DONE);
    if (ci == NULL)
    {
        free(bl.rel);
        return;
    }
    wobj = WindowObject,
        WA_Title, rebuild ? "Rebuild all" : "Build",
        WA_ScreenTitle, "32BitIconEd",
        ScreenTag(), m_s,
        WA_CloseGadget, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar, TRUE,
        WA_SizeGadget, TRUE,
        WA_Activate, TRUE,
        WA_StayTop, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_RAWKEY | IDCMP_GADGETUP,
        WINDOW_RefWindow, mainwin,
        WINDOW_Position, WPOS_CENTERWINDOW,
        WINDOW_Layout, VGroupObject,
            LAYOUT_AddChild, status = (struct Gadget *)ButtonObject,
                GA_ID, BID_STATUS,
                GA_ReadOnly, TRUE,
                GA_Text, "",
                BUTTON_Justification, BCJ_LEFT,
                BUTTON_BevelStyle, BVS_NONE,
                BUTTON_Transparent, TRUE,
            EndObject,
            CHILD_WeightedHeight, 0,
            LAYOUT_AddChild, list = (struct Gadget *)ListBrowserObject,
                GA_ID, BID_LIST,
                GA_ReadOnly, TRUE,
                LISTBROWSER_ColumnInfo, ci,
                LISTBROWSER_ColumnTitles, TRUE,
                LISTBROWSER_Labels, &labels,
                LISTBROWSER_Separators, TRUE,
            EndObject,
            CHILD_MinWidth, 420,
            CHILD_MinHeight, 200,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, SpaceObject, EndObject,
                LAYOUT_AddChild, button = (struct Gadget *)ButtonObject,
                    GA_ID, BID_BUTTON, GA_RelVerify, TRUE, GA_Text, "_Stop",
                EndObject,
                CHILD_WeightedWidth, 0,
                CHILD_MinWidth, 100,    /* room for Close */
                LAYOUT_AddChild, SpaceObject, EndObject,
            EndGroup,
            CHILD_WeightedHeight, 0,
        EndGroup,
    EndObject;
    if (wobj == NULL || (win = RA_OpenWindow(wobj)) == NULL)
    {
            if (wobj != NULL)
            IIntuition->DisposeObject(wobj);
        IListBrowser->FreeLBColumnInfo(ci);
        free(bl.rel);
        return;
    }
    IIntuition->SetAttrs(m_win, WA_BusyPointer, TRUE, TAG_DONE);
    IIntuition->InitRequester(&block);
    blocked = mainwin != NULL && IIntuition->Request(&block, mainwin);
    IIntuition->GetAttr(WINDOW_SigMask, wobj, &sigmask);
    IIntuition->GetAttr(WINDOW_SigMask, m_win, &othersig);

    /* Rebuild all: build/ is emptied first. */
    if (rebuild)
    {
        IIntuition->SetGadgetAttrs(status, win, NULL, GA_Text, "Emptying build/...", TAG_DONE);
        if (Exists(build) && !DeleteTree(build, 0))
            AddLine(win, list, &labels, "Failed", "emptying build/");
    }
    {
        BPTR lock;

        if (!Exists(build) && (lock = IDOS->CreateDir(build)) != 0)
            IDOS->UnLock(lock);
    }
    for (i = 0; i < bl.n && !stop; i++)
    {
        /* The window's own messages between icons: Stop, refreshes. */
        while (IIntuition->IDoMethod(m_win, WM_HANDLEINPUT, &code) != WMHI_LASTMSG)
            ;
        while ((result = IIntuition->IDoMethod(wobj, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG)
            if ((result & WMHI_CLASSMASK) == WMHI_CLOSEWINDOW ||
                ((result & WMHI_CLASSMASK) == WMHI_GADGETUP && (result & WMHI_GADGETMASK) == BID_BUTTON) ||
                ((result & WMHI_CLASSMASK) == WMHI_RAWKEY && (result & WMHI_KEYMASK) == 0x45))
                stop = TRUE;
        if (stop)
            break;
        snprintf(text, sizeof(text), "%ld of %ld: %.100s", (long)(i + 1), (long)bl.n, bl.rel[i]);
        IIntuition->SetGadgetAttrs(status, win, NULL, GA_Text, text, TAG_DONE);
        iced = ProjPath(bl.rel[i], LAYERS_SUFFIX, src, sizeof(src)) && Exists(src);
        if (!iced && !(ProjPath(bl.rel[i], ".info", src, sizeof(src)) && Exists(src)))
        {
            failed++;
            AddLine(win, list, &labels, "Not found", bl.rel[i]);
            continue;
        }
        snprintf(out, sizeof(out), "%s", build);
        if (!IDOS->AddPart(out, bl.rel[i], sizeof(out)) || strlen(out) + 6 >= sizeof(out))
        {
            failed++;
            AddLine(win, list, &labels, "Failed", bl.rel[i]);
            continue;
        }
        if (!MakeDrawers(build, bl.rel[i]))
            r = FAILED;
        else
            r = BuildIcon(src, iced, out, haveshared ? shared : NULL, rebuild, missing, sizeof(missing));
        switch (r)
        {
        case BUILT:
            built++;
            AddLine(win, list, &labels, "Built", bl.rel[i]);
            break;
        case UPTODATE:
            uptodate++;     /* the sources are not newer */
            break;
        case MISSING:
            {
                char line[EXP_RELLEN + SHAREDNAMELEN + 40];

                /* An old output would count as up to date later, when
                   a file older than it becomes the shared layer. */
                strcat(out, ".info");
                IDOS->Delete(out);
                failed++;
                snprintf(line, sizeof(line), "%s: missing shared layer %s", bl.rel[i], missing);
                AddLine(win, list, &labels, "Failed", line);
            }
            break;
        default:
            failed++;
            AddLine(win, list, &labels, "Failed", bl.rel[i]);
            break;
        }
    }

    if (stop)
        snprintf(text, sizeof(text), "Stopped: %ld built, %ld failed.", (long)built, (long)failed);
    else if (bl.n == 0)
        snprintf(text, sizeof(text), "There are no icons to build.");
    else
        snprintf(text, sizeof(text), "%ld built, %ld up to date, %ld failed.", (long)built, (long)uptodate, (long)failed);
    IIntuition->SetGadgetAttrs(status, win, NULL, GA_Text, text, TAG_DONE);
    IIntuition->SetGadgetAttrs(button, win, NULL, GA_Text, "_Close", TAG_DONE);
    IIntuition->ActivateWindow(win);
    while (!done)
    {
        IExec->Wait(sigmask | othersig);
        while (IIntuition->IDoMethod(m_win, WM_HANDLEINPUT, &code) != WMHI_LASTMSG)
            ;
        while ((result = IIntuition->IDoMethod(wobj, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG)
            if ((result & WMHI_CLASSMASK) == WMHI_CLOSEWINDOW ||
                ((result & WMHI_CLASSMASK) == WMHI_GADGETUP && (result & WMHI_GADGETMASK) == BID_BUTTON) ||
                ((result & WMHI_CLASSMASK) == WMHI_RAWKEY &&
                    ((result & WMHI_KEYMASK) == 0x45 || (result & WMHI_KEYMASK) == 0x44 || (result & WMHI_KEYMASK) == 0x43)))
                done = TRUE;
    }
    if (blocked)
        IIntuition->EndRequest(&block, mainwin);
    IIntuition->SetAttrs(m_win, WA_BusyPointer, FALSE, TAG_DONE);
    IIntuition->DisposeObject(wobj);
    IListBrowser->FreeListBrowserList(&labels);
    IListBrowser->FreeLBColumnInfo(ci);
    free(bl.rel);
}
