#!/usr/bin/env python3
"""Prepares the release icons for icon.library. MIT, see LICENSE.

    python3 -I tools/make_icons.py OUTDIR [PICTURES]

The pictures are PICTURES/<picture>.png + <picture>.sel.png, 64x64 RGBA
(default package/icons/pictures, the OS 4.1 style set made for
32biticoned). The selected pictures are used as they are.
Writes OUTDIR/<picture>.argb and .sel.argb (raw ARGB) and
OUTDIR/mkicons.script, an AmigaDOS script that runs mkicon (arcedit's
tools/os4/mkicon.c) in the OS4 guest; icon.library then saves the icons in
its own format. The results are kept in package/icons.
"""
import os
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WBDRAWER, WBTOOL, WBPROJECT = 2, 3, 4
SIZE = 64
MULTIVIEW = "SYS:Utilities/MultiView"

ICONS = {
    # .info name: (picture, type, default tool, tool types, stack, drawer window)
    "32biticoned": ("32biticoned", WBDRAWER, None, (), None, (120, 80, 360, 200)),
    "iconed": ("iconed", WBTOOL, None, (), 65536, None),
    "GettingStarted.guide": ("ReadMe", WBPROJECT, MULTIVIEW, (), 32768, None),
    "LICENSE": ("ReadMe", WBPROJECT, MULTIVIEW, (), 32768, None),
    "32biticoned.readme": ("ReadMe", WBPROJECT, MULTIVIEW, (), 32768, None),
    "beta2-changes.readme": ("ReadMe", WBPROJECT, MULTIVIEW, (), 32768, None),
}


def argb(img):
    return b"".join(bytes((a, r, g, b)) for (r, g, b, a) in img.get_flattened_data())


def picture(pictures, name):
    img = Image.open(os.path.join(pictures, name)).convert("RGBA")
    if img.size != (SIZE, SIZE):
        sys.exit("%s is not %dx%d" % (name, SIZE, SIZE))
    return img


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out = sys.argv[1]
    pictures = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "package", "icons", "pictures")
    os.makedirs(out, exist_ok=True)
    lines = ["; created by tools/make_icons.py; run in the drawer with the .argb files", "FailAt 21",
             "MakeDir out QUIET"]
    done = set()
    for name, (pic, typ, tool, tts, stack, drawer) in ICONS.items():
        if pic not in done:
            for suffix in ("", ".sel"):
                with open(os.path.join(out, pic + suffix + ".argb"), "wb") as f:
                    f.write(argb(picture(pictures, pic + suffix + ".png")))
            done.add(pic)
        t = {WBDRAWER: "DRAWER", WBTOOL: "TOOL", WBPROJECT: "PROJECT"}[typ]
        args = ['"out/%s"' % name, "ARGB=%s.argb" % pic, "SELECTED=%s.sel.argb" % pic, "TYPE=" + t]
        if tool:
            args.append('"TOOL=%s"' % tool)
        if stack:
            args.append("STACK=%d" % stack)
        if drawer:
            args.append("WINDOW=%d,%d,%d,%d" % drawer)
        for tt in tts:
            args.append('"TT=%s"' % tt)
        lines.append("mkicon " + " ".join(args))
    with open(os.path.join(out, "mkicons.script"), "w") as f:
        f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
