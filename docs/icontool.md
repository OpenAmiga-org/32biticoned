# A shell tool for icons (plan)

Status: a plan (user, 2026-12-31). Nothing is built yet. Asked for by
the user: a separate program that reuses 32biticoned's code and creates
or changes icons from the Shell and from scripts, without a GUI.
`IconTool` is a working name.

Most of what iconed can do to an icon must be possible (user). This is
only one example of a use: a picture becomes an icon of a given size,
its image is copied to the selected image, scaled down by 10%, given a
glow and made darker:

```
IconTool logo.png TO Work:Logo SIZE 64 COPY SCALE 90 GLOW 5 BRIGHTNESS -84
```

Others: a badge on every icon of a drawer, new tool types for an
installer, old icons made into 32-bit ones, a text on a drawn button.

## What was checked first

- `project.cpp` (reads and writes icons, `.iced` files and pictures),
  `effects.cpp` and `text.cpp` link into a program without iconed's
  windows. Outside themselves they need one function, `ReplaceFile`
  (workspace.cpp). A small test program linked (not run yet).
- That program is 1179 KB, against 1942 KB for iconed (both
  stripped). Most of it is FreeType, for text.
- The scenario's pixels were worked out with `effects.cpp` on a PC. The
  order of glow and brightness is easy to see in the result (below).
- The drawing code (`shapes.cpp`, `flood.cpp`, `gradient.cpp`,
  `select.cpp`, `pens.cpp`, `retouch.cpp`, `mirror.cpp`) makes no Amiga
  calls at all, so shapes, fills, gradients and selections can be in
  the tool as well.
- Not known yet: whether icon.library and the picture datatypes do all
  of this with no screen open, as in a script run before Workbench
  starts. Step 1 finds out.

## How it is used

```
IconTool <file> [TO <icon>] [settings] [operations, in order]
IconTool <file> [TO <icon>] SCRIPT <file>
IconTool HELP [operation]
```

- `<file>` is a picture (anything a datatype reads) or an icon. What it
  is decides what happens: a picture makes a new icon, an icon is
  changed.
- `TO` is the icon to write, with or without `.info`. A picture needs
  it. An icon without it is changed in place.
- Operations are done one after another, exactly in the order given.
- An operation works on the image chosen last by `ON`. It starts as
  both images, and `COPY` chooses the selected one, as that is nearly
  always the one changed next.

ReadArgs can't tell in which order keywords were given, so the tool
reads its own arguments. They still look like AmigaDOS ones: keywords
in any case, `KEY value` or `KEY=value`, quotes for spaces, `?` for a
summary.

A script file holds the same words, one operation a line, `;` for
comments. One look can then be used for a whole set of icons:

```
; os4look
COPY
SCALE 90
GLOW 5
BRIGHTNESS -84
```

### Settings

| Word | What it does |
|---|---|
| `SIZE 64` or `SIZE 64x48` | The new icon's size, 16 to 256. Without it: the picture's own size, as in New icon from picture. |
| `FIT FIT/FILL/ONE` | How the picture goes into it: all of it, filling it, or at its real size. |
| `FORCE` | Replaces an existing icon named by `TO`. |
| `QUIET`, `VERBOSE` | Only errors; or a line for every operation. |

### Operations

An icon in the tool is what it is in iconed: up to 16 layers, each with
a normal and a selected image. A new icon, or a `.info`, has one layer,
so someone who needs no layers never meets them. In an icon with
several, `LAYER` has to say which one (or `LAYER ALL`) before an
operation that changes pixels: guessing would be wrong in a script.

A text layer stays text through scaling, turning and moving, as in
iconed. What can't be done to text (drawing on it, skew) is an error
until `PIXELS` has made it an ordinary layer.

The numbers are those of iconed's windows, so a look can be tried there
and typed in here. All of these are in the first release:

| Group | Words | Reused code |
|---|---|---|
| What to work on | `ON NORMAL/SELECTED/BOTH`, `LAYER name, number or ALL`, `AREA x,y,w,h` (also `ELLIPSE`, `WAND`, `NONE`): the following operations change only this | `select.cpp`, `flood.cpp` |
| Images | `COPY` (normal to selected, then `ON SELECTED`), `SWAP`, `LOAD file` (a picture into the layer), `CLEAR` | `project.cpp`, picture scaling |
| Effects | `BRIGHTNESS`, `COLOURS hue,sat,contrast`, `TINT percent,colour`, `BEVEL`, `INNER`, `GLOSS`, `OUTLINE width,colour`, `GLOW width`, `SHADOW x,y,soft,colour`, `OPACITY`; `OS4LOOK` for the stock look | `FxApply` |
| Transform | `SCALE percent`, `ROTATE`, `FLIP X/Y`, `SKEW x,y`, `PERSPECTIVE x,y`, `MOVE x,y` | `FxTransform` |
| The whole icon | `RESIZE` (the drawing with it), `CANVAS` (the size only), `CROP`, `TRIM`, `TRIM SQUARE`, `CENTRE` | `FxScale`, `FxTrim`, `FxCentre` |
| Layers | `ADD name`, `ADD FILE picture`, `ADD SHARED name`, `REMOVE`, `RENAME`, `ORDER`, `HIDE`, `SHOW`, `MERGE`, `PIXELS`, `BLEND mode`, `LIVE effect` | `project.cpp` |
| Drawing | `COLOUR RRGGBB` or `AARRGGBB`, `RECT`, `BOX` (filled), `CIRCLE`, `DISC` (filled), `LINE`, `POLYGON`, `FILL`, `GRADIENT`; `RADIUS`, `PEN`, `SMOOTH` for how | `shapes.cpp`, `pens.cpp`, `flood.cpp`, `gradient.cpp` |
| Retouch | `BLUR`, `SHARPEN`, `LIGHTEN`, `DARKEN`, on the area or all | `retouch.cpp` |
| Text | `TEXT "words"` with `FONT`, `TEXTSIZE`, `ANGLE`, `ALIGN`, `AT x,y` | `text.cpp` |
| Transparency | `TRANSPARENT colour` for pictures without any | `SetTransparent`, `FloodMask` |
| Workbench data | `TYPE`, `TOOLTYPE NAME=value`, `NOTOOLTYPE NAME`, `DEFTOOL`, `STACK`, `POSITION`, `NOPOSITION`, `FRAMELESS` | `SetIconInfo` |
| Questions | `INFO` (size, layers, tool types and so on, one per line, to be read by scripts) | `GetIconInfo`, `ListLayers` |

Left out, as they only make sense with a mouse or a window: freehand
strokes, Smudge, symmetry, Undo, zoom and the previews. Projects, tabs
and Build stay with iconed.

### Files it reads and writes

| | Reads | Writes |
|---|---|---|
| `.info` | yes, all kinds iconed reads | yes, the shown layers together, 32-bit |
| `.iced` | yes, with its layers | yes, with its layers, when `TO` ends in `.iced` |
| Pictures | any with a datatype | `EXPORT file.png` (new code; libpng is linked already) |

An effect such as `GLOW 5` is worked into the pixels at once. `LIVE
GLOW 5` sets it on the layer as the Effects window does, so it can be
changed in iconed later. A `.info` gets the look either way.

Shared layers are found in the drawer named by `SHARED drawer`, or
else in the `.shared` drawer beside the `.iced` file or above it.

### Order

iconed's effects have a fixed order inside a layer: brightness before
glow, so the glow stays bright. Here the order typed counts, one
`FxApply` call for each operation. `GLOW 5 BRIGHTNESS -84` therefore
darkens the glow too, and `BRIGHTNESS -84 GLOW 5` gives what iconed
gives. The guide has to say so, with a picture.

Live effects keep iconed's order, as they are drawn by the same code.

`OS4LOOK` is a ready operation for the stock look: `COPY`, then
the size `FxDefaultSize` finds, brightness -84 and iconed's default
glow, in iconed's order.

### Rules for scripts

- All words and values are checked before anything is written.
- It never asks and never opens a window, also not a "please insert
  volume" requester.
- Return codes: 0 done, 5 done with a warning (a glow cut off at the
  edge), 10 not done (wrong word, file not found, icon exists), 20 no
  memory or a library is missing. Errors go to the error output, with
  the word that was wrong.
- The icon is written to a temporary file and then renamed, so a
  failure or Ctrl-C leaves the old icon whole.
- Changing an icon keeps its type, tool types, default tool, stack,
  position and drawer window. It is written as a 32-bit icon, unless
  only its Workbench data changed: then its images are not touched.

## How the code is shared

The same repository, the same source files, a second program in the
makefile (`make icontool`). A fix in the effects or in reading icons
then reaches both programs. A copy in a repository of its own would
have to be kept in step by hand.

```
effects.cpp  text.cpp  project.cpp
shapes.cpp and the other drawing code   shared, unchanged
      |          |         |
      +----------+---------+
      |                    |
 iconed (gui.cpp ...)   icontool.cpp   arguments, files, messages
                        iconops.cpp    the operations on plain pixels
```

Moved out of files with windows in them, without changing what they do:

| What | From | To |
|---|---|---|
| `MakeIconImage`, `PictureIconSize` and what they use | newfrompic.cpp | picicon.cpp |
| Setting and removing tool types (part of `ApplyData`) | batch.cpp | icondataset.cpp |
| `ReplaceFile`, `Exists` | workspace.cpp | files.cpp |
| Drawing lines and ellipses with a pen | paint.cpp, tools.cpp (to be looked at closer) | strokes.cpp |

`CProject` keeps the layers, as in iconed. `iconops.cpp` changes the
pixels of one image in memory and is plain C++ like `effects.cpp`, with
no Amiga calls. So reading the words and every pixel operation can be
tested on a PC, as the effects are now.

One table in the program lists every operation: its word, its values
and their limits, and one line of help. Checking, `HELP` and the
guide's list come from it, and a new effect in iconed is one more line.

## And the ARexx port?

docs/arexx.md chose a hidden iconed over a separate program, because
"a separate tool would need that code taken apart first". The check
above shows that little has to be taken apart. For work on icons the
two now overlap; what is left to ARexx alone is a running iconed: its
tabs, the open project and Build. So the port could become smaller.

Where they have the same operation, name and numbers should match. That
document is out for review, so it stays as it is until this is decided.

## Order of work

1. **Trial.** The user's example hard-coded in a small program, run in
   a Shell and also from a script before Workbench starts. It settles
   whether a screen is needed. If so, that is the one thing here that
   could change the plan.
2. **Move the shared parts** (the table above). iconed must behave as
   before: New icon from picture, Batch icon data and saving are
   tested again.
3. **The frame:** the table of operations, reading words and scripts,
   checking them, return codes, `HELP`, `INFO`, reading and safe
   writing of `.info`, `.iced` and pictures.
4. **Images, effects, transform and the whole icon.** The example above
   works from here on.
5. **Layers, shared layers, blend modes, live effects.**
6. **Drawing, areas, retouch, text, transparency.**
7. **Workbench data, and `EXPORT` as a picture.**
8. **Many at once:** a pattern as the file (`#?.png`) and a drawer for
   `TO`, going on after an error and saying at the end what failed.
9. **Guide and release,** when all of the above is in.

Each step ends with tests on the PC and on the test Amiga: results
compared pixel by pixel with what iconed itself saves, and every error
in the rules above provoked once.

## Questions for the user

1. Where the code lives: (a) in 32biticoned's repository, as a second
   program (suggested), or (b) in a repository of its own, with copies.
2. How operations are given: (a) as words on the command line, and the
   same words in a script file (suggested), or (b) only one of them.
3. The order: (a) as typed (suggested), or (b) always iconed's order.
4. The name. `IconTool` is only a working name, and whether another
   Amiga program has it is not checked.
5. How it is released: (a) in 32biticoned's archive (suggested), or
   (b) as an archive of its own.
6. The first release: (a) everything in the table (suggested, as most
   operations must be possible), or (b) without layers and drawing,
   which follow in a second one.
