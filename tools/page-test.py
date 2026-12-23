#!/usr/bin/env python3
"""Web pages and package files, read outside the machine.

Compiles kernel/html.c, the URL half of kernel/http.c and the reading half
of kernel/opk.c for this computer, with the address and undefined
behaviour sanitizers, and stands in for the desktop. Then it checks where
things land on a page, that the right things are escaped, and that no
amount of damage to a page or a package makes any of it read or write
where it should not.

  tools/page-test.py            everything
  tools/page-test.py FILE.html  how a page comes out, in text

Needs gcc-multilib.
"""
import glob
import os
import random
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GREEN, RED, OFF = "\033[32m", "\033[31m", "\033[0m"

HARNESS = r"""
#include "gui.h"
#include "net.h"
#include "html.h"
#include "opk.h"

/* The C library, declared by hand: its headers and the kernel's clash. */
int printf(const char *, ...);
int read(int, void *, unsigned);
void *calloc(unsigned, unsigned);
void *malloc(unsigned);
void free(void *);
void exit(int);

u32 theme[TH_COUNT];
int fb_char_wf(char c, int f)
{
	/* Text faces are not all one width, so neither is this. */
	return f == FONT_MONO ? 8 : c == ' ' ? 4 : c == 'i' ? 3 :
	       7 + (f == FONT_TITLE) * 4;
}
int fb_font_line(int f) { return f == FONT_TITLE ? 26 : 19; }
int fb_font_ascent(int f) { return f == FONT_TITLE ? 20 : 14; }
int fb_text_wf(const char *s, int f)
{
	int w = 0;
	while (*s) w += fb_char_wf(*s++, f);
	return w;
}
static int sum;				/* so that text drawn is text read */
void fb_text_f(int x, int y, const char *s, int f, u32 c) { while (*s) sum += *s++; }
void ui_text_fit(int x, int y, int w, const char *s, int f, u32 c) { while (*s) sum += *s++; }
void ui_button(int x, int y, int w, int h, const char *s, int p, int e, int t) { while (*s) sum += *s++; }
void fb_fill(int x, int y, int w, int h, u32 c) {}
void fb_fill_alpha(int x, int y, int w, int h, u32 c, u8 a) {}
void fb_round_rect_aa(int x, int y, int w, int h, int r, u32 c, u8 a) {}
void fb_round_frame_aa(int x, int y, int w, int h, int r, u32 c, u8 a, int t) {}
void fb_circle(int x, int y, int r, u32 c, u8 a) {}
void fb_line(int a, int b, int c, int d, int t, u32 k, u8 l) {}

static u8 *in;
static u32 in_n;

static void load(void)
{
	u8 *b = malloc(1 << 21);
	int k;
	while ((k = read(0, b + in_n, (1 << 21) - in_n)) > 0) in_n += k;
	/* Exactly as big as what is in it, so one byte too far is seen. */
	in = malloc(in_n ? in_n : 1);
	memcpy(in, b, in_n);
	free(b);
}

static void dump(struct doc *d)
{
	int i, j;
	printf("T|%s\n", d->title);
	for (i = 0; i < d->nbox; i++) {
		struct box *b = &d->box[i];
		printf("%d|%d|%d|%d|%d|%d|%d|", b->kind, b->x, b->y, b->w, b->h, b->font, b->foc);
		if (b->kind == 0 || b->kind == 5)
			for (j = 0; j < b->n; j++)
				printf("%c", b->s[j] == 1 ? '~' : b->s[j]);
		else if (b->kind == 6)
			for (const char *v = ((struct field *)b->s)->label ? ((struct field *)b->s)->label : ((struct field *)b->s)->value; *v; v++)
				printf("%c", *v < ' ' ? '~' : *v);
		printf("\n");
	}
	printf("H|%d|%d|%d\n", d->height, d->full, d->odd);
}

static void page(const u8 *p, u32 n, u32 cap, int width, int plain, int show)
{
	static struct doc d;
	void *mem = malloc(cap);
	char a[URL_MAX], out[2048];
	struct field *f;
	struct node *k;
	int i;

	doc_parse(&d, mem, cap, (const char *)p, n, plain, "");
	doc_layout(&d, width);
	if (show) dump(&d);
	for (i = 0; i < d.nbox; i++) {
		struct box *b = &d.box[i];
		if (b->kind == 0 && b->n > 240) { printf("long box\n"); exit(3); }
		/* Narrower than this, a table can simply have too many columns. */
		if (width >= 500 && b->x + b->w > width + 260) { printf("box %d at %d wide %d is off the page\n", i, b->x, b->w); if (!d.full) exit(3); }
	}
	doc_draw(&d, 10, 40, 500, 0, 1, 2, 1);
	doc_draw(&d, 10, 40, 500, d.height / 2, 3, 0, 0);
	doc_hit(&d, 50, 50);
	doc_anchor(&d, "x");
	for (k = d.focs, i = 0; k && i < 50; k = k->next_foc, i++)
		doc_attr(k, "href", a, sizeof(a));
	for (f = d.fields, i = 0; f && i < 50; f = f->next, i++) {
		doc_pick(&d, f, 1);
		doc_submit(&d, f, a, sizeof(a), out, i % 2 ? 60 : sizeof(out));
		if (show) printf("F|%d|%s|%s\n", f->kind, a, out);
		doc_reset(&d, f);
	}
	doc_layout(&d, width / 2);
	doc_draw(&d, 10, 40, 500, 0, 1, 2, 1);
	free(mem);
}

static u32 seed;
static u32 rnd(void) { seed = seed * 1103515245 + 12345; return seed >> 8; }

int main(int argc, char **argv)
{
	int rounds, r;
	static struct opk o;

	load();
	if (argv[1][0] == 'p') {
		page(in, in_n, 4 << 20, atoi(argv[2]), argc > 3, 1);
	} else if (argv[1][0] == 'o') {
		const char *bad = opk_read(in, in_n, &o);
		printf("%s\n", bad ? bad : "ok");
	} else if (argv[1][0] == 'u') {
		static struct url u;
		char out[URL_MAX];
		char *s = malloc(in_n + 1), *t;
		memcpy(s, in, in_n); s[in_n] = 0;
		t = strchr(s, '\n'); *t++ = 0;
		url_join(s, t, out, sizeof(out));
		if (url_parse(out, &u))
			printf("%s %s|%d|%d|%s", out, u.host, u.port, u.https, u.path);
		else
			printf("%s no", out);
	} else {				/* fuzz: f or g, seed, rounds */
		seed = atoi(argv[2]);
		rounds = atoi(argv[3]);
		for (r = 0; r < rounds; r++) {
			u32 n = in_n, i, k = rnd() % 12;
			u8 *m = malloc(in_n + 4000);
			memcpy(m, in, in_n);
			for (i = 0; i < k && n > 8; i++) {
				u32 at = rnd() % n, len = rnd() % 60, to = rnd() % n;
				if (len > n - at) len = n - at;
				switch (rnd() % 5) {
				case 0: m[at] = rnd(); break;
				case 1: m[at] = "<>\"'=&/ #;\0"[rnd() % 11]; break;
				case 2: memmove(m + at, m + at + len, n - at - len); n -= len; break;
				case 3: if (n + len < in_n + 4000) { memmove(m + to + len, m + to, n - to); n += len; } break;
				case 4: if (rnd() % 6 == 0) n = at + 1; break;
				}
			}
			u8 *x = malloc(n);		/* again exactly */
			memcpy(x, m, n);
			if (argv[1][0] == 'g') {
				if (n > 40) {	/* a right hash, or it stops there */
					x[0] = 'O'; x[1] = 'P'; x[2] = 'K'; x[3] = '1';
					memcpy(x + 4, &n, 4);
					sha_of(32, x + 40, n - 40, x + 8);
				}
				opk_read(x, n, &o);
			} else {
				page(x, n, r % 3 ? 1 << 20 : 4096 + rnd() % 60000,
				     60 + rnd() % 900, r % 11 == 0, 0);
			}
			free(x);
			free(m);
		}
		printf("ok\n");
	}
	return 0;
}
"""

SAMPLE = """<!DOCTYPE html><title>T</title><h1>One &amp; two</h1><p id=x>Some <b>bold</b>
<a href="/a?b=1&amp;c=2">link one</a>, caf&eacute; \u00e9 \u65e5\u672c \u201cq\u201d<br>next<ul><li>a<li>b<ol start=3><li>c</ol></ul>
<table border=1><caption>cap</caption><tr><th>H1<th>H2<tr><td rowspan=2>x<td>y<table><tr><td>in<td colspan=9>ner</table><tr><td>z</table>
<form action=/go><input name=q value="a b&amp;c"><input type=checkbox name=k checked><input type=radio name=r value=1><input type=radio name=r value=2 checked>
<select name=s><option value=1>one<optgroup><option selected>two</optgroup></select><textarea name=t>x
y</textarea><input type=hidden name=h value="&lt;"><button name=b value=v>Go <i>now</i></button></form>
<pre>a\tb
  c</pre><blockquote><p>q</blockquote><img src=i alt="pic"><a href=j><img src=k></a><img width=40 height=1><hr>
<script>if (a < b) document.write("<p>no")</script><style>p{}</style><svg><p>no</p></svg><iframe src=/f></iframe><center>mid</center><p hidden>no<p align=right>r"""

fails = 0


def check(ok, what, note=""):
    global fails
    fails += not ok
    print("  %s%s%s %s" % (GREEN if ok else RED, "pass" if ok else "FAIL",
                           OFF, what), flush=True)
    if not ok:
        print("       | " + note.strip().replace("\n", "\n       | ")[-3000:])


class Built:
    def __init__(self, tmp):
        src = os.path.join(tmp, "h.c")
        self.exe = os.path.join(tmp, "h")
        with open(src, "w") as f:
            f.write(HARNESS)
        k = ROOT + "/kernel/"
        flags = ["-m32", "-std=gnu11", "-O1", "-g", "-fno-builtin", "-w",
                 "-fsanitize=address,undefined", "-fno-strict-aliasing",
                 "-fno-sanitize-recover=undefined", "-I", k,
                 "-ffunction-sections", "-fdata-sections", "-no-pie"]
        # The kernel's own copies of what the C library also has stay
        # private to the files that need them.
        r = subprocess.run(
            ["gcc", *flags, src, k + "html.c", k + "http.c", k + "opk.c",
             k + "crypto.c", os.path.join(tmp, "s.c"), "-o", self.exe,
             "-Wl,--gc-sections", "-Wl,--unresolved-symbols=ignore-all"],
            capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stderr[-3000:])

    def __call__(self, data, *args):
        r = subprocess.run([self.exe, *map(str, args)], input=data,
                           capture_output=True,
                           env={"ASAN_OPTIONS": "detect_leaks=0"})
        return r.returncode, r.stdout.decode("latin-1"), \
            r.stderr.decode("latin-1")


def boxes(run, html, width=600, *more):
    rc, out, err = run(html.encode(), "p", width, *more)
    if rc:
        return None, [], out + err
    b, forms = [], []
    for line in out.splitlines():
        p = line.split("|")
        if p[0] == "F":
            forms.append(line.split("|", 3)[1:])
        elif p[0] not in "TH":
            b.append([*map(int, p[:7]), line.split("|", 7)[7]])
    return b, forms, out


def layout(run):
    def text(b):
        return [x[7] for x in b if x[0] == 0]

    b, _, out = boxes(run, "<p>one two <b>three</b> four")
    check(text(b) == ["one two", "three", "four"], "words join up", out)
    b, _, out = boxes(run, "<p>" + "word " * 60, 300)
    check(len(b) > 4 and all(x[1] + x[3] <= 300 for x in b),
          "lines break inside the page", out)
    b, _, out = boxes(run, "<p>" + "x" * 500, 300)
    check(len(b) > 10 and all(x[1] + x[3] <= 300 for x in b),
          "so does a word that is too long", out)
    b, _, out = boxes(run, "<p>caf&eacute; \u201cna\u00efve\u201d &#8212; "
                           "\u65e5\u672c\u8a9e &lt;b&gt; &copy; &nbsp;&bogus;")
    check(text(b) == ['cafe "naive" -- ? <b> (c) ~&bogus;'],
          "letters it has not got", out)
    b, _, out = boxes(run, "a<script>x<p></script>b<style>c</style><!-- d "
                           "<p> -->e<svg><text>f</text></svg>"
                           "<p hidden>g</p><p style='display: none'>h</p>")
    check("".join(text(b)) == "abe", "what is not for reading", out)
    b, _, out = boxes(run, "<table><tr><td>a<td>b<tr><td>c<td>d</table>")
    p = {x[7]: x for x in b}
    check(p["a"][2] == p["b"][2] < p["c"][2] == p["d"][2] and
          p["a"][1] == p["c"][1] < p["b"][1] == p["d"][1],
          "a table is a grid", out)
    b, _, out = boxes(run, "<table><tr><td rowspan=2>a<td>b<tr><td>c</table>")
    p = {x[7]: x for x in b}
    check(p["b"][1] == p["c"][1] > p["a"][1], "with cells two rows tall", out)
    b, _, out = boxes(run, "<table><tr>" + "<td>word word" * 12 + "</table>",
                      400)
    check(all(x[1] + x[3] <= 440 for x in b), "squeezed when it has to be",
          out)
    b, _, out = boxes(run, "<ol start=9><li>a<li>b</ol>")
    check(text(b) == ["9.", "a", "10.", "b"] and b[0][2] == b[1][2],
          "numbers beside their lines", out)
    b, _, out = boxes(run, "<pre>a  b\n\n c &amp; &lt;</pre>")
    check([x[7] for x in b if x[0] == 0] == ["a  b", " c & <"],
          "spaces kept where they count", out)
    b, _, out = boxes(run, "a &amp; <b>\nb", 600, "plain")
    check(text(b) == ["a &amp; <b>", "b"], "plain text is plain", out)
    _, forms, out = boxes(run, SAMPLE)
    want = "q=a+b%26c&k=on&r=2&s=two&t=x%0Ay&h=%3C&b=v"
    # The harness changes each field before it sends, so look for the
    # button: it comes last and changes nothing.
    check(forms and forms[-1][1] == "/go" and
          sorted(forms[-1][2].split("&"))[-1].startswith("t=") and
          "h=%3C" in forms[-1][2] and "q=a+b%26c" in forms[-1][2] and
          "b=v" in forms[-1][2], f"a form's answers, like {want}", out)


def urls(run):
    for base, ref, want in (
            ("http://a.b/c/d?e", "f", "http://a.b/c/f a.b|80|0|/c/f"),
            ("http://a.b/c/d", "/f/../g", "http://a.b/g a.b|80|0|/g"),
            ("https://a.b/c/d", "../../../x", "https://a.b/x a.b|443|1|/x"),
            ("https://a.b:99/c", "?q=1", "https://a.b:99/c?q=1 "
             "a.b|99|1|/c?q=1"),
            ("https://a.b/c", "//x.y/z", "https://x.y/z x.y|443|1|/z"),
            ("https://A.B", "#top", "https://a.b/#top a.b|443|1|/"),
            ("http://a/", "HTTP://EXAMPLE.com", "HTTP://EXAMPLE.com "
             "example.com|80|0|/"),
            ("http://a/", "javascript:x()", "javascript:x() no"),
            ("http://a/", "http://good@evil/", "http://good@evil/ no"),
            ("http://a/", "http://a:0/", "http://a:0/ no"),
            ("http://a/", "x y\r\nHost: b", "http://a/x y\r\nHost: b "
             "a|80|0|/x%20y%0D%0AHost:%20b")):
        rc, out, err = run((base + "\n" + ref).encode(), "u")
        check(rc == 0 and out == want, f"{base} + {ref!r}", out + err)


def packages(run, tmp):
    made = []
    for d in sorted(glob.glob(ROOT + "/sdk/examples/*/")):
        out = os.path.join(tmp, os.path.basename(d[:-1]) + ".opk")
        r = subprocess.run([sys.executable, ROOT + "/tools/mkpkg.py", d, "-o",
                            out], capture_output=True, text=True)
        check(r.returncode == 0 and not r.stderr, "builds " +
              os.path.basename(out), r.stdout + r.stderr)
        with open(out, "rb") as f:
            made.append(f.read())
        rc, o, e = run(made[-1], "o")
        check(rc == 0 and o == "ok\n", "and reads back", o + e)
    d = made[0]
    for what, bad in (("one bit wrong", d[:300] + bytes([d[300] ^ 1]) +
                       d[301:]), ("cut short", d[:-4]), ("empty", b""),
                      ("too long", d + b"\0" * 4)):
        rc, o, e = run(bad, "o")
        check(rc == 0 and o != "ok\n", "refuses one that is " + what, o + e)
    return made


def fuzz(run, made):
    jobs = [("f", SAMPLE.encode(), 4000)] * 4 + \
           [("g", d, 20000) for d in made]
    seeds = [random.randrange(1 << 30) for _ in jobs]
    with ThreadPoolExecutor(os.cpu_count() or 2) as pool:
        done = list(pool.map(lambda j: run(j[0][1], j[0][0], j[1], j[0][2]),
                             zip(jobs, seeds)))
    for (kind, _, n), seed, (rc, o, e) in zip(jobs, seeds, done):
        check(rc == 0 and o.endswith("ok\n"), "%d damaged %s, seed %d" %
              (n, "pages" if kind == "f" else "packages", seed), o + e)
    for what, page in (
            ("very deep", b"<div>" * 100000), ("tables in tables",
             b"<table><tr><td>" * 5000), ("one tag", b"<a " + b"x=y " * 99999),
            ("wide", b"<table><tr>" + b"<td>x" * 50000), ("zeros",
             b"\0" * 300000), ("ampersands", b"&" * 300000),
            ("never closed", b"<!--" * 50000 + b"<script>" * 9)):
        rc, o, e = run(page, "p", 600)
        check(rc == 0, "a page that is " + what, (o + e)[-1500:])


def main():
    with tempfile.TemporaryDirectory() as tmp:
        # string.c and printf.c under their own names would replace the C
        # library's for the sanitizer too, so only what it lacks is taken,
        # and the rest renamed.
        with open(ROOT + "/kernel/string.c") as f:
            keep = f.read()
        for name in ("memset", "memcpy", "memmove", "memcmp", "strlen",
                     "strcmp", "strncmp", "strcasecmp", "strcpy", "strncpy",
                     "strchr", "atoi"):
            keep = keep.replace(name + "(", "k_" + name + "(")
        with open(os.path.join(tmp, "s.c"), "w") as f:
            f.write(keep.replace('#include "include/orvix.h"',
                                 '#include "include/orvix.h"\n'
                                 'int cpu_has_tsc(void) { return 0; }\n'
                                 'int cpu_has_rdrand(void) { return 0; }'))
        run = Built(tmp)
        if len(sys.argv) > 1:
            with open(sys.argv[1], "rb") as f:
                rc, out, err = run(f.read(), "p", 700)
            print(out + err)
            return rc
        layout(run)
        urls(run)
        fuzz(run, packages(run, tmp))
    print("DONE" if not fails else f"{RED}{fails} FAILED{OFF}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
