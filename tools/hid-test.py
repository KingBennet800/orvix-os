#!/usr/bin/env python3
"""USB devices that describe themselves, read outside the machine.

Compiles kernel/usbhid.c for this computer with the address and undefined
behaviour sanitizers, then shows it the descriptors and reports of a few
devices, and a lot of damaged ones: a descriptor is whatever the thing in
the socket says it is.

Needs gcc-multilib.
"""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GREEN, RED, OFF = "\033[32m", "\033[31m", "\033[0m"

HARNESS = r"""
#include "orvix.h"
int printf(const char *, ...);
void *malloc(unsigned);
void free(void *);

static int show;
void xhci_poll(void) {}
void ehci_poll(void) {}
void uhci_poll(void) {}
void kbd_inject(int k) { if (show) printf("key %d\n", k); }
void kbd_raw_inject(u8 c) { (void)c; }
int kbd_caps(void) { return 0; }
void kbd_logo(int down) { if (show) printf("logo %d\n", down); }
void kbd_logo_off(void) { if (show) printf("other\n"); }
void mouse_place(int x, int y, u8 b, int w)
{
	if (x < 0 || x > 65535 || y < 0 || y > 65535) printf("OUT %d %d\n", x, y);
	if (show) printf("at %d %d %d %d\n", x, y, b, w);
}
void mouse_inject(int x, int y, u8 b, int w)
{
	if (show) printf("by %d %d %d %d\n", x, y, b, w);
}

/* Exactly as big as it is, so that one byte too far is seen. */
static u8 *dup(const u8 *p, int n)
{
	u8 *q = malloc(n ? n : 1);
	for (int i = 0; i < n; i++) q[i] = p[i];
	return q;
}
static void one(const u8 *d, int dn, const u8 *r, int rn)
{
	u8 *a = dup(d, dn), *b = dup(r, rn);
	int what = usbhid_describe(3, a, dn);
	if (show) printf("is %d\n", what);
	if (what) usbhid_report(3, what, b, rn);
	free(a); free(b);
}
static u32 seed = 1;
static u32 rnd(void) { seed = seed * 1103515245 + 12345; return seed >> 8; }

DATA
int main(void)
{
	show = 1;
	CALLS
	show = 2;
	printf("keys\n");		/* the Windows key, by itself; with E */
	for (int i = 0; i < 5; i++) {
		static const u8 keys[5][8] = {
			{ 8 }, { 0 }, { 8 }, { 8, 0, 8 }, { 0 } };
		u8 *b = dup(keys[i], 8);
		usbhid_report(5, 1, b, 8);
		free(b);
	}
	printf("done\n");
	show = 0;
	for (int t = 0; t < 400000; t++) {
		int k = rnd() % N, n = lens[k];
		u8 d[256], r[16];
		for (int i = 0; i < n; i++) d[i] = descs[k][i];
		for (int i = rnd() % 6; i >= 0; i--) d[rnd() % n] = (u8)rnd();
		if (rnd() % 4 == 0) n = rnd() % (n + 1);
		for (int i = 0; i < 16; i++) r[i] = (u8)rnd();
		one(d, n, r, 1 + rnd() % 16);
	}
	printf("end\n");
	return 0;
}
"""

# What QEMU's usb-tablet says, which is what UTM's touch screen is.
TABLET = bytes.fromhex(
    "05010902a1010901a100050919012903150025019503750181029501750581010501"
    "09300931150026ff7f350046ff7f751095028102050109381581257f350045007508"
    "95018106c0c0")
# A mouse with no boot protocol: report 2, five buttons, 12-bit movement.
MOUSE = bytes.fromhex(
    "05010902a10185020901a1000509190129051500250195057501810295017503810"
    "10501160 1f826ff07750c950209300931 8106 1581257f7508950109388106c0c0"
    .replace(" ", ""))
# A touch screen: a tip switch, not a button, and a 0..4095 range.
TOUCH = bytes.fromhex(
    "050d0904a1010922a102094215002501750195018102950781030501093026ff0f"
    "751095018102093126ff0f8102c0c0")
KEYBOARD = bytes.fromhex(
    "05010906a101050719e029e71500250175019508810295017508810195067508150"
    "0256505071900296581 00c0".replace(" ", ""))

CASES = [
    ("tablet, top left", TABLET, "000000000000", ["is 3", "at 0 0 0 0"]),
    ("tablet, bottom right", TABLET, "01ff7fff7f00", ["is 3",
                                                     "at 65535 65535 1 0"]),
    ("tablet, wheel", TABLET, "020040000 0ff".replace(" ", ""),
     ["is 3", "at 32768 0 2 -1"]),
    ("tablet, past its range", TABLET, "00ffffffff00",
     ["is 3", "at 65535 65535 0 0"]),
    ("tablet, cut short", TABLET, "000040", ["is 3"]),
    ("mouse with a report number", MOUSE, "0201ff0f0001",
     ["is 2", "by -1 0 1 1"]),
    ("mouse, some other report", MOUSE, "0101ff0f0001", ["is 2"]),
    ("touch screen", TOUCH, "01ff0f0000", ["is 3", "at 65535 0 1 0"]),
    ("keyboard is not a pointer", KEYBOARD, "0000040000000000", ["is 0"]),
    ("nothing at all", b"\0", "00", ["is 0"]),
]


def main():
    uniq = [TABLET, MOUSE, TOUCH, KEYBOARD]
    arr = lambda b: ",".join(map(str, b))
    data = ""
    calls = ""
    for i, d in enumerate(uniq):
        data += f"static const u8 d{i}[] = {{{arr(d)}}};\n"
    data += "#define N %d\n" % len(uniq)
    data += "static const u8 *descs[] = {%s};\n" % ",".join(
        f"d{i}" for i in range(len(uniq)))
    data += "static const int lens[] = {%s};\n" % ",".join(
        str(len(d)) for d in uniq)
    for i, (_, d, r, _) in enumerate(CASES):
        r = bytes.fromhex(r)
        data += f"static const u8 c{i}[] = {{{arr(d)}}};\n"
        data += f"static const u8 r{i}[] = {{{arr(r)}}};\n"
        calls += (f'printf("case\\n"); one(c{i}, sizeof(c{i}), r{i}, '
                  f"sizeof(r{i}));\n")
    with tempfile.TemporaryDirectory() as tmp:
        src = os.path.join(tmp, "t.c")
        exe = os.path.join(tmp, "t")
        with open(src, "w") as f:
            f.write(HARNESS.replace("DATA", data).replace("CALLS", calls))
        subprocess.run(
            ["gcc", "-m32", "-g", "-O1", "-w", "-fno-builtin",
             "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-I" + os.path.join(ROOT, "kernel/include"), src,
             os.path.join(ROOT, "kernel/usbhid.c"), "-o", exe], check=True)
        r = subprocess.run([exe], capture_output=True, text=True)
    fails = 0

    def check(name, ok, why=""):
        nonlocal fails
        fails += not ok
        print("  %s%s%s %s%s" % (GREEN if ok else RED,
                                 "pass" if ok else "FAIL", OFF, name,
                                 "" if ok else "\n       " + why))

    got = [c.strip().split("\n") for c in r.stdout.split("case\n")[1:]]
    if got:
        tail = got[-1]
        got[-1] = [x for x in tail if x[:2] in ("is", "at", "by")]
    for i, (name, _, _, want) in enumerate(CASES):
        have = got[i] if i < len(got) else ["nothing"]
        check(name, have == want, f"{have}, not {want}")
    said = r.stdout.partition("keys\n")[2].partition("done\n")[0].split("\n")
    want = ["logo 1", "logo 0", "logo 1", "key 101", "other", "logo 0"]
    check("the Windows key, by itself and with another", said[:-1] == want,
          f"{said}, not {want}")
    check("400,000 damaged ones", r.returncode == 0 and "OUT" not in r.stdout
          and r.stdout.endswith("end\n"), (r.stderr or r.stdout)[-1500:])
    print("DONE" if not fails else f"{RED}FAILURES: {fails}{OFF}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
