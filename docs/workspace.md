# iconed: projects and the project explorer (design)

Status: agreed design (December 2026), for iconed 2.x on the
`development` branch. Steps 1 to 6 of the order of work are built.

## Why

iconed edits one icon, or a few in tabs, and forgets everything when it
quits. Icon designers work on sets: a theme, or all the icons of a
program. This design borrows from software IDEs. A project is a drawer.
A project explorer shows its drawers and files, and double-clicking a
file opens it in a tab. The work is kept as sources, and a Build makes
all the icons at once.

Quick editing stays as it is now: open any icon from anywhere, change
it, save it, with no project at all.

## Terms

| Term | Meaning |
|---|---|
| Project | A root drawer with a project file in it. |
| Project file | `<name>.icedp` in the root drawer: the project's settings and session. |
| `.iced` file | One icon with everything iconed keeps: layers, both images, hidden layers, tool types, default tool, type, position. It replaces today's `.iconproject` (the name: an icon "frozen" with all its layers). |
| Source | What iconed edits for a name: the `.iced` file if there is one, otherwise the `.info` file. |
| Build folder | `build/` in the project root, where Build writes the icons. |
| Quick mode | iconed with no project open: today's behaviour. |

## Rename: `.iconproject` becomes `.iced`

The word "project" now means the drawer-based project. So, first:

- Layered icons are saved as `.iced`. Old `.iconproject` files still
  load (the format is the same), so nothing saved with the 2.0 beta is
  lost.
- In quick mode the toolbar buttons and menu items Load project, Save
  project and Save project as become **Save with layers** and **Save
  with layers as...**. Open reads `.info`, `.iced` and `.iconproject`
  (and pictures once image tabs exist, step 7), so there is no separate
  load item. In a project these two items are not needed: Save writes
  the `.iced` file there (see Sources, Save and Export), so they are
  disabled while a project is open.
- The layer buttons get new images, `savelayers` and `savelayersas`;
  `projectsave` and `projectsaveas` are then no longer used and are
  removed. (Done: the icon creation session drew these and the other
  new button images, now in `package/32biticoned/Images/`.)
- The readme, `GettingStarted.guide` and the History follow.

## Starting iconed

### Started without a file

A start window opens over the main window:

- A list of the last used projects, newest first, with the newest
  selected. Each entry shows the project's name and its drawer, so two
  projects with the same name can be told apart. Up to about 10.
- **Open**, or Return, or a double-click on an entry: opens that
  project.
- **New project...**: asks for the root drawer and a name, then makes
  the project file, the `build/` drawer and `.shared/`.
- **Open other...**: a drawer requester for a project that is not in
  the list.
- **No project**, or Esc, or the close gadget: quick mode.
- A project that cannot be found (its volume is not mounted, or it was
  deleted) stays in the list, marked "not found". Opening it says why;
  **Remove** takes it out of the list.

The recent list is kept in iconed's settings
(`ENVARC:32biticoned.config`), not in a project.

### Started on a file

No start window: the file opens in quick mode at once, and the last
project is not touched. This covers:

- iconed as the default tool of an icon, or an icon shift-clicked with
  iconed;
- `iconed <file>` from the Shell.

Workbench passes the object (`foo`, a drawer, or a disk), not
`foo.info`; iconed then opens that object's icon (`foo.info`,
`Disk.info` for a disk). For a picture (`logo.png`, whose icon is
`logo.png.info`) it opens both: the picture in an image tab and its icon
in an icon tab, with the icon tab in front. Until image tabs exist
(step 7) only the icon opens.

This is all new: iconed reads no arguments today.

### An icon dropped on the window

iconed's window is an AppWindow. A dropped icon opens in a new tab
while iconed runs: as a project file when it lies in the open project's
drawers, otherwise as a file from outside the project (see below).
Workbench can only drop icons on a window on its own screen, so this
works when iconed runs on Workbench (see The screen).

## The screen

- **On Workbench by default.** iconed opens its window on the
  Workbench screen, so icons can be dragged from Workbench onto it.
- **Own screen** is a menu option, a checkmark item in a new
  **Settings** menu. It opens iconed on a screen of its own, the size
  of Workbench, with the title "32BitIconEd". That screen is 32-bit
  even when Workbench is not: iconed asks for a 32-bit mode of that
  size, and only if the graphics card has none does it take the
  deepest mode there is (and says so).
- Changing the option moves the window at once: it closes and opens
  again on the other screen. The open icons, their undo, the layers
  and the project stay as they are. The choice is kept in iconed's
  settings (`ENVARC:32biticoned.config`) for the next start.
- **A Workbench with a palette** (8-bit or less) can't show 32-bit
  icons. There iconed always opens its own 32-bit screen and says why
  once; Own screen is then checked and can't be unchecked, and icons
  can't be dropped on the window. A 16-bit Workbench is fine for
  editing and follows the option as usual. If users ask for something
  else on palette screens, this can change.
- **Always 32-bit inside.** Whatever the screen's depth, every image
  iconed holds (icons, layers, undo, pictures) is 32-bit ARGB, and
  what it saves is exactly that. A 16-bit screen only changes how the
  image looks on the screen, never the icon: use Own screen to see
  the true colours when Workbench is 16-bit.

## Coordinates while editing

From user feedback: iconed shows where the pointer is on the icon.

- The view's bottom left corner shows the pixel under the pointer as
  `x, y`, counted from the icon's top left corner (0, 0), in light text
  on a small dark box. It changes as the pointer moves. The zoom, the
  scroll position and the grid don't change the numbers.
- While a line, rectangle, ellipse or selection is drawn, it shows the
  start, the end and the size: `12, 30 - 40, 52 (29 x 23)`. The size
  counts both end pixels. An ellipse is drawn from its centre, so it
  shows the centre, the pointer and the ellipse's whole size.
- When the pointer is not on the icon, it shows the icon's size:
  `64 x 64`.
- The numbers are the same in the normal and selected image, and in
  the alpha view.
- The box covers a little of the view. Where the icon reaches into the
  corner (zoomed in, or scrolled there), that part of it is under the
  box.

## Quick mode

- No explorer (or an empty one that says "No project"); the view gets
  the room.
- Open reads any `.info`, `.iced` or picture from anywhere.
- Save always writes the icon (`.info`), as now: back where it came
  from, or, for a tab opened from an `.iced` file, beside it with the
  same name. Save with layers writes the `.iced` file.

## The Project menu

- **New project...**
- **Open project...**
- The recent projects.
- **Close project** (back to quick mode).
- **Add to project...** (see Files from outside the project).
- **Build**
- **Rebuild all**
- **Project settings...** (for now: turn the Export question back on,
  see Export).

**Quit** stays at the end of the Project menu.

Today's first menu (also called Project, with the icon items) becomes
the **Icon** menu, for the current tab: New icon, Open..., Save, Save
with layers (as)..., Export icon, Icon size..., Edit icon data...,
Close. (12f: the Icon Type and Images menus are gone.)

## Files in a project

- **Project file**, `<name>.icedp` in the root:
  - the open tabs, the current tab and the window layout, including
    the explorer's width (the session);
  - the per-file settings, keyed by the path relative to the root: the
    transparent colours chosen for a palette picture, the last size
    chosen for an icon made from it, and the like;
  - the "Don't ask again" choice for Export.

  One file rather than small files beside the pictures: it is one file
  to back up, and the artist's drawers stay clean. (AmigaOS has no
  hidden-file convention like Unix dot files, so small files would show
  in directory listings and in Workbench's Show all files view.)
- **Sources**: the `.info` and `.iced` files in the project's drawers.
- **`build/`**: the output of Build, with the same drawer structure as
  the project.
- **`.shared/`**: the shared layers (12i), shown as Shared at the top
  of the explorer. New project makes it with `build/` (2026-12-21);
  in older projects, or after it was deleted, it is made when a shared
  layer is first made.

## The project explorer

- A tree at the left of the window; the toolbox moves to the right of
  it. The toolbox belongs to the open tab, not to the window: it shows
  the tools for that kind of file, so an image tab (read-only) shows
  fewer tools than an icon tab.
- A drag bar between the explorer and the rest of the window (the
  toolbox and the tabs) lets the user make the explorer wider or
  narrower (a ReAction layout weight bar, `LAYOUT_WeightBar`). The
  explorer's share of the width is kept in the project file with the
  rest of the window layout.
- The explorer is the ProjectExplorerGadget class (`src/projectexplorer.c`
  and `.h`, an unchanged copy of OpenAmiga-org/ProjectExplorerGadget;
  private: made with `MakeClass()`, so it has no public name). Its
  vertical and horizontal scrollers show only when the tree does not
  fit, and the mouse wheel scrolls it (`WINDOW_BuiltInScroll`).
- Drawers give the structure. `build/` is left out.
- What it lists:
  - Icons: `.info` and `.iced` files. `foo.info`, `foo.iced` or both
    make one entry, `foo`, so an icon that has not been exported yet (it
    has only an `.iced` file) is listed too. Each is an entry of its
    own, whatever its icon type, so the drawer icon `Gfx.info` is an
    entry next to the drawer `Gfx`.
  - When an icon entry has the name of a listed picture (`logo.png`
    and its icon `logo.png.info`), the icon is shown as
    `logo.png.info`, so that the two can be told apart.
  - Pictures: any file datatypes can read as a picture (PNG, JPEG,
    IFF-ILBM, GIF and whatever datatypes the user has), not a list of
    extensions. They show with their full name, such as `logo.png`.
    Datatypes have to read the start of each file to tell, so a drawer
    is checked when it is opened in the tree (and a closed one up to
    its first entry, see below).
- An empty drawer has no open/close mark, as in IntelliJ IDEA. To tell,
  each closed drawer is looked into up to the first entry it would show
  (a drawer, an icon or a picture), so a drawer of icons costs one
  look; only other files are read as pictures on the way. An empty
  drawer is looked into again when it is opened, so files copied into
  it from outside iconed show.
- Version 1 shows names only; the tree's open/close marks tell drawers
  from files. Later: each icon's image, scaled down to the height of the
  font, so that the tree stays easy to read.
- A mark per icon entry, as in an IDE (step 12a), by the label's style:
  only `.info` (imported, no layers): italic; not exported yet (only
  `.iced`): green; changed since the export (the `.iced` file newer
  than the `.info`): blue; exported (the `.info` as new as the `.iced`
  file): plain. The file dates decide, so a save and an export in the
  same second count as exported.
- Double-click:
  - an icon entry opens its source in an icon tab (the `.iced` file if
    there is one, with its layers; otherwise the `.info`), or goes to
    its tab if it is open already;
  - a picture opens in an image tab.

### The explorer's context menu

The right mouse button over the tree opens a popup menu for the entry
under the pointer. This uses OS4's context menus: a `WA_ContextMenuHook`
hook looks up the tree node under the pointer and returns a
menuclass menu tree for it, passing the node back in
`ContextMenuMsg.Context`; the choice arrives as `IDCMP_MENUPICK` with
`IMTAG_MenuType` = `IMT_CONTEXT_WINDOW` and `IMTAG_MenuContext` = that
node. (`GA_ContextMenu` gives one fixed menu per gadget, so it cannot
vary per entry.) What it offers depends on the entry:

| Entry | Items |
|---|---|
| Drawer | New icon..., New drawer..., Rename..., Move..., Delete..., Build |
| Icon | Open, Export, Build, Rename..., Move..., Delete... |
| Picture | Open, New icon from image..., New icon from images... (exactly two pictures selected), Transparency..., Rename..., Move..., Delete... |
| Empty space (the root) | New icon..., New drawer..., Build |

- **New icon...** asks for a name and the size, makes the `.iced`
  file in that drawer and opens it in a tab. **New drawer...** asks for
  a name and makes the drawer (no icon for it). (Drawer, as on the
  Amiga, rather than folder.)
- **Rename...** renames everything of the entry together: `foo.info`
  and `foo.iced`, or a picture together with its own icon
  (`logo.png.info`/`logo.png.iced`), as Workbench does. Open tabs and
  the per-file settings in the project file follow the new name.
- A drawer is renamed, moved, copied and deleted alone (user
  2026-12-21, 2e99a6a and edc38d7): its icon `Gfx.info`/`Gfx.iced` is
  an entry of its own in the tree and stays where it is. A drawer may
  be renamed or moved next to an icon of its new name, which Workbench
  then uses for it; an icon may not take the name of a drawer, so the
  pair is made by moving or renaming the drawer.
- **Move...** moves the entry to another drawer of the project. It
  shows the project's drawers as a tree to pick from (not a file
  requester, so the entry cannot leave the project), with the root at
  the top. It moves everything of the entry together, as Rename does,
  and open tabs and the per-file settings in the project file follow.
  If the drawer already has an entry of that name, it says so and
  moves nothing (a drawer may go next to an icon of its name, below). A drawer cannot be moved into itself or into one of
  its own drawers.
- Several entries can be selected: Ctrl+click adds or takes out one,
  Shift+click selects the rows from the last plain click (or the last
  entry added with Ctrl+click). Move...
  and Delete... from the menu of a selected entry work on the whole
  selection (the other items on that entry alone); an item picked from
  the menu of an entry outside the selection works on that entry, which
  becomes the selection. Delete... asks once for all of them, and a
  move that fails for some says so once. Entries inside a selected
  drawer go with the drawer.
- The keyboard: the cursor keys move the selection (Shift+up/down
  extends it, Alt+up/down moves a page), left and right close and open
  drawers or go to the parent and the first entry inside, and Space
  adds or takes out the current entry. iconed passes these keys to the tree;
  the edit view does not use them. Return does not open an entry: only a
  double-click does.
- Dragging an entry onto a drawer entry moves it there, as Move...
  does (a selected entry drags the whole selection); dropping it below
  the last entry moves it to the project's own drawer. The tree refuses
  a drop onto the drawer the entry is already in, onto itself or into
  its own drawers. While a drag lasts the pointer is the system's
  drag-and-drop pointer (ProjectExplorerGadget 3a326e8, c8aa3fd).
- An icon or picture dragged out of the tree onto one of an icon tab's
  previews replaces that image after asking (user 2026-12-21,
  edc38d7): a picture is fitted to the icon's size as New icon from
  image does; for an icon it asks whether its normal or selected image
  is taken (its visible layers), placed from the top left without
  scaling and cut to the icon's size. It goes into the current layer
  as one Undo step; a shared layer is refused (as for painting), and
  an image tab only beeps. (The gadget's TREEA_DragOut and
  TREEV_DROPOUT, ProjectExplorerGadget bea2ddc and 683d08d.)
- **Delete...** always asks. For an icon it deletes both `foo.info` and
  `foo.iced`; a picture goes with its own icon, a drawer alone; for a
  drawer it says how many files are in it. An open tab of a deleted file
  closes (asking first if it has changes). The copy in `build/` goes
  with the next Rebuild all.
- **Export** is disabled for an icon that has no `.iced` file (there is
  nothing to export).
- **Build** on a drawer builds the icons in it and in its drawers; on
  an icon, only that icon; on the root, the whole project.
- Items that need a later step (Open on a picture, Transparency...,
  New icon from image..., Build) appear with that step.

## Sources, Save and Export

- An existing `.info` is a source. A designer who already has a drawer
  of icons makes it a project, and those icons are the starting point.
- **Save** in a project writes the `.iced` file beside the `.info`. The
  user never has to see the `.iced` file: the explorer shows one entry.
- **Export icon** is an active choice: it writes the `.info` in the
  source tree, from the visible layers. When a `.info` is there already
  it asks first: "foo.info exists. Replace it?" with **Replace** and
  **Cancel**, and a **Don't ask again** checkbox. That choice is kept in
  the project file, so it applies to this project only; Project
  settings turns the question back on.

## Build

- **Build** makes, for every icon entry whose source is newer than its
  output, `build/<same path>/<name>.info`. **Rebuild all** first
  empties `build/`, so the output of deleted or renamed icons goes, then
  makes every one.
- The source is the `.iced` file if there is one, otherwise the
  `.info`. A `.info` without an `.iced` file is saved again as a 32-bit
  AmigaOS 4 icon.
- A small window shows the progress and lists what was built and what
  failed.

## Files from outside the project

Open works on any file while a project is open. Such a tab is marked
(its name in another style). It is not part of the project's session,
Build ignores it, and Save writes it back where it came from, as in
quick mode.

**Add to project...** (Project menu; also for a dropped icon) adds the
icon of such a tab to the project:

- The user picks the drawer, from the same tree of the project's
  drawers as Move... uses, with the drawer selected in the explorer
  picked to start with.
- It writes the tab's icon to that drawer: the `.iced` file (with its
  layers), and the `.info` as well when the tab came from a `.info`, so
  the source stays as it was. The original file is not touched.
- If the drawer already has an entry of that name, it asks for another
  name (or Cancel).
- The tab then becomes a project file: the mark goes, Save writes the
  copy in the project, and the explorer shows and selects the new
  entry.
- Disabled when no project is open or the current tab is a project
  file already.

## Tabs

Up to 32 icons and pictures (user 2026-12-21, edc38d7; 16 before).
When the tabs do not fit, ClickTab (`CLICKTAB_AutoFit`) shows those
that fit and its own list button; it has no scroll arrows. The right
mouse button on a tab makes it the current one and opens a menu:
Close, Close others, Close all (the last two ask once when tabs have
changes), Show in explorer. In icon tabs the previews' menu has Swap
images: the normal and selected image change places, every layer but
shared ones, with their effects; it cannot be undone, but doing it
again swaps them back, and Undo of both images starts afresh.

### The changed mark

Every tab shows whether its file has changes that are not saved: the
tab's name gets a `*`, as in 2.0 today, and iconed asks before it closes
such a tab, closes the project, or quits. In a project, Save writes the
`.iced` file and takes the mark away; the mark says nothing about Export
or Build. In quick mode, Save with layers always takes it away, while
Save (the `.info`) takes it away only when the icon has no more than one
visible layer, since the layers would be lost otherwise (as in 2.0
today). Image tabs are read-only, so they never get the mark.

## Image tabs

- A picture opens in an image tab: read-only, up to 64 million pixels, with zoom,
  scrolling, the Select tool and Copy. Copy and the Brush then work as
  between icon tabs.
- Everything is 32-bit inside iconed:
  - pictures with an alpha channel (32-bit PNG) keep it;
  - pictures without alpha and without a palette (JPEG, 24-bit PNG,
    deep IFF) become 32-bit, fully opaque;
  - palette pictures go through the transparency window first (below),
    then become 32-bit.
- Image tabs free their memory when they are closed. A picture of
  4000 x 3000 pixels takes 48 MB at 32 bits, so a picture of more than
  4096 x 4096 pixels asks first (Open or Cancel); one of more than 64
  million pixels, or wider than 16383 or higher than 32767, does not
  open. When a project is opened again, a
  picture over 4096 x 4096 in its tab list is left out without asking.
  The picture's bitmap is kept out of video memory.
- As built (step 7):
  - A picture opens with a double-click in the explorer, Open in its
    context menu, Open in the Icon menu (any file datatypes reads as a
    picture), and from the project file's tab list. Started on a
    picture, or with a picture dropped on the window, iconed opens the
    picture and its icon (`logo.png.iced` if there is one, else
    `logo.png.info`), the icon tab in front; an untouched Unnamed tab
    makes way, as for an icon.
  - The tab shows the picture's name (`logo.png`); the icon's tab beside
    it shows `logo.png.info`.
  - Zoom from 1x to 16x (icons stay 6x to 16x); each tab keeps its own
    zoom. A picture opens at the largest zoom (up to 8x) at which it
    fits. The grid shows from 4x.
  - Only the Select tool, Copy (Ctrl+C), zoom, the grid and Close work.
    The paint tools, Save, layers, effects, the normal/selected choice
    and the alpha view are disabled; the icon's tool comes back in the
    next icon tab. The first preview shows the picture's top left
    corner, the second stays empty.
  - Copy takes the selection (or the whole picture) at any size; Paste
    and the Brush in an icon tab use it as they use a copy from an icon.
  - Palette pictures: see the transparency window below.

### The transparency window (palette pictures)

- The picture's palette as a grid, and a preview over a checkerboard.
- Click colours in the grid or in the preview to make them transparent;
  several colours can be picked.
- **None** keeps the picture opaque. **OK** converts it.
- A palette picture that says itself which colour is transparent (a GIF
  transparent index, an IFF mask colour, an 8-bit PNG with
  transparency) skips the window for now and uses the picture's own
  transparency: one colour, or for a PNG the alpha of each palette
  entry.
- In a project, the colours chosen are kept in the project file for
  that picture.
- The image tab's toolbox has a **Transparency** button (and the
  explorer's context menu a Transparency... item) that opens the window
  again, with the current choice selected, to choose again. It also
  works for pictures that skipped the window because they define their
  own transparency: the window then starts with their fully transparent
  colours selected; OK replaces the picture's own transparency
  (including the partial alpha of a PNG), Cancel keeps it. It is
  disabled for pictures without a palette.
- As built (step 8):
  - A palette picture is one the datatype gives with a depth of 8 or
    less, its palette and its colour per pixel (HAM pictures are not
    palette pictures). An 8-bit PNG with transparency comes from the
    PNG datatype as a 32-bit picture with alpha: it keeps that alpha,
    and the Transparency button stays off for it.
  - The window: the palette as a grid of 16 per row (a transparent
    colour shows a checkerboard inside a frame of its colour), and the
    picture over a checkerboard, made to fit 320 x 320 or enlarged up
    to 8x. A click in either turns a colour over. OK, None, Cancel;
    Return is OK, Esc and the close gadget Cancel. The main window takes
    no input meanwhile, and the window stays in front of it.
  - It comes when a palette picture opens (a double-click, Open, the
    Shell, a drop) and it has no choice in the project and no own
    transparency. Opened again with a project (from its tab list), a
    picture without a choice stays opaque without asking. Cancel the
    first time leaves it opaque and asks again the next time.
  - The choice of None is kept too, so the window does not come again.
  - The project file's TRNS chunk holds the choices; Rename, Move and
    Delete in the explorer take them along (a drawer's for the pictures
    in it).
  - The toolbar's Transparency button is beside the grid button. Until
    its picture comes, it shows "T".

## New icon from an image or a selection

- In an image tab, **New icon from selection** (or from the whole image
  when nothing is selected) opens a size window first:
  - the icon size (up to 256 x 256);
  - how the picture fits: scale to fit, scale to fill and crop, or 1:1
    (cut out at the real size).
- The new icon opens in an icon tab; saving it works as for any other
  icon. Scaling reuses the bilinear sampling of the Size effect
  (`sample()` in `src/effects.cpp`), with a new function that scales
  from the selection's size to the icon size (the Size effect itself
  keeps the canvas size).
- As built (step 9):
  - Icon > New Icon from Picture... (on in image tabs only) takes the
    selection, or the whole picture; the explorer's New icon from
    image... on a picture opens its tab and takes the whole picture.
  - The size window: width and height (16 to 256) and Scale to fit,
    Scale to fill (crop) or 1:1 (cut out); 1:1 cuts the middle of the
    selection out, and both it and Scale to fit leave the rest of the
    icon transparent, the picture in the middle.
  - `FxScale()` in `src/effects.cpp` scales: the average of the pixels
    each icon pixel covers when it gets smaller, bilinear when it gets
    larger, alpha respected. A selection larger than 2048 pixels a side
    is first reduced by a whole factor, a row at a time, so a large
    picture needs no second copy in memory.
  - Both images of the new icon (normal and selected) get the picture;
    it opens as an icon of New Icon's last type, changed, to be saved
    as any new icon (Unnamed until edc38d7; now named, see below).
  - The window starts with the last choice for that picture (in a
    project, kept in the project file's ISIZ chunk, following the
    picture as its transparent colours do), else the last one made.
- Added after the plan (user 2026-12-20/21):
  - "Use the picture's size" (05151f3): the icon gets the picture's
    (or the selection's) own size (at least 16; over 256 scaled down keeping its
    proportions); in Batch New icons from pictures, each picture's.
  - A Name field (edc38d7), filled with the picture's name without its
    ending: the new icon opens in a tab with that name beside the
    picture and is written on the first Save; the name must not be
    taken on disk (name, name.info, name.iced) or by an open tab.
  - New icon from images... (edc38d7): with exactly two pictures
    selected in the explorer (on in the menu of either of them), one
    icon with the first in the tree as the normal image and the second
    as the selected one. The same size window with the Name field
    (from the first picture's name); the size is the first picture's
    when its own size is chosen.
- As built (step 10, `src/build.cpp`):
  - Project > Build (Amiga+B) and Rebuild All, on while a project is
    open; the explorer's Build on an icon, a drawer (with its drawers)
    or the empty space (the whole project). On a selected entry it
    builds the whole selection, as Move... and Delete... do.
  - The project file's own icon and `build.info` in the root are not
    built. When `build` is a link or a file, nothing is built or
    deleted; a missing `build/` is made again.
  - An icon with only one image gets the same image as its selected
    one (also when opened in a tab).
  - An icon is built when `build/<rel>.info` is missing or older than
    its source (by the file dates). The output is written by the same
    code as Export (`SaveIcon`), from a `CProject` loaded on its own,
    not from an open tab.
  - Tabs of the icons to build that have changes: "Save and build",
    "Build" (the saved files) or "Cancel".
  - The progress window lists what was built and what failed (and why:
    not found, failed), with a Stop button that becomes Close; the main
    window is blocked meanwhile. Rebuild all deletes `build/` and makes
    it again; Build on a part never deletes anything.
  - Build has a toolbar button, with New project and Open project, at
    the toolbar's left end (user 2026-12-21); it is off while no
    project is open.
- As built (step 11, `src/thumbs.cpp`):
  - Each icon entry shows its icon before the name: the source's image
    (the `.iced` file's visible layers, else the `.info`), its visible
    part (the pixels that are not transparent) scaled down to the
    height of the screen's font, never enlarged, in a square. Drawers
    and pictures get an empty square, so the names line up.
  - The images are kept by source file and date: building the tree
    again (after a command) loads only icons that changed; saving an
    icon updates its entry's image. A private imageclass draws them
    with their alpha (not on a palette screen). An icon that cannot be
    read gets an empty square. Images no tree uses any more (renamed,
    moved, deleted icons) are freed the next time the tree is built.

## Order of work

Each step is useful on its own.

1. (Done) Rename `.iconproject` to `.iced`, with the new wording in the
   toolbar and menus.
2. (Done) Projects: the project file, the start window, the Project menu
   (New, Open, recent, Close), and the open tabs restored.
3. (Done) Starting on a file (Workbench and Shell arguments) and icons dropped
   on the window.
4. (Done) The screen: on Workbench by default, Own screen (32-bit) in a new
   Settings menu, always its own screen when Workbench has a palette,
   and every image held as 32-bit ARGB whatever the screen's depth.
5. (Done) Coordinates while editing, in the view's bottom left corner.
6. (Done) The project explorer: drawers, `.info` and `.iced` as one entry per
   name, and pictures; double-click opens a tab. Save writes the `.iced`
   file; Export with its question. The context menu with Open, New
   icon, New folder, Rename, Move, Delete and Export; moving entries
   between drawers (Move...). Add to
   project for an icon opened from outside it, into a drawer the user
   picks.
7. (Done) Image tabs: read-only, up to 64 million pixels, zoom, scrolling, Select and
   Copy; everything 32-bit.
8. (Done) The transparency window for palette pictures, with the
   Transparency button and menu item to choose again.
9. (Done) New icon from an image or a selection, with the size window.
10. (Done) Build and Rebuild all.
11. (Done) Images in the explorer, scaled to the font height.
12. (Done, 2026-12-20) Later, each a step of its own:
    - 12a. (Done) The explorer's state marks: a mark per icon entry for only
      `.info` (imported, no layers), not exported yet, exported, and
      changed since the export.
    - 12b. (Done) Batch actions in the explorer, such as one effect on many
      icons.
      First round done (2026-12-19): 1, 3, 5, 6 in a Batch submenu
      (batch.cpp; CollectIcons shared with Build). Second round done
      (2026-12-19): 4 and 8 in the same submenu; 2 in the picture menu's
      Batch submenu (only picture entries of the selection). Effects:
      each effect Leave/Set/Turn off; Icon size on a .info-only icon
      writes its .info anew.
      Decided item by item with the user (2026-12-19). Already on the
      selection: Build, Move, Delete, Open (Enter), Cut/Copy/Paste.
      Taken:
      1. Export selected: each icon's .info from its layers, beside the
         .iced (Build writes to build/). Existing .info files: asked
         once, Replace all or Skip existing.
      2. New icons from pictures: each selected picture an icon, size
         and fit asked once (and kept for each picture), saved at once
         as name.iced in the picture's drawer (logo.png -> logo.iced),
         not opened in tabs. Names taken: asked once, skip or replace.
      3. Make layered: icons with only a .info get a .iced (as opening
         and saving does); the .info is left as it is.
      4. Icon size for all, one width and height, with an Anchor
         choice: centre (the default) or top left (as Icon Size does
         now). Shared layers keep their own size.
      5. Icon data for all: the Icon data window with a tick box per
         field; only ticked fields are set. Tool types: Set NAME=value
         (changed or added) and Remove NAME. Icons with a .iced get it
         there (Export afterwards); icons with only a .info get the
         .info changed.
      6. Add or remove a shared layer in many icons: Add at the bottom
         (the default) or the top, icons that have it already left
         alone; Remove from every icon that uses it. Shared layers
         themselves are left out.
      8. Effects on many icons: the Effects window with a tick box per
         effect (only ticked ones set); the normal image, the selected
         one or both; the top layer, the bottom layer or the layer of a
         given name (since 14g chosen from a list; icons without it
         skipped and listed). Not on a new
         layer (an empty layer shows no effects).
      Deferred: 7 (one transparency for several palette pictures, by
      colour number or RGB): only if users ask for it.
      9. (Done) Transform many icons: Batch > Transform... with size,
         angle, flips and a move, about each icon's middle, on the
         normal image, the selected one or both; all own layers (hidden
         ones too), shared layers left alone; .iced or .info-only (as
         Icon size). Decided with 12m (user 2026-12-19): 12m became an
         Apply to chooser in the Transform window.
      For all of them: an icon open in a tab with unsaved changes is
      skipped (iconed lists them); an open tab without changes is
      loaded again afterwards; no undo (as Icon Size and Icon Data),
      iconed says how many icons will change and asks once. The items
      go in a Batch submenu of the explorer's menu and work on the
      selection as Build does (a selected drawer: every icon in it and
      its drawers).
      Also (user 2026-12-19, done): the Layers panel's Add shared puts
      the shared layer at the bottom, not above the current layer (the
      common use is a drawer base under an existing icon); the current
      layer stays current.
    - 12c. (Done) The explorer working like IntelliJ IDEA's project tree.
      Decided item by item with the user (2026-12-18):
      Part 1 (done): 1, 2 (it was already so), 5, 8, 9 (already so),
      10, 11, 12. Keys other than the cursor keys go to the explorer
      while it was clicked last (not the view).
      Part 2 (done): 3 (it was already so: the drawer under the pointer
      is outlined), 13, 14 (EXPL chunk in the .icedp; names missing
      since are left out), 15, 24.
      Part 3a (done): 4 (CFGF_SELOPEN), 19 (src/symbols.cpp from
      art/explorer by tools/make_symbols.py; picture type by name
      ending), 22, 23. Part 3b (done): 16, 17, 25: the Edit menu's
      Cut (new, Amiga+X), Copy and Paste act on the entries while the
      explorer has the focus; the Ctrl keys stay as extras for now (user
      2026-12-19: see how users react; also for
      entries); Copy Merged got Amiga+M. Cut entries are greyed until
      pasted (DISABLEDTEXTPEN). "Add .info..." is now "Shared layer
      from .info..." and is in the root menu too, so a project without
      shared layers can start with one from an icon.
      After it (user 2026-12-19): the shared drawer is ".shared"
      (SHARED_DIR, shown as SHARED_LABEL "Shared"), so a user's own
      Shared drawer never becomes it; no record in the .icedp. Its
      rename, move, cut and delete warn (with the count of icons using
      shared layers) instead of refusing; a copy is an ordinary drawer.
      - In: a right-click selects at once (1); a right-click on a
        multi-selection keeps it, and the menu acts on all of it (2);
        a mark on the drawer under the pointer while dragging (3);
        selecting the open tab's entry when tabs switch, a setting in
        the Settings window, off by default (4); Delete deletes, asking
        first (5); Home/End and Page Up/Down (8); Left on an entry goes
        to its drawer (9); typing jumps to the first entry in the open
        drawers starting with the letters typed, no box or highlight
        (10); Enter opens the selected entries (11); moved or renamed
        drawers stay open (12); the open drawers, the selection and the
        scroll position kept in the .icedp (13, 14); Collapse all in the
        root menu (15); copy, cut and paste of entries with keys (see
        25) and menu items, name_copy in the same drawer, a copy in Shared
        a new shared layer (16, 17); Show in Workbench (22); Copy path
        to the text clipboard (23); Expand all on a drawer, numpad * and
        its menu (24).
      - Symbols before entries (19): icons keep their tiny image (as
        step 11: the layers as they are now, not the exported .info); a
        drawer gets a small Amiga-style drawer (not a folder); Shared,
        which can't be renamed or deleted, the same drawer in another
        colour, and it stays first in the tree; a picture gets a small standard picture symbol
        with its type's letters (PNG, IFF, JPG, ...), all alike but the
        letters, and a type with no symbol of its own the same symbol
        without letters. State stays in the name's colour and style:
        no badges on images.
      - Shift+F6 rename and F6 move keys (6, 7), with a setting to turn
        them off.
      - To look into (25): AmigaOS shortcuts use the Amiga key, not
        Ctrl. Copy, cut and paste of entries (16, 17) go on Amiga+C/X/V
        (the Edit menu's items acting on the tree when it is active,
        or entries of their own), and iconed's own Ctrl keys (Ctrl+Z,
        Y, C, V, Shift+C) are reviewed: whether they stay as extras,
        and an Amiga key for Copy Merged.
      - Out: Duplicate (18); more sort orders (20); New icon/drawer into
        the selected drawer (21; it stays the right-clicked one).
    - 12d. (Done) A dark theme. AmigaOS 4 has no dark setting for one
      program: GUI prefs sets the pens for every screen. So normal mode
      follows the screen: everything iconed draws itself (the view, the
      grid, the frame, the previews, the backgrounds of the Effects and
      Transparency windows) takes the screen's DrawInfo pens through
      UIPen(), the preview checkerboard has fixed greys (0x99/0xCC, as
      in the other windows), the selection frame is black and white,
      and the explorer's marks are lighter on a dark background. Dark
      Mode (Settings, kept in the config's flags) opens the own screen
      with iconed's own dark pens and first 16 colours (SA_Pens,
      SA_Colors32); Own Screen is disabled while it is on. A new main
      window now starts its scrollers' margins at 0, so the icon is not
      out of view after a screen switch to a taller view.
    - 12e. (Done) A choice of background behind the icon previews:
      Settings > Preview Background, or a menu on a right-click over
      either preview: Checkered (the default), Grey, Black or White,
      kept in the config's flags.
    - 12f. (Done) Menus: remove the Images menu, and move Icon type into the
      Icon menu. The Images menu is gone: Copy Image became "Copy to
      Selected/Normal image" in the previews' right-click menu (all
      layers with their effects, after a warning; the target image's
      undo starts afresh), Load Image... became a wider Open... (any
      file: .info and .iced by name, a datatypes picture by its
      contents, a file with a .info beside it opens that icon, else a
      warning), and Apply Effects became the Effects
      window's Apply button (between Use and Cancel, after a warning).
      The Icon Type menu became Icon > Edit Icon Data... (Amiga+I,
      icondata.cpp): type, default tool, stack, tool types, position,
      frameless and the drawer window, put into the DiskObject (so the
      .iced file's embedded .info keeps them); New Icon and the
      explorer's New icon... ask the type (Type chooser), kept in the
      config's flags (CFGF_NEWTYPE). Also: the Sketchboard menu is gone; Icon Size... in the
      Icon menu, Amiga+K, and an Icon size button open a size window,
      common sizes or any width and height, Use and Cancel. New Icon
      asks the size in it; the project file keeps the last one (NSIZ),
      and the explorer's New icon... starts from it and sets it.)
    - 12g. (Done) Brushes: rotating the brush, and brush modes such as Replace.
      Part 1 (done): with the Brush tool a group at the right of the
      toolbar (a page, empty for the other tools) turns the copy a
      quarter left or right and flips it (also Shift+Z, Z, X and Y, by
      the character, so on any keyboard), exactly, keeping its centre;
      Paste uses it turned too. A chooser picks the mode: Normal (over),
      Replace (the brush's rectangle in place of the pixels, clear parts
      cut holes; Stamp marks it in the stroke mask), Colour and Erase
      (the brush's alpha as the pen's coverage, so the pen and eraser
      formulas), Behind (under the pixels). Replace's prints paint over each other as
      Normal; only where the stroke first comes is the image replaced. In alpha mode each works on
      the alpha. The mode is not saved. Part 2 (done, user 2026-12-19):
      Angle (-179 to 180) and Size % (50 to 150 for now) fields and a
      Reset button in the brush group, keys [ ] (15 degrees) and - +
      (10%); the brush is worked out from the copy as made, growing to
      fit, exact for flips and quarter turns at 100%; Z and X/Y change
      the same settings. Paste uses the brush as it is.
    - 12h. (Done) The Effects button moved to the layer buttons (after
      Rename), out of the main toolbar.
    - 12i. (Done) Global layers, for graphics shared between icons, such as a
      drawer. Decided so far: shared layers belong to one project (no
      library across projects). A shared layer is an ordinary .iced file
      locked to one layer (no New, Delete, Merge or move in the Layers
      panel; both images and live effects as usual; the embedded .info
      is ignored). Every .iced in the project's shared drawer is a
      shared layer, and nothing else marks it; Build skips that drawer.
      An existing .info can be added: it is turned into such an .iced
      (its normal and selected images become the one layer; the .info
      is left alone). An .iced with more than one layer is refused with
      the error "A shared layer must have only one defined layer". An
      icon takes a shared layer in only through the Layers panel: a new
      button beside Add layer. The layer list shows a shared layer's
      name in italics with " - shared" after it. An icon refers to a
      shared layer by its file; renaming or moving it in the explorer
      updates the icons that use it. When the file is gone (renamed or
      deleted outside iconed), the layer's name turns red and nothing
      is drawn from it; the icon keeps no copy. Build skips such an
      icon and lists it as failed ("missing shared layer <name>");
      Export asks first ("<name> is missing. Export anyway?"). There is
      no special way to point a red layer at the file again: delete it
      and add the shared layer anew. An icon keeps a shared layer's
      place in the stack, whether it is shown and, since 2026-12-21
      (user: emblems must be placed freely), where it is: an offset
      from the centre, moved with the arrow buttons, the same in both
      images (SPOS in the .iced). Pixels, both images, effects and name
      live in the shared file (since 14g an icon can have effects of its
      own on it).
      After it (user 2026-12-20): the shared drawer can have drawers, at
      any depth, shown with the gold drawer; a shared layer in one is
      named by its path there (Badges/Round). Renaming or moving such a
      drawer within the shared drawer renames its layers in the icons;
      out of it or deleted asks first. Only drawers made there (or
      copies of them) can be in it. Add shared and Batch > Shared
      layer show a tree with pictures (the explorer's gadget).
    - 12j. (Done) A Settings window, as the home for iconed's settings: Own
      Screen, Preview Background and Dark Mode move there from the
      Settings menu (kept in the config, as now). The right-click menu
      on the previews stays.
    - 12k. (Done) Colours in the Settings window (needs 12j): the transparency
      checkerboard (its two greys, 0x99/0xCC, and the square size), the
      grid colour (now the screen's dark edge pen), the explorer's two
      mark colours (for light and dark backgrounds), and the 16 Dark
      Mode colours (an editor, or a few dark presets). Not planned: the
      selection frame (black and white shows on any icon) and the
      coordinate box.
    - 12l. (Done) Copy merged: next to Copy (Edit menu and a key), copies what
      you see: all shown layers of the image you edit, merged, with
      their live effects baked in (the code Merge uses), from the
      selection or the whole icon. Copy itself stays as it is: the
      current layer's own pixels, without effects. In alpha mode it
      copies the merged alpha. Brush and Paste use it like any copy.
      Done (2026-12-18) with a new Edit menu (Undo Amiga+Z, Redo
      Amiga+Y, Copy Amiga+C, Copy Merged, Paste Amiga+V) and
      Ctrl+Shift+C.
    - 12m. (Done) Rotate the whole icon: the Transform window's Apply to
      chooser (user 2026-12-19): Chosen layer, or Whole icon (all own
      layers together, hidden ones too, shared ones left alone; one set
      of settings and undo in the window; a Both images tick box). The
      main Undo stays per layer (each layer has its own undo list), so
      Use is one step per layer, in each image.
    - 12n. (Done) IFF file formats: the icon with its layers (.iced) and the
      project file (.icedp) become IFF files (FORM chunks, even padding,
      registered-style ids), instead of today's own formats (.iced: an
      "IEDP" header, the embedded .info, then raw layers; .icedp: "ICDP"
      and bare chunks). No need to read the current .iced and .icedp:
      they were only in development builds. 2.0 beta 1's .iconproject
      was released, so it stays readable. Decided (2026-12-18): .iced
      is FORM ICED with IHDR, NAME, INFO (the .info) and a FORM LAYR per
      layer (LHDR flags, NAME, SHRD for a shared layer, padded to 256
      bytes so a rename can patch it in place, EFFX, NIMG, SIMG: raw
      ARGB, uncompressed); .icedp is FORM ICDP with the same chunks as
      before. The IEDP reader stays for .iconproject (versions 1, 2).
    - 12o. (Done) After the plan, the user's requests before beta 2 (all
      pushed):
      - 2026-12-20: the explorer uses ProjectExplorerGadget (8729b55);
        Move... and Add to project pick drawers in the same tree gadget
        (fbde56d); drawers
        in Shared, and the shared layer pickers as trees (0f5fac6); New
        icon(s) from picture(s) can use the picture's size (05151f3).
      - 2026-12-21: a tab menu (Close, Close others, Close all, Show in
        explorer) and 32 tabs; Swap images; icons and pictures dropped
        on the previews; a Name field and New icon from images; a drawer
        deleted alone (edc38d7). A drawer renamed, moved and copied
        alone (2e99a6a). The drag-and-drop pointer (c8aa3fd). New
        project makes `.shared` (cd05413). This document brought up to
        date (e1761f5). Toolbar buttons New project, Open project and
        Build. Empty drawers without the open/close mark (4053292);
        icons with shared layers show them in the explorer (e1a1377);
        Crop to selection in the Select tool's panel, and shared layers
        placed freely with the arrow buttons. The main window shown
        only after the start window (4acb10c). New icon from selection,
        Clear selection and Del in the Select tool's panel. A small window
        says what is done while a project opens.
      - 2026-12-22: the Layers panel: Add opens a menu (Layer, Text
        layer, Shared layer...) and the Add shared button is gone;
        Rename became Edit (a text layer: the Text window; a shared
        layer: its file in a tab); text layers are named after their
        text; a layer can be merged into a text layer, which becomes
        pixels; Shift+click with the Text tool always makes a new text
        (9774098).
13. (Done, 2026-12-21: GitHub pre-release v2.0-beta2) Beta 2 (user
    2026-12-20): released before any work on step 14. The
    user tested everything first; only fixes of what that found went in
    before the release. The test checklist was removed then (user
    2026-12-21).
14. After beta 2: tools, effects and transformations for icon designers
    (user 2026-12-20). Nothing decided yet: each item is decided one by
    one, as for 12c (take it, change it or leave it out), before work
    starts. ★ marks the first choice of Claude's proposal (fill,
    gradient, outline, tint, layer opacity). Each is a step of its own.
    - 14a. Paint tools:
      - ★ (Done 2026-12-30, as decided by the user) Fill tool: the
        current layer's own pixels decide where the fill stops, corners
        do not connect, Tolerance 0 to 100 (starts at 0) below the
        previews, inside the selection when there is one. "The same
        colour everywhere in the layer" was left out by the user as not
        needed. The proposal was: Flood fill: fills the area of one colour under the click,
        with a tolerance (0-100) and "the same colour everywhere in the
        layer"; respects the selection when there is one.
      - ★ (Done 2026-12-30, as decided by the user) Gradient tool, a
        paint tool, not a live effect: it colours what is on the
        current layer, each pixel keeps its own transparency (its alpha
        times the gradient's), an empty layer or selection is filled.
        The start is the current colour, the end a second colour with
        its own button below the previews, beside Linear or Radial. The
        proposal was: Gradient fill: linear and radial, from the current colour to
        a second one, each with its own alpha; drag to set the
        direction; inside the selection when there is one.
      - (Done 2026-12-30, as decided by the user) Rounded rectangle,
        outline and filled: no new tools, a Corner radius slider (0 to
        32, 0 as before) for the two rectangle tools, at most half the
        shorter side. The filled rectangle got Anti-alias for its
        corners.
      - (Done 2026-12-30, as decided by the user) Polygon outline: a
        Polygon tool of its own beside Filled polygon, with the pen size
        and Anti-alias; the filled polygon has Anti-alias too.
      - (Done 2026-12-30, as decided by the user) Soft brush and
        airbrush: a chooser at the top of the panel below the previews
        (no label; its help says what the tool paints with), for
        Freehand, Freehand dots, Line, Rectangle, Ellipse, Polygon and
        Eraser (not the filled shapes). Each type shows only
        its own settings:
        - Pen: as before (Pen size, Anti-alias).
        - Soft pen: fades out towards the edge (Pen size, Softness).
        - Airbrush: soft, builds up while held or gone over again (Pen
          size, Strength); lines and shapes get it evenly.
        - Marker: see-through ink, as a real one (user 2026-12-30: yellow
          over red must not get brighter): it multiplies the colours on
          the layer; on clear pixels it is see-through colour. A stroke
          does not darken itself, the next one on top does (Pen size,
          Strength).
        - Calligraphy pen: a flat, slanted tip (Pen size, Angle,
          Anti-alias).
        - Dither pen: every other pixel, as a checkerboard (Pen size).
        The list shows a sample stroke of each (asked for by the user
        2026-12-30), drawn with the pens in the text's colour.
        The Eraser remembers a type of its own. Pen size goes up to 32
        (16 before). Pencil was left out at first: its grain looks like
        stray dots in small icons. The layer arrows moved into the row
        with the other layer buttons, so that the window's smallest
        height stays 997 pixels. The proposal was: a pen with a soft,
        half transparent edge, its strength set by a slider.
      - (Done 2026-12-30, as decided by the user) Smudge, blur, sharpen,
        lighten and darken: one tool of its own, Retouch, with a list
        of the five (with samples), Pen size and Strength (one for
        each); always with a soft edge. Not in the pens' list: they use
        no colour, the Eraser could not use them, and Smudge makes no
        sense for shapes. A stroke does its work once in each place, a
        new one on top does more (not building up as the Airbrush);
        Smudge goes on while the mouse moves. Lighten and Darken keep
        the colour. In the alpha channel they change the transparency.
      - (Done 2026-12-30, as decided by the user) Magic wand, free and
        elliptic selection: a list with samples in the Select tool's
        panel (Rectangle, Ellipse, Free, Magic wand with a Tolerance of
        its own), no new toolbox buttons. Shift adds to the selection,
        Ctrl takes away; keys only. Every tool that paints stays inside
        the selection, however it was made, a plain rectangle too
        (before: only Fill and Gradient). Edges are hard. Crop to
        selection takes the rectangle around it; New icon from selection
        and Copy leave out what is around the shape. The wand looks at
        the current layer only, as Fill does. Works in picture tabs too.
      - (Done 2026-12-30, as decided by the user) Symmetry: what is
        painted on one half is mirrored on the other (left-right,
        up-down, or both). Two switches in the main toolbar, in the same
        group as the arrows that move the image. The line starts in the
        middle of the icon and can be dragged, by its ends outside the
        icon's area, half a pixel at a time; a double-click there puts it
        back. Each tab has its own lines (not saved). Works with every
        tool that paints but Gradient and Text. The toolbar's gaps became
        smaller to make room for the two buttons.
    - 14b. Live effects (per layer, switchable, with Undo, as Brightness,
      Glow and Shadow; also in Batch > Effects):
      - ★ Outline: a 1-3 pixel border around the shape in a chosen
        colour.
      - ★ Colour overlay (tint): the whole layer in one colour, keeping
        its light and dark, for colour variants of one drawing.
        Decided (user 2026-12-30), done: white stays white and black
        stays black, everything between takes the colour (100% is the
        whole layer in shades of it, less mixes with the original, grey
        is greyscale). Only the drawing is tinted: applied first, so the
        outline, glow and shadow keep their colours. Strength 0-100%, a
        Colour button, Default is strength 0; per image, on shared
        layers too, and in Batch > Effects.
      - Effects window (user 2026-12-30), done: the effects on the left
        and the previews on the right, no frames, one line per effect
        with thin lines between. An effect's values show only while it
        is ticked; the window keeps its size. An effect ticked for the
        first time starts neutral, one set before gets its old values
        back. On a shared layer an effect that is not ticked says "From
        shared layer" in italics when the file has it; this replaces
        "Own" beside the checkbox.
      - Bevel and emboss: a light edge on one side, a dark on the other.
        (Done 2026-12-30, as decided by the user) Bevel: a rounded edge
        inside the picture, 1 to 8 pixels wide, Strength 0-100%. The
        light's angle has a slider that starts at the top left; Pressed
        in swaps light and dark; always white light and black shade, no
        colour buttons. After tint and brightness, before the outline,
        and the picture's shape stays. Default is 4 pixels at 75%; per
        image, on shared layers too, and in Batch > Effects.
      - Hue, saturation and contrast, beside Brightness; a greyscale
        switch for disabled or ghosted looks.
        (Done 2026-12-30, as decided by the user) Colours: an effect of
        its own with Hue (-180 to 180), Saturation and Contrast (-100 to
        100), all 0 by default; Brightness stays by itself. Contrast 100
        is three times as far from middle grey. No greyscale switch:
        Saturation -100 is that. Applied first, before the tint; per
        image, on shared layers too, and in Batch > Effects.
      - Inner shadow and inner glow.
        (Done 2026-12-30, as decided by the user) One effect, Inner
        shadow, with Strength, Horizontal, Vertical, Softness and Colour:
        a light colour with no offset is an inner glow. After the bevel,
        before the outline; the picture's shape stays. Default is black
        from the top left (2 right, 2 down, softness 2.0, 75%); per
        image, on shared layers too, and in Batch > Effects.
      - Gloss: a soft white shine over the upper half.
        (Done 2026-12-30, as decided by the user) Strength, Size (how far
        down, in percent) and Curve (the lower edge: curved up, straight
        or curved down). Measured from the top to the bottom of what is
        drawn on the layer, so it follows the drawing. After the inner
        shadow, before the outline; the picture's shape stays. Default
        is 60%, half, curved down; per image, on shared layers too, and
        in Batch > Effects. With it 14b is complete.
    - 14c. Layers:
      - ★ (Done 2026-12-29, as decided by the user) Opacity per layer: a
        live effect in the Effects window, in a frame of its own
        (since 2026-12-30: a line, see 14b), per
        image, applied last, so the outline, glow and shadow fade with
        the drawing. "Own" for a shared layer as the other effects (its
        own at 100% takes the file's away); also in Batch > Effects.
        EFFX has it as "fade", 100 - opacity, so that 0 is none there
        too. The proposal was:
        Opacity per layer (0-100%), for badges and overlays. For a
        shared layer, either the shared file's own opacity, or the
        icon's own (that would change 12i, where an icon keeps only a
        shared layer's place in the stack and whether it is shown).
      - Blend modes per layer: multiply, screen, overlay.
        (Done 2026-12-30, as decided by the user) A chooser Blend with
        the Opacity effect, under its one tick: per image, on shared
        layers too, and in Batch > Effects. The whole layer blends, with
        its outline, glow and shadow. Over nothing it is as Normal.
        Merge writes it into the merged pixels (it then only works on the
        layer below; the request says so when there are more under it);
        Apply keeps it as a setting. In Batch it has a choice of its own,
        so setting an opacity leaves the blend modes, and the reverse. The Transform window's preview has no effects, so no
        blend mode either.
    - 14d. Transformations:
      - Skew and perspective, in the Transform window. (Done 2026-12-30:
        sliders, horizontal and vertical, for each; also in Batch >
        Transform. In one resample with the other changes, after the
        turn, so the directions are the screen's. A text layer becomes
        pixels by it, after a question. The window got the Effects
        window's layout at the same time (user): rows with a switch
        that show their values while on, the preview at the right;
        the keys of the turn and flip buttons switch their rows on.)
      - Trim: crop to the content (transparent edges off), and centre
        the content in the icon. (Done 2026-12-30: Icon > Trim... and
        Centre, and in Batch. What is seen counts, effects included,
        both images together. Trim asks, with Trim square as a choice;
        16 x 16 at least. Not in the toolbar (user).)
      - Cursor keys for the toolbar's arrow buttons, which already move
        the image one pixel. (Done 2026-12-31: Shift moves 8 pixels;
        after a click in the explorer they go to that. Undo for the
        keys and the buttons, shared layers too; a held key is one
        step.)
      - Scaling with a choice of filter: smooth, or nearest neighbour
        for pixel art. (Done 2026-12-31: Scaling, Smooth or Sharp
        pixels, in the Transform window, Batch > Transform and New icon
        from picture. Sizes 10 to 400%: the slider stays 50 to 150% so
        that it keeps its fine control, a number field beside it takes
        the rest (user); Rotate has a field too. The brush stays 50 to
        150%.)
    - 14e. Icon helpers:
      - The selected image from the normal one with one button: today
        it is Copy to Selected image, then Glow, its Default and Use in the
        Effects window (the OS4 selected look).
        Grew into step 16 (user 2026-12-30).
      - Preview on the Workbench backdrop, at real size, with the
        label under the icon.
      - Size variants: one drawing, versions at 48, 64, 128 and 256
        with touch-ups per size.
      - Emblem positions: a shared layer placed in a chosen corner with
        one click (an offset per icon, moved with the arrow buttons, is
        there since 12o).
      - A palette from an image: the colours of an existing icon as the
        palette, for icon sets that must match.
      - Contrast check: a warning when an icon is too faint on a light
        or a dark backdrop.
    - 14f. Text tool (asked for by the user 2026-12-21, so it is taken;
      how it works is decided before work starts; done 2026-12-22):
      - Writes text in the icon with a chosen font, size and style.
      - Effects on the text, as on a layer (Glow, Shadow, Outline, ...).
      - The text stays editable: it can be changed at will later, also
        its font. So it is kept as text in the .iced file (a text
        layer, perhaps) and drawn again when it changes, not only
        stored as pixels.
    - 14g. Shared layers in an icon (asked for by the user 2026-12-21,
      so they are taken; how they work is decided before work starts):
      - Local effects on a shared layer: an icon can give a shared layer
        effects of its own, which replace the shared file's effects in
        that icon only; the icon still takes the layer's pixels from
        the shared file, so changes to the drawing still show. The
        .iced file keeps the local effects with the layer's place.
      - Make local: turns a shared layer in an icon into an ordinary
        layer of the icon, a copy of the shared pixels (and effects)
        as they are then; later changes to the shared file no longer
        show in that icon.
      - Decided (user 2026-12-29), done:
        - The Effects window offers shared layers. Each effect has its
          own tick there ("Own" until 2026-12-30): ticked, the icon has
          its own for that effect (at 0: none); not ticked, it is the
          file's and follows it. Per image, as all effects. A first
          version with one switch for all effects was replaced the same
          day (never released). Reset takes all ticks off. Apply stays
          off for a shared layer.
        - The layer list says "own fx". In the .iced file: EFFX in the
          shared layer's FORM LAYR, where on means own (beta 2 ignores
          it).
        - Make local is in the layer list's right-click menu; it asks
          first and has no Undo (remove the layer and add the shared
          one again). The effects stay live, a shared text stays text.
        - Batch > Effects changes a shared layer only when it is chosen
          from the list, never as the top or bottom layer. Set and Turn
          off give own effects (Turn off: own at 0); a fourth choice,
          Use the shared file's, takes the own effect away.
        - No layer name is typed in Batch > Effects any more: Choose a
          layer... lists the layers of the chosen icons, with in how
          many of them each is; shared and ordinary ones of the same
          name are separate.
    - Next (user 2026-12-21): 14b Outline (done 2026-12-21), then 14f
      the text tool (done 2026-12-22).
      Decided:
      - Outline: a live effect like Glow and Shadow, per layer and per
        image, with a switch, a width of 1 to 4 pixels, its own colour
        button and a Default button; outside the shape only (the
        drawing stays untouched where it is opaque; like the glow, the
        line shows through where the picture is partly clear).
        Order: brightness, outline, glow, shadow (today: colours,
        tint, brightness, bevel, inner shadow, gloss, outline, glow, shadow, opacity), so the glow and the
        shadow go around the outline too.
        Also in Batch > Effects, kept in the .iced file.
      - Text tool: a new kind of layer, a text layer (text, font, size,
        style, colour, anti-alias), placed with the arrow buttons,
        with effects like any layer, kept as text in the .iced file. A
        click with the Text tool puts a text layer there and opens a
        window (text, font requester, size, style, colour) with a live
        preview; a double-click on the layer edits it again. Painting
        is off on a text layer; Make pixels turns it into an ordinary
        layer (it asks first), like Make local in 14g.
      - Text tool (user 2026-12-21): free rotation (any angle) and
        sub-pixel rendering for smooth text. The text is drawn from the
        font's outlines at the angle and at fractional pixel positions,
        with grey anti-aliasing, not turned as a bitmap afterwards, so
        it stays sharp at every angle and stays editable. (Not LCD
        colour sub-pixels: their colour fringes would show on an icon
        that is seen on any backdrop.) That needs outline fonts
        (TrueType, Type 1 through the system's font engine); bitmap
        fonts are left out of the font requester.
      - 14f done (2026-12-22): the Text tool and text layers, as
        decided below. A click on a text edits it (also covers a
        double-click); Make pixels is in the layer list's right-click
        menu.
      - Text tool, decided (user 2026-12-22):
        - Several lines in a text layer, each line aligned left,
          centred or right (a chooser).
        - Style is the font variant picked in the font requester
          (DejaVu Sans Bold, ...), plus Bold and Italic switches that
          embolden or slant a font that has no such variant.
        - The size is the font's height in icon pixels.
        - Transform, Batch Transform, Icon size and Crop change a text
          layer's settings, so it stays text and sharp: rotation adds
          to its angle, size scales the font, moves move it. Flips are
          not offered for text (Make pixels first).
        - Rendering: FreeType, linked into iconed from the SDK, reads
          the font file the .otag names (OT_FontFile: TrueType,
          Type 1). It draws each glyph from its outline at the angle
          and at its fractional position, without hinting, in 256
          grey levels. iconed grows by about 1 MB.
15. A possible work item (user 2026-12-21), not decided yet: an ARexx
    port, so other programs and scripts can automate icon handling
    with iconed. docs/arexx.md is the proposed interface, sent to other
    developers for review; their comments decide what is built, and
    when (after step 14 or between its items).
16. Styles for the selected image (user 2026-12-30): a larger piece of
    work for later. Discussed, nothing decided, nothing built. It came
    from "The selected image from the normal one with one button" (14e).
    - What the user asked for:
      - iconed comes with a handful of ready ways to make the selected
        image. Users can define their own, from scratch or by copying
        one that is there.
      - One may hold any effect and any transformation.
      - It can be applied to the current icon, or as a batch operation
        to several icons.
      - Copying the normal image is optional: in many icons the selected
        image has the usual effect but is another drawing (the folder
        opens, a paper fold is undone).
    - Open questions of the user, with Claude's suggestions (none of
      them decided):
      - Should the original selected image be kept, so that another
        scale or rotation can be applied to it later? Suggestion: make
        it live. The drawing stays untouched; size, rotation, flip and
        move, then the effects, are worked out for the previews and the
        export, on all layers together (shared and text layers too).
        That also gives one glow around the whole icon; today each layer
        has its own, which falls on the layers below it. Today effects
        are live, but transformations are written into the pixels (of a
        text layer: into its settings) and leave shared layers out.
      - How does it fit with the Batch, Effects and Transform windows,
        combined or separate (combined might be messy)? Suggestion:
        separate. Effects and Transform stay for single layers and the
        drawing; a new Selected image window has the list, a preview,
        the source of the drawing, and New, Copy and Edit (the ready
        ones can only be copied); Batch gets one new entry with the same
        list.
      - What to call them: template, macro? Suggestion: style. Macro
        sounds like recorded steps (and ARexx, step 15), template like a
        file that a new icon starts from.
      - How awkward is it to paint on the drawing without its live
        transformation? Perhaps a live transformed layer should only be
        edited on its own, without the other layers in view (user).
        Suggestion: that suits a single transformed layer, which no
        longer lines up with the others: the view shows it transformed,
        with painting off, and the Edit button in the Layers panel opens
        its drawing alone in a tab, as for a shared layer. When the whole image is transformed
        the layers still line up, so they can stay in view, with a
        Drawing / Result switch for the view (painting off in Result).
        Painting on the transformed picture itself is not suggested: a
        pixel on the screen would not be a pixel of the drawing.
    - Questions still to answer:
      - Live, or written into the pixels with a copy of the original
        kept?
      - Live transformations for the whole image only (single layers
        perhaps later), for both from the start, or always edited alone?
        Suggestion: the whole image only at first.
      - Where the drawing comes from, per icon: the normal image, live,
        so that the selected image follows its changes, or a drawing of
        its own, which can start as a copy. Is that the choice wanted?
      - A style is edited later: do the icons that use it change?
        Suggestion: no, each icon keeps its own copy of the settings
        until the style is applied again (by batch too); the other way
        is as with shared layers.
      - Where the user's own styles are kept: with iconed's settings,
        in the project, or both? Suggestion: with iconed's settings.
      - Which styles come with iconed? Suggestion: the AmigaOS 4 look
        (darker, with a glow) as one of them.
      - What to do when a glow does not fit inside the icon (today:
        Default for Size in the Transform window)?
    - To keep in mind: in many older icons the glow is already in the
      selected image's pixels, so a style with a glow would add a second
      one. They need the normal image as the source, or a drawing
      without the glow.
17. A separate shell tool without a GUI that makes and changes icons
    for scripts, from the same source files (user 2026-12-31). Planned
    in docs/icontool.md; its name is chosen later. Nothing built.

## Later, depending on feedback

- Image tabs are read-only. Editing pictures may come later, depending
  on what users ask for.
