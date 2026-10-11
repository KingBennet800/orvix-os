#!/usr/bin/env python3
"""Generate kernel/romfont.c -- the 8x16 fallback text font.

Under UEFI the firmware hands over no VGA ROM font, so the kernel needs
one of its own for the text console it draws before the desktop exists
(and for the panic report, which must not depend on anything the desktop
set up). This is that font: 256 glyphs, 16 rows of 8 bits each, in VGA
ROM order, which is the layout fb_char() already expects.

The glyphs come from a PSF console font on the build machine --
drdos8x16 by default, which is the plainest IBM-style face available and
the closest thing to what a real VGA ROM holds.

    python3 tools/mkromfont.py [path-to-font.psf[.gz]] > kernel/romfont.c
"""
import gzip
import os
import struct
import sys

DEFAULT = [
    "/usr/lib/kbd/consolefonts/drdos8x16.psfu.gz",
    "/usr/share/kbd/consolefonts/drdos8x16.psfu.gz",
    "/usr/lib/kbd/consolefonts/default8x16.psfu.gz",
    "/usr/share/kbd/consolefonts/default8x16.psfu.gz",
]


def load(path):
    opener = gzip.open if path.endswith(".gz") else open
    with opener(path, "rb") as fh:
        return fh.read()


def glyphs(data):
    """Return 256 glyphs of 16 bytes from a PSF1 or PSF2 font."""
    if data[:2] == b"\x36\x04":                       # PSF1
        mode, height = data[2], data[3]
        count = 512 if mode & 0x01 else 256
        if height != 16:
            raise SystemExit("psf1: %d rows, need 16" % height)
        body = data[4:4 + count * 16]
    elif data[:4] == b"\x72\xb5\x4a\x86":             # PSF2
        (_, _, hdr, _flags, count, charsize,
         height, width) = struct.unpack("<8I", data[:32])
        if height != 16 or width != 8:
            raise SystemExit("psf2: %dx%d, need 8x16" % (width, height))
        body = data[hdr:hdr + count * charsize]
        if charsize != 16:                            # one byte per row
            body = b"".join(body[i * charsize:i * charsize + 16]
                            for i in range(count))
    else:
        raise SystemExit("not a PSF font")

    out = [body[i * 16:i * 16 + 16] for i in range(len(body) // 16)]
    out = out[:256]
    while len(out) < 256:
        out.append(b"\0" * 16)
    return out


def main():
    if len(sys.argv) > 1:
        path = sys.argv[1]
    else:
        path = next((p for p in DEFAULT if os.path.exists(p)), None)
        if not path:
            raise SystemExit("no 8x16 console font found; pass one as an "
                             "argument")

    rows = glyphs(load(path))

    out = sys.stdout.write
    out("/* Orvix OS - the built-in 8x16 text font. Do not edit.\n"
        " *\n"
        " * Produced by tools/mkromfont.py from %s.\n"
        " * 256 glyphs in VGA ROM order, 16 rows of 8 bits each, used for\n"
        " * the text console and the panic report -- the two places that\n"
        " * must work before, or instead of, the desktop.\n"
        " */\n" % os.path.basename(path))
    out('#include "include/orvix.h"\n\n')
    out("const u8 rom8x16[4096] = {\n")
    for c, g in enumerate(rows):
        ch = chr(c) if 32 <= c < 127 else ""
        out("\t/* %3d%s */ " % (c, (" '%s'" % ch) if ch else "     "))
        out(",".join("0x%02x" % b for b in g))
        out(",\n")
    out("};\n")


main()
