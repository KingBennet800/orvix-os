#!/usr/bin/env python3
"""Pictures and compressed pages, decoded outside the machine.

Compiles kernel/picture.c, kernel/inflate.c and the other decoders for this
computer with the address and undefined behaviour sanitizers. Then it
compares what they make of every kind of PNG, JPEG, GIF, WebP, TIFF, BMP and
the rest with what Pillow makes of them, and feeds them damaged ones.

Needs gcc-multilib and python3-pil.
"""
import io
import os
import random
import struct
import subprocess
import sys
import tempfile
import zlib
from concurrent.futures import ThreadPoolExecutor

from PIL import (Image, ImageChops, ImageDraw, ImageFilter, ImageOps,
                 ImageStat)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GREEN, RED, OFF = "\033[32m", "\033[31m", "\033[0m"

HARNESS = r"""
#include "picture.h"
int read(int, void *, unsigned);
int write(int, const void *, unsigned);
int printf(const char *, ...);
void *malloc(unsigned);
void *calloc(unsigned, unsigned);
void free(void *);
int atoi(const char *);

/* Exactly as big as asked for, so that one byte too far is seen, and full
 * of rubbish, so that nothing can count on zeros. */
void *kmalloc(size_t n) { u8 *p = malloc(n); memset(p, 0xa5, n); return p; }
void *kcalloc(size_t n, size_t s) { return calloc(n, s); }
void kfree(void *p) { free(p); }
static u32 out_now, out_most;
void *big_alloc(u32 n)
{
	out_now += n;
	if (out_now > out_most) out_most = out_now;
	return kmalloc(n);
}
void big_free(void *p, u32 n) { out_now -= n; free(p); }

static u32 seed;
static u32 rnd(void) { seed = seed * 1103515245 + 12345; return seed >> 8; }

static int once(const u8 *p, u32 n, int tw, int th, int show)
{
	int w, h, alpha, ok;
	u32 *px;

	if (!pic_size(p, n, &w, &h)) return 0;
	if (tw <= 0 || tw > w) tw = w;
	if (th <= 0 || th > h) th = h;
	px = malloc(tw * th * 4);
	ok = pic_decode(p, n, px, tw, th, &alpha);
	if (show) {
		int head[5] = { ok, tw, th, alpha, (int)out_most };
		write(1, head, 20);
		for (u32 at = 0, all = tw * th * 4; at < all; ) {
			int k = write(1, (u8 *)px + at, all - at);
			if (k <= 0) break;
			at += k;
		}
	}
	/* Multiplied in means no colour is above its alpha. */
	for (int i = 0; i < tw * th; i++) {
		u32 a = px[i] >> 24;
		if ((px[i] & 255) > a || (px[i] >> 8 & 255) > a ||
		    (px[i] >> 16 & 255) > a) { printf("bad alpha\n"); return 9; }
	}
	free(px);
	return ok;
}

static u8 *in, *o;			/* never freed, and not a leak */

int main(int argc, char **argv)
{
	u8 *b = malloc(1 << 25);
	u32 n = 0;
	int k, r;

	while ((k = read(0, b + n, (1 << 25) - n)) > 0) n += k;
	in = malloc(n ? n : 1);
	memcpy(in, b, n);
	free(b);
	if (argv[1][0] == 'p')
		return once(in, n, atoi(argv[2]), atoi(argv[3]), 1) == 9;
	if (argv[1][0] == 'z') {
		u32 cap = atoi(argv[2]), len;
		o = malloc(cap ? cap : 1);
		r = gunzip(in, n, o, cap, &len);
		write(1, &r, 4);
		for (u32 at = 0; at < len; ) {
			k = write(1, o + at, len - at);
			if (k <= 0) break;
			at += k;
		}
		return 0;
	}
	if (argv[1][0] == 'm') {	/* every frame of a GIF, twice round */
		struct gif_film f;
		u32 *px;
		if (!gif_open(&f, in, n)) return 1;
		write(1, &f.frames, 4);
		px = malloc(f.w * f.h * 4);
		for (r = 0; r < f.frames * 2; r++) {
			k = gif_step(&f, px);
			write(1, &k, 4);
			write(1, px, f.w * f.h * 4);
		}
		gif_close(&f);
		free(px);
		return out_now != 0;
	}
	seed = atoi(argv[2]);
	for (r = 0; r < atoi(argv[3]); r++) {
		u32 m = n, i, c = rnd() % 8 + 1;
		u8 *t = malloc(n + 200), *x;
		memcpy(t, in, n);
		for (i = 0; i < c && m > 60; i++) {
			/* The headers get their share. */
			u32 at = rnd() % (rnd() % 2 ? m : m < 700 ? m : 700);
			u32 len = rnd() % 40;
			if (len > m - at) len = m - at;
			switch (rnd() % 6) {
			case 0: t[at] = rnd(); break;
			case 1: t[at] ^= 1 << rnd() % 8; break;
			case 2: t[at] = 0xff; break;
			case 3: memmove(t + at, t + at + len, m - at - len); m -= len; break;
			case 4: memset(t + at, rnd(), len); break;
			case 5: if (!(rnd() % 5)) m = at + 1; break;
			}
		}
		x = malloc(m);
		memcpy(x, t, m);
		free(t);
		if (argv[1][0] == 'g') {
			u32 cap = rnd() % 70000, len;
			u8 *o = malloc(cap ? cap : 1);
			gunzip(x, m, o, cap, &len);
			if (len > cap) return 5;
			free(o);
		} else {
			int w, h;
			/* Any size it likes to claim, but not a minute's work. */
			if (pic_size(x, m, &w, &h) && w * h < 1500000)
				if (once(x, m, rnd() % 90, rnd() % 90, 0) == 9)
					return 9;
			struct gif_film f;
			if (pic_size(x, m, &w, &h) && w * h < 100000 &&
			    gif_open(&f, x, m)) {
				u32 *px = malloc(w * h * 4);
				for (i = 0; i < 12; i++) gif_step(&f, px);
				gif_close(&f);
				free(px);
			}
		}
		free(x);
		if (out_now) { printf("%u bytes never given back\n", out_now); return 6; }
	}
	printf("ok\n");
	return 0;
}
"""

fails = 0


def check(ok, what, note=""):
    global fails
    fails += not ok
    print("  %s%s%s %s" % (GREEN if ok else RED, "pass" if ok else "FAIL",
                           OFF, what), flush=True)
    if not ok:
        print("       | " + note.strip().replace("\n", "\n       | ")[-3000:])


def scene(w, h):
    """Something with edges, slopes, colour and grain."""
    im = Image.merge("RGB", (Image.linear_gradient("L").resize((w, h)),
                             Image.radial_gradient("L").resize((w, h)),
                             Image.linear_gradient("L").rotate(90)
                             .resize((w, h))))
    d = ImageDraw.Draw(im)
    d.ellipse((w // 5, h // 5, w // 2, h // 2), fill=(250, 40, 30))
    d.rectangle((w // 2, h // 2, w - 4, h - 4), outline=(20, 20, 200), width=3)
    d.line((0, h, w, 0), fill=(255, 255, 255), width=2)
    return im


def encode(im, kind, **kw):
    b = io.BytesIO()
    im.save(b, kind, **kw)
    return b.getvalue()


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + \
        struct.pack(">I", zlib.crc32(tag + data))


def png(w, h, depth, kind, chans, value, lace=False, extra=b"", level=6,
        pieces=1):
    """Pillow does not write these: every depth, and in seven passes.
    Each row uses the next filter."""
    passes = [(0, 0, 8, 8), (4, 0, 8, 8), (0, 4, 4, 8), (2, 0, 4, 4),
              (0, 2, 2, 4), (1, 0, 2, 2), (0, 1, 1, 2)] if lace else \
        [(0, 0, 1, 1)]
    raw, f = b"", 0
    for x0, y0, dx, dy in passes:
        prev = None
        for y in range(y0, h, dy):
            bits = 0
            count = 0
            for x in range(x0, w, dx):
                for v in value(x, y):
                    bits = bits << depth | v
                    count += depth
            if not count:
                continue
            pad = -count % 8
            r = (bits << pad).to_bytes((count + pad) // 8, "big")
            prev = prev or bytes(len(r))
            bpp = max(1, chans * depth // 8)
            f = (f + 1) % 5
            line = bytearray()
            for i, c in enumerate(r):
                a = r[i - bpp] if i >= bpp else 0
                b = prev[i]
                q = prev[i - bpp] if i >= bpp else 0
                p = a + b - q
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - q)
                pp = a if pa <= pb and pa <= pc else b if pb <= pc else q
                line.append((c - (0, a, b, (a + b) // 2, pp)[f]) & 255)
            raw += bytes([f]) + line
            prev = r
    z = zlib.compress(raw, level)
    step = len(z) // pieces + 1
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(
        ">IIBBBBB", w, h, depth, kind, 0, 0, lace)) + extra + b"".join(
        chunk(b"IDAT", z[i:i + step]) for i in range(0, len(z), step)) + \
        chunk(b"IEND", b"")


def ours(run, data, tw=0, th=0):
    rc, out, err = run(data, "p", tw, th)
    if rc or len(out) < 20:
        return None, err.decode("latin-1") or "nothing came back"
    ok, w, h, alpha, most = struct.unpack("<5i", out[:20])
    if not ok or len(out) != 20 + w * h * 4:
        return None, f"ok {ok}, {len(out)} bytes for {w} x {h}"
    im = Image.frombytes("RGBA", (w, h), out[20:], "raw", "BGRA")
    return im, (alpha, most)


def flat(im):
    """On black, which is what multiplied-in alpha amounts to."""
    im = im.convert("RGBA")
    return Image.composite(im, Image.new("RGBA", im.size, (0, 0, 0, 255)),
                           im.getchannel("A")).convert("RGB")


def differ(a, b):
    d = ImageChops.difference(a.convert("RGB"), b.convert("RGB"))
    return max(ImageStat.Stat(d).mean), max(hi for _, hi in d.getextrema())


def same(run, name, data, mean, most, want=None, grey=None):
    got, note = ours(run, data)
    if got is None:
        return check(False, name, note)
    ref = want or flat(Image.open(io.BytesIO(data)))
    if got.size != ref.size:
        return check(False, name, f"{got.size}, not {ref.size}")
    m, x = differ(got, ref)
    note = f"off by {m:.2f} on average and {x} at worst"
    ok = m <= mean and x <= most
    if grey:
        m, x = differ(got.convert("L"), ref.convert("L"))
        note += f", brightness by {m:.2f} and {x}"
        ok = ok and m <= grey[0] and x <= grey[1]
    check(ok, name, note)


def pictures(run):
    s = scene(203, 131)
    for name, im, kw in (
            ("colour", s, {}), ("grey", s.convert("L"), {}),
            ("palette", s.quantize(200), {}),
            ("four colours", s.quantize(4), {}),
            ("see-through", Image.merge("RGBA", (*s.split(), Image
             .radial_gradient("L").resize(s.size))), {}),
            ("grey and see-through", Image.merge("LA", (s.convert("L"), Image
             .radial_gradient("L").resize(s.size))), {}),
            ("not compressed", s, {"compress_level": 0}),
            ("one see-through colour", s.quantize(30),
             {"transparency": 7})):
        same(run, "PNG, " + name, encode(im, "PNG", **kw), 0.6, 1)
    pal = chunk(b"PLTE", bytes(random.Random(1).randbytes(768)))
    for depth in (1, 2, 4, 8, 16):
        top = (1 << depth) - 1
        for lace in (False, True):
            for kind, chans, tag in ((0, 1, "grey"), (3, 1, "palette"),
                                     (2, 3, "colour")):
                if (kind == 3 and depth == 16) or (kind == 2 and depth < 8):
                    continue

                def value(x, y, top=top, chans=chans):
                    return [(x * 7 * (c + 1) + y * 13) % (top + 1)
                            for c in range(chans)]
                d = png(37, 23, depth, kind, chans, value, lace,
                        pal if kind == 3 else b"", pieces=3)
                ref = Image.new("RGB", (37, 23))
                table = pal[8:]
                for y in range(23):
                    for x in range(37):
                        v = value(x, y)
                        if kind == 3:
                            c = tuple(table[v[0] * 3:v[0] * 3 + 3])
                        else:
                            v = [q >> 8 if depth == 16 else q * 255 // top
                                 for q in v]
                            c = tuple(v * 3 if chans == 1 else v)
                        ref.putpixel((x, y), c)
                same(run, f"PNG, {tag}, {depth} bits" +
                     (", interlaced" if lace else ""), d, 0, 0, ref)
    # Where colour is stored at half size, Pillow slopes it from one sample
    # to the next and Orvix does not. So colour may be a little out there,
    # on a picture without hard edges, and brightness may not.
    soft = s.filter(ImageFilter.GaussianBlur(3))
    for name, im, kw, mean, most in (
            ("best", s, {"quality": 95, "subsampling": 0}, 1, 6),
            ("ordinary", soft, {"quality": 80}, 1.5, 14),
            ("4:2:2", soft, {"quality": 85, "subsampling": 1}, 1.5, 14),
            ("grey", s.convert("L"), {"quality": 80}, 1, 5),
            ("poor", soft, {"quality": 10}, 3, 14),
            ("progressive", s, {"quality": 90, "subsampling": 0,
                                "progressive": True}, 1, 6),
            ("progressive, 4:2:0", soft, {"quality": 75,
                                          "progressive": True}, 1.5, 14),
            ("progressive, grey", s.convert("L"),
             {"quality": 75, "progressive": True}, 1, 5),
            ("restarts", soft, {"quality": 80, "restart_marker_blocks": 3},
             1.5, 14),
            ("progressive with restarts", soft,
             {"quality": 80, "progressive": True, "restart_marker_rows": 1},
             1.5, 14),
            ("tuned tables", s, {"quality": 92, "optimize": True,
                                 "subsampling": 0}, 1, 6),
            ("for print", soft.convert("CMYK"), {"quality": 90}, 2, 14),
            ("8 by 8", s.resize((8, 8)), {"subsampling": 0,
                                          "quality": 95}, 1, 6),
            ("1 by 1", s.resize((1, 1)), {"quality": 95}, 2, 4)):
        half = im is soft
        same(run, "JPEG, " + name, encode(im, "JPEG", **kw),
             mean, 65 if half else most, None, (.8, most) if half else None)
    for name, im, kw in (
            ("plain", s.quantize(256), {"interlace": 0}),
            ("interlaced", s.quantize(256), {"interlace": 1}),
            ("two colours", s.convert("1"), {}),
            ("see-through", s.quantize(16), {"transparency": 3}),
            ("1 by 1", s.resize((1, 1)).quantize(2), {})):
        same(run, "GIF, " + name, encode(im, "GIF", **kw), 0, 0)
    same(run, "GIF, the first of three", encode(
        s.quantize(64), "GIF", save_all=True, duration=9, append_images=[
            s.rotate(90 * i).quantize(64) for i in (1, 2)]), 0, 0,
        s.quantize(64).convert("RGB"))


def qoi(im):
    """Pillow only reads these."""
    w, h = im.size
    out = b"qoif" + struct.pack(">IIBB", w, h, 4, 0)
    seen, last, run = [(0, 0, 0, 0)] * 64, (0, 0, 0, 255), 0
    raw = im.convert("RGBA").tobytes()
    for p in zip(*(raw[i::4] for i in range(4))):
        if p == last:
            run += 1
            if run == 62:
                out += bytes([0xc0 | 61])
                run = 0
            continue
        if run:
            out += bytes([0xc0 | run - 1])
            run = 0
        k = (p[0] * 3 + p[1] * 5 + p[2] * 7 + p[3] * 11) % 64
        r, g, b = ((p[i] - last[i] + 128) % 256 - 128 for i in range(3))
        if seen[k] == p:
            out += bytes([k])
        elif p[3] != last[3]:
            out += b"\xff" + bytes(p)
        elif max(map(abs, (r, g, b))) < 2:
            out += bytes([0x40 | r + 2 << 4 | g + 2 << 2 | b + 2])
        elif -32 <= g < 32 and -8 <= r - g < 8 and -8 <= b - g < 8:
            out += bytes([0x80 | g + 32, r - g + 8 << 4 | b - g + 8])
        else:
            out += b"\xfe" + bytes(p[:3])
        seen[k], last = p, p
    if run:
        out += bytes([0xc0 | run - 1])
    return out + bytes(7) + b"\1"


def bmp(w, h, bits, rows, how=0, pal=b"", masks=b"", up=False):
    data = b"".join(rows)
    off = 14 + 40 + len(masks) + len(pal)
    return b"BM" + struct.pack("<IHHI", off + len(data), 0, 0, off) + \
        struct.pack("<IiiHHIIiiII", 40, w, -h if up else h, 1, bits, how,
                    len(data), 0, 0, len(pal) // 4, 0) + masks + pal + data


def the_rest(run):
    s = scene(203, 131)
    clear = Image.merge("RGBA", (*s.split(), Image.radial_gradient("L")
                                 .resize(s.size)))
    soft = s.filter(ImageFilter.GaussianBlur(3))
    noise = Image.frombytes("RGB", (61, 47),
                            random.Random(5).randbytes(61 * 47 * 3))
    for name, im, kw in (
            ("ordinary", soft, {"quality": 80}), ("best", s, {"quality": 100}),
            ("poor", s, {"quality": 5}), ("noise", noise, {"quality": 60}),
            ("tiny", s.resize((1, 1)), {"quality": 90}),
            ("odd size", s.resize((17, 33)), {"quality": 90}),
            ("quickest", s, {"quality": 50, "method": 0}),
            ("slowest", s, {"quality": 50, "method": 6}),
            ("large", scene(900, 700), {"quality": 75}),
            ("see-through", clear, {"quality": 80}),
            ("see-through, roughly", clear, {"quality": 80,
                                             "alpha_quality": 20})):
        same(run, "WebP, " + name, encode(im, "WEBP", **kw), 0.6, 3)
    flat8 = s.quantize(200).convert("RGB")
    for name, im, kw in (
            ("colour", s, {}), ("smooth", soft, {"method": 6}),
            ("few colours", flat8, {}), ("two colours", s.convert("1")
                                         .convert("RGB"), {}),
            ("four colours", s.quantize(4).convert("RGB"), {}),
            ("fourteen colours", s.quantize(14).convert("RGB"), {}),
            ("noise", noise, {}), ("see-through", clear, {"exact": True}),
            ("one colour", Image.new("RGB", (50, 40), (9, 80, 200)), {}),
            ("large", scene(900, 700), {"method": 4}),
            ("quickest", s, {"method": 0, "quality": 0}),
            ("1 by 1", s.resize((1, 1)), {})):
        same(run, "WebP without loss, " + name,
             encode(im, "WEBP", lossless=True, **kw), 0.6, 1)
    same(run, "WebP, the first of three", encode(
        s, "WEBP", save_all=True, lossless=True, append_images=[
            s.rotate(90), s.rotate(180)]), 0, 0, s)

    page = Image.new("1", (400, 300), 1)
    d = ImageDraw.Draw(page)
    for y in range(8, 290, 14):
        d.text((9, y), "Line %d of a page, sent by fax: %d" % (y, y * 7919),
               fill=0)
    d.ellipse((250, 40, 390, 280), outline=0, width=3)
    for name, im, kw in (
            ("plain", s, {}), ("LZW", s, {"compression": "tiff_lzw"}),
            ("deflate", s, {"compression": "tiff_adobe_deflate"}),
            ("PackBits", s, {"compression": "packbits"}),
            ("grey", s.convert("L"), {"compression": "tiff_lzw"}),
            ("palette", s.quantize(90), {"compression": "tiff_lzw"}),
            ("see-through", clear, {"compression": "tiff_lzw"}),
            ("two colours", page, {}),
            ("fax, group 3", page, {"compression": "group3"}),
            ("fax, group 4", page, {"compression": "group4"}),
            ("predicted", s, {"compression": "tiff_lzw",
                              "tiffinfo": {317: 2}}),
            ("in strips", s, {"compression": "tiff_lzw",
                              "tiffinfo": {278: 7}})):
        same(run, "TIFF, " + name, encode(im, "TIFF", **kw), 0.6, 1)
    same(run, "TIFF, for print", encode(soft.convert("CMYK"), "TIFF"), 1, 3)
    d16 = Image.frombytes("I;16", (64, 4), bytes(range(256)) * 2)
    same(run, "TIFF, 16 bits", encode(d16, "TIFF"), 0, 0,
         Image.frombytes("L", (64, 4), bytes(range(256))[1::2] * 2)
         .convert("RGB"))

    for name, im in (("colour", s), ("palette", s.quantize(99)),
                     ("two colours", page), ("grey", s.convert("L")),
                     ("see-through", clear)):
        same(run, "BMP, " + name, encode(im, "BMP"), 0.6, 1,
             s if name == "see-through" else None)
    rows = [b"".join(struct.pack("<H", (y * 7 + x) * 1021 & 0x7fff)
                     for x in range(30)) for y in range(20)]
    same(run, "BMP, 16 bits", bmp(30, 20, 16, rows), 1, 8)
    same(run, "BMP, 16 bits with masks, from the top", bmp(
        30, 20, 16, rows, 3, b"", struct.pack("<3I", 0xf800, 0x7e0, 0x1f),
        True), 1, 8)
    pal = random.Random(1).randbytes(64)
    d = bmp(12, 4, 8, [b"\x0c\x03\0\0", b"\0\x05\1\2\3\4\5\0\x07\x09\0\0",
                       b"\x04\x01\x08\x05\0\0", b"\x0c\x02\0\1"], 1, pal)
    ref = Image.new("RGB", (12, 4))
    for y, r in enumerate(([2] * 12, [1] * 4 + [5] * 8, [1, 2, 3, 4, 5] +
                           [9] * 7, [3] * 12)):
        for x, v in enumerate(r):
            b, g, a = pal[v * 4:v * 4 + 3]
            ref.putpixel((x, y), (a, g, b))
    same(run, "BMP, run lengths", d, 0, 0, ref)
    for name, im, kw in (("colour", s, {}), ("grey", s.convert("L"), {}),
                         ("palette", s.quantize(77), {}),
                         ("see-through", clear, {}),
                         ("packed", s.quantize(9),
                          {"compression": "tga_rle"}),
                         ("packed colour", s, {"compression": "tga_rle"}),
                         ("from the top", s, {"orientation": 1})):
        same(run, "TGA, " + name, encode(im, "TGA", **kw), 0.6, 1)
    for name, im in (("two colours", page), ("grey", s.convert("L")),
                     ("colour", s)):
        same(run, "PNM, " + name, encode(im, "PPM"), 0, 0)
    same(run, "PNM, written out", b"P3 # like so\n3 2\n15\n" +
         b"0 0 15  15 0 0  0 15 0\n15 15 15  7 7 7  0 0 0\n", 0, 0)
    same(run, "QOI", qoi(s), 0, 0, s)
    same(run, "QOI, see-through", qoi(clear), 0.6, 1, flat(clear))
    icon = clear.resize((64, 64))
    same(run, "icon with PNGs", encode(icon, "ICO", sizes=[
        (16, 16), (64, 64), (32, 32)]), 0.6, 1)
    same(run, "icon with BMPs", encode(icon, "ICO", sizes=[
        (16, 16), (48, 48)], bitmap_format="bmp"), 0.6, 1)
    # A photograph on its side is turned back.
    for turn in range(1, 9):
        ex = Image.Exif()
        ex[274] = turn
        d = encode(s, "JPEG", quality=95, subsampling=0, exif=ex)
        ref = ImageOps.exif_transpose(Image.open(io.BytesIO(d)))
        same(run, f"JPEG taken way up {turn}", d, 1, 6, ref.convert("RGB"))
    frames = [Image.new("RGBA", (60, 40), (0, 0, 0, 0)) for _ in range(5)]
    for i, f in enumerate(frames):
        ImageDraw.Draw(f).ellipse((i * 9, 4, i * 9 + 20, 30),
                                  fill=(250, 40 * i, 30, 255))
    for way in (0, 1, 2, 3):
        d = encode(frames[0], "GIF", save_all=True, append_images=frames[1:],
                   duration=[40, 50, 60, 70, 80], disposal=way)
        rc, out, err = run(d, "m")
        ref = Image.open(io.BytesIO(d))
        note, one = err.decode("latin-1"), 4 + 60 * 40 * 4
        ok = rc == 0 and len(out) == 4 + ref.n_frames * 2 * one
        for i in range(ref.n_frames * 2 if ok else 0):
            ref.seek(i % ref.n_frames)
            at = 4 + i * one
            ms = struct.unpack_from("<i", out, at)[0]
            m, x = differ(flat(Image.frombytes(
                "RGBA", (60, 40), out[at + 4:at + one], "raw", "BGRA")),
                flat(ref))
            if x or ms != ref.info["duration"]:
                ok, note = False, f"frame {i}: off by {x}, {ms} ms"
        check(ok, f"GIF that moves, cleared in way {way}", note)


def shrinking(run):
    s = scene(1200, 800)
    for kind, kw in (("PNG", {}), ("JPEG", {"quality": 95, "subsampling": 0}),
                     ("GIF", {})):
        d = encode(s.quantize(256) if kind == "GIF" else s, kind, **kw)
        for size in ((300, 200), (600, 100), (1, 1), (1200, 2)):
            got, note = ours(run, d, *size)
            ref = flat(Image.open(io.BytesIO(d))).resize(
                size, Image.Resampling.BOX)
            m, x = differ(got, ref) if got else (999, 999)
            check(m < 1 and x <= 6, f"{kind} from 1200 x 800 to {size}",
                  f"off by {m} and {x}: {note}")
    # In between, every pixel is worked out the long way: how much of each
    # one lies under it.
    small = scene(60, 40)
    d = encode(small, "PNG")
    for tw, th in ((43, 29), (59, 39), (17, 40), (60, 7)):
        got, note = ours(run, d, tw, th)

        def cover(n, t):
            return [[(i, min((i + 1) * t, (k + 1) * n) - max(i * t, k * n))
                     for i in range(k * n // t, -(-(k + 1) * n // t))]
                    for k in range(t)]
        ref = Image.new("RGB", (tw, th))
        xs, ys = cover(60, tw), cover(40, th)
        for y in range(th):
            for x in range(tw):
                t = [0, 0, 0]
                for sy, wy in ys[y]:
                    for sx, wx in xs[x]:
                        for c, v in enumerate(small.getpixel((sx, sy))):
                            t[c] += v * wx * wy
                ref.putpixel((x, y), tuple((v + 1200) // 2400 for v in t))
        m, x = differ(got, ref) if got else (999, 999)
        check(x <= 1, f"60 x 40 to {tw} x {th}, exactly", f"{m}, {x}: {note}")
    big = encode(scene(4000, 3000), "JPEG", quality=85)
    got, note = ours(run, big, 800, 600)
    check(got is not None and note[1] < 1 << 20,
          "twelve megapixels in under a megabyte", str(note))
    d = encode(s, "JPEG", quality=85)
    got, note = ours(run, d[:len(d) // 2])
    check(got is not None and got.getpixel((600, 50))[3] == 255 and
          got.getpixel((600, 780))[3] == 0 and note[0] == 1,
          "half a picture is the top half", str(note))


def compressed(run):
    text = b"".join(b"<p>line %d of the page</p>\n" % (i * 7919 % 1000)
                    for i in range(9000))
    noise = random.Random(3).randbytes(100000)

    def gz(d, level=6, **kw):
        c = zlib.compressobj(level, zlib.DEFLATED, 31, **kw)
        return c.compress(d) + c.flush()

    def ask(d, cap=1 << 20):
        rc, out, err = run(d, "z", cap)
        if rc:
            return -1, err
        return struct.unpack("<i", out[:4])[0], out[4:]

    raw = zlib.compressobj(6, zlib.DEFLATED, -15)
    raw = raw.compress(text) + raw.flush()
    named = bytearray(gz(text))
    named[3] = 4 | 8 | 16 | 2
    named[10:10] = b"\x03\x00abcname\0comment\0hh"
    for name, d, want in (
            ("gzip", gz(text), text), ("gzip, hardest", gz(text, 9), text),
            ("gzip, fastest", gz(text, 1), text),
            ("gzip, stored", gz(noise, 0), noise),
            ("gzip, fixed codes", gz(text, strategy=zlib.Z_FIXED), text),
            ("gzip, noise", gz(noise), noise), ("nothing", gz(b""), b""),
            ("gzip with a name and the rest", bytes(named), text),
            ("deflate", zlib.compress(text), text),
            ("deflate without its wrapping", raw, text)):
        r, out = ask(d)
        check(r == 1 and out == want, name, f"{r}, {out[-300:]!r}")
    d = gz(text)
    r, out = ask(d, 5000)
    check(r == 2 and out == text[:5000], "too big for the room", str(r))
    r, out = ask(d[:len(d) // 2])
    check(r == 0 and text.startswith(out) and len(out) > 1000,
          "half of one gives its first half", f"{r}, {len(out)}")
    r, out = ask(d[:-8] + bytes([d[-8] ^ 1]) + d[-7:])
    check(r == 0, "a wrong checksum", str(r))


def fuzz(run):
    s = scene(83, 61)

    def value(x, y):
        return [(x * 9 + y) & 3]

    jobs = [("f", encode(s, "PNG"), 5000),
            ("f", png(40, 30, 2, 3, 1, value, True,
                      chunk(b"PLTE", bytes(range(12)))), 8000),
            ("f", encode(s, "GIF"), 5000),
            ("f", encode(s, "JPEG", quality=80), 3000),
            ("f", encode(s, "JPEG", quality=80, progressive=True), 3000),
            ("f", encode(s.convert("CMYK"), "JPEG",
                         restart_marker_blocks=2), 3000),
            ("f", encode(s, "WEBP", quality=70), 3000),
            ("f", encode(s, "WEBP", lossless=True), 3000),
            ("f", encode(s.quantize(9).convert("RGBA"), "WEBP",
                         lossless=True), 3000),
            ("f", encode(Image.merge("RGBA", (*s.split(), s.convert("L"))),
                         "WEBP", quality=50), 3000),
            ("f", encode(s, "TIFF", compression="tiff_lzw"), 4000),
            ("f", encode(s.convert("1"), "TIFF", compression="group4"),
             4000),
            ("f", encode(s.convert("1"), "TIFF", compression="group3"),
             4000),
            ("f", encode(s.quantize(9), "BMP"), 4000),
            ("f", encode(s.quantize(9), "TGA", compression="tga_rle"), 4000),
            ("f", qoi(s), 4000),
            ("f", encode(s, "ICO", sizes=[(48, 48)], bitmap_format="bmp"),
             4000),
            ("f", encode(s.quantize(16), "GIF", save_all=True, append_images=[
                s.rotate(40 * i).quantize(16) for i in (1, 2)]), 3000),
            ("g", zlib.compress(bytes(run.src[:60000]), 9), 4000)]
    if len(sys.argv) > 1:
        jobs = [(a, b, c * int(sys.argv[1])) for a, b, c in jobs]
    seeds = [random.randrange(1 << 30) for _ in jobs]
    with ThreadPoolExecutor(os.cpu_count() or 2) as pool:
        done = list(pool.map(lambda j: run(j[0][1], j[0][0], j[1], j[0][2]),
                             zip(jobs, seeds)))
    names = ("PNG", "interlaced PNG", "GIF", "JPEG", "progressive JPEG",
             "print JPEG", "WebP", "lossless WebP", "few-coloured WebP",
             "see-through WebP", "LZW TIFF", "fax", "older fax", "BMP", "TGA",
             "QOI", "icon", "moving GIF", "zlib")
    for (_, _, n), seed, name, (rc, o, e) in zip(jobs, seeds, names, done):
        check(rc == 0 and o.endswith(b"ok\n"),
              f"{n} damaged ones, {name}, seed {seed}",
              (o[-200:] + e).decode("latin-1"))


class Built:
    def __init__(self, tmp):
        self.exe = os.path.join(tmp, "h")
        k = ROOT + "/kernel/"
        with open(k + "picture.c", "rb") as f:
            self.src = f.read()
        with open(tmp + "/h.c", "w") as f:
            f.write(HARNESS)
        r = subprocess.run(
            ["gcc", "-m32", "-std=gnu11", "-O2", "-g", "-fno-builtin", "-w",
             "-fsanitize=address,undefined", "-fno-strict-aliasing",
             "-fno-sanitize-recover=undefined", "-I", k, tmp + "/h.c",
             *(k + n + ".c" for n in ("picture", "picmore", "webp", "unpack",
                                      "inflate", "svg", "vec", "glyph",
                                      "glyphs")), "-o", self.exe],
            capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stderr[-3000:])

    def __call__(self, data, *args):
        r = subprocess.run([self.exe, *map(str, args)], input=data,
                           capture_output=True)
        return r.returncode, r.stdout, r.stderr


def main():
    with tempfile.TemporaryDirectory() as tmp:
        run = Built(tmp)
        compressed(run)
        pictures(run)
        the_rest(run)
        shrinking(run)
        fuzz(run)
    print("DONE" if not fails else f"{RED}{fails} FAILED{OFF}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
