#!/usr/bin/env python3
"""Pack a build so that a running Orvix can update itself to it.

    python3 tools/mkupdate.py <build-dir> <out-dir>

Writes two files, to be put side by side at an https address:

    orvix-<version>.bin   sector 0, stage 2 and the kernel
    latest.txt            which version that is, its size and its SHA-256

kernel/update.c says what becomes of them.
"""
import hashlib
import os
import re
import struct
import sys

SLOT = 404              # in sector 0, see boot/stage1.S


def whole(b):
    return b + bytes(-len(b) % 512)


def pack(stage1, stage2, kernel):
    stage2, kernel = whole(stage2), whole(kernel)
    assert len(stage1) == 512 and stage1[510:] == b"\x55\xaa"
    assert stage1[SLOT:SLOT + 4] == b"SLT1"
    assert len(stage2) <= 31 * 512 and len(kernel) <= 2016 * 512
    head = b"ORVXUPD1" + struct.pack("<II", len(stage2), len(kernel))
    return whole(head) + stage1 + stage2 + kernel


def describe(version, name, data, notes=""):
    return (f"orvix-update 1\nversion {version}\nfile {name}\n"
            f"size {len(data)}\nsha256 {hashlib.sha256(data).hexdigest()}\n"
            + (f"notes {notes}\n" if notes else ""))


def parts(build):
    return [open(os.path.join(build, n + ".bin"), "rb").read()
            for n in ("stage1", "stage2", "kernel")]


def defined(name):
    top = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    with open(top + "/kernel/include/orvix.h") as f:
        return re.search(rf'#define {name} "(.*)"', f.read())[1]


def version():
    return defined("ORVIX_VERSION")


def main(build, out):
    v = version()
    stage1, stage2, kernel = parts(build)
    with open(os.path.join(build, "kernel.raw"), "rb") as f:
        if v.encode() not in f.read():
            sys.exit(f"mkupdate: what is in {build} is not version {v}")
    data = pack(stage1, stage2, kernel)
    os.makedirs(out, exist_ok=True)
    name = f"orvix-{v}.bin"
    with open(os.path.join(out, name), "wb") as f:
        f.write(data)
    with open(os.path.join(out, "latest.txt"), "w") as f:
        f.write(describe(v, name, data, defined("ORVIX_NEWS")))
    print(f"{out}/{name}, {len(data)} bytes, and {out}/latest.txt")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
