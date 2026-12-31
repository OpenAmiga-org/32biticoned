/* Projects (docs/workspace.md): the project file (.icedp), the start
   window, the Project menu and the session (the open tabs). */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <libraries/asl.h>
#include <libraries/gadtools.h>
#include <gadgets/listbrowser.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/asl.h>
#include <proto/gadtools.h>
#include <proto/listbrowser.h>
#include <proto/wb.h>
#include <proto/graphics.h>
#include <graphics/modeid.h>
#include <graphics/displayinfo.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>
#include "gui.h"
#include "config.h"
#include "project.h"
#include "workspace.h"

extern char defname[];

/* ---- The project file ----------------------------------------------------

   <name>.icedp, an IFF file (EA IFF 85), FORM ICDP: chunks of a
   4-character id, a 32-bit big endian size and the data, padded to an
   even length. A reader skips chunks it does not know, so later
   versions can add chunks (window layout, per-file settings) without
   breaking this one.
     TABS: uint32 current tab, uint32 count, then count file names
           (NUL-terminated, relative to the project's drawer).
     OPTS: uint32 flags (PROJF_...).
     EXPW: uint32 the explorer's share of the window's width, per mille
           (50..600).
     TRNS: uint32 count, then count times: 32 bytes, the transparent
           colours of a palette picture (bit i of byte i / 8 for colour
           i), and the picture's name (NUL-terminated, relative).
     ISIZ: uint32 count, then count times: uint32 width, height and fit
           (FIT_..., with FIT_OWNSIZE for the picture's own size and
           FIT_SHARP for sharp pixels) of
           the last icon made from a picture, and the
           picture's name.
     NSIZ: uint32 width, height: the size last chosen for New Icon.
     EXPL: the explorer as it was: uint32 the first row shown, int32 the
           current entry's kind (-1: none), uint32 count and the selected
           entries (the current one first), uint32 count and the open
           drawers; names NUL-terminated, relative. */

#define ICDP_ID(a, b, c, d) (((uint32)(a) << 24) | ((uint32)(b) << 16) | ((uint32)(c) << 8) | (uint32)(d))
#define ICDP_FORM       ICDP_ID('F', 'O', 'R', 'M')
#define ICDP_MAGIC      ICDP_ID('I', 'C', 'D', 'P')
#define ICDP_TABS       ICDP_ID('T', 'A', 'B', 'S')
#define ICDP_OPTS       ICDP_ID('O', 'P', 'T', 'S')
#define ICDP_EXPW       ICDP_ID('E', 'X', 'P', 'W')
#define ICDP_TRNS       ICDP_ID('T', 'R', 'N', 'S')
#define ICDP_ISIZ       ICDP_ID('I', 'S', 'I', 'Z')
#define ICDP_NSIZ       ICDP_ID('N', 'S', 'I', 'Z')
#define ICDP_EXPL       ICDP_ID('E', 'X', 'P', 'L')
#define ICDP_MAXSIZE    (1024 * 1024)

static char projdirs[1024] = "";       /* where New/Open project start */

static uint32 GetU32(const uint8 *p)
{
    return ((uint32)p[0] << 24) | ((uint32)p[1] << 16) | ((uint32)p[2] << 8) | p[3];
}

static void PutU32(uint8 *p, uint32 v)
{
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

/* The contents of a project file, as read. */
struct ProjFile
{
    uint8 *data;
    const char *tabs[MAXDOCS];
    uint32 numtabs, current, flags, expwidth;
    const uint8 *trns;          /* the TRNS chunk's data, or NULL */
    uint32 trnssize;
    const uint8 *isiz;          /* the ISIZ chunk's data, or NULL */
    uint32 isizsize;
    uint32 neww, newh;          /* NSIZ, or 0 */
    const uint8 *expl;          /* the EXPL chunk's data, or NULL */
    uint32 explsize;
};

/* Reads a project file; FALSE if it is not one. */
static BOOL ReadProjFile(const char *path, struct ProjFile *pf)
{
    BPTR fh;
    int32 len;
    uint32 off, id, size, i, n, formend;
    const char *s, *end;

    memset(pf, 0, sizeof(*pf));
    if ((fh = IDOS->Open(path, MODE_OLDFILE)) == 0)
        return FALSE;
    if ((pf->data = (uint8 *)malloc(ICDP_MAXSIZE)) == NULL)
    {
        IDOS->Close(fh);
        return FALSE;
    }
    len = IDOS->Read(fh, pf->data, ICDP_MAXSIZE);
    IDOS->Close(fh);
    if (len < 12 || len >= ICDP_MAXSIZE || GetU32(pf->data) != ICDP_FORM || GetU32(pf->data + 8) != ICDP_MAGIC)
    {
        free(pf->data);
        pf->data = NULL;
        return FALSE;
    }
    /* The FORM's end: within what was read. */
    formend = GetU32(pf->data + 4);
    formend = formend < (uint32)len - 8 ? formend + 8 : (uint32)len;
    for (off = 12; off + 8 <= formend; off += 8 + size + (size & 1))
    {
        id = GetU32(pf->data + off);
        size = GetU32(pf->data + off + 4);
        if (size > formend - off - 8)
            break;
        if (id == ICDP_TABS && size >= 8)
        {
            pf->current = GetU32(pf->data + off + 8);
            n = GetU32(pf->data + off + 12);
            s = (const char *)pf->data + off + 16;
            end = (const char *)pf->data + off + 8 + size;
            for (i = 0; i < n && pf->numtabs < MAXDOCS && s < end; i++)
            {
                const char *z = (const char *)memchr(s, '\0', end - s);

                if (z == NULL)
                    break;
                pf->tabs[pf->numtabs++] = s;
                s = z + 1;
            }
        }
        else if (id == ICDP_OPTS && size >= 4)
            pf->flags = GetU32(pf->data + off + 8);
        else if (id == ICDP_EXPW && size >= 4)
            pf->expwidth = GetU32(pf->data + off + 8);
        else if (id == ICDP_TRNS && size >= 4)
        {
            pf->trns = pf->data + off + 8;
            pf->trnssize = size;
        }
        else if (id == ICDP_ISIZ && size >= 4)
        {
            pf->isiz = pf->data + off + 8;
            pf->isizsize = size;
        }
        else if (id == ICDP_EXPL && size >= 16)
        {
            pf->expl = pf->data + off + 8;
            pf->explsize = size;
        }
        else if (id == ICDP_NSIZ && size >= 8)
        {
            pf->neww = GetU32(pf->data + off + 8);
            pf->newh = GetU32(pf->data + off + 12);
        }
    }
    return TRUE;
}

/* Locks without "Please insert volume" requesters: a project on a disk
   that is not mounted is simply not found. */
BPTR QuietLock(const char *path)
{
    APTR oldwin = IDOS->SetProcWindow((APTR)-1);
    BPTR lock = IDOS->Lock(path, SHARED_LOCK);

    IDOS->SetProcWindow(oldwin);
    return lock;
}

/* The full name of an existing file or drawer (assigns resolved). */
BOOL FullName(const char *path, char *out, int32 size)
{
    BPTR lock;
    BOOL ok;

    if ((lock = QuietLock(path)) == 0)
        return FALSE;
    ok = IDOS->NameFromLock(lock, out, size);
    IDOS->UnLock(lock);
    return ok;
}

BOOL Exists(const char *path)
{
    BPTR lock;

    if ((lock = QuietLock(path)) == 0)
        return FALSE;
    IDOS->UnLock(lock);
    return TRUE;
}

/* The complete new file tmp takes path's place. The old one is kept as
   path.bak until then, and comes back if the new one cannot be named.
   FALSE when it cannot: normally tmp deleted and the old file as it
   was; if even putting the old one back fails, tmp and path.bak stay
   (path missing) so that nothing is lost. */
BOOL ReplaceFile(const char *tmp, const char *path)
{
    char bak[1100];
    BOOL had;

    if ((size_t)snprintf(bak, sizeof(bak), "%s.bak", path) >= sizeof(bak))
    {
        IDOS->Delete(tmp);
        return FALSE;
    }
    /* One left over (delete-protected) must not stop every save. */
    IDOS->SetProtection(bak, 0);
    IDOS->Delete(bak);
    had = Exists(path);
    if (had && !IDOS->Rename(path, bak))
    {
        IDOS->Delete(tmp);
        return FALSE;
    }
    if (!IDOS->Rename(tmp, path))
    {
        /* The old file back; if even that fails, the new one stays as
           it is (path.bak has the old one). */
        if (!had || IDOS->Rename(bak, path))
            IDOS->Delete(tmp);
        return FALSE;
    }
    if (had)
    {
        IDOS->SetProtection(bak, 0);
        IDOS->Delete(bak);
    }
    return TRUE;
}

/* Writes a file through name.tmp, so a failed write leaves the old file
   as it was. */
BOOL WriteSafely(const char *path, const void *data, int32 len)
{
    char tmp[1040];
    BPTR fh;
    BOOL ok = FALSE;

    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if ((fh = IDOS->Open(tmp, MODE_NEWFILE)) != 0)
    {
        ok = IDOS->Write(fh, data, len) == len;
        if (!IDOS->Close(fh))
            ok = FALSE;
    }
    if (!ok)
    {
        IDOS->Delete(tmp);
        return FALSE;
    }
    return ReplaceFile(tmp, path);
}

/* A project's name: its file's name without .icedp. */
static void ProjName(const char *path, char *out, size_t size)
{
    const char *f = IDOS->FilePart(path);
    size_t n = strlen(f);

    if (HasSuffix(f, PROJECT_SUFFIX))
        n -= strlen(PROJECT_SUFFIX);
    if (n >= size)
        n = size - 1;
    memcpy(out, f, n);
    out[n] = '\0';
}

/* The Progress window and its line of text. */
static Object *busywin, *busytext;
static char busyhead[300], busyline[300];
static BOOL busyfailed;     /* it could not open: not tried again */
#define BUSYCHARS 52        /* a longer line keeps its end */

/* The start window while it is open (the main window hidden behind
   it): requesters go on it. */
static struct Window *startwin;

int Ask(struct Window *win, const char *text, const char *gadgets, APTR arg)
{
    struct EasyStruct es =
    {
        sizeof(struct EasyStruct), 0, "32BitIconEd", (STRPTR)text, (STRPTR)gadgets
    };

    return IIntuition->EasyRequest(startwin != NULL ? startwin : win, &es, 0, arg);
}

struct Window *CGUI :: MainWindow()
{
    struct Window *win = NULL;

    if (m_win != NULL)
        IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
    return win;
}

/* The file a tab is kept as: its .iced file, else its .info file;
   FALSE for an icon that was never saved. */
static BOOL TabFile(CProject *p, char *out, size_t size)
{
    if (p == NULL)
        return FALSE;
    if (p->IsImage())
        snprintf(out, size, "%s", p->GetName());    /* the picture itself */
    else if (p->GetProjName()[0] != '\0')
        snprintf(out, size, "%s", p->GetProjName());
    else if (strcmp(p->GetName(), defname) != 0)
        snprintf(out, size, "%s.info", p->GetName());
    else
        return FALSE;
    return TRUE;
}

/* Writes the open project's file: the tabs whose files lie in the
   project's drawers, and the options. */
BOOL CGUI :: SaveSession()
{
    char path[1024], full[1024], prefix[1030];
    uint8 *buf;
    size_t plen, len, tabsat;
    uint32 count = 0, current = 0;
    size_t explsize;
    BOOL ok;
    int i;

    if (m_projfile[0] == '\0')
        return TRUE;
    /* The explorer as it is now. */
    if (m_hasexplorer)
        KeepExplorerState();
    explsize = ExplorerStateSize() + 8;
    /* Header 12, TABS 16 + up to MAXDOCS names of at most 1022 bytes
       with their NULs (the prefix has 2 or more), OPTS 12, EXPW 12,
       NSIZ 16. */
    if ((buf = (uint8 *)malloc(52 + MAXDOCS * 1024 + 24 + 16 + explsize + m_numpicset * (32 + 12 + 2 * EXP_RELLEN))) == NULL)
        return FALSE;
    StoreExplorerWidth();
    snprintf(prefix, sizeof(prefix), "%s%s", m_projroot, m_projroot[strlen(m_projroot) - 1] == ':' ? "" : "/");
    plen = strlen(prefix);
    PutU32(buf, ICDP_FORM);
    PutU32(buf + 8, ICDP_MAGIC);
    PutU32(buf + 12, ICDP_TABS);
    tabsat = 12;
    len = 28;
    for (i = 0; i < m_numdocs; i++)
    {
        if (!TabFile(i == m_curdoc ? m_proj : m_docs[i].proj, path, sizeof(path)) ||
            !FullName(path, full, sizeof(full)) ||
            strncasecmp(full, prefix, plen) != 0 || full[plen] == '\0')
            continue;
        if (i == m_curdoc)
            current = count;
        strcpy((char *)buf + len, full + plen);
        len += strlen(full + plen) + 1;
        count++;
    }
    PutU32(buf + tabsat + 4, len - tabsat - 8);
    PutU32(buf + tabsat + 8, current);
    PutU32(buf + tabsat + 12, count);
    /* Chunks are padded to an even length. */
    if (len & 1)
        buf[len++] = 0;
    PutU32(buf + len, ICDP_OPTS);
    PutU32(buf + len + 4, 4);
    PutU32(buf + len + 8, m_projflags);
    len += 12;
    PutU32(buf + len, ICDP_EXPW);
    PutU32(buf + len + 4, 4);
    PutU32(buf + len + 8, (uint32)m_expshare);
    len += 12;
    if (m_newiconw != 0)
    {
        PutU32(buf + len, ICDP_NSIZ);
        PutU32(buf + len + 4, 8);
        PutU32(buf + len + 8, (uint32)m_newiconw);
        PutU32(buf + len + 12, (uint32)m_newiconh);
        len += 16;
    }
    /* The per-picture settings: TRNS for the transparent colours, ISIZ
       for the icon sizes. Within what ReadProjFile reads; the rest is
       not kept. */
    for (int c = 0; c < 2; c++)
    {
        uint32 flag = c == 0 ? PSF_MASK : PSF_SIZE, n = 0, data = c == 0 ? 32 : 12;
        size_t at = len;

        for (i = 0; i < m_numpicset; i++)
            if ((m_picset[i].flags & flag) != 0)
                n++;
        if (n == 0 || len + 12 >= ICDP_MAXSIZE - 1)
            continue;
        PutU32(buf + len, c == 0 ? ICDP_TRNS : ICDP_ISIZ);
        len += 12;
        n = 0;
        for (i = 0; i < m_numpicset; i++)
        {
            if ((m_picset[i].flags & flag) == 0)
                continue;
            if (len + data + strlen(m_picset[i].rel) + 1 >= ICDP_MAXSIZE - 1)
                break;
            if (c == 0)
                memcpy(buf + len, m_picset[i].mask, 32);
            else
            {
                PutU32(buf + len, m_picset[i].iw);
                PutU32(buf + len + 4, m_picset[i].ih);
                PutU32(buf + len + 8, m_picset[i].fit);
            }
            strcpy((char *)buf + len + data, m_picset[i].rel);
            len += data + strlen(m_picset[i].rel) + 1;
            n++;
        }
        PutU32(buf + at + 4, len - at - 8);
        PutU32(buf + at + 8, n);
        if (len & 1)
            buf[len++] = 0;
    }
    /* The explorer last: the settings above matter more, if the file
       is full. */
    if (len + explsize < ICDP_MAXSIZE - 1)
    {
        size_t n = ExplorerStateWrite(buf + len + 8);

        PutU32(buf + len, ICDP_EXPL);
        PutU32(buf + len + 4, n);
        len += 8 + n;
        if (len & 1)
            buf[len++] = 0;
    }
    PutU32(buf + 4, len - 8);
    ok = WriteSafely(m_projfile, buf, len);
    free(buf);
    if (!ok)
        Ask(MainWindow(), "Could not save the project file\n%s", "OK", m_projfile);
    return ok;
}

/* ---- Per-picture settings ------------------------------------------- */

void CGUI :: FreePicSettings()
{
    free(m_picset);
    m_picset = NULL;
    m_numpicset = m_maxpicset = 0;
}

/* A picture's entry (rel: its name from the project's drawer); with add,
   made when there is none. NULL: none (or no memory). */
struct PicSetting *CGUI :: PicEntry(const char *rel, BOOL add)
{
    struct PicSetting *ps;
    int i;

    for (i = 0; i < m_numpicset; i++)
        if (strcasecmp(m_picset[i].rel, rel) == 0)
            return &m_picset[i];
    if (!add || strlen(rel) >= EXP_RELLEN || rel[0] == '\0')
        return NULL;
    if (m_numpicset == m_maxpicset)
    {
        if ((ps = (struct PicSetting *)realloc(m_picset, (m_maxpicset + 16) * sizeof(*ps))) == NULL)
            return NULL;
        m_picset = ps;
        m_maxpicset += 16;
    }
    ps = &m_picset[m_numpicset++];
    memset(ps, 0, sizeof(*ps));
    strcpy(ps->rel, rel);
    return ps;
}

/* The transparent colours chosen for a palette picture of the project;
   FALSE when none were. */
BOOL CGUI :: GetPicSetting(const char *rel, uint8 *mask)
{
    struct PicSetting *ps = PicEntry(rel, FALSE);

    if (ps == NULL || (ps->flags & PSF_MASK) == 0)
        return FALSE;
    memcpy(mask, ps->mask, 32);
    return TRUE;
}

void CGUI :: SetPicSetting(const char *rel, const uint8 *mask)
{
    struct PicSetting *ps = PicEntry(rel, TRUE);

    if (ps == NULL)
        return;
    memcpy(ps->mask, mask, 32);
    ps->flags |= PSF_MASK;
}

/* The size of the last icon made from a picture of the project. */
BOOL CGUI :: GetPicSize(const char *rel, int32 *w, int32 *h, int32 *fit)
{
    struct PicSetting *ps = PicEntry(rel, FALSE);

    if (ps == NULL || (ps->flags & PSF_SIZE) == 0)
        return FALSE;
    *w = ps->iw;
    *h = ps->ih;
    *fit = ps->fit;
    return TRUE;
}

void CGUI :: SetPicSize(const char *rel, int32 w, int32 h, int32 fit)
{
    struct PicSetting *ps = PicEntry(rel, TRUE);

    if (ps == NULL)
        return;
    ps->iw = w;
    ps->ih = h;
    ps->fit = fit;
    ps->flags |= PSF_SIZE;
}

/* A picture or drawer was moved or renamed: its settings (for a drawer,
   those of the pictures in it) go with it. */
void CGUI :: MovePicSettings(const char *oldrel, const char *newrel, BOOL drawer)
{
    size_t ol = strlen(oldrel);
    char rel[EXP_RELLEN * 2];

    /* Old settings under the new name (a file deleted outside iconed)
       would hide the moved ones. */
    if (strcasecmp(oldrel, newrel) != 0)
        DeletePicSettings(newrel, drawer);
    for (int i = 0; i < m_numpicset; i++)
    {
        if (strcasecmp(m_picset[i].rel, oldrel) == 0)
            snprintf(rel, sizeof(rel), "%s", newrel);
        else if (drawer && strncasecmp(m_picset[i].rel, oldrel, ol) == 0 && m_picset[i].rel[ol] == '/')
            snprintf(rel, sizeof(rel), "%s%s", newrel, m_picset[i].rel + ol);
        else
            continue;
        if (strlen(rel) < EXP_RELLEN)
            strcpy(m_picset[i].rel, rel);
    }
}

/* A picture or drawer was copied: the copy gets its settings (for a
   drawer, those of the pictures in it). */
void CGUI :: CopyPicSettings(const char *oldrel, const char *newrel, BOOL drawer)
{
    size_t ol = strlen(oldrel);
    char rel[EXP_RELLEN * 2];
    struct PicSetting old, *ps;
    int n;

    DeletePicSettings(newrel, drawer);
    n = m_numpicset;
    for (int i = 0; i < n; i++)
    {
        if (strcasecmp(m_picset[i].rel, oldrel) == 0)
            snprintf(rel, sizeof(rel), "%s", newrel);
        else if (drawer && strncasecmp(m_picset[i].rel, oldrel, ol) == 0 && m_picset[i].rel[ol] == '/')
            snprintf(rel, sizeof(rel), "%s%s", newrel, m_picset[i].rel + ol);
        else
            continue;
        old = m_picset[i];      /* PicEntry may move the list */
        if (strlen(rel) < EXP_RELLEN && (ps = PicEntry(rel, TRUE)) != NULL)
        {
            *ps = old;
            strcpy(ps->rel, rel);
        }
    }
}

/* A picture or drawer was deleted: its settings go too. */
void CGUI :: DeletePicSettings(const char *rel, BOOL drawer)
{
    size_t rl = strlen(rel);

    for (int i = 0; i < m_numpicset; )
        if (strcasecmp(m_picset[i].rel, rel) == 0 ||
            (drawer && strncasecmp(m_picset[i].rel, rel, rl) == 0 && m_picset[i].rel[rl] == '/'))
            m_picset[i] = m_picset[--m_numpicset];
        else
            i++;
}

/* Frees every tab: no icon is open afterwards. */
void CGUI :: FreeAllDocs()
{
    if (m_curdoc >= 0)
    {
        StoreDoc();
        while (m_numdocs > 0)
            FreeDocAt(m_numdocs - 1);
    }
    m_curdoc = -1;
    m_proj = NULL;
    m_undobm[0] = m_undobm[1] = NULL;
    m_currentop[0] = m_currentop[1] = NULL;
    m_changed = FALSE;
    m_viewdown = FALSE;
    m_symdrag = 0;
    m_begin = FALSE;
    ClearSelection();
}

/* Closes every tab and the project (its session is saved first). Asks
   first when a tab has changes; FALSE if the user says no. */
BOOL CGUI :: CloseAll()
{
    int i, n = 0;

    for (i = 0; i < m_numdocs; i++)
        if (i == m_curdoc ? m_changed : m_docs[i].changed)
            n++;
    if (n > 0 && Ask(MainWindow(), "%ld icon(s) have changes that are not saved.", "Close anyway|Cancel", (APTR)n) == 0)
        return FALSE;
    SaveSession();
    FreeAllDocs();
    FreePicSettings();
    m_projfile[0] = m_projroot[0] = '\0';
    m_projflags = 0;
    m_newiconw = m_newiconh = 0;
    ForgetExplorerState();
    return TRUE;
}

/* Project/Close project: back to quick mode. */
BOOL CGUI :: CloseProject()
{
    if (m_projfile[0] == '\0' || !CloseAll())
        return FALSE;
    RefreshMenus();
    ShowDoc();
    return TRUE;
}

/* Opens a project: closes what is open, then opens the tabs of the
   project's last session. */
void CGUI :: Progress(const char *fmt, ...)
{
    struct Window *ref, *win = NULL;
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(busyline, sizeof(busyline), fmt, ap);
    va_end(ap);
    if (busywin != NULL && strlen(busyline) > BUSYCHARS)
    {
        size_t n = strlen(busyline);

        memmove(busyline + 3, busyline + n - (BUSYCHARS - 3), BUSYCHARS - 3 + 1);
        memcpy(busyline, "...", 3);
    }
    if (busywin != NULL)
    {
        IIntuition->GetAttr(WINDOW_Window, busywin, (uint32 *)&win);
        if (win != NULL)
            IIntuition->RefreshSetGadgetAttrs((struct Gadget *)busytext, win, NULL, GA_Text, busyline, TAG_DONE);
        return;
    }
    if (m_s == NULL || busyfailed)
        return;
    /* The first line: what the first call says; the second the steps. */
    strcpy(busyhead, busyline);
    busyline[0] = '\0';
    /* Over the start window while it is up, else over the main window. */
    ref = startwin != NULL ? startwin : m_hidden ? NULL : MainWindow();
    busywin = WindowObject,
        WA_Title, "32BitIconEd",
        WA_ScreenTitle, "32BitIconEd",
        ScreenTag(), m_s,
        WA_DragBar, TRUE,
        WA_DepthGadget, TRUE,
        WA_Activate, FALSE,
        WA_BusyPointer, TRUE,
        WA_IDCMP, 0,
        ref != NULL ? WINDOW_RefWindow : TAG_IGNORE, ref,
        WINDOW_Position, ref != NULL ? WPOS_CENTERWINDOW : WPOS_CENTERSCREEN,
        WINDOW_Layout, VGroupObject,
            LAYOUT_SpaceOuter, TRUE,
            LAYOUT_AddChild, ButtonObject,
                GA_ReadOnly, TRUE,
                GA_Underscore, 0,
                GA_Text, busyhead,
                BUTTON_BevelStyle, BVS_NONE,
                BUTTON_Justification, BCJ_LEFT,
            EndObject,
            LAYOUT_AddChild, busytext = ButtonObject,
                GA_ReadOnly, TRUE,
                GA_Underscore, 0,
                GA_Text, busyline,
                BUTTON_BevelStyle, BVS_NONE,
                BUTTON_Justification, BCJ_LEFT,
            EndObject,
            CHILD_MinWidth, 440,
        EndGroup,
    EndObject;
    if (busywin == NULL || IIntuition->IDoMethod(busywin, WM_OPEN) == 0)
    {
        if (busywin != NULL)
            IIntuition->DisposeObject(busywin);
        busywin = busytext = NULL;
        busyfailed = TRUE;
        return;
    }
    if (m_win != NULL)
        IIntuition->SetAttrs(m_win, WA_BusyPointer, TRUE, TAG_DONE);
}

/* The main window's messages while a dialog blocks it (refreshes); a
   click on it (to the front, over the dialog) brings the dialog back. */
void CGUI :: DrainBlocked(Object *dlg)
{
    struct Window *w = NULL;
    uint32 result;
    uint16 code;
    BOOL front = FALSE;

    if (m_win == NULL)
        return;
    while ((result = IIntuition->IDoMethod(m_win, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG)
        if ((result & WMHI_CLASSMASK) == WMHI_ACTIVE)
            front = TRUE;
    if (front && dlg != NULL)
    {
        IIntuition->GetAttr(WINDOW_Window, dlg, (uint32 *)&w);
        if (w != NULL)
        {
            IIntuition->WindowToFront(w);
            IIntuition->ActivateWindow(w);
        }
    }
}

void CGUI :: Block(BOOL on)
{
    struct Window *win;

    if (on)
    {
        if (m_blockdepth++ > 0)
            return;
        m_blockwin = NULL;
        if (m_win == NULL)
            return;
        IIntuition->SetAttrs(m_win, WA_BusyPointer, TRUE, TAG_DONE);
        IIntuition->GetAttr(WINDOW_Window, m_win, (uint32 *)&win);
        if (win != NULL)
        {
            IIntuition->InitRequester(&m_blockreq);
            if (IIntuition->Request(&m_blockreq, win))
                m_blockwin = win;
        }
        return;
    }
    if (m_blockdepth == 0 || --m_blockdepth > 0)
        return;
    if (m_blockwin != NULL)
        IIntuition->EndRequest(&m_blockreq, m_blockwin);
    m_blockwin = NULL;
    if (m_win != NULL)
        IIntuition->SetAttrs(m_win, WA_BusyPointer, FALSE, TAG_DONE);
}

BOOL CGUI :: ProgressShown()
{
    return busywin != NULL;
}

void CGUI :: ProgressDone()
{
    busyfailed = FALSE;
    if (busywin == NULL)
        return;
    IIntuition->DisposeObject(busywin);
    busywin = busytext = NULL;
    if (m_win != NULL)
        IIntuition->SetAttrs(m_win, WA_BusyPointer, FALSE, TAG_DONE);
}

BOOL CGUI :: OpenProjectFile(const char *path)
{
    struct ProjFile pf;
    char full[1024], file[1024];
    int index[MAXDOCS];
    uint32 i, missing = 0;

    if (!FullName(path, full, sizeof(full)))
    {
        Ask(MainWindow(), "The project\n%s\ncannot be found: its drawer was moved or\ndeleted, or its disk is not mounted.", "OK", (APTR)path);
        return FALSE;
    }
    /* The open project again: its tabs as they are now. */
    if (m_projfile[0] != '\0' && strcasecmp(full, m_projfile) == 0)
        SaveSession();
    if (!ReadProjFile(full, &pf))
    {
        Ask(MainWindow(), "%s\nis not an iconed project file.", "OK", full);
        return FALSE;
    }
    if (!CloseAll())
    {
        free(pf.data);
        return FALSE;
    }
    Progress("Opening the project %s...", (const char *)IDOS->FilePart(full));
    strcpy(m_projfile, full);
    strcpy(m_projroot, full);
    *IDOS->PathPart(m_projroot) = '\0';
    m_projflags = pf.flags;
    if (pf.neww >= 16 && pf.neww <= 256 && pf.newh >= 16 && pf.newh <= 256)
    {
        m_newiconw = (int32)pf.neww;
        m_newiconh = (int32)pf.newh;
    }
    m_expshare = pf.expwidth >= 50 && pf.expwidth <= 600 ? (int32)pf.expwidth : 150;
    m_expfresh = TRUE;      /* the window is built again with it */
    /* The drawers that were open, the selection, the scroll. */
    if (pf.expl != NULL)
        ExplorerStateRead(pf.expl, pf.explsize);
    if (pf.trns != NULL)
    {
        const uint8 *s = pf.trns + 4, *end = pf.trns + pf.trnssize;
        uint32 n = GetU32(pf.trns);

        for (i = 0; i < n && end - s > 32; i++)
        {
            const char *z = (const char *)memchr(s + 32, '\0', end - s - 32);

            if (z == NULL)
                break;
            SetPicSetting((const char *)s + 32, s);
            s = (const uint8 *)z + 1;
        }
    }
    if (pf.isiz != NULL)
    {
        const uint8 *s = pf.isiz + 4, *end = pf.isiz + pf.isizsize;
        uint32 n = GetU32(pf.isiz), fit;
        int32 iw, ih;

        for (i = 0; i < n && end - s > 12; i++)
        {
            const char *z = (const char *)memchr(s + 12, '\0', end - s - 12);

            if (z == NULL)
                break;
            iw = (int32)GetU32(s);
            ih = (int32)GetU32(s + 4);
            fit = GetU32(s + 8);
            if (iw >= 16 && iw <= 256 && ih >= 16 && ih <= 256 && (fit & ~(uint32)(FIT_OWNSIZE | FIT_SHARP)) <= FIT_ONE)
                SetPicSize((const char *)s + 12, iw, ih, (int32)fit);
            s = (const uint8 *)z + 1;
        }
    }
    /* CloseAll has emptied the tree; the new window fills it. */
    m_cfg->AddRecent(full);
    m_cfg->SaveConfig(this);
    for (i = 0; i < pf.numtabs; i++)
    {
        index[i] = -1;
        Progress("Icon %lu of %lu: %s", (unsigned long)i + 1, (unsigned long)pf.numtabs, pf.tabs[i]);
        strcpy(file, m_projroot);
        /* Only inside the project (a hand-made file may name others). */
        if (strchr(pf.tabs[i], ':') == NULL && pf.tabs[i][0] != '/' && strstr(pf.tabs[i], "//") == NULL &&
            IDOS->AddPart(file, pf.tabs[i], sizeof(file)) && OpenPath(file, TRUE))
            index[i] = m_curdoc;
        else
            missing++;
    }
    if (pf.current < pf.numtabs && index[pf.current] >= 0)
        SwitchDoc(index[pf.current]);
    free(pf.data);
    RefreshMenus();
    ShowDoc();
    if (missing > 0)
    {
        ProgressDone();
        Ask(MainWindow(), "%ld icon(s) of the project's last session\ncould not be opened.", "OK", (APTR)missing);
    }
    /* The explorer is filled next (SyncExplorer), then ProgressDone. */
    Progress("Reading the project's drawers");
    return TRUE;
}

/* Project/New project: asks for the drawer and the name, makes the
   project file, the build drawer and the shared drawer, and opens the
   project. */
BOOL CGUI :: NewProject(Object *refwin)
{
    struct FileRequester *req;
    struct Window *win = NULL;
    char dir[1024], name[256], path[1024];
    BPTR lock;
    BOOL got = FALSE;

    IIntuition->GetAttr(WINDOW_Window, refwin, (uint32 *)&win);
    if ((req = (struct FileRequester *)IAsl->AllocAslRequest(ASL_FileRequest, NULL)) == NULL)
        return FALSE;
    if (IAsl->AslRequestTags(req, ASLFR_Window, win,
            ASLFR_TitleText, "New project: choose its drawer and type its name",
            ASLFR_DoSaveMode, TRUE, ASLFR_RejectIcons, TRUE,
            ASLFR_InitialDrawer, projdirs, ASLFR_InitialFile, "", TAG_DONE))
    {
        snprintf(dir, sizeof(dir), "%s", req->fr_Drawer);
        snprintf(name, sizeof(name), "%s", req->fr_File);
        got = TRUE;
    }
    IAsl->FreeAslRequest(req);
    if (!got)
        return FALSE;
    if (HasSuffix(name, PROJECT_SUFFIX))
        name[strlen(name) - strlen(PROJECT_SUFFIX)] = '\0';
    if (strpbrk(name, ":/") != NULL)
    {
        Ask(win, "Type only the project's name in the File field;\nchoose its drawer above.", "OK", NULL);
        return FALSE;
    }
    /* No drawer: the current one. A drawer typed into the requester that is not there yet is made. */
    if ((lock = QuietLock(dir)) == 0)
        lock = IDOS->CreateDir(dir);
    if (lock == 0 || !IDOS->NameFromLock(lock, dir, sizeof(dir)))
    {
        if (lock != 0)
            IDOS->UnLock(lock);
        Ask(win, "Could not use the drawer\n%s", "OK", dir);
        return FALSE;
    }
    IDOS->UnLock(lock);
    snprintf(projdirs, sizeof(projdirs), "%s", dir);
    if (name[0] == '\0')
    {
        /* No name typed: the drawer's (or the volume's) name. */
        snprintf(name, sizeof(name), "%s", IDOS->FilePart(dir));
        if (name[0] == '\0')
        {
            snprintf(name, sizeof(name), "%s", dir);
            if (strchr(name, ':') != NULL)
                *strchr(name, ':') = '\0';
        }
    }
    strcpy(path, dir);
    if (!IDOS->AddPart(path, name, sizeof(path) - sizeof(PROJECT_SUFFIX)))
        return FALSE;
    strcat(path, PROJECT_SUFFIX);
    if (Exists(path))
    {
        if (Ask(win, "%s\nis a project already.", "Open it|Cancel", path) == 0)
            return FALSE;
        return OpenProjectFile(path);
    }
    /* An empty project file first: nothing is closed if it fails. */
    {
        uint8 empty[40];

        PutU32(empty, ICDP_FORM);
        PutU32(empty + 4, sizeof(empty) - 8);
        PutU32(empty + 8, ICDP_MAGIC);
        PutU32(empty + 12, ICDP_TABS);
        PutU32(empty + 16, 8);
        PutU32(empty + 20, 0);
        PutU32(empty + 24, 0);
        PutU32(empty + 28, ICDP_OPTS);
        PutU32(empty + 32, 4);
        PutU32(empty + 36, 0);
        if (!WriteSafely(path, empty, sizeof(empty)))
        {
            Ask(win, "Could not write the project file\n%s", "OK", path);
            return FALSE;
        }
    }
    if (!CloseAll())
    {
        IDOS->Delete(path);
        return FALSE;
    }
    /* build/: where Build will write the icons; .shared/: the shared
       drawer, there from the start (Shared in the explorer). */
    {
        static const char *const made[] = {"build", SHARED_DIR};
        char sub[1024];

        for (size_t i = 0; i < sizeof(made) / sizeof(made[0]); i++)
        {
            strcpy(sub, dir);
            if (IDOS->AddPart(sub, made[i], sizeof(sub)) && !Exists(sub) && (lock = IDOS->CreateDir(sub)) != 0)
                IDOS->UnLock(lock);
        }
    }
    return OpenProjectFile(path);
}

/* Project/Open project: a project file, or a drawer with one in it. */
BOOL CGUI :: OpenProjectDialog(Object *refwin)
{
    struct FileRequester *req;
    struct Window *win = NULL;
    char path[1024], found[256] = "";
    BOOL got = FALSE;

    IIntuition->GetAttr(WINDOW_Window, refwin, (uint32 *)&win);
    if ((req = (struct FileRequester *)IAsl->AllocAslRequest(ASL_FileRequest, NULL)) == NULL)
        return FALSE;
    if (IAsl->AslRequestTags(req, ASLFR_Window, win,
            ASLFR_TitleText, "Open project",
            ASLFR_DoPatterns, TRUE, ASLFR_InitialPattern, "#?" PROJECT_SUFFIX,
            ASLFR_RejectIcons, TRUE, ASLFR_InitialDrawer, projdirs, TAG_DONE))
    {
        snprintf(path, sizeof(path), "%s", req->fr_Drawer);
        snprintf(projdirs, sizeof(projdirs), "%s", req->fr_Drawer);
        if (req->fr_File[0] != '\0')
            snprintf(found, sizeof(found), "%s", req->fr_File);
        got = TRUE;
    }
    IAsl->FreeAslRequest(req);
    if (!got)
        return FALSE;
    if (found[0] == '\0')
    {
        /* A drawer: its project file. */
        APTR ctx;
        struct ExamineData *ed;

        if ((ctx = IDOS->ObtainDirContextTags(EX_StringNameInput, path, EX_DataFields, EXF_NAME | EXF_TYPE, TAG_DONE)) != NULL)
        {
            while (found[0] == '\0' && (ed = IDOS->ExamineDir(ctx)) != NULL)
                if (EXD_IS_FILE(ed) && HasSuffix(ed->Name, PROJECT_SUFFIX))
                    snprintf(found, sizeof(found), "%s", ed->Name);
            IDOS->ReleaseDirContext(ctx);
        }
        if (found[0] == '\0')
        {
            Ask(win, "There is no project file (" PROJECT_SUFFIX ") in\n%s", "OK", path);
            return FALSE;
        }
    }
    if (!IDOS->AddPart(path, found, sizeof(path)))
        return FALSE;
    return OpenProjectFile(path);
}

/* ---- The menus -------------------------------------------------------- */

#define ADDMENU(t, l, k, f, mx, ud) \
    do { \
        nm[n].nm_Type = (t); nm[n].nm_Label = (STRPTR)(l); nm[n].nm_CommKey = (STRPTR)(k); \
        nm[n].nm_Flags = (f); nm[n].nm_MutualExclude = (mx); nm[n].nm_UserData = (APTR)(ud); n++; \
    } while (0)

/* The menu strip, with the recent projects in the Project menu. */
struct Menu *CGUI :: BuildMenus()
{
    struct NewMenu *nm = m_newmenu;
    struct Menu *strip;
    char pname[64];
    int n = 0, i;
    BOOL open = m_projfile[0] != '\0';

    ADDMENU(NM_TITLE, "Project", 0, 0, 0, 0);
    ADDMENU(NM_ITEM, "New Project...", 0, 0, 0, PCMD_NEW);
    ADDMENU(NM_ITEM, "Open Project...", 0, 0, 0, PCMD_OPEN);
    ADDMENU(NM_ITEM, "Close Project", 0, open ? 0 : NM_ITEMDISABLED, 0, PCMD_CLOSE);
    ADDMENU(NM_ITEM, "Add to Project...", 0, NM_ITEMDISABLED, 0, PCMD_ADD);
    if (m_cfg->GetNumRecent() > 0)
    {
        ADDMENU(NM_ITEM, NM_BARLABEL, 0, 0, 0, 0);
        for (i = 0; i < m_cfg->GetNumRecent(); i++)
        {
            const char *p = m_cfg->GetRecent(i);

            ProjName(p, pname, sizeof(pname));
            snprintf(m_recentlabel[i], sizeof(m_recentlabel[i]), "%s  (%.*s)", pname,
                (int)(IDOS->PathPart(p) - p), p);
            ADDMENU(NM_ITEM, m_recentlabel[i], 0, 0, 0, PCMD_RECENT + i);
        }
    }
    ADDMENU(NM_ITEM, NM_BARLABEL, 0, 0, 0, 0);
    ADDMENU(NM_ITEM, "Build", "B", open ? 0 : NM_ITEMDISABLED, 0, PCMD_BUILD);
    ADDMENU(NM_ITEM, "Rebuild All", 0, open ? 0 : NM_ITEMDISABLED, 0, PCMD_REBUILD);
    ADDMENU(NM_ITEM, "Project Settings...", 0, open ? 0 : NM_ITEMDISABLED, 0, PCMD_SETTINGS);
    ADDMENU(NM_ITEM, NM_BARLABEL, 0, 0, 0, 0);
    ADDMENU(NM_ITEM, "Quit", "Q", 0, 0, PCMD_QUIT);

    /* The current tab (item numbers: ITEM_... in gui.h). */
    ADDMENU(NM_TITLE, "Icon", 0, 0, 0, 0);
    ADDMENU(NM_ITEM, "New Icon", "N", 0, 0, 0);
    ADDMENU(NM_ITEM, "New Icon from Picture...", 0, NM_ITEMDISABLED, 0, 0);
    ADDMENU(NM_ITEM, NM_BARLABEL, 0, 0, 0, 0);
    ADDMENU(NM_ITEM, "Open...", "O", 0, 0, 0);
    ADDMENU(NM_ITEM, NM_BARLABEL, 0, 0, 0, 0);
    ADDMENU(NM_ITEM, "Save Icon", "S", 0, 0, 0);
    ADDMENU(NM_ITEM, "Save Icon as...", "A", 0, 0, 0);
    ADDMENU(NM_ITEM, "Save with Layers", "L", 0, 0, 0);
    ADDMENU(NM_ITEM, "Save with Layers as...", 0, 0, 0, 0);
    ADDMENU(NM_ITEM, "Export Icon...", 0, NM_ITEMDISABLED, 0, 0);
    ADDMENU(NM_ITEM, "Icon Size...", "K", 0, 0, 0);
    ADDMENU(NM_ITEM, "Trim...", 0, 0, 0, 0);
    ADDMENU(NM_ITEM, "Centre", 0, 0, 0, 0);
    ADDMENU(NM_ITEM, "Edit Icon Data...", "I", 0, 0, 0);
    ADDMENU(NM_ITEM, NM_BARLABEL, 0, 0, 0, 0);
    ADDMENU(NM_ITEM, "Close Icon", "W", 0, 0, 0);

    /* Undo, Redo, Copy and Paste of the current tab (ITEM_... in gui.h);
       their keys are Ctrl's too. While the explorer has the focus, Cut,
       Copy and Paste work on its entries instead. */
    ADDMENU(NM_TITLE, "Edit", 0, 0, 0, 0);
    ADDMENU(NM_ITEM, "Undo", "Z", 0, 0, 0);
    ADDMENU(NM_ITEM, "Redo", "Y", 0, 0, 0);
    ADDMENU(NM_ITEM, NM_BARLABEL, 0, 0, 0, 0);
    ADDMENU(NM_ITEM, "Cut", "X", NM_ITEMDISABLED, 0, 0);
    ADDMENU(NM_ITEM, "Copy", "C", 0, 0, 0);
    ADDMENU(NM_ITEM, "Copy Merged", "M", 0, 0, 0);
    ADDMENU(NM_ITEM, "Paste", "V", 0, 0, 0);

    /* The screen, the preview background and the colours: the Settings
       window. */
    ADDMENU(NM_TITLE, "Settings", 0, 0, 0, 0);
    ADDMENU(NM_ITEM, "Settings...", 0, 0, 0, 0);
    ADDMENU(NM_END, 0, 0, 0, 0, 0);

    if ((strip = IGadTools->CreateMenus(nm, TAG_DONE)) != NULL &&
        !IGadTools->LayoutMenus(strip, m_vi, GTMN_NewLookMenus, TRUE, TAG_DONE))
    {
        IGadTools->FreeMenus(strip);
        strip = NULL;
    }
    return strip;
}

/* Puts up a new menu strip (after the project or the recent list
   changed). */
void CGUI :: RefreshMenus()
{
    struct Menu *strip;
    struct Window *win = MainWindow();

    /* Off the window first: BuildMenus rewrites the labels it uses. */
    if (win != NULL)
        IIntuition->ClearMenuStrip(win);
    if ((strip = BuildMenus()) == NULL)
    {
        if (win != NULL && m_menustrip != NULL)
            IIntuition->ResetMenuStrip(win, m_menustrip);
        return;
    }
    IIntuition->SetAttrs(m_win, WINDOW_MenuStrip, strip, TAG_DONE);
    if (m_menustrip != NULL)
        IGadTools->FreeMenus(m_menustrip);
    m_menustrip = strip;
    /* The new strip has every icon item on: set them again. */
    m_gadsoff = 2;
    UpdateGadgets();
    UpdateProjectItems();
    UpdateClipGadgets();
}

/* Turns a Project menu item (found by its PCMD_) on or off. */
void CGUI :: ProjectItem(uint32 cmd, BOOL on)
{
    struct Window *win = MainWindow();
    struct MenuItem *item;
    int i = 0;

    if (win == NULL || m_menustrip == NULL)
        return;
    for (item = m_menustrip->FirstItem; item != NULL; item = item->NextItem, i++)
        if ((uint32)GTMENUITEM_USERDATA(item) == cmd)
        {
            if (on)
                IIntuition->OnMenu(win, FULLMENUNUM(MENU_PROJECT, i, NOSUB));
            else
                IIntuition->OffMenu(win, FULLMENUNUM(MENU_PROJECT, i, NOSUB));
            return;
        }
}

/* What depends on the project and the current tab: Add to project (a tab
   from outside it), Export (a project icon with its .iced file), and
   Save with layers (not needed for a project icon: Save writes its .iced
   file; a tab from outside the project saves as in quick mode). */
void CGUI :: UpdateProjectItems()
{
    static const int layerids[] = {GADID_SAVELAYERS, GADID_SAVELAYERSAS};
    struct Window *win = MainWindow();
    BOOL open = m_projfile[0] != '\0', inproj;
    unsigned int i;

    if (win == NULL)
        return;
    inproj = InProject(m_proj, NULL, 0);
    IIntuition->RefreshSetGadgetAttrs(m_gad[GADID_BUILD], win, NULL, GA_Disabled, !open, TAG_DONE);
    ProjectItem(PCMD_ADD, open && m_proj != NULL && !inproj && !m_proj->IsImage());
    if (inproj && m_proj->GetProjName()[0] != '\0')
        IIntuition->OnMenu(win, FULLMENUNUM(MENU_ICON, ITEM_EXPORT, NOSUB));
    else
        IIntuition->OffMenu(win, FULLMENUNUM(MENU_ICON, ITEM_EXPORT, NOSUB));
    for (i = 0; i < sizeof(layerids) / sizeof(layerids[0]); i++)
        IIntuition->RefreshSetGadgetAttrs(m_gad[layerids[i]], win, NULL, GA_Disabled,
            inproj || m_proj == NULL || m_proj->IsImage(), TAG_DONE);
    if (inproj || m_proj == NULL || m_proj->IsImage())
    {
        IIntuition->OffMenu(win, FULLMENUNUM(MENU_ICON, ITEM_SAVELAYERS, NOSUB));
        IIntuition->OffMenu(win, FULLMENUNUM(MENU_ICON, ITEM_SAVELAYERSAS, NOSUB));
    }
    else
    {
        IIntuition->OnMenu(win, FULLMENUNUM(MENU_ICON, ITEM_SAVELAYERS, NOSUB));
        IIntuition->OnMenu(win, FULLMENUNUM(MENU_ICON, ITEM_SAVELAYERSAS, NOSUB));
    }
}

/* A pick in the Project menu; TRUE when iconed is to quit. */
BOOL CGUI :: ProjectMenu(uint32 cmd)
{
    char path[RECENTLEN];

    switch (cmd)
    {
    case PCMD_NEW:
        NewProject(m_win);
        break;
    case PCMD_OPEN:
        OpenProjectDialog(m_win);
        break;
    case PCMD_CLOSE:
        CloseProject();
        break;
    case PCMD_ADD:
        AddToProject();
        break;
    case PCMD_SETTINGS:
        ProjectSettings();
        break;
    case PCMD_BUILD:
    case PCMD_REBUILD:
        BuildProject(&m_exproot, 1, cmd == PCMD_REBUILD);
        break;
    case PCMD_QUIT:
        if (ConfirmQuit())
        {
            SaveSession();
            return TRUE;
        }
        break;
    default:
        if (cmd >= PCMD_RECENT && cmd < (uint32)(PCMD_RECENT + m_cfg->GetNumRecent()))
        {
            strcpy(path, m_cfg->GetRecent(cmd - PCMD_RECENT));
            OpenProjectFile(path);
        }
        break;
    }
    return FALSE;
}

/* ---- The start window -------------------------------------------------- */

enum {SW_LIST = 1, SW_OPEN, SW_REMOVE, SW_NEW, SW_OTHER, SW_NONE};

/* The recent projects as list entries: name, drawer, "not found". */
static void FillRecent(struct List *list, CConfig *cfg)
{
    struct Node *node;
    char name[64], dir[RECENTLEN];
    int i;

    IExec->NewList(list);
    for (i = 0; i < cfg->GetNumRecent(); i++)
    {
        const char *p = cfg->GetRecent(i);

        ProjName(p, name, sizeof(name));
        snprintf(dir, sizeof(dir), "%.*s", (int)(IDOS->PathPart(p) - p), p);
        if ((node = IListBrowser->AllocListBrowserNode(3,
                LBNA_Column, 0, LBNCA_CopyText, TRUE, LBNCA_Text, name,
                LBNA_Column, 1, LBNCA_CopyText, TRUE, LBNCA_Text, dir,
                LBNA_Column, 2, LBNCA_Text, Exists(p) ? "" : "not found",
                TAG_DONE)) != NULL)
            IExec->AddTail(list, node);
    }
}

/* The window at start: open a recent project, make or open another, or
   go on without a project (quick mode). */
void CGUI :: StartWindow()
{
    struct List labels;
    struct ColumnInfo *ci;
    struct Gadget *list, *openb, *removeb;
    struct Window *mainw = MainWindow(), *win;
    Object *sw;
    uint32 sigmask, othersig = 0, result, sel, event;
    uint16 code;
    int n;
    BOOL done = FALSE, act;

    FillRecent(&labels, m_cfg);
    n = m_cfg->GetNumRecent();
    /* The picture above the list, as wide and high as it (kept with the
       other images until they are freed); none when it can't be read. */
    if (m_splash == NULL)
        m_splash = MakeImage("PROGDIR:Images/splash", NULL);
    ci = IListBrowser->AllocLBColumnInfo(3,
            LBCIA_Column, 0, LBCIA_Title, "Project", LBCIA_Weight, 28,
            LBCIA_Column, 1, LBCIA_Title, "Drawer", LBCIA_Weight, 50,
            LBCIA_Column, 2, LBCIA_Title, "", LBCIA_Weight, 22,
        TAG_DONE);
    sw = WindowObject,
        WA_Title, "32BitIconEd: Projects",
        WA_ScreenTitle, "32BitIconEd",
        ScreenTag(), m_s,
        WA_CloseGadget, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar, TRUE,
        WA_SizeGadget, TRUE,
        WA_Activate, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_RAWKEY | IDCMP_GADGETUP,
        WINDOW_RefWindow, mainw,
        WINDOW_Position, m_hidden ? WPOS_CENTERSCREEN : WPOS_CENTERWINDOW,
        WINDOW_Layout, VGroupObject,
            LAYOUT_HorizAlignment, LALIGN_CENTER,
            m_splash != NULL ? LAYOUT_AddImage : TAG_IGNORE, m_splash,
            m_splash != NULL ? CHILD_NoDispose : TAG_IGNORE, TRUE,
            m_splash != NULL ? CHILD_WeightedHeight : TAG_IGNORE, 0,
            m_splash != NULL ? CHILD_WeightedWidth : TAG_IGNORE, 0,
            LAYOUT_AddChild, VGroupObject,
                LAYOUT_BevelStyle, BVS_GROUP,
                LAYOUT_Label, "Recent projects",
                LAYOUT_AddChild, list = (struct Gadget *)ListBrowserObject,
                    GA_ID, SW_LIST,
                    GA_RelVerify, TRUE,
                    LISTBROWSER_ColumnInfo, ci,
                    LISTBROWSER_ColumnTitles, TRUE,
                    LISTBROWSER_Labels, &labels,
                    LISTBROWSER_ShowSelected, TRUE,
                    LISTBROWSER_Selected, n > 0 ? 0 : -1,
                EndObject,
                CHILD_MinWidth, 480,
                CHILD_MinHeight, 160,
                LAYOUT_AddChild, HGroupObject,
                    LAYOUT_AddChild, openb = (struct Gadget *)ButtonObject,
                        GA_ID, SW_OPEN, GA_RelVerify, TRUE, GA_Text, "_Open",
                        GA_Disabled, n == 0,
                    EndObject,
                    CHILD_WeightedWidth, 0,
                    LAYOUT_AddChild, removeb = (struct Gadget *)ButtonObject,
                        GA_ID, SW_REMOVE, GA_RelVerify, TRUE, GA_Text, "_Remove from list",
                        GA_Disabled, n == 0,
                    EndObject,
                    CHILD_WeightedWidth, 0,
                    LAYOUT_AddChild, SpaceObject, EndObject,
                EndObject,
                CHILD_WeightedHeight, 0,
            EndObject,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, ButtonObject,
                    GA_ID, SW_NEW, GA_RelVerify, TRUE, GA_Text, "_New project...",
                EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, ButtonObject,
                    GA_ID, SW_OTHER, GA_RelVerify, TRUE, GA_Text, "Open o_ther...",
                EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
                LAYOUT_AddChild, ButtonObject,
                    GA_ID, SW_NONE, GA_RelVerify, TRUE, GA_Text, "No pro_ject",
                EndObject,
                CHILD_WeightedWidth, 0,
            EndObject,
            CHILD_WeightedHeight, 0,
        EndObject,
    EndObject;
    if (sw == NULL || (win = (struct Window *)IIntuition->IDoMethod(sw, WM_OPEN)) == NULL)
    {
        if (sw != NULL)
            IIntuition->DisposeObject(sw);
        IListBrowser->FreeListBrowserList(&labels);
        if (ci != NULL)
            IListBrowser->FreeLBColumnInfo(ci);
        return;
    }
    startwin = win;
    Block(TRUE);
    IIntuition->GetAttr(WINDOW_SigMask, sw, &sigmask);
    IIntuition->GetAttr(WINDOW_SigMask, m_win, &othersig);
    while (!done)
    {
        IExec->Wait(sigmask | othersig);
        /* Keep the main window's messages flowing (refreshes). */
        DrainBlocked(sw);
        while (!done && (result = IIntuition->IDoMethod(sw, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG)
        {
            act = FALSE;
            sel = (uint32)-1;
            IIntuition->GetAttr(LISTBROWSER_Selected, (Object *)list, &sel);
            switch (result & WMHI_CLASSMASK)
            {
            case WMHI_CLOSEWINDOW:
                done = TRUE;
                break;
            case WMHI_RAWKEY:
                code = result & WMHI_KEYMASK;
                if (code == 0x45)                       /* Esc */
                    done = TRUE;
                else if (code == 0x44 || code == 0x43)  /* Return, Enter */
                    act = TRUE;
                else if ((code == 0x4C || code == 0x4D) && n > 0)   /* up, down */
                {
                    int s = (int32)sel < 0 ? 0 : (int)sel + (code == 0x4C ? -1 : 1);

                    if (s < 0)
                        s = 0;
                    if (s >= n)
                        s = n - 1;
                    IIntuition->RefreshSetGadgetAttrs(list, win, NULL, LISTBROWSER_Selected, s,
                        LISTBROWSER_MakeVisible, s, TAG_DONE);
                }
                break;
            case WMHI_GADGETUP:
                switch (result & WMHI_GADGETMASK)
                {
                case SW_LIST:
                    event = 0;
                    IIntuition->GetAttr(LISTBROWSER_RelEvent, (Object *)list, &event);
                    if (event == LBRE_DOUBLECLICK)
                        act = TRUE;
                    break;
                case SW_OPEN:
                    act = TRUE;
                    break;
                case SW_REMOVE:
                    if ((int32)sel >= 0 && (int)sel < n)
                    {
                        IIntuition->SetGadgetAttrs(list, win, NULL, LISTBROWSER_Labels, ~0, TAG_DONE);
                        IListBrowser->FreeListBrowserList(&labels);
                        m_cfg->RemoveRecent(sel);
                        m_cfg->SaveConfig(this);
                        FillRecent(&labels, m_cfg);
                        n = m_cfg->GetNumRecent();
                        if ((int)sel >= n)
                            sel = n - 1;
                        IIntuition->RefreshSetGadgetAttrs(list, win, NULL, LISTBROWSER_Labels, &labels,
                            LISTBROWSER_Selected, n > 0 ? sel : (uint32)-1, TAG_DONE);
                        IIntuition->RefreshSetGadgetAttrs(openb, win, NULL, GA_Disabled, n == 0, TAG_DONE);
                        IIntuition->RefreshSetGadgetAttrs(removeb, win, NULL, GA_Disabled, n == 0, TAG_DONE);
                        RefreshMenus();
                    }
                    break;
                case SW_NEW:
                    if (NewProject(sw))
                        done = TRUE;
                    break;
                case SW_OTHER:
                    if (OpenProjectDialog(sw))
                        done = TRUE;
                    break;
                case SW_NONE:
                    done = TRUE;
                    break;
                }
                break;
            }
            if (act && (int32)sel >= 0 && (int)sel < n)
            {
                char path[RECENTLEN];

                strcpy(path, m_cfg->GetRecent(sel));
                if (OpenProjectFile(path))
                    done = TRUE;
            }
        }
    }
    IIntuition->DisposeObject(sw);
    startwin = NULL;
    IListBrowser->FreeListBrowserList(&labels);
    if (ci != NULL)
        IListBrowser->FreeLBColumnInfo(ci);
    Block(FALSE);
}

/* The main window, hidden while the start window was open, shown as the
   choice there made it: with a project, the explorer is put in first, so
   the window is seen only once and whole. */
BOOL CGUI :: ShowMainWindow()
{
    struct Window *win;

    if (!m_hidden)
        return m_win != NULL;
    m_hidden = FALSE;
    /* A window built again (no explorer could be added) opens shown. */
    if (!SyncExplorer() || (win = MainWindow()) == NULL)
    {
        ProgressDone();
        SaveSession();
        return FALSE;
    }
    ProgressDone();
    IIntuition->ShowWindow(win, WINDOW_FRONTMOST);
    IIntuition->ActivateWindow(win);
    ScreenNote();
    return TRUE;
}

/* ---- Starting on a file, and icons dropped on the window -------------- */

/* The path of an object Workbench passes (a drawer lock and a name):
   name.info is its icon; a disk comes with no name, its icon is
   Disk.info. */
static BOOL ArgPath(BPTR lock, const char *name, char *out, int32 size)
{
    BPTR parent;

    if (lock == 0 || !IDOS->NameFromLock(lock, out, size))
        return FALSE;
    if (name != NULL && name[0] != '\0')
        return IDOS->AddPart(out, name, size);
    /* No name: the lock is the object itself, a drawer (its icon is
       name.info beside it) or a disk (Disk.info in its root). */
    if ((parent = IDOS->ParentDir(lock)) == 0)
        return IDOS->AddPart(out, "Disk", size);
    IDOS->UnLock(parent);
    return TRUE;
}

/* Opens the files iconed was started on, from Workbench (the icons
   it was the default tool of, or shift-clicked with) or the Shell
   (iconed <file> ...), in quick mode, or a project (.icedp) with its
   tabs. FALSE when none could be opened:
   then the start window comes. */
BOOL CGUI :: OpenArgs(int argc, char **argv)
{
    char path[1024];
    int i, n = 0, pass;

    /* A project first (pass 0), then the rest (pass 1), which would
       otherwise be closed by the project opening. */
    for (pass = 0; pass < 2; pass++)
    {
        if (argc == 0)
        {
            struct WBStartup *wbs = (struct WBStartup *)argv;

            /* sm_ArgList[0] is iconed itself. */
            for (i = 1; wbs != NULL && i < wbs->sm_NumArgs; i++)
                if (ArgPath(wbs->sm_ArgList[i].wa_Lock, wbs->sm_ArgList[i].wa_Name, path, sizeof(path)) &&
                    HasSuffix(path, PROJECT_SUFFIX) == (pass == 0) && OpenObject(path, FALSE))
                    n++;
        }
        else
        {
            for (i = 1; i < argc; i++)
            {
                snprintf(path, sizeof(path), "%s", argv[i]);
                if (HasSuffix(path, PROJECT_SUFFIX) == (pass == 0) && OpenObject(path, FALSE))
                    n++;
            }
        }
    }
    return n > 0;
}

/* Icons dropped on the window: each opens in a new tab. The paths are
   taken first and the message answered, so Workbench does not wait
   while iconed loads (or shows a requester). */
void CGUI :: AppMessages()
{
    struct AppMessage *am;
    char (*paths)[1024];
    int i, n;

    if (m_appport == NULL)
        return;
    while ((am = (struct AppMessage *)IExec->GetMsg(m_appport)) != NULL)
    {
        n = 0;
        paths = NULL;
        if (am->am_Type == AMTYPE_APPWINDOW && am->am_NumArgs > 0 &&
            (paths = (char (*)[1024])malloc(am->am_NumArgs * 1024)) != NULL)
            for (i = 0; i < am->am_NumArgs; i++)
                if (ArgPath(am->am_ArgList[i].wa_Lock, am->am_ArgList[i].wa_Name, paths[n], 1024))
                    n++;
        IExec->ReplyMsg((struct Message *)am);
        /* A project first, as in OpenArgs. */
        for (i = 0; i < n; i++)
            if (HasSuffix(paths[i], PROJECT_SUFFIX))
                OpenObject(paths[i], FALSE);
        for (i = 0; i < n; i++)
            if (!HasSuffix(paths[i], PROJECT_SUFFIX))
                OpenObject(paths[i], FALSE);
        free(paths);
    }
}

/* ---- The screen ----------------------------------------------------------

   iconed opens on Workbench, or on a screen of its own when the settings
   say so. That screen is 32-bit even when Workbench is not. A Workbench
   with a palette (8-bit or less) shows 32-bit icons too badly to edit
   them, so then it is always the own screen. */

enum {SWHY_NONE, SWHY_PALETTE, SWHY_PENS};

extern struct BitMap *g_friendbm;
extern char scrname[];

static struct Screen *g_uiscreen;

UWORD UIPen(int which)
{
    struct DrawInfo *dri;
    UWORD pen = (which == TEXTPEN || which == SHADOWPEN) ? 1 : 0;

    if (g_uiscreen != NULL && (dri = IIntuition->GetScreenDrawInfo(g_uiscreen)) != NULL)
    {
        if (which < (int)dri->dri_NumPens)
            pen = dri->dri_Pens[which];
        IIntuition->FreeScreenDrawInfo(g_uiscreen, dri);
    }
    return pen;
}

/* Dark Mode: the pens and the first 16 colours of iconed's own screen.
   0 background, 1 text, 2 bright edge, 3 dark edge, 4 fill (selected),
   5 text on fill, 6 inside of gadgets, 7 important text, 8 disabled
   text, 9 menus and screen bar, 10 dark trim, 11 half bright, 12 the
   inactive window, 13 inactive text, 14 half dark, 15 unused. */
static const UWORD darkpens[NUMDRIPENS + 1] = {
    0, 3, 1, 2, 3, 4, 5, 0, 7, 1, 9, 10,        /* DETAILPEN - BARTRIMPEN */
    2, 6, 11, 3, 2, 3, 12, 13, 11, 3,           /* BARCONTOURPEN - INACTIVEFILLSHADOWPEN */
    0, 8, 11, 14, 9, 1, 2, 3, 4, 5, 2, 3,       /* DISABLEDPEN - SELECTSHADOWPEN */
    1, 4, 8, 0, 1, 7, 11, 14, 3, 3, 3,          /* GLYPHPEN - INACTIVEFILLFLATPEN */
    (UWORD)~0};
/* The 16 colours, from the Settings window, as SA_Colors32 takes them. */
static ULONG darkcolors[16 * 3 + 2];

static void DarkColors()
{
    darkcolors[0] = 16 << 16 | 0;
    for (int i = 0; i < 16; i++)
    {
        uint32 c = g_uicol.rgb[UIC_DARK0 + i];

        darkcolors[1 + i * 3] = ((c >> 16) & 0xFF) * 0x01010101UL;
        darkcolors[2 + i * 3] = ((c >> 8) & 0xFF) * 0x01010101UL;
        darkcolors[3 + i * 3] = (c & 0xFF) * 0x01010101UL;
    }
    darkcolors[1 + 16 * 3] = 0;
}

enum {SSET_OK, SSET_FAILED, SSET_NOPENS};

/* Gets what iconed needs of m_s: the bitmap friend, the menus and the
   palette pens. SSET_NOPENS when only the pens could not be had. */
int CGUI :: ScreenSetup()
{
    int result = SSET_FAILED;

    g_friendbm = m_s->RastPort.BitMap;
    g_uiscreen = m_s;
    if ((m_vi = IGadTools->GetVisualInfo(m_s, TAG_DONE)) != NULL)
    {
        if ((m_menustrip = BuildMenus()) != NULL)
        {
            if (ObtainPens(m_cfg))
                return SSET_OK;
            result = SSET_NOPENS;
            IGadTools->FreeMenus(m_menustrip);
            m_menustrip = NULL;
        }
        IGadTools->FreeVisualInfo(m_vi);
        m_vi = NULL;
    }
    g_friendbm = NULL;
    g_uiscreen = NULL;
    return result;
}

/* Opens iconed's own screen (own TRUE) or takes Workbench, with the
   menus and pens; FALSE when neither can be had. */
BOOL CGUI :: OpenScreenPart(BOOL own)
{
    /* Depth 24 is a true colour mode (ARGB too: depth is not bits per
       pixel); the deepest there is, when there is none. */
    static const uint32 depths[] = {24, 16, 15};
    struct Screen *wb;
    struct DimensionInfo dims;
    uint32 w = 0, h = 0, id = INVALID_ID, depth = 0, monitor = 0;
    BOOL dark = m_cfg->GetDark();
    int i;

    m_screenforced = FALSE;
    if ((wb = IIntuition->LockPubScreen("Workbench")) != NULL)
    {
        w = wb->Width;
        h = wb->Height;
        monitor = IGraphics->GetVPModeID(&wb->ViewPort) & MONITOR_ID_MASK;
        if (IGraphics->GetBitMapAttr(wb->RastPort.BitMap, BMA_DEPTH) <= 8)
        {
            m_screenforced = TRUE;
            m_screenwhy = SWHY_PALETTE;
            own = TRUE;
        }
        if (!own)
        {
            int r;

            m_s = wb;
            m_ownscreen = FALSE;
            if ((r = ScreenSetup()) == SSET_OK)
                return TRUE;
            m_s = NULL;
            if (r == SSET_NOPENS)
            {
                /* Its pens are all taken. */
                m_screenforced = TRUE;
                m_screenwhy = SWHY_PENS;
            }
        }
    }
    /* The deepest mode of Workbench's size, on its monitor. */
    if (w > 0)
        for (i = 0; i < 3 && id == INVALID_ID; i++)
            id = IGraphics->BestModeID(
                BIDTAG_MonitorID, monitor,
                BIDTAG_NominalWidth, w,
                BIDTAG_NominalHeight, h,
                BIDTAG_MinDepth, depths[i],
            TAG_DONE);
    if (id != INVALID_ID)
    {
        if (IGraphics->GetDisplayInfoData(NULL, (UBYTE *)&dims, sizeof(dims), DTAG_DIMS, id) > 0)
            depth = dims.MaxDepth;
        else
            id = INVALID_ID;
    }
    if (dark)
        DarkColors();
    if (id != INVALID_ID)
        m_s = IIntuition->OpenScreenTags(NULL,
            SA_LikeWorkbench, TRUE,
            SA_DisplayID, id,
            SA_Depth, depth,
            SA_Width, w,
            SA_Height, h,
            SA_Title, scrname,
            dark ? SA_Pens : TAG_IGNORE, darkpens,
            dark ? SA_Colors32 : TAG_IGNORE, darkcolors,
        TAG_DONE);
    if (m_s == NULL)
        m_s = IIntuition->OpenScreenTags(NULL,
            SA_LikeWorkbench, TRUE,
            SA_Title, scrname,
            dark ? SA_Pens : TAG_IGNORE, darkpens,
            dark ? SA_Colors32 : TAG_IGNORE, darkcolors,
        TAG_DONE);
    if (wb != NULL)
        IIntuition->UnlockPubScreen(NULL, wb);
    if (m_s == NULL)
        return FALSE;
    m_ownscreen = TRUE;
    if (ScreenSetup() == SSET_OK)
        return TRUE;
    IIntuition->CloseScreen(m_s);
    m_s = NULL;
    return FALSE;
}

/* Gives back the pens, menus and screen (after the windows on it are
   closed). */
void CGUI :: CloseScreenPart()
{
    int i;

    if (m_s == NULL)
        return;
    if (m_haspens)
        for (i = 0; i < COLORS; i++)
            IGraphics->ReleasePen(m_s->ViewPort.ColorMap, m_pens[i]);
    m_haspens = FALSE;
    if (m_redpen >= 0)
        IGraphics->ReleasePen(m_s->ViewPort.ColorMap, m_redpen);
    m_redpen = -1;
    if (m_gradpen >= 0)
        IGraphics->ReleasePen(m_s->ViewPort.ColorMap, m_gradpen);
    m_gradpen = -1;
    m_gradendgad = NULL;
    if (m_menustrip != NULL)
        IGadTools->FreeMenus(m_menustrip);
    m_menustrip = NULL;
    if (m_vi != NULL)
        IGadTools->FreeVisualInfo(m_vi);
    m_vi = NULL;
    if (m_ownscreen)
        IIntuition->CloseScreen(m_s);
    else
        IIntuition->UnlockPubScreen(NULL, m_s);
    m_s = NULL;
    g_friendbm = NULL;
    g_uiscreen = NULL;
}

/* Says once why iconed is not where it was asked to be, and when its
   own screen is not true colour. */
void CGUI :: ScreenNote()
{
    const char *why = NULL, *shallow = NULL;

    if (m_screensaid)
        return;
    if (m_screenwhy == SWHY_PALETTE)
        why = "Workbench has 256 colours or fewer, too few to show\n"
            "32-bit icons. iconed has opened a screen of its own.";
    else if (m_screenwhy == SWHY_PENS)
        why = "Workbench has no free colours for iconed's palette.\n"
            "iconed has opened a screen of its own.";
    if (m_ownscreen && IGraphics->GetBitMapAttr(m_s->RastPort.BitMap, BMA_DEPTH) < 24)
        shallow = "The graphics card has no true colour screen mode of\n"
            "this size, so the colours on iconed's screen are not exact.\n"
            "The icons are still kept and saved in 32 bits.";
    if (why == NULL && shallow == NULL)
        return;
    m_screensaid = TRUE;
    if (why != NULL && shallow != NULL)
    {
        char both[400];

        snprintf(both, sizeof(both), "%s\n\n%s", why, shallow);
        Ask(MainWindow(), "%s", "OK", (APTR)both);
    }
    else
        Ask(MainWindow(), "%s", "OK", (APTR)(why != NULL ? why : shallow));
}

/* Moves iconed between Workbench and its own screen: the window closes
   and opens again; the icons, their undo and the project stay. FALSE
   when no screen could be had (iconed quits then). */
BOOL CGUI :: SwitchScreen()
{
    /* Dark Mode picked: the own screen opens again, in its colours. */
    BOOL redo = m_switchdark;
    BOOL want = redo ? (m_cfg->GetDark() || (m_wantown >= 0 ? m_wantown != 0 : m_ownscreen)) : !m_ownscreen;

    m_switchdark = FALSE;
    m_wantown = -1;
    if (m_screenforced && !redo)
        return TRUE;
    /* Workbench first checked: closing iconed's screen and then not
       getting Workbench would leave no window. */
    if (!want)
    {
        struct Screen *wb;
        uint32 pens[COLORS];
        int i, n = 0;
        BOOL ok = FALSE;

        if ((wb = IIntuition->LockPubScreen("Workbench")) != NULL)
        {
            if (IGraphics->GetBitMapAttr(wb->RastPort.BitMap, BMA_DEPTH) > 8)
            {
                for (n = 0; n < COLORS; n++)
                    if ((int32)(pens[n] = IGraphics->ObtainPen(wb->ViewPort.ColorMap, -1, 0, 0, 0, PEN_EXCLUSIVE)) == -1)
                        break;
                ok = n == COLORS;
                for (i = 0; i < n; i++)
                    IGraphics->ReleasePen(wb->ViewPort.ColorMap, pens[i]);
            }
            IIntuition->UnlockPubScreen(NULL, wb);
        }
        if (!ok)
        {
            Ask(MainWindow(), "iconed can't open on Workbench: it has too few\n"
                "colours, or none free for iconed's palette.", "OK", NULL);
            /* Dark Mode turned off as well: its own screen still opens
               again, in the usual colours. */
            if (!redo)
                return TRUE;
            want = TRUE;
        }
    }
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
    m_bodygad = m_rootgad = NULL;
    FreeImages();
    /* Nothing of ours may stay open on the screen that closes. */
    ProgressDone();
    CloseScreenPart();
    m_screenwhy = SWHY_NONE;
    m_screensaid = FALSE;
    if (!OpenScreenPart(want) && !OpenScreenPart(!want))
        return FALSE;
    if (!OpenMainWindow())
    {
        FreeImages();
        /* Back where it was. */
        CloseScreenPart();
        if (!OpenScreenPart(!want) || !OpenMainWindow())
            return FALSE;
    }
    if (m_ownscreen == want)
        m_cfg->SetOwnScreen(want);
    /* Dark Mode without its screen: off again, and said why. */
    if (m_cfg->GetDark() && !m_ownscreen)
    {
        m_cfg->SetDark(FALSE);
        RefreshMenus();
        Ask(MainWindow(), "iconed's own screen could not be opened,\n"
            "so Dark Mode is off.", "OK", NULL);
    }
    ScreenNote();
    m_cfg->SaveConfig(this);
    return TRUE;
}
