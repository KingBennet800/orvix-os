#!/usr/bin/env python3
"""Check that saving cannot lose what was already saved.

kernel/vol.c and kernel/ramfs.c are compiled for the host and run against
a disk that is an array, which can be told to lose power after any number
of sectors. Every save below is cut off at every point it could be, and
the disk is then read two ways -- by the kernel's own mount and by the
independent reader in orvixvol.py -- which both have to find either all
of the old files or all of the new ones.

  tools/volume-test.py
"""
import ctypes
import os
import random
import subprocess
import sys

import orvixvol

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build")
SECTORS = 131072
SIG = b"ORVIX-VOLUME-1"

# What the two files need from the rest of the kernel. The C library this
# links against supplies the string functions.
STUBS = r'''
#include "include/orvix.h"
void *malloc(size_t n);
void free(void *p);
static u8 *disk;
static u32 total;
int budget = -1;		/* sectors that will still reach the disk */
int written;
u32 now;
void t_disk(u8 *d, u32 n) { disk = d; total = n; }
int ata_present(void) { return 1; }
u32 ata_sectors(void) { return total; }
int ata_read(u32 lba, u32 n, void *b)
{
	if (lba + n > total)
		return -1;
	memcpy(b, disk + (size_t)lba * 512, (size_t)n * 512);
	return 0;
}
int ata_write(u32 lba, u32 n, const void *b)
{
	const u8 *p = b;

	if (lba + n > total)
		return -1;
	/* The kernel goes on believing in a disk that has lost power, as
	 * it would for the few microseconds it has left. */
	for (; n; n--, lba++, p += 512, written++)
		if (budget < 0 || budget-- > 0)
			memcpy(disk + (size_t)lba * 512, p, 512);
		else
			budget = 0;
	return 0;
}
void *kmalloc(size_t n) { return malloc(n); }
void kfree(void *p) { free(p); }
u32 timer_ms(void) { return now; }
void rtc_read(struct rtc_time *t) { memset(t, 0, sizeof(*t)); }
char *strzcpy(char *d, const char *s, size_t n)
{
	size_t i;

	for (i = 0; i + 1 < n && s[i]; i++)
		d[i] = s[i];
	if (n)
		d[i] = 0;
	return d;
}
void t_clear(void) { while (fs_count()) fs_delete(fs_at(0)->name); }
const char *t_name(int i) { return fs_at(i)->name; }
const char *t_data(int i) { return fs_at(i)->data; }
u32 t_size(int i) { return fs_at(i)->size; }
'''


def compile_kernel():
    os.makedirs(BUILD, exist_ok=True)
    src = os.path.join(BUILD, "voltest.c")
    lib = os.path.join(BUILD, "voltest.so")
    with open(src, "w") as f:
        f.write(STUBS)
    subprocess.run(
        ["gcc", "-shared", "-fPIC", "-std=gnu11", "-O1", "-ffreestanding",
         "-Wall", "-Wno-unused-parameter",
         "-Wno-builtin-declaration-mismatch", "-I", "kernel",
         src, "kernel/vol.c", "kernel/ramfs.c", "-o", lib],
        cwd=ROOT, check=True)
    k = ctypes.CDLL(lib)
    k.t_name.restype = k.vol_status.restype = ctypes.c_char_p
    k.t_data.restype = ctypes.POINTER(ctypes.c_char)
    k.t_size.restype = ctypes.c_uint32
    return k


K = compile_kernel()
budget = ctypes.c_int.in_dll(K, "budget")
written = ctypes.c_int.in_dll(K, "written")


class Disk:
    def __init__(self, data=None):
        self.raw = bytearray(data or SECTORS * 512)
        if data is None:
            self.raw[430:430 + len(SIG)] = SIG
            self.raw[510:512] = b"\x55\xaa"
        self.c = (ctypes.c_uint8 * len(self.raw)).from_buffer(self.raw)

    def use(self):
        budget.value = -1
        K.t_disk(self.c, len(self.raw) // 512)

    def boot(self):
        """A fresh start: nothing in memory, then mount and load."""
        self.use()
        K.t_clear()
        rc = K.vol_mount()
        if rc == 0:
            K.vol_load()
        return rc


def memory():
    return {K.t_name(i).decode(): K.t_data(i)[:K.t_size(i)]
            if K.t_size(i) else b"" for i in range(K.fs_count())}


def put(files):
    K.t_clear()
    for name, data in files.items():
        assert K.fs_write(name.encode(), data, len(data)) >= 0, name


def both(disk, what):
    """What is on the disk, by both readers, who have to agree."""
    outside = orvixvol.parse(disk.raw)
    assert disk.boot() == 0, f"{what}: does not mount"
    assert memory() == outside, f"{what}: the two readers disagree"
    return outside


def cut_everywhere(before, new, what):
    """Save `new` over the disk image `before`, losing power at every
    possible sector."""
    old = both(Disk(before), what)
    whole = Disk(before)
    whole.boot()
    put(new)
    written.value = 0
    assert K.vol_sync() >= 0, f"{what}: {K.vol_status()}"
    total = written.value
    assert both(whole, what) == new, f"{what}: not what was saved"

    # A machine's worth of disk image per cut is slow, so one disk is
    # reused, and what each cut wrote is taken back afterwards.
    lo, hi = orvixvol.BASE * 512, 104448 * 512
    d, kept = Disk(before), bytes(before[lo:hi])
    for n in range(total):
        d.raw[lo:hi] = kept
        d.boot()
        put(new)
        budget.value = n
        K.vol_sync()
        got = both(d, f"{what}, cut after {n} of {total} sectors")
        assert got == old, f"{what}: damaged by a cut after {n} sectors"
    return whole.raw, total


R = random.Random(1)


def some(n, biggest):
    return {f"f{i}-{R.randrange(1000)}.txt":
            R.randbytes(R.choice((0, 1, 511, 4096, R.randrange(biggest))))
            for i in range(n)}


def test_power_cuts():
    d = Disk()
    assert d.boot() == 1                    # nothing there: laid down
    cuts, image = 0, d.raw
    for i in range(4):
        image, n = cut_everywhere(image, some(3 + i * 2, 20000), f"save {i}")
        cuts += n
    return f"{cuts} cuts across 4 saves"


def test_old_volume():
    files = some(12, 30000)
    d = Disk()
    orvixvol.write_v1(d.raw, files)
    assert both(d, "version 1") == files
    _, n = cut_everywhere(d.raw, dict(files, extra=b"x" * 5000), "upgrade")
    return f"{len(files)} files kept, {n} cuts while upgrading"


def test_long_life():
    """Many saves in a row, so blocks are reused and tables alternate."""
    d = Disk()
    d.boot()
    for i in range(200):
        files = some(R.randrange(12), 60000)
        put(files)
        assert K.vol_sync() == len(files)
        assert orvixvol.parse(d.raw) == files, f"save {i}"
    assert both(d, "after 200 saves") == files
    return "200 saves"


def test_full():
    d = Disk()
    d.boot()
    old = {"a": b"a" * 100, "big": b"b" * (9 << 20)}
    put(old)
    assert K.vol_sync() == 2
    put({"a": b"new", "big": b"c" * (9 << 20)})
    assert K.vol_sync() < 0, "saved more than fits"
    assert K.vol_flush() < 0, "said there was nothing left to save"
    assert orvixvol.parse(d.raw) == old, "a save that failed changed the disk"
    return "refused, and the last save kept"


def test_limits():
    d = Disk()
    d.boot()
    files = {f"n{i}": str(i).encode() for i in range(64)}
    put(files)
    assert K.fs_full() and K.fs_write(b"one-more", b"", 0) < 0
    assert K.vol_sync() == 64 and both(d, "64 files") == files
    return "64 files"


def test_not_ours():
    d = Disk()
    d.raw[430:444] = bytes(14)
    before = bytes(d.raw)
    assert d.boot() < 0 and K.vol_sync() < 0 and d.raw == before
    d = Disk()
    d.boot()
    d.raw[orvixvol.BASE * 512 + 4] = 9      # a version from the future
    before = bytes(d.raw)
    assert d.boot() < 0 and d.raw == before, "touched a newer volume"
    return "somebody else's disk and a newer volume left alone"


def main():
    fails = 0
    for name, t in list(globals().items()):
        if not name.startswith("test_"):
            continue
        try:
            print(f"  \033[32mpass\033[0m {name[5:]:<12} {t()}", flush=True)
        except AssertionError as e:
            fails += 1
            print(f"  \033[31mFAIL\033[0m {name[5:]:<12} {e}", flush=True)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
