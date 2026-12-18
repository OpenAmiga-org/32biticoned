# Realtime effects (plan)

Status: agreed with the user (2026-12-18). Steps 1 to 7 are done.

## The goal

Effects stop changing pixels. Each layer keeps its effect settings
(brightness, glow, shadow), and iconed draws them live on top of the
layer's own pixels, which are never changed by an effect.
- The settings can be changed at any time: move the shadow, turn the
  glow off and on again, change its width.
- Painting on a layer shows its effects at once: a stroke on a layer
  with a glow glows while it is drawn.
- Only the finished icon has the effects in its pixels: Save Icon,
  Export and Build write the `.info` images with every layer's effects
  rendered in. The `.iced` file keeps the clean pixels and the
  settings.

Changes that move pixels (size, the new rotation, and flips) are not
effects. They leave the Effects window for a window of their own,
Transform, which changes the layer's pixels (see 4a). So the Effects
window has only live effects, and the Transform window only changes
that are written into the pixels.

## What the code has now

- `FxParams` and `FxApply` (effects.cpp) turn a layer's ARGB pixels
  (the icon's width and height, 256 pixels per row) into its look with
  effects, in this order: size, brightness, glow, shadow. Size is the
  static `resize()` in effects.cpp, which scales about the middle;
  `FxScale` is a different thing (scaling to new dimensions).
- The Effects window (effectswin.cpp) works out the effects for each
  layer and writes them into the pixels on Use (one undo step per
  layer). Its per-layer settings are lost when it closes.
- Every place that shows or saves the icon goes through one function,
  `CProject::Compose` (by way of `GetViewBitMap`):
  - the zoomed image, the previews and the paint code (paint.cpp
    redraws only the rectangle a stroke touched);
  - the explorer images (thumbs.cpp);
  - `SaveIcon`, which Save Icon, Export and Build all use.

  So effects added in `Compose` show up everywhere, and Export and
  Build get them without changes of their own.
- **Except one case:** `GetViewBitMap` skips `Compose` and returns the
  layer's own pixels when there are no layers, or one visible layer.
  That is the usual plain `.info`. The shortcut must only be taken
  when that layer has no effects.
- The `.iced` format (IFF, FORM ICED; see project.cpp) stores, for each
  layer, a FORM LAYR with its name, flags (hidden, shared), its effects
  (EFFX) and both images. Readers skip chunks they don't know, so new
  chunks can be added.
- Undo is per layer and per image (normal, selected), as a list of
  `Operation`s. `OP_IMAGE` stores a block of pixels.

## Design

### 1. Data: effects per layer and per image

`IconLayer` gets `struct LayerFx fx[2]`, one per image (normal,
selected). The selected image usually wants the glow and darkening
that the normal one does not, so each image has its own effects.

```
struct LayerFx
{
    struct FxParams p;      /* the values, kept even while off */
    uint32 on;              /* LFX_BRIGHT | LFX_GLOW | LFX_SHADOW */
};
```

`p.size` is always 100 in a stored `LayerFx`: Size is in the
Transform window (4a). The field stays in `FxParams` only for
`FxApply` and fxtime.

The shadow colour is stored per layer and per image like the rest. The
Effects window's current rule, one shadow colour for all layers, goes:
the colour chosen applies to the layer being edited only.

- Each effect has its own on/off switch, so turning the glow off keeps
  its width for when it is turned on again.
- No effects (all off, or all at their reset values) means the layer
  is drawn as it is now, at no extra cost.

### 2. Drawing: a cache of each layer's look

Each `IconLayer` keeps, for each image, `fxbuf`: the layer with its
effects, 256 x 256 ARGB, made only for layers that have effects, plus
a dirty rectangle. Keeping it in `IconLayer`, not in a list by index,
means removing and moving layers keep each cache with its layer. The
current layer's pixels live in `m_bm[state]`, not `l->bm`, so the
cache is always rebuilt from `LayerBitMap`.
- `Compose` uses `fxbuf` in place of the layer's own pixels when the
  layer has effects. When the cache is dirty, it brings it up to date
  first.
- **Painting** marks dirty the touched rectangle grown by the glow
  width and by the shadow blur radius, joined with that grown
  rectangle moved by the shadow offset. The blur radius is not the
  softness value: it is `ceil(3 * sigma)`, with
  `sigma = sqrt(v * (v + 1))` and `v = soft / 10`, at most `FX_BLUR_R`
  (16). At softness 4.0 it is 14 pixels. Only that part is worked out
  again. Brightness works pixel by pixel; glow and shadow only reach so
  far.
- These make the whole cache dirty: a change to the settings, an
  undo or redo, moving the image, Copy Image, Merge, the alpha-mode
  round trips (`CopyAlphaToARGB`, `CopyARGBToAlpha`), Apply Effects,
  loading a project, and Use in the Transform window. A new layer has
  no effects and so no cache.
- Hiding, removing, moving or renaming a layer changes no cache; the
  composite is redrawn as now.

This needs `FxApply` to work on a part of the layer (`FxApplyRect`):
read a margin around the rectangle and write only the rectangle. The
glow and shadow blurs already work on neighbourhoods, so this is a
matter of bounds, not a new algorithm.

### 3. Speed while painting

- **Small icons (64 x 64 and under):** working out the whole layer on
  each mouse move is likely fast enough. This needs measuring on the
  guest first.
- **Large icons:**
  - while the button is held, work out only the dirty rectangle, and
    at most every 40 ms or so (the Effects window's sliders already
    work like this);
  - on release, finish the rest.
  - If that is still slow, show the stroke without the layer's effects
    while it is drawn, and add them on release. This is the fallback,
    not the plan.
- The first task of the work is a timing of `FxApply` on the guest at
  64, 128 and 256 pixels, with and without glow and shadow. The
  numbers decide whether the rectangle work is needed at once.

### 3a. Timing results (step 1, 2026-12-18)

`src/fxtime.cpp` times `FxApply` on the whole layer: a disc 70% of
the icon's width, each case repeated for about 1.5 s or 2000 times,
whichever comes first. It was run on the
QEMU test guest (AmigaOne, perf run, nothing else running) and, for
comparison, on the Linux build PC. Milliseconds per call:

| Case                      |  64 x 64 | 128 x 128 | 256 x 256 |
|---------------------------|---------:|----------:|----------:|
| none (copy)               |     0.02 |      0.08 |      0.29 |
| brightness                |     0.16 |      0.65 |      2.3  |
| glow (default, 5)         |      6.3 |      20.4 |      74.8 |
| shadow, sharp, 4,4        |      1.0 |       3.7 |      14.2 |
| shadow, softness 4.0      |     11.6 |      46.2 |     173   |
| brightness, glow, soft shadow | 18.6 |      68.4 |     258   |
| size 90%                  |     66   |     254   |    1040   |

The guest is about 65 times slower than the build PC (258 ms against
4 ms for the full set at 256). Real AmigaOne hardware is likely
faster than the emulated guest, but that is not measured; the guest is
taken as the worst case.

What this means:
- **64 x 64:** the whole layer with every effect takes 19 ms, under
  the 40 ms throttle. Working out the whole layer on each mouse move
  is enough.
- **128 x 128 and 256 x 256:** the whole layer takes 68 and 258 ms,
  so the dirty rectangle (`FxApplyRect`) is needed from the start, in
  step 4. With every effect, the pixels a stroke changes reach the
  brush plus 2 x (5 + 14) + 4 pixels across. Working them out needs a
  margin of the same size again around them, so about brush + 80
  pixels across are processed: 85 to 90 pixels square for a small
  brush, about twice the 64 x 64 area, so 35 to 45 ms. That is at the
  40 ms throttle, which makes the faster blur below likely to be
  needed.
- **The soft shadow is the costliest effect.** Its blur works in
  floating point with a kernel of 29 taps at softness 4.0. If step 4
  is too slow, three box blurs in integers give nearly the same look
  at a fraction of the cost. Step 4 measures painting on the guest
  and decides.
- **Size** costs a second at 256 x 256. It is now done once, in the
  Transform window (4a), not live, so this does not matter for
  painting.
- **The Effects window** redraws with every slider move at the whole
  layer cost, as now: 258 ms at 256 x 256 with everything on. That is
  how it already behaves, and it is not changed by this plan.

### 4. The Effects window becomes an editor

- It loses the Size slider and its Default button, which move to the
  Transform window (4a).
- It works on the current image (normal or selected), as now, and
  opens with the chosen layer's stored settings for that image, not
  zeros.
- Each effect gets an on/off checkbox beside its Default button.
- It keeps the layer chooser (visible layers only) and its per-layer
  undo while open.
- Its preview keeps its own `FxCompose`, as now. `Compose` draws only
  stored settings, and the window's settings are not stored until
  Use.
- **Use** stores the settings in the layers: one main-window undo step
  per changed layer, a new `OP_EFFECTS` that holds the old and new
  `LayerFx`. No pixels change.
- **Cancel** leaves the settings as they were.
- It stays modal (the user's choice). A window that stays open beside
  the main window could come later.

### 4a. The Transform window: changes written into the pixels

A live Size would show the layer shrunk toward the middle while the
stored pixels stay full size, so a brush stroke would land away from
the pointer, more so near the edges. Lines, rectangles, Fill, brush
grabs and the Pipette would be off the same way, and a live rotation
the more so. Translating the pointer instead would leave gaps or
doubled pixels in thin lines. So Size and rotation change the pixels,
in a window of their own:
- **Opening it:** a new Transform button on the layer buttons, after
  Effects ("Size, rotation and flips of the layers..."). Its image is
  AISS "transform" when AISS is installed. Without AISS, iconed uses
  its own `Images/transform` and `transform_s` (24 x 24 PNG, asked of
  the icon creation session on 2026-12-18); without either, the button
  shows the hint's first letter, as other buttons do.
- **It works on the current image** (normal or selected) only, like
  the Effects window.
- **Built like the Effects window:** modal, with the same layer
  chooser (visible layers only, top first, starting at the current
  layer), per-layer settings and undo while it is open, Use and
  Cancel. There is no "all layers" choice: to turn the whole icon,
  each visible layer gets the same setting, and hidden layers are
  never changed.
- **The preview** shows the whole icon with the pending change. Until
  step 3 it shows the layers' plain pixels; from step 3 on, with every
  layer's live effects. A Size or angle change at 256 x 256 costs
  about a second (3a). Like the Effects window, it redraws once for
  each batch of input messages, so a slow redraw skips the slider
  positions passed meanwhile and shows the last one.
- **Its settings:**
  - **Size**, in percent (50 to 150, as now), with its Default button:
    the size that leaves room for the glow, a little smaller (90%)
    when the glow fits already, as now. Until step 2 the glow width
    is `fx_default_glow`. From step 2 on it is the layer's stored
    glow width when its glow is on, else `fx_default_glow`.
  - **Rotate**, one angle from -179 to 180 degrees, in whole degrees,
    positive clockwise: a slider, and buttons that add a quarter turn
    left or right or a half turn to it. A multiple of 90 moves pixels
    exactly, without softening; any other angle resamples and softens
    the picture a little.
  - **Flip** horizontally and vertically (exact, no softening).
  - **The centre** (added 2026-12-18, the user's wish): a marker in
    the zoomed preview, a cross in a ring, that the user drags; it
    snaps to pixel middles and pixel corners, so quarter turns stay
    exact.
    Size, rotation and flips are about it. A Centre button puts it
    back in the middle.
  - **Move** (added 2026-12-18, the user's wish): four arrow buttons
    in the Transform window (with the toolbar's arrow images), one
    pixel per click, applied last; the marker
    moves with the picture, so the point under the marker stays.
- **How it is worked out:** flip first, exactly. Then rotation and
  size together, as one resample (a generalised `resize()` built on
  `sample()` in effects.cpp), so the picture is softened at most once.
  Everything is about the centre (the marker), then the move.
  - The icon keeps its size. Pixels that end up outside it are lost,
    and areas nothing reaches become transparent. A 45 degree turn
    loses the corners of a picture that fills the icon; Size above
    100% loses the edges, as now.
  - On an icon that is not square, a quarter turn so cuts off the long
    sides and leaves transparent bars at the short ones. When the width
    and the height differ in being odd or even, the middle falls on a
    half pixel; the turn then rounds toward the top left, so it stays
    exact.
- **Use** first asks a general "are you sure": the change replaces
  the pixels, and pixels moved outside the icon are lost (Undo takes
  it back). It names no layers. The choices are to go on or to cancel;
  Cancel goes back to the Transform window with nothing changed. On go
  on, the pixels of each layer whose settings are not at their reset
  values change, one `OP_IMAGE` undo step per layer. When memory runs
  out on a layer, the layers before it stay changed and a request
  names the layer, as the Effects window does now.
- Nothing of it is stored: the window opens at 100%, no rotation and
  no flip each time.
- The layer's live effects follow at once: Use marks its cache dirty,
  and they are worked out from the changed pixels.
- Doing a change once also avoids the softening that scaling or
  rotating the same pixels again and again would give.

### 5. Undo

`OP_EFFECTS` joins the undo lists, which are per layer and per image.
Undo and Redo in the main window step through the current layer's
effect changes and paint strokes, for the current image, in the order
they were made. Undoing one marks the cache dirty.

### 6. Saving and loading

- **`.iced` version 3:** after each layer's flags, `LayerFx[2]`. Each
  `FxParams` field is written as a fixed-size, big-endian value, not
  as the C struct, so later fields can be added.
  - Version 1 and 2 files load with no effects.
  - The pixels of older files keep any effects that were applied in
    the old way.
  - Older iconed builds refuse version 3 files (they check the
    version). The readme must say so.
- **Save Icon, Export and Build:** no change. They already save
  `GetViewBitMap`, which then has the effects.
- **Opening a plain `.info`:** no effects (its pixels may already have
  them).

### 7. Commands that need a rule

The user agreed to each of these.

- **Apply Effects** (new, on the layer buttons or in the Effects
  window): writes the current layer's effects for the current image
  into its pixels and turns them off. This is the old behaviour, for
  when it is wanted. It is two undo steps on that layer and image
  (`OP_IMAGE`, `OP_EFFECTS`).
- **Merge layer down** works on both images, as now. The upper
  layer's effects are written into its pixels before it goes onto the
  lower one. The lower layer keeps its own effects, which then work on
  the merged pixels. Merge already asks first ("Merge|Cancel"); when
  either layer has effects, that request says so too.
- **Copy Image** (the current layer's current image to its other
  image, either way): copies the pixels and the effects. The selected
  image is then usually changed with Glow Default.
- **New icon from picture, Add to project:** no effects.
- **Pipette:** picks the colour as seen, with effects (the user's
  choice). It already reads `GetViewBitMap`, so this needs no work
  once the one-layer shortcut is fixed.
- **Alpha channel view:** shows the layer's own alpha. Showing the
  alpha with effects would be confusing while painting it.
- **Moving the image** (the arrow buttons): moves the pixels; the
  effects follow, because they are worked out from the moved pixels.
- **Explorer mark (12a):** unchanged. The `.iced` is newer than the
  `.info` after a change to the effects too.
- **Global layers (12i, later):** a shared layer would carry its own
  effects, the same for every icon that uses it.

### 8. What is shown

- The layer list marks layers that have effects. A small "fx" in a
  third column is the proposal.
- The Effects button stays where it is (12h).

## Steps

1. **Timing:** done; see 3a.
1a. **Transform window (4a):** the new button and window, Size,
   rotation and flips, the warning on Use, and Size taken out of the
   Effects window. Done right after step 1: it only changes
   pixels, as the Effects window does now, so it needs none of the
   other steps, and the Effects window has no Size when its rework
   starts.
2. **Data and file:** `LayerFx` in `IconLayer`, `.iced` version 3
   read and write, and the old versions still load. A round trip test
   in a small test program, as treetest does for the tree.
   Done 2026-12-18 with step 3:
   - `LayerFx`, its switches and its packing (`LayerFxPack`/`Unpack`,
     7 words, values clamped on reading) are in effects.cpp; the test
     program is src/fxtest.cpp (runs on any machine).
   - Each layer stores the number of words first, so a later build can
     add words and this one reads past them (up to 64).
   - Version 3 is written only when a layer has stored effects; a
     project without them is still version 2 and opens in older
     builds.
3. **Drawing:** the effect cache in `IconLayer` and its dirty
   rectangle, `Compose` using it, and the one-layer shortcut in
   `GetViewBitMap`. Effects are set only from code at this point.
   Check that Export and Build render them, with one layer and with
   several.
   Done 2026-12-18:
   - `FxLook` makes the cache (all of the layer, no rectangle yet) when
     it is drawn and out of date, or when the icon size changed.
   - `CGUI::MarkChanged` and `CopyAlphaToARGB` mark the current
     layer's cache out of date: every change of pixels is to the
     current layer.
   - Until step 4: while painting on a layer with effects, each redraw
     of the stroke works out the whole layer again, and the part shown
     again grows by how far the effects reach (`LayerFxReach`). In
     alpha mode the preview redraws do the same. Fine at 64 x 64; step
     4 makes it work on rectangles and throttles it.
   - Tested on the guest with project files made on the host: one
     layer (the shortcut is skipped), two layers, effects stored but
     off; painting, undo and a line with a glow; Save Icon has the
     effects in its pixels; saving keeps the settings and the clean
     pixels. Export and Build use the same `SaveIcon` and were not
     run on their own.
4. **Painting:** dirty rectangles from the paint code, `FxApplyRect`,
   and throttling (step 1 says both are needed above 64 x 64).
   Done 2026-12-18 with step 5:
   - `FxApplyRect` works out a rectangle from the pixels within the
     effects' reach (`FxReach`); fxtest checks that it gives exactly
     the whole picture's pixels. On this PC a stroke step at 256 x 256
     with every effect costs 0.5 ms against 4 ms for the whole layer
     (fxtime prints "one step").
   - `RedrawIconPart` marks the stroke's rectangle (`FxDirtyRect`) and
     shows it grown by the reach. A stroke's undo step
     (`StrokeEnd` → `StoreRegion(..., shown)`, and `StoreOperation`
     of the older polygon code) uses `MarkEdited`, which does not
     mark the whole layer; everything else still goes through
     `MarkChanged`. `RestoreTemp` (a polygon given up) and a stroke
     taken back for lack of memory mark the whole layer.
   - While painting, the effects are worked out at most every 40 ms
     (`FX_REDRAW_MS`); the moves in between show the last look, and
     the part left over is shown with effects on the next move or on
     release (`FxFlush`, from `PaintNew` and `Paint`); `ShowDoc`
     forgets it when another icon is shown.
5. **Effects window:** opens with the stored settings, on/off
   checkboxes, and Use stores the settings (`OP_EFFECTS` and undo).
   Done 2026-12-18:
   - A moved slider switches its effect on; Glow Default switches
     brightness and glow on, Shadow Default switches the shadow off.
   - Each layer has its own shadow colour; the colour button shows it
     with a pen of its own. A layer with no effects starts with the
     current colour, and is stored as no effects (all zero) when
     nothing is set, so its project stays version 2.
   - `OP_EFFECTS` keeps the old and new effects. Undo puts back the
     `fxold` of the oldest effects step in the list (the effects that
     go with `m_undobm`), then replays; with none in the list, the
     effects are left alone.
6. **The rules in 7:** Apply Effects, Merge, Copy Image. Done
   (2026-12-18):
   - **Apply Effects** is in the Images menu (`CGUI::ApplyEffects`,
     layers.cpp). It reads the layer as it looks
     (`CProject::LayerFxPixels`, from `FxLook`), stores the effects
     off (`StoreEffects`), then the pixels (`ApplyImage`). So the first
     Undo gives the plain pixels without effects, not the effects
     drawn twice. Without effects on that image it beeps.
   - **Merge** puts the upper layer on as it looks
     (`LayerFxPixels`); its request has a line on the effects when
     either layer has some.
   - **Copy Image** also copies the current layer's effects to the
     other image; the other image's undo starts afresh, as before.
   - **The layer list** (section 8) has a third column with "fx"
     when the layer has effects on either image. The list fits its
     columns to their contents (`LISTBROWSER_AutoFit`), so the mark
     comes right after the longest name. Undo and Redo update
     it when that changes.
7. **Docs and the guest test:** done (2026-12-18). The guide, the
   readme and README.md describe live effects, Apply Effects, the
   Merge and Copy Image rules and the "fx" mark. Tested on the guest
   over steps 1 to 7: painting with effects (fast strokes too), the
   Effects window (stored settings, switches, Reset, Use), main Undo
   and Redo of effects, Copy Image, Apply Effects with both undo
   steps, the Merge request and result, a project saved without
   effects being version 2, and a saved .info that has the effects
   in its pixels (opened again: one plain layer, glow kept). The
   Transform window and its warning were tested in step 1a. Export
   (the explorer's menu) and Build (Project menu) of a project icon
   with a glow both wrote the same 64 x 64 pixels, glow included
   (checked by decoding the ARGB chunks of both .info files). Not
   tested: real AmigaOne hardware.
   The original list:
   - update the guide, the readme and this file;
   - test on the guest: paint with a glow on, change the shadow later,
     check undo of both, the Transform window and its warning (go on
     and cancel), the Merge warning, a one-layer icon, save, load, and Export and
     Build output.

Steps 2 and 3 can be one commit, and so can 4 and 5. Each step is
reviewed and tested on the guest before the next.

## Risks

- **Speed on real AmigaOne hardware:** glow and a soft shadow are
  blurs. Step 1 is there to find out early.
- **Memory:** a 256 x 256 cache is 256 KB for each layer and image
  that has effects. With 16 layers, both images, that is up to 8 MB in
  the worst case. Caches are made only for layers with effects and
  freed when their effects go.
- **Users' existing work:** icons that already have effects in their
  pixels keep them. Nothing in old files changes meaning.
- **Two ways of having effects:** after this, effects are live unless
  Apply Effects is used. The guide must say so plainly.

## The user's answers (2026-12-18)

1. The normal and the selected image have their own effects: yes.
2. The Pipette picks the colour as seen.
3. Merge writes the upper layer's effects into its pixels, with a
   warning first.
4. An Apply Effects command: yes.
5. The Effects window stays modal.
6. Size changes the pixels, with a warning on Use that can be
   cancelled (now in the Transform window, answers 7 and 8).
7. Size and rotation, which change the pixels, go to a window of
   their own, apart from the live effects, with a button of its own
   (4a).
8. The Transform window has quarter and half turns, a free angle and
   both flips; it works on the current image only; Use asks a general
   "are you sure", without naming layers.
9. The order is up to Claude: the Transform window is built first
   (step 1a).
