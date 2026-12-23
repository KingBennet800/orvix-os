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
DIRENT = "<32sIHHI"     # name size start flags stamp


def layout(blocks, slot):
    """Byte offsets of the current allocation table and directory."""
    at = BASE + (1 if not slot else DATA + blocks * (BSIZE // 512))
    return at * 512, (at + FAT_SECS) * 512


def parse(disk):
    """The files on a disk image, or None if there is no volume on it.
    Raises ValueError for one that contradicts itself."""
    sb = struct.unpack_from(SUPER, disk, BASE * 512)
    magic, version, bsize, blocks, slot = sb[0], sb[1], sb[2], sb[3], sb[7]
    if magic != MAGIC:
        return None
    if bsize != BSIZE or version not in (1, 2):
        raise ValueError(f"version {version}, block size {bsize}")
    fat_at, dir_at = layout(blocks, slot if version == 2 else 0)
    fat = struct.unpack_from(f"<{blocks}H", disk, fat_at)
    files, seen = {}, set()
    for i in range(64):
        name, size, b, flags, _ = struct.unpack_from(DIRENT, disk,
                                                     dir_at + i * 64)
        if not flags & 1:
            continue
        name = name.split(b"\0")[0].decode()
        data = b""
        while b != 0xffff:
            if b >= blocks or b in seen or not fat[b]:
                raise ValueError(f"{name}: bad block {b}")
            seen.add(b)
            at = (BASE + DATA) * 512 + b * BSIZE
            data += disk[at:at + BSIZE]
            b = fat[b]
        if len(data) < size or len(data) >= size + BSIZE:
            raise ValueError(f"{name}: {size} bytes in {len(data)}")
        files[name] = data[:size]
    return files


def read(path):
    with open(path, "rb") as f:
        return parse(f.read())


def write_v1(disk, files, blocks=4096):
    """Lay a version 1 volume into a bytearray, as last year's kernel did:
    one set of tables, data packed from block 0."""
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
    struct.pack_into(SUPER, disk, BASE * 512, MAGIC, 1, BSIZE, blocks,
                     3, 9, 0, 0)
    disk[BASE * 512 + 32:BASE * 512 + 37] = b"Orvix"
