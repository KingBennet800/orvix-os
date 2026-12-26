#!/usr/bin/env python3
"""Make a CD image start from a USB stick as well, and keep files there.

    python3 tools/mkstick.py <iso> <stage1.bin> <vol-lba> <vol-count>

A disc is started by way of El Torito, and that is all that is in what
xorriso makes. A stick with the same bytes on it is a disk to the firmware,
which looks at the first sector instead. An ISO leaves that one free, so it
gets the boot sector of a disk with Orvix on it:

  * Stage 1 loads stage 2 from wherever the slot in it says, and the kernel
    is 31 sectors on. That is how the floppy image for El Torito is laid
    out, so the slot points into that, and nothing is there twice.

  * The partition table has the EFI partition, which is also inside the
    ISO, for UEFI; and the Orvix volume, which is behind it. The volume is
    not in the file. Orvix makes it on the stick when it first starts.
"""
import struct
import sys

import mkmbr

ISO = 2048 // 512
SLOT = 404                      # see the end of boot/stage1.S
HOME = 409
LBA = 420


def boot_images(d):
    """Where the two images are that the boot catalog has: floppy, EFI."""
    def sector(n):
        return d[n * 2048:(n + 1) * 2048]
    assert sector(17)[7:30] == b"EL TORITO SPECIFICATION", "no boot record"
    cat = sector(struct.unpack_from("<I", sector(17), 0x47)[0])
    assert cat[32] == 0x88 and cat[96] == 0x88 and cat[65] == 0xEF
    count = struct.unpack_from("<H", cat, 96 + 6)[0]
    return (struct.unpack_from("<I", cat, 32 + 8)[0] * ISO,
            struct.unpack_from("<I", cat, 96 + 8)[0] * ISO, count)


def main(path, stage1, vol_lba, vol_count):
    with open(path, "rb") as f:
        d = f.read()
    with open(stage1, "rb") as f:
        s = bytearray(f.read())
    assert len(s) == 512 and s[SLOT:SLOT + 4] == b"SLT1"
    assert not any(d[:512]), f"{path}: the first sector is in use"
    flp, esp, count = boot_images(d)
    assert d[flp * 512:flp * 512 + 440] == bytes(s[:440]), "not our floppy"
    # The kernel's own idea of what is free: see kernel/update.c.
    assert len(d) // 512 <= 67584, "too long: it would run into the volume"
    slot = flp + 1
    s[HOME:HOME + 3] = slot.to_bytes(3, "little")
    s[LBA:LBA + 4] = slot.to_bytes(4, "little")
    s[446:510] = (mkmbr.entry(esp, count, mkmbr.TYPE_FAT_LBA, False)
                  + mkmbr.entry(vol_lba, vol_count, mkmbr.TYPE_NON_FS, True)
                  + bytes(32))
    with open(path, "r+b") as f:
        f.write(s)
    print(f"  as a stick: system at sector {slot}, EFI partition at {esp}, "
          f"files from {vol_lba}")


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    main(*sys.argv[1:3], *map(int, sys.argv[3:]))
