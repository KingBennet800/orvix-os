#!/usr/bin/env python3
"""Orvix on a USB stick: starting from it, saving to it, and what happens
when it is pulled out.

  tools/stick-test.py            all of it
  tools/stick-test.py xhci       only what has that in its name

Each stick is a file with orvix.iso or orvix.img at its start, the way they
are written to a real one, on each kind of USB controller, by BIOS and by
UEFI. What was saved is read back by orvixvol.py, which shares no code with
the kernel.
"""
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

import orvixvol

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CODE = next((c for c in ("/usr/share/OVMF/OVMF_CODE_4M.fd",
                         "/usr/share/edk2/ovmf/OVMF_CODE.fd",
                         "/usr/share/OVMF/OVMF_CODE.fd") if
             os.path.exists(c)), None)
VARS = CODE and CODE.replace("CODE", "VARS")
SIZE = 100 << 20
KEYS = {" ": "spc", ".": "dot", "-": "minus", "\n": "ret", "/": "slash"}
WHERE = {"uhci": ("piix3-usb-uhci,id=u", "u.0"),
         "ehci": ("usb-ehci,id=u", "u.0"),
         "xhci": ("qemu-xhci,id=u", "u.0")}


class Machine:
    def __init__(self, work, tag, stick, ctl, uefi=False, extra=()):
        self.log_at = os.path.join(work, tag + ".log")
        self.qmp_at = os.path.join(work, tag + ".qmp")
        for f in (self.log_at, self.qmp_at):
            if os.path.exists(f):
                os.remove(f)
        self.stick, (dev, self.bus) = stick, WHERE[ctl]
        args = ["qemu-system-x86_64" if uefi else "qemu-system-i386",
                "-m", "256M", "-cpu", "max", "-display", "none", "-no-reboot",
                "-serial", f"file:{self.log_at}",
                "-qmp", f"unix:{self.qmp_at},server=on,wait=off",
                "-device", dev,
                "-blockdev", f"driver=raw,node-name=stk,file.driver=file,"
                f"file.filename={stick}",
                "-device", f"usb-storage,drive=stk,id=dev,bus={self.bus},"
                "bootindex=0", *extra]
        if uefi:
            v = os.path.join(work, tag + ".vars")
            shutil.copy(VARS, v)
            args += ["-drive", f"if=pflash,format=raw,readonly=on,file={CODE}",
                     "-drive", f"if=pflash,format=raw,file={v}"]
        self.p = subprocess.Popen(args, stdout=subprocess.DEVNULL,
                                  stderr=subprocess.DEVNULL)
        self.until("starting desktop", 150)
        time.sleep(4)
        self.s = socket.socket(socket.AF_UNIX)
        self.s.connect(self.qmp_at)
        self.f = self.s.makefile("r")
        self.f.readline()
        self.ask("qmp_capabilities")

    def log(self):
        try:
            with open(self.log_at, errors="replace") as f:
                return f.read()
        except OSError:
            return ""

    def until(self, what, seconds=30):
        end = time.time() + seconds
        while time.time() < end and self.p.poll() is None:
            if re.search(what, self.log()):
                return True
            time.sleep(.2)
        return re.search(what, self.log()) is not None

    def ask(self, what, **how):
        self.s.sendall((json.dumps({"execute": what, "arguments": how}) +
                        "\n").encode())
        while True:
            r = json.loads(self.f.readline())
            if "error" in r:
                raise RuntimeError(r["error"])
            if "return" in r:
                return r["return"]

    def hmp(self, line):
        return self.ask("human-monitor-command", **{"command-line": line})

    def type(self, text):
        for c in text:
            self.hmp(f"sendkey {KEYS.get(c, c)} 20")
            time.sleep(.09)

    def restart(self):
        """-no-reboot: so that is where it ends."""
        self.type("reboot\n")
        try:
            self.p.wait(30)
            return True
        except subprocess.TimeoutExpired:
            return False
        finally:
            self.stop()

    def pull(self):
        self.ask("device_del", id="dev")
        time.sleep(1)

    def put_back(self):
        for left in range(40, -1, -1):
            try:
                return self.ask("device_add", driver="usb-storage",
                                drive="stk", id="dev", bus=self.bus)
            except RuntimeError as e:   # it is not quite out yet
                if not left:
                    raise RuntimeError(f"{e}\n{self.log()[-1500:]}") from e
                time.sleep(.25)

    def stop(self):
        if self.p.poll() is None:
            self.p.kill()
            self.p.wait()


def make_stick(work, tag, image):
    path = os.path.join(work, tag + ".stick")
    shutil.copy(os.path.join(ROOT, "build", image), path)
    with open(path, "r+b") as f:
        if os.path.getsize(path) < SIZE:
            # What was on it before, where the volume will be.
            f.seek(69632 * 512)
            f.write(b"\xa5" * (4 << 20))
        f.truncate(SIZE)
    return path


def saves(work, tag, image, ctl, uefi):
    stick = make_stick(work, tag, image)
    with open(stick, "rb") as f:
        before = f.read(67584 * 512)
    m = Machine(work, tag + "1", stick, ctl, uefi)
    assert "USB stick: " in m.log(), "no stick:\n" + m.log()[-3000:]
    m.hmp("sendkey esc 20")
    time.sleep(.8)
    m.type("write kept.txt hello\n")
    assert m.restart(), "did not restart"
    assert "PANIC" not in m.log()
    got = orvixvol.read(stick) or {}
    assert got.get("kept.txt", b"").strip() == b"hello", f"{list(got)}"
    m = Machine(work, tag + "2", stick, ctl, uefi)
    m.type("write more.txt again\n")
    assert m.restart(), "did not restart again"
    assert "from the volume on disk" in m.log()
    got = orvixvol.read(stick)
    assert got["kept.txt"].strip() == b"hello"
    assert got["more.txt"].strip() == b"again"
    with open(stick, "rb") as f:
        assert f.read(67584 * 512) == before, "it wrote outside its volume"
    return "saved, and there again"


def wait_for(stick, name, data, seconds=20):
    end = time.time() + seconds
    while time.time() < end:
        try:
            if orvixvol.read(stick).get(name, b"").strip() == data:
                return True
        except (ValueError, AttributeError):
            pass                        # read in the middle of a save
        time.sleep(.3)
    return False


def pulled(work, tag, ctl):
    """Out and back, and out, changed somewhere else, and back."""
    stick = make_stick(work, tag, "orvix.iso")
    m = Machine(work, tag, stick, ctl)
    try:
        m.hmp("sendkey esc 20")
        time.sleep(.8)
        m.type("write one.txt 1\n")
        assert wait_for(stick, "one.txt", b"1"), "not saved to begin with"
        for i in range(3):
            m.pull()
            m.type(f"write two.txt {i}\n")
            time.sleep(3)
            assert orvixvol.read(stick).get("two.txt", b"").strip() != b"%d" % i
            m.put_back()
            assert wait_for(stick, "two.txt", b"%d" % i), \
                f"not saved when it came back the {i + 1}. time\n" + \
                m.log()[-1500:]
        m.pull()
        with open(stick, "r+b") as f:
            d = bytearray(f.read())
            orvixvol.write_v3(d, {"theirs.txt": b"theirs"})
            f.seek(0)
            f.write(d)
        m.put_back()
        time.sleep(3)
        m.type("write three.txt 3\n")
        time.sleep(4)
        assert list(orvixvol.read(stick)) == ["theirs.txt"], \
            "wrote over what another machine had saved"
        for what, n in (("The USB stick is out:", 4),
                        ("The USB stick is back: Everything", 3),
                        ("The USB stick is back: It was changed", 1)):
            assert m.log().count("notice: " + what) == n, \
                f"{what} was not said {n} times\n" + m.log()[-1500:]
        assert "PANIC" not in m.log() and m.p.poll() is None
    finally:
        m.stop()
    return "saving goes on, unless it was changed meanwhile"


def others(work, tag, ctl):
    """Another stick and somebody's disk beside it stay as they are."""
    stick = make_stick(work, tag, "orvix.iso")
    paths = []
    for n in "disk", "stick":
        paths.append(os.path.join(work, f"{tag}-{n}"))
        with open(paths[-1], "wb") as f:
            f.write(b"\xa5" * SIZE if n == "disk" else
                    b"\0" * 510 + b"\x55\xaa" + b"\xa5" * (SIZE - 512))
    m = Machine(work, tag, stick, ctl, extra=(
        "-drive", f"file={paths[0]},format=raw,if=ide,index=0,media=disk",
        "-drive", f"file={paths[1]},format=raw,if=none,id=o",
        "-device", f"usb-storage,drive=o,bus={WHERE[ctl][1]}"))
    m.hmp("sendkey esc 20")
    time.sleep(.8)
    m.type("write one.txt 1\n")
    assert m.restart(), "did not restart"
    assert (orvixvol.read(stick) or {}).get("one.txt", b"").strip() == b"1"
    for p in paths:
        with open(p, "rb") as f:
            assert f.read().strip(b"\xa5").strip(b"\0") in (b"", b"\x55\xaa"), \
                f"it wrote to {p}"
    return "used the right one of three disks"


CASES = {}
for ctl in WHERE:
    CASES[f"pulled out, {ctl}"] = lambda w, t, c=ctl: pulled(w, t, c)
    CASES[f"with others, {ctl}"] = lambda w, t, c=ctl: others(w, t, c)
for uefi in False, True:
    for image in "iso", "img":
        for ctl in WHERE:
            name = f"{'UEFI' if uefi else 'BIOS'} {image} {ctl}"
            CASES[name] = lambda w, t, i=image, c=ctl, u=uefi: saves(
                w, t, "orvix." + i, c, u)


def main():
    want = [a.lower() for a in sys.argv[1:]]
    todo = [n for n in CASES if all(w in n.lower() for w in want)
            and (CODE or not n.startswith("UEFI"))]
    bad = 0

    def one(n):
        try:
            return n, True, CASES[n](work, re.sub(r"\W+", "-", n))
        except (AssertionError, RuntimeError, OSError, ValueError) as e:
            return n, False, str(e)[-2500:]

    with tempfile.TemporaryDirectory(prefix="orvix-stick-") as work:
        with ThreadPoolExecutor(min(4, os.cpu_count() or 1)) as pool:
            for n, ok, what in pool.map(one, todo):
                bad += not ok
                print(f"  {'pass' if ok else 'FAIL'} {n:24} {what}",
                      flush=True)
    sys.exit(bad > 0)


if __name__ == "__main__":
    main()
