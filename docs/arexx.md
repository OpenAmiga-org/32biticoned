# iconed: an ARexx interface (proposal)

Status: proposal for review (December 2026). Nothing of it is built
yet. It is written for other AmigaOS 4 developers to comment on before
work starts; see [Open questions for reviewers](#open-questions-for-reviewers).
2.0 beta 2 has no ARexx port.

## Why

iconed does a lot to icons that people do by hand, one at a time:
turning old icons into 32-bit AmigaOS 4 icons, setting tool types,
adding a badge, making the selected image glow, making icons from
pictures. Projects and batch actions already do some of this for many
icons at once, but only from the GUI.

An ARexx port lets scripts and other programs do the same:

- An installer sets the default tool and tool types of the icons it
  installs, or converts them to 32-bit icons.
- A theme maker builds a whole icon set from a drawer of PNG pictures.
- A program that makes icons (a paint program, a file manager) hands
  them to iconed for the OS4 selected look.
- A user repeats a set of steps on every icon of a drawer.

Every command maps onto something iconed already does. The port adds
no new kind of editing; it gives what is there a second way in.

## Terms

| Term | Meaning |
|---|---|
| Port | The ARexx port of one running iconed. |
| Tab | One open icon or picture. Scripts name tabs by their id. |
| Tab id | A number iconed gives a tab when it opens. It stays the same while the tab is open, even when other tabs close. It is never used again in the same run. |
| Current tab | The tab in front. Commands work on it when no `TAB` is given. |
| Layer number | A layer's place in the stack, counted from the top as the Layers panel lists them: 1 is the top layer. |
| Entry | A file or drawer of the open project, named by its path from the project's drawer, such as `Tools/Calculator`. |
| Hidden mode | iconed running with its port but no window (see [Starting iconed for scripts](#starting-iconed-for-scripts)). |

## The port

### Port name

The first iconed to start opens the port `32BITICONED`. Every further
iconed opens `32BITICONED.1`, `32BITICONED.2` and so on, the first
free one. So a script that talks to "the" iconed just uses:

```rexx
ADDRESS '32BITICONED'
```

The `PORTNAME` argument (below) gives the port another name. iconed
does not start when that name is taken. A script that starts its own
iconed should give it a name of its own, so it never talks to the
user's iconed by mistake.

`VERSION` and the window title tell the port's name, so a user can
see which iconed a script talks to.

### Starting iconed for scripts

Today iconed starts with the start window (the list of projects), or
on a file in quick mode. A script can't click in the start window, so
iconed gets new Shell arguments. The template:

```
FILES/M,PORTNAME/K,HIDE/S,SCRIPT/K,PROJECT/K
```

| Argument | What it does |
|---|---|
| `FILES` | As today: the files open in tabs, in quick mode, with no start window. |
| `PORTNAME` | The name of the ARexx port, in place of `32BITICONED`. |
| `HIDE` | Hidden mode: no start window and no main window. The port is open; commands work as with the window. `SHOW` opens the window later. |
| `SCRIPT` | An ARexx script, with its arguments, that iconed runs once it is ready, with iconed's port as its host. With `HIDE`, iconed quits when the script ends (unless the script used `SHOW`). |
| `PROJECT` | Opens this project at once (a `.icedp` file, or a drawer with one), with no start window. |

The same names work as tool types in iconed's icon, for a start from
Workbench (for example `HIDE` and `PORTNAME=MYICONS`).

So iconed can be used as a batch tool from the Shell:

```
iconed HIDE SCRIPT=Scripts/convert.rexx
```

A script can also start iconed itself and wait for its port:

```rexx
IF ~SHOW('P', 'MYICONS') THEN DO
  ADDRESS COMMAND 'Run >NIL: iconed HIDE PORTNAME=MYICONS'
  ADDRESS COMMAND 'WaitForPort MYICONS'
END
ADDRESS 'MYICONS'
```

**Why a hidden mode, and not a program of its own without a GUI?**
iconed's drawing, layers, effects, shared layers and Build all work
through the same classes the window uses. A separate tool would need
that code taken apart first, and it would have to be kept in step with
the editor. A hidden iconed is the same program, so a script gets
exactly what the user would get, effects and all. The cost is that
iconed still opens its libraries and classes; that is small.

In hidden mode iconed opens no window at all: no requesters, no
progress windows, no start window. Something that would need one ends
with an error instead (see [No questions](#no-questions)).

### When iconed is busy

While one of iconed's smaller windows is open (Effects, Transform,
Icon data, a requester, Build...), the main window waits for it. The
port then answers every command at once with the error `BUSY` (RC 5),
so that a script does not hang until the user closes the window. The
script can try again later. Commands that only read (`VERSION`,
`HELP`, the `GET...` queries) still work.

`LOCKGUI` gives the main window a busy pointer and makes it ignore
the user, so a long script is not mixed with the user's own clicks.
`UNLOCKGUI` ends it. iconed unlocks itself when the script that
locked it ends.

### What the user sees

With the window shown, a command works as if the user had done it:
the tabs, the view, the explorer and the previews follow. A command
that has Undo in the GUI is one Undo step. A command that has no Undo
in the GUI (layer moves, icon size, icon data) has none here either.

## Results and errors

### RC and RESULT

Scripts should use `OPTIONS RESULTS`. Every command sets `RC`:

| RC | Meaning |
|---|---|
| 0 | Done. `RESULT` holds the answer, if the command has one. |
| 5 | Warning: done, but not all of it, or iconed was busy. For example a batch action that left icons out. |
| 10 | Error: nothing was done. |
| 20 | Failure: iconed could not answer at all (out of memory). |

When `RC` is not 0, ARexx does not set `RESULT`. iconed then puts the
error number in `RC2` where the ARexx version allows it. `LASTERROR`
always gives the number and text of the last error of this script's
host.

### Error numbers

| Number | Name | Meaning |
|---|---|---|
| 1 | `BUSY` | One of iconed's windows is open; try again later. |
| 2 | `UNKNOWN` | No such command. |
| 3 | `ARGS` | The arguments do not fit the command's template. |
| 4 | `RANGE` | A value is outside what iconed allows (such as a size of 300). |
| 5 | `NOTAB` | No tab is open, or no tab has that id. |
| 6 | `NOFILE` | The file or drawer is not there. |
| 7 | `NOTICON` | The file is not an icon, an `.iced` file or a picture iconed can read. |
| 8 | `READ` | The file could not be read (damaged, in use). |
| 9 | `WRITE` | The file could not be written (disk full, write-protected). |
| 10 | `EXISTS` | The file is there already; use `FORCE` to replace it. |
| 11 | `CHANGED` | The icon has changes that are not saved; use `FORCE` to lose them. |
| 12 | `NOLAYER` | No such layer. |
| 13 | `LIMIT` | A limit is reached: 32 tabs, 16 layers, 256 tool types. |
| 14 | `SHARED` | Not possible on a shared layer, or in a shared layer's own tab. |
| 15 | `MISSING` | A shared layer the icon uses is missing. |
| 16 | `PICTURE` | The tab is a picture, which can't be changed. |
| 17 | `NOPROJECT` | The command needs an open project. |
| 18 | `NOTINPROJECT` | The entry is not in the project, or a path leaves it. |
| 19 | `HIDDEN` | The command needs the window (only a few do). |
| 20 | `NOMEMORY` | Out of memory. |
| 21 | `STOPPED` | The user stopped it (Stop in a progress window). |

Each is also given as text, for example
`10 EXISTS Work:Icons/Disk.info is there already`.

### Values

- Numbers are plain decimal. Softness is a decimal number such as
  `1.5`.
- Switches in commands take `ON` or `OFF` (also `YES`/`NO`, `1`/`0`).
  Queries give `1` or `0`, so `IF info.VISIBLE THEN` works.
- Colours are `RRGGBB` in hex, with or without `#` in front:
  `FAD200`.
- Images are `NORMAL`, `SELECTED` or `BOTH`.
- An icon type is `DISK`, `DRAWER`, `TOOL`, `PROJECT`, `GARBAGE`,
  `DEVICE` or `KICK`.
- Names with spaces are put in quotes inside the command string, as
  ReadArgs wants: `'OPEN "Work:My Icons/Disk.info"'`.

### Stem variables

Queries give one value in `RESULT`. With `STEM=name`, they fill the
stem variable `name.` in the script instead, and `RESULT` is empty.
Lists use the REXX custom: `name.0` is the count, `name.1` to `name.n`
are the items, and an item's parts are `name.1.NAME`, `name.1.VISIBLE`
and so on. The dot at the end of the stem name may be left out.

### Paths

A relative path in a command is taken from iconed's current drawer,
not the script's (iconed can't know the script's). `CD` sets it.
iconed starts with the drawer it was started from. Scripts should
give full paths or use `CD` first.

Paths of project entries (`PATH` in the project commands) are taken
from the project's drawer. The shared drawer is `.shared`, as on disk,
and shared layers are named by their path in it (`Badges/Round`), as
the Layers panel shows them.

### No questions

Commands never ask. Where the GUI asks first (replace a file, lose
changes, remove a layer, open a very large picture), the command
either does it because the script asked for exactly that (`REMOVELAYER`
removes the layer), or it ends with an error unless `FORCE` is given.
The project setting "Don't ask again" for Export does not matter to
scripts: `EXPORT` replaces a `.info` only with `FORCE`.

## Commands

Templates are ReadArgs templates. `TAB/N/K` on a command means it
works on that tab; without it, on the current tab. Commands that open
a tab make it the current tab and give its id in `RESULT`.

### Standard commands

```
QUIT FORCE/S
```
Quits iconed. With tabs that have changes that are not saved it
fails with `CHANGED`, unless `FORCE` is given. As in the GUI, an open
project keeps its session (the open tabs) and the settings are saved.

```
HELP COMMAND
```
Without a command: the names of all commands, one space between them.
With one: its template, for example `HELP SAVEAS` gives
`NAME/A,TAB/N/K,FORCE/S`.

```
VERSION FULL/S,AREXX/S
```
iconed's version, such as `2.1`; with `FULL` the whole version
string, such as `iconed 2.1 (1.3.2027)`; with `AREXX` the version of this interface,
`1`, which grows when commands are added.

```
SHOW
HIDE
ACTIVATE
```
`SHOW` opens the main window (hidden mode ends), `HIDE` closes it and
keeps iconed running, `ACTIVATE` brings it to the front and makes it
active.

```
LOCKGUI
UNLOCKGUI
```
See [When iconed is busy](#when-iconed-is-busy).

```
LASTERROR
```
The number, name and text of the last error, `0` when there was none.

```
CD DRAWER
```
Sets iconed's current drawer for relative paths; gives the old one.
Without `DRAWER` it only gives the current one.

### Tabs and files

```
NEWICON TYPE/K,WIDTH/N/K,HEIGHT/N/K,NAME/K
```
A new icon in a new tab, as New Icon. `TYPE` gives its default image
and icon data (without it: the type last used). `WIDTH` and `HEIGHT`
are 16 to 256 (without them: the size New Icon would start with).
`NAME` is the file it is saved as, without `.info` or `.iced`; without
it, `SAVE` fails until `SAVEAS` gave a name. In a project, `NAME` is
taken from the project's drawer. Gives the tab id.

```
OPEN FILE/A,FORCE/S
```
Opens an icon (`name.info`, or a file, drawer or disk with an icon),
an `.iced` file (also `.iconproject`) or a picture in a new tab, as
Open... does. Any icon iconed loads works: old, palette-mapped,
GlowIcons, OS4. A picture opens as a picture tab, which can't be
changed. A picture larger than 4096 x 4096 needs `FORCE`. A palette
picture does not open the Transparency window: it uses the choice the
project kept, or opens opaque (see `TRANSPARENCY`). When the file is
open in a tab already, that tab comes to the front and its id is
given. Gives the tab id.

```
SAVE TAB/N/K
SAVEAS NAME/A,TAB/N/K,FORCE/S
SAVELAYERS TAB/N/K
SAVELAYERSAS NAME/A,TAB/N/K,FORCE/S
```
As the four Save items. `SAVE` writes `name.info` in quick mode and
`name.iced` in a project. `SAVEAS` and `SAVELAYERSAS` fail with
`EXISTS` over an existing file unless `FORCE` is given. In quick mode,
saving an icon with layers as `.info` merges the visible layers and
leaves the tab marked as changed, as in the GUI. `SAVELAYERS` in a
project is the same as `SAVE`.

```
EXPORT TAB/N/K,NAME/K,FORCE/S
```
In a project: writes `name.info` of the tab from its visible layers,
as Export Icon. Outside a project, or with `NAME`, it writes to that
file. An existing `.info` is replaced only with `FORCE`. An icon with
a missing shared layer fails with `MISSING` unless `FORCE` is given
(it is then written without the layer).

```
CLOSE TAB/N/K,FORCE/S
CLOSEALL FORCE/S
```
Closes the tab, or all tabs. A tab with changes that are not saved
fails with `CHANGED` unless `FORCE` is given. `CLOSEALL` closes
nothing when one tab fails.

```
TAB TAB/N/A
```
Makes that tab the current one (brings it to the front).

```
CONVERT FROM/A,TO/K,FORCE/S
```
Turns an icon of any kind into a 32-bit AmigaOS 4 icon in one step:
`OPEN`, `SAVEAS`, `CLOSE`, without changing the current tab. Without
`TO` the icon is written over itself, which needs `FORCE`. The icon
data (type, tool types, default tool, position) stays as it was.

```
SAVEALL
```
Saves every tab that has changes that are not saved and a name, as
`SAVE` would. Tabs without a name are left out (RC 5).

### Icon size and crop

```
ICONSIZE WIDTH/N/A,HEIGHT/N/A,ANCHOR/K,TAB/N/K
```
Sets the icon's size, 16 to 256, as Icon Size.... `ANCHOR` is
`TOPLEFT` (the default, as the Icon size window: the pixels stay
where they are) or `CENTRE` (as Batch > Icon size: the pixels stay
around the middle). Shared layers keep their own size and place.

```
CROP X/N/A,Y/N/A,WIDTH/N/A,HEIGHT/N/A,TAB/N/K
```
Crop to selection, with the rectangle given: every own layer, hidden
ones too, is cut to it in both images. The rectangle must be 16 x 16
at least and lie in the icon. Fails with `SHARED` in a shared layer's
own tab.

### Icon data

```
SETICONDATA TYPE/K,DEFAULTTOOL/K,STACK/N/K,FRAMELESS/K,X/N/K,Y/N/K,
            NOPOSITION/S,WINLEFT/N/K,WINTOP/N/K,WINWIDTH/N/K,
            WINHEIGHT/N/K,VIEWBY/K,SHOWALL/K,TAB/N/K
```
Sets the icon data, as Edit Icon Data.... Only what is given changes.
`X` and `Y` give the icon a fixed position; `NOPOSITION` takes it
away (Workbench places the icon). `WIN...`, `VIEWBY` (`ICONS`, `NAME`,
`DATE`, `SIZE`, `TYPE` or `DEFAULT`) and `SHOWALL` (`ON`: all files,
`OFF`: only icons, `DEFAULT`) are the drawer window, for disks,
drawers and the trashcan. A part the type does not use fails with
`ARGS`, as the GUI disables it.

```
SETTOOLTYPE NAME/A,VALUE/K,TAB/N/K
REMOVETOOLTYPE NAME/A,TAB/N/K
SETTOOLTYPES LINES/M,TAB/N/K
```
`SETTOOLTYPE` changes the tool type `NAME` where the icon has it
(with or without a value), or adds it at the end: `NAME=VALUE`, or
just `NAME` without `VALUE`. `REMOVETOOLTYPE` removes it. As in
Batch > Icon data, `NAME` matches `NAME` and `NAME=...`, and also
`(NAME)` and `(NAME=...)`, the tool types switched off. `SETTOOLTYPES`
replaces all of them with `LINES`, one tool type each; without
`LINES` the icon has none. Up to 256 lines of up to 1023 characters.

```
GETICONDATA TAB/N/K,STEM/K
GETTOOLTYPE NAME/A,TAB/N/K
```
`GETICONDATA` fills the stem: `TYPE`, `DEFAULTTOOL`, `STACK`,
`FRAMELESS`, `X`, `Y` (both empty without a fixed position),
`WINLEFT`, `WINTOP`, `WINWIDTH`, `WINHEIGHT`, `VIEWBY`, `SHOWALL`, and
the tool types as `TOOLTYPES.0` (the count) to `TOOLTYPES.n`. Without
`STEM`, `RESULT` is the type. `GETTOOLTYPE` gives the value of the
tool type `NAME` (empty for one without a value); RC 5 when the icon
does not have it.

Changes of icon data are saved with the icon and kept in the `.iced`
file, as in the GUI.

### The two images

```
COPYIMAGE TO/A,TAB/N/K
SWAPIMAGES TAB/N/K
```
`COPYIMAGE TO SELECTED` copies the normal image to the selected one
(`TO NORMAL` the other way), every layer with its effects for that
image, as Copy to Selected image. `SWAPIMAGES` swaps them, as Swap
images.

```
LOADIMAGE FILE/A,IMAGE/K,LAYER/K,FIT/K,FROM/K,TAB/N/K
```
Puts a picture or another icon's image into this icon, as dropping it
on a preview. `IMAGE` is `NORMAL` (the default) or `SELECTED`;
`LAYER` the layer it goes into (the current layer by default). A
picture is made to the icon's size and fits as `FIT` says: `FIT`
(scaled to fit, all of it, the default), `FILL` (scaled to fill,
cropped) or `ONE` (1:1, cut out at its real size). Of an icon, `FROM`
picks its `NORMAL` (the default) or `SELECTED` image. One Undo step.

### Layers

`LAYER/K` in these commands takes a layer number (1 is the top), `TOP`,
`BOTTOM`, `CURRENT` (the default) or a layer's name in quotes:
`LAYER "Badge"`. A name that is also a number or a keyword is given as
`NAME:Badge`. When two layers have the same name, the upper one is
meant.

```
ADDLAYER NAME/K,TAB/N/K
```
A new, empty layer above the current one, as Add. Without `NAME` it is
named Layer 1, Layer 2... Becomes the current layer. Gives its number.

```
ADDSHARED NAME/A,TOP/S,TAB/N/K
```
Adds the shared layer `NAME` (its path in Shared, such as
`Badges/Round`), at the bottom as Add shared, or with `TOP` at the top
(a badge, as Batch > Shared layer does). The current layer stays.
Needs a project, and a tab of the project. Gives its number.

```
REMOVELAYER LAYER/K,TAB/N/K
MERGELAYER LAYER/K,TAB/N/K
RENAMELAYER LAYER/K,NAME/A,TAB/N/K
```
As Remove, Merge (onto the layer below; both must be shown) and
Rename. Removing a shared layer takes it out of the icon only. The
last layer can't be removed.

```
MOVELAYER LAYER/K,UP/S,DOWN/S,TO/N/K,TAB/N/K
```
Moves a layer one place up or down, or to place `TO`.

```
SHOWLAYER LAYER/K,ON/S,OFF/S,TAB/N/K
CURRENTLAYER LAYER/K,TAB/N/K
```
`SHOWLAYER` shows (`ON`, the default) or hides (`OFF`) a layer, as its
checkbox. `CURRENTLAYER` makes a layer the current one; without
`LAYER` it gives the current layer's number.

```
MOVEIMAGE DX/N/K,DY/N/K,X/N/K,Y/N/K,IMAGE/K,LAYER/K,TAB/N/K
```
The arrow buttons, more than one pixel at a time. On an own layer it
moves the pixels of the image (`IMAGE`, by default the one being
edited) by `DX`, `DY`; what leaves the icon is lost. On a shared layer
it moves the layer's place on the icon, in both images; there `X` and
`Y` set the place outright, in pixels from centred (0, 0), to the
right and down, for example to put a badge in a corner.

### Live effects

```
SETEFFECTS LAYER/K,IMAGE/K,BRIGHTNESS/K,GLOW/K,SHADOWX/N/K,
           SHADOWY/N/K,SOFTNESS/K,SHADOW/K,SHADOWCOLOR/K,
           DEFAULTGLOW/S,RESET/S,TAB/N/K
```
Sets a layer's effects, as the Effects window and Use. `IMAGE` is
`NORMAL`, `SELECTED` or `BOTH` (by default the image being edited).
Only what is given changes. As in the window, giving a value switches
that effect on.

| Key | Values |
|---|---|
| `BRIGHTNESS` | -255 to 255, or `OFF` |
| `GLOW` | 0 to 20 pixels, or `OFF` |
| `SHADOWX`, `SHADOWY` | -16 to 16 pixels |
| `SOFTNESS` | 0.0 to 4.0 |
| `SHADOW` | `OFF` switches the shadow off, `ON` back on |
| `SHADOWCOLOR` | `RRGGBB`; without it a new shadow takes the current colour |
| `DEFAULTGLOW` | The Glow Default button: the AmigaOS 4 selected look (brightness -84, glow 5) |
| `RESET` | Removes all effects first, as Reset |

A switched off effect keeps its values, as in the window. Shared
layers fail with `SHARED`: the own effects an icon can have on them are not
offered here.

```
GETEFFECTS LAYER/K,IMAGE/K,TAB/N/K,STEM/K
```
Fills the stem: `BRIGHTNESS`, `GLOW`, `SHADOWX`, `SHADOWY`,
`SOFTNESS`, `SHADOWCOLOR`, and `BRIGHTNESSON`, `GLOWON`, `SHADOWON`.
Without `STEM`, `RESULT` is `1` when the layer has an effect on.

```
APPLYEFFECTS LAYER/K,IMAGE/K,TAB/N/K
```
The Apply button: writes the layer's effects into its pixels on that
image and switches them off.

### Transform

```
TRANSFORM SIZE/N/K,ANGLE/N/K,FLIPH/S,FLIPV/S,DX/N/K,DY/N/K,
          CX/K,CY/K,DEFAULTSIZE/S,WHOLE/S,LAYER/K,IMAGE/K,TAB/N/K
```
As the Transform window and Use. `SIZE` is 50 to 150 percent, `ANGLE`
-179 to 180 degrees, clockwise. `FLIPH` mirrors left to right, `FLIPV`
top to bottom. `DX`, `DY` move the picture after the rest. `CX`, `CY`
are the centre (the marker), in pixels from the top left corner, with
`.5` allowed for a pixel's corner; by default the middle of the icon.
`DEFAULTSIZE` is the Size Default button (room for a 5 pixel glow).
The order is as in the window: flips, then turn and size in one go,
then the move.

Without `WHOLE` it works on one layer (`LAYER`, the current one by
default). With `WHOLE` all the icon's own layers turn together,
hidden ones too, as Apply to Whole icon; shared layers stay. `IMAGE`
is `NORMAL`, `SELECTED` or `BOTH` (by default the image being edited).
One Undo step for each layer and image.

### New icons from pictures

```
NEWFROMPICTURE FILE/A,SELECTEDFILE/K,WIDTH/N/K,HEIGHT/N/K,
               PICTURESIZE/S,FIT/K,X/N/K,Y/N/K,W/N/K,H/N/K,NAME/K,
               FORCE/S
```
A new icon in a new tab from a picture, as New Icon from Picture....
`WIDTH` and `HEIGHT` are the icon's size, or `PICTURESIZE` takes the
picture's (or the part's) size, made smaller for one over 256 x 256.
`FIT` is `FIT`, `FILL` or `ONE`, as for `LOADIMAGE`. `X`, `Y`, `W`,
`H` take only that part of the picture, as a selection would. Both
images come from the picture; with `SELECTEDFILE` the selected image
comes from that second picture, as New icon from images.... `NAME` is
the icon's name, beside the picture; by default the picture's name
without its ending (`logo.png` gives `logo`). A name that is taken
fails with `EXISTS` unless `FORCE` is given. The icon is saved the
first time `SAVE` is used. Gives the tab id.

```
TRANSPARENCY FILE/A,COLOURS/M,NONE/S
```
For a palette picture: which palette colours are transparent (their
numbers, 0 to 255), or `NONE`. In a project the choice is kept, as
the Transparency window keeps it. Without `COLOURS` and `NONE` it
gives the transparent colours that are chosen now.

### Selection, copy and paste (a later phase)

```
SELECT X/N,Y/N,W/N,H/N,NONE/S,TAB/N/K
COPY MERGED/S,TAB/N/K
PASTE TAB/N/K
CLEARAREA TAB/N/K
NEWFROMSELECTION NAME/K,TAB/N/K
```
As the Select tool, Copy, Copy Merged, Paste, the Del key and New icon
from selection. These are less needed by scripts, so they come late
(see [Order of work](#order-of-work)).

## Project commands

```
NEWPROJECT DRAWER/A,NAME/K
OPENPROJECT FILE/A,FORCE/S
CLOSEPROJECT FORCE/S
```
As New Project..., Open Project... and Close Project. `NEWPROJECT`
makes the drawer when it is not there, and in it `name.icedp`, `build`
and `.shared`; without `NAME` the drawer's name is used. Opening or
closing a project closes the open tabs: a tab with changes that are
not saved makes it fail with `CHANGED` unless `FORCE` is given. The
project opens the tabs of its last session; in hidden mode too, so a
script that wants none can use `CLOSEALL` after it.

```
ADDTOPROJECT DRAWER/A,TAB/N/K
```
As Add to Project...: copies the tab's icon into that drawer of the
project; the tab is then the copy.

### Build

```
BUILD PATHS/M,STEM/K
REBUILD STEM/K
```
`BUILD` as Build, or as Build in the explorer's menu for the entries
in `PATHS` (icons or drawers). `REBUILD` as Rebuild All. Build reads
the saved files: tabs with changes that are not saved are built as
they are on disk, and RC is 5 (use `SAVEALL` first). There is no
progress window in hidden mode; with the window, the Build window
shows and Stop ends it (`STOPPED`). `RESULT` is two numbers, built and
failed: `12 1`. With `STEM`, also `stem.BUILT.0` to `.n` and
`stem.FAILED.0` to `.n`, each failed one as `path` and `stem.FAILED.n.WHY`
(such as `missing shared layer Badges/Round`). RC is 5 when one failed.

### Batch actions

The batch actions of the explorer's Batch submenu. All take `PATHS/M`:
icons or drawers of the project (a drawer means all icons in it and
its drawers); without `PATHS`, the whole project. The shared drawer is
left out. They change the files on disk and can't be undone; there is
no question first. An icon open in a tab with changes that are not
saved is left out, as in the GUI.

Each gives `RESULT` as three numbers, changed, left out and failed:
`40 2 0`. With `STEM/K`, the lists `stem.CHANGED`, `stem.LEFTOUT` and
`stem.FAILED`, as for Build. RC is 5 when anything was left out or
failed.

```
BATCHEXPORT PATHS/M,REPLACE/S,STEM/K
```
Export: writes each icon's `.info`. Icons that have one already are
skipped unless `REPLACE` is given.

```
BATCHLAYERED PATHS/M,STEM/K
```
Make layered: each icon with only a `.info` gets its `.iced` file.

```
BATCHSHARED NAME/A,BOTTOM/S,TOP/S,REMOVE/S,PATHS/M,STEM/K
```
Shared layer...: adds the shared layer `NAME` at the bottom (the
default) or the top, or removes it. Icons that have it already, or do
not use it, are left as they are (they count as left out, with the
reason).

```
BATCHICONDATA PATHS/M,TYPE/K,DEFAULTTOOL/K,STACK/N/K,FRAMELESS/K,
              NOPOSITION/S,SETTOOLTYPE/K,REMOVETOOLTYPE/K,STEM/K
```
Icon data...: only what is given is set. `SETTOOLTYPE` is
`NAME=value` (or `NAME`); `REMOVETOOLTYPE` is `NAME`. Each takes one
tool type, since ReadArgs allows only one `/M` in a template and
`PATHS` has it; a script calls `BATCHICONDATA` once per tool type
(see the open questions).

```
BATCHSIZE WIDTH/N/A,HEIGHT/N/A,ANCHOR/K,PATHS/M,STEM/K
```
Icon size...: `ANCHOR` is `CENTRE` (the default here, as in the batch
window) or `TOPLEFT`.

```
BATCHEFFECTS LAYER/K,IMAGE/K,BRIGHTNESS/K,GLOW/K,SHADOWX/N/K,
             SHADOWY/N/K,SOFTNESS/K,SHADOW/K,SHADOWCOLOR/K,
             DEFAULTGLOW/S,PATHS/M,STEM/K
```
Effects...: on the `TOP` layer (the default), the `BOTTOM` layer or
the layer of that name, as `SETEFFECTS`. Icons without that layer are
left out.

```
BATCHTRANSFORM SIZE/N/K,ANGLE/N/K,FLIPH/S,FLIPV/S,DX/N/K,DY/N/K,
               IMAGE/K,PATHS/M,STEM/K
```
Transform...: all of each icon's own layers, about its middle.

```
BATCHNEWFROMPICTURES WIDTH/N/K,HEIGHT/N/K,PICTURESIZE/S,FIT/K,
                     REPLACE/S,PATHS/M,STEM/K
```
New icons from pictures...: for each picture in `PATHS` (pictures or
drawers), an icon saved at once beside it as `name.iced`, not opened.
Names that have an icon already are skipped unless `REPLACE` is
given.

### Project entries (a later phase)

```
NEWDRAWER PATH/A
NEWSHAREDLAYER NAME/A,WIDTH/N/A,HEIGHT/N/A
SHAREDFROMINFO FILE/A,NAME/K
RENAMEENTRY PATH/A,NAME/A
MOVEENTRY PATHS/M/A,TO/K
COPYENTRY PATHS/M/A,TO/K
DELETEENTRY PATHS/M/A,FORCE/S
```
As the explorer's menu. They keep what the explorer keeps: a renamed
icon takes its `.info` and `.iced` with it, open tabs follow, and a
renamed or moved shared layer is renamed in every icon that uses it.
`DELETEENTRY` of a shared layer that icons use, and a move out of
Shared, need `FORCE`. `TO` is a drawer of the project; without it, the
project's own drawer. A script could do some of this with DOS
commands, but then the icons that use a shared layer would not
follow; that is why these are here.

## Queries

```
GETTABS STEM/K
```
Without `STEM`: the ids of the open tabs, in tab order, with a space
between them. With `STEM`: `stem.0` is the count, and for each tab
`stem.n.ID`, `stem.n.NAME` (as on the tab), `stem.n.FILE` (its file,
empty when never saved), `stem.n.KIND` (`ICON`, `PICTURE` or
`SHARED`), `stem.n.CHANGED`, `stem.n.INPROJECT`, `stem.n.CURRENT`.

```
GETTAB TAB/N/K,STEM/K
```
Without `STEM`: the tab's id (the current tab's id, without `TAB`).
With `STEM`: the parts above, and `WIDTH`, `HEIGHT`, `LAYERS` (the
count), `CURRENTLAYER` and `IMAGE` (the image being edited).

```
GETLAYERS TAB/N/K,STEM/K
```
Without `STEM`: the count. With `STEM`, for each layer from the top:
`stem.n.NAME`, `stem.n.VISIBLE`, `stem.n.SHARED`, `stem.n.MISSING`
(a shared layer whose file is gone), `stem.n.EFFECTS` (an effect on
either image), `stem.n.X` and `stem.n.Y` (a shared layer's place,
0 0 when centred), `stem.n.CURRENT`.

```
GETPROJECT STEM/K
```
Without `STEM`: the project file's full path, empty when none is open.
With `STEM`: `FILE`, `NAME`, `DRAWER`, `BUILDDRAWER`.

```
GETENTRIES PATH/K,ALL/S,STEM/A
```
The entries of a drawer of the project (the project's own drawer
without `PATH`); with `ALL`, those of its drawers too. For each:
`stem.n.PATH` (an icon without `.info` or `.iced`, as the explorer
names it; a picture with its ending), `stem.n.KIND` (`ICON`, `PICTURE`, `DRAWER`, `SHARED`
for a shared layer) and, for icons, `stem.n.STATE`: `INFO` (only
`name.info`), `ICED` (only `name.iced`, not exported), `CHANGED`
(changed since its export) or `EXPORTED`, the four states the explorer
shows.

```
GETSHARED STEM/A
```
The shared layers of the project: `stem.n.NAME` (its path in Shared),
`stem.n.WIDTH`, `stem.n.HEIGHT`, `stem.n.USERS` (how many icons use
it).

```
GETINFO FILE/A,STEM/K
```
Reads a file without opening a tab: `KIND` (`ICON`, `ICED`,
`PICTURE`, `PROJECT` or `NONE`), `WIDTH`, `HEIGHT`, `FORMAT` (for an
icon: `OS4`, `PALETTE`, `PLANAR`; for a picture: the datatype's name),
`LAYERS` (for an `.iced` file). Without `STEM`, `RESULT` is the kind.
So a script can tell which icons are still old ones.

## Examples

These scripts use only the commands above. They are meant to show
how the interface reads, and to be tested as soon as the commands
they need are built.

### Convert a drawer of old icons into 32-bit icons

No project, no window: the icons are written over themselves.

```rexx
/* convert.rexx DRAWER - every old icon in DRAWER becomes an OS4 icon */
OPTIONS RESULTS
PARSE ARG drawer
IF drawer = '' THEN drawer = 'RAM:Icons'
IF RIGHT(drawer, 1) ~= ':' & RIGHT(drawer, 1) ~= '/' THEN drawer = drawer'/'
CALL ADDLIB('rexxsupport.library', 0, -30, 0)

ADDRESS '32BITICONED'
files = SHOWDIR(drawer, 'FILE', '0A'x)
done = 0
DO WHILE files ~= ''
  PARSE VAR files name '0A'x files
  IF RIGHT(name, 5) ~= '.info' THEN ITERATE
  'GETINFO "'drawer || name'" STEM=info'
  IF info.KIND ~= 'ICON' | info.FORMAT = 'OS4' THEN ITERATE
  'CONVERT "'drawer || name'" FORCE'
  IF RC = 0 THEN done = done + 1
  ELSE DO
    'LASTERROR'
    SAY name': 'RESULT
  END
END
SAY done 'icons converted.'
```

Run it in a hidden iconed:

```
iconed HIDE SCRIPT="convert.rexx Work:OldIcons"
```

### Add a badge to every icon of a project

The badge is a shared layer, `Badges/New`, in the project's Shared
drawer. It goes on top of every icon of the drawer `Tools`, in the
bottom right corner, and the project is built.

```rexx
/* badge.rexx */
OPTIONS RESULTS
ADDRESS '32BITICONED'

'OPENPROJECT "Work:MyTheme/MyTheme.icedp"'
IF RC ~= 0 THEN EXIT 10
'CLOSEALL'

/* Icons with only a .info can't have shared layers yet. */
'BATCHLAYERED Tools'
'BATCHSHARED "Badges/New" TOP Tools'
SAY 'Badge added to' WORD(RESULT, 1) 'icons.'

/* The badge starts centred: move it to the corner in each icon. */
'GETPROJECT STEM=p'
'GETSHARED STEM=sh'
DO s = 1 TO sh.0
  IF sh.s.NAME = 'Badges/New' THEN LEAVE
END
'GETENTRIES PATH=Tools ALL STEM=e'
DO i = 1 TO e.0
  IF e.i.KIND ~= 'ICON' THEN ITERATE
  'OPEN "'p.DRAWER'/'e.i.PATH'.iced"'
  'GETTAB STEM=t'
  x = (t.WIDTH - sh.s.WIDTH) % 2
  y = (t.HEIGHT - sh.s.HEIGHT) % 2
  'MOVEIMAGE LAYER=TOP X='x 'Y='y
  'SAVE'
  'CLOSE'
END

'BUILD STEM=b'
SAY b.BUILT.0 'built,' b.FAILED.0 'failed.'
```

### Make icons from a drawer of PNG pictures

In a project this is one batch action:

```rexx
OPTIONS RESULTS
ADDRESS '32BITICONED'
'OPENPROJECT "Work:MyTheme"'
'BATCHNEWFROMPICTURES Pictures WIDTH=64 HEIGHT=64 FIT=FIT'
SAY RESULT
```

Without a project, one by one, with the OS4 glow on the selected
image:

```rexx
/* pngs.rexx DRAWER */
OPTIONS RESULTS
PARSE ARG drawer
CALL ADDLIB('rexxsupport.library', 0, -30, 0)
ADDRESS '32BITICONED'
'CD "'drawer'"'
files = SHOWDIR(drawer, 'FILE', '0A'x)
DO WHILE files ~= ''
  PARSE VAR files name '0A'x files
  IF UPPER(RIGHT(name, 4)) ~= '.PNG' THEN ITERATE
  'NEWFROMPICTURE "'name'" WIDTH=64 HEIGHT=64 FIT=FIT'
  IF RC ~= 0 THEN ITERATE
  'TRANSFORM WHOLE IMAGE=BOTH DEFAULTSIZE'
  'SETEFFECTS IMAGE=SELECTED DEFAULTGLOW'
  'SETICONDATA TYPE=PROJECT DEFAULTTOOL="SYS:Utilities/MultiView"'
  'SAVE'
  'CLOSE'
END
```

### From another program

A file manager that wants the OS4 selected look for an icon it made
sends a few commands and does not care whether the user's iconed has
a window:

```rexx
/* glow.rexx FILE */
OPTIONS RESULTS
PARSE ARG file
IF ~SHOW('P', '32BITICONED') THEN DO
  ADDRESS COMMAND 'Run >NIL: iconed HIDE'
  ADDRESS COMMAND 'WaitForPort 32BITICONED'
END
ADDRESS '32BITICONED'
'OPEN "'file'"'
IF RC ~= 0 THEN EXIT RC
tab = RESULT
'COPYIMAGE TO=SELECTED TAB='tab
'SETEFFECTS IMAGE=SELECTED DEFAULTGLOW TAB='tab
'SAVE TAB='tab
'CLOSE TAB='tab
```

A program in C does the same with a RexxMsg to the port, as with any
ARexx host; it does not need an ARexx script.

### List the layers of the current icon

```rexx
OPTIONS RESULTS
ADDRESS '32BITICONED'
'GETLAYERS STEM=l'
IF RC ~= 0 THEN EXIT
DO i = 1 TO l.0
  line = RIGHT(i, 2) l.i.NAME
  IF l.i.SHARED THEN line = line '(shared)'
  IF ~l.i.VISIBLE THEN line = line '(hidden)'
  IF l.i.EFFECTS THEN line = line 'fx'
  SAY line
END
```

## How it could be built (notes)

These are notes for whoever builds it, not part of the interface.

- The port is made with ReAction's `arexx.class`, as other OS4
  programs do: its command table takes a name and a ReadArgs template
  for each command, and it gives the signal for the main loop's
  `Wait()`. The first port name is tried with `AREXX_NoSlot`, then
  without, which gives the `.1`, `.2` names.
- Each command calls the function the menu item or button already
  calls, with the questions taken out. Most of these functions ask
  the user in the middle (EasyRequest); they would get a flag "no
  questions" and give an error code instead.
- The smaller windows (Effects, Transform, Build, explorer windows)
  each have their own `Wait()` loop. Each loop also waits on the port
  and answers `BUSY`, or queries only.
- Hidden mode: `CGUI::Setup` already makes the main window before it
  is shown (since the start window came); hidden mode does not open
  it. Tab state, layers and undo do not need the window. The explorer
  gadget does; in hidden mode the project is kept without it, and
  `SHOW` builds it.
- `SCRIPT` sends the script to `REXX` with iconed's port as host, and
  iconed waits for the reply to know when it ended.

## Open questions for reviewers

1. **Port name.** `32BITICONED` for the first iconed and `.1`, `.2`
   for further ones, or the plain `arexx.class` way, `32BITICONED.1`
   for the first one too? The first is easier for scripts; the
   second is what some OS4 programs do. Or a shorter `ICONED`?
2. **Hidden mode.** Is a hidden iconed enough, or is a separate
   command-line tool (`iconedc FROM TO`) wanted for Shell scripts
   without ARexx?
3. **Busy.** Should a command that comes while a smaller window is
   open wait in a queue until it closes, rather than failing with
   `BUSY` at once?
4. **Errors.** Is `RC2` plus `LASTERROR` the right way to give the
   error, or would you rather have a variable set in the script (for
   example `ICONED.ERROR`)?
5. **Stems.** `stem.0` as the count, with items from 1 (the REXX
   custom), or `stem.COUNT` with items from 0, as some Amiga programs
   do?
6. **Layer numbers.** From the top (as the panel lists them) or from
   the bottom (as the names Layer 0, Layer 1 grow)?
7. **Relative paths in a project.** Should relative paths be taken
   from the project's drawer while a project is open, and from
   iconed's current drawer otherwise? The examples give full paths so
   that they work either way.
8. **One command or many.** Separate commands (`SAVE`, `SAVEAS`,
   `SAVELAYERS`...) mirror the menus. Would fewer commands with more
   keywords (`SAVE AS=... LAYERS`) be easier to remember?
9. **Tool types in batch.** ReadArgs allows one `/M` per template, so
   `BATCHICONDATA` takes one `SETTOOLTYPE`. Fine to call it once per
   tool type, or should `SETTOOLTYPE` be the `/M` and `PATHS` a
   keyword?
10. **Painting.** Should scripts be able to paint (lines, rectangles,
    fill, text once step 14 has it), or is putting pictures in with
    `LOADIMAGE` and shared layers enough?
11. **Pictures out.** iconed writes icons only. Is a command to save
    an icon's image as a PNG (through datatypes) wanted?
12. **One iconed.** When iconed is started on a file while another
    one runs, should it pass the file to the running one through the
    port and quit?
13. **A Scripts menu.** Should iconed have an ARexx menu with the
    scripts of a drawer (`PROGDIR:Rexx`), so users run scripts from
    the window, with the current tab as their target?
14. **Undo.** Should a whole script be one Undo step, rather than one
    step per command?

## Order of work

Each phase is usable on its own and is tested with the examples above
before the next starts.

1. **The port and single icons.** The port and its name, hidden mode
   (`HIDE`, `PORTNAME`, `SCRIPT`, `PROJECT`), `RC`/`RESULT`, the error
   numbers, the standard commands, `NEWICON`, `OPEN`, the Save
   commands, `EXPORT`, `CLOSE`, `CONVERT`, `ICONSIZE`, the icon data
   commands, `GETTABS`, `GETTAB`, `GETINFO`. This alone covers
   converting icons and setting tool types, which installers want
   most.
2. **Images and layers.** `COPYIMAGE`, `SWAPIMAGES`, `LOADIMAGE`, the
   layer commands, `ADDSHARED`, `MOVEIMAGE`, `CROP`,
   `NEWFROMPICTURE`, `TRANSPARENCY`, `GETLAYERS`.
3. **Effects and Transform.** `SETEFFECTS`, `GETEFFECTS`,
   `APPLYEFFECTS`, `TRANSFORM`.
4. **Projects.** `NEWPROJECT`, `OPENPROJECT`, `CLOSEPROJECT`,
   `ADDTOPROJECT`, `BUILD`, `REBUILD`, the batch actions,
   `GETPROJECT`, `GETENTRIES`, `GETSHARED`.
5. **Later, as asked for.** Selection and copy, project entries, and
   what the open questions decide (painting, a Scripts menu, pictures
   out).

The readme and `GettingStarted.guide` get an ARexx chapter in phase 1,
which grows with each phase.
