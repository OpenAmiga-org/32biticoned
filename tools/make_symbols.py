#!/usr/bin/env python3
"""Writes src/symbols.cpp from art/explorer/*.png: the explorer's symbols
for drawers, the shared drawer and pictures, as ARGB arrays, 16x16 and
32x32 each. Run it again after the images change."""
import os
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAMES = ["drawer", "shared", "pic_generic", "pic_png", "pic_iff", "pic_jpg",
         "pic_gif", "pic_bmp", "pic_tif", "pic_webp", "pic_tga"]

out = ["/* Made by tools/make_symbols.py from art/explorer: do not edit. */", "",
       '#include "symbols.h"', ""]
for n in NAMES:
    for size in (16, 32):
        im = Image.open(os.path.join(ROOT, "art", "explorer", "%s_%d.png" % (n, size))).convert("RGBA")
        assert im.size == (size, size), (n, size, im.size)
        raw = im.tobytes()
        px = ["0x%02X%02X%02X%02X" % (raw[i + 3], raw[i], raw[i + 1], raw[i + 2]) for i in range(0, len(raw), 4)]
        out.append("static const uint32 %s_%d[%d] =\n{" % (n, size, size * size))
        for i in range(0, len(px), 8):
            out.append("    " + ", ".join(px[i:i + 8]) + ",")
        out.append("};")
        out.append("")
out.append("const uint32 *const symbols[SYM_NUM][2] =\n{")
for n in NAMES:
    out.append("    {%s_16, %s_32}," % (n, n))
out.append("};")
open(os.path.join(ROOT, "src", "symbols.cpp"), "w").write("\n".join(out) + "\n")
