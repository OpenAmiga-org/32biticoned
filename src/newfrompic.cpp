/* New icon from a picture: the selection in an image tab (or the whole
   picture), made to fit the icon size the user picks, in a new icon tab. */

#define ALL_REACTION_CLASSES
#define ALL_REACTION_MACROS
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <graphics/blitattr.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/dos.h>
#include "gui.h"
#include "project.h"
#include "effects.h"
#include "workspace.h"

extern char defname[];

/* RunDialog's button ids (explorer.cpp). */
#define NFP_OK      1
#define NFP_CANCEL  2
#define NFP_W       10
#define NFP_H       11
#define NFP_FIT     12
#define NFP_OWN     13

#define NFP_SMALL   2048    /* a larger source is first reduced to this */

/* The last choice, for a picture without one of its own. */
static int32 lastw = 64, lasth = 64, lastfit = FIT_FIT;

/* The icon size for a picture of sw x sh with "Use the picture's
   size": the same, at least 16 x 16; for a larger one than 256 the
   icon is made smaller, its sides in the same proportion (still at
   least 16). */
void PictureIconSize(int32 sw, int32 sh, int32 *w, int32 *h)
{
    int32 m = sw > sh ? sw : sh;

    if (m > 256)
    {
        sw = (int32)floor((double)sw * 256 / m + 0.5);
        sh = (int32)floor((double)sh * 256 / m + 0.5);
    }
    *w = sw < 16 ? 16 : sw > 256 ? 256 : sw;
    *h = sh < 16 ? 16 : sh > 256 ? 256 : sh;
}

struct OwnGads
{
    struct Gadget *w, *h, *own;
};

/* "Use the picture's size" turns the width and height off. */
static int OwnGadget(struct Window *win, uint32 id, uint16 code, void *data)
{
    struct OwnGads *og = (struct OwnGads *)data;
    uint32 v = 0;

    if (id == NFP_OWN)
    {
        IIntuition->GetAttr(GA_Selected, (Object *)og->own, &v);
        IIntuition->RefreshSetGadgetAttrs(og->w, win, NULL, GA_Disabled, v != 0, TAG_DONE);
        IIntuition->RefreshSetGadgetAttrs(og->h, win, NULL, GA_Disabled, v != 0, TAG_DONE);
    }
    return 0;
}

/* The size window: icon width and height, or the picture's own size
   (FIT_OWNSIZE in *fit), and how the picture fits (what: its line of
   text, NULL: the picture's size). FALSE: cancelled. */
BOOL CGUI :: AskIconSize(int32 sw, int32 sh, int32 *w, int32 *h, int32 *fit, const char *what)
{
    struct OwnGads og;
    BOOL own = (*fit & FIT_OWNSIZE) != 0;
    static CONST_STRPTR fits[] =
    {
        "Scale to fit", "Scale to fill (crop)", "1:1 (cut out)", NULL
    };
    struct Gadget *wg, *hg, *fg;
    Object *dlg;
    char text[120];
    uint32 v;
    BOOL ok;

    if (what != NULL)
        snprintf(text, sizeof(text), "%s", what);
    else
        snprintf(text, sizeof(text), "A new icon from %ld x %ld pixels:", (long)sw, (long)sh);
    dlg = WindowObject,
        WA_Title, what != NULL ? "New icons from pictures" : "New icon from picture",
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
            LAYOUT_AddImage, LabelObject, LABEL_Text, text, LabelEnd,
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, wg = (struct Gadget *)IntegerObject,
                    GA_ID, NFP_W, GA_TabCycle, TRUE, GA_Disabled, own,
                    INTEGER_Number, *w, INTEGER_Minimum, 16, INTEGER_Maximum, 256,
                EndObject,
                Label("Width"),
                LAYOUT_AddChild, hg = (struct Gadget *)IntegerObject,
                    GA_ID, NFP_H, GA_TabCycle, TRUE, GA_Disabled, own,
                    INTEGER_Number, *h, INTEGER_Minimum, 16, INTEGER_Maximum, 256,
                EndObject,
                Label("Height"),
            EndGroup,
            LAYOUT_AddChild, og.own = (struct Gadget *)CheckBoxObject,
                GA_ID, NFP_OWN, GA_RelVerify, TRUE,
                GA_Text, what != NULL ? "Use each picture's _size" : "Use the picture's _size",
                GA_HintInfo, "The icon gets the size of the picture; for a larger one than 256 x 256 a smaller icon, its sides in the same proportion",
                GA_Selected, own,
            EndObject,
            LAYOUT_AddChild, fg = (struct Gadget *)ChooserObject,
                GA_ID, NFP_FIT,
                CHOOSER_LabelArray, fits,
                CHOOSER_Selected, *fit & FIT_MODE,
            EndObject,
            Label("Picture"),
            LAYOUT_AddChild, HGroupObject,
                LAYOUT_AddChild, ButtonObject, GA_ID, NFP_OK, GA_RelVerify, TRUE, GA_Text, "_OK", EndObject,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, SpaceObject, EndObject,
                LAYOUT_AddChild, ButtonObject, GA_ID, NFP_CANCEL, GA_RelVerify, TRUE, GA_Text, "_Cancel", EndObject,
                CHILD_WeightedWidth, 0,
            EndGroup,
            CHILD_WeightedHeight, 0,
        EndGroup,
    EndObject;
    if (dlg == NULL)
        return FALSE;
    og.w = wg;
    og.h = hg;
    ok = RunDialog(dlg, own ? NULL : wg, NULL, OwnGadget, &og);
    if (ok)
    {
        IIntuition->GetAttr(INTEGER_Number, (Object *)wg, &v);
        *w = (int32)v < 16 ? 16 : (int32)v > 256 ? 256 : (int32)v;
        IIntuition->GetAttr(INTEGER_Number, (Object *)hg, &v);
        *h = (int32)v < 16 ? 16 : (int32)v > 256 ? 256 : (int32)v;
        IIntuition->GetAttr(CHOOSER_Selected, (Object *)fg, &v);
        *fit = v <= FIT_ONE ? (int32)v : FIT_FIT;
        IIntuition->GetAttr(GA_Selected, (Object *)og.own, &v);
        if (v)
            *fit |= FIT_OWNSIZE;
    }
    IIntuition->DisposeObject(dlg);
    return ok;
}

/* Reads a part of a picture as ARGB: w x h from (x, y). */
static BOOL ReadPart(struct BitMap *bm, int32 x, int32 y, int32 w, int32 h, uint32 *buf)
{
    IGraphics->BltBitMapTags(
        BLITA_Source, bm,
        BLITA_SrcType, BLITT_BITMAP,
        BLITA_SrcX, x,
        BLITA_SrcY, y,
        BLITA_Dest, buf,
        BLITA_DestType, BLITT_ARGB32,
        BLITA_DestBytesPerRow, w * 4,
        BLITA_Width, w,
        BLITA_Height, h,
    TAG_DONE);
    return TRUE;
}

/* The source as ARGB, reduced by a whole factor f when it is larger
   than NFP_SMALL (the average of each f x f block, alpha respected),
   read a row at a time so a large picture needs no second copy.
   *rw, *rh: its size; NULL without memory. */
static uint32 *ReadSource(struct BitMap *bm, int32 x0, int32 y0, int32 sw, int32 sh, int32 *f, int32 *rw, int32 *rh)
{
    uint32 *out, *row, c;
    double *acc;
    int32 n = 1, w, h, x, y, by, i;

    while ((sw + n - 1) / n > NFP_SMALL || (sh + n - 1) / n > NFP_SMALL)
        n++;
    *f = n;
    *rw = w = (sw + n - 1) / n;
    *rh = h = (sh + n - 1) / n;
    if ((out = (uint32 *)malloc(w * h * 4)) == NULL)
        return NULL;
    if (n == 1)
    {
        ReadPart(bm, x0, y0, sw, sh, out);
        return out;
    }
    row = (uint32 *)malloc(sw * 4);
    acc = (double *)malloc(w * 5 * sizeof(double));     /* a, r, g, b, count */
    if (row == NULL || acc == NULL)
    {
        free(row);
        free(acc);
        free(out);
        return NULL;
    }
    for (by = 0; by < h; by++)
    {
        memset(acc, 0, w * 5 * sizeof(double));
        for (y = by * n; y < sh && y < (by + 1) * n; y++)
        {
            ReadPart(bm, x0, y0 + y, sw, 1, row);
            for (x = 0; x < sw; x++)
            {
                double *a = acc + (x / n) * 5, al;

                c = row[x];
                al = c >> 24;
                a[0] += al;
                a[1] += ((c >> 16) & 0xFF) * al;
                a[2] += ((c >> 8) & 0xFF) * al;
                a[3] += (c & 0xFF) * al;
                a[4] += 1.0;
            }
        }
        for (i = 0; i < w; i++)
        {
            double *a = acc + i * 5;
            uint32 al = a[4] > 0 ? (uint32)(a[0] / a[4] + 0.5) : 0;

            if (al == 0 || a[0] <= 0.0)
                out[by * w + i] = 0;
            else
                out[by * w + i] = (al > 255 ? 255 : al) << 24 |
                    (uint32)(a[1] / a[0] + 0.5) << 16 | (uint32)(a[2] / a[0] + 0.5) << 8 | (uint32)(a[3] / a[0] + 0.5);
        }
    }
    free(row);
    free(acc);
    return out;
}

/* Fills dst (w x h, cleared) from the picture's part (x0, y0, sw, sh). */
BOOL MakeIconImage(struct BitMap *bm, int32 x0, int32 y0, int32 sw, int32 sh,
    uint32 *dst, int32 w, int32 h, int32 fit)
{
    uint32 *src;
    int32 f, rw, rh, tw, th, cy, cw, ch;
    double s;

    memset(dst, 0, w * h * 4);
    if (fit == FIT_ONE)
    {
        /* Cut out at the real size, from the middle, in the middle. */
        tw = sw < w ? sw : w;
        th = sh < h ? sh : h;
        if ((src = (uint32 *)malloc(tw * th * 4)) == NULL)
            return FALSE;
        ReadPart(bm, x0 + (sw - tw) / 2, y0 + (sh - th) / 2, tw, th, src);
        for (cy = 0; cy < th; cy++)
            memcpy(dst + ((h - th) / 2 + cy) * w + (w - tw) / 2, src + cy * tw, tw * 4);
        free(src);
        return TRUE;
    }
    if (fit == FIT_FILL)
    {
        /* Only the middle part that fills the icon is read (and reduced
           when it is large), then scaled to the icon. */
        s = (double)w / sw > (double)h / sh ? (double)w / sw : (double)h / sh;
        cw = (int32)floor(w / s + 0.5);
        ch = (int32)floor(h / s + 0.5);
        if (cw < 1) cw = 1;
        if (ch < 1) ch = 1;
        if (cw > sw) cw = sw;
        if (ch > sh) ch = sh;
        if ((src = ReadSource(bm, x0 + (sw - cw) / 2, y0 + (sh - ch) / 2, cw, ch, &f, &rw, &rh)) == NULL)
            return FALSE;
        FxScale((const uint32_t *)src, rw, rh, rw, (uint32_t *)dst, w, h, w);
    }
    else
    {
        if ((src = ReadSource(bm, x0, y0, sw, sh, &f, &rw, &rh)) == NULL)
            return FALSE;
        /* All of it, as large as fits, in the middle. */
        s = (double)w / sw < (double)h / sh ? (double)w / sw : (double)h / sh;
        tw = (int32)floor(sw * s + 0.5);
        th = (int32)floor(sh * s + 0.5);
        if (tw < 1) tw = 1;
        if (th < 1) th = 1;
        if (tw > w) tw = w;
        if (th > h) th = h;
        FxScale((const uint32_t *)src, rw, rh, rw, (uint32_t *)dst + ((h - th) / 2) * w + (w - tw) / 2, tw, th, w);
    }
    free(src);
    return TRUE;
}

/* New Icon from Picture: the current image tab's selection, or all of
   the picture (whole: TRUE, or no selection). */
void CGUI :: NewIconFromPicture(BOOL whole)
{
    CProject *pic = m_proj, *p;
    char rel[EXP_RELLEN];
    int32 x0, y0, x1, y1, w = lastw, h = lasth, fit = lastfit;
    uint32 *img;
    BOOL inproj;

    if (pic == NULL || !pic->IsImage())
        return;
    if (whole || !GetSelection(&x0, &y0, &x1, &y1))
    {
        x0 = y0 = 0;
        x1 = pic->GetWidth() - 1;
        y1 = pic->GetHeight() - 1;
    }
    inproj = InProject(pic, rel, sizeof(rel));
    if (inproj)
        GetPicSize(rel, &w, &h, &fit);
    if (!AskIconSize(x1 - x0 + 1, y1 - y0 + 1, &w, &h, &fit))
        return;
    lastw = w;
    lasth = h;
    lastfit = fit;
    if (inproj)
    {
        SetPicSize(rel, w, h, fit);
        SaveSession();
    }
    /* The typed size is kept above for the next time. */
    if (fit & FIT_OWNSIZE)
        PictureIconSize(x1 - x0 + 1, y1 - y0 + 1, &w, &h);
    if ((img = (uint32 *)malloc(w * h * 4)) == NULL ||
        !MakeIconImage(pic->GetPicture(), x0, y0, x1 - x0 + 1, y1 - y0 + 1, img, w, h, fit & FIT_MODE))
    {
        free(img);
        Ask(MainWindow(), "Not enough memory for the new icon.", "OK", NULL);
        return;
    }
    p = new CProject;
    if (p->LoadDefaultIcon(m_cfg->GetNewType()) != SUCCESS)
    {
        delete p;
        free(img);
        return;
    }
    p->SetName(defname);
    if (!AddDoc(p))
    {
        p->FreeIcon();
        delete p;
        free(img);
        return;
    }
    /* Both images get the picture; the selected one can then be changed
       with Effects. */
    if (!m_proj->SetImageARGB(img, w, h, 0) || !m_proj->SetImageARGB(img, w, h, 1))
    {
        free(img);
        CloseDoc(FALSE);
        Ask(MainWindow(), "Not enough memory for the new icon.", "OK", NULL);
        return;
    }
    free(img);
    CopyBuffer(0);
    CopyBuffer(1);
    MarkChanged();
    ShowDoc();
}
