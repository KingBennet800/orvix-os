#!/usr/bin/env python3
"""A laptop's battery, read outside the machine.

Compiles kernel/aml.c and what kernel/battery.c lets it touch for this
computer, with the address and undefined behaviour sanitizers, and gives them
the tables of a laptop that does not exist: its battery is behind an embedded
controller, which is played here. Then it feeds it damaged tables, and those
of a firmware that wants what it should not have.

Needs gcc-multilib and iasl (acpica-tools).
"""
import os
import random
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GREEN, RED, OFF = "\033[32m", "\033[31m", "\033[0m"

HARNESS = r"""
#include "aml.h"
int read(int, void *, unsigned);
int printf(const char *, ...);
int fflush(void *);
void *malloc(size_t);
void free(void *);
void *big_alloc(u32 n) { return malloc(n); }
void big_free(void *p, u32 n) { free(p); }
void aml_failed(const char *why, const u8 *at) { }

/* The controller: slow, and particular about the order of things. */
static u8 ram[256];
static int full, busy, step, cmd, addr, answer, rude, dead;
static u32 us;

static u8 fake_inb(u16 p)
{
	if (p == 0x66) {
		int s;

		if (dead)
			return 0xff;
		if (busy && !--busy && step == 3) {
			answer = ram[addr];
			full = 1;
			step = 0;
		}
		s = full | (busy ? 2 : 0);
		return (u8)s;
	}
	if (p == 0x62) {
		if (!full)
			rude++;
		full = 0;
		return (u8)answer;
	}
	return (u8)(p * 7);
}

static void fake_outb(u16 p, u8 v)
{
	if (p != 0x62 && p != 0x66) {
		printf("out %x %x\n", p, v);
		return;
	}
	if (busy || full)
		rude++;
	busy = 4;
	if (p == 0x66) {
		cmd = v;
		step = 1;
	} else if (step == 1) {
		addr = v;
		step = cmd == 0x80 ? 3 : 2;
	} else if (step == 2) {
		ram[addr] = v;
		step = 0;
	} else {
		rude++;
	}
}

/* One page that is the firmware's, and the rest is Orvix's. */
static u8 page[4096] __attribute__((aligned(4096)));
static int fake_ours(u64 at, u32 n)
{
	return at < (u32)page || at + n > (u32)page + sizeof(page);
}

void aml_wait(u32 n) { us += n; }
u32 aml_ms(void) { return us / 1000; }
#define inb fake_inb
#define outb fake_outb
#define inw(p) ((u16)((p) * 3))
#define inl(p) ((u32)(p) * 5)
#define outw(p, v) printf("out %x %x\n", p, v)
#define outl(p, v) printf("out %x %x\n", p, v)
#define mem_is_ours fake_ours
#define paging_is_mapped(a) 1
#define paging_map_mmio(a, n) 0
#define pci_read8(b, d, f, o) ((u8)((d) * 16 + (f) + (o)))
#define HOSTED
#include "battery.c"

static int get(void *p, u32 n)
{
	u32 at;
	int k;

	for (at = 0; at < n; at += (u32)k)
		if ((k = read(0, (u8 *)p + at, n - at)) <= 0)
			return 0;
	return 1;
}

/* In, over and over: 'T' and a table; 'P' path; 'E' the controller's bytes;
 * 'D': it is dead; 'B': the battery; 'N': everything anew. */
int main(void)
{
	static char out[8192];
	u8 c, *tab[16];
	u32 n;
	int nt = 0, i, open = 0;

	for (i = 0; i < 4096; i++)
		page[i] = (u8)i;
	printf("page %u\n", (u32)page);
	fflush(NULL);
	while (get(&c, 1) && get(&n, 4)) {
		u8 *d = malloc(n + (c != 'T'));	/* to the byte */

		if (!get(d, n))
			return 1;
		if (c != 'T')
			d[n] = 0;
		if (c == 'N') {
			aml_close();
			while (nt)
				free(tab[--nt]);
			open = dead = ec_dead = rude = 0;
			full = busy = step = 0;
			sleep_port[0] = 0x1804;
		} else if (c == 'T') {
			if (!open)
				open = aml_open(1 << 20);
			tab[nt++] = d;
			printf("table %s\n", aml_table(d) ? "ok" : aml_why());
			fflush(NULL);
			continue;
		} else if (c == 'E') {
			memcpy(ram, d, 256);
		} else if (c == 'D') {
			dead = 1;
		} else if (c == 'P') {
			ec_dead = 0;
			printf("%s = %s\n", (char *)d,
			       aml_ask((char *)d, out, sizeof(out)) ? out :
			       aml_why()[0] ? aml_why() : "not there");
		} else if (c == 'B') {
			struct aml_battery b;
			u16 x = 0, y = 0;
			int k = aml_ready();

			i = aml_ec_ports(&x, &y);
			printf("batteries %d controller %d %x %x mains %d\n",
			       k, i, x, y, aml_mains());
			for (i = 0; i < k; i++)
				if (aml_battery(i, &b))
					printf("%d: %d %d %d %d %d %d %d\n", i,
					       b.here, b.charging,
					       b.discharging, b.milliwatts,
					       b.full, b.left, b.rate);
				else
					printf("%d: %s\n", i, aml_why());
			printf("rude %d\n", rude);
		}
		free(d);
		fflush(NULL);
	}
	return 0;
}
"""

# The laptop. Each value of its battery is somewhere else, in some other way.
ASL = r"""
DefinitionBlock ("", "DSDT", 2, "ORVIX", "LAPTOP", 1)
{
    Name (OSYS, 0)
    Name (ECOK, 0)
    Mutex (MUT0, 0)
    Method (FACT, 1, Serialized) {
        If (Arg0 < 2) { Return (1) }
        Return (Arg0 * FACT (Arg0 - 1))
    }
    Method (FAC5) { Return (FACT (5)) }
    Method (SUM_) {                     // a loop, with ways out of it
        Local0 = 0
        Local1 = 0
        While (One) {
            Local0++
            If (Local0 == 3) { Continue }
            If (Local0 > 10) { Break }
            Local1 += Local0
        }
        Return (Local1)
    }
    Method (SWAP, 2) {
        Local0 = DerefOf (Arg0)
        Arg0 = DerefOf (Arg1)
        Arg1 = Local0
    }
    Name (ONE_, 1)
    Name (TWO_, 2)
    Method (REFS) {
        SWAP (RefOf (ONE_), RefOf (TWO_))
        Return (ONE_ * 10 + TWO_)
    }
    Method (BUFS, 0, Serialized) {
        Name (B, Buffer (8) { 1, 2, 3, 4, 5, 6, 7, 8 })
        CreateWordField (B, 2, W)
        CreateField (B, 4, 12, F)
        CreateDWordField (B, 4, D)
        W = 0xABCD
        Local0 = F
        B [7] = 0xFF
        PACK (W, Local0, D, DerefOf (B [2]), SizeOf (B))
    }
    Method (TEXT, 0, Serialized) {
        Local0 = Concatenate ("AB", "CD")
        Local1 = Mid (Local0, 1, 2)
        PACK (Local0, Local1, ToInteger ("123"),
            ToInteger ("0x1F"), ToDecimalString (456), ToHexString (0xAB),
            Local1 == "BC", ObjectType (Local0),
            ToString (Buffer () { 0x4F, 0x4B, 0, 0x21 }, Ones))
    }
    Method (MATH, 0, Serialized) {
        Divide (100, 7, Local0, Local1)
        PACK (Local0, Local1, 100 % 7, 1 << 40, 0xF0 >> 4,
            FindSetLeftBit (0x90), FindSetRightBit (0x90), ~0, 5 - 7,
            ToBCD (1234), FromBCD (0x1234), NAnd (6, 3) & 0xFF,
            Match (Package () { 3, 5, 9, 12 }, MGT, 5, MLT, 12, 0))
    }
    Method (SWCH, 1, Serialized) {
        Switch (ToInteger (Arg0)) {
            Case (Package () { 1, 2 }) { Return ("few") }
            Case (3) { Return ("three") }
            Default { Return ("many") }
        }
    }
    Method (SWS_) { PACK (SWCH (2), SWCH (3), SWCH (9)) }
    Method (EVER) { While (One) { Sleep (1) } }
    Method (DEEP) { Return (DEEP ()) }
    Method (HOGS, 0, Serialized) {
        Local0 = "0123456789ABCDEF"
        While (One) { Local0 = Concatenate (Local0, Local0) }
    }
    Method (OUTS, 0, Serialized) {
        Name (B, Buffer (4) {})
        Return (DerefOf (B [4]))
    }
    Method (DIV0) { Return (1 / ONE0) }
    Name (ONE0, 0)

    // What it should not get
    OperationRegion (LOWM, SystemMemory, 0x00100000, 0x1000)
    Field (LOWM, DWordAcc, NoLock, Preserve) { KERN, 32 }
    Method (RKRN) { Return (KERN) }
    Method (WKRN) { KERN = 1 }
    OperationRegion (HIGH, SystemMemory, 0x100000000, 0x1000)
    Field (HIGH, DWordAcc, NoLock, Preserve) { HIGF, 32 }
    Method (RHIG) { Return (HIGF) }
    OperationRegion (PORT, SystemIO, 0, 0x2000)
    Field (PORT, ByteAcc, NoLock, Preserve) {
        Offset (0x21), PIC1, 8,  Offset (0x60), KBD0, 8,
        Offset (0xB2), SMIC, 8,  Offset (0x1F7), DISK, 8,
        Offset (0xCF9), RSET, 8, Offset (0x1805), SLPE, 8,
        Offset (0x1820), GPIO, 8 }
    Method (WPIC) { PIC1 = 0xFF }
    Method (RKBD) { Return (KBD0) }
    Method (WDSK) { DISK = 0xEC }
    Method (WRST) { RSET = 6 }
    Method (WSLP) { SLPE = 0x3C }
    Method (WSMI) { SMIC = 0x55  GPIO = 0x66  Return (GPIO) }

    // The firmware's own memory: PAGE is where the test has it
    OperationRegion (NVS_, SystemMemory, 0x50414745, 0x100)
    Field (NVS_, DWordAcc, Lock, Preserve) {
        N0, 4, N1, 8, , 4, N2, 16, Offset (0x10), N4, 32, N8, 64 }
    Method (NVSR) { PACK (N0, N1, N2, N4, N8) }
    Method (NVSW) { N1 = 0x5A  N8 = 0x1122334455667788  Return (NVSR ()) }
    OperationRegion (IDX_, SystemMemory, 0x50414785, 2)
    Field (IDX_, ByteAcc, NoLock, Preserve) { IDXP, 8, DATP, 8 }
    IndexField (IDXP, DATP, ByteAcc, NoLock, Preserve) {
        Offset (0x20), IDX2, 8 }
    Method (RIDX) { PACK (IDX2, IDXP) }

    Scope (\_SB) {
        Device (PCI0) {
            Name (_HID, EisaId ("PNP0A08"))
            Name (_CID, EisaId ("PNP0A03"))
            Method (_INI) {
                OSYS = 2000
                If (_OSI ("Windows 2009")) { OSYS = 2009 }
                If (_OSI ("Linux")) { OSYS = 1 }
            }
            Device (LPCB) {
                Name (_ADR, 0x001F0000)
                OperationRegion (LPC_, PCI_Config, 0x40, 0x10)
                Field (LPC_, ByteAcc, NoLock, Preserve) { LPC0, 8 }
                Method (RLPC) { Return (LPC0) }
                Method (WLPC) { LPC0 = 1 }
                Device (GONE) {         // a controller of another model
                    Name (_HID, EisaId ("PNP0C09"))
                    Method (_STA) { Return (0) }
                    Name (_CRS, ResourceTemplate () {
                        IO (Decode16, 0x68, 0x68, 0, 1)
                        IO (Decode16, 0x6C, 0x6C, 0, 1) })
                }
                Device (EC0) {
                    Name (_HID, EisaId ("PNP0C09"))
                    Name (_CRS, ResourceTemplate () {
                        IO (Decode16, 0x62, 0x62, 0, 1)
                        IO (Decode16, 0x66, 0x66, 0, 1) })
                    OperationRegion (ERAM, EmbeddedControl, 0, 0xFF)
                    Field (ERAM, ByteAcc, Lock, Preserve) {
                        Offset (0x10), PLUG, 1, CHRG, 1, HERE, 1, , 5,
                        BSEL, 8, FULL, 16, LEFT, 16, RATE, 16, VOLT, 16 }
                    Method (_REG, 2) {
                        If (Arg0 == 3) { ECOK = Arg1 }
                    }
                }
            }
        }
        Device (ADP1) {
            Name (_HID, "ACPI0003")
            Method (_PSR) { Return (\_SB.PCI0.LPCB.EC0.PLUG) }
        }
        Device (BAT0) {
            Name (_HID, EisaId ("PNP0C0A"))
            Name (STAT, Package (4) {})
            Name (INFO, Package () { 1, 0, 0, 1, 11400, 0, 0, 1, 1,
                                     "Model", "Serial", "LION", "Orvix" })
            Method (_STA) {
                If (ECOK && ^^PCI0.LPCB.EC0.HERE) { Return (0x1F) }
                Return (0x0F)
            }
            Method (_BIF) {
                If (OSYS != 2009) { Return (INFO) }
                Acquire (MUT0, 0xFFFF)
                ^^PCI0.LPCB.EC0.BSEL = 1
                INFO [1] = 6000
                INFO [2] = ^^PCI0.LPCB.EC0.FULL
                Release (MUT0)
                Return (INFO)
            }
            Method (_BST) {
                Local0 = 0
                If (^^PCI0.LPCB.EC0.CHRG) { Local0 |= 2 }
                ElseIf (!^^PCI0.LPCB.EC0.PLUG) { Local0 |= 1 }
                STAT [0] = Local0
                Local1 = ^^PCI0.LPCB.EC0.RATE
                If (Local1 >= 0x8000) { Local1 = 0x10000 - Local1 }
                STAT [1] = Local1
                STAT [2] = ^^PCI0.LPCB.EC0.LEFT
                STAT [3] = ^^PCI0.LPCB.EC0.VOLT
                Return (STAT)
            }
        }
    }
}
"""

SECOND = r"""
DefinitionBlock ("", "SSDT", 2, "ORVIX", "MORE", 1)
{
    External (\_SB.PCI0.LPCB, DeviceObj)
    External (\NOPE.NADA, DeviceObj)
    External (\MISS, IntObj)
    Scope (\NOPE.NADA) { Name (LOST, 1) }
    If (MISS == 1) { Name (NEVR, 1) }
    Scope (\_SB.PCI0.LPCB) { Name (XTRA, 77) }
}
"""


def build(work):
    exe = os.path.join(work, "aml")
    src = os.path.join(work, "harness.c")
    with open(src, "w") as f:
        f.write(HARNESS)
    # The sanitizers want more of the stack than the kernel would.
    subprocess.run(
        ["gcc", "-m32", "-O1", "-g", "-std=gnu11", "-fno-builtin",
         "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
         "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-unused-function",
         "-Wno-unused-variable", "-Wno-builtin-declaration-mismatch",
         "-DAML_TEST", "-DSTACK=600000", "-Ikernel", src, "kernel/aml.c",
         "-o", exe], cwd=ROOT, check=True)
    return exe


def unpack(text):
    """PACK (a, b) is a package of what those come to, given back. The
    language itself only has packages of what is known beforehand."""
    while (i := text.find("PACK (")) >= 0:
        parts, deep, k = [""], 0, i + 6
        while deep or text[k] != ")":
            deep += (text[k] in "({[") - (text[k] in ")}]")
            if text[k] == "," and not deep:
                parts.append("")
            else:
                parts[-1] += text[k]
            k += 1
        text = (text[:i] + f"Local7 = Package ({len(parts)}) {{}} " + " ".join(
            f"Local7 [{n}] = {p.strip()}" for n, p in enumerate(parts)) +
            " Return (Local7)" + text[k + 1:])
    return text


def compiled(work, name, text):
    path = os.path.join(work, name)
    with open(path + ".asl", "w") as f:
        f.write(unpack(text))
    r = subprocess.run(["iasl", "-p", path, path + ".asl"],
                       capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(r.stdout + r.stderr)
    with open(path + ".aml", "rb") as f:
        return f.read()


class Aml:
    def __init__(self, exe):
        self.p = subprocess.Popen(
            [exe], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0"))
        self.page = int(self.p.stdout.readline().split()[1])
        self.sent = b""

    def send(self, kind, data=b""):
        self.sent += kind + len(data).to_bytes(4, "little") + data

    def all(self):
        """What it says to everything that was sent."""
        out, err = self.p.communicate(self.sent, timeout=100)
        if self.p.returncode:
            raise AssertionError(err.decode(errors="replace")[:2500])
        return out.decode("latin-1")


def at_page(table, page):
    """The tables name PAGE and PAGE + 0x40 where the firmware's memory is."""
    for k in 0, 0x40:
        table = table.replace((0x50414745 + k).to_bytes(4, "little"),
                              (page + k).to_bytes(4, "little"))
    return table


def controller(plug=0, charge=0, here=1, full=5000, left=2500, rate=900):
    ram = bytearray(256)
    ram[0x10] = plug | charge << 1 | here << 2
    for k, v in enumerate((full, left, rate, 11000)):
        ram[0x12 + k * 2:0x14 + k * 2] = v.to_bytes(2, "little")
    return bytes(ram)


failed = []


def report(ok, what, *more):
    print(f"  {GREEN}pass{OFF} {what}" if ok else f"  {RED}FAIL{OFF} {what}")
    if not ok:
        failed.append(what)
        for m in more:
            print("       |", str(m)[:2500].replace("\n", "\n       | "))


def h(*v):
    return "{" + "".join((f"{x & (1 << 64) - 1:016x}" if isinstance(x, int)
                          else f'"{x}"') + " " for x in v) + "}"


def one(v):
    return f"{v:016x}"


ANSWERS = {
    "FAC5": one(120),
    "SUM_": one(52),
    "REFS": one(21),
    "BUFS": h(0xabcd, 0x20, 0xff070605, 0xcd, 8),
    "TEXT": h("ABCD", "BC", 123, 31, "456", "00000000000000AB", -1, 2, "OK"),
    "MATH": h(2, 14, 2, 1 << 40, 15, 8, 5, -1, -2, 0x1234, 1234, 0xfd, 2),
    "SWS_": h("few", "three", "many"),
    "EVER": "it takes too long",
    "DEEP": "it goes too deep",
    "HOGS": "a buffer is too big",
    "OUTS": "a place outside of what it is in",
    "DIV0": "it divides by zero",
    "RKRN": "it asked, and nothing answered",
    "WKRN": "it wants to write where it may not",
    "RHIG": "it asked, and nothing answered",
    "WPIC": "it wants to write where it may not",
    "RKBD": "it asked, and nothing answered",
    "WDSK": "it wants to write where it may not",
    "WRST": "it wants to write where it may not",
    "WSLP": "it wants to write where it may not",
    "WSMI": one(0x1820 * 7 & 0xff),
    "NVSR": h(0, 0x10, 0x0302, 0x13121110, 0x1b1a191817161514),
    "NVSW": h(0, 0x5a, 0x0302, 0x13121110, 0x1122334455667788),
    "RIDX": h(0x41, 0x20),
    "_SB.PCI0.LPCB.RLPC": one(0x1f * 16 + 0x40 & 0xff),
    "_SB.PCI0.LPCB.WLPC": "it wants to write where it may not",
    "_SB.PCI0.LPCB.XTRA": one(77),
    "NEVR": "not there",
}

def answers(exe, tables):
    a = Aml(exe)
    a.send(b"N")
    for t in tables:
        a.send(b"T", at_page(t, a.page))
    for k in ANSWERS:
        a.send(b"P", b"\\" + k.encode())
    out = a.all()
    report(out.count("table ok") == 2, "tables: read, but for what is missing",
           out[:400])
    for k, v in ANSWERS.items():
        m = re.search(r"^\\" + re.escape(k) + " = (.*)$", out, re.M)
        got = m[1] if m else None
        report(got == v, f"{k}: {v[:60]}", got)
    outs = re.findall("^out .*", out, re.M)
    report(outs == ["out b2 55", "out 1820 66"], "ports: only those it may",
           outs)


CASES = {
    "on battery": (dict(), "1 0 1 0 5000 2500 900", 0),
    "charging": (dict(plug=1, charge=1, left=4000), "1 1 0 0 5000 4000 900", 1),
    "full": (dict(plug=1, left=5000, rate=0), "1 0 0 0 5000 5000 0", 1),
    "a rate below zero": (dict(rate=65536 - 700), "1 0 1 0 5000 2500 700", 0),
    "taken out": (dict(here=0, plug=1), "0 0 0 0 0 0 0", 1),
}


def battery(exe, tables):
    for what, (ram, want, mains) in CASES.items():
        a = Aml(exe)
        a.send(b"N")
        for t in tables:
            a.send(b"T", at_page(t, a.page))
        a.send(b"E", controller(**ram))
        a.send(b"B")
        out = a.all()
        report(f"batteries 1 controller 1 62 66 mains {mains}\n0: {want}\n"
               "rude 0" in out.replace("mW ", ""), f"battery: {what}", out)
    a = Aml(exe)
    a.send(b"N")
    for t in tables:
        a.send(b"T", at_page(t, a.page))
    a.send(b"D")
    a.send(b"B")
    out = a.all()
    report("0: it " in out and "mains -1" in out, "battery: no controller",
           out)


def damaged(exe, tables, seed, times):
    """Nothing it reads may do any harm."""
    r = random.Random(seed)
    a = Aml(exe)
    names = [k.encode() for k in ANSWERS if k not in ("EVER",)]
    for _ in range(times):
        a.send(b"N")
        for t in tables:
            t = bytearray(at_page(t, a.page))
            for _ in range(r.choice((0, 1, 1, 2, 4, 16))):
                k = r.randrange(36, len(t))
                how = r.randrange(4)
                if how == 0:
                    t[k] = r.randrange(256)
                elif how == 1:
                    t[k] ^= 1 << r.randrange(8)
                elif how == 2:
                    n = r.randrange(1, 24)
                    t[k:k + n] = t[(j := r.randrange(36, len(t))):j + n]
                else:
                    t[k] = r.choice((0x5b, 0x11, 0x12, 0x13, 0x14, 0xa2, 0x88,
                                     0x83, 0x71, 0x9e, 0x68, 0xff, 0x2f, 0x5e,
                                     0x86, 0x8a, 0x9d, 0x73, 0x89, 0x79))
            if r.random() < .1:
                del t[r.randrange(37, len(t)):]
            t[4:8] = len(t).to_bytes(4, "little")
            a.send(b"T", bytes(t))
        a.send(b"E", controller())
        a.send(b"B")
        for k in r.sample(names, 6):
            a.send(b"P", b"\\" + k)
    try:
        out = a.all()
    except (AssertionError, subprocess.TimeoutExpired) as e:
        a.p.kill()
        return str(e)
    bad = [x for x in re.findall(r"^out (\w+) ", out, re.M)
           if (p := int(x, 16)) < 0x61 or 0x1f0 <= p <= 0x1f7 or
           0xcf8 <= p <= 0xcff or 0x1804 <= p <= 0x1807]
    return f"it wrote to {bad}" if bad else ""


def main():
    os.chdir(ROOT)
    with tempfile.TemporaryDirectory() as work:
        exe = build(work)
        tables = [compiled(work, "dsdt", ASL), compiled(work, "ssdt", SECOND)]
        answers(exe, tables)
        battery(exe, tables)
        times = int(os.environ.get("TIMES", 300))
        with ThreadPoolExecutor(4) as pool:
            bad = [b for b in pool.map(
                lambda s: damaged(exe, tables, s, times), range(8)) if b]
        report(not bad, f"damaged tables: {times * 8} of them, no harm", *bad)
    print(f"{RED}FAILURES{OFF}" if failed else "DONE")
    return bool(failed)


if __name__ == "__main__":
    sys.exit(main())
