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
int pull;			/* the budget ends with the stick pulled out */
int lost;			/* until it is looked for, and is back */
int back;
int usbdisk_locked(void) { return 0; }
int disk_usb(void) { return 1; }
int disk_lost(void) { return lost; }
int disk_again(void)
{
	if (back)
		lost = back = 0;
	return !lost;
}
int disk_flush(void) { return lost ? -1 : 0; }
int disk_present(void) { return !lost; }
u32 disk_sectors(void) { return total; }
int disk_has_mark(const u8 *s)
{
	return !memcmp(s + 430, "ORVIX-VOLUME-1", 14) && s[510] == 0x55 &&
	       s[511] == 0xaa;
}
int disk_read(u32 lba, u32 n, void *b)
{
	if (lost)
		return -1;
	if (lba + n > total)
		return -1;
	memcpy(b, disk + (size_t)lba * 512, (size_t)n * 512);
	return 0;
}
int disk_write(u32 lba, u32 n, const void *b)
{
	const u8 *p = b;

	if (lba + n > total)
		return -1;
	if (pull) {
		/* What the last command wrote may be there, though nobody
		 * was left to say so. */
		for (; n && !lost; n--, lba++, p += 512, written++) {
			memcpy(disk + (size_t)lba * 512, p, 512);
			lost = budget > 0 && !--budget;
		}
		return lost ? -1 : 0;
	}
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
void *kcalloc(size_t n, size_t m)
{
	void *p = malloc(n * m);

	return p ? memset(p, 0, n * m) : p;
}
void *big_alloc(u32 n) { return malloc(n); }
void big_free(void *p, u32 n) { free(p); }
void kfree(void *p) { free(p); }
u32 timer_ms(void) { return now; }
void rtc_read(struct rtc_time *t) { memset(t, 0, sizeof(*t)); }
void serial_puts(const char *s) { }
char *strzcpy(char *d, const char *s, size_t n)
{
	size_t i;

	for (i = 0; i + 1 < n && s[i]; i++)
		d[i] = s[i];
	if (n)
		d[i] = 0;
	return d;
}
const char *t_name(int i) { return fs_at(i)->name; }
const char *t_from(int i) { return fs_at(i)->from; }
int t_dir(int i) { return fs_at(i)->dir; }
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
    k.t_name.restype = k.t_from.restype = k.vol_status.restype = ctypes.c_char_p
    k.t_data.restype = ctypes.POINTER(ctypes.c_char)
    k.t_size.restype = ctypes.c_uint32
    return k


K = compile_kernel()
budget = ctypes.c_int.in_dll(K, "budget")
written = ctypes.c_int.in_dll(K, "written")
pull = ctypes.c_int.in_dll(K, "pull")
lost = ctypes.c_int.in_dll(K, "lost")
back = ctypes.c_int.in_dll(K, "back")
now = ctypes.c_uint32.in_dll(K, "now")


class Disk:
    def __init__(self, data=None):
        self.raw = bytearray(data or SECTORS * 512)
        if data is None:
            self.raw[430:430 + len(SIG)] = SIG
            self.raw[510:512] = b"\x55\xaa"
        self.c = (ctypes.c_uint8 * len(self.raw)).from_buffer(self.raw)

    def use(self):
        budget.value = -1
        pull.value = lost.value = back.value = 0
        K.t_disk(self.c, len(self.raw) // 512)

    def boot(self):
        """A fresh start: nothing in memory, then mount and load."""
        self.use()
        K.fs_clear()
        rc = K.vol_mount()
        if rc == 0:
            K.vol_load()
        return rc


def memory():
    return {K.t_name(i).decode() + "/" * K.t_dir(i): K.t_data(i)[:K.t_size(i)]
            if K.t_size(i) else b"" for i in range(K.fs_count())}


def trashed():
    return {K.t_name(i).decode(): K.t_from(i).decode()
            for i in range(K.fs_count()) if K.t_from(i)}


def with_dirs(files):
    """The same, and every folder that takes."""
    out = dict(files)
    for name in files:
        parts = name.split("/")[:-1]
        for i in range(len(parts)):
            out["/".join(parts[:i + 1]) + "/"] = b""
    return out


def put(files):
    """These and no others, touching only what is different."""
    have = memory()
    for name in have:
        if name not in with_dirs(files):
            K.fs_delete(name.rstrip("/").encode())
    for name, data in files.items():
        if name.endswith("/"):
            assert K.fs_mkdir(name[:-1].encode()) == 0, name
        elif have.get(name) != data:
            assert K.fs_write(name.encode(), data, len(data)) >= 0, name


def both(disk, what):
    """What is on the disk, by both readers, who have to agree."""
    was = {}
    try:
        outside = orvixvol.parse(disk.raw, was)
    except ValueError as e:
        raise AssertionError(f"{what}: {e}") from None
    assert disk.boot() == 0, f"{what}: does not mount"
    assert K.vol_mounted(), f"{what}: {K.vol_status()}"
    assert memory() == outside, f"{what}: the two readers disagree"
    assert trashed() == was, f"{what}: they disagree about the trash"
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
    return {R.choice(("", "", "a/", "a/b/", "c/"))
            + f"f{i}-{R.randrange(1000)}.txt":
            R.randbytes(R.choice((0, 1, 511, 4096, R.randrange(biggest))))
            for i in range(n)}


def test_power_cuts():
    d = Disk()
    assert d.boot() == 1                    # nothing there: laid down
    cuts, image = 0, d.raw
    for i in range(4):
        files = some(3 + i * 2, 20000)
        # Some of the last ones stay as they are, where they are.
        for name, data in list(orvixvol.parse(image).items())[::2]:
            files[name] = data
        image, n = cut_everywhere(image, with_dirs(files), f"save {i}")
        cuts += n
    return f"{cuts} cuts across 4 saves"


def tick(ms):
    now.value += ms
    K.vol_tick()


def test_pulled_out():
    """A stick that is pulled out at every possible sector of a save, and put
    back in; and one that another machine wrote to in between."""
    d = Disk()
    d.boot()
    first = with_dirs(some(6, 20000))
    put(first)
    assert K.vol_sync() >= 0
    before = bytes(d.raw)
    new = with_dirs(dict(some(5, 20000), **{"stays.txt": b"here"}))
    put(new)
    written.value = 0
    assert K.vol_sync() >= 0
    total = written.value
    lo, hi = orvixvol.BASE * 512, 104448 * 512
    landed = 0
    for n in range(1, total + 1):
        what = f"pulled out after {n} of {total} sectors"
        d.raw[lo:hi] = before[lo:hi]
        d.boot()
        put(new)
        pull.value, budget.value = 1, n
        assert K.vol_sync() < 0, what
        got = orvixvol.parse(d.raw)
        assert got in (first, new), f"{what}: damaged"
        landed += got == new
        tick(60000)
        assert orvixvol.parse(d.raw) == got, what
        late = dict(new, **{"late.txt": b"%d" % n})
        put(late)
        back.value = 1
        tick(1)
        for _ in range(3):
            tick(60000)
        assert K.vol_mounted(), f"{what}: {K.vol_status()}"
        assert both(d, what) == late, f"{what}: not all there afterwards"
    assert landed, "never with everything written"

    d.raw[lo:hi] = before[lo:hi]
    d.boot()
    lost.value = 1
    tick(1)
    orvixvol.write_v3(d.raw, {"theirs.txt": b"theirs"})
    back.value = 1
    put(new)
    for _ in range(3):
        tick(60000)
    assert orvixvol.parse(d.raw) == {"theirs.txt": b"theirs"}, "written over"
    assert not K.vol_mounted() and K.vol_sync() < 0
    return f"{total} times, {landed} with all of it already written"


def test_old_volume():
    n = 0
    for version in 1, 2:
        files = {f.replace("/", "-"): b for f, b in some(12, 30000).items()}
        d = Disk()
        orvixvol.write_v1(d.raw, files, version=version)
        assert both(d, f"version {version}") == files
        new = dict(files, extra=b"x" * 5000)
        new["Pictures/"] = b""
        raw, k = cut_everywhere(d.raw, new, f"upgrade from {version}")
        assert orvixvol.version(raw) == 3
        n += k
    # Slashes were nothing special then, and neither was their number.
    odd = {"a/b": b"1", "a": b"2", "x//y": b"3", "/z": b"4", "..": b"5"}
    d = Disk()
    orvixvol.write_v1(d.raw, odd, version=2)
    assert d.boot() == 0
    got = sorted(v for k, v in memory().items() if not k.endswith("/"))
    assert K.vol_mounted() and got == sorted(odd.values()), memory()
    return f"12 files kept from each, {n} cuts while upgrading"


def test_trial():
    """While an update is on trial, what is on the disk stays something the
    version before it can read."""
    files = {"one.txt": b"1" * 5000, "two.txt": b"2"}
    d = Disk()
    orvixvol.write_v1(d.raw, files, version=2)
    d.boot()
    K.vol_hold(1)
    try:
        K.fs_write(b"three.txt", b"3", 1)
        files["three.txt"] = b"3"
        assert K.vol_sync() == 3 and orvixvol.version(d.raw) == 2
        assert orvixvol.parse(d.raw) == files
        K.fs_write(b"Ideas/four.txt", b"4", 1)
        assert K.vol_sync() < 0 and K.vol_waits()
        assert orvixvol.parse(d.raw) == files
    finally:
        K.vol_hold(0)
    assert not K.vol_waits() and K.vol_sync() == 4
    assert orvixvol.version(d.raw) == 3
    files["Ideas/four.txt"] = b"4"
    assert both(d, "after the trial") == with_dirs(files)
    return "version 2 until it has proved itself"


def test_long_life():
    """Many saves in a row, so blocks are reused and tables alternate."""
    d = Disk()
    d.boot()
    for i in range(200):
        # Half stay, and the odd one of those is somewhere else.
        have = memory()
        files = {k: v for k, v in have.items() if R.random() < .5
                 and not k.endswith("/")}
        put(files)
        for name in list(files):
            if R.random() < .3:
                to = f"moved/{i}-{name.split('/')[-1][:20]}"
                assert K.fs_rename(name.encode(), to.encode()) == 0
                files[to] = files.pop(name)
        files.update(some(R.randrange(12), 60000))
        put(files)
        written.value = 0
        assert K.vol_sync() == len(files)
        assert orvixvol.parse(d.raw) == with_dirs(files) | {
            k: b"" for k in memory() if k.endswith("/")}, f"save {i}"
        if i % 20 == 0:
            both(d, f"save {i}")
    return "200 saves"


def test_little():
    """A small change is a small save, however much there is."""
    d = Disk()
    d.boot()
    put({"big.bin": R.randbytes(6 << 20), "small.txt": b"a"})
    assert K.vol_sync() == 2
    written.value = 0
    K.fs_write(b"small.txt", b"b", 1)
    K.fs_rename(b"big.bin", b"Films/big.bin")
    assert K.vol_sync() == 2
    n = written.value
    assert n < 64, f"{n} sectors for one letter"
    # What does not change need not fit twice.
    K.fs_write(b"more.bin", bytes(7 << 20), 7 << 20)
    assert K.vol_sync() == 3
    assert len(both(d, "both")["Films/big.bin"]) == 6 << 20
    return f"{n} sectors, beside 6 MB that stay"


def test_folders():
    d = Disk()
    d.boot()
    w = lambda n, b=b"x": K.fs_write(n.encode(), b, len(b))
    ren = lambda a, b: K.fs_rename(a.encode(), b.encode())
    assert w("a/b/c.txt") == 1 and w("a/d.txt") == 1 and w("e.txt") == 1
    assert w("a") < 0 and w("e.txt/f") < 0 and w("a//b") < 0 and w("") < 0
    assert w("../x") < 0 and w("x/") < 0 and w("n" * 99) < 0
    assert ren("a", "a/b/a") == -4 and ren("a", "e.txt") == -2
    assert ren("nothing", "x") == -1 and ren("a/b", "e.txt/b") == -2
    assert ren("a", "n" * 95) == -3, "names in it got too long"
    assert ren("a/b", "B") == 0 and ren("a/d.txt", "B/d.txt") == 0
    assert set(memory()) == {"a/", "B/", "B/c.txt", "B/d.txt", "e.txt"}
    # Out and back, whole.
    assert K.fs_trash(b"B") == 0 and K.fs_trash(b"e.txt") == 0
    w("e.txt", b"another")
    assert K.fs_trash(b"e.txt") == 0
    assert set(memory()) == {"a/", "Trash/", "Trash/B/", "Trash/B/c.txt",
                             "Trash/B/d.txt", "Trash/e.txt", "Trash/e-2.txt"}
    assert K.fs_trash(b"Trash") < 0
    K.vol_sync()
    both(d, "with a trash")
    w("e.txt", b"in the way")
    to = ctypes.create_string_buffer(112)
    assert K.fs_restore(b"Trash/B", to) == 0 and to.value == b"B"
    assert K.fs_restore(b"Trash/e.txt", to) == 0 and to.value == b"e-2.txt"
    K.fs_empty_trash()
    assert set(memory()) == {"a/", "B/", "B/c.txt", "B/d.txt", "e.txt",
                             "e-2.txt", "Trash/"} and not trashed()
    K.vol_sync()
    both(d, "after it")
    for path, want in (("/", b""), ("b/../c", b"d/c"), ("..", b""),
                       ("../../x", b"x"), ("/x//y/.", b"x/y")):
        assert K.fs_path(b"d", path.encode(), to) and to.value == want, path
    return "moved, thrown away and put back"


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
    files = {f"n{i}": str(i).encode() for i in range(2048)}
    for name, data in files.items():
        K.fs_write(name.encode(), data, len(data))
    assert K.fs_full() and K.fs_write(b"one-more", b"", 0) < 0
    assert K.vol_sync() == 2048 and both(d, "2048 files") == files
    return "2048 files"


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
    # One that cannot all be read is not written over with what could be.
    d = Disk()
    d.boot()
    put({"a.txt": b"a" * 9000, "b.txt": b"b"})
    K.vol_sync()
    for at in (orvixvol.layout(4096, s)[0] for s in (0, 1)):
        d.raw[at:at + 2] = b"\0\0"
    before = bytes(d.raw)
    d.boot()
    K.fs_write(b"c.txt", b"c", 1)
    assert K.vol_sync() < 0 and d.raw == before, "saved over damage"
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
