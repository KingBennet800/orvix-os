#!/usr/bin/env bash
#
# Orvix OS - check that a USB stick really is bootable.
#
# Reads only. Nothing is written to the device at any point: the single
# privileged step is a `dd` that copies the first few megabytes off the
# stick, and everything after that works on that copy. The copy is then
# booted in QEMU, which is the only check that actually proves the thing
# boots rather than merely looking right.
#
#   ./tools/verify-usb.sh              pick from removable disks
#   ./tools/verify-usb.sh /dev/sdb     name the device outright
#
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMG="$ROOT/build/orvix.img"
WORK="${TMPDIR:-/tmp}/orvix-verify.$$"

bold=$'\e[1m'; dim=$'\e[2m'; red=$'\e[31m'; grn=$'\e[32m'; ylw=$'\e[33m'
off=$'\e[0m'

pass=0
fail=0
booted=0

ok()   { printf '  %s  %s\n' "${grn}pass${off}" "$*"; pass=$((pass + 1)); }
bad()  { printf '  %s  %s\n' "${red}FAIL${off}" "$*"; fail=$((fail + 1)); }
warn() { printf '  %s  %s\n' "${ylw}note${off}" "$*"; }
die()  { printf '%s\n' "${red}error:${off} $*" >&2; exit 1; }

# Fedora's names, then Debian's and Ubuntu's.
OVMF=/usr/share/edk2/ovmf/OVMF_CODE.fd
OVMF_VARS=/usr/share/edk2/ovmf/OVMF_VARS.fd
if [ ! -f "$OVMF" ] && [ -f /usr/share/OVMF/OVMF_CODE_4M.fd ]; then
    OVMF=/usr/share/OVMF/OVMF_CODE_4M.fd
    OVMF_VARS=/usr/share/OVMF/OVMF_VARS_4M.fd
fi

cleanup() { rm -rf "$WORK"; }
trap cleanup EXIT

[ -f "$IMG" ] || die "no image at $IMG - run 'make' first"
IMG_BYTES=$(stat -c%s "$IMG")

# ---------------------------------------------------------------- #
# Which disk?
# ---------------------------------------------------------------- #
system_disks() {
    local mp src
    for mp in / /boot /boot/efi /var /home; do
        src=$(findmnt -no SOURCE "$mp" 2>/dev/null || true)
        [ -n "$src" ] || continue
        src=${src%%\[*}
        lsblk -no PKNAME "$src" 2>/dev/null || true
        lsblk -no NAME   "$src" 2>/dev/null || true
    done | sed 's#^#/dev/#' | sort -u
}
SYSTEM_DISKS=$(system_disks)

TARGET="${1:-}"
if [ -z "$TARGET" ]; then
    mapfile -t cands < <(lsblk -dno NAME,RM | awk '$2==1 {print "/dev/"$1}')
    [ "${#cands[@]}" -gt 0 ] || die "no removable disks found"
    if [ "${#cands[@]}" -eq 1 ]; then
        TARGET="${cands[0]}"
    else
        printf '%s\n' "${bold}Removable disks${off}"
        for i in "${!cands[@]}"; do
            printf '  %d) %s  %s\n' $((i + 1)) "${cands[$i]}" \
                "$(lsblk -dno SIZE,MODEL "${cands[$i]}")"
        done
        read -rp "Which one? [1-${#cands[@]}] " n
        TARGET="${cands[$((n - 1))]}"
    fi
fi

[ -b "$TARGET" ] || die "$TARGET is not a block device"

# A partition has a parent; a whole disk does not. -d matters: without it
# lsblk also reports the children, and every disk looks like a partition.
[ -z "$(lsblk -dno PKNAME "$TARGET" 2>/dev/null)" ] ||
    die "$TARGET is a partition - pass the whole disk"
grep -qx -- "$TARGET" <<<"$SYSTEM_DISKS" &&
    die "$TARGET holds a mounted system filesystem; refusing to read it"

printf '\n%sChecking %s%s  %s\n\n' "$bold" "$TARGET" "$off" \
    "$(lsblk -dno SIZE,MODEL "$TARGET" | xargs)"

# ---------------------------------------------------------------- #
# The one privileged step
# ---------------------------------------------------------------- #
mkdir -p "$WORK"
printf '%s\n' "${dim}Reading the first $((IMG_BYTES / 1024 / 1024)) MiB (needs sudo; read-only)${off}"

# Piped rather than `of=`, so the copy belongs to you and not to root.
sudo dd if="$TARGET" bs=1M count=$(( (IMG_BYTES + 1048575) / 1048576 )) \
    status=none 2>/dev/null > "$WORK/stick.img" ||
    die "could not read $TARGET"

[ -s "$WORK/stick.img" ] || die "read nothing from $TARGET"
printf '\n'

# ---------------------------------------------------------------- #
# What is on it
# ---------------------------------------------------------------- #
at() {   # at <file> <offset> <len> -> hex
    dd if="$1" bs=1 skip="$2" count="$3" status=none | od -An -tx1 |
        tr -d ' \n'
}

if [ "$(at "$WORK/stick.img" 510 2)" = "55aa" ]; then
    ok "boot signature 0x55AA present in sector 0"
else
    bad "no 0x55AA in sector 0 - the BIOS will not boot this"
fi

# Compared as hex: the field is 14 bytes that may be all zeros, and a
# command substitution would drop the NULs and warn about it.
want=$(printf 'ORVIX-VOLUME-1' | od -An -tx1 | tr -d ' \n')
if [ "$(at "$WORK/stick.img" 430 14)" = "$want" ]; then
    ok "Orvix volume signature at offset 430"
else
    bad "no volume signature at offset 430 - written before Orvix had one"
fi

bootflag=$(at "$WORK/stick.img" 462 1)
if [ "$bootflag" = "80" ]; then
    ok "MBR partition table has an active entry"
else
    warn "partition entry is not marked active (0x$bootflag)"
fi

# The UEFI half: a FAT volume holding \EFI\BOOT\BOOTX64.EFI. Firmware
# that is UEFI-only never looks at the boot sector above, so this is the
# part that decides whether a modern machine will offer the stick at all.
ESP_LBA=2048
if mdir -i "$WORK/stick.img@@$((ESP_LBA * 512))" ::/EFI/BOOT >/dev/null 2>&1
then
    ok "EFI system partition mounts, \EFI\BOOT present"
    if mdir -i "$WORK/stick.img@@$((ESP_LBA * 512))" ::/EFI/BOOT 2>/dev/null |
       grep -qi "BOOTX64"; then
        ok "\EFI\BOOT\BOOTX64.EFI is on it"
    else
        bad "no BOOTX64.EFI - UEFI firmware will not boot this"
    fi
    if mdir -i "$WORK/stick.img@@$((ESP_LBA * 512))" ::/EFI/BOOT 2>/dev/null |
       grep -qi "kernel"; then
        ok "the loader's copy of the kernel is on it"
    else
        bad "no kernel.bin on the ESP - the UEFI loader has nothing to load"
    fi
else
    bad "no readable EFI system partition at LBA $ESP_LBA"
fi

# Where the two first differ says what kind of difference it is. cmp
# exits non-zero on a difference, which under `set -e` would end the run
# before the boot test - the one check that actually matters - so every
# comparison here is guarded.
first_diff() {
    local out
    out=$(cmp -n "$IMG_BYTES" "$IMG" "$WORK/stick.img" 2>/dev/null) || true
    [ -n "$out" ] || return 1
    # "... differ: byte N, line M"  ->  N-1, as an offset
    sed 's/.*byte \([0-9]*\).*/\1/' <<<"$out"
}

region_of() {
    local o=$1
    if   [ "$o" -lt 430 ];      then echo "the boot code"
    elif [ "$o" -lt 446 ];      then echo "the volume signature"
    elif [ "$o" -lt 512 ];      then echo "the partition table"
    elif [ "$o" -lt 16384 ];    then echo "the stage 2 loader"
    elif [ "$o" -lt 2097152 ];  then echo "the kernel"
    else                             echo "the volume area"
    fi
}

if ! d=$(first_diff); then
    ok "every byte matches build/orvix.img"
else
    doff=$((d - 1))
    if [ "$doff" -ge 2097152 ]; then
        ok "boot sector, loader and kernel match build/orvix.img"
        warn "the volume area differs - normal once it has been booted"
    else
        bad "differs from build/orvix.img at offset $doff, in $(region_of "$doff")"
        if [ "$doff" -ge 430 ] && [ "$doff" -lt 446 ]; then
            warn "that is where the volume signature goes, so this stick"
            warn "was written from a build that predates it"
        fi
        warn "rewrite it with 'make usb' to put the current build on"
    fi
fi

# ---------------------------------------------------------------- #
# Does it boot?
# ---------------------------------------------------------------- #
# Booting a copy is the only check that proves anything. Both firmware
# kinds are tried, because the stick is supposed to work on either and a
# machine only ever tells you about its own.
boot_test() {                   # boot_test <label> <qemu> <args...>
    local label=$1 qemu=$2 log="$WORK/$1.log"
    shift 2

    command -v "$qemu" >/dev/null 2>&1 || {
        warn "$qemu not installed - skipped the $label boot test"
        return
    }

    "$qemu" "$@" \
        -drive file="$WORK/stick.img",format=raw,if=ide,index=0,media=disk \
        -m 256M -display none -no-reboot \
        -serial file:"$log" >/dev/null 2>&1 &
    local qpid=$!
    sleep "$3x" 2>/dev/null || sleep "${SETTLE:-18}"
    kill "$qpid" 2>/dev/null || true
    wait "$qpid" 2>/dev/null || true

    local out
    out=$(cat "$log" 2>/dev/null || true)
    if grep -q "starting desktop" <<<"$out"; then
        ok "$label: booted to the desktop"
        booted=1
    elif grep -q "entering text shell" <<<"$out"; then
        ok "$label: booted to the text shell"
        booted=1
    else
        bad "$label: did not reach a shell"
        grep -av "^$" <<<"$out" | tail -4 | sed 's/^/        /'
    fi
    grep -q "FAULT\|PANIC" <<<"$out" && bad "$label: it faulted" || true
}

printf '\n%s\n' "${dim}Booting the copy, both ways (about 40 s)...${off}"

SETTLE=18 boot_test "BIOS" qemu-system-i386 -boot c

if [ -r "$OVMF" ]; then
    cp -f "$OVMF_VARS" "$WORK/vars.fd" 2>/dev/null || true
    SETTLE=24 boot_test "UEFI" qemu-system-x86_64 \
        -drive "if=pflash,format=raw,readonly=on,file=$OVMF" \
        -drive "if=pflash,format=raw,file=$WORK/vars.fd"
else
    warn "OVMF not installed - skipped the UEFI boot test"
fi

# ---------------------------------------------------------------- #
printf '\n'
if [ "$fail" -eq 0 ]; then
    printf '%s%s is bootable.%s  %d checks passed.\n\n' \
        "$grn$bold" "$TARGET" "$off" "$pass"
    printf '  To boot it: reboot, open the firmware boot menu (usually F12,\n'
    printf '  F11, Esc or Del) and pick the USB device. It carries both a\n'
    printf '  BIOS boot sector and an EFI system partition, so either kind\n'
    printf '  of firmware will take it; on a UEFI machine pick the entry\n'
    printf '  marked UEFI.\n\n'
elif [ "$booted" -eq 1 ]; then
    # It boots; it just is not what is in build/ right now. Worth saying
    # plainly, because "FAIL" on its own reads as "this stick is dead".
    printf '%s%s boots%s, but it is not the current build: %d check(s)\n' \
        "$ylw$bold" "$TARGET" "$off" "$fail"
    printf 'failed above. Rewrite it with %smake usb%s to get the current\n' \
        "$bold" "$off"
    printf 'kernel, then run this again.\n\n'
    exit 1
else
    printf '%s%d check(s) failed%s - see above.\n\n' "$red$bold" "$fail" "$off"
    exit 1
fi
