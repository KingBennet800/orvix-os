#!/usr/bin/env python3
"""MP3, decoded outside the machine.

Compiles kernel/mp3.c for this computer with the address and undefined
behaviour sanitizers, and compares what it makes of files of every kind with
what ffmpeg makes of them. Then it feeds it damaged ones, which may sound
like anything but must not do any harm.

Needs gcc-multilib and ffmpeg.
"""
import array
import math
import os
import random
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GREEN, RED, OFF = "\033[32m", "\033[31m", "\033[0m"

HARNESS = r"""
#include "mp3.h"
int read(int, void *, unsigned);
int write(int, const void *, unsigned);
void *malloc(size_t);
void *calloc(size_t, size_t);
void free(void *);
void *kcalloc(size_t n, size_t m) { return calloc(n, m); }
void kfree(void *p) { free(p); }
void *big_alloc(u32 n) { return malloc(n); }
void big_free(void *p, u32 n) { free(p); }

static void all(const void *p, u32 n)
{
	int k;

	for (; n; p = (const u8 *)p + k, n -= (u32)k)
		if ((k = write(1, p, n)) <= 0)
			return;
}

/* In: how long, where to start, the file. Out: is_mp3, opened, rate, frames,
 * channels, title, artist, and the sound. Until there are no more. */
int main(void)
{
	static s16 out[MP3_MOST * 2];
	u32 ask[2], n, got, at;
	int k;

	while (read(0, ask, 8) == 8) {
		u8 *d = malloc(ask[0]);		/* to the byte */
		struct mp3 m;
		u32 say[5] = { 0, 0, 0, 0, 0 };

		for (got = 0; got < ask[0]; got += (u32)k)
			if ((k = read(0, d + got, ask[0] - got)) <= 0)
				return 1;
		say[0] = (u32)is_mp3(d, ask[0]);
		if ((say[1] = (u32)mp3_open(&m, d, ask[0]))) {
			say[2] = m.rate;
			say[3] = m.frames;
			say[4] = (u32)m.channels;
		}
		all(say, 20);
		if (say[1]) {
			all(m.title, 64);
			all(m.artist, 64);
			for (at = 0; at < m.frames; at += m.frames / 50 + 1)
				mp3_loud(&m, at);
			if (ask[1])
				mp3_seek(&m, ask[1]);
			while ((n = mp3_read(&m, out)))
				all(out, n * 4);
			mp3_close(&m);
		}
		n = ~0u;
		all(&n, 4);
		free(d);
	}
	return 0;
}
"""


def build(work):
    exe = os.path.join(work, "mp3")
    src = os.path.join(work, "harness.c")
    with open(src, "w") as f:
        f.write(HARNESS)
    subprocess.run(
        ["gcc", "-m32", "-O2", "-g", "-std=gnu11", "-fno-builtin",
         "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
         "-Wall", "-Wextra", "-Wno-unused-parameter", "-Ikernel",
         "-Wno-builtin-declaration-mismatch", src, "kernel/mp3.c",
         "kernel/mp3tab.c", "-o", exe], cwd=ROOT, check=True)
    return exe


def decode(exe, data, at=0, wait=60):
    r = subprocess.run([exe], input=struct.pack("<2I", len(data), at) + data,
                       capture_output=True, timeout=wait)
    if r.returncode:
        raise AssertionError(r.stderr.decode(errors="replace")[-1500:])
    o = r.stdout
    kind, opened, rate, frames, channels = struct.unpack_from("<5I", o)
    if not opened:
        return dict(kind=kind, opened=0)
    title, artist = (o[a:a + 64].split(b"\0")[0].decode() for a in (20, 84))
    pcm = array.array("h", o[148:-4])
    return dict(kind=kind, opened=1, rate=rate, frames=frames,
                channels=channels, title=title, artist=artist, pcm=pcm)


def ffmpeg(*args, data=None):
    r = subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error",
                        *args], input=data, capture_output=True)
    if r.returncode:
        raise AssertionError(r.stderr.decode(errors="replace")[-800:])
    return r.stdout


def music(rate, seconds, channels, seed):
    """Notes with a beginning, drums, and a voice from the side: enough to
    get an encoder to use everything it has."""
    R = random.Random(seed)
    n = int(rate * seconds)
    left, right = [0.0] * n, [0.0] * n
    for _ in range(int(seconds * 9)):
        at, f = R.randrange(n), 55 * 2 ** R.uniform(0, 6)
        pan, loud = R.random(), R.uniform(.05, .3)
        k = 2 * math.pi * f / rate
        for i in range(min(n - at, rate // 3)):
            v = loud * math.exp(-i / rate * 9) * (
                math.sin(k * i) + .4 * math.sin(2.01 * k * i))
            left[at + i] += v * pan
            right[at + i] += v * (1 - pan)
    for b in range(int(seconds * 4)):
        at = int(b * rate / 4)
        for i in range(min(n - at, rate // 30)):
            v = R.uniform(-.7, .7) * math.exp(-i / rate * 120)
            left[at + i] += v
            right[at + i] += v * .8
    out = array.array("h")
    for a, b in zip(left, right):
        for v in ((a, b) if channels == 2 else ((a + b) / 2,)):
            out.append(max(-32768, min(32767, int(v * 32767))))
    return out.tobytes()


def encode(pcm, rate, channels, *how):
    # Into a file, since what is at its start is written last.
    with tempfile.TemporaryDirectory(prefix="orvix-mp3-") as d:
        ffmpeg("-f", "s16le", "-ar", str(rate), "-ac", str(channels),
               "-i", "-", *how, d + "/a.mp3", data=pcm)
        with open(d + "/a.mp3", "rb") as f:
            return f.read()


def reference(data):
    """Left and right, between -1 and 1. One channel is both."""
    out = array.array("f", ffmpeg("-c:a", "mp3float", "-f", "mp3", "-i", "-",
                                  "-af", "pan=stereo|c0=c0|c1=c0" if
                                  mono(data) else "anull",
                                  "-f", "f32le", "-", data=data))
    return out


def mono(data):
    at = first(data)
    return data[at + 3] >> 6 == 3


def first(data):
    at = 0
    if data[:3] == b"ID3":
        at = 10 + sum((data[6 + i] & 127) << 7 * (3 - i) for i in range(4))
    return at


def far(pcm, ref):
    """How far below full scale what is different is, in dB."""
    n = min(len(pcm), len(ref))
    e = sum((a / 32768 - max(-1, min(32767 / 32768, b))) ** 2
            for a, b in zip(pcm[:n], ref[:n]))
    return -10 * math.log10(e / n + 1e-20)


def frames_of(data):
    """Where each part is, by its header."""
    kb = ([0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320],
          [0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160])
    at, out = first(data), []
    while at + 4 <= len(data) and data[at] == 255:
        ver, sr = data[at + 1] >> 3 & 3, data[at + 2] >> 2 & 3
        hz = [44100, 48000, 32000][sr] >> {3: 0, 2: 1, 0: 2}[ver]
        n = (144000 if ver == 3 else 72000) * \
            kb[ver != 3][data[at + 2] >> 4] // hz + (data[at + 2] >> 1 & 1)
        out.append(at)
        at += n
    return out


def with_places(data):
    """The same, saying that it uses intensity stereo, which this encoder
    never does. What there is of scale factors is places then."""
    d = bytearray(data)
    for at in frames_of(data)[1:]:
        if d[at + 3] >> 6 == 1:
            d[at + 3] |= 0x10
    return bytes(d)


KINDS = [
    ("128 kbit/s", 44100, 2, ["-b:a", "128k"]),
    ("320 kbit/s", 44100, 2, ["-b:a", "320k"]),
    ("64 kbit/s, 48 kHz", 48000, 2, ["-b:a", "64k"]),
    ("32 kHz", 32000, 2, ["-b:a", "96k"]),
    ("variable", 44100, 2, ["-q:a", "2"]),
    ("variable, small", 44100, 2, ["-q:a", "9"]),
    ("left and right apart", 44100, 2, ["-b:a", "160k", "-joint_stereo",
                                        "0"]),
    ("one channel", 44100, 1, ["-b:a", "64k"]),
    ("one channel, 48 kHz", 48000, 1, ["-b:a", "32k"]),
    ("no reservoir", 44100, 2, ["-b:a", "128k", "-reservoir", "0"]),
    ("no first part", 44100, 2, ["-b:a", "128k", "-write_xing", "0"]),
    ("22 kHz", 22050, 2, ["-b:a", "56k"]),
    ("24 kHz", 24000, 2, ["-b:a", "64k"]),
    ("16 kHz, one channel", 16000, 1, ["-b:a", "24k"]),
    ("11 kHz", 11025, 2, ["-b:a", "32k"]),
    ("12 kHz, one channel", 12000, 1, ["-b:a", "16k"]),
    ("8 kHz", 8000, 1, ["-b:a", "8k"]),
    ("another encoder", 44100, 2, ["-c:a", "libshine", "-b:a", "128k"]),
]


def test_kind(exe, i):
    name, rate, ch, how = KINDS[i]
    d = encode(music(rate, 4, ch, i), rate, ch, *how)
    ref = reference(d)
    got = decode(exe, d)
    assert got["opened"] and got["kind"], "not taken for one"
    assert (got["rate"], got["channels"]) == (rate, ch), str(got)[:200]
    assert got["frames"] * 2 == len(got["pcm"]), "not as long as it says"
    assert abs(len(ref) - len(got["pcm"])) <= 2 * 1152 * 2, \
        f"{len(got['pcm']) // 2} frames, not {len(ref) // 2}"
    db = far(got["pcm"], ref)
    assert db > 95, f"{db:.1f} dB"
    # From the middle, it has to be the same from the first sample on.
    at = got["frames"] * 3 // 7
    part = decode(exe, d, at)["pcm"]
    assert part == got["pcm"][at * 2:], "not the same from the middle"
    return f"{db:.0f} dB"


def test_places(exe):
    out = []
    for i, (rate, kb) in enumerate(((44100, "128k"), (44100, "64k"),
                                    (48000, "112k"), (32000, "80k"))):
        d = with_places(encode(music(rate, 3, 2, 50 + i), rate, 2, "-b:a",
                               kb))
        db = far(decode(exe, d)["pcm"], reference(d))
        assert db > 90, f"{rate} Hz: {db:.1f} dB"
        out.append(db)
    # In MPEG-2 there are places that are none, and ffmpeg takes them for
    # some. So here it is enough if nearly all of it is the same.
    for i, (rate, kb) in enumerate(((22050, "40k"), (16000, "32k"))):
        d = with_places(encode(music(rate, 3, 2, 5 + i), rate, 2, "-b:a", kb))
        pcm, ref = decode(exe, d)["pcm"], reference(d)
        same = [far(pcm[a:a + 1152], ref[a:a + 1152]) > 90
                for a in range(0, len(ref) - 1152, 1152)]
        assert sum(same) > .6 * len(same), \
            f"{rate} Hz: {sum(same)} of {len(same)}"
    return f"{min(out):.0f} dB"


def test_names(exe):
    pcm = music(44100, 1, 2, 9)
    for ver in "3", "4":
        for title in "Plain", "Über die Brücke", "Мост", "橋":
            d = encode(pcm, 44100, 2, "-b:a", "64k", "-id3v2_version", ver,
                       "-metadata", f"title={title}", "-metadata",
                       "artist=Å and friends")
            got = decode(exe, d)
            assert (got["title"], got["artist"]) == (
                title, "Å and friends"), f"{got['title']} {got['artist']}"
            assert got["kind"], "not taken for one"
    d = encode(pcm, 44100, 2, "-b:a", "64k", "-id3v2_version", "0")
    d += b"TAG" + b"Old".ljust(30) + b"Older".ljust(30, b"\0") + bytes(65)
    got = decode(exe, d)
    assert (got["title"], got["artist"]) == ("Old", "Older"), got["title"]
    long = encode(pcm, 44100, 2, "-metadata", "title=" + "ü" * 200)
    assert decode(exe, long)["title"] == "ü" * 31
    return "in every way of writing them"


def test_silence(exe):
    """What an encoder adds is taken off again."""
    n = 44100
    pcm = array.array("h", [0] * (2 * n))
    pcm[0] = pcm[1] = 20000
    for i in range(400):
        pcm[2 * n - 2 * i - 2] = pcm[2 * n - 2 * i - 1] = 9000 * (-1) ** (
            i // 20)
    got = decode(exe, encode(pcm.tobytes(), n, 2, "-b:a", "320k"))
    p = got["pcm"]
    assert got["frames"] == n, got["frames"]
    assert max(range(0, 4000, 2), key=lambda i: abs(p[i])) <= 4
    assert max(map(abs, p[-200:])) > 6000
    return "as long as it was"


def test_others(exe):
    R = random.Random(4)
    for d in (b"", b"\xff", b"\xff\xfb\x90\x00", b"ID3", b"ID3\3\0\0" + b"\x7f" * 9,
              b"RIFF" + bytes(100), bytes(5000), b"\xff" * 5000,
              R.randbytes(200000), b"\xff\xfb\x90\x64" + R.randbytes(3000)):
        got = decode(exe, d)
        assert not got["kind"], d[:20]
    return "left alone"


def test_damaged(exe, seed):
    """All in one go, since most of the time is spent starting it."""
    R = random.Random(seed)
    base = [encode(music(r, 1.2, c, 70 + i), r, c, *how) for i, (r, c, how) in
            enumerate(((44100, 2, ["-b:a", "128k"]), (22050, 2, ["-q:a", "4"]),
                       (44100, 1, ["-q:a", "1"]), (8000, 1, ["-b:a", "16k"]),
                       (48000, 2, ["-b:a", "320k"])))]
    base += [with_places(base[0]), with_places(base[1])]
    todo, count = [], 60
    for _ in range(count):
        d = bytearray(R.choice(base))
        how = R.randrange(4)
        if how == 0:
            for _ in range(R.choice((1, 5, 40, 400))):
                d[R.randrange(len(d))] = R.randrange(256)
        elif how == 1:                  # what a part says of itself
            for at in frames_of(bytes(d)):
                for _ in range(R.randrange(5)):
                    k = at + 4 + R.randrange(32)
                    if k < len(d):
                        d[k] = R.choice((0, 255, R.randrange(256)))
        elif how == 2:
            a = R.randrange(len(d))
            del d[a:a + R.randrange(1, 3000)]
        else:
            d = d[:R.randrange(len(d))]
        todo.append(struct.pack("<2I", len(d), R.choice(
            (0, 0, R.randrange(60000)))) + d)
    r = subprocess.run([exe], input=b"".join(todo), capture_output=True,
                       timeout=300)
    assert not r.returncode, r.stderr.decode(errors="replace")[-1800:]
    return f"{count} of them, seed {seed}"


def main():
    want = " ".join(sys.argv[1:]).lower()
    seed = int(os.environ.get("ORVIX_SEED") or random.randrange(1 << 30))
    with tempfile.TemporaryDirectory(prefix="orvix-mp3-") as work:
        exe = build(work)
        jobs = [(k[0], lambda i=i: test_kind(exe, i))
                for i, k in enumerate(KINDS)]
        jobs += [("places", lambda: test_places(exe)),
                 ("names", lambda: test_names(exe)),
                 ("silence", lambda: test_silence(exe)),
                 ("other files", lambda: test_others(exe))]
        jobs += [(f"damaged {i + 1}", lambda i=i: test_damaged(exe, seed + i))
                 for i in range(6)]

        def one(job):
            try:
                return True, job[1]()
            except (AssertionError, subprocess.TimeoutExpired) as e:
                return False, str(e)
        jobs = [j for j in jobs if want in j[0]]
        bad = 0
        with ThreadPoolExecutor(os.cpu_count() or 2) as pool:
            for (name, _), (ok, what) in zip(jobs, pool.map(one, jobs)):
                bad += not ok
                print(f"  {GREEN if ok else RED}{'pass' if ok else 'FAIL'}"
                      f"{OFF} {name:22} {what}", flush=True)
    sys.exit(bad > 0)


if __name__ == "__main__":
    main()
