#!/usr/bin/env python3
"""The applications, used the way a person would: with a mouse and keys.

Boots Orvix in QEMU with a USB tablet, so the pointer can be put anywhere,
and works in the windows. What came of it is read from the files on the
disk image, or copied from the application and pasted into the terminal,
which prints to the serial port.

Needs qemu-system-x86 and Pillow. Takes about a minute.
"""
import hashlib
import io
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
from concurrent.futures import ThreadPoolExecutor

from PIL import Image, ImageChops

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import orvixvol  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GREEN, RED, OFF = "\033[32m", "\033[31m", "\033[0m"
LOCK = threading.Lock()
KEYS = {" ": "spc", ".": "dot", ",": "comma", "-": "minus", "/": "slash",
        "\n": "ret", "\t": "tab", "=": "equal", ":": "shift-semicolon",
        "+": "shift-equal", "*": "shift-8", "(": "shift-9", ")": "shift-0",
        "[": "bracket_left", "]": "bracket_right"}
ACCENT = (0xe0, 0x5a, 0x35)
RED4, GREEN4, BLUE4 = (220, 30, 30), (30, 200, 30), (30, 30, 220)
# The rail from the top, with every package that has an application.
RAIL = ["Terminal", "Files", "Browser", "Notepad", "Calculator", "Sheet",
        "Tasks", "Calendar", "Clock", "Preview", "Paint", "Tones", "Puzzle",
        "Snake", "App Store", "Monitor", "Disks", "Sectors", "Settings", "About"]


# What the dock keeps as it comes, and how kernel/gui.c lays it out: the
# mark and a tile each. The clock and the network are beside it, by themselves.
DOCK = ["Terminal", "Files", "Browser", "Notepad", "Calendar", "Preview",
        "Paint", "App Store", "Settings"]


def dock(o, n=len(DOCK), more=0):
    """Where it starts and ends, with n kept and more that are only open."""
    wide = 60 + 52 * (n + more) + (13 if n and more else 0) + 8
    return (o.w - wide) // 2, (o.w - wide) // 2 + wide


def no_clock(im, h=90):
    """The same picture without the time in the corner, which moves on."""
    im = im.copy()
    im.paste((0, 0, 0), (0, im.height - h, 260, im.height))
    return im


class Orvix:
    def __init__(self, work, tag, files=None, extra=(),
                 greeted=True, image=None):
        self.path = lambda e: os.path.join(work, tag + e)
        shutil.copy(image or os.path.join(ROOT, "build", "orvix.img"),
                    self.path(".img"))
        if files:
            with open(self.path(".img"), "r+b") as f:
                disk = bytearray(f.read())
                (orvixvol.write_v1 if len(files) < 60 else
                 orvixvol.write_v3)(disk, files)
                f.seek(0)
                f.write(disk)
        self.p = subprocess.Popen(
            ["qemu-system-i386", "-drive",
             f"file={self.path('.img')},format=raw,if=ide", "-m", "64M",
             "-cpu", "max",          # one that refuses to run data
             "-rtc", "base=2026-06-15T12:00:00", "-display", "none",
             "-serial", f"file:{self.path('.log')}",
             "-qmp", f"unix:{self.path('.qmp')},server=on,wait=off",
             "-usb", "-device", "usb-tablet", *extra],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        end = time.time() + 90
        while "starting desktop" not in self.log() and time.time() < end:
            time.sleep(.2)
        time.sleep(2.5)
        self.s = socket.socket(socket.AF_UNIX)
        self.s.connect(self.path(".qmp"))
        self.f = self.s.makefile("r")
        self.f.readline()
        self.ask("qmp_capabilities")
        self.w, self.h = self.shot().size
        if greeted:
            self.key("esc")             # Welcome, on a disk that is new

    def log(self):
        try:
            with open(self.path(".log"), errors="replace") as f:
                return f.read()
        except OSError:
            return ""

    def ask(self, what, **how):
        self.s.sendall((json.dumps({"execute": what, "arguments": how}) +
                        "\n").encode())
        while True:
            r = json.loads(self.f.readline())
            if "error" in r:
                raise RuntimeError(r["error"])
            if "return" in r:
                return

    def shot(self):
        self.ask("screendump", filename=self.path(".ppm"))
        with Image.open(self.path(".ppm")) as im:
            return im.convert("RGB")

    def key(self, *keys):
        for k in keys:
            self.ask("human-monitor-command",
                     **{"command-line": f"sendkey {k} 15"})
            time.sleep(.045)

    def type(self, text):
        self.key(*(KEYS.get(c, "shift-" + c.lower() if c.isupper() else c)
                   for c in text))

    def to(self, x, y):
        self.ask("input-send-event", events=[
            {"type": "abs", "data": {"axis": a, "value":
                                     int((v + .5) * 32768 / n)}}
            for a, v, n in (("x", x, self.w), ("y", y, self.h))])
        time.sleep(.03)

    def button(self, down):
        self.ask("input-send-event", events=[
            {"type": "btn", "data": {"button": "left", "down": down}}])
        time.sleep(.04)

    def click(self, x, y, times=1):
        self.to(x, y)
        for _ in range(times):
            self.button(True)
            self.button(False)
        time.sleep(.12)

    def drag(self, *points):
        self.to(*points[0])
        self.button(True)
        for (ax, ay), (bx, by) in zip(points, points[1:]):
            for i in range(1, 9):
                self.to(ax + (bx - ax) * i / 8, ay + (by - ay) * i / 8)
        self.button(False)
        time.sleep(.12)

    def front(self):
        """The window in front, by the line of colour along its top: where
        its contents start, and how wide it is."""
        im = self.shot()
        px = im.load()
        for y in range(12, self.h - 60):
            for x in range(90, self.w - 200, 60):
                if near(px[x, y], ACCENT, 60) and near(px[x + 60, y],
                                                       px[x, y], 4):
                    a = b = x
                    while a > 80 and near(px[a - 1, y], px[x, y], 4):
                        a -= 1
                    while b < self.w - 1 and near(px[b + 1, y], px[x, y], 4):
                        b += 1
                    if b - a > 200 and not near(px[x, y + 4], px[x, y], 40):
                        while near(px[a, y + 1], px[x, y], 4) and a > 80:
                            y += 1
                        return a, y, b - a
        return None

    def open(self, i):
        """The i-th on the rail; where its contents start."""
        y = 98 + i * 48 + (i > 9) * 13 + (i > 13) * 13
        self.click(44, y)
        self.to(self.w - 5, self.h - 5)
        time.sleep(.6)
        f = self.front()
        return f and (f[0] - 9, f[1] + 43, f[2] + 20)	# round corners

    def cmd(self, line, done="", timeout=20):
        """In the terminal, which has to be open. What it printed."""
        self.key("alt-1")
        time.sleep(.3)
        at = len(self.log())
        self.type(line)
        return self.printed(at, done, timeout)

    def printed(self, at, done="", timeout=20):
        self.key("ret")
        end = time.time() + timeout
        while time.time() < end:
            t = self.log()[at:]
            if t.count("\n") > 1 and done in t:
                time.sleep(.2)
                return self.log()[at:]
            time.sleep(.1)
        return self.log()[at:]

    def pasted(self):
        """What is on the clipboard, by way of the terminal."""
        self.key("alt-1")
        time.sleep(.3)
        at = len(self.log())
        self.type("echo ")
        self.key("ctrl-v")
        out = self.printed(at).split("\n")
        return out[1] if len(out) > 1 else ""

    def files(self):
        self.cmd("sync", "wrote")
        return orvixvol.read(self.path(".img"))

    def close(self):
        self.p.terminate()
        self.p.wait(10)
        return "PANIC" not in self.log() and "FAULT" not in self.log()


def near(a, b, far):
    return sum(abs(p - q) for p, q in zip(a, b)) <= far


def report(ok, name, note=""):
    with LOCK:
        print("  %s%s%s %s" % (GREEN if ok else RED,
                               "pass" if ok else "FAIL", OFF, name),
              flush=True)
        if not ok:
            for line in str(note).strip().splitlines():
                print("       | " + line)
    return ok


def welcome(o):
    """On a disk that has nothing yet, and only then."""
    at = lambda x, y: o.click(o.w // 2 + x - 300, o.h // 2 + y - 242)
    corner = lambda: o.shot().getpixel((o.w - 20, o.h - 300))
    before = corner()
    at(100, 160)                    # as it was before 2.0
    time.sleep(1)
    old = corner()
    at(300, 160)                    # and with the dock
    time.sleep(.5)
    at(210, 290)                    # Ink
    at(95, 381)                     # indigo
    time.sleep(.5)
    ok = report(not near(before, corner(), 60),
                "Welcome: the desktop follows", f"{before} {corner()}")
    ok &= report(not near(before, old, 60), "Welcome: and to the old look",
                 f"{before} {old}")
    o.key("right", "ret")           # from there: moss, and done
    o.cmd("write hi.txt it types in the terminal again")
    got = o.files()
    kept = got.get("settings.conf", b"").split()
    kept = dict(zip(kept, kept[1:]))
    ok &= report([kept.get(k) for k in (b"look.new", b"look.theme",
                                        b"look.accent")] ==
                 [b"on", b"Ink", b"Moss"], "Welcome: and it is kept",
                 got.get("settings.conf", b"")[:300])
    return ok & report("hi.txt" in got, "Welcome: gone when done with")


def first_half(o):
    return poke(o, RAIL[:11])


def second_half(o):
    # Settings last: poking at those can change where everything is.
    return poke(o, [n for n in RAIL[11:] if n != "Settings"] + ["Settings"])


def poke(o, names):
    ok = True
    for p in ("tones", "puzzle", "snake", "monitor"):
        o.cmd("pkg install " + p, "installed")
    for name in names:
        i = RAIL.index(name)
        w = o.open(i)
        if not w:
            ok &= report(False, f"{name} opens", "no window came up")
            continue
        x, y, wide = w
        im = o.shot().crop((x, y, x + wide, y + 120))
        full = len(im.getcolors(1 << 20)) > 8
        # Everything in it is clicked and typed at. Nothing is checked but
        # that the machine is still there afterwards.
        for dy in range(12, 300, 60):
            for dx in range(20, wide, 90):
                o.to(x + dx, y + dy)
                o.button(True)
                o.button(False)
        o.key("esc", "a", "1", "left", "up", "shift-end", "ctrl-a", "ctrl-c",
              "ctrl-x", "ctrl-v", "ctrl-z", "ctrl-y", "delete", "tab",
              "backspace", "pgdn", "pgup", "home", "esc")
        alive = "still here" in o.cmd("echo still here", "still here\n")
        ok &= report(full and alive, f"{name} opens, and survives being "
                     "poked at", f"drawn {full}, alive {alive}\n" +
                     o.log()[-600:])
        for _ in range(5):		# whatever it opened as well
            f = o.front()
            if not f:
                break
            o.key("alt-tab", "alt-w", "d")
        o.open(0)
    return ok


def counting(o):
    ok = True
    for keys, want in (("0.1+0.2=", "0.3"), ("5++10=", "15"), ("7/2=", "3.5"),
                       ("2*3+4=", "10"), ("19.99*3=", "59.97"),
                       ("1/0=", "Error"), ("5+3===", "14"),
                       ("99999999*99999999=", "9.9999998e15")):
        o.key("alt-5")
        time.sleep(.3)
        o.type("c" + keys)
        o.key("ctrl-c")
        got = o.pasted()
        ok &= report(got == want, f"Calculator: {keys}{want}", got)
    x, y, _ = o.open(4)
    o.type("c")
    for bx, by in ((42, 168), (42, 220)):		# 7, then 4 but let go
        o.to(x + bx, y + by)				# somewhere else
        o.button(True)
        if by == 220:
            o.to(x + 600, y + by)
        o.button(False)
    o.key("ctrl-c")
    got = o.pasted()
    ok &= report(got == "7", "Calculator: a key let go elsewhere is not "
                 "pressed", got)

    o.key("alt-w")
    o.open(5)
    for a, b in (("Coffee", "3.75"), ("Cake", "4.2"), ("Sum", "=sum(b1:b2)"),
                 ("Each", "=B3/3"), ("Most", "=MAX(B1:B2)*2"),
                 ("Avg", "=avg(a1:b2)-count(b1:b4)"), ("Self", "=b7+1")):
        o.type(a + "\t" + b + "\n")
        o.key("left")
    o.key("home", "right", "right", *["pgup"] * 3)
    o.type("=c2+1\n")
    f = o.files().get("Documents/book1.sheet", b"").decode()
    ok &= report("B3==sum(b1:b2)" in f and "A1=Coffee" in f and
                 "C1==c2+1" in f, "Sheet: what is typed is in the file", f)
    ok &= report("FAULT" not in o.log(), "Sheet: a cell that uses itself")
    return ok


NOTE = "Documents/untitled1.txt"


def writing(o):
    ok = True
    o.open(3)
    o.type("one two three\nfour five\n")
    o.key("shift-up")
    o.type("FOUR\n")
    o.key("ctrl-s")				# as Documents/untitled1.txt
    time.sleep(.4)
    o.key("ret")
    time.sleep(.3)
    got = o.files().get(NOTE)
    ok &= report(got == b"one two three\nFOUR\n",
                 "Notepad: typing over a selection, and saving a new file",
                 got)
    x, y, _ = o.open(3)
    o.key("ctrl-a", "ctrl-c", "ctrl-end")
    o.click(x + 14 + 4 * 8 + 10, y + 60, 2)		# the word "two"
    o.key("ctrl-x")
    got = o.pasted()
    ok &= report(got == "two", "Notepad: double-click takes a word", got)
    o.open(3)
    o.key("ctrl-z", "ctrl-y", "ctrl-z", "ctrl-f")
    o.type("three\n")
    o.key("esc")
    o.type("3")
    o.key("ctrl-s")
    got = o.files().get(NOTE)
    ok &= report(got == b"one two 3\nFOUR\n", "Notepad: undo, redo and find",
                 got)
    o.open(3)
    o.drag((x + 14, y + 60), (x + 14 + 8 * 7, y + 60))
    o.key("ctrl-c", "ctrl-a", "ctrl-v", "alt-w")
    time.sleep(.3)
    o.key("s")
    time.sleep(.3)
    got = o.files().get(NOTE)
    ok &= report(got == b"one two", "Notepad: dragging selects, and closing "
                 "asks first", got)

    # A new one, thrown away or saved, is asked about; and there is a name
    # in the way.
    o.key("alt-4")
    time.sleep(.4)
    o.type("other")
    o.key("ctrl-s")
    time.sleep(.4)
    o.type("untitled1\n")
    time.sleep(.3)
    o.key("esc")				# do not replace it
    o.type("two words.txt\n")
    time.sleep(.3)
    o.key("alt-w")
    got = o.files()
    ok &= report(got.get(NOTE) == b"one two" and
                 got.get("Documents/two words.txt") == b"other",
                 "Saving: a name that is taken is asked about", list(got))
    return ok


def filing(o):
    """Files. Nothing in the first list but what is put there."""
    ok = True
    say = lambda line: o.cmd(line, timeout=.6)	# these print nothing
    for name, data in o.files().items():
        if "/" not in name and name.endswith(".txt"):
            say("rm -f " + name)
    for line in ("write one.txt first", "write two.txt second",
                 "write three.txt third", "mkdir Work/Deep"):
        say(line)
    x, y, wide = o.open(1)
    tree = lambda: sorted(n for n in o.files() if "conf" not in n and
                          "state" not in n)
    row = lambda i: (x + 300, y + 74 + 28 * i + 13)
    place = lambda i: (x + 60, y + 27 + 32 * i + (i == 4) * 13)
    show = lambda: o.key("alt-2") or time.sleep(.4)
    base = ["Documents/", "Downloads/", "Pictures/", "Work/", "Work/Deep/"]
    # Folders come first: Documents, Downloads, Pictures, Work, one, three
    o.drag(row(4), row(3))
    got = tree()
    ok &= report("Work/one.txt" in got and "one.txt" not in got,
                 "Files: dragging a file onto a folder", got)
    show()
    o.click(*row(4))
    o.key("shift-down")				# three and two
    o.drag(row(5), place(1))
    got = tree()
    ok &= report("Documents/three.txt" in got and "Documents/two.txt" in got,
                 "Files: dragging several, to a place at the side", got)
    show()
    o.drag(row(3), row(0))			# Work, with all in it
    got = tree()
    ok &= report("Documents/Work/Deep/" in got and "Documents/Work/one.txt"
                 in got and "Work/" not in got, "Files: moving a folder", got)
    show()
    o.click(x + wide - 16 - 40, y + 440 - 50 + 26)	# Undo
    got = tree()
    ok &= report("Work/one.txt" in got and "Documents/Work/" not in got,
                 "Files: taking that back", got)
    show()
    o.click(*row(3), 2)				# into Work
    time.sleep(.3)
    o.click(x + wide - 70, y + 24)			# New folder
    o.type("a b\n")
    o.key("down", "down")				# Deep, one.txt
    o.click(x + wide - 16 - 70 - 6 - 40, y + 440 - 50 + 26)	# Rename
    o.type("uno.txt\n")
    time.sleep(.3)
    got = tree()
    ok &= report("Work/a b/" in got and "Work/uno.txt" in got,
                 "Files: a new folder, and renaming", got)
    show()
    o.key("delete", "backspace", "delete")	# uno.txt; up; then Work
    got = tree()
    ok &= report("Trash/uno.txt" in got and "Trash/Work/a b/" in got and
                 "Work/" not in got, "Files: Delete puts it in Trash", got)
    show()
    o.click(*place(4))
    time.sleep(.3)
    o.click(*row(0))
    o.click(x + wide - 16 - 120 - 6 - 40, y + 440 - 50 + 26)	# Put back
    got = tree()
    ok &= report("Work/a b/" in got and "Trash/uno.txt" in got,
                 "Files: putting it back where it was", got)
    show()
    o.click(x + wide - 70, y + 24)			# Empty Trash
    o.key("esc")
    a = tree()
    show()
    o.click(x + wide - 70, y + 24)
    o.key("ret")
    got = tree()
    ok &= report("Trash/uno.txt" in a and
                 not any(n.startswith("Trash/") and n != "Trash/"
                         for n in got) and set(base) <= set(got),
                 "Files: emptying Trash, once asked", got)
    # What is open follows its file.
    say("edit Documents/two.txt")
    time.sleep(.4)
    o.key("ctrl-end")
    o.type("X")
    say("mv Documents/two.txt Pictures/moved.txt")
    o.key("alt-4", "ctrl-s")
    time.sleep(.3)
    got = o.files()
    ok &= report(b"X" in got.get("Pictures/moved.txt", b"") and
                 "Documents/two.txt" not in got,
                 "Moving a file that is open in Notepad", list(got))
    return ok


DRAWING = "Pictures/drawing1.png"


def drawing(o):
    ok = True
    x, y, _ = o.open(RAIL.index("Paint"))
    X, Y = x + 10, y + 46 + 10			# the paper
    ink = lambda i: (x + 10 + 128 + 12 + 28 * i + 12, Y + 380 + 10 + 22)
    o.click(*ink(8))
    o.drag((X + 50, Y + 50), (X + 400, Y + 50), (X + 400, Y + 250),
           (X + 50, Y + 250), (X + 50, Y + 48))
    o.click(*ink(5))
    o.type("f")
    o.click(X + 200, Y + 150)
    o.key("ctrl-s")				# and the name it suggests
    time.sleep(.4)
    o.key("ret")
    time.sleep(.5)
    got = o.files().get(DRAWING, b"")

    def look(data):
        im = Image.open(io.BytesIO(data)).convert("RGB")
        return im.size, im.getpixel((200, 150)), im.getpixel((200, 50)), \
            im.getpixel((20, 20))
    paper = (255, 255, 255)
    try:
        size, inside, line, out = look(got)
        good = size == (600, 380) and near(inside, (0xf7, 0xc9, 0x31), 3) \
            and near(line, (0x2f, 0x6b, 0xea), 3) and out == paper
        note = (size, inside, line, out)
    except Exception as e:			# noqa: BLE001
        good, note = False, f"{e}: {got[:40]}"
    ok &= report(good, "Paint: a line, a fill, and a PNG others can read",
                 note)
    o.key("alt-f", *"paint", "ret")
    o.type("e]]")
    o.drag((X + 150, Y + 150), (X + 250, Y + 150))
    a = o.shot().getpixel((X + 200, Y + 150))
    o.key("ctrl-z")
    time.sleep(.2)
    b = o.shot().getpixel((X + 200, Y + 150))
    o.key("ctrl-y", "alt-w")
    time.sleep(.3)
    o.key("s")
    time.sleep(.5)
    try:
        size, inside, line, out = look(o.files().get(DRAWING, b""))
    except Exception as e:			# noqa: BLE001
        inside = e
    ok &= report(a == paper and near(b, (0xf7, 0xc9, 0x31), 3) and
                 inside == paper, "Paint: eraser, undo, redo, and saving "
                 "when it closes", (a, b, inside))

    x, y, wide = o.open(1)
    o.click(x + 60, y + 27 + 32 * 2)			# Pictures
    time.sleep(.2)
    o.click(x + 300, y + 74 + 13)
    o.click(x + wide - 16 - 68 - 6 - 76 - 6 - 26, y + 440 - 50 + 26)
    time.sleep(.6)
    f = o.front()
    px = o.shot().getpixel((f[0] - 9 + 10 + 100, f[1] + 43 + 56 + 100)) \
        if f else None
    ok &= report(px and near(px, (0xf7, 0xc9, 0x31), 3),
                 "Paint: opening it again from Files", px)
    return ok


def handy(o):
    ok = True
    o.key("alt-f")
    o.type("(19.99+5)*3\n")
    got = o.pasted()
    ok &= report(got == "74.97", "Search: a sum", got)
    o.cmd("write shopping.txt milk and saffron")
    o.key("alt-f")
    o.type("saffron\n")			# found by what is in it
    time.sleep(.6)
    a = o.front()
    o.key("alt-w")
    time.sleep(.3)
    b = o.front()
    ok &= report(a and b and a != b, "Search: a file by what is in it",
                 (a, b))

    o.open(RAIL.index("Tasks"))
    o.type("water the plants\nring the dentist\nbuy bread\n")
    o.key("up", "up", "ret", "down", "delete")
    got = o.files().get("tasks.txt")
    ok &= report(got == b"[x] water the plants\n[ ] buy bread\n",
                 "Tasks: added, ticked off, deleted", got)
    o.cmd("append tasks.txt [ ] call home")
    time.sleep(1.5)
    x, y, wide = o.open(RAIL.index("Tasks"))
    o.click(x + 26, y + 60 + 2 * 34 + 16)
    got = o.files().get("tasks.txt", b"")
    ok &= report(got.endswith(b"[x] call home\n"),
                 "Tasks: takes over what the terminal added", got)

    o.cmd("timer 2s", "ring")
    end = time.time() + 8
    while "notice: Timer: Time is up." not in o.log() and time.time() < end:
        time.sleep(.2)
    a = o.shot().getpixel((o.w - 100, 40))
    o.click(o.w - 100, 50)
    time.sleep(.3)
    b = o.shot().getpixel((o.w - 100, 40))
    ok &= report("notice: Timer: Time is up." in o.log() and a != b,
                 "Clock: a timer rings, and stops when clicked", (a, b))
    x, y, wide = o.open(RAIL.index("Clock"))
    o.click(x + 10 + 80 + 40, y + 26)
    o.click(x + wide / 2 - 44, y + 75, 5)		# 7:30 to 12:30
    o.click(x + wide / 2 + 44, y + 175, 5)		# and back to 12:05
    o.key("spc")
    got = o.files().get("clock.state")
    ok &= report(got == b"alarm 12:05 on\n", "Clock: setting an alarm", got)

    o.key("alt-1", "alt-p")
    time.sleep(1)
    w = o.front()
    try:
        im = Image.open(io.BytesIO(o.files().get("Pictures/screenshot1.png", b"")))
        im.load()
        good = abs(im.width - w[2] - 20) < 6 and im.height > 300
        note = (im.size, w)
    except Exception as e:			# noqa: BLE001
        good, note = False, e
    ok &= report(good, "A screenshot of the window in front", note)

    o.cmd("cp shopping.txt list.txt")
    o.cmd("mv list.txt plan.txt")
    out = o.cmd("find SAFFRON", "plan.txt: milk")
    got = o.files()
    ok &= report(got.get("plan.txt") == got.get("shopping.txt") ==
                 b"milk and saffron\n" and "list.txt" not in got and
                 "shopping.txt: milk and saffron" in out,
                 "The terminal: cp, mv and find", out)
    out = o.cmd("calc 1/8 + 2", "2.125")
    ok &= report("2.125" in out, "The terminal: calc", out)
    return ok


def showable():
    """A picture in four colours, in three formats, and two pages."""
    four = Image.new("RGB", (400, 200), RED4)
    four.paste(GREEN4, (200, 0, 400, 100))
    four.paste(BLUE4, (0, 100, 200, 200))
    four.paste((0, 0, 0), (200, 100, 400, 200))
    out = {}
    for name, how in (("a.png", "PNG"), ("b.jpg", "JPEG"), ("c.webp", "WEBP")):
        f = io.BytesIO()
        four.save(f, how, quality=95)
        out[name] = f.getvalue()
    out["d.svg"] = (b'<svg xmlns="http://www.w3.org/2000/svg" width="400" '
                    b'height="200"><rect width="200" height="200" '
                    b'fill="#dc1e1e"/><rect x="200" width="200" height="200" '
                    b'fill="#1e1edc"/></svg>')
    body, at = b"%PDF-1.4\n", []
    for i, x in enumerate((
            b"<</Type/Catalog/Pages 2 0 R>>",
            b"<</Type/Pages/Kids[3 0 R 4 0 R]/Count 2"
            b"/MediaBox[0 0 400 400]>>",
            b"<</Type/Page/Parent 2 0 R/Contents 5 0 R>>",
            b"<</Type/Page/Parent 2 0 R/Contents 6 0 R>>",
            b"<</Length 34>>stream\n.863 .118 .118 rg 0 0 400 400 re f\n"
            b"endstream",
            b"<</Length 34>>stream\n.118 .118 .863 rg 0 0 400 400 re f\n"
            b"endstream")):
        at.append(len(body))
        body += b"%d 0 obj" % (i + 1) + x + b"endobj\n"
    out["e.pdf"] = (body + b"xref\n0 7\n0000000000 65535 f \n" +
                    b"".join(b"%010d 00000 n \n" % a for a in at) +
                    b"trailer<</Size 7/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF" %
                    len(body))
    out["f.txt"] = b"only words\n"
    return out


def looking(o):
    """Preview, by way of the terminal, the keys and the mouse."""
    o.open(0)
    o.type("open a.png\n")
    time.sleep(1.5)
    x, y, wide = o.front()
    x, y, wide = x - 9, y + 43, wide + 20
    cx, cy = x + wide // 2, y + 48 + (600 - 48) // 2

    def sees(left_up, right_down, what, wait=6):
        """Either side of the middle, once it has been drawn."""
        end = time.time() + wait
        while True:
            im = o.shot()
            a = im.getpixel((cx - 60, cy - 40))
            b = im.getpixel((cx + 60, cy + 40))
            ok = near(a, left_up, 40) and near(b, right_down, 40)
            if ok or time.time() > end:
                return report(ok, what, f"{a} and {b}")
            time.sleep(.2)

    black = (0, 0, 0)
    ok = sees(RED4, black, "Preview: a PNG")
    o.key("r")
    ok &= sees(BLUE4, GREEN4, "Preview: turned a quarter")
    o.key("right")
    ok &= sees(RED4, black, "Preview: the next one, a JPEG")
    o.key("right")
    ok &= sees(RED4, black, "Preview: and a WebP")
    o.key("right")
    ok &= sees(RED4, BLUE4, "Preview: an SVG")
    o.key("right")
    ok &= sees(RED4, RED4, "Preview: a PDF")
    o.key("2", "ret")
    ok &= sees(BLUE4, BLUE4, "Preview: its second page, by number")
    o.key("esc")
    time.sleep(3)
    im = o.shot().crop((x, y + 48, x + wide, y + 48 + 300))
    seen = [sum(n for n, p in im.resize((wide // 4, 75), Image.NEAREST)
                .getcolors(1 << 20) if near(p, c, 40))
            for c in (RED4, GREEN4, BLUE4)]
    ok &= report(all(n > 60 for n in seen), "Preview: all of them, small",
                 seen)
    o.key("home", "e")
    # The first of them is the PNG; its pencil opens Paint.
    o.key("ret")
    time.sleep(1)
    # What the pencil is for comes up under it, and goes when Paint is there.
    label = lambda: sum(n for n, c in o.shot().crop(
        (x + wide - 130, y + 50, x + wide, y + 84)).getcolors(9999)
        if c == (0x26, 0x26, 0x2e))
    o.to(x + wide - 24, y + 24)
    time.sleep(.6)
    up = label()
    o.key("e")
    time.sleep(1.5)
    f = o.front()
    ok &= report(f and f[2] + 20 < wide, "Preview: hands a picture to Paint", f)
    down = label()
    ok &= report(up > 500 and down < 50, "Preview: and takes its label down",
                 (up, down))
    return ok


def new_look(o):
    """The dock and the rest of it, from Settings and back again."""
    for p in ("tones", "puzzle", "snake", "monitor"):
        o.cmd("pkg install " + p, "installed")
    o.cmd("clear")
    before = o.shot()
    o.key("alt-f")
    time.sleep(.5)
    o.type("settings\n")
    time.sleep(.8)
    o.key("right")                      # the first there is
    time.sleep(1.5)
    o.to(o.w // 2, 60)
    time.sleep(.4)
    im = o.shot()
    y = o.h - 45                        # the middle of the dock
    left, right = dock(o)
    px = im.load()
    light = [sum(px[x, y - 28]) for x in
             (left - 40, left + 40, right - 40, right + 40)]
    ok = report(min(light[1:3]) > max(light[0], light[3]) + 60,
                "new look: a dock, in the middle, with what it keeps", light)

    # Over every tile and away again: nothing may be left behind, and glass
    # that was blurred twice would be.
    for x in range(left + 4, right, 26):
        o.to(x, y)
    o.to(o.w // 2, 60)
    time.sleep(.6)
    diff = ImageChops.difference(no_clock(im), no_clock(o.shot()))
    ok &= report(not diff.getbbox(), "new look: the pointer leaves no trace",
                 diff.getbbox())

    # A window over the glass and back.
    o.key("alt-w", "alt-w")
    time.sleep(.6)
    o.key("alt-1")
    time.sleep(1)
    a = o.shot()
    tile = left + 60 + 26                       # the first, for Terminal
    o.click(tile + 52, y)
    time.sleep(.8)
    b = o.shot()
    ok &= report(ImageChops.difference(a, b).crop((0, 0, o.w, o.h - 90))
                 .getbbox() is not None, "new look: a tile opens its window")
    o.key("alt-w")
    o.to(o.w // 2, 60)
    time.sleep(.5)
    diff = ImageChops.difference(no_clock(a), no_clock(o.shot()))
    box = diff.getbbox()
    # All but the Terminal's cursor, which blinks.
    ok &= report(not box or box[2] - box[0] < 20,
                 "new look: and leaves the desktop as it was", box)
    o.type("set look.new off\n")
    time.sleep(1.5)
    # The mark, and round it, short of the shadow of a window beside it.
    rail = (14, 14, 70, 60)
    diff = ImageChops.difference(before.crop(rail), o.shot().crop(rail))
    ok &= report(not diff.getbbox(), "new look: off, and the rail is back",
                 diff.getbbox())
    return ok


def glass(o):
    """Liquid glass: clear in the middle, bent at the rim, and gone when it is
    switched off."""
    o.cmd("set beta.look on", "look.new")     # as it was called in beta
    o.key("alt-w", "alt-w")             # as many as may have been open
    o.to(o.w // 2, 60)
    time.sleep(1.5)
    frosty = o.shot()
    o.cmd("set look.glass on", "look.glass")
    o.key("alt-w")
    time.sleep(1)
    bare = o.shot()
    o.cmd("clear")                      # Alt-1 again would open another
    at = len(o.log())
    o.type("help")
    o.printed(at, "write a line")
    time.sleep(.5)
    a = o.shot()
    box = ImageChops.difference(bare, a).crop((0, 0, o.w, o.h - 100)).getbbox()

    # The Terminal, moved until its words are behind the dock.
    x, y = (box[0] + box[2]) // 2, box[1] + 34
    down = o.h - 230 - y
    left, right = dock(o)
    over = left - box[0]                # and those begin where it does
    o.drag((x, y), (x + over, y + down))
    o.to(o.w // 2, 60)
    time.sleep(.6)
    b = o.shot()
    top = o.h - 78
    pa, pb = a.load(), b.load()

    def same(rows, cols):
        """Of what is not plain there, how much is where it was."""
        plain = pa[box[0] + 60, box[1] + 60]
        dots = [(x, y) for y in rows for x in cols
                if not near(pa[x - over, y - down], plain, 90)]
        return len(dots), sum(near(pa[x - over, y - down], pb[x, y], 24)
                              for x, y in dots) / max(len(dots), 1)

    inside = range(left + 36, min(box[2] + over - 60, right - 90))
    under = [x for x in inside
             if all(near(pb[x, y], pa[x - over, y - down], 24)
                    for y in range(top + 28, top + 38))]
    n, ratio = same(range(top + 27, top + 39), under)
    ok = report(len(under) > 20 and n > 10 and ratio > .9,
                "glass: clear in the middle", (len(under), n, ratio))
    n, ratio = same(range(top + 1, top + 9), inside)
    ok &= report(n > 30 and ratio < .6, "glass: what is behind the rim is bent",
                 (n, ratio))

    # Over all of it and away again.
    for x in range(20, o.w, 26):
        o.to(x, top + 33)
    o.to(o.w // 2, 60)
    time.sleep(.6)
    crop = (0, top - 60, o.w, o.h)
    diff = ImageChops.difference(no_clock(b).crop(crop),
                                 no_clock(o.shot()).crop(crop)).getbbox()
    ok &= report(not diff or diff[2] - diff[0] < 20,    # the cursor, blinking
                 "glass: the pointer leaves no trace", diff)

    # A button, held down and let go of beside it: nothing is left of that.
    o.key("alt-w", "alt-f")
    o.type("calc\n")
    time.sleep(1)
    a = o.shot()
    box = ImageChops.difference(bare, a).crop((0, 0, o.w, top)).getbbox()
    x, y = box[0] + 60, box[3] - 160
    o.to(x, y)
    o.button(True)
    time.sleep(.3)
    held = ImageChops.difference(a, o.shot()).crop((0, 0, o.w, top)).getbbox()
    o.to(o.w // 2, 60)
    o.button(False)
    time.sleep(.5)
    diff = ImageChops.difference(a, o.shot()).crop((0, 0, o.w, top)).getbbox()
    ok &= report(held and not diff, "glass: a button goes down and comes up",
                 (box, held, diff))

    o.key("alt-w")
    o.cmd("set look.glass off", "look.glass")
    o.key("alt-w", "alt-w")
    o.to(o.w // 2, 60)
    time.sleep(1)
    diff = ImageChops.difference(no_clock(frosty), no_clock(o.shot()))
    ok &= report(not diff.getbbox(), "glass: off, and it was never there",
                 diff.getbbox())
    return ok


def start(o):
    """The Start menu and what the dock keeps."""
    o.cmd("set look.new on", "look.new")
    for p in ("tones", "puzzle", "snake", "monitor"):
        o.cmd("pkg install " + p, "installed")
    o.cmd("clear")
    rest = (o.w // 2, 60)

    def still(wait=.7):
        o.to(*rest)
        time.sleep(wait)
        return o.shot()

    def crop(im, far=100):              # the desktop, not the dock
        return im.crop((0, 0, o.w, o.h - far))

    def changed(a, b, far=100):
        box = ImageChops.difference(crop(a, far), crop(b, far)).getbbox()
        # The Terminal's cursor blinks.
        return box if box and box[2] - box[0] > 20 else None

    y = o.h - 45
    left, right = dock(o)
    bare = still()

    # The mark. Three slabs over the dock, the one in the middle shorter:
    # kernel/start.c.
    o.click(left + 32, y)
    menu = still(1.2)
    px = menu.load()
    x0 = (o.w - 620) // 2
    low = o.h - 78 - 10 - 52
    mid = low - 10 - (4 * 84 + 20 + 3 * 24)
    ok = report(near(px[x0 + 300, mid - 14], (0xc6, 0x4c, 0x28), 12) and
                near(px[x0 + 10, mid + 60], bare.load()[x0 + 10, mid + 60],
                     60) and changed(bare, menu) is not None,
                "start: the mark opens it", px[x0 + 300, mid - 14])

    # Every application has a picture, and one of its own. The plain marks
    # that stand in for one that will not draw have a handful of colours.
    def cell(name):
        i = RAIL.index(name)
        i, row = ((i % 6, i // 6) if i < 10 else (i - 10, 2) if i < 14
                  else (i - 14, 3))
        return (x0 + 24 + 10 + i * 92 + 46,
                mid + 10 + 24 * max(row, 1) + row * 84 + 33)
    seen, few = set(), []
    for name in RAIL:
        x, at = cell(name)
        tile = menu.crop((x - 18, at - 14, x + 18, at + 14))
        seen.add(tile.tobytes())
        if len(tile.getcolors(9999)) < 60:
            few.append(name)
    ok &= report(len(seen) == len(RAIL) and not few,
                 "every application is in it, with its own icon", few)

    for i in range(0, 620, 31):
        o.to(x0 + i, mid + 200)
    o.key("esc")
    left_over = changed(bare, still())
    ok &= report(not left_over, "start: Escape, and it was never there",
                 left_over)

    # One the dock does not keep is on it for as long as it is open.
    o.key("alt-spc")
    time.sleep(.6)
    o.click(*cell("Calculator"))
    opened = still(1)
    l2, r2 = dock(o, more=1)
    edge = (l2 + 4, o.h - 78, left - 2, o.h - 12)
    wider = ImageChops.difference(bare.crop(edge), opened.crop(edge)).getbbox()
    o.key("alt-w")
    left_over = changed(bare, still())
    ok &= report(None not in (changed(bare, opened), wider) and not left_over,
                 "start: opens one, which is on the dock until it is closed",
                 (wider, left_over))

    # By name, and what begins with it comes first.
    at = len(o.log())
    o.key("alt-f")
    o.type("se\n")
    settings = still(1)
    o.key("alt-w")
    ok &= report(changed(bare, settings) is not None and
                 "PANIC" not in o.log()[at:], "start: finds one by its name")

    # The key with the logo, by itself; with another it was not for us.
    o.key("meta_l")
    a = still(1)
    o.key("meta_l")
    b = still()
    o.key("meta_l-shift")
    c = still()
    ok &= report(changed(bare, a) is not None and not changed(bare, b) and
                 not changed(bare, c), "start: the Windows or Command key",
                 (changed(bare, a), changed(bare, b), changed(bare, c)))

    # Edit dock: Calculator on, Paint off, and settings.conf says so.
    o.key("alt-spc")
    time.sleep(.6)
    o.click(x0 + 50, low + 26)
    o.click(*cell("Calculator"))
    o.click(*cell("Paint"))
    o.click(x0 + 620 - 40, low + 26)
    o.key("esc")
    time.sleep(.5)
    kept = [line for line in o.cmd("cat settings.conf", "dock.apps")
            .splitlines() if "dock.apps" in line]
    want = [n for n in DOCK if n != "Paint"] + ["Calculator"]
    ok &= report(bool(kept) and kept[0].split(None, 1)[1].strip() == ",".join(want),
                 "start: the dock keeps what it is told to", kept)
    o.click(o.w // 2, y)                # still there to be used
    return ok


def beside(o):
    """What is either side of the dock, the wallpapers, and the three controls
    of a window in the new look."""
    o.cmd("set look.new on", "look.new")
    o.cmd("clear")
    rest = (o.w // 2, 60)
    y = o.h - 45

    def still(wait=.7):
        o.to(*rest)
        time.sleep(wait)
        return no_clock(o.shot())

    def changed(a, b):
        box = ImageChops.difference(a, b).getbbox()
        return box if box and box[2] - box[0] > 20 else None

    def yes(*what):
        return all(bool(x) for x in what)

    def told(key):
        """What the setting is, from the file it is kept in."""
        said = o.cmd("cat settings.conf", key)
        return [x.split()[1] for x in said.splitlines()
                if x.split()[:1] == [key]][-1]

    bare = still()
    for x in list(range(20, 220, 26)) + list(range(o.w - 160, o.w - 14, 26)):
        o.to(x, y)
    left_over = changed(bare, still())
    ok = report(not left_over, "beside the dock: the pointer leaves no trace",
                left_over)

    # The time: it opens the Calendar, and there is only ever one.
    o.click(60, y)
    a = still(1)
    o.click(60, y)
    b = still()
    o.key("alt-w")
    left_over = changed(bare, still())
    ok &= report(yes(changed(bare, a), not changed(a, b), not left_over),
                 "the time: opens the Calendar",
                 (changed(bare, a), changed(a, b), left_over))

    # The quick settings, over what is on the right: 348 by 254, and the
    # tiles 153 by 58 in from its corner by 14.
    qx, qy = o.w - 12 - 348, o.h - 78 - 10 - 250

    def quick():
        o.click(o.w - 50, y)
        time.sleep(.7)

    quick()
    box = changed(bare, still())
    o.to(qx + 60, qy + 40)
    o.to(qx + 230, qy + 110)
    o.key("esc")
    left_over = changed(bare, still())
    ok &= report(yes(box, not left_over) and abs(box[0] - qx) < 34,
                 "quick settings: over it, and gone with Escape",
                 (box, left_over))
    quick()
    o.click(qx + 60, qy + 14 + 58 + 10 + 29)
    o.key("esc")
    dark, theme = still(), told("look.theme")
    o.key("alt-q", "down", "down", "ret", "esc")
    time.sleep(.5)
    ok &= report(yes(theme == "Ink", told("look.theme") == "Paper",
                     changed(bare, dark)), "quick settings: dark, and back", theme)
    quick()
    line = qy + 14 + 2 * 68 + 22
    x0, x1 = qx + 14 + 60, qx + 348 - 14 - 22
    o.drag((x0 + 4, line), (x0 + 60, line), (x1 + 30, line))
    o.key("esc")
    full = told("sound.volume")
    quick()
    o.click(qx + 14 + 24, line)
    o.click(o.w // 2, 200)              # and beside it, which closes it
    ok &= report((full, told("sound.volume")) == ("Full", "Off"),
                 "quick settings: the volume", full)
    there = (qx - 20, qy - 20, o.w, y - 50)
    ok &= report(not changed(bare.crop(there), still().crop(there)),
                 "quick settings: closed by a click beside them")

    # Every wallpaper is another, and all of the screen has one.
    names = ["Folds", "Peaks", "Contours", "Aurora", "Orbit", "Bloom",
             "Strokes", "Plain"]
    seen = {}
    for n in names:
        o.cmd("set look.wallpaper " + n, "look.wallpaper")
        o.key("alt-h")
        seen[n] = still(1.2)
        o.key("alt-1")
        time.sleep(.6)
    alike = [(a, b) for i, a in enumerate(names) for b in names[:i]
             if not changed(seen[a].crop((0, 0, o.w, 90)),
                            seen[b].crop((0, 0, o.w, 90)))]
    flat = [n for n in names[:-1]
            if len(seen[n].convert("L").getcolors(256) or range(99)) < 60]
    ok &= report(not alike and not flat, "wallpapers: each is another",
                 (alike, flat))

    # Picked from the small ones in Settings, which is the last of them.
    o.key("alt-h")
    bare = still(1)
    o.key("alt-f")
    time.sleep(.4)
    o.type("wallpaper\n")
    a = still(1.2)
    box = changed(bare, a)
    # Its left edge and the end of its header, without the shadow.
    px = a.load()
    x0 = next(x for x in range(box[0], box[2]) if sum(px[x, box[1] + 90]) > 600)
    y0 = next(y for y in range(box[1], box[3]) if sum(px[x0 + 360, y]) > 600)
    o.click(x0 + 136 + 8 + 200, y0 + 44 + 14 + 58 * 5 + 29)
    time.sleep(.8)
    o.key("alt-1")
    time.sleep(.5)
    picked = told("look.wallpaper")
    ok &= report(picked == "Peaks", "wallpapers: picked in Settings",
                 (picked, box, x0, y0))

    # Hide, all of the screen, close: on their rounds, from the right.
    o.key("alt-h")
    time.sleep(.4)
    control = [x0 + 720 - 11 - (3 - i) * 32 + 13 + 1 for i in range(3)]
    o.key("alt-9")                      # to the front with it
    time.sleep(.5)
    before = still()
    o.click(control[1], y0 + 22)
    large = still(1)
    o.click(o.w - 10 - 10 - 48 + 1, 10 + 22)
    again = still(1)
    o.click(control[0], y0 + 22)
    hidden = still(1)
    o.key("alt-9")
    time.sleep(.5)
    back = still()
    o.click(control[2], y0 + 22)
    closed = still(1)
    top = (0, 0, o.w, y - 40)
    ok &= report(yes(changed(before, large), not changed(before, again),
                     changed(before, hidden), not changed(before, back),
                     not changed(hidden.crop(top), closed.crop(top))),
                 "a window: its three controls",
                 [changed(before, x) for x in
                  (large, again, hidden, back, closed)])
    return ok


def doom(o):
    """The largest thing in the App Store, as one plays it."""
    o.cmd("set look.new on", "look.new")
    room = lambda: int(re.search(r"available\s+(\d+)", o.cmd("mem")).group(1))
    had = room()
    ok = report("Doom: playing" in o.cmd("doom", "Doom: playing", 60),
                "Doom: starts", o.log()[-900:])
    time.sleep(1)
    before = o.shot()
    o.key("alt-ret")
    time.sleep(1)
    full = o.shot()
    wide = o.h * 4 // 3
    x0 = (o.w - wide) // 2
    # 320 by 200 of its own, over all of the height and black at the sides.
    at = lambda x, y: (x0 + x * wide // 320, y * o.h // 200)
    part = lambda im, a, b, c, d: im.crop((*at(a, b), *at(c, d)))
    dark = full.crop((0, 0, x0 - 2, o.h)).getextrema()
    ok &= report(max(hi for _, hi in dark) < 8 and
                 ImageChops.difference(before, full).getbbox() ==
                 (0, 0, o.w, o.h), "Doom: full screen", dark)
    for k in ("esc", "ret", "ret", "ret"):  # a new game
        o.key(k)
        time.sleep(.6)
    time.sleep(3)

    def hold(k, seconds):
        for down in (True, False):
            o.ask("input-send-event", events=[{"type": "key", "data": {
                "down": down, "key": {"type": "qcode", "data": k}}}])
            time.sleep(seconds if down else .4)

    ammo = lambda: part(o.shot(), 2, 170, 44, 184)
    fifty = ammo()
    first = o.shot()
    hold("w", 1)
    walked = o.shot()
    ok &= report(ImageChops.difference(part(first, 0, 30, 320, 150),
                                       part(walked, 0, 30, 320, 150))
                 .getbbox() is not None and not
                 ImageChops.difference(fifty, ammo()).getbbox(),
                 "Doom: W walks")
    hold("f", .2)
    time.sleep(.6)
    ok &= report(ImageChops.difference(fifty, ammo()).getbbox() is not None,
                 "Doom: F shoots")
    o.key("f2")                         # save it
    time.sleep(.6)
    o.key("ret")
    time.sleep(.4)
    o.type("one")
    o.key("ret")
    time.sleep(1.5)
    o.key("alt-ret")
    time.sleep(.6)
    # Another window in front: it waits.
    o.key("alt-1")
    time.sleep(1)
    middle = lambda: o.shot().crop((o.w // 2, o.h // 3, o.w * 3 // 4,
                                    o.h // 2))
    a = middle()
    time.sleep(1)
    ok &= report(not ImageChops.difference(a, middle()).getbbox(),
                 "Doom: waits while something else is in front")
    o.key("alt-tab")
    time.sleep(.8)
    n = len(o.log())
    o.key("alt-w")
    end = time.time() + 10
    while "Doom: over" not in o.log()[n:] and time.time() < end:
        time.sleep(.1)
    ok &= report("Doom: over" in o.log()[n:], "Doom: closes", o.log()[n:])
    time.sleep(1)
    left = room()
    ok &= report(abs(had - left) < 600, "Doom: and gives the memory back",
                 f"{had} {left}")
    saved = [f for f in o.files() if f.startswith("Apps/Doom/")]
    return ok & report(any("sav" in f.lower() for f in saved),
                       "Doom: the game was saved", saved)


def locked(o):
    """The lock screen: nobody past it without the password, and nobody
    who reads the disk knows what that is."""
    word = "Pass word-9"

    def says(what, since=0, secs=6):
        end = time.time() + secs
        while time.time() < end:
            if what in o.log()[since:]:
                return True
            time.sleep(.1)
        return False

    def make(*words):
        o.key("alt-l")
        time.sleep(.5)
        for i, w in enumerate(words):
            o.type(w)
            o.key("tab" if i < len(words) - 1 else "ret")
        time.sleep(.8)

    make("abc", "abc")
    ok = report("Password set" not in o.log(), "Lock: three letters are few")
    o.key("esc")
    make(word, "Pass word-8")
    ok &= report("Password set" not in o.log(), "Lock: a slip is noticed")
    o.key("esc")
    make(word, word)
    ok &= report(says("Password set"), "Lock: a password is made")
    got = o.files().get("lock.conf", b"").split()
    good = len(got) == 4 and int(got[1]) >= 4096 and hashlib.pbkdf2_hmac(
        "sha256", word.encode(), bytes.fromhex(got[2].decode()),
        int(got[1])).hex().encode() == got[3]
    ok &= report(good, "Lock: and kept as PBKDF2", got)
    with open(o.path(".img"), "rb") as f:
        ok &= report(word.encode() not in f.read(),
                     "Lock: the word itself is nowhere on the disk")

    # With a command half typed, and then everything tried at it.
    o.key("alt-1")
    o.type("write in.txt ")
    o.key("alt-l")
    ok &= report(says("[orvix] locked"), "Lock: Alt-L locks")
    time.sleep(1)                   # until it is on the screen as well
    a = o.shot()
    o.key("x", "ret", "alt-1", "alt-w", "alt-spc", "alt-f", "alt-q", "alt-t",
          "alt-tab", "alt-p", "print", "ret", "f1", "ctrl-v", "esc")
    for x, y in ((60, 60), (o.w // 2, o.h - 40), (o.w - 60, o.h - 40),
                 (60, o.h - 40), (300, 300)):
        o.click(x, y, 2)
    o.to(o.w // 2, o.h // 2)
    time.sleep(1.5)
    b = o.shot()
    ok &= report("unlocked" not in o.log() and
                 near(a.getpixel((200, 200)), b.getpixel((200, 200)), 12),
                 "Lock: nothing gets through",
                 (a.getpixel((200, 200)), b.getpixel((200, 200)),
                  o.log()[-600:]))
    at = len(o.log())
    time.sleep(5)                       # some of those were tries
    o.type(word)
    o.key("ret")
    ok &= report(says("[orvix] unlocked", at), "Lock: the password does")
    o.key("ret")
    time.sleep(.5)
    got = o.files()
    ok &= report("in.txt" in got and not any("screenshot" in f for f in got),
                 "Lock: all is as it was", sorted(got)[:40])

    o.key("alt-l")
    for i in range(5):
        at = len(o.log())
        o.type("guess%d" % i)
        o.key("ret")
        ok &= says("wrong password", at) or report(False, "Lock: a guess")
    at = len(o.log())
    o.type(word)                        # too soon now, even that
    o.key("ret")
    time.sleep(1.5)
    ok &= report("unlocked" not in o.log()[at:], "Lock: guessing gets slow")
    time.sleep(5)
    o.type(word)
    o.key("ret")
    ok &= report(says("unlocked", at), "Lock: and that passes")
    o.files()

    # Another start, with this disk.
    b = Orvix(os.path.dirname(o.path("")), "again", image=o.path(".img"))
    try:
        b.key("alt-1")
        b.type("write out.txt no")
        b.key("ret")
        time.sleep(1.5)
        at = len(b.log())
        ok &= report("unlocked" not in b.log(), "Lock: starts locked")
        b.type(word)
        b.key("ret")
        time.sleep(1.5)
        ok &= report("unlocked" in b.log()[at:], "Lock: and lets in")
        b.cmd("rm lock.conf")           # that alone does not take it off
        b.key("alt-l")
        time.sleep(1)
        b.type(word)
        b.key("ret")
        ok &= report("out.txt" not in b.files(),
                     "Lock: what was typed went nowhere")
    finally:
        ok &= report(b.close(), "Lock: no faults the second time")
    return ok


def desktops(o):
    """Four of them, by the keys and with the mouse."""
    o.cmd("set look.new on", "look.new")
    o.cmd("rm nothing")
    seen = lambda: re.findall(r"\[orvix\] desktop (\d)", o.log())
    quiet = lambda: time.sleep(.5)
    here = o.shot().getpixel((300, 300))
    o.key("ctrl-alt-right")
    quiet()
    ok = report(seen() == ["2"] and
                not near(here, o.shot().getpixel((300, 300)), 60),
                "Desktops: the second is empty", seen())
    o.type("write lost.txt x")
    o.key("ret", "alt-tab")
    quiet()
    ok &= report(seen() == ["2"], "Desktops: Alt-Tab stays on it", seen())
    o.key("alt-1")
    quiet()
    ok &= report(seen() == ["2", "1"] and
                 near(here, o.shot().getpixel((300, 300)), 12),
                 "Desktops: the dock goes to where a window is", seen())
    o.key("ctrl-alt-shift-right")
    quiet()
    o.type("write with.txt x")
    o.key("ret")
    quiet()
    ok &= report(seen() == ["2", "1", "2"], "Desktops: with a window", seen())

    # The quick settings have all four. The Terminal goes to the last.
    x, y = o.w - 345, o.h - 382
    o.key("alt-q")
    quiet()
    o.drag((x + 82 + 18, y + 14), (x + 246 + 36, y + 25))
    quiet()
    ok &= report(seen() == ["2", "1", "2"] and
                 not near(here, o.shot().getpixel((300, 300)), 60),
                 "Desktops: a window dragged to another", seen())
    o.click(x + 246 + 60, y + 38)
    quiet()
    o.key("esc")
    o.type("write there.txt x")
    o.key("ret")
    quiet()
    ok &= report(seen()[-1] == "4", "Desktops: a click goes to one", seen())

    # Something not saved, on one that is not to be seen.
    o.key("ctrl-alt-3")
    quiet()
    o.type("lost again")
    o.key("alt-4")
    quiet()
    o.type("words nobody has saved")
    o.key("ctrl-alt-1")
    quiet()
    o.key("ctrl-alt-delete")
    time.sleep(1)
    ok &= report(seen()[-2:] == ["1", "3"] and
                 o.log().count("starting desktop") == 1,
                 "Desktops: restarting asks about what is on another", seen())
    o.key("esc")
    o.key("alt-1")
    quiet()
    got = o.files()
    return ok & report("lost.txt" not in got and "with.txt" in got and
                       "there.txt" in got, "Desktops: typing goes to what "
                       "is there", sorted(got)[:40])


# A laptop's battery, as firmware describes one: this is, compiled,
#
#   Scope (\\_SB) {
#     OperationRegion (COM2, SystemIO, 0x2F8, 8)
#     Field (COM2, ByteAcc, NoLock, Preserve) { LAST, 7, PLUG, 1 }
#     Device (ADP1) { Name (_HID, "ACPI0003")  Method (_PSR) { Return (PLUG) } }
#     Device (BAT0) {
#       Name (_HID, EisaId ("PNP0C0A"))
#       Name (PBST, Package (4) { 0, 0, 0, 12000 })
#       Method (_STA) { Return (0x1F) }
#       Method (_BIF) { Return (Package (13) { 0, 55000, 50000, 1, 12000,
#                               0, 0, 1, 1, "Test", "1", "LION", "Orvix" }) }
#       Method (_BST) {
#         Local0 = LAST
#         If (PLUG) { PBST [0] = 2 } Else { PBST [0] = 1 }
#         PBST [1] = 10000
#         PBST [2] = Local0 * 500
#         Return (PBST) } } }
#
# It is as full as the last byte that came in at the second serial port.
BATTERY = bytes.fromhex("""
    535344540c01000002c14f5256495800424154544552590001000000494e544c2806
    232010470e5c5f53425f5b80434f4d32010bf8020a085b8110434f4d32014c415354
    07504c5547015b822041445031085f4849440d414350493030303300140b5f505352
    00a4504c55475b824e0942415430085f4849440c41d00c0a08504253541208040000
    000be02e14095f53544100a40a1f142f5f42494600a412270d000bd8d60b50c3010b
    e02e000001010d54657374000d31000d4c494f4e000d4f72766978001445045f4253
    5400704c41535460a00f504c5547700a0288504253540000a10a7001885042535400
    00700b10278850425354010077600bf40188504253540a0200a450425354
""")


def laptop(work, tag):
    table = os.path.join(work, tag + ".aml")
    with open(table, "wb") as f:
        f.write(BATTERY)
    com = os.path.join(work, tag + ".com")
    return ("-acpitable", f"file={table}", "-chardev",
            f"socket,id=com,path={com},server=on,wait=off",
            "-device", "isa-serial,chardev=com,index=1")


def powered(o):
    """A laptop's battery: shown, and a word when it is nearly empty."""
    com = socket.socket(socket.AF_UNIX)
    com.connect(o.path(".com"))

    def level(percent, plugged=0):
        com.sendall(bytes([percent | plugged << 7]))
        time.sleep(1.2)
        o.cmd("battery")
        time.sleep(1.2)
        return o.cmd("battery")

    pill = lambda: o.shot().crop((o.w - 260, o.h - 80, o.w, o.h))
    o.cmd("set look.new on", "look.new")
    s = level(80)
    ok = report("80%, about 4 h left" in s, "Battery: 80%", s)
    a = pill()
    s = level(80, 1)
    ok &= report("80%, charging" in s, "Battery: plugged in", s)
    b = pill()
    ok &= report(a.tobytes() != b.tobytes(), "Battery: the sign shows it")
    if os.environ.get("KEEP"):
        o.key("alt-q")
        time.sleep(.5)
        o.shot().save(os.path.join(os.environ["KEEP"], "battery.png"))
        o.key("esc")
    s = level(18)
    time.sleep(.5)
    if os.environ.get("KEEP"):
        o.shot().save(os.path.join(os.environ["KEEP"], "low.png"))
    level(17)
    level(9)
    level(4)
    said = re.findall(r"notice: The battery is low: (\d+)%", o.log())
    ok &= report(said[-3:] == ["18", "9", "4"], "Battery: low, said three times",
                 said)
    com.close()
    return ok


def noticing(o):
    """Notices come up, are kept, and lead somewhere."""
    o.cmd("set look.new on", "look.new")
    corner = lambda im: im.crop((o.w - 340, 28, o.w - 30, 84))
    had = lambda: re.findall(r"\d\d:\d\d  (.*)", o.cmd("notices"))
    ok = report("nothing has happened" in o.cmd("notices"),
                "Notices: none yet")
    bare = corner(o.shot())
    window = lambda: o.shot().getpixel((o.w // 2 - 100, 500))

    def on_it():
        o.click(o.w - 150, 50)
        o.to(o.w // 2, o.h - 200)
        time.sleep(.6)

    o.cmd("timer 2s", "ring in")
    time.sleep(3)
    ok &= report(corner(o.shot()).tobytes() != bare.tobytes(),
                 "Notices: a timer")
    on_it()
    a = window()
    ok &= report(corner(o.shot()).tobytes() == bare.tobytes(),
                 "Notices: a click makes it quiet")
    time.sleep(4)                   # and only that
    o.key("alt-p")
    time.sleep(1)
    on_it()
    ok &= report(not near(a, window(), 60),
                 "Notices: a click opens the picture")
    o.key("alt-w")
    got = had()
    ok &= report(got == ["Screenshot: screenshot1.png",
                         "Timer: Time is up."], "Notices: both are kept", got)

    o.cmd("set system.quiet on", "system.quiet")
    o.key("alt-p")
    time.sleep(.8)
    ok &= report(corner(o.shot()).tobytes() == bare.tobytes() and
                 had()[0] == "Screenshot: screenshot2.png",
                 "Notices: do not disturb", had())
    o.cmd("timer 1s", "ring in")
    time.sleep(2)
    ok &= report(corner(o.shot()).tobytes() != bare.tobytes(),
                 "Notices: but an alarm may")
    on_it()
    ok &= report(had()[0] == "Timer: Time is up." and len(had()) == 3,
                 "Notices: the same one is there once", had())

    # In the list, by the keys to the oldest, and then all of them away.
    a = window()
    o.key("alt-q", "up", "up", "up", "up", "up", "up", "ret")
    time.sleep(.6)
    ok &= report(not near(a, window(), 60), "Notices: one from the list")
    said = o.log()
    o.click(o.w - 60, o.h - 40)
    time.sleep(.5)
    x, y = o.w - 76, o.h - 578 - 3 * 58 + 145
    o.click(x, y)
    time.sleep(.5)
    if os.environ.get("KEEP"):
        o.shot().save(os.path.join(os.environ["KEEP"], "notes.png"))
    o.key("esc")
    ok &= report("nothing has happened" in o.cmd("notices"),
                 "Notices: Clear", o.log()[len(said):])
    return ok


def older(o):
    """With the settings of 1.9, which knew the new look as a beta."""
    said = o.cmd("set", "Security")
    want = {"look.new": "on", "look.glass": "on", "look.theme": "Slate"}
    got = dict(line.split()[:2] for line in said.splitlines()
               if len(line.split()) > 2)
    return report(all(got.get(k) == v for k, v in want.items()),
                  "Settings: what an older Orvix kept", said)


def in_store(name):
    """What the App Store would fetch."""
    place = os.path.join(ROOT, "apps", "built")
    f = [f for f in os.listdir(place) if f.startswith(name + "-")]
    with open(os.path.join(place, max(f)), "rb") as h:
        return h.read()


def main():
    want = sys.argv[1:]
    jobs = [j for j in (welcome, first_half, second_half, handy, counting, writing, filing,
                        drawing, looking, new_look, glass, start, beside, older, doom, locked,
                        desktops, noticing, powered)
            if not want or j.__name__ in want]

    def run(job, work):
        o = Orvix(work, job.__name__, showable() if job is looking else
                  {"settings.conf": b"look.theme Slate\nlook.wallpaper Folds\n"
                   b"beta.look off\nbeta.glass on\n"} if job is older else
                  {".apps/doom.opk": in_store("doom")} if job is doom else None,
                  greeted=job not in (welcome, older),
                  extra=laptop(work, job.__name__) if job is powered else ())
        try:
            # Most of these find things by the rail and by the line along
            # the top of the window in front, which the old look has.
            if job not in (welcome, older):
                o.cmd("set look.new off", "look.new")
            ok = job(o)
        except Exception as e:			# noqa: BLE001
            ok = report(False, job.__name__, f"{type(e).__name__}: {e}")
            if os.environ.get("KEEP"):
                o.shot().save(os.path.join(os.environ["KEEP"],
                                           job.__name__ + ".png"))
        return report(o.close(), f"no faults ({job.__name__})",
                      o.log()[-1500:]) and ok

    with tempfile.TemporaryDirectory() as work, \
            ThreadPoolExecutor(4) as pool:
        ok = all(list(pool.map(lambda j: run(j, work), jobs)))
    print("DONE" if ok else f"{RED}FAILURES{OFF}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
