#!/usr/bin/env python3
"""Pack the kernel for the disk: see boot/unzip.S.

    python3 tools/mkkernel.py <kernel.raw> <unzip.bin> <kernel.bin>
"""
import struct
import sys
import zlib


def main(raw, stub, out):
    with open(raw, "rb") as f:
        raw = f.read()
    with open(stub, "rb") as f:
        stub = bytearray(f.read())
    z = zlib.compress(raw, 9)
    z += bytes(-(len(stub) + len(z)) % 4)
    at = stub.index(b"PACK") + 4
    struct.pack_into("<IIII", stub, at, len(stub) + len(z), len(z), len(raw),
                     zlib.adler32(raw))
    with open(out, "wb") as f:
        f.write(raw[:512] + stub + z)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
