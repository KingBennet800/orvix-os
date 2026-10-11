#!/usr/bin/env python3
"""Boot Orvix every supported way and report what each one reached.

One OS has to come up on two completely different firmware interfaces
and four kinds of media, and a change to any of the shared pieces --
the kernel entry point, the boot_info block, the volume -- can break one
path while leaving the others working. So every path gets booted.

Everything runs against a COPY of the build output: the OS writes to its
disk, and booting build/orvix.img directly would modify it.

  tools/boot-matrix.py            all cases
  tools/boot-matrix.py uefi       only cases whose name matches
"""
import os
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build")
WORK = os.path.join(BUILD, "matrix")

OVMF_CODE = "/usr/share/edk2/ovmf/OVMF_CODE.fd"
OVMF_VARS = "/usr/share/edk2/ovmf/OVMF_VARS.fd"

GREEN, RED, DIM, OFF = "\033[32m", "\033[31m", "\033[2m", "\033[0m"


def copy(name, src):
    dst = os.path.join(WORK, name)
    shutil.copy(src, dst)
    return dst


CASES = []


def case(name, args, img, src, expect="desktop", qemu="qemu-system-i386",
         settle=16):
    CASES.append(dict(name=name, args=args, img=img, src=src,
                      expect=expect, qemu=qemu, settle=settle))


def img(p):
    return os.path.join(BUILD, p)


# ---- BIOS ------------------------------------------------------------
case("hard disk", lambda i: [
    "-drive", f"file={i},format=raw,if=ide,index=0,media=disk",
    "-m", "256M", "-boot", "c"], "hd.img", img("orvix.img"))

case("floppy (CHS)", lambda i: [
    "-fda", i, "-m", "256M", "-boot", "a"], "a.flp", img("orvix.flp"))

case("CD-ROM", lambda i: [
    "-cdrom", i, "-m", "256M", "-boot", "d"], "cd.iso", img("orvix.iso"))

# A USB stick is reached through the BIOS, not the IDE ports, so the
# volume cannot be found on it -- RAM only is the expected answer here.
case("USB stick", lambda i: [
    "-usb", "-drive", f"file={i},format=raw,if=none,id=stk",
    "-device", "usb-storage,drive=stk",
    "-m", "256M", "-boot", "c"], "usb.img", img("orvix.img"))

case("Multiboot", lambda i: [
    "-kernel", i, "-m", "256M"], "kernel.elf", img("kernel.elf"),
    expect="text shell")

case("Cirrus (24 bpp)", lambda i: [
    "-drive", f"file={i},format=raw,if=ide,index=0,media=disk",
    "-m", "256M", "-boot", "c", "-vga", "cirrus"],
    "cirrus.img", img("orvix.img"))

case("64 MB RAM", lambda i: [
    "-drive", f"file={i},format=raw,if=ide,index=0,media=disk",
    "-m", "64M", "-boot", "c"], "small.img", img("orvix.img"))


# USB input, on the controller every modern machine actually has. The
# check is not just that it boots: the serial log has to show the HID
# devices enumerated.
case("xHCI keyboard+mouse", lambda i: [
    "-drive", f"file={i},format=raw,if=ide,index=0,media=disk",
    "-m", "256M", "-boot", "c",
    "-device", "qemu-xhci,id=xhci",
    "-device", "usb-kbd,bus=xhci.0",
    "-device", "usb-mouse,bus=xhci.0"], "xhci.img", img("orvix.img"))


# A pre-xHCI machine: EHCI only, which is what anything built before
# about 2012 has. Orvix drives it with its own USB 2.0 driver.
case("EHCI keyboard+mouse", lambda i: [
    "-drive", f"file={i},format=raw,if=ide,index=0,media=disk",
    "-m", "256M", "-boot", "c",
    "-device", "usb-ehci,id=ehci",
    "-device", "usb-kbd,bus=ehci.0",
    "-device", "usb-mouse,bus=ehci.0"], "ehci.img", img("orvix.img"))


# ---- UEFI ------------------------------------------------------------
# Each run gets its own copy of the variable store: share one and the
# second run inherits the boot entry the first wrote.
def uefi(vars_name, mem="256M", extra=()):
    def build_args(i):
        v = copy(vars_name, OVMF_VARS)
        return ["-drive", f"if=pflash,format=raw,readonly=on,file={OVMF_CODE}",
                "-drive", f"if=pflash,format=raw,file={v}",
                "-drive", f"file={i},format=raw,if=ide,index=0,media=disk",
                "-m", mem, *extra]
    return build_args


case("UEFI", uefi("vars1.fd"), "uefi.img", img("orvix.img"),
     qemu="qemu-system-x86_64", settle=24)

case("UEFI, 64 MB", uefi("vars2.fd", "64M"), "uefi2.img", img("orvix.img"),
     qemu="qemu-system-x86_64", settle=24)

# The case that matters most on real hardware: 64-bit firmware puts the
# xHCI BAR above 4 GiB, and the kernel has to move it down before it can
# drive the controller at all.
case("UEFI + xHCI HID", uefi("vars4.fd", "256M", (
    "-device", "qemu-xhci,id=xhci",
    "-device", "usb-kbd,bus=xhci.0",
    "-device", "usb-mouse,bus=xhci.0")), "uefi4.img", img("orvix.img"),
    qemu="qemu-system-x86_64", settle=24)

# Booted from a USB stick with somebody else's disk in the machine: the
# interlock has to leave that disk alone.
case("UEFI + foreign disk", None, "uefi3.img", img("orvix.img"),
     qemu="qemu-system-x86_64", settle=24)


def make_foreign():
    """A disk that is plainly not ours: an MBR, an EFI-ish partition
    entry, and a recognisable pattern where our volume would go."""
    import struct

    path = os.path.join(WORK, "foreign.img")
    with open(path, "wb") as f:
        f.truncate(64 * 1024 * 1024)
        mbr = bytearray(512)
        mbr[0:8] = b"\xfa\x31\xc0\x8e\xd8\x8e\xd0\xbc"
        mbr[446:462] = struct.pack("<BBBBBBBBII", 0x80, 0, 1, 0,
                                   0xEF, 0, 1, 0, 2048, 100000)
        mbr[510:512] = b"\x55\xaa"
        f.write(mbr)
        f.seek(69632 * 512)
        f.write(bytes([0xA5]) * (512 * 64))
    return path


def run(c):
    path = copy(c["img"], c["src"])
    log = os.path.join(WORK, c["img"] + ".log")
    if os.path.exists(log):
        os.remove(log)

    extra_check = None
    if c["name"] == "UEFI + foreign disk":
        foreign = make_foreign()
        before = open(foreign, "rb").read()
        args = (["-drive", f"if=pflash,format=raw,readonly=on,file={OVMF_CODE}",
                 "-drive", f"if=pflash,format=raw,file={copy('vars3.fd', OVMF_VARS)}",
                 "-usb",
                 "-drive", f"file={path},format=raw,if=none,id=stk",
                 "-device", "usb-storage,drive=stk,bootindex=0",
                 "-drive", f"file={foreign},format=raw,if=ide,index=0,media=disk",
                 "-m", "256M"])
        extra_check = (foreign, before)
    else:
        args = c["args"](path)

    p = subprocess.Popen([c["qemu"]] + args +
                         ["-display", "none", "-no-reboot",
                          "-serial", f"file:{log}"],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(c["settle"])
    p.terminate()
    try:
        p.wait(5)
    except Exception:
        p.kill()

    txt = open(log, errors="replace").read() if os.path.exists(log) else ""
    got = ("desktop" if "starting desktop" in txt
           else "text shell" if "entering text shell" in txt
           else "nothing")
    vol = ("volume" if "volume mounted" in txt or "volume formatted" in txt
           else "left alone" if "not an Orvix disk" in txt
           else "RAM only")
    ok = got == c["expect"] and "PANIC" not in txt and "FAULT" not in txt

    if "xHCI" in c["name"] or "EHCI" in c["name"] or "HID" in c["name"]:
        kb = "usb: high keyboard" in txt
        ms = "usb: high mouse" in txt
        if not (kb and ms):
            ok = False
        vol += "  kbd+mouse" if (kb and ms) else "  *** no HID ***"

    note = ""
    if extra_check:
        foreign, before = extra_check
        if open(foreign, "rb").read() != before:
            ok = False
            note = "  *** it wrote to the foreign disk ***"
        else:
            note = "  (foreign disk untouched)"

    print("  %s%-4s%s %-20s -> %-11s  %s%s" %
          (GREEN if ok else RED, "pass" if ok else "FAIL", OFF,
           c["name"], got, vol, note))
    return ok


def main():
    want = sys.argv[1].lower() if len(sys.argv) > 1 else ""
    os.makedirs(WORK, exist_ok=True)
    fails = 0
    for c in CASES:
        if want and want not in c["name"].lower():
            continue
        if not os.path.exists(c["src"]):
            print(f"  {RED}FAIL{OFF} {c['name']:<20} -> no {c['src']}")
            fails += 1
            continue
        if c["qemu"].endswith("x86_64") and not os.path.exists(OVMF_CODE):
            print(f"  {DIM}skip{OFF} {c['name']:<20} -> OVMF not installed")
            continue
        if not run(c):
            fails += 1
    print("DONE" if not fails else f"{RED}FAILURES: {fails}{OFF}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
