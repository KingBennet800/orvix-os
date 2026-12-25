#!/usr/bin/env python3
"""Every application in the App Store, in Orvix.

Each is opened, clicked and typed at, closed, and opened again to find what
it kept. It has to draw something, still be there after all of that, never do
what it is not allowed to, never stop answering, and leave a whole volume
behind. Four computers share them out.

  tools/store-test.py [name...]
"""
import importlib.util
import os
import random
import re
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("at", HERE + "/app-test.py")
at = importlib.util.module_from_spec(spec)
spec.loader.exec_module(at)
report, ROOT = at.report, at.ROOT

COMPUTERS = 4
KEYS = ("ret", "spc", "a", "right", "1", "down", "ctrl-a", "left", "up", "5",
        "tab", "backspace", "n", "z", "delete", "pgdn", "home", "minus",
        "0", "comma", "shift-end", "ctrl-z", "r", "m", "ret", "spc", "x")


def names():
    """Each one's name, and the title that it is found by."""
    with open(os.path.join(ROOT, "kernel", "storelist.c")) as f:
        return dict(re.findall(r'^\s*\{ "([\w-]+)", "[^"]*", "([^"]*)"',
                               f.read(), re.M))


TITLES = names()


def computer(work, tag, mine):
    """With those installed, and nothing at all on the desktop."""
    o = at.Orvix(work, tag, {f".apps/{n}.opk": at.in_store(n) for n in mine} |
                 {"settings.conf": b"look.new on\nupdate.auto off\n"
                  b"layout.openwhere centred\n"},
                 extra=("-audiodev", "none,id=a", "-device",
                        "AC97,audiodev=a"))
    o.cmd("set look.shadows off", "look.shadows")
    o.key("alt-w")
    o.to(o.w - 3, 300)
    time.sleep(.5)
    return o, o.shot()


def start(o, name, bare):
    """Opens it from the Start menu; where it is on the screen, or None."""
    o.key("alt-spc")
    time.sleep(.35)
    o.type(TITLES[name].lower())
    time.sleep(.25)
    o.key("ret")
    end, was = time.time() + 8, None
    while time.time() < end:
        time.sleep(.3)
        # Not the dock, where there is one more now, nor the clock.
        im = at.ImageChops.difference(o.shot(), bare).crop(
            (0, 0, o.w, o.h - 100))
        box = im.getbbox() or (0, 0, 0, 0)
        if box == was and box[2] - box[0] > 200 and box[3] - box[1] > 120 \
                and len(im.getcolors(1 << 21)) > 8:
            return box
        was = box
    return None


def tidy(o):
    """What is on the disk, by way of a terminal that is closed again."""
    files = o.files()
    o.key("alt-w")
    time.sleep(.3)
    return files


def tried(o, name, bare):
    rnd = random.Random(name)           # the same each time
    was = len(o.log())
    box = start(o, name, bare)
    if not box:
        return "no window came up"
    x, y, X, Y = box
    y += 46                             # not the buttons that close it
    for i in range(9):
        a, b = rnd.randrange(x + 8, X - 8), rnd.randrange(y, Y - 14)
        o.to(a, b)
        o.button(True)
        if i % 3 == 2:
            o.to(rnd.randrange(x + 8, X - 8), rnd.randrange(y, Y - 14))
        o.button(False)
        o.key(KEYS[i % len(KEYS)], KEYS[(i * 5 + 3) % len(KEYS)])
    o.key("esc")
    o.key("alt-w")
    time.sleep(.5)
    again = start(o, name, bare)
    o.key("alt-w")
    time.sleep(.4)
    said = [s for s in o.log()[was:].split("\n") if s.startswith("[orvix]")
            and ("stopped" in s or "not answering" in s)]
    if said:
        return "\n".join(said)
    return "" if again else "it does not open a second time"


def some(k, mine, work):
    o, bare = computer(work, f"store{k}", mine)
    bad = []
    try:
        for name in mine:
            o.to(o.w - 3, 300)
            why = tried(o, name, bare)
            if why:
                bad.append(name)
                report(False, f"{name}", why)
                if os.environ.get("KEEP"):
                    o.shot().save(f"{os.environ['KEEP']}/{name}.png")
                o.key("ret", "alt-w", "alt-w")
        kept = [f for f in tidy(o) if f.startswith("Apps/")]
        report(kept != [] or len(mine) < 9, f"what they kept, on computer "
               f"{k + 1}", f"{len(kept)} files") or bad.append("files")
    except Exception as e:              # noqa: BLE001
        bad.append(report(False, f"computer {k + 1}",
                          f"{type(e).__name__}: {e}"))
    return report(o.close() and not bad,
                  f"computer {k + 1}: {len(mine) - len(bad)} of {len(mine)} "
                  "applications open, survive being poked at, and open again",
                  o.log()[-1500:])


def diary(work):
    """Its lock: nothing of what was written can be read on the disk, a
    wrong word opens nothing, and the right one everything."""
    o, bare = computer(work, "diary", ["diary"])
    ok = True

    def pages():
        return b"".join(v for k, v in tidy(o).items()
                        if k.startswith("Apps/Diary/"))

    try:
        x, y, X, Y = start(o, "diary", bare)
        o.type("a quiet day")
        time.sleep(.3)
        ok &= report(b"a quiet day" in pages(), "Diary: a page is kept")
        o.key("alt-w")
        x, y, X, Y = start(o, "diary", bare)
        open_ = o.shot().crop((x, y + 46, X, Y))
        o.click(x + 120, Y - 34)
        o.to(o.w - 3, 300)
        o.type("sesame")
        o.key("ret")
        time.sleep(.4)
        got = pages()
        ok &= report(got and b"quiet" not in got and b"sesame" not in got,
                     "Diary: with a lock on, the disk does not say", got[:200])
        o.key("alt-w")
        start(o, "diary", bare)
        shut = o.shot().crop((x, y + 46, X, Y))
        o.type("simsim")
        o.key("ret")
        time.sleep(.5)
        still = o.shot().crop((x, y + 46, X, Y))
        o.type("sesame")
        o.key("ret")
        time.sleep(.5)
        now = o.shot().crop((x + 260, y + 46, X, Y))
        same = at.ImageChops.difference(
            now, open_.crop((260, 0) + open_.size)).getbbox()
        ok &= report(at.ImageChops.difference(shut, open_).getbbox() and
                     at.ImageChops.difference(still, open_).getbbox() and
                     not at.ImageChops.difference(still, shut).getbbox(), "Diary: a wrong word opens nothing")
        ok &= report(not same, "Diary: the right one does", same)
        if os.environ.get("KEEP"):
            for n, im in (("open", open_), ("shut", shut), ("still", still),
                          ("now", now)):
                im.save(f"{os.environ['KEEP']}/diary-{n}.png")
    except Exception as e:              # noqa: BLE001
        ok = report(False, "Diary", f"{type(e).__name__}: {e}")
    return report(o.close(), "Diary: no faults", o.log()[-800:]) and ok


def main():
    want = sys.argv[1:] or list(TITLES)
    n = min(COMPUTERS, len(want))
    with tempfile.TemporaryDirectory() as work, \
            ThreadPoolExecutor(n) as pool:
        ok = all(list(pool.map(lambda k: some(k, want[k::n], work),
                               range(n)))) and \
            ("diary" not in want or diary(work))
    print("DONE" if ok else f"{at.RED}FAILURES{at.OFF}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
