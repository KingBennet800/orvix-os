#!/usr/bin/env python3
"""Broken application files, as kernel/opk.c takes them apart.

Orvix only opens a file that is exactly what its own list says, so none of
this should ever come up. It is here for the day that the list is wrong.

Compiles opk.c and inflate.c for this computer with the address and undefined
behaviour sanitizers. The applications in apps/built go through it first, and
then a lot of files with something wrong with them: each has to be refused,
or be handed on with everything inside the memory that it says. Needs
gcc-multilib.

  tools/opk-test.py [how many]
"""
import glob
import os
import random
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GREEN, RED, OFF = "\033[32m", "\033[31m", "\033[0m"
API, SIZE, BSS, ENTRY, CODE, FIXED, HEAP, NREL = range(8)

HARNESS = r"""
#include "gui.h"
#include "proc.h"
#include "store.h"
int read(int, void *, unsigned);
int dprintf(int, const char *, ...);
int printf(const char *, ...);
void *malloc(unsigned);
void free(void *);
void abort(void);

static int live;
static u32 had;
void *big_alloc(u32 n) { live++; had = n; return malloc(n); }
void big_free(void *p, u32 n) { if (n != had) abort(); live--; free(p); }

void *kmalloc(size_t n) { live++; return malloc(n); }
void kfree(void *p) { if (p) live--; free(p); }

/* Every byte that it is about to be believed about. */
static u32 sum;
const char *proc_start(const struct prog *p, int id)
{
	u32 i, end = p->size + p->bss;

	for (i = 0; i < p->size; i++) sum += p->image[i];
	for (i = 0; i < p->nrel; i++) {
		u32 at;
		memcpy(&at, p->rel + i * 4, 4);
		if (at > p->size - 4)
			{ dprintf(2, "a place outside\n"); abort(); }
	}
	if (id != 7 || end < p->size || end > 8u << 20 || p->heap > 8u << 20 ||
	    p->entry >= p->code || p->code > p->fixed || p->fixed > p->size)
		{ dprintf(2, "believed\n"); abort(); }
	return NULL;
}

static int all(void *b, u32 n)
{
	u8 *p = b;
	while (n) { int k = read(0, p, n); if (k <= 0) return 0; p += k; n -= k; }
	return 1;
}

int main(void)
{
	static const struct store_app a = { .name = "x", .title = "X" };
	u32 n;
	while (all(&n, 4)) {
		u8 *d = malloc(n);		/* exactly, so that one more shows */
		const char *bad;
		if (!all(d, n)) return 2;
		bad = opk_run(d, n, &a, 7);
		printf("%s\n", bad ? bad : "runs");
		if (live) { dprintf(2, "never given back\n"); abort(); }
		free(d);
	}
	return 0;
}
"""


def report(ok, what, note=""):
    print(f"  {GREEN if ok else RED}{'pass' if ok else 'FAIL'}{OFF} {what}")
    if not ok:
        print("       | " + str(note)[-2000:].replace("\n", "\n       | "))
    return ok


def number(at, value):
    """One of the eight numbers at the front, made into another."""
    def spoil(d):
        d = bytearray(d)
        was, = struct.unpack_from("<I", d, 4 + at * 4)
        struct.pack_into("<I", d, 4 + at * 4,
                         (value(was) if callable(value) else value)
                         & 0xffffffff)
        return bytes(d)
    return spoil


def inside(change):
    return lambda d: d[:36] + zlib.compress(change(zlib.decompress(d[36:])))


WRONG = {
    "nothing at all": lambda d: b"",
    "a beginning": lambda d: d[:35],
    "nothing after the numbers": lambda d: d[:36],
    "cut short": lambda d: d[:len(d) * 2 // 3],
    "the last byte gone": lambda d: d[:-5],
    "another kind of file": lambda d: b"\x7fELF" + d[4:],
    "called an old one": lambda d: b"OPK2" + d[4:],
    "from a later Orvix": number(API, 99),
    "from before 2.0": number(API, 1),
    "it says it is larger": number(SIZE, lambda v: v + 4096),
    "it says it is smaller": number(SIZE, lambda v: v - 4),
    "4 GB of image": number(SIZE, 0xfffff000),
    "4 GB beside it": number(BSS, 0xfffff000),
    "sizes that go round": number(BSS, lambda v: 0x80000000),
    "a billion places": number(NREL, 0x40000000),
    "a few places more": number(NREL, lambda v: v + 1),
    "starts outside": number(ENTRY, 0x100000),
    "code over the end": number(CODE, 0x7ff000),
    "code that is not in pages": number(CODE, lambda v: v + 1),
    "constants before code": number(FIXED, 0),
    "no memory of its own": number(HEAP, 0),
    "all memory of its own": number(HEAP, 0xffffffff),
    "places outside the image": inside(lambda b: b"\xf0\xff\xff\xff" + b[4:]),
    "a place on the edge": lambda d: inside(
        lambda b: d[8:12] + b[4:])(d),
    "more inside than it says": inside(lambda b: b + b"more"),
    "a lot more inside": inside(lambda b: b + bytes(9 << 20)),
    "less inside than it says": inside(lambda b: b[:-4]),
}


def main():
    lots = int(sys.argv[1]) if len(sys.argv) > 1 else 4000
    seed = int(os.environ.get("SEED", random.randrange(1 << 30)))
    rnd = random.Random(seed)
    good = {}
    for f in sorted(glob.glob(ROOT + "/apps/built/*.opk")):
        with open(f, "rb") as h:
            good[os.path.basename(f)] = h.read()
    new = min((d for d in good.values() if d[:4] == b"OPK3"), key=len)
    # A small one in the new kind, to be quick: an old one, packed.
    old = min((d for d in good.values() if d[:4] == b"OPK2"), key=len)
    small = b"OPK3" + old[4:36] + zlib.compress(old[36:], 9)

    with tempfile.TemporaryDirectory() as work:
        with open(work + "/main.c", "w") as f:
            f.write(HARNESS)
        subprocess.run(
            ["gcc", "-m32", "-O1", "-g", "-w", "-fno-builtin", "-nostdinc",
             "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-I" + ROOT + "/kernel/include", "-I" + ROOT + "/kernel",
             "-o", work + "/t", work + "/main.c", ROOT + "/kernel/opk.c",
             ROOT + "/kernel/inflate.c"], check=True)

        def ask(files):
            r = subprocess.run(
                [work + "/t"], capture_output=True, timeout=600,
                input=b"".join(struct.pack("<I", len(d)) + d for d in files),
                env={"ASAN_OPTIONS": "allocator_may_return_null=1"})
            return r.returncode, r.stdout.decode().splitlines(), \
                r.stderr.decode()

        rc, said, err = ask(good.values())
        ok = report(rc == 0 and said == ["runs"] * len(good),
                    f"the {len(good)} in the App Store", f"{said} {err}")
        rc, said, err = ask([small])
        ok &= report(said == ["runs"], "an old one made into a new one",
                     f"{said} {err}")
        for kind, d in (("", small), (", and large", new)):
            rc, said, err = ask([f(d) for f in WRONG.values()])
            for what, s in zip(WRONG, said + ["stopped"] * len(WRONG)):
                if s in ("runs", "stopped"):
                    ok &= report(False, what + kind, s)
            ok &= report(rc == 0, f"{len(WRONG)} files with something wrong"
                         + kind, err)

        def spoil(d):
            d = bytearray(d)
            if rnd.random() < .25:          # all the way through
                b = bytearray(zlib.decompress(small[36:]))
                for _ in range(rnd.randrange(1, 9)):
                    b[rnd.randrange(len(b))] = rnd.randrange(256)
                return bytes(d[:36]) + zlib.compress(bytes(b), 1)
            for _ in range(rnd.choice((1, 1, 2, 5, 40))):
                if rnd.random() < .3:
                    struct.pack_into("<I", d, 4 + rnd.randrange(8) * 4,
                                     rnd.choice((0, 1, 4095, 4096, 0x7fffffff,
                                                 0x80000000, 0xffffffff,
                                                 rnd.getrandbits(32),
                                                 rnd.getrandbits(16) & ~4095)))
                else:
                    d[rnd.randrange(len(d))] = rnd.randrange(256)
            return bytes(d[:rnd.randrange(len(d))] if rnd.random() < .1
                         else d)

        rc, said, err = ask([spoil(rnd.choice((small, small, old)))
                             for _ in range(lots)])
        ok &= report(rc == 0 and len(said) == lots,
                     f"{lots} spoilt at random (SEED={seed})", err)
    print("DONE" if ok else f"{RED}FAILURES{OFF}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
