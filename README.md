# 32biticoned

iconed: AmigaOS 4 editor for 32-bit (24-bit colour + 8-bit alpha) icons, in
C (1.0, 1.2) and C++ (final release, 2011) versions. By Robert Szacki.
iconed is an
[OpenAmiga.org project](http://openamiga.org/?function=gitproject&name=32biticoned).

There is no readme or release archive; this README describes what the
repository holds.

Download: [32biticoned.lha on OS4Depot](https://os4depot.net/?function=showfile&file=graphics/iconedit/32biticoned.lha) (the icon editor, version 1.5).

## Layout

| Folder | Version | Notes |
|---|---|---|
| `source/` | 1.0 (2011-01-05) | C; the first versions from 2010 |
| `source2/` | 1.2 (2011-01-09) | C; includes a built `iconed` |
| `source3/` | "final release" (2011-04-10) | C++, ReAction GUI, with a config file |

Each folder has its own `makefile` (GCC/G++ on AmigaOS 4, `-lauto`; the C++
version also `-lraauto`) that builds `iconed`.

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

## History

The project was created on OpenAmiga.org in 2008. Robert Szacki wrote iconed
in 2010-2011 in the OpenAmiga.org Subversion repository. Moved to GitHub in
November 2026, with its full commit history.

MIT: see `LICENSE`.
