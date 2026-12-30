#ifndef FXWIN_H
#define FXWIN_H

/* What the Effects and Transform windows share: the preview of the
   whole icon and some gadget makers. In effectswin.cpp. */

#include <stdint.h>
#include <exec/types.h>
#include <intuition/classusr.h>
#include <intuition/intuition.h>

/* The two previews' gadget IDs, the same in both windows. */
enum {FXPV_ZOOMED = 1, FXPV_NATURAL};

#define FX_VIEW 320     /* largest size of the zoomed view */

/* The picture both previews show; the first member of each window's
   state, which is the render and IDCMP hooks' h_Data. */
struct FxPreview
{
    uint32_t *comp;         /* all layers put together, 256 per row */
    int w, h, zoom;
    BOOL dirty;             /* to be worked out and shown again */
    BOOL marker;            /* a marker in the zoomed view, at: */
    int markx2, marky2;     /* half pixels from the top left edge */
};

/* Draws comp over a grey checkerboard (zoom times enlarged in the
   FXPV_ZOOMED one). */
ULONG FxRenderFunc(struct Hook *hook, APTR space, struct gpRender *gpr);
/* Sets dirty while a slider is dragged. */
ULONG FxIdcmpFunc(struct Hook *hook, APTR window, struct IntuiMessage *msg);

Object *FxSlider(Object **gad, int id, int min, int max, int level);
Object *FxButton(Object **gad, int id, const char *text);
/* A checkbox; text NULL: none. */
Object *FxCheckBox(Object **gad, int id, const char *text);
Object *FxImageButton(Object **gad, int id, Object *image, const char *text, const char *key);
/* The point of the icon under window position (mx, my) in the zoomed
   preview `space`, in half pixels (0 to 2w, 0 to 2h), on the nearest
   pixel middle or pixel corner: FALSE when it is outside the picture. */
BOOL FxPreviewPoint(Object *space, const struct FxPreview *pv, int mx, int my, int *x2, int *y2);
/* The zoomed preview, and the natural-size one under it with `beside`
   (NULL: nothing) next to it. Clicks on them go to the window
   (IDCMP_MOUSEBUTTONS), not to the gadgets. */
Object *FxPreviewGroup(Object **gad, struct Hook *renderhook, struct FxPreview *pv, Object *beside = NULL);
/* The line between two rows. */
Object *FxBar(void);
/* Puts `in` in the place of the last child, `out`, of a row; neither is
   disposed with it. The layout is to be worked out again after it. */
void FxSwap(Object *row, struct Window *win, Object *out, Object *in);
/* The largest zoom (FX_VIEW) at which the window fits on the screen,
   with rows at least minw wide beside the previews; *listw: how wide
   to make them. */
int FxZoom(const struct FxPreview *pv, const struct Screen *s, int minw, int *listw);

#endif
