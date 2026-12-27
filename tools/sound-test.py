#!/usr/bin/env python3
"""Sound: what the card was given, recorded by QEMU and listened to.

Boots Orvix with each kind of card it has a driver for. The chime at the
start, a tone from the terminal and a WAV file opened in Player each have to
come out at the pitch they went in at, with nothing in between.

Needs qemu-system-x86 and Pillow. Takes about a minute.
"""
import array
import importlib.util
import io
import math
import os
import struct
import subprocess
import sys
import tempfile
import time
import wave
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location(
    "apptest", os.path.join(HERE, "app-test.py"))
app = importlib.util.module_from_spec(spec)
spec.loader.exec_module(app)

CARDS = {
    "Intel HD Audio": ["-device", "intel-hda",
                       "-device", "hda-output,audiodev=a"],
    "Intel HD Audio, with an input": [
        "-device", "ich9-intel-hda", "-device", "hda-duplex,audiodev=a"],
    "Intel HD Audio, a laptop's": [
        "-device", "ich9-intel-hda", "-device", "hda-micro,audiodev=a"],
    "AC'97": ["-device", "AC97,audiodev=a"],
    "Sound Blaster 16": ["-device", "sb16,audiodev=a"],
}


def tune(hz, rate, secs):
    f = io.BytesIO()
    with wave.open(f, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(array.array("h", [
            int(12000 * math.sin(2 * math.pi * hz * i / rate))
            for i in range(int(rate * secs))]).tobytes())
    return f.getvalue()


def as_mp3(wav):
    with tempfile.TemporaryDirectory() as d:
        subprocess.run(["ffmpeg", "-loglevel", "error", "-i", "-", "-b:a",
                        "64k", "-metadata", "title=Tuning fork", "-metadata",
                        "artist=Nobody", d + "/a.mp3"], input=wav, check=True)
        with open(d + "/a.mp3", "rb") as f:
            return f.read()


def strength(x, rate, hz):
    """How much of this pitch there is in it (Goertzel)."""
    k, a, b = 2 * math.cos(2 * math.pi * hz / rate), 0., 0.
    for v in x:
        a, b = v + k * a - b, a
    return math.sqrt(max(0, a * a + b * b - k * a * b)) * 2 / len(x)


def listen(work, n, name):
    out = os.path.join(work, f"{n}.wav")
    o = app.Orvix(work, f"card{n}", {
        "tune.wav": tune(700, 22050, 1.5),
        "song.mp3": as_mp3(tune(1300, 44100, 4))},
                  ["-audiodev", f"wav,id=a,path={out}"] + CARDS[name])
    time.sleep(1.5)
    o.cmd("beep 1000 700", timeout=1.5)
    o.cmd("open tune.wav", timeout=2.5)
    o.key("alt-w")
    time.sleep(.5)
    o.cmd("open song.mp3", timeout=5)
    said = f"sound: {name.split(',')[0]}" in o.log()
    ok = o.close()
    time.sleep(.3)
    with open(out, "rb") as f:
        data = f.read()
    rate = struct.unpack("<I", data[24:28])[0]
    x = array.array("h", data[44:len(data) & ~3])[::2]
    step, heard, broken = rate // 10, {}, {700: 0, 1000: 0, 1300: 0}
    for at in range(0, len(x) - step, step):
        part = x[at:at + step]
        loud = max(map(abs, part))
        if loud < 50:
            continue
        got = {hz: strength(part, rate, hz)
               for hz in (392, 784, 1175, 700, 1000, 1300)}
        hz = max(got, key=got.get)
        heard[hz] = heard.get(hz, 0) + .1
        # Steady ones are nearly all one pitch, or something is missing. It
        # is where they start and where they end, but nowhere between.
        if hz in broken:
            broken[hz] += got[hz] < loud * .8
    good = said and heard.get(784, 0) > .3 and max(broken.values()) < 3 and \
        .5 < heard.get(1000, 0) < .95 and 1.2 < heard.get(700, 0) < 1.8 and \
        3.5 < heard.get(1300, 0) < 4.4
    good = app.report(good, name, f"said {said}, broken {broken}, seconds "
                      f"heard at each pitch: {heard}")
    return app.report(ok, f"no faults ({name})", o.log()[-1500:]) and good


def main():
    with tempfile.TemporaryDirectory() as work, ThreadPoolExecutor(3) as pool:
        ok = all(list(pool.map(lambda a: listen(work, *a),
                               enumerate(CARDS))))
    print("DONE" if ok else "FAILURES")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
