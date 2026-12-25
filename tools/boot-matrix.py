#!/usr/bin/env python3
"""Boot Orvix every supported way and report what each one reached.

One OS has to come up on two completely different firmware interfaces
and four kinds of media, and a change to any of the shared pieces --
the kernel entry point, the boot_info block, the volume -- can break one
path while leaving the others working. So every path gets booted.

Everything runs against a COPY of the build output: the OS writes to its
disk, and booting build/orvix.img directly would modify it.

Each case runs until the log shows what it is waiting for, or gives up
after a minute. Several run at once; ORVIX_JOBS says how many.

  tools/boot-matrix.py            all cases
  tools/boot-matrix.py uefi       only cases whose name matches
"""
import os
import re
import shutil
import socket
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor

import orvixvol

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build")
WORK = os.path.join(BUILD, "matrix")

# Fedora's names, then Debian's and Ubuntu's.
OVMF_CODE, OVMF_VARS = next(
    ((c, v) for c, v in (
        ("/usr/share/edk2/ovmf/OVMF_CODE.fd",
         "/usr/share/edk2/ovmf/OVMF_VARS.fd"),
        ("/usr/share/OVMF/OVMF_CODE_4M.fd", "/usr/share/OVMF/OVMF_VARS_4M.fd"),
        ("/usr/share/OVMF/OVMF_CODE.fd", "/usr/share/OVMF/OVMF_VARS.fd"),
    ) if os.path.exists(c) and os.path.exists(v)), ("", ""))

TIMEOUT = 90            # seconds; emulated UEFI on a busy machine is slow
GRACE = 3               # and then this long for anything to go wrong

GREEN, RED, DIM, OFF = "\033[32m", "\033[31m", "\033[2m", "\033[0m"


def copy(name, src):
    dst = os.path.join(WORK, name)
    shutil.copy(src, dst)
    return dst


CASES = []


# `storage` is what should become of the user's files: on a real ATA disk
# they are kept, and a machine that quietly falls back to memory there has
# failed, however well it booted.
def case(name, args, img, src, expect="desktop", qemu="qemu-system-i386",
         storage="volume", flush=0):
    CASES.append(dict(name=name, args=args, img=img, src=src,
                      expect=expect, qemu=qemu, storage=storage,
                      flush=flush))


def img(p):
    return os.path.join(BUILD, p)


# ---- BIOS ------------------------------------------------------------
case("hard disk", lambda i: [
    "-drive", f"file={i},format=raw,if=ide,index=0,media=disk",
    "-m", "256M", "-boot", "c"], "hd.img", img("orvix.img"))

case("floppy (CHS)", lambda i: [
    "-fda", i, "-m", "256M", "-boot", "a"], "a.flp", img("orvix.flp"),
     storage="RAM only")

case("CD-ROM", lambda i: [
    "-cdrom", i, "-m", "256M", "-boot", "d"], "cd.iso", img("orvix.iso"),
     storage="RAM only")

# A USB stick is reached through the BIOS, not the IDE ports, so the
# volume cannot be found on it -- RAM only is the expected answer here.
case("USB stick", lambda i: [
    "-usb", "-drive", f"file={i},format=raw,if=none,id=stk",
    "-device", "usb-storage,drive=stk",
    "-m", "256M", "-boot", "c"], "usb.img", img("orvix.img"),
     storage="RAM only")

case("Multiboot", lambda i: [
    "-kernel", i, "-m", "256M"], "kernel.elf", img("kernel.elf"),
    expect="text shell", storage="RAM only")

case("Cirrus (24 bpp)", lambda i: [
    "-drive", f"file={i},format=raw,if=ide,index=0,media=disk",
    "-m", "256M", "-boot", "c", "-vga", "cirrus"],
    "cirrus.img", img("orvix.img"))

case("64 MB RAM", lambda i: [
    "-drive", f"file={i},format=raw,if=ide,index=0,media=disk",
    "-m", "64M", "-boot", "c"], "small.img", img("orvix.img"))


# A disk that takes three seconds over every cache flush, as one that is
# spinning up or nearly worn out can. Giving up on it at boot would leave
# the user's files in memory without a word.
case("slow disk", lambda i: [
    "-drive", f"file={i},format=raw,if=ide,index=0,media=disk",
    "-m", "64M", "-boot", "c"], "slow.img", img("orvix.img"), flush=3)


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


# And the oldest kind, with nothing but USB 1.
case("UHCI keyboard+mouse", lambda i: [
    "-drive", f"file={i},format=raw,if=ide,index=0,media=disk",
    "-m", "256M", "-boot", "c", "-usb",
    "-device", "usb-kbd,bus=usb-bus.0",
    "-device", "usb-mouse,bus=usb-bus.0"], "uhci.img", img("orvix.img"))


# The machine that UTM makes on an iPad, down to the PS/2 ports it takes
# away. Three devices in two sockets, so there is a hub as well.
UTM = ["-machine", "pc,vmport=off,i8042=off,hpet=off", "-m", "256M",
       "-nodefaults", "-device", "cirrus-vga", "-usb",
       "-device", "usb-tablet,bus=usb-bus.0",
       "-device", "usb-mouse,bus=usb-bus.0",
       "-device", "usb-kbd,bus=usb-bus.0",
       "-device", "ich9-usb-ehci1,id=usb-controller-0",
       "-device", "ich9-usb-uhci1,masterbus=usb-controller-0.0,firstport=0,"
                  "multifunction=on",
       "-device", "e1000,netdev=net0", "-netdev", "user,id=net0"]


def utm_disk(i):
    return ["-device", "ide-hd,bus=ide.0,drive=d0,bootindex=0",
            "-drive", f"if=none,media=disk,id=d0,file={i},format=raw"]


case("UTM, USB HID", lambda i: UTM + utm_disk(i), "utm.img",
     img("orvix.img"))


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
     qemu="qemu-system-x86_64")

case("UEFI, 64 MB", uefi("vars2.fd", "64M"), "uefi2.img", img("orvix.img"),
     qemu="qemu-system-x86_64")

# The case that matters most on real hardware: 64-bit firmware puts the
# xHCI BAR above 4 GiB, and the kernel has to move it down before it can
# drive the controller at all.
case("UEFI + xHCI HID", uefi("vars4.fd", "256M", (
    "-device", "qemu-xhci,id=xhci",
    "-device", "usb-kbd,bus=xhci.0",
    "-device", "usb-mouse,bus=xhci.0")), "uefi4.img", img("orvix.img"),
    qemu="qemu-system-x86_64")

# Booted from a USB stick with somebody else's disk in the machine: the
# interlock has to leave that disk alone.
case("UEFI + foreign disk", None, "uefi3.img", img("orvix.img"),
     qemu="qemu-system-x86_64", storage="left alone")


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


# QEMU can throttle reads and writes but not flushes, so the flush is
# replaced underneath it. nanosleep() goes back to sleep after a signal.
SLOW_FLUSH = r"""
#include <errno.h>
#include <stdlib.h>
#include <time.h>
int fdatasync(int fd)
{
	struct timespec t = { atoi(getenv("ORVIX_FLUSH")), 0 };

	(void)fd;
	while (nanosleep(&t, &t) && errno == EINTR)
		;
	return 0;
}
int fsync(int fd) { return fdatasync(fd); }
"""


def slow_flush(seconds):
    lib = os.path.join(WORK, "slowflush.so")
    subprocess.run(["gcc", "-shared", "-fPIC", "-x", "c", "-", "-o", lib],
                   input=SLOW_FLUSH, text=True, check=True)
    return dict(os.environ, LD_PRELOAD=lib, ORVIX_FLUSH=str(seconds))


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

    hid = any(k in c["name"] for k in ("xHCI", "EHCI", "UHCI", "HID"))
    p = subprocess.Popen([c["qemu"]] + args +
                         ["-display", "none", "-no-reboot",
                          "-serial", f"file:{log}"],
                         env=slow_flush(c["flush"]) if c["flush"] else None,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    deadline = time.time() + TIMEOUT
    while time.time() < deadline and p.poll() is None:
        txt = read(log)
        if reached(txt) != "nothing" and (not hid or all(has_hid(txt))):
            time.sleep(GRACE)
            break
        time.sleep(0.5)
    stop(p)

    txt = read(log)
    got = reached(txt)
    vol = ("volume" if re.search(r"on a fresh volume|from the volume on disk",
                                 txt)
           else "left alone" if "not an Orvix disk" in txt
           else "RAM only")
    ok = (got == c["expect"] and vol == c["storage"] and not broke(txt))
    if vol != c["storage"]:
        vol += f" *** expected {c['storage']} ***"

    if hid:
        if all(has_hid(txt)):
            vol += "  kbd+mouse"
        else:
            ok = False
            vol += "  *** no HID ***"

    note = ""
    if extra_check:
        foreign, before = extra_check
        if open(foreign, "rb").read() != before:
            ok = False
            note = "  *** it wrote to the foreign disk ***"
        else:
            note = "  (foreign disk untouched)"

    ok = report(ok, c["name"], got, vol + note)
    if not ok:
        with LOCK:
            for line in txt.splitlines():
                if line.startswith("[orvix]") or broke(line):
                    print("       | " + line)
    return ok


def read(log):
    if not os.path.exists(log):
        return ""
    with open(log, errors="replace") as f:
        return f.read()


def stop(p):
    p.terminate()
    try:
        p.wait(5)
    except subprocess.TimeoutExpired:
        p.kill()


def reached(txt):
    return ("desktop" if "starting desktop" in txt
            else "text shell" if "entering text shell" in txt
            else "nothing")


def broke(txt):
    return "PANIC" in txt or "FAULT" in txt


def has_hid(txt):
    return (re.search(r"usb: \S+ keyboard", txt),
            re.search(r"usb: \S+ mouse", txt))


LOCK = threading.Lock()


def report(ok, name, got, rest):
    with LOCK:
        print("  %s%-4s%s %-21s -> %-11s  %s" %
              (GREEN if ok else RED, "pass" if ok else "FAIL", OFF,
               name, got, rest), flush=True)
    return ok


# ---- saved files -----------------------------------------------------
# Not a way of booting but the thing booting has to come back to: a file
# written the instant before a restart is on the disk, is there on the
# next boot, and is still there after the image has been built again.
KEYS = {" ": "spc", ".": "dot", "-": "minus", "\n": "ret"}


def drive(path, tag, lines, machine=None, timeout=TIMEOUT, stop_at=None):
    """Boot, type each line into the Terminal, wait for the VM to exit."""
    log = os.path.join(WORK, tag + ".log")
    sock = os.path.join(WORK, tag + ".sock")
    for f in (log, sock):
        if os.path.exists(f):
            os.remove(f)
    p = subprocess.Popen(
        ["qemu-system-i386",
         *(machine or ["-m", "64M", "-boot", "c", "-drive",
                       f"file={path},format=raw,if=ide,index=0,media=disk"]),
         "-display", "none", "-no-reboot",
         "-serial", f"file:{log}",
         "-monitor", f"unix:{sock},server=on,wait=off"],
        cwd=WORK, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    deadline = time.time() + timeout
    try:
        while "starting desktop" not in read(log):
            if time.time() > deadline or p.poll() is not None:
                return read(log), False
            time.sleep(0.5)
        time.sleep(GRACE)
        with socket.socket(socket.AF_UNIX) as m:
            m.connect(sock)
            m.sendall(b"sendkey esc 20\n")     # Welcome, on a blank disk
            time.sleep(.6)
            for ch in "".join(line + "\n" for line in lines):
                m.sendall(f"sendkey {KEYS.get(ch, ch)} 20\n".encode())
                time.sleep(0.12)
            while p.poll() is None and time.time() < deadline:
                time.sleep(0.2)
                if stop_at and stop_at in read(log):
                    time.sleep(.3)
                    break
        return read(log), p.poll() is not None
    finally:
        if p.poll() is None:
            stop(p)


# What somebody would try who had found a mistake in the kernel. Each has to
# stop the machine, and for the right reason. The last is a processor that
# cannot refuse to run data, where the rest still has to hold.
ATTACKS = [("data", "max", r"Page fault.*protection, read, kernel"),
           ("code", "max", r"Page fault.*protection, write, kernel"),
           ("stack", "max", r"Double fault.*out of stack"),
           ("smash", "max", r"wrote past the end of the stack"),
           ("code", "qemu32", r"Page fault.*protection, write, kernel")]


def attack(what):
    how, cpu, want = what
    tag = f"attack-{how}-{cpu}"
    path = copy(tag + ".img", img("orvix.img"))
    txt, _ = drive(path, tag, [f"crash {how}"], [
        "-cpu", cpu, "-m", "64M", "-boot", "c", "-drive",
        f"file={path},format=raw,if=ide,index=0,media=disk"], stop_at="PANIC")
    ok = re.search(want, txt, re.S) is not None
    return report(ok, f"attack: {how}", reached(txt),
                  ("stopped" if ok else "*** not stopped ***") + f" ({cpu})")


def saved_files():
    path = copy("saved.img", img("orvix.img"))
    want = b"hello"

    def has():
        got = orvixvol.read(path)
        return got is not None and got.get("kept.txt", b"").strip() == want

    txt, exited = drive(path, "saved1", ["write kept.txt hello", "reboot"])
    if not exited or broke(txt) or not has():
        return report(False, "saved files", reached(txt),
                      "*** lost by an immediate reboot ***")

    txt, exited = drive(path, "saved2", ["rm nothing", "reboot"])
    if not exited or "from the volume on disk" not in txt or not has():
        return report(False, "saved files", reached(txt),
                      "*** lost by the next boot ***")

    # Older than everything it depends on, so make has to replace it.
    os.utime(path, (1, 1))
    rel = os.path.relpath(path, ROOT)
    r = subprocess.run(["make", "-s", f"IMG={rel}", rel], cwd=ROOT,
                       capture_output=True, text=True)
    if r.returncode or os.stat(path).st_mtime < 100 or not has():
        return report(False, "saved files", "desktop",
                      "*** lost by make ***  " + r.stderr.strip())
    return report(True, "saved files", "desktop",
                  "kept by reboot, boot and rebuild")


def typed_in_utm():
    """No PS/2 there, so this went through the USB 1 driver or not at all."""
    path = copy("typed.img", img("orvix.img"))
    txt, exited = drive(path, "typed", ["write usb.txt the quick brown fox",
                                        "reboot"], UTM + utm_disk(path))
    got = orvixvol.read(path) or {}
    ok = (exited and not broke(txt) and
          got.get("usb.txt", b"").strip() == b"the quick brown fox")
    return report(ok, "typing in UTM", reached(txt),
                  "saved what was typed" if ok
                  else f"*** {got.get('usb.txt')} ***")


def main():
    want = sys.argv[1].lower() if len(sys.argv) > 1 else ""
    jobs = int(os.environ.get("ORVIX_JOBS",
                              max(1, min(4, (os.cpu_count() or 2) // 2))))
    os.makedirs(WORK, exist_ok=True)
    fails = 0
    todo = []
    for c in CASES:
        if want and want not in c["name"].lower():
            continue
        if not os.path.exists(c["src"]):
            fails += not report(False, c["name"], "nothing", f"no {c['src']}")
            continue
        if c["qemu"].endswith("x86_64") and not OVMF_CODE:
            # Fine on a laptop. Not something a CI run may do quietly.
            if os.environ.get("CI"):
                fails += not report(False, c["name"], "nothing",
                                    "OVMF not installed")
            else:
                print(f"  {DIM}skip{OFF} {c['name']:<21} -> OVMF not installed")
            continue
        todo.append(lambda c=c: run(c))
    for a in ATTACKS:
        if want in "attack: " + a[0]:
            todo.append(lambda a=a: attack(a))
    if want in "saved files":
        todo.append(saved_files)
    if want in "typing in utm":
        todo.append(typed_in_utm)

    with ThreadPoolExecutor(jobs) as pool:
        fails += sum(not f.result() for f in [pool.submit(t) for t in todo])
    print("DONE" if not fails else f"{RED}FAILURES: {fails}{OFF}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
