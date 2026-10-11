#!/usr/bin/env python3
"""Stamp an MBR partition table into an Orvix disk image.

    python3 tools/mkmbr.py <image> <esp-lba> <esp-count> <vol-lba> <vol-count>

Orvix itself does not need a partition table: the bootloader reads
absolute LBAs and there is no filesystem under the kernel. The table is
there for two other readers.

  * Some BIOSes refuse to boot a USB stick whose first sector has no
    table with an active entry. The active entry is the Orvix volume,
    because that is the partition the machine actually runs from.

  * UEFI firmware looks for a FAT partition to find \\EFI\\BOOT\\BOOTX64.EFI
    in. That is the first entry, and it is typed 0x0C -- FAT32 with LBA
    addressing -- rather than 0xEF. 0xEF is the correct type for an EFI
    system partition and is what a GPT disk would use; on an MBR disk,
    0x0C is what every firmware this has been tested against actually
    accepts, including the ones that ignore 0xEF entirely.

Stage 1 occupies well under 446 bytes, so the table does not collide
with it.
"""
import sys

PART_OFFSET = 446
TYPE_FAT_LBA = 0x0C     # what firmware looks in for the EFI application
TYPE_NON_FS  = 0xDA     # "non-filesystem data" -- honest: there is no FS here
HEADS, SPT = 16, 63     # the geometry PC BIOSes assume for small disks


def chs(lba):
    """Pack an LBA into the three legacy CHS bytes, clamped at the maximum."""
    cyl, rem = divmod(lba, HEADS * SPT)
    head, sec = divmod(rem, SPT)
    sec += 1
    if cyl > 1023:
        return bytes((0xFE, 0xFF, 0xFF))
    return bytes((head, ((cyl >> 2) & 0xC0) | sec, cyl & 0xFF))


def entry(start, count, ptype, active):
    e = (bytes((0x80 if active else 0x00,))
         + chs(start)
         + bytes((ptype,))
         + chs(start + count - 1)
         + start.to_bytes(4, "little")
         + count.to_bytes(4, "little"))
    assert len(e) == 16
    return e


def main(path, esp_lba, esp_count, vol_lba, vol_count):
    table = (entry(esp_lba, esp_count, TYPE_FAT_LBA, active=False)
             + entry(vol_lba, vol_count, TYPE_NON_FS, active=True)
             + bytes(32))               # two empty entries
    assert len(table) == 64

    with open(path, "r+b") as f:
        f.seek(PART_OFFSET)
        f.write(table)
        f.seek(510)
        if f.read(2) != b"\x55\xaa":
            sys.exit(f"{path}: missing 0x55AA boot signature")

    print(f"  partition table: EFI {esp_lba}..{esp_lba + esp_count - 1}, "
          f"Orvix volume {vol_lba}..{vol_lba + vol_count - 1} (active)")


if __name__ == "__main__":
    main(sys.argv[1], *(int(a) for a in sys.argv[2:6]))
