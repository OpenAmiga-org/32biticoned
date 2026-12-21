# iconed 2.0: test checklist before beta 2

Everything added since beta 1, to try by hand before beta 2 is made.
Each line says what to do and what should happen. Tick it when it
works; write what went wrong under "Notes" at the end of its section.
GettingStarted.guide has the details of each feature.

Claude tested all of this on the QEMU guest. Never tried there:
real hardware, out-of-memory messages, Build of one-image icons, and
switching windows while holding a brush key.

## 0. Before you start

- [ ] Install from `test_builds/32biticoned-2.0-dev.lha`. Make a copy of
      `ENVARC:32biticoned.config` first if you want to go back to it.
- [ ] Have at hand: a few .info icons (OS4 32-bit, older ones, a disk
      and a drawer icon), a beta 1 `.iconproject` file, some pictures
      (PNG, JPG, a GIF or IFF with a palette, one large picture).
- [ ] Work on copies: batch actions change files on disk and can't be
      undone.

Notes:

## 1. Start-up and projects

- [ ] Start iconed from Workbench without a file: the start window
      shows the 32BitIconEd picture above the list, as wide as it, and
      lists the last projects (empty the first time). The main window
      is not shown until you choose; Open shows it once, with the
      explorer and tabs already in it (it doesn't vanish and come back).
- [ ] Opening a project (start window or Project menu): a small
      window says "Opening the project ..." with the icon or drawer
      being read, and closes when the project is there.
- [ ] No project, then Project > Open project...: the explorer is
      added to the open window, which stays where it is.
- [ ] New project...: choose a drawer, type a name. `name.icedp`, a
      `build` drawer and a `.shared` drawer appear in it; the project
      opens with the explorer on the left, Shared at the top.
- [ ] Project > Close Project, then Open Project...: the same tabs open
      again, the same tab in front.
- [ ] Start window: Open, Return, double-click, Remove from list, Open
      other..., No project (also Esc).
- [ ] Rename or move a project's drawer outside iconed: the start
      window marks it "not found", and opening it says why.
- [ ] The Project menu lists the last projects; picking one opens it.
- [ ] Start iconed on an icon (default tool, shift-click, or
      `iconed <file>` in the Shell): no start window, the icon opens.
- [ ] Start it on an `.iced` file: it opens with its layers. On an
      `.icedp` file: its project opens.
- [ ] Drop an `.icedp` on the window: that project opens in place of
      the open one.
- [ ] Open an icon from outside the project: its tab name is in
      italics. Project > Add to Project... copies it into a drawer you
      choose in the same drawer tree as Move... (section 3), and the
      tab is then the copy. The window is wide enough for its title.
- [ ] In a project, Save writes the `.iced` file, and Save with Layers
      is disabled. Export Icon... writes the `.info` and asks before
      replacing one. "Don't ask again" stops the question, and Project
      Settings... turns it back on.
- [ ] The window title shows the open project.
- [ ] Quick mode (No project): opening, editing and saving icons from
      anywhere works as before.

Notes:

## 2. Screen and the Settings window

- [ ] iconed opens on Workbench. Icons can be dragged from Workbench
      onto its window.
- [ ] Settings > Settings...: the window opens. Cancel and Esc leave
      everything as it was, and OK keeps your choice after a restart.
- [ ] Own screen on: iconed moves to its "32BitIconEd" screen with
      the open icons kept. Off: back to Workbench. Each screen keeps
      its own window position.
- [ ] Dark mode on: iconed is dark on its own screen, and Own screen
      can't be turned off. Dark mode off: it stays on its own screen
      in normal colours.
- [ ] Preview background: Checkered, Grey, Black, White. The same
      choice is in the right-click menu over either preview.
- [ ] Colour editor: change the checkerboard, grid, explorer and Dark
      Mode colours with the sliders. Default and All colours default
      bring them back. You see the changes where those colours are
      used.
- [ ] Checkerboard square size (1-32): the previews change, and the
      Effects and Transform windows show the squares twice as large.
- [ ] "Select the shown tab's entry" on: switching tabs selects that
      icon in the explorer and opens its drawers.
- [ ] "Shift+F6 renames, F6 moves" off: the two keys do nothing.
- [ ] If you can: with Workbench at 256 colours or fewer, iconed opens
      its own screen and says why.
- [ ] Do the colours look right on your GUI prefs (normal mode follows
      the system pens)?

Notes:

## 3. The project explorer

### Looks

- [ ] Drawers, icons and pictures are listed; `build` is not. Shared
      comes first in bold, with a gold drawer; drawers inside Shared
      have the gold drawer too.
- [ ] Each icon shows its tiny image, as the layers look now. Drawers
      show a small Amiga drawer. Pictures show a small picture with
      their type (PNG, JPG, ...).
- [ ] An empty drawer has no open/close mark; it gets one when
      something is dropped or pasted into it, and loses it again when
      it is emptied. Copy an icon into an empty drawer from Workbench,
      then double-click the drawer: the icon shows.
- [ ] Name styles: italic means only a `.info`, green only a `.iced`,
      blue changed since export, plain exported. Check that they
      change when you save and export.
- [ ] Drag the bar beside the explorer: its width changes, and the
      project remembers it.

### Mouse

- [ ] Double-click an icon: it opens in a tab, or its tab comes to the
      front.
- [ ] Double-click a drawer, or click its mark: it opens or closes.
      The mouse wheel scrolls.
- [ ] Drag an entry onto a drawer: it moves there, and the drawer
      under the pointer is outlined while you drag. Dropped below the
      last entry, it goes to the project's own drawer.
- [ ] Ctrl+click and Shift+click select several entries. Dragging one
      of them moves them all.
- [ ] A right-click selects the entry under it. A right-click on a
      multi-selection keeps the selection, and the menu acts on all of
      it.

### Keys (click in the explorer first)

- [ ] Cursor keys; Shift+up/down selects; Alt+up/down, Page Up and
      Page Down move a page; Home and End; left and right close and
      open drawers; left on an entry goes to its drawer; Space adds or
      takes out an entry.
- [ ] Return or Enter opens the selected entries; Del deletes them
      (asking first).
- [ ] Shift+F6 renames, F6 moves the selection.
- [ ] Typing a name jumps to the first matching entry. After a
      one-second pause, typing starts a new name; Esc ends it.
- [ ] Numpad `*` on a drawer opens all the drawers in it.
- [ ] Amiga+X, C and V cut, copy and paste entries while the explorer
      has the focus (Ctrl+X, C and V too). After a click in the image,
      they act on the image again.

### The right-click menu

- [ ] New icon... (name, type and size; over a drawer it goes into
      it), New drawer...
- [ ] Open, Export, Rename... (name.info and name.iced together; open
      tabs follow), Move..., Delete... (closes the entry's tabs).
- [ ] While dragging in the explorer (also out onto a preview) the
      pointer is the drag-and-drop pointer; after the drop, Esc or the
      right button it is the normal one again.
- [ ] Delete, Rename, Move (drag or Move...) and Copy + Paste a
      drawer that has an icon of the same name beside it
      (Drawer.info): only the drawer is renamed, moved, copied or
      deleted; the icon stays where it was.
- [ ] Drag entries onto a drawer, slowly and quickly: the dragged
      entry (or selection) moves, never the one beside it.
- [ ] Drag an icon or a picture from the explorer onto a preview: it
      asks, then replaces that image of the current icon (a picture
      fitted to the icon's size; of an icon, its normal or selected
      image, as picked). Undo takes it back.
- [ ] The Move... window (also F6) shows only the project's drawers,
      in a tree like the explorer's: the project's drawer at the top,
      and in it Shared first in bold and gold, with drawer pictures. The drawer the entry is in is selected. Cursor
      keys, Home, End and the mouse wheel work; double-click, OK or
      Return moves; Esc, Cancel and the close gadget move nothing.
      For several entries the title says "Move 2 entries to".
- [ ] Cut, Copy, Paste: cut entries are greyed until pasted; a copy in
      the same drawer is called `name_copy`, then `name_copy2`; a
      drawer pasted on itself gets its copy beside it. Amiga+V pastes
      into the selected drawer; over an icon, into its drawer; below the
      last entry, into the project's drawer.
- [ ] Expand all on a drawer; Collapse all below the last entry.
- [ ] Show in Workbench opens the drawer with the icon selected.
- [ ] Copy path: paste the text somewhere to check it is the full path.
- [ ] Over a picture: New icon from image... makes an icon from all
      of it. A picture's own icon shows as `logo.png.info`.
- [ ] A renamed or moved drawer stays open. A drawer left open inside
      a drawer that was then closed is open again when that one is
      reopened, also after a rename elsewhere.
- [ ] Select a picture and its own icon (`logo.png.info`) and move,
      copy or delete them together: no error, no extra `_copy`, and
      a copy keeps the files' dates.
- [ ] While any dialog is open (Rename, Move, Effects, Transform,
      Transparency, Build...), clicks, drags and double-clicks in the
      main window do nothing, also afterwards; clicking it brings the
      dialog back to the front.
- [ ] Close and reopen the project: the open drawers, the selection
      and the scroll position are as they were.
- [ ] The menu opens with the last-picked item under the pointer. Is
      that pleasant, or confusing?

Notes:

## 4. Shared layers

- [ ] New shared layer... (in the explorer's menu): asks for a name and
      a size, then opens it. It appears under Shared.
- [ ] Shared layer from .info... turns a chosen icon into a shared
      layer.
- [ ] Move an icon with only a `.info` (its tab closed) into Shared:
      it becomes a shared layer. Pasting icons into Shared does the
      same. An `.iced` with more than one layer is refused with "A
      shared layer must have only one defined layer".
- [ ] In an icon, the Layers panel's Add shared lists the shared
      layers. The one you add goes to the bottom, shown in italics with
      " - shared", and the current layer stays current.
- [ ] A shared layer can't be painted (only Select works on it), and
      Effects and Transform leave it out. A shared layer of another
      size starts centred.
- [ ] With a shared layer current, the toolbar's arrow buttons move it
      a pixel at a time, in both images. Save, close and reopen: it is
      where you put it. Another icon using it keeps its own place.
- [ ] Change and save the shared layer: every icon using it shows the
      change at once, also its image in the explorer. An icon whose
      only layer is a shared one shows that layer there, not a blank.
- [ ] Rename it in Shared: it is renamed in all icons using it, also
      the layer's name in their layer lists. With one of those .iced
      files write-protected, nothing is renamed and iconed names the
      icon.
- [ ] Move it out of Shared or delete it: iconed asks first, with the
      number of icons using it. Those icons then show its name in red
      and draw nothing in its place.
- [ ] Build fails an icon with a missing shared layer ("missing shared
      layer <name>"). Export asks first.
- [ ] Rename, move, cut or delete the Shared drawer itself: a warning
      first, then the icons show their shared layers as missing. A
      copy of it is an ordinary drawer called Shared.
- [ ] Without a project open, an icon's shared layers are missing.
- [ ] Drawers in Shared: New drawer... over Shared (or one of its
      drawers) makes one, shown with the gold drawer. New shared
      layer... and Shared layer from .info... over it put the layer
      there.
- [ ] Add shared and Batch > Shared layer... show the shared layers as
      a tree with pictures; a double-click on a drawer picks nothing.
      A layer in a drawer is called by its path (Badges/Round).
- [ ] Rename a drawer in Shared, or move it or one of its layers
      within Shared: the icons using its layers follow. Moving it out
      of Shared or deleting it asks first, with the number of icons.
- [ ] In those two windows, Add, OK or Return with a drawer selected
      does nothing but beep; the window stays open.
- [ ] Change and save a shared layer that is in a drawer of Shared: the
      icons using it show the change at once.
- [ ] Add to Project... into a drawer of Shared: an icon with one layer
      becomes a shared layer there; one with more layers is refused.
- [ ] An ordinary drawer moved or pasted into Shared is refused; a
      copy of a drawer of Shared pasted outside is an ordinary drawer.
- [ ] Very deep drawers in Shared: a shared layer whose path there
      would be 251 characters or longer is refused with a message.

Notes:

## 5. Build

- [ ] Project > Build (Amiga+B): the `build` drawer gets every icon
      with the same drawers. The window lists what was built, and Stop
      works.
- [ ] The toolbar's first three buttons: New project and Open project
      open their requesters; Build builds as the menu does, and is off
      after Close Project and on again when a project is open.
- [ ] Build again with nothing changed: nothing is written. Change one
      icon: only it is built. Change a shared layer: the icons using it
      are built again.
- [ ] Rebuild All empties `build` first: a deleted icon's built copy
      goes away.
- [ ] Unsaved changes: iconed offers to save them first.
- [ ] Build in the explorer's menu on one icon, on a drawer, and on a
      selection.
- [ ] Are the built icons right on Workbench (32-bit, effects in the
      pixels, icon data kept)?

Notes:

## 6. Batch actions (explorer menu > Batch)

Use copies. Each asks once with the number of icons, leaves out tabs
with unsaved changes, and reports at the end.

- [ ] Export: `.info` files written. When some exist already, it asks:
      Replace all or Skip existing.
- [ ] Make layered: icons with only a `.info` get a `.iced`, and the
      `.info` stays.
- [ ] Shared layer...: choose the layer in the tree (drawers of Shared
      included), then add it at the bottom, add it at the top, or
      remove it.
- [ ] Icon data...: only ticked parts change. Try Set tool type
      (NAME=value) and Remove tool type.
- [ ] Icon size...: Centre and Top left anchors.
- [ ] Effects...: top, bottom or a named layer; normal, selected or
      both images; each effect left as it is, set, or turned off.
- [ ] Transform...: a quarter turn and a flip are exact; size and
      angle soften a little. Shared layers are untouched; `.info`-only
      icons are rewritten.
- [ ] Over pictures: New icons from pictures... saves `name.iced`
      beside each picture, and asks Replace all or Skip existing.
- [ ] Tick Use each picture's size: each icon gets its own picture's
      size (a 1600 x 1200 picture gives 256 x 192).
- [ ] An open tab without changes shows the new state afterwards.

Notes:

## 7. Pictures

- [ ] Double-click a picture (or Icon > Open... on one): it opens
      read-only in an image tab. Zoom 1x-16x and scrolling work.
- [ ] Select and Copy in an image tab, then Paste into an icon or use
      it as a brush.
- [ ] A picture over 4096 x 4096 asks first.
- [ ] A palette picture opens the Transparency window: click colours
      in the palette or in the picture, OK or None. In a project the
      choice is kept. The toolbar button and the explorer's
      Transparency... open it again. A picture that names its own
      transparent colour opens without the window.
- [ ] Icon > New Icon from Picture...: size, and fit, fill or 1:1;
      with a selection, only that part is used. In a project the
      choice is kept per picture.
- [ ] Tick Use the picture's size: Width and Height grey out, and the
      icon gets the picture's (or the selection's) size. A small
      picture gives at least 16 x 16. The tick is kept for the picture.
- [ ] The Name field starts with the picture's name (logo.png: logo);
      a name that is taken is refused and the window comes back; the
      new tab has that name, and Save writes it beside the picture.
- [ ] Select exactly two pictures: the explorer's New icon from
      images... is on (off with one or three). The first picture
      becomes the normal image, the second the selected one.
- [ ] A picture is known by its contents: rename one to a wrong
      ending and it still opens.
- [ ] Icon > Open... on a file that isn't a picture but has a `.info`
      beside it opens that icon; any other file gets a warning.

Notes:

## 8. Editing an icon

- [ ] New Icon asks the type (Disk, Drawer, Tool, Project, Garbage) and
      size, and remembers the type after a restart. In a project the
      size starts at the one last chosen there (also for the
      explorer's New icon...).
- [ ] Coordinates in the view's bottom left: "x, y" while moving; start,
      end and size while drawing a line, rectangle or selection; the
      centre, pointer and size for an ellipse; the icon's size with the pointer off the icon.
- [ ] Icon Size... (Amiga+K): a common size or any width and height
      from 16 to 256. Return and Esc work while you type.
- [ ] Edit Icon Data... (Amiga+I): type, default tool, stack, tool
      types (New, Delete, editing a line), fixed position, frameless,
      drawer window; the Device and Kick types. Save, then compare with Workbench's Information
      window.
- [ ] Right-click a preview: Copy to Selected image or Copy to Normal
      image (asks first, copies all layers with their effects).
- [ ] Right-click a preview: Swap images swaps the normal and the
      selected image (all layers but shared ones, with effects); again
      swaps back.
- [ ] Right-click a tab: it becomes the current one, and the menu's
      Close, Close others, Close all (asks once about unsaved
      changes) and Show in explorer work on it.
- [ ] Open more than 16 icons (up to 32): the tabs that don't fit go
      into the list button at the tab bar's right end; a 33rd icon is
      refused.
- [ ] The coordinates box has no stray line at its top left.
- [ ] The Edit menu: Undo, Redo, Cut (explorer only), Copy, Copy Merged (Amiga+M: all shown
      layers with effects), Paste.
- [ ] The Ctrl keys still work as extras (Ctrl+Z, Y, C, V,
      Ctrl+Shift+C). Do you want to keep them?
- [ ] The Amiga-key shortcuts in the menus all work.
- [ ] Select tool: the Crop to selection button at the right asks,
      then makes the icon the selection's size, every layer in both
      images; shared layers stay where they were on the picture. Undo
      takes each layer back but not the size nor the shared layers'
      places. With nothing selected, or less than 16 x 16, it says so;
      in a shared layer's own tab the button is off.
- [ ] Select tool: New icon from selection asks a name (this icon's
      name with _part) and opens a new tab of the selection's size
      with what you see there, in both images. In a picture tab it
      opens New icon from picture for the selection.
- [ ] Select tool: Clear selection removes the outline and changes no
      pixels.
- [ ] Del with a selection makes it transparent in the current layer
      (undo takes it back); in a shared layer it says it can't; in a
      picture tab it does nothing.
- [ ] Icon size... and Batch > Icon size (top left) on an icon with a
      placed shared layer: it stays where it was on the picture.

### Brush (choose the Brush tool after a Copy)

- [ ] Turn left and right (Shift+Z, Z), flip (X, Y): the brush under
      the pointer changes.
- [ ] Angle field and `[` `]` (15° each); Size % field and `-` `+`
      (10% each, 50-150%); Reset.
- [ ] Holding a key acts once, not over and over.
- [ ] Modes: Normal, Replace (cuts holes), Colour, Erase, Behind.
- [ ] Paste with a turned or sized brush: it goes in as shown, with
      the corners around it untouched.
- [ ] A new Copy starts again at 0° and 100%.

Notes:

## 9. Layers, Effects and Transform

- [ ] The Layers panel: the fx column, Add, Add shared, Remove, Merge
      (warns when effects are involved), Rename, Effects, Transform,
      Move up and down.
- [ ] Effects are live: paint on a layer with a glow, and the stroke
      glows at once. Effects can be switched off and on with their
      settings kept. The main Undo takes back effect changes in turn
      with the painting on that layer.
- [ ] The Effects window: the Layer chooser (visible layers only), Undo
      and Redo per layer (u, o), Reset, Use, Apply (writes them into
      the pixels, asks first; two Undo steps take it back), Cancel.
- [ ] Shadow colour window; Glow Default gives the OS4 selected look.
- [ ] The Transform window: Size (its Default makes room for a 5-pixel
      glow, or 90% when it fits), Rotate, the turn buttons (l, i, h),
      flips, moves, dragging the centre marker and putting it back
      (t), Undo and Redo (u, o), Reset, Use (asks first), Cancel.
- [ ] Apply to: Whole icon turns all own layers, hidden ones too; Both
      images does both images. Undo takes back each layer separately.
- [ ] Make an icon smaller with Icon size, Transform it, then make it
      its old size again: the pixels outside the smaller size are
      still there. The same after Merge down.
- [ ] Is painting on a large icon (256 x 256) with effects fast enough
      on your machine?

Notes:

## 10. Files

- [ ] Save with layers writes an `.iced` file; reopen it: the layers,
      names, hidden state, effects and icon data are all there.
- [ ] A beta 1 `.iconproject` opens. Save with layers then writes
      `name.iced` beside it.
- [ ] Saved `.info` icons look right on Workbench, and in other
      programs that read icons.

Notes:

## 11. General impressions

- [ ] Window layout, button images, tooltips.
- [ ] The guide (GettingStarted.guide): is anything missing, wrong or
      unclear?
- [ ] Anything that felt slow, odd or surprising.

Notes:
