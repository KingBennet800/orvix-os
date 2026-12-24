#!/usr/bin/env python3
"""Make kernel/glyphs.c: letters for documents that did not bring their own.

A PDF may name Helvetica, Times or Courier and leave it at that. The
Liberation faces have the same widths, so the lines come out as they were
meant to. Each is cut down to the letters of Western Europe, stripped of its
hints, and packed. The lists of what letters are called come along, because
fonts inside PDFs go by name.

Needs fonttools and the Liberation fonts (fonts-liberation on Debian).
Liberation is under the SIL Open Font License 1.1, and so are these pieces of
it. The Orvix Preview faces are not Liberation any more and do not use the
name.
"""
import gzip
import io
import os
import sys

from fontTools import agl, subset
from fontTools.cffLib import cffStandardStrings
from fontTools.encodings import MacRoman, StandardEncoding
from fontTools.ttLib import TTFont

DIR = os.environ.get("ORVIX_FONT_DIR",
                     "/usr/share/fonts/truetype/liberation")
FACES = [("sans", "LiberationSans-Regular"),
         ("sans_bold", "LiberationSans-Bold"),
         ("serif", "LiberationSerif-Regular"),
         ("serif_bold", "LiberationSerif-Bold"),
         ("mono", "LiberationMono-Regular")]
MORE = "ŒœŠšŽžŸıŁłƒˆˇ˘˙˚˛˜˝–—‘’‚“”„†‡•…‰‹›⁄€™−√≤≥≠≈∞◊ﬁﬂ→←↑↓"
SYMBOL = (" !∀#∃%&∋()∗+,−./0123456789:;<=>?"
          "≅ΑΒΧ∆ΕΦΓΗΙϑΚΛΜΝΟΠΘΡΣΤΥςΩΞΨΖ[∴]⊥_"
          "‾αβχδεφγηιϕκλµνοπθρστυϖωξψζ{|}∼~"
          "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~"
          "€ϒ′≤⁄∞ƒ♣♦♥♠↔←↑→↓°±″≥×∝∂•÷≠≡≈…~~↵"
          "ℵℑℜ℘⊗⊕∅∩∪⊃⊇⊄⊂⊆∈∉∠∇®©™∏√⋅¬∧∨⇔⇐⇑⇒⇓"
          "◊〈®©™∑~~~~~~~~~~~〉∫~~~~~~~~~~~~")
assert len(SYMBOL) == 223, len(SYMBOL)
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(
    __file__))), "kernel", "glyphs.c")


GREEK = "ΑΒΓΔΕΖΗΘΙΚΛΜΝΞΟΠΡΣΤΥΦΧΨΩαβγδεζηθικλμνξοπρςστυφχψω" \
    "∂∆∏∑∫≡∩■□●○▲▼♠♣♥♦"


def face(name):
    font = TTFont(os.path.join(DIR, name + ".ttf"))
    opt = subset.Options()
    opt.hinting = False
    opt.layout_features = []
    opt.notdef_outline = True
    opt.glyph_names = False
    opt.legacy_cmap = False
    opt.drop_tables += ["name", "OS/2", "post", "kern", "GPOS", "GSUB",
                        "GDEF", "gasp", "FFTM", "meta", "DSIG", "cvt ",
                        "fpgm", "prep"]
    s = subset.Subsetter(opt)
    s.populate(unicodes=list(range(32, 127)) + list(range(160, 256)) +
               [ord(c) for c in MORE +
                (GREEK if name == "LiberationSerif-Regular" else "")])
    s.subset(font)
    for t in ("name", "OS/2", "post", "gasp"):
        if t in font:
            del font[t]
    font.flavor = None
    b = io.BytesIO()
    font.recalcTimestamp = False
    font.save(b)
    return b.getvalue()


def bytes_c(name, data):
    rows = []
    for i in range(0, len(data), 20):
        rows.append("\t" + ",".join(map(str, data[i:i + 20])) + ",")
    return "static const u8 %s[%d] = {\n%s\n};\n" % (name, len(data),
                                                      "\n".join(rows))


def words_c(name, vals, kind):
    rows = []
    for i in range(0, len(vals), 12):
        rows.append("\t" + ",".join(map(str, vals[i:i + 12])) + ",")
    return "const %s %s[%d] = {\n%s\n};\n" % (kind, name, len(vals),
                                               "\n".join(rows))


def main():
    out = ["/* Made by tools/mkglyphs.py. The faces are cut from Liberation "
           "2,\n * (c) Google and Red Hat, SIL Open Font License 1.1. */\n"
           '#include "vec.h"\n']
    sizes = []
    for tag, name in FACES:
        d = face(name)
        z = gzip.compress(d, 9, mtime=0)
        sizes.append((tag, len(d), len(z)))
        out.append(bytes_c("gz_" + tag, z))
    out.append("const u8 *const face_gz[FACES] = { %s };\n" % ", ".join(
        "gz_" + t for t, _, _ in sizes))
    out.append("const u32 face_gz_n[FACES] = { %s };\n" % ", ".join(
        str(z) for _, _, z in sizes))
    out.append("const u32 face_n[FACES] = { %s };\n" % ", ".join(
        str(n) for _, n, _ in sizes))

    # The standard strings in their order, then others that turn up.
    names = list(cffStandardStrings)
    assert len(names) == 391 and names[1] == "space"
    extra = {agl.UV2AGL[u] for u in list(range(0x100, 0x180)) +
             list(range(0x391, 0x3ca)) + [ord(c) for c in MORE]
             if u in agl.UV2AGL}
    extra |= {"nbspace", "sfthyphen", "Delta", "Omega", "mu1", "middot",
              "overscore", "Euro", "afii00208"}
    names += sorted(extra - set(names))
    uni = []
    for n in names:
        u = agl.toUnicode(n)
        u = ord(u) if len(u) == 1 else 0
        uni.append(u if u < 0x10000 else 0)
    out.append("const char glyph_names[] =\n" + "\n".join(
        '\t"%s\\0"' % n for n in names) + ";\n")
    out.append("const u16 glyph_name_count = %d;\n" % len(names))
    out.append(words_c("glyph_name_uni", uni, "u16"))
    sid = {n: i for i, n in enumerate(cffStandardStrings)}
    std = [sid.get(n, 0) for n in StandardEncoding.StandardEncoding]
    out.append(words_c("enc_standard", std, "u8"))
    mac = [ord(bytes([i]).decode("mac_roman")) for i in range(128, 256)]
    mac = [0 if 0xe000 <= u < 0xf900 else u for u in mac]
    out.append(words_c("enc_mac", mac, "u16"))
    win = [ord(bytes([i]).decode("cp1252", "replace")) for i in
           range(128, 160)]
    # The Symbol font, from 32 on: what each place means.
    out.append(words_c("enc_symbol", [ord(c) if c != "~" or i == 94 else 0
                                      for i, c in enumerate(SYMBOL)], "u16"))
    out.append(words_c("enc_win", [0x2022 if u == 0xfffd else u
                                   for u in win], "u16"))
    with open(OUT, "w") as f:
        f.write("\n".join(out))
    print(*sizes, sum(z for _, _, z in sizes), file=sys.stderr)
    assert MacRoman


if __name__ == "__main__":
    main()
