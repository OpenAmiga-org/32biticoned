# 32biticoned

iconed: AmigaOS 4 editor for 32-bit (24-bit colour + 8-bit alpha) icons, in
C (1.0, 1.2) and C++ (final release, 2011) versions. By Robert Szacki.
iconed is an
[OpenAmiga.org project](http://openamiga.org/?function=gitproject&name=32biticoned).

Download: [32biticoned.lha on OS4Depot](https://os4depot.net/?function=showfile&file=graphics/iconedit/32biticoned.lha) (the icon editor; version 1.5 there). Version 1.6 is built from this repository (see Building).

## Layout

- `src/`: iconed, the C++ version with a ReAction GUI (the 2011
  "final release" plus the 1.5 features, see Design notes). On `main`
  it is 1.6 with five windows; on the `development` branch it is 2.0,
  one window with a tab for each open icon.
- `old/1.0/`, `old/1.2/`: the first C versions (2011-01-05, 2011-01-09);
  `old/1.2/` includes a built `iconed`.
- `package/32biticoned.readme`: the OS4Depot readme.
- `package/32biticoned/`: files for the archive: `GettingStarted.guide`,
  `beta2-changes.readme` (what is new since 2.0 beta 1) and `Images/`,
  toolbar images for systems without AISS and the start window picture.
- `package/icons/`: the release icons (`.info`) and their pictures.
- `docs/workspace.md`: the agreed design for projects, the project
  explorer, image tabs and Build (built in 2.0), and the plan after
  beta 2.
- `tools/make_lha.sh`: packs `dist/32biticoned.lha`.
- `tools/make_icons.py`: prepares the icon pictures for mkicon.
- `tools/update_readme.py`: makes the Changelog below from the readme.

## Installation

Unpack `32biticoned.lha` and drag the `32biticoned` drawer to where you
want it. Start `iconed`; `GettingStarted.guide` is the manual. The
window position, palette, last projects and settings are saved in `ENV:` and
`ENVARC:32biticoned.config`.

## License

MIT, see [LICENSE](LICENSE): Robert Szacki (1.x, with his permission)
and Björn Hagström (2.0). Contributions are accepted under the MIT
licence; each contributor keeps the copyright of their own changes.
`src/projectexplorer.c` and `.h` are an unchanged copy of
[ProjectExplorerGadget](https://github.com/OpenAmiga-org/ProjectExplorerGadget)
(public domain).

## Building

`src/makefile` builds `iconed` with the adtools GCC 11 cross compiler,
for example in walkero's Docker image:

    docker run --rm -v "$PWD":/work -w /work/src \
        walkero/amigagccondocker:os4-gcc11-3.7.0 make CXX=ppc-amigaos-g++

GCC 13 and 15 from adtools do not build it: their C++ front end
miscompiles calls through AmigaOS interfaces
([AmigaLabs/adtools#64](https://github.com/AmigaLabs/adtools/issues/64)).
On AmigaOS 4 itself, run `make` in `src/` (`CXX` is `g++`).

Then pack the release (needs `ppc-amigaos-strip` and LHa for UNIX):

    tools/make_lha.sh

## Design notes

- The source of 1.5 (OS4Depot, 11.04.2011) was never committed; the
  repository's last commit was one day older. Version 1.6 adds its
  changes back, reconstructed from the 1.5 binary: the filled polygon
  tool (`StorePolygon`, `StoreTemp`, `RestoreTemp`,
  `CreateFilledPolygon` and an area rastport in `main.cpp`), the pipette
  fix, the colour wheel's first colour, alpha channels of datatype
  pictures in `CProject::LoadImage`. 1.5's `PROGDIR:IconEditor.config`
  became `ENV:`/`ENVARC:32biticoned.config` in 1.6 (the old file is
  still read when there is no new one), with a built-in default palette
  (the colours of the config file that came with 1.5).
- Toolbar images: `TBImage()` in `gui.cpp` takes `TBImages:<name>` when
  that file exists (requesters off while it looks), else
  `PROGDIR:Images/<name>`.

## Original project description

The OpenAmiga.org project page described the goal like this:

> Using the same overall functionality as the old icon editor. But fully
> 32Bit (24bit image, 8 bit alpha)
>
> Some points:
>
> - Load any type of icon images using icon library.
> - Always storing icons as 32bit OS4 icons.
> - Editing both normal and selected image
> - view for editing the alpha map as a greyscale 8 bit image in the gui
> - 32 bit view where you can both paint using different tools as well as
>   decrease/increase transparency for individual pixels.
> - 24Bit view for editing the 24bit color map without the alpha map showing
> - Apply selected image effects like: Darken, Transparency, Color tinting
> - Loading images using datatypes to use as the icon images
>
> Nice to have features
>
> - Scaling the icon bitmaps
> - Applying glow effects
> - Antialiased line and elipse drawing (with alpha)
> - Importing 32Bit brush images that you can brush paint with on you icon
>   image
> - Saving the normal and selected images separately so that you can import
>   them into a paint program and later import it back into the icon editor.
> - Convert other icon types to 32Bit, such as PNG icons to AmigaOS icons

## Changelog

<!-- changelog start: made by tools/update_readme.py from package/32biticoned.readme -->
- **2.0** (2026-12-16):
  - One window instead of five: the main toolbar at the top, the paint tools on the left, the zoomed image with its scrollers and the preview in the middle, the colours at the bottom.
  - Tabs: several icons can be open at the same time, each with its own undo. New and Open add a tab; Icon/Close Icon (Amiga+W) or the tab's close button closes one. Closing the last one leaves an empty view ("No icon loaded"); the buttons and menu items that need an icon are disabled until New or Open. Up to 32 icons; the tabs that don't fit are in a list at the tab bar's end. The right mouse button on a tab: Close, Close others, Close all, Show in explorer.
  - Effects window: brightness and glow of the image, shown live, with undo/redo; its Default buttons give the look of the AmigaOS 4 selected images; a Layer chooser gives each layer its own effects.
  - Live effects: each layer keeps its effects for each image and they are drawn over its pixels, which they never change; each effect has a switch; painting shows them at once; the main Undo takes effect changes back; the saved icon has them in its pixels, the .iced file keeps them as settings; the layer list marks layers with effects ("fx"); the Effects window's Apply writes them into the pixels; Merge and the copy to the other image take them along. Ctrl + mouse wheel zooms the image.
  - Transform window: size, rotation (exact quarter and half turns, or any angle), flips and moves of the layers about a centre marker that can be dragged, shown live, written into the pixels on Use after an "are you sure". Apply to Whole icon turns all the icon's own layers together, on one image or both.
  - Select, Copy, Paste (between icons too), Brush (paints with the copy, shown under the pointer) and Eraser; pen sizes 1 to 32 and anti-alias for the drawing tools, the pen shown under the pointer.
  - The brush can be turned and flipped from the toolbar (also Z, Shift+Z, X and Y), turned to any angle and sized from 50% to 150% (also [, ], - and +), and paints in one of five modes: Normal, Replace, Colour, Erase and Behind.
  - Filled ellipse tool.
  - Outline effect: a line around the picture, 1 to 4 pixels wide, in a colour of its own, live like the other effects (also in Batch > Effects).
  - Tint effect: a layer in shades of one colour, keeping its light and dark, with a strength (also in Batch > Effects).
  - Colours effect: the hue, saturation and contrast of a layer, also for greyscale (also in Batch > Effects).
  - Bevel effect: a light and a dark edge that make a layer look raised or pressed in, with a size, a strength and the light's angle (also in Batch > Effects).
  - Icon > Trim cuts the empty edges off an icon (or makes it square), Icon > Centre moves the drawing to its middle; both also in Batch.
  - Transform window: skew and perspective, also in Batch > Transform. The window is laid out as the Effects window: a switch for each kind of change, the preview beside them.
  - Transform window: sizes from 10% to 400% and exact angles in number fields beside the sliders (the size also in Batch > Transform).
  - Sharp pixels: scaling that keeps the hard edges of pixel art, in the Transform window, Batch > Transform and New icon from picture.
  - The cursor keys move the current layer a pixel, with Shift 8; Undo takes a move back, also one made with the arrow buttons (which emptied the Undo list before).
  - Blend modes: a layer can multiply, screen or overlay the layers below (with the Opacity effect, also in Batch > Effects).
  - Gloss effect: a white shine over the upper part of a layer, with a straight or curved edge (also in Batch > Effects).
  - Inner shadow effect: a shadow inside a layer's edges, or an inner glow in a light colour (also in Batch > Effects).
  - The Effects window has the effects on the left and the previews on the right; an effect's sliders are shown only while it is ticked.
  - Opacity effect: a layer fades as one, from 100% to 0% (also in Batch > Effects).
  - Fill tool: a click gives an area of one colour the current colour, with a tolerance (0 to 100), inside the selection when there is one.
  - Gradient tool: drag a linear or radial gradient from the current colour to a second one over what is on the layer, inside the selection when there is one.
  - Corner radius for the rectangle and the filled rectangle: rounded corners of 0 to 32 pixels, smooth with Anti-alias.
  - Polygon tool: the outline of a polygon, with the pen size and anti-alias. The filled polygon can be smooth too, with Anti-alias.
  - Pens for the drawing tools and the Eraser, chosen below the previews: Pen, Soft pen, Airbrush (builds up while it is held), Marker, Calligraphy pen and Dither pen, each with a sample in the list. The Eraser remembers its own.
  - Pen sizes up to 32 (16 before).
  - Select tool: ellipse, free shape and magic wand beside the rectangle; Shift adds and Ctrl takes away. Copy, Del and New icon from selection follow the shape, and all paint tools stay inside the selection.
  - Symmetry: two buttons in the toolbar mirror what you paint, left to right, up to down or both. The mirror line can be moved.
  - Retouch tool: smudge, blur, sharpen, lighten or darken what is on the layer, with a pen size and a strength; in the alpha channel it changes the transparency.
  - Tabs and windows show the underscores in the names of icons, pictures, layers and fonts.
  - The buttons that move a layer up and down are in the row with the other layer buttons, which leaves more room for the list.
  - Undo while a polygon is being drawn drops the polygon only (it undid the step before it).
  - After a change between Workbench and iconed's own screen the toolbox shows the tool in use as pressed (it always showed Freehand), and the selected image, alpha channel and grid buttons show whether they are on.
  - Text tool: a click puts a text layer on the icon and opens the Text window (text in several lines, outline font, size in pixels, Bold, Italic, lines left, centred or right, colour, any angle); the view shows it as you type. The text is drawn from the font's outlines (FreeType) with smooth edges at its exact place, so it is sharp at any angle, and stays text in the .iced file. A click on a text changes it again; Transform (without skew and perspective), crop and the batch actions keep it text. Make pixels (right-click the layer list) turns it into an ordinary layer. Shift+click always adds a new text. A text layer is named after its text.
  - Layers panel: Add opens a menu (Layer, Text layer, Shared layer...), in place of the Add shared button; Rename became Edit, which renames an ordinary layer, opens the Text window for a text layer and opens a shared layer's file in a tab. Merge into a text layer makes it pixels first (it asks).
  - Shared layers can have effects of their own in an icon: tick an effect in the Effects window, and it replaces the shared file's there; the drawing still follows the file. Batch > Effects does it for many icons, with the layer chosen from a list of their layers. Make local (right-click the layer list) turns a shared layer into an ordinary one of the icon.
  - Shadow effect in the current colour, with horizontal and vertical offset and softness, and a Colour button that opens a colour window; image buttons for Undo and Redo in the Effects window.
  - Layers: add, remove, merge, edit (rename) and move them, show or hide them with a checkbox; each has its own undo; the icon is saved with the visible layers merged.
  - GettingStarted.guide rewritten for 2.0.
  - Projects: a drawer of icons with a project file (name.icedp) that remembers the open tabs. A start window lists the last projects; the Project menu has New, Open and Close Project and the last ten projects, and the icon items are now in the Icon menu. New project, Open project and Build also have buttons at the toolbar's left end.
  - The project explorer: the project's drawers, icons (name.info and name.iced as one entry) and pictures in a tree at the left of the window, with a bar to drag for its width. Double-click opens an icon or a picture; drag an entry onto a drawer to move it. Ctrl+click and Shift+click select several entries to move or delete together. The right mouse button gives New icon, New drawer, Rename, Move, Delete and Export. In a project, Save writes the .iced file and Export writes the icon (.info), asking before it replaces one. Project > Add to Project copies an icon opened from elsewhere into a drawer of the project.
  - Image tabs: a picture (any datatype picture, up to 64 million pixels) opens read-only in its own tab, with zoom from 1x, scrolling, Select and Copy, to paste parts of it into icons.
  - The Transparency window: for a picture with a palette, click colours in the palette or the picture to make them transparent. In a project the choice is kept in the project file. Pictures that define their own transparent colour (GIF, IFF) use it, and the Transparency button chooses again.
  - New Icon from Picture: an icon from a picture or a part of it, scaled to fit, scaled to fill, or cut out 1:1, at a size up to 256 x 256 or at the picture's own size, and with a name, beside the picture. With two pictures selected in the explorer, New icon from images: the first the normal image, the second the selected one.
  - Build and Rebuild All: the project's icons into its "build" drawer, only those that changed (Rebuild All: all of them), with a progress window. The explorer builds one icon or a drawer.
  - Shared layers: the icons in a project's "Shared" drawer are layers that its icons can use (Add > Shared layer... in the Layers panel). A change to one shows in every icon that uses it. The explorer makes them (New shared layer..., or Shared layer from .info...); renaming one renames it in the icons, and a missing one is shown in red, fails Build and makes Export ask.
  - The explorer shows each icon's image beside its name, scaled down to the height of the text, and marks each icon's state by its name: italic (only .info), green (not exported yet), blue (changed since the export), plain (exported).
  - Images are always held as 32-bit ARGB, whatever the screen's depth. A picture loaded into an icon keeps its full colours on a 16-bit screen; before, it was cut down to the screen's colours.
  - The view's bottom left corner shows the pixel under the pointer, and the start, end and size of a shape or selection while it is drawn.
  - An Icon size window, from the toolbar or Icon > Icon Size... (it replaces the Sketchboard menu): common sizes from 16 x 16 to 256 x 256, or any width and height, with Use and Cancel. New Icon asks the size in the same window; a project remembers the last one.
  - Icon > Edit Icon Data... (Amiga+I): the icon's type, default tool, stack, tool types, position on Workbench, frameless, and for disks, drawers and the trashcan the drawer window's place, size and view. The .iced file keeps them; an icon opened from a .info starts with its data. It replaces the Icon Type menu.
  - New Icon asks the type as well as the size (also New icon... in the explorer); the type gives the default image, and iconed keeps the last type.
  - The previews' right mouse button menu has "Copy to Selected image" (over the normal image) or "Copy to Normal image": all layers, with their effects, after a warning. It replaces Images/Copy Image. "Swap images" swaps the two images. An icon or picture dragged from the explorer onto a preview replaces that image.
  - Open... opens icons, .iced files and pictures: a picture is known by what it holds, whatever its name, and a file with an icon (a tool, a project) opens its icon; any other file gets a warning. It replaces Images/Load Image...
  - The Effects window has an Apply button, between Use and Cancel, that writes the effects into the layer's pixels after a warning. It replaces Images/Apply Effects; the Images menu is gone.
  - iconed opens on Workbench, so icons can be dragged onto its window. Own screen in the Settings window moves it to a 32-bit screen of its own and back, keeping the open icons. On a Workbench of 256 colours or fewer iconed always uses its own screen.
  - Preview background in the Settings window, or a right-click on either preview, chooses what is shown behind the icon in the previews: checkered, grey, black or white.
  - iconed takes its colours from the screen, as GUI prefs sets them. Dark mode in the Settings window opens it on its own screen in dark colours.
  - The Settings window (Settings > Settings...): the screen, Dark Mode, the preview background, and the colours iconed draws with: the transparency checkerboard (and its square size), the grid, the explorer's marks and Dark Mode's colours.
  - An Edit menu: Undo, Redo, Copy, Copy Merged and Paste. Copy Merged (also Ctrl+Shift+C) copies what you see: all shown layers with their effects, from the selection or the whole icon.
  - .iced files and the project file (.icedp) are IFF files (FORM ICED, FORM ICDP). 2.0 beta 1's .iconproject files still open.
  - The explorer: Home, End, Page Up and Page Down; after a click in it, Return opens the selected entries, Del deletes them, Shift+F6 renames and F6 moves them (a setting turns these two off) and typing a name jumps to it. A right-click selects at once, and renamed or moved drawers stay open.
  - The project remembers the explorer's open drawers, selection and scroll position. Expand all (and * on the keypad) opens a drawer and all drawers in it; Collapse all closes every drawer.
  - The explorer shows drawers (Shared in gold) and pictures with small symbols; Show in Workbench and Copy path in its menu; a setting selects the shown tab's entry in it.
  - Copy, cut and paste of explorer entries (Amiga+C, X, V after a click in the explorer, and in its menu); cut entries are greyed until pasted. Copy Merged on Amiga+M.
  - The shared layers' drawer is now ".shared" (shown as Shared), so a drawer of your own called Shared stays yours; it can be renamed, moved or deleted after a warning.
  - Add > Shared layer... (Layers panel) puts the shared layer at the bottom, as a base under the icon.
  - Batch actions in the explorer's menu, on the selection (a drawer: all its icons): Export, Make layered, add or remove a shared layer, icon data (only the ticked fields, tool types set or removed one by one), icon size (centred or from the top left), trim, centre, live effects on one layer and Transform (size, rotation, flips, skew, perspective, move of whole icons). Over pictures: new icons from pictures, saved beside them.
  - iconed opens the files it is started on, from Workbench (as the default tool of an icon, or with shift-click) or the Shell (`iconed <file>`), with no start window. A project file (name.icedp) opens its project.
  - .iced files keep the layers and the whole icon: Save with layers and Save with layers as in the toolbar and the Icon menu, and Open opens them like icons (.iconproject files of beta 1 still open).
  - The view is larger than the icon: the icon can be scrolled anywhere in it, and drawing over its edges paints only the part inside.
  - iconed asks before it closes an icon or quits with changes that are not saved. Save on a new icon asks for a file name.
  - The settings keep one window position (default: the whole screen); the palette of a 1.x settings file is taken over.
  - The previews have a square each, the image centred in it; radio buttons above them choose the image to edit, and holding the mouse button on a preview shows the other image.
  - The colour wheel is round, and the colours are aligned with the image area. The screen is called "32BitIconEd".
  - While a smaller window (Rename, Move, Effects, Build...) is open, the main window waits with a busy pointer; a click on it brings the smaller window to the front.
  - Saving an .iced file, the project file or the settings writes the new file first, so the old one stays if the save fails.
  - Toolbar images are read once; iconed no longer keeps the files in `Images/` locked (it never freed them, not even after quitting).
- **1.6** (2026-12-15):
  - First release from the OpenAmiga.org repository, rebuilt with a current compiler (adtools GCC 11).
  - The features of 1.5 are back in the source (its source was never committed): the filled polygon tool, the pipette fix, the colour wheel's first colour and alpha channels of datatype pictures.
  - Tooltips (help bubbles) for all toolbar buttons. The toolbox and the project window are normal windows now, so that their tooltips show when they are active; Ctrl+Z and Ctrl+Y work in them too.
  - Toolbar images that are not in `TBImages:` come from the new `Images` drawer, so AISS is no longer required.
  - The settings are saved in `ENV:` and `ENVARC:32biticoned.config` instead of the program's drawer; 1.5's `IconEditor.config` is read when there is none yet. A missing file no longer gives a random palette: the default palette is built in.
  - New icons in the AmigaOS 4.1 style.
  - Released under the MIT licence.
- **1.5** (2011-04-11):
  - Fixed loading images with alpha mask through datatypes.
  - Fixed pipette tool bug.
  - Fixed initial colorwheel state.
  - Configuration saved to directory with program.
  - Added Filled Polygon tool.
<!-- changelog end -->

## History

The project was created on OpenAmiga.org in 2008. Robert Szacki wrote iconed
in 2010-2011 in the OpenAmiga.org Subversion repository. Moved to GitHub in
November 2026, with its full commit history. Made public under the MIT
licence in December 2026, with Robert's permission; 1.6 is the first
release built from the repository.

MIT: see `LICENSE`.
