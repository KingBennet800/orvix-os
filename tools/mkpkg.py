#!/usr/bin/env python3
"""Build an application for the App Store, or all of them.

  tools/mkpkg.py                    whatever in apps/ is not built yet
  tools/mkpkg.py --check            is everything as it should be?
  tools/mkpkg.py FOLDER -o OUT      just that one, to try something

Every folder in apps/ is an application: its C files, an icon.svg and a
package.txt, which has one `key = value` on a line:

  name       a-z 0-9 and -, up to 20 letters
  version    numbers and dots. A new one for every change that is published
  title      what the dock calls it, up to 20
  category   apps, games or system: where on the dock it goes
  shelf      where in the store: one of SHELVES below
  summary    one line
  about      a few sentences, for its page in the store
  program    C files, compiled and linked together against sdk/orvix.h;
             engine/*.c is all of them in a folder. One that includes kit.h
             gets sdk/kit.c too
  memory     what it can ox->alloc(), in KB (default 256, 8192 at most)
  flags      more for the compiler, if it needs any

What comes out is apps/built/NAME-VERSION.opk and kernel/storelist.c. The
second is the point: it has the SHA-256 of every one of the first, it is
compiled into Orvix, and Orvix installs and runs nothing that is not on it.
So there is no way to add an application but to put it here and release
Orvix, and a file that was changed on the way, or on GitHub, or on the
disk, is not one that Orvix knows.

What has been published is never built again: another compiler would make
another file, and those who have the old Orvix still want the old one.

The file is "OPK3", eight numbers, and then, packed with zlib, the places
that need the address added and the image: see kernel/opk.c.
"""
import argparse
import concurrent.futures
import glob
import hashlib
import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = os.path.join(ROOT, "sdk")
PLACE = ("https://raw.githubusercontent.com/KingBennet800/orvix-os/updates/"
         "apps/")
CFLAGS = """-m32 -std=gnu11 -Os -ffreestanding -fno-builtin -fno-pie -fno-pic
 -fno-stack-protector -fno-strict-aliasing -fno-asynchronous-unwind-tables
 -fno-unwind-tables -fno-tree-loop-distribute-patterns -mgeneral-regs-only
 -ffunction-sections -Wall -Wextra""".split()
API = 3
MOST = 8 << 20
# What the demo has even if it cannot fetch anything.
BUILT_IN = "blocks colors focus life merge mines units".split()

SHELVES = ["Arcade", "Puzzles", "Cards and board", "Toys", "Create", "Music",
           "Design", "Work", "Learn", "Every day"]
LIMITS = {"name": 20, "shelf": 20, "version": 12, "title": 20, "category": 12,
          "summary": 60, "about": 400, "program": 200, "memory": 6,
          "flags": 200}
NEEDED = ("name", "version", "title", "category", "shelf", "summary", "about",
          "program")


def die(msg):
    sys.exit("mkpkg: " + msg)


def manifest(folder):
    path, one = os.path.join(folder, "package.txt"), {}
    with open(path, encoding="ascii") as f:
        for n, line in enumerate(f, 1):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            key, eq, value = (x.strip() for x in line.partition("="))
            if not eq or key not in LIMITS:
                die(f"{path}:{n}: what is '{line}'?")
            if len(value) > LIMITS[key]:
                die(f"{path}:{n}: longer than {LIMITS[key]}")
            one[key] = value
    for k in NEEDED:
        if not one.get(k):
            die(f"{path}: it needs a {k}")
    if not re.fullmatch(r"[a-z0-9][a-z0-9-]*", one["name"]) or \
            not re.fullmatch(r"[0-9.]+", one["version"]) or \
            not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9 -]*", one["title"]):
        die(f"{path}: that will not do as a name, version or title")
    if one["category"] not in ("apps", "games", "system"):
        die(f"{path}: a category is apps, games or system")
    if one["shelf"] not in SHELVES:
        die(f"{path}: there is no such shelf")
    return one


def sections(elf):
    """name -> (type, flags, addr, bytes, link, info) of an ELF32 file."""
    off, = struct.unpack_from("<I", elf, 32)
    size, num, strs = struct.unpack_from("<HHH", elf, 46)
    heads = [struct.unpack_from("<10I", elf, off + i * size)
             for i in range(num)]
    text = heads[strs][4]
    out = []
    for h in heads:
        end = elf.index(b"\0", text + h[0])
        body = b"" if h[1] == 8 else elf[h[4]:h[4] + h[5]]
        out.append((elf[text + h[0]:end].decode(), h, body))
    return out


def build(folder, one):
    sources = []
    for s in one["program"].split():
        found = sorted(glob.glob(os.path.join(folder, s)))
        if not found:
            die(f"{folder}: there is no {s}")
        sources += found
    sources += [os.path.join(SDK, s) for s in ("run.c", "lib.c")]
    for s in sources[:-2]:
        with open(s, encoding="ascii", errors="replace") as f:
            if '#include "kit.h"' in f.read():
                sources.append(os.path.join(SDK, "kit.c"))
                break
    more = one.get("flags", "").split()
    with tempfile.TemporaryDirectory() as tmp:
        objs = [os.path.join(tmp, f"{i}.o") for i in range(len(sources))]

        def compile_one(s, o):
            return subprocess.run(
                ["gcc", *CFLAGS, *more, "-I", os.path.abspath(SDK), "-c",
                 os.path.abspath(s), "-o", o], cwd=folder).returncode

        with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
            if any(pool.map(compile_one, sources, objs)):
                sys.exit(1)
        out = os.path.join(tmp, "app")
        if subprocess.run(["ld", "-m", "elf_i386", "-T",
                           os.path.join(SDK, "app.ld"), "--emit-relocs",
                           "--no-warn-rwx-segments", "--gc-sections",
                           "-z", "noexecstack", "-o", out,
                           *objs]).returncode:
            sys.exit(1)
        with open(out, "rb") as f:
            elf = f.read()
    entry, = struct.unpack_from("<I", elf, 24)
    secs = sections(elf)
    syms = {}
    for name, h, body in secs:
        if h[1] == 2:
            names = secs[h[6]][2]
            for i in range(0, len(body), 16):
                n, value, _, _, _, shndx = struct.unpack_from("<IIIBBH", body,
                                                              i)
                s = names[n:names.index(b"\0", n)].decode()
                syms[i // 16] = (s, value, shndx)
    named = {s: v for s, v, _ in syms.values()}
    size, total = named["image_end"], named["bss_end"]
    image = bytearray(size)
    where = []
    for name, h, body in secs:
        if h[2] & 2 and h[1] == 1:              # loaded, with contents
            image[h[3]:h[3] + len(body)] = body
        if h[1] == 9 and secs[h[7]][1][2] & 2:  # relocations for one
            for i in range(0, len(body), 8):
                at, info = struct.unpack_from("<II", body, i)
                kind, sym = info & 255, syms[info >> 8]
                if kind == 1 and sym[2] != 0xFFF1:
                    where.append(at)
                elif kind not in (0, 1, 2, 4):
                    die(f"the linker left a relocation of type {kind}")
    if total > MOST or int(one.get("memory", "256")) << 10 > MOST:
        die("it is bigger than 8 MB in memory")
    where.sort()
    head = (API, size, total - size, entry, named["code_end"],
            named["const_end"], int(one.get("memory", "256")) * 1024,
            len(where))
    return b"OPK3" + struct.pack("<8I", *head) + \
        zlib.compress(struct.pack(f"<{len(where)}I", *where) + bytes(image), 9)


def text(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def listing(apps, place):
    """kernel/storelist.c"""
    out = ["/* Made by tools/mkpkg.py from apps/: every application that "
           "Orvix will\n * run, and what its file has to be. */\n"
           '#include "store.h"\n\n'
           "const char store_place[] =\n\t" + text(place) + ";\n\n"
           "const char *const store_shelf[] = {\n" +
           "".join(f"\t{text(s)},\n" for s in SHELVES) +
           f"}};\nconst int store_shelves = {len(SHELVES)};\n\n"
           'const struct store_app store_apps[] = {\n']
    for folder, one, data in apps:
        with open(os.path.join(folder, "icon.svg"), encoding="ascii") as f:
            svg = re.sub(r">\s+<", "><", " ".join(f.read().split()))
        sha = hashlib.sha256(data).digest()
        out.append("{ %s, %s, %s,\n  %s,\n  %s,\n" % tuple(
            text(one[k]) for k in ("name", "version", "title", "category",
                                   "summary")))
        about, parts = one["about"], []
        while about:
            parts.append("  " + text(about[:66]))
            about = about[66:]
        out.append("\n".join(parts) + f",\n  {SHELVES.index(one['shelf'])}, "
                   f"{len(data)}, {{\n")
        for i in range(0, 32, 8):
            out.append("    " + " ".join(f"0x{b:02x}," for b in
                                         sha[i:i + 8]) + "\n")
        out.append("  },\n")
        while svg:
            out.append("  " + text(svg[:66]) + "\n")
            svg = svg[66:]
        out.append("},\n")
    out.append("};\nconst int store_count = sizeof(store_apps) / "
               "sizeof(store_apps[0]);\n")
    return "".join(out)


def every(where):
    for n in sorted(os.listdir(where)):
        folder = os.path.join(where, n)
        if os.path.exists(os.path.join(folder, "package.txt")):
            one = manifest(folder)
            if one["name"] != n:
                die(f"{folder} calls itself {one['name']}")
            yield folder, one, os.path.join(
                where, "built", f"{n}-{one['version']}.opk")


def main():
    p = argparse.ArgumentParser(description="Build the store's applications.",
                                epilog="The top of this file has the rest.")
    p.add_argument("folder", nargs="?")
    p.add_argument("-o", metavar="OUT")
    p.add_argument("--check", action="store_true")
    p.add_argument("--built-in", action="store_true",
                   help="for the demo: print the files as assembly")
    # The tests have a store of their own, with rogues in it.
    p.add_argument("--apps", default=os.path.join(ROOT, "apps"))
    p.add_argument("--list", default=os.path.join(ROOT, "kernel",
                                                  "storelist.c"))
    p.add_argument("--place", default=PLACE)
    a = p.parse_args()
    if a.folder:
        data = build(a.folder, manifest(a.folder))
        with open(a.o or die("where to? -o"), "wb") as f:
            f.write(data)
        return
    if a.built_in:
        # All of them would not fit in the kernel. The rest are fetched.
        files = [out for _, _, out in every(a.apps)]
        small = [one["name"] in BUILT_IN for _, one, _ in every(a.apps)]
        print('.section .rodata\n.globl store_built_in\n.align 4\n'
              'store_built_in:')
        print("".join(f".long f{i}\n" if s else ".long 0\n"
                      for i, s in enumerate(small)))
        print("".join(f'f{i}: .incbin "{f}"\n'
                      for i, f in enumerate(files) if small[i]))
        return
    os.makedirs(os.path.join(a.apps, "built"), exist_ok=True)
    apps, again = [], []
    for folder, one, out in every(a.apps):
        if not os.path.exists(out):
            if a.check:
                die(f"{out} is missing")
            data = build(folder, one)
            with open(out, "wb") as f:
                f.write(data)
            print(f"{os.path.relpath(out, ROOT)}: "
                  f"{os.path.getsize(out)} bytes")
        elif a.check:
            again.append((folder, one))     # that it still can be
        with open(out, "rb") as f:
            apps.append((folder, one, f.read()))
    new = listing(apps, a.place)
    old = open(a.list).read() if os.path.exists(a.list) else ""
    if a.check:
        with concurrent.futures.ThreadPoolExecutor() as pool:
            list(pool.map(lambda x: build(*x), again))
        if new != old:
            die("kernel/storelist.c is not what tools/mkpkg.py would make")
        print(f"{len(apps)} applications, all as listed")
    elif new != old:
        with open(a.list, "w") as f:
            f.write(new)


if __name__ == "__main__":
    main()
