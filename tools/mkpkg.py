#!/usr/bin/env python3
"""Make an Orvix package (.opk) from a folder with a package.txt in it.

  tools/mkpkg.py sdk/examples/life            writes life-1.0.opk
  tools/mkpkg.py sdk/examples/life -o OUT     somewhere else
  tools/mkpkg.py --show life-1.0.opk          what is in one

package.txt has one `key = value` on a line:

  name       a-z 0-9 and -, up to 20 letters
  version    up to 12
  title      what the rail calls it (default: the name)
  summary    one line
  category   apps, games, docs, system ...
  needs      names of other packages, with commas
  file       a file to install; `file = a.txt as b.txt` renames it. Repeat.
  program    C files, compiled and linked together against sdk/orvix.h
  icon       a stroke: line x0 y0 x1 y1 thick | ring x y r thick |
             circle x y r | box x y w h r thick | fill x y w h. Repeat.

The file is "OPK1", its size, the SHA-256 of everything after that, and
then sections: four letters, a length, the contents, padded to 4 bytes.
The hash is there to catch damage. It is not a signature: anyone can make
a package that says anything.
"""
import argparse
import hashlib
import os
import re
import struct
import subprocess
import sys
import tempfile

SDK = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                   "sdk")
CFLAGS = """-m32 -std=gnu11 -Os -ffreestanding -fno-builtin -fno-pie -fno-pic
 -fno-stack-protector -fno-strict-aliasing -fno-asynchronous-unwind-tables
 -fno-unwind-tables -fno-tree-loop-distribute-patterns -mgeneral-regs-only
 -ffunction-sections -Wall -Wextra""".split()
API = 1
STROKES = {"line": 5, "ring": 4, "circle": 3, "box": 6, "fill": 4}
KINDS = list(STROKES)


def die(msg):
    sys.exit("mkpkg: " + msg)


def read_manifest(path):
    one, many = {}, {"file": [], "icon": []}
    with open(path, encoding="ascii") as f:
        for n, line in enumerate(f, 1):
            line = line.split("#")[0].strip()
            if not line:
                continue
            key, eq, value = (x.strip() for x in line.partition("="))
            if not eq:
                die(f"{path}:{n}: expected key = value")
            if key in many:
                many[key].append(value)
            elif key in ("name", "version", "title", "summary", "category",
                         "needs", "program"):
                one[key] = value
            else:
                die(f"{path}:{n}: what is '{key}'?")
    for k in ("name", "version", "summary", "category"):
        if not one.get(k):
            die(f"{path}: it needs a {k}")
    if not re.fullmatch(r"[a-z0-9][a-z0-9-]{0,19}", one["name"]):
        die("a name is up to 20 of a-z 0-9 and -")
    for k, n in (("version", 12), ("title", 20), ("summary", 96),
                 ("category", 12)):
        if len(one.get(k, "")) > n:
            die(f"the {k} is longer than {n}")
    return one, many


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


def build_program(folder, sources, keep=None):
    with tempfile.TemporaryDirectory() as tmp:
        objs = []
        for s in sources + [os.path.join(SDK, "lib.c")]:
            o = os.path.join(tmp, f"{len(objs)}.o")
            r = subprocess.run(["gcc", *CFLAGS, "-I", SDK, "-c",
                                os.path.join(folder, s), "-o", o])
            if r.returncode:
                sys.exit(1)
            objs.append(o)
        out = os.path.join(tmp, "app")
        r = subprocess.run(["ld", "-m", "elf_i386", "-T",
                            os.path.join(SDK, "app.ld"), "--emit-relocs",
                            "--no-warn-rwx-segments", "--gc-sections",
                            "-o", out, *objs])
        if r.returncode:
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
    if total > 2 << 20:
        die("the program is bigger than 2 MB in memory")
    where.sort()
    return struct.pack("<5I", API, size, total - size, entry, len(where)) + \
        struct.pack(f"<{len(where)}I", *where) + bytes(image)


def stroke(text):
    word, *rest = text.split()
    if word not in STROKES or len(rest) != STROKES[word]:
        die(f"icon: '{text}' is not a stroke")
    v = [int(x) for x in rest]
    if any(abs(x) > 40 for x in v):
        die(f"icon: '{text}' is too big")
    return struct.pack("<8b", KINDS.index(word), *(v + [0] * (7 - len(v))))


def pack(folder):
    one, many = read_manifest(os.path.join(folder, "package.txt"))
    parts = [(b"NAME", one["name"].encode()), (b"VERS",
             one["version"].encode()), (b"SUMM", one["summary"].encode()),
             (b"CATG", one["category"].encode()),
             (b"TITL", one.get("title", one["name"]).encode())]
    needs = [n.strip() for n in one.get("needs", "").split(",") if n.strip()]
    if len(needs) > 4:
        die("no more than 4 other packages")
    if len(many["file"]) > 8:
        die("no more than 8 files")
    if len(many["icon"]) > 16:
        die("no more than 16 strokes in an icon")
    for n in needs:
        parts.append((b"DEPS", n.encode()))
    if many["icon"]:
        parts.append((b"ICON", b"".join(stroke(s) for s in many["icon"])))
    for spec in many["file"]:
        src, _, name = spec.partition(" as ")
        name = (name or os.path.basename(src)).strip()
        if not re.fullmatch(r"[A-Za-z0-9_-][A-Za-z0-9._-]{0,30}", name):
            die(f"'{name}' will not do as a file name")
        with open(os.path.join(folder, src.strip()), "rb") as f:
            parts.append((b"FILE", name.encode() + b"\0" + f.read()))
    if one.get("program"):
        parts.append((b"PROG", build_program(folder, one["program"].split())))
    body = b"".join(t + struct.pack("<I", len(b)) + b + b"\0" * (-len(b) % 4)
                    for t, b in parts)
    return one, b"OPK1" + struct.pack("<I", 40 + len(body)) + \
        hashlib.sha256(body).digest() + body


def show(path):
    with open(path, "rb") as f:
        d = f.read()
    if d[:4] != b"OPK1" or struct.unpack_from("<I", d, 4)[0] != len(d):
        die("that is not a whole package")
    good = hashlib.sha256(d[40:]).digest() == d[8:40]
    print(f"sha-256   {d[8:40].hex()} {'ok' if good else 'DAMAGED'}")
    i = 40
    while i < len(d):
        t, n = d[i:i + 4].decode(), struct.unpack_from("<I", d, i + 4)[0]
        b = d[i + 8:i + 8 + n]
        if t == "PROG":
            api, size, bss, _, nrel = struct.unpack_from("<5I", b)
            text = f"API {api}, {size} bytes, {bss} zeroed, {nrel} fix-ups"
        elif t == "FILE":
            name, _, data = b.partition(b"\0")
            text = f"{name.decode()}, {len(data)} bytes"
        elif t == "ICON":
            text = f"{n // 8} strokes"
        else:
            text = b.decode()
        print(f"{t}      {text}")
        i += 8 + n + -n % 4


def main():
    p = argparse.ArgumentParser(description="Make an Orvix package.",
                                epilog="The top of this file has the rest.")
    p.add_argument("folder")
    p.add_argument("-o", metavar="OUT")
    p.add_argument("--show", action="store_true")
    a = p.parse_args()
    if a.show:
        show(a.folder)
        return
    one, data = pack(a.folder)
    out = a.o or f"{one['name']}-{one['version']}.opk"
    with open(out, "wb") as f:
        f.write(data)
    print(f"{out}: {len(data)} bytes")


if __name__ == "__main__":
    main()
