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
};

/* Draws comp over a grey checkerboard (zoom times enlarged in the
   FXPV_ZOOMED one). */
ULONG FxRenderFunc(struct Hook *hook, APTR space, struct gpRender *gpr);
/* Sets dirty while a slider is dragged. */
ULONG FxIdcmpFunc(struct Hook *hook, APTR window, struct IntuiMessage *msg);

Object *FxSlider(Object **gad, int id, int min, int max, int level);
Object *FxButton(Object **gad, int id, const char *text);
Object *FxImageButton(Object **gad, int id, Object *image, const char *text, const char *key);
/* The zoomed and natural-size previews side by side. */
Object *FxPreviewGroup(Object **gad, struct Hook *renderhook, struct FxPreview *pv);

#endif
