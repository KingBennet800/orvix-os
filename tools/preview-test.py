#!/usr/bin/env python3
"""What Preview shows: PDFs and SVGs, drawn outside the machine.

Compiles the PDF and SVG code for this computer with the address and
undefined behaviour sanitizers, draws small documents made here, and looks
at the pixels. Where poppler's pdftoppm is installed, the same pages are
compared with what it makes of them. Then come damaged ones, ones that never
end, and drawing a page a bit at a time as the desktop does.

Needs gcc-multilib and python3-pil.
"""
import base64
import hashlib
import io
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from concurrent.futures import ThreadPoolExecutor

from PIL import Image, ImageChops, ImageStat

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GREEN, RED, OFF = "\033[32m", "\033[31m", "\033[0m"
SOURCES = """vec glyph glyphs picture picmore webp unpack inflate crypto svg
             pdf pdfcrypt pdffunc pdffont pdfpic pdfdraw co""".split()

HARNESS = r"""
#include "pdf.h"
#include "picture.h"
#include "co.h"
int read(int, void *, unsigned);
int write(int, const void *, unsigned);
int dprintf(int, const char *, ...);
void *malloc(unsigned);
void free(void *);
int atoi(const char *);
unsigned alarm(unsigned);
void abort(void);

/* Exactly as big as asked for, full of rubbish, and all of it counted. */
static u32 live;
void *kmalloc(size_t n)
{
	u32 *p = malloc(n + 8);
	p[0] = n;
	live += n;
	memset(p + 2, 0xa5, n);
	return p + 2;
}
void *kcalloc(size_t n, size_t s)
{
	void *p = kmalloc(n * s);
	memset(p, 0, n * s);
	return p;
}
void kfree(void *p)
{
	u32 *q = p;
	if (!p) return;
	live -= q[-2];
	free(q - 2);
}
void *big_alloc(u32 n) { return n > 200u << 20 ? NULL : kmalloc(n); }
void big_free(void *p, u32 n)
{
	if (p && ((u32 *)p)[-2] != n) { dprintf(2, "wrong size\n"); abort(); }
	kfree(p);
}
u32 mem_free_kb(void) { return 100000; }
static u32 now;
u32 timer_ms(void) { return now++ / 4; }
int cpu_has_tsc(void) { return 0; }
int cpu_has_rdrand(void) { return 0; }
void panic(const char *f, ...) { dprintf(2, "panic: %s\n", f); abort(); }

static u32 seed;
static u32 rnd(void) { seed = seed * 1103515245 + 12345; return seed >> 8; }

/* 0 drawn, 10 + why it would not open, 20 not known at all. */
static int once(const u8 *d, u32 n, int page, int pc, u32 **px, int *w, int *h,
		int *pages, int *miss)
{
	struct vcanvas cv;
	struct pdf *p;
	int why, ok;

	*pages = 1; *miss = 0; *px = NULL;
	if (!is_pdf(d, n)) {
		if (!is_svg(d, n) || !svg_size(d, n, w, h)) return 20;
	} else {
		p = pdf_open(d, n, &why);
		if (!p) return 10 + why;
		*pages = pdf_pages(p);
		pdf_page_size(p, page, w, h);
	}
	*w = *w * pc / 100; *h = *h * pc / 100;
	if (*w < 1) *w = 1;
	if (*h < 1) *h = 1;
	if (*w > 1000) *w = 1000;
	if (*h > 1000) *h = 1000;
	*px = kmalloc(*w * *h * 4);
	if (is_svg(d, n) && !is_pdf(d, n)) {
		ok = svg_draw(d, n, *px, *w, *h);
	} else {
		char t[64];
		memset(&cv, 0, sizeof(cv));
		cv.px = *px; cv.w = *w; cv.h = *h;
		ok = pdf_draw(p, page, &cv, miss);
		pdf_title(p, t, sizeof(t));
		pdf_close(p);
	}
	return ok ? 0 : 30;
}

struct in { const u8 *d; u32 n; int pc; u32 *px; int w, h, rc; };
static void job(void *a)
{
	struct in *i = a;
	int pages, miss;

	i->rc = once(i->d, i->n, 0, i->pc, &i->px, &i->w, &i->h, &pages, &miss);
}

static void clean(void)
{
	vf_faces_free();
	if (live) { dprintf(2, "%u bytes never freed\n", live); abort(); }
}

int main(int c, char **v)
{
	static u8 b[4 << 20];
	u32 n = 0, *px, i;
	int k, w, h, pages, miss, rc;
	u8 *d;

	while ((k = read(0, b + n, sizeof(b) - n)) > 0) n += k;
	d = malloc(n ? n : 1);
	memcpy(d, b, n);
	alarm(60);
	if (v[1][0] == 'f') {			/* f seed times */
		seed = atoi(v[2]);
		for (k = atoi(v[3]); k > 0; k--) {
			int m = 1 + rnd() % 10;
			u32 len = rnd() % 5 ? n : rnd() % (n + 1);
			u8 *e = malloc(len ? len : 1);

			memcpy(e, d, len);
			while (m-- && len) {
				u32 at = rnd() % len, z = rnd() % 30, y;
				u32 from = rnd() % n;

				if (rnd() & 1) e[at] ^= 1 << rnd() % 8;
				else for (y = 0; y < z && at + y < len &&
					  from + y < n; y++)
					e[at + y] = d[from + y];
			}
			once(e, len, 0, 60, &px, &w, &h, &pages, &miss);
			kfree(px);
			free(e);
			clean();
		}
		free(d);
		write(1, "ok\n", 3);
		return 0;
	}
	if (v[1][0] == 'c') {			/* c percent stop */
		struct in in = { d, n, atoi(v[2]) };
		struct co *co = co_new(job, &in);
		int stop = atoi(v[3]), turns = 0;

		while (!co_run(co, 1) && ++turns != stop)
			;
		co_end(co);
		dprintf(1, "%d %d %d\n", in.rc, turns, in.w);
		if (!stop) write(1, in.px, in.w * in.h * 4);
		kfree(in.px);
		free(d);
		clean();
		return 0;
	}
	rc = once(d, n, atoi(v[2]), atoi(v[3]), &px, &w, &h, &pages, &miss);
	free(d);
	dprintf(1, "%d %d %d %d %d\n", rc, w, h, pages, miss);
	if (!rc)
		for (i = 0; i < (u32)w * h * 4; i += k)
			k = write(1, (u8 *)px + i, w * h * 4 - i);
	kfree(px);
	clean();
	return 0;
}
"""

fails = 0


def check(ok, what, why=""):
    global fails
    if ok:
        print(f"  {GREEN}PASS{OFF}  {what}")
    else:
        fails += 1
        print(f"  {RED}FAIL{OFF}  {what}   {why}")


class Drawn:
    """A page, or why there is none."""
    def __init__(self, out, err, code):
        head, _, body = out.partition(b"\n")
        self.err = err.decode("latin-1")[-600:]
        if code or not head:
            self.rc = -1
            return
        self.rc, self.w, self.h, self.pages, self.miss = map(int, head.split())
        if not self.rc:
            im = Image.frombytes("RGBA", (self.w, self.h), body, "raw", "BGRA")
            self.alpha = im.getchannel("A")
            on = Image.new("RGB", im.size, "white")
            # What comes out has its alpha multiplied in already.
            r, g, b, a = im.split()
            inv = ImageChops.invert(a)
            self.im = Image.merge("RGB", [ImageChops.add(c, inv)
                                          for c in (r, g, b)])
            del on

    def at(self, x, y):
        return self.im.getpixel((x, y))


class Built:
    def __init__(self, tmp):
        self.tmp = tmp
        self.exe = tmp + "/h"
        k = ROOT + "/kernel/"
        with open(tmp + "/h.c", "w") as f:
            f.write(HARNESS)
        flags = ["-m32", "-std=gnu11", "-g", "-fno-builtin", "-w",
                 "-fno-strict-aliasing", "-fno-pie", "-no-pie", "-I", k]
        safe = ["-O1", "-fsanitize=address,undefined",
                "-fno-sanitize-recover=undefined"]
        jobs = []
        for tag, more in (("s", safe), ("p", ["-Os"])):
            for n in SOURCES + [None]:
                src = f"{k}{n}.c" if n else tmp + "/h.c"
                jobs.append(["gcc", *flags, *more, "-c", src, "-o",
                             f"{tmp}/{tag}-{n}.o"])

        def go(cmd):
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode:
                raise SystemExit(r.stderr[-3000:])

        with ThreadPoolExecutor(os.cpu_count()) as pool:
            list(pool.map(go, jobs))
        for tag, exe, more in (("s", self.exe, safe), ("p", tmp + "/p", [])):
            go(["gcc", "-m32", "-no-pie", *more,
                *(f"{tmp}/{tag}-{n}.o" for n in SOURCES + [None]), "-o", exe])

    def raw(self, data, *args, exe=None):
        r = subprocess.run([exe or self.exe, *map(str, args)], input=data,
                           capture_output=True)
        return r.returncode, r.stdout, r.stderr

    def draw(self, data, page=0, scale=100):
        if isinstance(data, str):
            data = data.encode()
        rc, o, e = self.raw(data, "d", page, scale)
        return Drawn(o, e, rc)


# --------------------------------------------------------------------- PDFs
def stream(extra, data):
    if isinstance(data, str):
        data = data.encode("latin-1")
    return (b"<<" + extra.encode() + b"/Length %d>>\nstream\n" % len(data) +
            data + b"\nendstream")


def pdf(objs, trailer="", xref=True, start=True):
    """Objects 1, 2, ... of which 1 is the catalogue."""
    o, at = b"%PDF-1.5\n%\xe2\xe3\xcf\xd3\n", []
    for i, x in enumerate(objs):
        at.append(len(o))
        o += b"%d 0 obj\n" % (i + 1)
        o += (x if isinstance(x, bytes) else x.encode("latin-1"))
        o += b"\nendobj\n"
    here = len(o)
    if xref:
        o += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1)
        o += b"".join(b"%010d 00000 n \n" % a for a in at)
        o += b"trailer\n<</Size %d/Root 1 0 R%s>>\n" % (len(objs) + 1,
                                                       trailer.encode())
    if start:
        o += b"startxref\n%d\n%%%%EOF\n" % here
    return o


def one(content, resources="", page="", more=(), extra="", box="0 0 200 200"):
    """A document of one page. What is in `more` starts at 5."""
    return pdf(["<</Type/Catalog/Pages 2 0 R>>",
                "<</Type/Pages/Kids[3 0 R]/Count 1>>",
                f"<</Type/Page/Parent 2 0 R/MediaBox[{box}]/Contents 4 0 R"
                f"/Resources<<{resources}>>{page}>>",
                stream(extra, content), *more])


def near(a, b, by=12):
    return all(abs(x - y) <= by for x, y in zip(a, b))


def squares(d, want):
    """[((x, y), colour)...] measured from the top left."""
    if d.rc:
        return False, f"not drawn: {d.rc} {d.err}"
    for (x, y), c in want:
        if not near(d.at(x, y), c):
            return False, f"at {x},{y}: {d.at(x, y)}, not {c}"
    return True, ""


R, G, B, K, W = ((255, 0, 0), (0, 255, 0), (0, 0, 255), (0, 0, 0),
                 (255, 255, 255))
CORNERS = "1 0 0 rg 0 100 100 100 re f 0 1 0 rg 100 100 100 100 re f " \
          "0 0 1 rg 0 0 100 100 re f 0 g 100 0 100 100 re f"
QUARTERS = [((50, 50), R), ((150, 50), G), ((50, 150), B), ((150, 150), K)]


def rc4(key, data):
    s, j, out = list(range(256)), 0, bytearray()
    for i in range(256):
        j = (j + s[i] + key[i % len(key)]) & 255
        s[i], s[j] = s[j], s[i]
    i = j = 0
    for c in data:
        i = (i + 1) & 255
        j = (j + s[i]) & 255
        s[i], s[j] = s[j], s[i]
        out.append(c ^ s[(s[i] + s[j]) & 255])
    return bytes(out)


PAD = bytes.fromhex("28bf4e5e4e758a4164004e56fffa01082e2e00b6d0683e80"
                    "2f0ca9fe6453697a")


def locked(password=b""):
    """The plainest encryption there is, for one password."""
    ident, o, p = b"0123456789abcdef", PAD, -4
    key = hashlib.md5((password + PAD)[:32] + o + struct.pack("<i", p) +
                      ident).digest()[:5]
    k4 = hashlib.md5(key + struct.pack("<I", 4)[:3] + b"\0\0").digest()[:10]
    content = rc4(k4, CORNERS.encode())
    return pdf(["<</Type/Catalog/Pages 2 0 R>>",
                "<</Type/Pages/Kids[3 0 R]/Count 1>>",
                "<</Type/Page/Parent 2 0 R/MediaBox[0 0 200 200]"
                "/Contents 4 0 R>>", stream("", content),
                b"<</Filter/Standard/V 1/R 2/P -4/O<" + o.hex().encode() +
                b">/U<" + rc4(key, PAD).hex().encode() + b">>>"],
               f"/Encrypt 5 0 R/ID[<{ident.hex()}><{ident.hex()}>]")


def packed():
    """Everything in an object stream, found by a cross-reference stream."""
    inner = ["<</Type/Catalog/Pages 2 0 R>>",
             "<</Type/Pages/Kids[3 0 R]/Count 1>>",
             "<</Type/Page/Parent 2 0 R/MediaBox[0 0 200 200]"
             "/Contents 4 0 R>>"]
    heads, body = "", ""
    for i, x in enumerate(inner):
        heads += f"{i + 1} {len(body)} "
        body += x + " "
    o = b"%PDF-1.5\n"
    at4 = len(o)
    o += b"4 0 obj\n" + stream("/Filter/FlateDecode",
                               zlib.compress(CORNERS.encode())) + b"\nendobj\n"
    at5 = len(o)
    o += b"5 0 obj\n" + stream(
        f"/Type/ObjStm/N 3/First {len(heads)}/Filter/FlateDecode",
        zlib.compress((heads + body).encode())) + b"\nendobj\n"
    at6 = len(o)
    rows = [(0, 0, 0), (2, 5, 0), (2, 5, 1), (2, 5, 2), (1, at4, 0),
            (1, at5, 0), (1, at6, 0)]
    raw = [struct.pack(">BHB", *r) for r in rows]
    # With the filter that takes the row above away from each.
    up, last = b"", bytes(4)
    for r in raw:
        up += b"\2" + bytes((a - b) & 255 for a, b in zip(r, last))
        last = r
    o += b"6 0 obj\n" + stream(
        "/Type/XRef/Size 7/W[1 2 1]/Root 1 0 R/Filter/FlateDecode"
        "/DecodeParms<</Predictor 12/Columns 4>>", zlib.compress(up))
    return o + b"\nendobj\nstartxref\n%d\n%%%%EOF\n" % at6


def picture(filt, data, extra="", more=(), w=2, h=2,
            space="/ColorSpace/DeviceRGB/BitsPerComponent 8"):
    f = f"/Filter/{filt}" if filt else ""
    return one("200 0 0 200 0 0 cm /I Do", "/XObject<</I 5 0 R>>", more=[
        stream(f"/Subtype/Image/Width {w}/Height {h}{space}{f}{extra}", data),
        *more])


def pdfs():
    four = bytes((*R, *G, *B, *K))
    im = Image.new("RGB", (64, 64))
    for i, c in enumerate((R, G, B, K)):
        im.paste(c, (i % 2 * 32, i // 2 * 32, i % 2 * 32 + 32,
                     i // 2 * 32 + 32))
    jpg = io.BytesIO()
    im.save(jpg, "JPEG", quality=95, subsampling=0)
    jpg = jpg.getvalue()
    grad = "/Function<</FunctionType 2/Domain[0 1]/C0[1 0 0]/C1[0 0 1]/N 1>>"
    form = "/Type/XObject/Subtype/Form/BBox[0 0 200 200]"
    out = [
        ("rectangles, the right way up", one(CORNERS), QUARTERS),
        ("grey, print colours and a clip", one(
            ".5 g 0 0 200 200 re f q 50 50 100 100 re W n 1 0 0 0 k "
            "0 0 200 200 re f Q 0 0 1 0 k 0 0 20 20 re f"),
         [((10, 10), (128,) * 3), ((10, 190), (255, 242, 0)),
          ((100, 45), (128,) * 3)]),
        ("a page turned a quarter", one(CORNERS, page="/Rotate 90"),
         [((150, 50), R), ((150, 150), G), ((50, 50), B), ((50, 150), K)]),
        ("a page that does not start at nought", one(
            "1 0 0 1 300 -50 cm " + CORNERS, box="300 -50 500 150"), QUARTERS),
        ("packed contents", one(zlib.compress(CORNERS.encode()),
                                extra="/Filter/FlateDecode"), QUARTERS),
        ("hexadecimal after base 85", one(
            base64.a85encode(CORNERS.encode().hex().encode() + b">") + b"~>",
            extra="/Filter[/ASCII85Decode/ASCIIHexDecode]"), QUARTERS),
        ("object streams", packed(), QUARTERS),
        ("no table of where things are", pdf(
            ["<</Type/Catalog/Pages 2 0 R>>",
             "<</Type/Pages/Kids[3 0 R]/Count 1>>",
             "<</Type/Page/Parent 2 0 R/MediaBox[0 0 200 200]/Contents 4 0 R"
             ">>", stream("", CORNERS)], xref=False, start=False), QUARTERS),
        ("encrypted, with no password", locked(), QUARTERS),
        ("a picture", picture("", four), QUARTERS),
        ("a picture that is a JPEG", picture("DCTDecode", jpg, w=64, h=64),
         QUARTERS),
        ("a picture from a palette", picture(
            "", b"\x10\xb0", space="/BitsPerComponent 2/ColorSpace[/Indexed"
            "/DeviceRGB 3<00ff00ff00000000000000ff>]"),
         [((50, 50), G), ((150, 50), R), ((50, 150), K), ((150, 150), B)]),
        ("a picture you can see through", picture(
            "", four, "/SMask 6 0 R", [stream(
                "/Subtype/Image/Width 2/Height 2/ColorSpace/DeviceGray"
                "/BitsPerComponent 8", bytes((255, 0, 128, 255)))]),
         [((40, 40), R), ((160, 40), W), ((40, 160), (127, 127, 255)),
          ((160, 160), K)]),
        ("colours that run along", one(
            "/S sh", "/Shading<</S<</ShadingType 2/ColorSpace/DeviceRGB"
            f"/Coords[0 0 200 0]{grad}>>>>"),
         [((3, 100), (252, 0, 3)), ((100, 100), (127, 0, 128)),
          ((197, 100), (3, 0, 252))]),
        ("colours that run outwards", one(
            "/S sh", "/Shading<</S<</ShadingType 3/ColorSpace/DeviceRGB"
            f"/Coords[100 100 0 100 100 100]{grad}>>>>"),
         [((100, 100), (253, 0, 2)), ((150, 100), (127, 0, 128)),
          ((3, 3), W)]),
        ("a pattern", one(
            "/Pattern cs /P scn 0 0 200 200 re f", "/Pattern<</P 5 0 R>>",
            more=[stream("/PatternType 1/PaintType 1/TilingType 1"
                         "/BBox[0 0 40 40]/XStep 40/YStep 40/Resources<<>>",
                         "1 0 0 rg 0 0 20 40 re f 0 0 1 rg 20 0 20 40 re f")]),
         [((10, 10), R), ((30, 10), B), ((90, 150), R), ((110, 150), B)]),
        ("see-through, and multiplied", one(
            "1 0 0 rg 0 0 200 200 re f /A gs 0 0 1 rg 0 0 100 200 re f "
            "/M gs 0 1 1 rg 100 0 100 200 re f",
            "/ExtGState<</A<</ca .5>>/M<</ca 1/BM/Multiply>>>>"),
         [((50, 100), (128, 0, 128)), ((150, 100), K)]),
        ("a group through a mask", one(
            "/G gs 1 0 0 rg 0 0 200 200 re f",
            "/ExtGState<</G<</SMask<</S/Luminosity/G 5 0 R>>>>>>", more=[
                stream(form + "/Group<</S/Transparency/CS/DeviceGray>>",
                       "1 g 0 0 100 200 re f .5 g 100 0 50 200 re f")]),
         [((50, 100), R), ((125, 100), (255, 127, 127)), ((180, 100), W)]),
        ("a form inside a form", one(
            "/X Do", "/XObject<</X 5 0 R>>", more=[
                stream(form + "/Matrix[.5 0 0 .5 100 0]/Resources<</XObject"
                       "<</Y 6 0 R>>>>", "/Y Do"), stream(form, CORNERS)]),
         [((125, 125), R), ((175, 125), G), ((125, 175), B), ((175, 175), K),
          ((50, 50), W)]),
        ("a line, thick and then in dashes", one(
            "20 w 0 150 m 200 150 l S [20 20] 0 d 0 50 m 200 50 l S"),
         [((100, 50), K), ((100, 65), W), ((10, 150), K), ((30, 150), W),
          ((50, 150), K)]),
    ]
    # One that brings its own letters: a square for an "a", in Type 3.
    out.append(("letters that are drawings", one(
        "BT /F 100 Tf 1 0 0 rg 20 50 Td (aba) Tj ET", "/Font<</F 5 0 R>>",
        more=["<</Type/Font/Subtype/Type3/FontBBox[0 0 1 1]"
              "/FontMatrix[1 0 0 1 0 0]/FirstChar 97/LastChar 98"
              "/Widths[.6 .4]/Encoding<</Differences[97/sq/no]>>"
              "/CharProcs<</sq 6 0 R/no 7 0 R>>/Resources<<>>>>",
              stream("", ".6 0 0 0 .5 .5 d1 0 0 .5 .5 re f"),
              stream("", ".4 0 d0")]),
        [((40, 125), R), ((100, 125), W), ((140, 125), R)]))
    return out


WORDS = one("BT /F1 24 Tf 10 160 Td (Hamburgefonts) Tj 0 -30 Td /F2 24 Tf "
            "(Hamburgefonts) Tj 0 -30 Td /F3 18 Tf (Hamburgefonts) Tj "
            "0 -30 Td /F4 24 Tf [(A) 120 (W) 120 (A) 95 (Y again)] TJ ET",
            "/Font<<" + "".join(
                f"/F{i + 1}<</Type/Font/Subtype/Type1/BaseFont/{n}"
                "/Encoding/WinAnsiEncoding>>" for i, n in enumerate(
                    ("Helvetica", "Times-Italic", "Courier-Bold",
                     "Helvetica-Bold"))) + ">>")


def documents(run):
    print("PDFs, and the pixels they should make")
    jobs = pdfs()
    with ThreadPoolExecutor(4) as pool:
        got = list(pool.map(lambda j: run.draw(j[1]), jobs))
    for (what, _, want), d in zip(jobs, got):
        check(*(lambda r: (r[0], what, r[1]))(squares(d, want)))
    d = run.draw(WORDS, 0, 200)
    rows = [ImageStat.Stat(d.im.convert("L").crop((0, y, 400, y + 56))).mean[0]
            for y in (32, 92, 152, 212)] if not d.rc else []
    check(rows and all(150 < r < 245 for r in rows),
          "words in the fonts every PDF may count on", str(rows) + d.err)

    print("PDFs that cannot be shown, or not all of it")
    for what, data, want in (
            ("one that needs a password", locked(b"secret"), 13),
            ("nothing but a heading", b"%PDF-1.4\n" + b"%" * 60, 12),
            ("half of the words of one", pdf(["<</Type/Catalog>>"]), 12),
            ("something else altogether", b"hello, this is text", 20),
            ("nothing", b"", 20)):
        d = run.draw(data)
        check(d.rc == want, what, f"{d.rc} {d.err}")
    d = run.draw(picture("JPXDecode", b"\0\0\0\x0cjP  \r\n\x87\n"))
    check(not d.rc and d.miss == 1, "a picture of a kind it does not know",
          f"{d.rc} {getattr(d, 'miss', 0)} {d.err}")
    many = pdf(["<</Type/Catalog/Pages 2 0 R>>",
                "<</Type/Pages/Count 3/MediaBox[0 0 200 200]"
                "/Kids[3 0 R 3 0 R 4 0 R]>>",
                "<</Type/Page/Parent 2 0 R>>",
                "<</Type/Page/Parent 2 0 R/MediaBox[0 0 300 100]>>"])
    d = run.draw(many, 2)
    check(d.rc == 0 and (d.pages, d.w, d.h) == (3, 300, 100),
          "pages of more than one size", d.err)


def poppler(run):
    if not shutil.which("pdftoppm"):
        print("  (pdftoppm is not here, so nothing to compare them with)")
        return
    print("The same PDFs, beside poppler's")
    worst, n = (0, ""), 0
    jobs = [(w, d) for w, d, _ in pdfs()] + [("words", WORDS)]

    def pair(j):
        what, data = j
        ours = run.draw(data, 0, 200)
        name = os.path.join(run.tmp, hashlib.md5(what.encode()).hexdigest())
        with open(name, "wb") as f:
            f.write(data)
        r = subprocess.run(["pdftoppm", "-r", "144", "-singlefile", name],
                           capture_output=True)
        if not r.stdout:
            return -1, what			# too odd for it
        if ours.rc:
            return 99, what
        im = Image.open(io.BytesIO(r.stdout)).convert("RGB")
        if im.size != ours.im.size:
            im = im.resize(ours.im.size)
        # A little out of focus, so an edge half a pixel off is no matter.
        a, b = (x.resize((100, 100), Image.BOX) for x in (im, ours.im))
        return sum(ImageStat.Stat(ImageChops.difference(a, b)).mean) / 3, what

    with ThreadPoolExecutor(4) as pool:
        for off, what in pool.map(pair, jobs):
            n += off >= 0
            # Between pixels of a tiny picture, everybody guesses otherwise.
            if "picture" not in what:
                # Our leaning letters are upright ones, leant over.
                worst = max(worst, (off / 3 if what == "words" else off,
                                    what))
    check(worst[0] < 3, f"{n} pages look alike",
          f"{worst[1]}: {worst[0]:.1f} levels off")


# --------------------------------------------------------------------- SVGs
def svg(body, box="0 0 200 200", more=""):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{box}" '
            f'width="200" height="200" {more}>{body}</svg>')


def svgs():
    im = Image.new("RGB", (2, 1), R)
    im.putpixel((1, 0), B)
    png = io.BytesIO()
    im.resize((40, 20), Image.NEAREST).save(png, "PNG")
    data = base64.b64encode(png.getvalue()).decode()
    return [
        ("shapes and colours", svg(
            '<rect width="100" height="100" fill="red"/>'
            '<circle cx="150" cy="50" r="50" fill="#0f0"/>'
            '<path d="M0 100h100v100H0z" fill="rgb(0,0,255)"/>'
            '<polygon points="100,100 200,100 200,200 100,200" '
            'fill="hsl(0 0% 0%)"/>'),
         [*QUARTERS, ((104, 4), W)]),
        ("curves and arcs", svg(
            '<path d="M20 100A80 80 0 0 1 180 100z" fill="red"/>'
            '<path d="M20 110c0 100 160 100 160 0z" fill="blue"/>'),
         [((100, 60), R), ((100, 150), B), ((25, 40), W), ((22, 170), W)]),
        ("groups moved, turned and nested", svg(
            '<g transform="translate(100 100) rotate(90)"><g fill="red">'
            '<rect width="50" height="50"/></g></g>'),
         [((75, 125), R), ((125, 125), W)]),
        ("a style sheet", svg(
            '<style>.a{fill:red} #b{fill:blue} g rect{stroke:none}</style>'
            '<rect class="a" width="100" height="200"/>'
            '<rect id="b" fill="red" x="100" width="100" height="200"/>'),
         [((50, 50), R), ((150, 50), B)]),
        ("gradients", svg(
            '<linearGradient id="g"><stop stop-color="red"/><stop offset="1" '
            'stop-color="#00f"/></linearGradient>'
            '<rect width="200" height="200" fill="url(#g)"/>'),
         [((3, 100), (252, 0, 3)), ((100, 100), (127, 0, 128)),
          ((197, 100), (3, 0, 252))]),
        ("a clip, a mask and a pattern", svg(
            '<clipPath id="c"><rect width="50" height="200"/></clipPath>'
            '<mask id="m"><rect width="200" height="100" fill="#fff"/></mask>'
            '<pattern id="p" width="20" height="20" patternUnits='
            '"userSpaceOnUse"><rect width="10" height="20" fill="blue"/>'
            '</pattern><rect width="100" height="100" fill="red" '
            'clip-path="url(#c)"/><g mask="url(#m)"><rect x="100" width="100" '
            'height="200"/></g><rect y="100" width="80" height="100" '
            'fill="url(#p)"/>'),
         [((25, 50), R), ((75, 50), W), ((150, 50), K), ((150, 150), W),
          ((5, 150), B), ((15, 150), W), ((45, 150), B)]),
        ("one thing used twice", svg(
            '<defs><rect id="r" width="50" height="50"/></defs>'
            '<use href="#r" fill="red"/><use href="#r" x="100" y="100" '
            'fill="blue"/>'),
         [((25, 25), R), ((125, 125), B), ((75, 75), W)]),
        ("half see-through, as one", svg(
            '<g opacity=".5"><rect width="150" height="200" fill="red"/>'
            '<rect x="50" width="150" height="200" fill="blue"/></g>'),
         [((25, 100), (255, 127, 127)), ((100, 100), (127, 127, 255))]),
        ("a picture inside", svg(
            f'<image width="200" height="100" href="data:image/png;base64,'
            f'{data}"/>'), [((30, 50), R), ((170, 50), B), ((50, 150), W)]),
        ("a tip on a line", svg(
            '<marker id="m" markerWidth="4" markerHeight="4" refY="2" '
            'orient="auto"><rect width="4" height="4" fill="red"/></marker>'
            '<path d="M20 100h100" stroke="blue" stroke-width="10" '
            'marker-end="url(#m)"/>'),
         [((70, 100), B), ((140, 100), R), ((140, 85), R), ((70, 85), W)]),
        ("a tall drawing in a square", svg(
            '<rect width="100" height="200" fill="red"/>', "0 0 100 200"),
         [((25, 100), W), ((100, 100), R), ((175, 100), W)]),
    ]


def drawings(run):
    print("SVGs, and the pixels they should make")
    jobs = svgs()
    with ThreadPoolExecutor(4) as pool:
        got = list(pool.map(lambda j: run.draw(j[1]), jobs))
    for (what, _, want), d in zip(jobs, got):
        check(*(lambda r: (r[0], what, r[1]))(squares(d, want)))
    d = run.draw(svg('<text x="10" y="110" font-size="40">Orvix</text>'))
    ink = 0 if d.rc else sum(d.im.convert("L").histogram()[:80])
    check(400 < ink < 4000, "words", f"{ink} dark pixels {d.err}")


# -------------------------------------------------------------------- rough
def endless(run):
    print("Ones that would go on for ever")
    box = "/BBox[0 0 200 200]/Resources 5 0 R"
    head = ["<</Type/Catalog/Pages 2 0 R>>",
            "<</Type/Pages/Kids[3 0 R]/Count 1>>",
            "<</Type/Page/Parent 2 0 R/MediaBox[0 0 200 200]/Contents 4 0 R"
            "/Resources 5 0 R>>", stream("", "/G gs /X Do")]
    again = pdf(head + [
        "<</XObject<</X 6 0 R>>/ExtGState<</G<</ca .5/SMask<</S/Luminosity"
        "/G 6 0 R>>>>>>/Pattern<</P 7 0 R>>>>",
        stream(f"/Type/XObject/Subtype/Form{box}/Group<</S/Transparency>>",
               "/G gs /Pattern cs /P scn 0 0 99 99 re f /X Do"),
        stream(f"/PatternType 1/PaintType 1/TilingType 1{box}"
               "/XStep 9/YStep 9", "/Pattern cs /P scn 0 0 9 9 re f /X Do")])
    loop = pdf(["<</Type/Catalog/Pages 2 0 R>>",
                "<</Type/Pages/Kids[2 0 R 3 0 R]/Count 9/Parent 2 0 R>>",
                "<</Type/Page/Parent 2 0 R/MediaBox 4 0 R>>", "4 0 R"])
    both = svg(
        '<mask id="m"><use href="#a"/></mask><pattern id="p" width="9" '
        'height="9"><use href="#a"/></pattern><clipPath id="c"><use '
        'href="#a"/></clipPath><g id="a" mask="url(#m)" clip-path="url(#c)">'
        '<path d="M0 0L90 90L180 0" fill="url(#p)"/><use href="#a"/></g>')
    jpg = io.BytesIO()			# it says it has 255 colours in it
    Image.new("RGB", (64, 64)).save(jpg, "JPEG")
    inky = bytearray(jpg.getvalue())
    inky[inky.index(b"\xff\xc0") + 9] = 255
    deep = svg('<g opacity=".9">' * 5000 + '<rect width="9" height="9"/>')
    for what, data in (("a form that draws itself", again),
                       ("pages that hold themselves", loop),
                       ("brackets and nothing else", one("[" * 9000 + "<<" *
                                                         9000 + "q " * 9000)),
                       ("a drawing that uses itself", both),
                       ("a JPEG with 255 inks",
                        picture("DCTDecode", bytes(inky), w=64, h=64,
                                space="")),
                       ("five thousand groups deep", deep)):
        d = run.draw(data)
        check(d.rc >= 0, what, d.err)


def in_turns(run):
    print("A bit at a time, the way the desktop has them drawn")
    page = one(CORNERS + " BT /F 20 Tf 0 0 1 rg 10 10 Td (words) Tj ET " +
               "0 0 0 RG " + "".join(f"{i} {i * 7 % 200} m {i * 3 % 200} "
                                     "200 l S " for i in range(200)),
               "/Font<</F<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>>>")
    whole = run.raw(page, "d", 0, 100, exe=run.tmp + "/p")
    rc, o, e = run.raw(page, "c", 100, 0, exe=run.tmp + "/p")
    head, _, px = o.partition(b"\n")
    turns = int(head.split()[1]) if not rc and head else 0
    check(rc == 0 and turns > 20 and px == whole[1].partition(b"\n")[2],
          f"in {turns} turns the page is the same", e.decode("latin-1"))
    bad = []
    for stop in (1, 2, 3, 5, 9, 17, turns // 2, turns - 1):
        rc, o, e = run.raw(page, "c", 100, stop, exe=run.tmp + "/p")
        if rc:
            bad.append((stop, e[-200:]))
    check(not bad, "given up on half way, it leaves nothing behind", str(bad))


def fuzz(run):
    n = int(os.environ.get("FUZZ", "0")) or 500
    seed = int(os.environ.get("SEED", "0")) or random.randrange(1 << 30)
    print(f"Damaged ones, seed {seed}")
    pages = [(w, d) for w, d, _ in pdfs()] + [("words", WORDS)]
    draws = [(w, d.encode()) for w, d, _ in svgs()]
    jobs = [(d, seed + i, n, w) for i, (w, d) in enumerate(pages + draws)]
    with ThreadPoolExecutor(4) as pool:
        done = list(pool.map(lambda j: run.raw(j[0], "f", j[1], j[2]), jobs))
    bad = [(j[3], j[1], (o[-100:] + e[-900:]).decode("latin-1"))
           for j, (rc, o, e) in zip(jobs, done)
           if rc or not o.endswith(b"ok\n")]
    check(not bad, f"{len(pages) * n} PDFs and {len(draws) * n} SVGs",
          "\n".join(f"{w}, SEED={s}: {e}" for w, s, e in bad[:3]))


def main():
    with tempfile.TemporaryDirectory() as tmp:
        run = Built(tmp)
        documents(run)
        poppler(run)
        drawings(run)
        endless(run)
        in_turns(run)
        fuzz(run)
    print("DONE" if not fails else f"{RED}{fails} FAILED{OFF}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
