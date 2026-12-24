#!/usr/bin/env python3
"""Make kernel/icons.c from the drawings in design/icons.

Each application has one SVG there, 100 by 100, and so has each kind of file. The kernel draws them itself
(kernel/svg.c), at the size they are shown at. It has no Cantarell to draw
with as shapes, so words are turned into outlines here. The number on the
Calendar changes with the date: that one is left out, and the ten digits come
along for the kernel to put in.

Needs fonttools, and the fonts that tools/mkfont.py uses.
"""
import gzip
import os
import re
import sys

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mkfont import find				# noqa: E402

HOME = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# In the order of `mark` in the table of applications in kernel/gui.c.
ORDER = """terminal files packages calculator notepad puzzle clock paint
monitor sheet calendar snake tones disks sectors about settings doom browser
tasks preview""".split()
# And what is in Files, in the order of the enum in kernel/icon.h.
ORDER += """folder folder-documents folder-pictures folder-downloads home trash
trash-full file file-text file-pdf file-web file-sheet file-music file-picture
file-package""".split()
FONTS = {"Cantarell": "Cantarell-Bold.otf",
         "JetBrains Mono": "JetBrainsMono-Bold.ttf"}
loaded = {}


def outline(family, size, text, x=0.0, y=0.0):
    """The path of `text` with its middle at x, and how wide it is."""
    if family not in loaded:
        loaded[family] = TTFont(find(FONTS[family]))
    font = loaded[family]
    k = size / font["head"].unitsPerEm
    names = [font.getBestCmap()[ord(c)] for c in text]
    wide = sum(font["hmtx"][n][0] for n in names) * k
    pen = SVGPathPen(font.getGlyphSet(), ntos=lambda v: f"{v:.2f}"
                     .rstrip("0").rstrip("."))
    at = x - wide / 2
    for n in names:
        font.getGlyphSet()[n].draw(TransformPen(pen, (k, 0, 0, -k, at, y)))
        at += font["hmtx"][n][0] * k
    return pen.getCommands(), wide


def words(m):
    a = dict(re.findall(r'([\w-]+)="([^"]*)"', m[1]))
    family = a["font-family"].split(",")[0]
    if a.get("id") == "day":
        return "\1"
    d, _ = outline(family, float(a["font-size"]), m[2], float(a["x"]),
                   float(a["y"]))
    return f'<path d="{d}" fill="{a["fill"]}"/>'


def main():
    parts = []
    for name in ORDER:
        with open(os.path.join(HOME, "design", "icons", name + ".svg")) as f:
            s = f.read()
        s = re.sub(r"<text ([^>]*)>([^<]*)</text>", words, s)
        s = re.sub(r">\s+<", "><", s).replace('" />', '"/>').strip()
        assert "<text" not in s, name
        assert ("\1" in s) == (name == "calendar"), name
        parts.append(s)
    wide = []
    for c in "0123456789":
        d, w = outline("Cantarell", 54, c)
        # From its left edge, on the line it stands on.
        d, _ = outline("Cantarell", 54, c, w / 2)
        parts.append(d)
        wide.append(round(w * 100))
    whole = b"".join(p.encode("ascii") + b"\0" for p in parts)
    gz = gzip.compress(whole, 9, mtime=0)
    out = ["/* Made by tools/mkicons.py from the drawings in design/icons. */",
           '#include "icon.h"', "",
           f"const u32 icons_len = {len(whole)};",
           f"const u32 icons_gz_len = {len(gz)};",
           "/* Hundredths of the tile's hundredths, by digit. */",
           "const u16 icon_digit[10] = { " + ", ".join(map(str, wide)) +
           " };", f"const u8 icons_gz[{len(gz)}] = {{"]
    line = "\t"
    for b in gz:
        if len(line) + len(str(b)) + 1 > 76:
            out.append(line)
            line = "\t"
        line += f"{b},"
    out += [line, "};", ""]
    with open(os.path.join(HOME, "kernel", "icons.c"), "w") as f:
        f.write("\n".join(out))
    print(f"{len(ORDER)} icons, {len(whole)} bytes, {len(gz)} packed")


if __name__ == "__main__":
    main()
