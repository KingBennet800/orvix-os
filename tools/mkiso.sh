#!/bin/sh
# Orvix OS - build the shareable disc image.
#
#     make iso
#     ./tools/mkiso.sh [-o OUT] [-w WAD] [--no-wad]
#
# One file that boots on anything: BIOS or UEFI firmware, Intel or AMD,
# burned to a disc or written straight to a USB stick with dd. It
# carries the game data, and it picks the monitor's own resolution
# rather than assuming one.
#
# ---- how one image manages all of that -------------------------------
#
#   BIOS      El Torito, floppy emulation. The BIOS presents the disc as
#             drive 0x00 with 512-byte sectors, so the same two-stage
#             bootloader the hard-disk image uses works unchanged, with
#             no "no-emulation" special case anywhere in it.
#
#             Deliberately no -boot-info-table: that option overwrites
#             bytes 8 to 63 of the boot image with a table isolinux
#             expects, and bytes 8 to 63 of ours are stage 1's code. The
#             symptom is a disc that prints "Booting from DVD/CD..." and
#             then stops, with nothing else to go on.
#
#   UEFI      a second El Torito entry pointing at an EFI System
#             Partition -- a FAT image inside the ISO holding
#             EFI/BOOT/BOOTX64.EFI. Firmware looks for exactly that and
#             ignores the BIOS entry entirely.
#
#   USB       isohybrid. xorriso writes an MBR whose partition covers
#             the whole ISO, plus a GPT whose second entry points at the
#             EFI image inside it. A firmware reading the stick as a
#             disk finds a partition table either way, which is what
#             most of them insist on before they will boot from USB.
#
#   AMD       nothing special -- but worth saying, because the usual
#             reason an image boots on Intel and not AMD is a loader
#             that assumed a chipset. Orvix's loaders use only firmware
#             services and architectural instructions.
#
#   USB input Orvix drives xHCI (USB 3 and the USB 2 ports behind it,
#             which is every machine built since about 2012) and EHCI
#             (USB 2, including devices behind the rate-matching hub
#             Intel chipsets hide inside the controller). It does not
#             drive UHCI or OHCI, so on a machine old enough to have
#             only USB 1.1, a USB keyboard will not come up and the
#             PS/2 ports are the way in. If no USB keyboard appears,
#             the desktop runs `usb` by itself after five seconds and
#             leaves the reason on screen.
#
#   Screen    not decided here. Both loaders ask the firmware what the
#             attached monitor offers and take the largest mode that
#             fits in memory -- the desktop composites into a buffer of
#             four bytes a pixel, so a bigger screen costs real RAM.
#             EFI/BOOT/display.cfg overrides that with a line of the
#             form WIDTHxHEIGHT.
set -eu

OUT=build/orvix.iso
WAD=${WAD:-doom/DOOM1.WAD}

while [ $# -gt 0 ]; do
	case "$1" in
	-o|--out)    OUT=$2; shift 2 ;;
	-w|--wad)    WAD=$2; shift 2 ;;
	--no-wad)    WAD=""; shift ;;
	-h|--help)   sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
	-*) echo "mkiso: unknown option $1" >&2; exit 2 ;;
	*)  OUT=$1; shift ;;		# the Makefile passes it this way
	esac
done

# Where the build put things, which is not necessarily where the disc
# is going: -o may well point at a USB stick's mount point or /tmp.
BUILD=${BUILD:-build}

# ---- what this needs, said once and clearly --------------------------
missing=""
for t in xorriso mkfs.vfat mmd mcopy; do
	command -v "$t" >/dev/null 2>&1 || missing="$missing $t"
done
if [ -n "$missing" ]; then
	echo "mkiso: missing tools:$missing" >&2
	echo "       Fedora: sudo dnf install xorriso dosfstools mtools" >&2
	echo "       Debian: sudo apt install xorriso dosfstools mtools" >&2
	exit 1
fi

FLP=$BUILD/orvix.flp
EFI=$BUILD/BOOTX64.EFI
KERNEL=$BUILD/kernel.bin

for f in "$FLP" "$EFI" "$KERNEL"; do
	[ -f "$f" ] || { echo "mkiso: missing $f (run make first)" >&2; exit 1; }
done

STAGE=$BUILD/iso
ESP=$BUILD/iso-esp.img
rm -rf "$STAGE" "$ESP"
mkdir -p "$STAGE/EFI/BOOT" "$STAGE/boot"

# ---- the EFI system partition ----------------------------------------
# Sized to what actually goes in it, rounded up, with room to spare.
NEED=$(( $(stat -c%s "$EFI") + $(stat -c%s "$KERNEL") + 65536 ))
if [ -n "$WAD" ] && [ -f "$WAD" ]; then
	NEED=$(( NEED + $(stat -c%s "$WAD") ))
fi
ESP_MIB=$(( NEED / 1048576 + 3 ))
[ "$ESP_MIB" -lt 8 ] && ESP_MIB=8

# FAT16, not FAT32: FAT32 needs at least 65525 clusters to be valid, and
# an ESP of this size cannot have that many. mkfs.vfat will make the
# filesystem anyway if told to, and firmware then silently refuses to
# boot from it -- no message, no entry in the menu, nothing to go on.
#
# FAT16 is itself only valid between 4085 and 65524 clusters, so the
# cluster size has to be chosen to land inside that window for whatever
# size the partition came out:
#
#   -s 1   512-byte clusters, 2048 per MiB -- good up to 31 MiB
#   -s 2     1 KiB clusters, 1024 per MiB -- good from 4 MiB to 63 MiB
#
# The second is what a build carrying the 4 MiB game data needs.
if [ "$ESP_MIB" -le 31 ]; then
	CLUSTER=1
else
	CLUSTER=2
fi

dd if=/dev/zero of="$ESP" bs=1M count="$ESP_MIB" status=none
mkfs.vfat -F 16 -s "$CLUSTER" -n ORVIXEFI "$ESP" >/dev/null

mmd -i "$ESP" ::/EFI ::/EFI/BOOT
mcopy -i "$ESP" "$EFI" ::/EFI/BOOT/BOOTX64.EFI
mcopy -i "$ESP" "$KERNEL" ::/EFI/BOOT/kernel.bin

cat > "$BUILD/display.cfg" <<'CFG'
# Orvix display resolution: the first WIDTHxHEIGHT line wins.
#
# With no line here, Orvix takes the largest mode your display offers,
# bounded by how much memory there is to back it -- the desktop
# composites into a buffer of four bytes a pixel, so a bigger screen
# costs real memory. Roughly: 64 MB of RAM reaches 1920x1200, and
# 256 MB reaches the 2560x1600 ceiling.
#
# Shapes no monitor ever had are skipped, which is why a firmware
# offering 2048x2048 does not get picked over a real widescreen mode.
#
# The loader prints every mode your firmware offers while it boots. If
# the one you ask for is not among them it says so and chooses for you.
#
# To change it, mount the EFI partition of the stick:
#     sudo mount /dev/sdX1 /mnt
#     sudo nano /mnt/EFI/BOOT/display.cfg
#     sudo umount /mnt
#
# 1920x1080
CFG
mcopy -i "$ESP" "$BUILD/display.cfg" ::/EFI/BOOT/display.cfg

if [ -n "$WAD" ] && [ -f "$WAD" ]; then
	mcopy -i "$ESP" "$WAD" ::/EFI/BOOT/DOOM1.WAD
	echo "  game data:  $(basename "$WAD"), $(( $(stat -c%s "$WAD") / 1024 )) KiB"
else
	echo "  game data:  none (Doom will say so when opened)"
fi

# ---- what goes on the disc itself ------------------------------------
cp "$FLP" "$STAGE/boot/orvix.flp"
cp "$ESP" "$STAGE/boot/efi.img"
cp "$EFI" "$STAGE/EFI/BOOT/BOOTX64.EFI"
cp "$KERNEL" "$STAGE/EFI/BOOT/kernel.bin"
cp "$BUILD/display.cfg" "$STAGE/EFI/BOOT/display.cfg"
if [ -n "$WAD" ] && [ -f "$WAD" ]; then
	cp "$WAD" "$STAGE/EFI/BOOT/DOOM1.WAD"
fi

cat > "$STAGE/README.TXT" <<'README'
Orvix OS
========

A 32-bit operating system written from scratch: its own bootloader,
its own kernel, its own desktop. No Linux, no BSD, no libc.


To try it
---------

In a virtual machine, point the VM at this .iso file as a CD and
start it. Give it at least 64 MB of memory; more and it will use a
larger screen mode.

On real hardware, write the whole file to a USB stick:

    Linux    sudo dd if=orvix.iso of=/dev/sdX bs=4M status=progress
             (sdX is the STICK, not a partition, and not your disk)
    Windows  Rufus, in "DD image" mode
    macOS    sudo dd if=orvix.iso of=/dev/rdiskN bs=4m

then boot from it. It works with UEFI firmware and with an old BIOS,
on Intel and on AMD.

Nothing is installed and nothing on the machine is written to. Orvix
runs entirely from the stick and from memory.


The screen
----------

Orvix asks your firmware what the monitor offers and takes the largest
mode it has the memory to back. The desktop composites into a buffer
of four bytes per pixel, so a bigger screen costs real RAM: 64 MB
reaches 1920x1200, and 256 MB reaches the 2560x1600 ceiling.

To choose a mode yourself, edit EFI/BOOT/display.cfg on the stick and
put a line in it like

    1600x900

The loader lists every mode your firmware offers while it boots, so if
the one you want is not being picked you can see whether it is even on
offer.


Keyboards and mice
------------------

PS/2 works everywhere. For USB, Orvix drives xHCI and EHCI, which
between them cover every machine built since about 2002. A machine old
enough to have only USB 1.1 (UHCI or OHCI) will need its PS/2 ports.

If no USB keyboard comes up, the desktop notices after five seconds,
runs `usb` by itself and leaves the explanation on screen -- the one
diagnostic you cannot be asked to type on a keyboard that is not
working.


What to do once it starts
-------------------------

The dock along the bottom is the launcher. Open a Terminal and type
`help`.

    keys     every keyboard shortcut and mouse gesture there is
    pkg      more applications. The App Store on the dock has them too
    fb       what screen mode it picked, and why
    usb      what it found on the USB bus
    about    what the machine is running on
    doom     yes, really

Windows snap: drag one to the top or a side, or use Alt with the arrow
keys. Alt-drag moves a window from anywhere inside it, and any edge or
corner resizes.
README

# ---- the ISO ---------------------------------------------------------
xorriso -as mkisofs \
	-iso-level 3 \
	-volid "ORVIX" \
	-appid "Orvix OS" \
	-full-iso9660-filenames \
	-eltorito-boot boot/orvix.flp \
	-eltorito-catalog boot/boot.cat \
	-eltorito-alt-boot \
	-e boot/efi.img \
	-no-emul-boot \
	-isohybrid-gpt-basdat \
	-o "$OUT" "$STAGE" 2>&1 | grep -E "ISO image produced|FAILURE|WARNING" | sed 's/^/    /' || true

rm -rf "$STAGE"

# ---- say what came out, and check it ---------------------------------
SIZE=$(stat -c%s "$OUT")

# Both boot entries have to be in the catalogue. A disc that is missing
# one still boots on whichever firmware the other suits, so the fault
# only shows up on someone else's machine.
entries=$(xorriso -indev "$OUT" -report_el_torito plain 2>/dev/null \
	  | grep -c "^El Torito boot img" || true)

echo ""
echo "  Orvix OS disc ready: $OUT ($(( SIZE / 1048576 )) MiB)"
echo "    BIOS   El Torito floppy emulation"
echo "    UEFI   EFI system partition, ${ESP_MIB} MiB"
echo "    USB    dd it to a stick: isohybrid MBR + GPT"
echo "    boot entries found: $entries (expect 2)"
if [ "$entries" -lt 2 ]; then
	echo "    WARNING: only $entries boot entry; this disc will not boot" >&2
	echo "             on every machine. Check the xorriso output above." >&2
fi
echo ""
