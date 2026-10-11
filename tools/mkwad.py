#!/usr/bin/env python3
"""Write a Doom WAD into the disk image's game-data region.

    python3 tools/mkwad.py <image> <lba> <wad>

The WAD is game data, not source and not a file. At four megabytes it
would dominate a sixteen-megabyte volume that is rewritten in full on
every sync, and nothing ever writes to it -- so it gets its own region
past the volume's maximum extent, and kernel/wadsrc.c reads it with
ata_read() a block at a time.

The region starts with a 512-byte header, so that a stale boot_info
field or a region that was never written cannot be mistaken for game
data. Its layout is spelled out byte by byte here and again in
kernel/wadsrc.c, because the two halves are in different languages and
nothing checks them against each other:

    0   magic     "ORVIXWAD"
    8   version   1
    12  length    payload bytes
    16  crc32     of the payload
    20  reserved  three words
    32  name      the WAD's filename, NUL padded

The payload follows at offset 512.
"""
import os
import sys
import zlib

MAGIC = b"ORVIXWAD"
HEADER = 512
NAME_AT = 32
NAME_MAX = 24


def main():
    if len(sys.argv) != 4:
        sys.exit("usage: mkwad.py <image> <lba> <wad>")

    image, lba, wad = sys.argv[1], int(sys.argv[2]), sys.argv[3]

    with open(wad, "rb") as fh:
        payload = fh.read()
    if payload[:4] not in (b"IWAD", b"PWAD"):
        sys.exit("mkwad: %s does not start with IWAD or PWAD" % wad)

    name = os.path.basename(wad).encode()[:NAME_MAX - 1]

    head = bytearray(HEADER)
    head[0:8] = MAGIC
    head[8:12] = (1).to_bytes(4, "little")
    head[12:16] = len(payload).to_bytes(4, "little")
    head[16:20] = (zlib.crc32(payload) & 0xffffffff).to_bytes(4, "little")
    # Slice-assign by the length of what is being written, not by the
    # width of the field: `head[32:32+23] = name` replaces 23 bytes with
    # however many `name` has, which SHRINKS the bytearray and lands the
    # payload short of the sector boundary.
    head[NAME_AT:NAME_AT + len(name)] = name
    assert len(head) == HEADER, "header must stay exactly one sector"

    size = os.path.getsize(image)
    end = lba * 512 + HEADER + len(payload)
    if end > size:
        sys.exit("mkwad: %s needs %d bytes, the image holds %d"
                 % (wad, end, size))

    with open(image, "r+b") as fh:
        fh.seek(lba * 512)
        fh.write(head)
        fh.write(payload)

    print("    %s  %d bytes at LBA %d (crc %08x)"
          % (os.path.basename(wad), len(payload), lba,
             zlib.crc32(payload) & 0xffffffff))


main()
