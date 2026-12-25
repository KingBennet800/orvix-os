"""Read and write Orvix volumes from outside, for the tests.

Deliberately a second implementation of the layout described at the top
of kernel/vol.c rather than a wrapper round it: a test that read the disk
with the code under test would agree with any mistake in it.
"""
import struct

BASE = 69632            # OV_BASE, in sectors
DATA = 32               # OV_DATA_LBA
FAT_SECS, DIR_SECS = 16, 8
BSIZE = 4096
MAGIC = b"ORVX"
SUPER = "<4sIIIIIII"    # magic version bsize blocks mounts writes stamp slot
DIRENT = "<32sIHHI"     # name size start flags stamp, before version 3
ENTRY = "<112s112sIHHI" # name from size start flags stamp, 256 bytes each


def layout(blocks, slot):
    """Byte offsets of the current allocation table and directory."""
    at = BASE + (1 if not slot else DATA + blocks * (BSIZE // 512))
    return at * 512, (at + FAT_SECS) * 512


def parse(disk, trash=None):
    """The files on a disk image, or None if there is no volume on it. A
    folder is a name that ends in a slash. `trash`, if given, is filled with
    where what is in the trash was. Raises ValueError for a volume that
    contradicts itself."""
    sb = struct.unpack_from(SUPER, disk, BASE * 512)
    magic, version, bsize, blocks, slot = sb[0], sb[1], sb[2], sb[3], sb[7]
    if magic != MAGIC:
        return None
    if bsize != BSIZE or version not in (1, 2, 3):
        raise ValueError(f"version {version}, block size {bsize}")
    fat_at, dir_at = layout(blocks, slot if version > 1 else 0)
    fat = struct.unpack_from(f"<{blocks}H", disk, fat_at)
    files, seen = {}, set()

    def chain(name, b):
        data = b""
        while b != 0xffff:
            if b >= blocks or b in seen or not fat[b]:
                raise ValueError(f"{name}: bad block {b}")
            seen.add(b)
            at = (BASE + DATA) * 512 + b * BSIZE
            data += disk[at:at + BSIZE]
            b = fat[b]
        return data

    if version < 3:
        ents = [struct.unpack_from(DIRENT, disk, dir_at + i * 64)
                for i in range(64)]
        ents = [(e[0], b"") + e[1:] for e in ents]
    else:
        start, n = struct.unpack_from("<II", disk, BASE * 512 + 64)
        d = chain("the directory", start)
        if len(d) != (n * 256 + BSIZE - 1) // BSIZE * BSIZE:
            raise ValueError(f"{n} entries in {len(d)} bytes")
        ents = [struct.unpack_from(ENTRY, d, i * 256) for i in range(n)]
    for name, was, size, b, flags, _ in ents:
        if not flags & 1:
            continue
        name = name.split(b"\0")[0].decode()
        if flags & 2:
            files[name + "/"] = b""
            if size or b != 0xffff:
                raise ValueError(f"{name}: a folder with something in it")
        else:
            data = chain(name, b)
            if len(data) < size or len(data) >= size + BSIZE:
                raise ValueError(f"{name}: {size} bytes in {len(data)}")
            files[name] = data[:size]
        if trash is not None and was.strip(b"\0"):
            trash[name] = was.split(b"\0")[0].decode()
    for name in files if version > 2 else ():
        up = name.rstrip("/").rpartition("/")[0]
        if up and up + "/" not in files:
            raise ValueError(f"{name}: its folder is not there")
    if {b for b in range(blocks) if fat[b]} != seen:
        raise ValueError("blocks are marked used that nothing uses")
    return files


def read(path):
    with open(path, "rb") as f:
        return parse(f.read())


def version(disk):
    return struct.unpack_from("<I", disk, BASE * 512 + 4)[0]


def write_v1(disk, files, blocks=4096, version=1):
    """Lay a version 1 volume into a bytearray, as last year's kernel did:
    one set of tables, data packed from block 0. With slot A in use, that
    is a version 2 volume as well."""
    if len(files) > 64:
        raise ValueError("version 1 had room for 64 files")
    fat, ents, b = [0] * (FAT_SECS * 256), b"", 0
    for name, data in files.items():
        n = (len(data) + BSIZE - 1) // BSIZE
        ents += struct.pack(DIRENT, name.encode(), len(data),
                            b if n else 0xffff, 1, 0).ljust(64, b"\0")
        for k in range(n):
            fat[b + k] = b + k + 1 if k < n - 1 else 0xffff
        at = (BASE + DATA) * 512 + b * BSIZE
        disk[at:at + len(data)] = data
        b += n
    fat_at, dir_at = layout(blocks, 0)
    struct.pack_into(f"<{len(fat)}H", disk, fat_at, *fat)
    disk[dir_at:dir_at + DIR_SECS * 512] = ents.ljust(DIR_SECS * 512, b"\0")
    struct.pack_into(SUPER, disk, BASE * 512, MAGIC, version, BSIZE, blocks,
                     3, 9, 0, 0)
    disk[BASE * 512 + 32:BASE * 512 + 37] = b"Orvix"


def write_v3(disk, files, blocks=4096):
    """The same as version 3 has it, for more files than that."""
    fat, ents, b = [0] * (FAT_SECS * 256), [], 0

    def put(data):
        nonlocal b
        n, first = (len(data) + BSIZE - 1) // BSIZE, b
        for k in range(n):
            fat[b + k] = b + k + 1 if k < n - 1 else 0xffff
        at = (BASE + DATA) * 512 + b * BSIZE
        disk[at:at + n * BSIZE] = data.ljust(n * BSIZE, b"\0")
        b += n
        return first if n else 0xffff

    ups = {n[:i] for n in files for i, c in enumerate(n) if c == "/"}
    for name in sorted(ups):
        ents.append((name, 0, 0xffff, 3))
    for name, data in files.items():
        ents.append((name, len(data), put(data), 1))
    start = put(b"".join(
        struct.pack(ENTRY, name.encode(), b"", size, first, flags,
                    0).ljust(256, b"\0") for name, size, first, flags in ents))
    struct.pack_into(f"<{len(fat)}H", disk, layout(blocks, 0)[0], *fat)
    struct.pack_into(SUPER, disk, BASE * 512, MAGIC, 3, BSIZE, blocks,
                     3, 9, 0, 0)
    disk[BASE * 512 + 32:BASE * 512 + 37] = b"Orvix"
    struct.pack_into("<II", disk, BASE * 512 + 64, start, len(ents))
