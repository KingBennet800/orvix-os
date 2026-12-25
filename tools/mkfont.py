#!/usr/bin/env python3
"""Bake TrueType faces into grayscale bitmap atlases the kernel can draw.

Orvix has no font rasteriser and no filesystem to load one from, so the
glyphs are rendered here at build time and compiled into the kernel as
8-bit coverage maps. Drawing a glyph is then just an alpha blend per pixel,
which is what makes the UI text look anti-aliased instead of 1-bit blocky.

Only printable ASCII is generated; that is all the UI uses. The display
face has less than that: see ONLY.

Fonts embedded (both SIL Open Font License 1.1):
  Cantarell        - Dave Crossland and the Cantarell authors
  JetBrains Mono   - JetBrains s.r.o.
"""
import os
import sys
import zlib

from PIL import ImageFont

FIRST, LAST = 32, 126

# Every face is baked once per display scale. Layout always uses the 1x
# metrics; the larger atlases only decide how sharp the ink is, so text
# never moves when the scale changes. The order must match the scale
# index in kernel/fb.c: 100%, 150%, 200%.
SCALES = [("", 1.0), ("_150", 1.5), ("_200", 2.0)]

# Where distributions put the fonts. ORVIX_FONT_DIR is searched first,
# for a copy kept somewhere else.
FONT_DIRS = [
    os.environ.get("ORVIX_FONT_DIR", ""),
    "/usr/share/fonts/abattis-cantarell-fonts",         # Fedora
    "/usr/share/fonts/jetbrains-mono-fonts",
    "/usr/share/fonts/opentype/cantarell",              # Debian, Ubuntu
    "/usr/share/fonts/truetype/jetbrains-mono",
    "/usr/share/fonts/cantarell",                       # Arch
    "/usr/share/fonts/TTF",
    os.path.expanduser("~/.local/share/fonts"),
    os.path.expanduser("~/.local/share/fonts/JetBrainsMono"),
]

FACES = [
    ("ui",      "Cantarell-Regular.otf",     15),
    ("ui_bold", "Cantarell-Bold.otf",        15),
    ("title",   "Cantarell-Bold.otf",        21),
    ("mono",    "JetBrainsMono-Regular.ttf", 14),
    ("display", "Cantarell-Light.otf",       44),
    ("clock",   "Cantarell-Bold.otf",        31),
]

# The big faces are for clocks and the calculator, and for the time beside the
# dock. At this size the whole alphabet would be a tenth of the kernel, so they
# only have what they need.
ONLY = {"display": "0123456789:.- ", "clock": "0123456789: "}


def find(name):
    for d in FONT_DIRS:
        if d and os.path.exists(os.path.join(d, name)):
            return os.path.join(d, name)
    raise SystemExit(f"mkfont: cannot find {name}\n"
                     "  Fedora: sudo dnf install abattis-cantarell-fonts "
                     "jetbrains-mono-fonts\n"
                     "  Debian: sudo apt install fonts-cantarell "
                     "fonts-jetbrains-mono\n"
                     "  or set ORVIX_FONT_DIR to a directory holding it")


def build(name, path, size, only=None):
    font = ImageFont.truetype(path, size)
    ascent, descent = font.getmetrics()
    blob = bytearray()
    meta = []

    for code in range(FIRST, LAST + 1):
        ch = chr(code)
        if only and ch not in only:
            meta.append((0, 0, 0, 0, 0, 0))
            continue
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

    def table(name, b):
        w(f"static const u8 {name}[] = {{\n")
        for i in range(0, len(b), 16):
            w("\t" + ",".join("0x%02x" % v for v in b[i:i + 16]) + ",\n")
        w("};\n\n")

    # Only one scale is in use at a time, and the big ones are most of all
    # this, so those are packed: fb_set_scale() unpacks the one it needs.
    for f in fonts:
        w(f"/* ---- {f['name']}: {f['size']}px, "
          f"{len(f['blob'])} bytes of coverage ---- */\n")
        if f in fonts[:len(FACES)]:
            table(f["name"] + "_bits", f["blob"])

        w(f"static const struct glyph {f['name']}_glyphs[] = {{\n")
        for (off, gw, gh, left, top, adv) in f["meta"]:
            w(f"\t{{ {off}, {gw}, {gh}, {left}, {top}, {adv} }},\n")
        w("};\n\n")

    packs = []
    for i in range(len(FACES), len(fonts), len(FACES)):
        some = fonts[i:i + len(FACES)]
        name = "packed" + SCALES[i // len(FACES)][0]
        whole = b"".join(bytes(f["blob"]) for f in some)
        table(name, zlib.compress(whole, 9))
        packs.append(f"\t{{ {name}, sizeof({name}), {len(whole)} }},\n")
    w("/* The faces of a scale one after another, in order. */\n"
      "const struct font_pack font_packs[FONT_SCALES] = {\n"
      "\t{ 0, 0, 0 },\n" + "".join(packs) + "};\n\n")

    w("struct font fonts[FONT_SCALES][FONT_COUNT] = {\n")
    for i in range(0, len(fonts), len(FACES)):
        w("\t{\n")
        for f in fonts[i:i + len(FACES)]:
            bits = "0" if i else f["name"] + "_bits"
            w(f"\t\t{{ {bits}, {f['name']}_glyphs, {f['line']}, "
              f"{f['ascent']}, {round(f['size'])}, {len(f['blob'])} }},\n")
        w("\t},\n")
    w("};\n")


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: tools/mkfont.py kernel/fonts.c")
    fonts = [build(n + suffix, find(p), size * k, ONLY.get(n))
             for (suffix, k) in SCALES for (n, p, size) in FACES]
    with open(sys.argv[1], "w") as out:
        emit(fonts, out)
    total = sum(len(f["blob"]) for f in fonts)
    for f in fonts:
        print(f"  {f['name']:12s} {f['size']:4.1f}px  line {f['line']:2d}  "
              f"{len(f['blob']):6d} bytes")
    print(f"  {'total':12s}              {total:13d} bytes")


if __name__ == "__main__":
    main()
