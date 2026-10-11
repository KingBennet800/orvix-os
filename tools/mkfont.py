#!/usr/bin/env python3
"""Bake TrueType faces into grayscale bitmap atlases the kernel can draw.

Orvix has no font rasteriser and no filesystem to load one from, so the
glyphs are rendered here at build time and compiled into the kernel as
8-bit coverage maps. Drawing a glyph is then just an alpha blend per pixel,
which is what makes the UI text look anti-aliased instead of 1-bit blocky.

Only printable ASCII is generated; that is all the UI uses.

Fonts embedded (both SIL Open Font License 1.1):
  Cantarell        - Dave Crossland and the Cantarell authors
  JetBrains Mono   - JetBrains s.r.o.
"""
from PIL import ImageFont
import sys

FIRST, LAST = 32, 126

FACES = [
    ("ui",      "/usr/share/fonts/abattis-cantarell-fonts/Cantarell-Regular.otf", 15),
    ("ui_bold", "/usr/share/fonts/abattis-cantarell-fonts/Cantarell-Bold.otf",    15),
    ("title",   "/usr/share/fonts/abattis-cantarell-fonts/Cantarell-Bold.otf",    21),
    ("mono",    "/home/Bennett/.local/share/fonts/JetBrainsMono/JetBrainsMono-Regular.ttf", 14),
]


def build(name, path, size):
    font = ImageFont.truetype(path, size)
    ascent, descent = font.getmetrics()
    blob = bytearray()
    meta = []

    for code in range(FIRST, LAST + 1):
        ch = chr(code)
        advance = round(font.getlength(ch))
        mask = font.getmask(ch, mode="L")
        w, h = mask.size
        try:
            x0, y0, _, _ = font.getbbox(ch)
        except Exception:
            x0, y0 = 0, 0

        off = len(blob)
        if w and h:
            blob.extend(bytes(mask))
        else:
            w = h = 0
        meta.append((off, w, h, x0, y0, advance))

    return dict(name=name, size=size, ascent=ascent, descent=descent,
                line=ascent + descent, blob=blob, meta=meta)


def emit(fonts, out):
    w = out.write
    w("/* Orvix OS - generated font atlases. Do not edit.\n"
      " *\n"
      " * Produced by tools/mkfont.py from Cantarell and JetBrains Mono,\n"
      " * both under the SIL Open Font License 1.1. Each glyph is stored as\n"
      " * 8-bit coverage; the kernel alpha-blends it, which is where the\n"
      " * anti-aliasing comes from.\n"
      " */\n"
      '#include "include/orvix.h"\n\n')

    for f in fonts:
        w(f"/* ---- {f['name']}: {f['size']}px, "
          f"{len(f['blob'])} bytes of coverage ---- */\n")
        w(f"static const u8 {f['name']}_bits[] = {{\n")
        b = f["blob"]
        for i in range(0, len(b), 16):
            w("\t" + ",".join("0x%02x" % v for v in b[i:i + 16]) + ",\n")
        w("};\n\n")

        w(f"static const struct glyph {f['name']}_glyphs[] = {{\n")
        for (off, gw, gh, left, top, adv) in f["meta"]:
            w(f"\t{{ {off}, {gw}, {gh}, {left}, {top}, {adv} }},\n")
        w("};\n\n")

    w("const struct font fonts[FONT_COUNT] = {\n")
    for f in fonts:
        w(f"\t{{ {f['name']}_bits, {f['name']}_glyphs, "
          f"{f['line']}, {f['ascent']}, {f['size']} }},\n")
    w("};\n")


def main():
    fonts = [build(n, p, s) for (n, p, s) in FACES]
    with open(sys.argv[1], "w") as out:
        emit(fonts, out)
    total = sum(len(f["blob"]) for f in fonts)
    for f in fonts:
        print(f"  {f['name']:9s} {f['size']:2d}px  line {f['line']:2d}  "
              f"{len(f['blob']):6d} bytes")
    print(f"  {'total':9s}            {total:13d} bytes")


main()
