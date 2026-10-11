#!/usr/bin/env bash
#
# Orvix OS - write the bootable image to a USB stick.
#
# Lists the removable disks it can find, lets you pick one, and refuses
# to touch anything that looks like it belongs to the running system.
# Writing is destructive, so it asks twice and tells you exactly what it
# is about to erase.
#
#   ./tools/make-usb.sh              pick from removable disks
#   ./tools/make-usb.sh /dev/sdb     name the device outright
#   ./tools/make-usb.sh --all        also list fixed disks (dangerous)
#
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMG="$ROOT/build/orvix.img"

bold=$'\e[1m'; dim=$'\e[2m'; red=$'\e[31m'; grn=$'\e[32m'; off=$'\e[0m'

die()  { printf '%s\n' "${red}error:${off} $*" >&2; exit 1; }
note() { printf '%s\n' "${dim}$*${off}"; }

# ---------------------------------------------------------------- #
# The image
# ---------------------------------------------------------------- #
[ -f "$IMG" ] || die "no image at $IMG — run 'make' first"

IMG_BYTES=$(stat -c%s "$IMG")
IMG_MIB=$(( IMG_BYTES / 1024 / 1024 ))

# A sanity check that we are about to write something bootable.
sig=$(dd if="$IMG" bs=1 skip=510 count=2 status=none | od -An -tx1 | tr -d ' \n')
[ "$sig" = "55aa" ] || die "$IMG has no 0x55AA boot signature — is it the right file?"

# ---------------------------------------------------------------- #
# Which disk is the system on? Never offer it.
# ---------------------------------------------------------------- #
system_disks() {
    local mp src
    for mp in / /boot /boot/efi /var /home; do
        src=$(findmnt -no SOURCE "$mp" 2>/dev/null || true)
        [ -n "$src" ] || continue
        src=${src%%\[*}                      # strip any btrfs subvolume
        lsblk -no PKNAME "$src" 2>/dev/null || true
        lsblk -no NAME   "$src" 2>/dev/null || true
    done | sed 's#^#/dev/#' | sort -u
}

SYSTEM_DISKS=$(system_disks)

is_system_disk() {
    local d=$1
    grep -qx -- "$d" <<<"$SYSTEM_DISKS"
}

# ---------------------------------------------------------------- #
# Candidate devices
# ---------------------------------------------------------------- #
SHOW_ALL=0
TARGET=""
for arg in "$@"; do
    case "$arg" in
        --all) SHOW_ALL=1 ;;
        -h|--help) sed -n '2,14p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        /dev/*) TARGET="$arg" ;;
        *) die "unrecognised argument '$arg'" ;;
    esac
done

mapfile -t ROWS < <(
    lsblk -dn -o NAME,SIZE,TRAN,RM,HOTPLUG,MODEL --bytes |
    while read -r name size tran rm hotplug model; do
        dev="/dev/$name"
        [ "$SHOW_ALL" = 1 ] || [ "$tran" = "usb" ] || [ "$rm" = "1" ] || continue
        is_system_disk "$dev" && continue
        printf '%s|%s|%s|%s\n' "$dev" "$size" "${tran:-?}" "${model:-unknown}"
    done
)

if [ -z "$TARGET" ]; then
    if [ "${#ROWS[@]}" -eq 0 ]; then
        echo "No removable disks found."
        echo "Plug the stick in and try again, or pass the device explicitly:"
        echo "    $0 /dev/sdX"
        [ "$SHOW_ALL" = 0 ] && echo "('$0 --all' also lists fixed disks.)"
        exit 1
    fi

    echo
    echo "${bold}Removable disks${off}"
    i=1
    for row in "${ROWS[@]}"; do
        IFS='|' read -r dev bytes tran model <<<"$row"
        printf '  %d) %-10s %6s MiB  %-5s %s\n' \
               "$i" "$dev" "$(( bytes / 1024 / 1024 ))" "$tran" "$model"
        mounts=$(lsblk -nro MOUNTPOINT "$dev" | grep -v '^$' | paste -sd' ' -)
        [ -n "$mounts" ] && printf '     %smounted at: %s%s\n' "$dim" "$mounts" "$off"
        i=$(( i + 1 ))
    done
    echo

    read -rp "Which one? [1-${#ROWS[@]}, or q to quit] " pick
    [[ "$pick" =~ ^[0-9]+$ ]] || { echo "Nothing written."; exit 0; }
    [ "$pick" -ge 1 ] && [ "$pick" -le "${#ROWS[@]}" ] || die "no such choice"
    IFS='|' read -r TARGET _ _ _ <<<"${ROWS[$(( pick - 1 ))]}"
fi

# ---------------------------------------------------------------- #
# Validate the target
# ---------------------------------------------------------------- #
[ -b "$TARGET" ] || die "$TARGET is not a block device"

# A partition has a parent; a whole disk does not. The -d matters:
# without it lsblk also reports the child partitions, whose PKNAME is
# the disk, and every whole disk looks like a partition.
if [ -n "$(lsblk -dno PKNAME "$TARGET" 2>/dev/null)" ]; then
    die "$TARGET is a partition — pass the whole disk (e.g. ${TARGET%%[0-9]*})"
fi
is_system_disk "$TARGET" && die "$TARGET holds a mounted system filesystem; refusing"

DEV_BYTES=$(lsblk -bdno SIZE "$TARGET")
[ "$DEV_BYTES" -ge "$IMG_BYTES" ] || \
    die "$TARGET is smaller than the image ($DEV_BYTES < $IMG_BYTES bytes)"

MODEL=$(lsblk -dno MODEL "$TARGET" | sed 's/ *$//')
MOUNTS=$(lsblk -nro MOUNTPOINT "$TARGET" | grep -v '^$' | paste -sd' ' -)

echo
echo "${bold}About to erase${off}"
printf '  device   %s  (%s)\n' "$TARGET" "${MODEL:-unknown}"
printf '  size     %s MiB\n' "$(( DEV_BYTES / 1024 / 1024 ))"
[ -n "$MOUNTS" ] && printf '  mounted  %s\n' "$MOUNTS"
printf '  writing  %s (%s MiB)\n' "$IMG" "$IMG_MIB"
echo
echo "${red}Everything on $TARGET will be destroyed.${off}"
read -rp "Type the device name to confirm: " confirm
[ "$confirm" = "$TARGET" ] || { echo "Nothing written."; exit 0; }

# ---------------------------------------------------------------- #
# Unmount, write, verify
# ---------------------------------------------------------------- #
if [ -n "$MOUNTS" ]; then
    note "unmounting $TARGET ..."
    while read -r mp; do
        [ -n "$mp" ] && sudo umount "$mp"
    done < <(lsblk -nro MOUNTPOINT "$TARGET")
fi

note "writing ..."
sudo dd if="$IMG" of="$TARGET" bs=4M conv=fsync status=progress
sudo sync

note "verifying ..."
if sudo cmp -s -n "$IMG_BYTES" "$IMG" "$TARGET"; then
    echo "${grn}done${off} — $TARGET now boots Orvix OS."
else
    die "verify failed: what is on the stick does not match the image"
fi

cat <<EOF

To boot it:
  - Enable CSM / Legacy Boot in firmware. Orvix is BIOS-only and will
    not start from pure UEFI.
  - Disable Secure Boot; it blocks unsigned legacy boot on many machines.
  - In the boot menu pick the entry WITHOUT a "UEFI:" prefix.

To use the stick normally again:
  sudo wipefs -a $TARGET  &&  sudo mkfs.vfat $TARGET
EOF
