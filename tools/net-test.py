#!/usr/bin/env python3
"""Networking, from the wire to HTTPS, against servers that behave badly.

Orvix runs in QEMU with its network cable plugged into this script. The
script passes frames on to QEMU's own little network, answers name
lookups, and on some runs loses, repeats and reorders what goes past. At
the other end are web servers, good ones and bad ones, and every address
is fetched from the Orvix shell.

The kernel is a build of its own, in build/net, that also trusts a
certificate authority made up here.

  tools/net-test.py            everything
  tools/net-test.py secure     only the groups whose name matches

Needs what crypto-test.py needs, python3-pil, and QEMU 7.2 or later.
"""
import http.server
import importlib.util
import io
import os
import random
import re
import shutil
import socket
import ssl
import struct
import subprocess
import tempfile
import sys
import threading
import time
import zlib
from concurrent.futures import ThreadPoolExecutor

from PIL import Image

import mkkernel
import mkupdate
import orvixvol

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WORK = os.path.join(ROOT, "build", "net")
GREEN, RED, OFF = "\033[32m", "\033[31m", "\033[0m"
LOCK = threading.Lock()
PORTS = iter(random.sample(range(20000, 32000), 12000))

spec = importlib.util.spec_from_file_location(
    "crypto_test", os.path.join(ROOT, "tools", "crypto-test.py"))
ct = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ct)
ec, rsa, hashes = ct.ec, ct.rsa, ct.hashes

BIG = random.Random(1).randbytes(300000)
TEXT = b"<h1>It works</h1>\n"
SEEN = []                               # what the servers were asked for
FILES = {}                              # and files they have
CALLS = []                              # one for every connection
WORDS = b"".join(b"<p>line %d of many\n" % i for i in range(20000))


def solid(kind, colour, size=(120, 90)):
    b = io.BytesIO()
    Image.new("RGB", size, colour).save(b, kind, quality=95)
    return b.getvalue()


# Each one a colour that is nowhere else on the screen.
RED_PNG, GREEN_JPG, BLUE_GIF, FAR_PNG = \
    (250, 10, 90), (20, 200, 60), (0, 85, 255), (200, 0, 250)
PICS = {"/red.png": solid("PNG", RED_PNG), "/green.jpg":
        solid("JPEG", GREEN_JPG, (2400, 1800)), "/blue.gif":
        solid("GIF", BLUE_GIF), "/far.png": solid("PNG", FAR_PNG)}
GALLERY = b"""<title>Pictures</title><p>Above<p><img src=red.png>
<img src=/green.jpg width=200><a href=/ok?blue><img src=blue.gif alt=x></a>
<img src=/nothing.png alt="not here"><img src=/ok alt="not a picture">""" + \
    b"<p>down" * 300 + b"<p><img src=far.png>"
PAGE = b"""<title>Links</title><h1>Links</h1><p><a href="deep/../ok?one">1</a>
<form action="/find?old=1"><input name=q value="a&amp;b"><button>Go</button></form>
<form action="/post" method=post><input name=p><select name=s><option>x
<option selected>y</select><input type=submit name=go value=Send></form>
<a href="orvix:save">no</a> <a href="file:motd.txt">no</a>
<p><a href="/life.opk">a package</a>"""


def free_port(kind=socket.SOCK_STREAM):
    """One for a program that is about to be started. It is only free until
    then, so it comes from below where the system picks its own (32768 up),
    and is never given out twice."""
    with LOCK:
        for p in PORTS:
            with socket.socket(socket.AF_INET, kind) as s:
                try:
                    s.bind(("127.0.0.1", p))
                    return p
                except OSError:
                    pass
    raise OSError("no free port")


# ---- the servers ------------------------------------------------------
class Web(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def setup(self):
        CALLS.append(self.server.server_address[1])
        self.trap = False
        super().setup()

    def raw(self, b):
        self.wfile.write(b)
        self.close_connection = True

    def reply(self, body, code=200, **headers):
        self.send_response(code)
        self.send_header("Content-Length", str(len(body)))
        for k, v in headers.items():
            self.send_header(k.replace("_", "-"), v)
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        n = int(self.headers["Content-Length"])
        SEEN.append(f"POST {self.path} {self.rfile.read(n).decode()}")
        self.reply(TEXT, Content_Type="text/html")

    def do_GET(self):
        p = self.path
        SEEN.append("GET " + p)
        if self.trap:                   # hang up just as it is used again
            self.close_connection = True
            return
        if p == "/trap":
            self.trap = True
            p = "/ok"
        if p == "/ok":
            self.reply(TEXT, Content_Type="text/html; charset=utf-8")
        elif p == "/big":
            self.reply(BIG, Content_Type="application/octet-stream")
        elif p == "/chunks":
            r, i = random.Random(2), 0
            self.raw(b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n")
            while i < len(BIG):
                n = r.choice((1, 2, 15, 16, 17, 1000, 4096, 30000))
                c = BIG[i:i + n]
                i += n
                self.wfile.write(b"%x;x=y\r\n%s\r\n" % (len(c), c))
            self.wfile.write(b"0\r\nTrailer: yes\r\n\r\n")
        elif p == "/nolength":
            self.raw(b"HTTP/1.0 200 OK\r\n\r\n" + BIG)
        elif p == "/bare":
            self.raw(b"HTTP/1.1 200 OK\nContent-Length: 5\n\nhello")
        elif p == "/short":
            self.raw(b"HTTP/1.1 200 OK\r\nContent-Length: 9999\r\n\r\nhello")
        elif p == "/shortchunk":
            self.raw(b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
                     b"ff\r\nhello")
        elif p == "/badchunk":
            self.raw(b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
                     b"zz\r\nhello")
        elif p == "/hop":
            self.reply(b"", 302, Location="/a/b/../../ok")
        elif p == "/loop":
            self.reply(b"", 302, Location="/loop")
        elif p == "/down":
            self.reply(b"", 302, Location=f"http://a.test:{PORT['http']}/ok")
        elif p == "/up":
            self.reply(b"", 301, Location=f"https://a.test:{PORT['ec']}/ok")
        elif p == "/odd":
            self.reply(b"", 301, Location="ftp://a.test/")
        elif p == "/zip":
            self.reply(b"xxxx", Content_Encoding="gzip")
        elif p == "/gz":
            z = zlib.compressobj(9, zlib.DEFLATED, 31)
            self.reply(z.compress(WORDS) + z.flush(), Content_Encoding="gzip",
                       Content_Type="text/html")
        elif p == "/gzhuge":
            z = zlib.compressobj(9, zlib.DEFLATED, 31)
            self.reply(z.compress(WORDS * 60) + z.flush(),
                       Content_Encoding="gzip")
        elif p == "/gzchunks":
            z = zlib.compress(BIG)
            self.raw(b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n"
                     b"Content-Encoding: deflate\r\n\r\n%x\r\n%s\r\n0\r\n\r\n"
                     % (len(z), z))
        elif p in PICS:
            time.sleep(.2)              # so that they overlap
            self.reply(PICS[p], Content_Type="image/x")
        elif p == "/menu":              # a long one, and a way past it
            self.reply(b"<a href='#main'>Jump to content</a>"
                       b"<img src=/red.png>" + b"<p>A menu" * 90 +
                       b"<h1 id=main>About</h1><img src=/far.png>" +
                       b"<p>Text" * 90, Content_Type="text/html")
        elif p == "/pics":
            self.reply(GALLERY, Content_Type="text/html")
        elif p == "/silent":
            self.close_connection = True
        elif p == "/garbage":
            self.raw(bytes(range(256)) * 200)
        elif p == "/headers":
            self.raw(b"HTTP/1.1 200 OK\r\n" + b"X: " + b"y" * 400000)
        elif p == "/wordy":             # as Wikipedia is, and more so
            self.raw(b"HTTP/1.1 200 OK\r\nContent-Security-Policy: "
                     + b"default-src 'self'; " * 1500 + b"\r\n"
                     + b"".join(b"X-%d: %s\r\n" % (i, b"z" * i)
                                for i in range(200))
                     + b"Content-Type: text/html\r\nContent-Length: 5"
                     b"\r\n\r\nhello")
        elif p == "/104":
            self.raw(b"HTTP/1.1 103 Early Hints\r\nLink: x\r\n\r\n"
                     b"HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello")
        elif p == "/slow":
            self.raw(b"HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n")
            for c in b"0123456789":
                time.sleep(.2)
                self.wfile.write(bytes([c]))
        elif p == "/far":               # what a bad page would try
            home = f"http://home.test:{PORT['http']}"
            bare = f"http://10.0.2.2:{PORT['http']}"
            self.reply(f"""<title>Far</title><p><a href="{home}/router?link">a</a>
<a href="{bare}/router?bare">b</a> <a href="/hop-home">c</a>
<form action="{home}/router"><input name=set value=dns><button>Go</button></form>
<form action="{home}/router" method=post><input name=p><button>Go</button></form>
<img src="{home}/router?pic1" alt=1><img src="{bare}/router?pic2" alt=2>
<img src="/hop-home?pic" alt=3>""".encode(), Content_Type="text/html")
        elif p.startswith("/hop-home"):
            self.reply(b"", 302, Location=f"http://10.0.2.2:{PORT['http']}"
                                          "/router?hop" + p[9:])
        elif p == "/page":
            self.reply(PAGE, Content_Type="text/html")
        elif p.startswith(("/ok?", "/router", "/find")):
            self.reply(TEXT, Content_Type="text/html")
        elif p[1:] in FILES:
            self.reply(FILES[p[1:]], Content_Type="application/octet-stream")
        else:
            self.reply(b"no such page\n", 404, Content_Type="text/plain")


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def handle_error(self, request, client_address):
        pass                    # being hung up on is part of the job


PORT = {}


def serve(name, ctx=None):
    s = Server(("127.0.0.1", 0), Web)
    if ctx:
        s.socket = ctx.wrap_socket(s.socket, server_side=True,
                                   do_handshake_on_connect=False,
                                   suppress_ragged_eofs=True)
    PORT[name] = s.server_address[1]
    threading.Thread(target=s.serve_forever, daemon=True).start()


def write_pair(name, key, *chain):
    s = ct.serialization
    path = os.path.join(WORK, name + ".pem")
    with open(path, "wb") as f:
        f.write(key.private_bytes(s.Encoding.PEM,
                                  s.PrivateFormat.TraditionalOpenSSL,
                                  s.NoEncryption()))
        for c in chain:
            f.write(ct.x509.load_der_x509_certificate(c)
                    .public_bytes(s.Encoding.PEM))
    return path


def secure_servers(A, procs):
    P256 = lambda: ec.generate_private_key(ec.SECP256R1())
    ik, k, k4 = P256(), P256(), ec.generate_private_key(ec.SECP384R1())
    kr = rsa.generate_private_key(65537, 2048)
    H = ["a.test", "*.b.test"]
    inter = ct.make("Inter", ik, "Test RSA Root", A.rsa, ca=True, pathlen=0,
                    usage=["key_cert_sign"])
    leaf = lambda key=k, **kw: ct.make("leaf", key, "Inter", ik,
                                       **{"sans": H, **kw})

    def ctx(name, key, *chain):
        c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        c.load_cert_chain(write_pair(name, key, *chain))
        return c

    serve("ec", ctx("ec", k, leaf(), inter))
    serve("kept", ctx("kept", k, leaf(), inter))
    serve("rsa", ctx("rsa", kr, leaf(kr), inter))
    serve("ec384", ctx("ec384", k4, leaf(k4), inter))
    serve("expired", ctx("expired", k, leaf(frm=-60, to=-1), inter))
    serve("selfsigned", ctx("self", k, ct.make("x", k, "x", k, sans=H)))
    c = ctx("p256", k, leaf(), inter)
    c.set_ecdh_curve("prime256v1")
    serve("p256", c)
    c = ctx("old", k, leaf(), inter)
    c.maximum_version = ssl.TLSVersion.TLSv1_2
    serve("old", c)
    c = ctx("asks", k, leaf(), inter)
    c.verify_mode = ssl.CERT_OPTIONAL
    c.load_verify_locations(os.path.join(WORK, "r0.crt"))
    serve("asks", c)

    # Python cannot choose the cipher, so OpenSSL's own server does that.
    PORT["aes"] = free_port()
    os.makedirs(WORK + "/www", exist_ok=True)
    with open(WORK + "/www/ok", "wb") as f:
        f.write(TEXT)
    with open(WORK + "/www/big", "wb") as f:
        f.write(BIG)
    procs.append(subprocess.Popen(
        ["openssl", "s_server", "-quiet", "-accept", str(PORT["aes"]),
         "-cert", WORK + "/ec.pem", "-key", WORK + "/ec.pem",
         "-cert_chain", WORK + "/ec.pem", "-tls1_3",
         "-ciphersuites", "TLS_AES_128_GCM_SHA256", "-WWW"],
        cwd=WORK + "/www", stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))


# ---- the cable --------------------------------------------------------
def csum(b):
    if len(b) & 1:
        b += b"\0"
    s = sum(struct.unpack(f">{len(b) // 2}H", b))
    while s >> 16:
        s = (s & 0xFFFF) + (s >> 16)
    return ~s & 0xFFFF


class Cable:
    """Between the VM and a second QEMU that is nothing but a network."""

    def __init__(self, faults, seed):
        self.faults, self.rnd = faults, random.Random(seed)
        self.vm, self.net = (socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                             for _ in range(2))
        for s in (self.vm, self.net):
            s.bind(("127.0.0.1", 0))
        self.p = [self.vm.getsockname()[1], self.net.getsockname()[1],
                  free_port(socket.SOCK_DGRAM), free_port(socket.SOCK_DGRAM)]
        for s in (self.vm, self.net):
            s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 20)
        self.lost, self.mac, self.said, self.away = 0, b"", [], set()
        self.gw = subprocess.Popen(
            ["qemu-system-i386", "-M", "none", "-display", "none",
             "-monitor", "none", "-serial", "none",
             "-netdev", "user,id=u",
             "-netdev", "hubport,hubid=1,id=a,netdev=u",
             "-netdev", self.dgram("s", self.p[3], self.p[1]),
             "-netdev", "hubport,hubid=1,id=b,netdev=s"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        threading.Thread(target=self.pump, daemon=True,
                         args=(self.vm, self.net, self.p[3], True)).start()
        threading.Thread(target=self.pump, daemon=True,
                         args=(self.net, self.vm, self.p[2], False)).start()

    @staticmethod
    def dgram(name, local, remote):
        return (f"dgram,id={name},local.type=inet,local.host=127.0.0.1,"
                f"local.port={local},remote.type=inet,"
                f"remote.host=127.0.0.1,remote.port={remote}")

    def args(self, model):
        return ["-netdev", self.dgram("n", self.p[2], self.p[0]),
                "-device", model + ",netdev=n"]

    # A second address for this machine, one that is out on the internet as
    # far as Orvix can tell: outside.test.
    FAR, HERE = bytes([203, 0, 113, 7]), bytes([10, 0, 2, 2])

    def far(self, f, from_vm):
        at = 30 if from_vm else 26
        if len(f) < 54 or f[12:14] != b"\x08\0" or f[23] != 6:
            return f
        mine = f[34:36] if from_vm else f[36:38]
        if from_vm:
            self.away.discard(mine)
            if f[30:34] != self.FAR:
                return f
            self.away.add(mine)
        elif mine not in self.away or f[26:30] != self.HERE:
            return f
        f = f[:at] + (self.HERE if from_vm else self.FAR) + f[at + 4:]
        end = 14 + struct.unpack(">H", f[16:18])[0]
        f = f[:24] + b"\0\0" + f[26:50] + b"\0\0" + f[52:end]
        sums = csum(f[14:34]), csum(f[26:34] + struct.pack(
            ">HH", 6, end - 34) + f[34:])
        return f[:24] + struct.pack(">H", sums[0]) + f[26:50] + \
            struct.pack(">H", sums[1]) + f[52:]

    def knock(self, proto, body):
        """Something nobody asked for, from another machine near by."""
        ip = struct.pack(">BBHHHBBH", 0x45, 0, 20 + len(body), 7, 0, 64,
                         proto, 0) + self.HERE + bytes([10, 0, 2, 15])
        ip = ip[:10] + struct.pack(">H", csum(ip)) + ip[12:]
        self.vm.sendto(self.mac + bytes([82, 85, 10, 0, 2, 2]) + b"\x08\0" +
                       (ip + body).ljust(46, b"\0"),
                       ("127.0.0.1", self.p[2]))

    def pump(self, src, dst, port, from_vm):
        held = None
        while True:
            try:
                f = src.recv(2048)
            except OSError:
                return
            if from_vm:
                self.mac = f[6:12]
                self.said.append(f)
                a = self.name(f)
                if a:
                    self.vm.sendto(a, ("127.0.0.1", self.p[2]))
                    continue
            f = self.far(f, from_vm)
            out = [f]
            r = self.rnd.random() if self.faults else 1
            if r < .05:                         # lost
                out = []
                self.lost += 1
            elif r < .08:                       # twice
                out = [f, f]
            elif r < .10 and len(f) > 60:       # damaged
                b = bytearray(f)
                b[self.rnd.randrange(34, len(b))] ^= 0x40
                out = [bytes(b)]
            elif r < .15 and held is None:      # late
                held = f
                continue
            if held is not None:
                out.append(held)
                held = None
            for f in out:
                try:
                    dst.sendto(f, ("127.0.0.1", port))
                except OSError:
                    return

    def name(self, f):
        """Answer a DNS question: *.test is this machine."""
        if len(f) < 54 or f[12:14] != b"\x08\0" or f[23] != 17 or \
                f[36:38] != b"\0\x35":
            return None
        if self.faults and self.rnd.random() < .3:
            return b"\0" * 60                   # which is no answer
        q = f[42:]
        end = q.index(b"\0", 12) + 5
        labels = q[12:end - 5].lower()
        known = labels.endswith(b"\x04test")
        body = (q[:2] + (b"\x81\x80" if known else b"\x81\x83") +
                struct.pack(">HHHH", 1, 2 if known else 0, 0, 0) + q[12:end])
        if known:       # an alias first, as big sites have
            body += (b"\xc0\x0c\0\x05\0\x01\0\0\0\x3c\0\x04\x01c\xc0\x0c"
                     b"\xc0\x0c\0\x01\0\x01\0\0\0\x3c\0\x04" +
                     (self.FAR if b"outside" in labels else self.HERE))
        udp = struct.pack(">HHHH", 53, struct.unpack(">H", f[34:36])[0],
                          8 + len(body), 0) + body
        ip = struct.pack(">BBHHHBBH", 0x45, 0, 20 + len(udp), 1, 0, 64, 17,
                         0) + f[30:34] + f[26:30]
        ip = ip[:10] + struct.pack(">H", csum(ip)) + ip[12:]
        return f[6:12] + f[0:6] + b"\x08\0" + ip + udp

    def close(self):
        self.gw.kill()
        self.vm.close()
        self.net.close()


OVMF = next((c for c in ("/usr/share/OVMF/OVMF_CODE_4M.fd",
                         "/usr/share/OVMF/OVMF_CODE.fd")
             if os.path.exists(c)), None)


# ---- the machine ------------------------------------------------------
KEYS = {" ": "spc", ".": "dot", "-": "minus", "/": "slash", "\n": "ret",
        ":": "shift-semicolon", "=": "equal", "?": "shift-slash",
        "&": "shift-7", "_": "shift-minus", "+": "shift-equal"}


class Machine:
    def __init__(self, tag, model="e1000", faults=False, seed=1, extra=(),
                 stick=None, uefi=False):
        """`stick`: orvix.iso or orvix.img on a USB stick, on that kind of
        controller."""
        self.path = lambda e: os.path.join(WORK, tag + e)
        shutil.copy(os.path.join(WORK, stick[0] if stick else "orvix.img"),
                    self.path(".img"))
        self.start = ["qemu-system-i386", "-m", "64M", "-drive",
                      f"file={self.path('.img')},format=raw,if=ide"]
        if stick:
            os.truncate(self.path(".img"), 100 << 20)
            self.start = [
                "qemu-system-x86_64" if uefi else "qemu-system-i386",
                "-m", "256M", "-device", f"{stick[1]},id=u",
                "-drive", f"file={self.path('.img')},format=raw,if=none,id=s",
                "-device", "usb-storage,bus=u.0,drive=s,bootindex=0"]
        if uefi:
            shutil.copy(OVMF.replace("CODE", "VARS"), self.path(".vars"))
            self.start += [
                "-drive", f"if=pflash,format=raw,readonly=on,file={OVMF}",
                "-drive", f"if=pflash,format=raw,file={self.path('.vars')}"]
        self.cable = Cable(faults, seed)
        self.extra = [*self.cable.args(model), *extra]
        self.m = None
        self.boot()

    def boot(self):
        """Switch it on, with whatever is on its disk."""
        for e in (".log", ".sock"):
            if os.path.exists(self.path(e)):
                os.remove(self.path(e))
        self.p = subprocess.Popen(
            [*self.start, "-rtc", "base=2026-06-15T12:00:00", "-display", "none",
             "-serial", f"file:{self.path('.log')}",
             "-monitor", f"unix:{self.path('.sock')},server=on,wait=off",
             *self.extra],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        end = time.time() + 90
        while "starting desktop" not in self.log() and time.time() < end:
            time.sleep(.3)
        time.sleep(2.5)
        self.m = socket.socket(socket.AF_UNIX)
        self.m.connect(self.path(".sock"))
        self.key("esc")                 # Welcome, on a blank disk
        time.sleep(.5)

    def log(self):
        try:
            with open(self.path(".log"), errors="replace") as f:
                return f.read()
        except OSError:
            return ""

    def key(self, *keys):
        for k in keys:
            self.m.sendall(f"sendkey {k} 15\n".encode())
            time.sleep(.045)

    def type(self, text):
        self.key(*(KEYS.get(c, "shift-" + c.lower() if c.isupper() else c)
                   for c in text))

    def restart(self):
        at = len(self.log())
        self.m.sendall(b"system_reset\n")
        end = time.time() + 90
        while "starting desktop" not in self.log()[at:] and \
                time.time() < end:
            time.sleep(.3)
        time.sleep(2.5)

    def cmd(self, line, timeout=60):
        """Type a command; return what it printed."""
        at = len(self.log())
        self.type(line + "\n")
        end = time.time() + timeout
        prev = None
        while time.time() < end:
            # Finished when the text has come and then stopped. A pause
            # is not the end, though: a fetch can wait on the network and
            # a sync on the disk, so those are done when they say so, and
            # anything about packages when it has said something.
            t = self.log()[at:]
            busy = "http" in line and not re.search(
                r"^fetch: |^  \d+, .* bytes in |^pkg: |^installed |yes$", t,
                re.M)
            if line.startswith("update"):
                busy = False
            if line == "sync":
                busy = not re.search(r"^wrote \d+ file|^sync: ", t, re.M)
            elif line.startswith("pkg ") and not busy:
                busy = t.count("\n") < 2
            if "\n" in t and not busy and t == prev:
                return t
            prev = t
            time.sleep(.35)
        return self.log()[at:] + "\n*** gave up waiting ***"

    def file(self, name):
        self.cmd("sync")
        return orvixvol.read(self.path(".img")).get(name)

    def close(self):
        t = self.log()
        self.p.terminate()
        self.p.wait(10)
        self.cable.close()
        return not ("PANIC" in t or "FAULT" in t)


def report(ok, group, name, note=""):
    with LOCK:
        print("  %s%s%s %-9s %s" % (GREEN if ok else RED,
                                    "pass" if ok else "FAIL", OFF, group,
                                    name), flush=True)
        if not ok:
            for line in note.strip().splitlines():
                print("       | " + line)
    return ok


def fetches(m, group, rows, seconds=60):
    """(what, server, path, what the shell must say, the bytes or None)"""
    ok = True
    for what, srv, path, want, data in rows:
        url = path if "://" in path else (
            f"http{'s' if srv != 'http' else ''}://a.test:{PORT[srv]}{path}")
        t = m.cmd(f"fetch {url}" + (" f" if data is not None else ""),
                  seconds)
        good = want in t
        if good and data is not None:
            got = m.file("f")
            good = got == data
            if not good:
                t += f"\nwrong bytes: {len(got or b'')} of {len(data)}"
        ok &= report(good, group, what, t)
    return ok


def group_cards():
    ok = True
    for model in ("e1000", "e1000e", "ne2k_pci"):
        m = Machine("card-" + model, model)
        t = m.cmd("net")
        ok &= report("10.0.2.15" in t, "cards", f"{model}: an address", t)
        t = m.cmd("ping a.test", 10)
        time.sleep(4)
        t = m.log()
        ok &= report("4 of 4 came back" in t, "cards", f"{model}: ping", t)
        ok &= fetches(m, "cards", [
            (f"{model}: 300 KB", "http", "/big", "200, ", BIG)])
        ok &= report(m.close(), "cards", f"{model}: still running")
    return ok


def group_web():
    m = Machine("web")
    ok = fetches(m, "web", [
        ("a page", "http", "/ok", "200, text/html, 18 bytes", TEXT),
        ("in chunks", "http", "/chunks", "200, ", BIG),
        ("no length given", "http", "/nolength", "encrypted\n", BIG),
        ("bare line ends", "http", "/bare", "5 bytes", b"hello"),
        ("not there", "http", "/nothing", "404, text/plain", None),
        ("sent on", "http", "/hop", "200, text/html", TEXT),
        ("sent on for ever", "http", "/loop", "somewhere else", None),
        ("sent to something else", "http", "/odd", "cannot open", None),
        ("early hints first", "http", "/104", "200, ", b"hello"),
        ("slowly", "http", "/slow", "10 bytes", b"0123456789"),
        ("cut short", "http", "/short", "CUT SHORT", None),
        ("cut short in a chunk", "http", "/shortchunk", "CUT SHORT", None),
        ("nonsense for a chunk", "http", "/badchunk", "no sense", None),
        ("compressed", "http", "/gz", f"{len(WORDS)} bytes", WORDS),
        ("compressed, in chunks", "http", "/gzchunks", "300000 bytes", BIG),
        ("compressed, and too big", "http", "/gzhuge", "CUT SHORT", None),
        ("compressed badly", "http", "/zip", "damaged on the way", None),
        ("hangs up", "http", "/silent", "hung up without", None),
        ("not HTTP at all", "http", "/garbage", "no sense", None),
        ("endless headers", "http", "/headers", "more than Orvix", None),
        ("50 KB of headers", "http", "/wordy", "200, text/html, 5 bytes",
         b"hello"),
        ("nobody there", None, "http://a.test:1/", "refused", None),
        ("no such name", None, "http://nowhere.example/", "no site with",
         None),
        ("not an address", None, "http://a.test:99999/", "not an address",
         None),
    ])
    # One after another they share a connection, and it does no harm when
    # the server has hung up in between.
    def calls():
        return CALLS.count(PORT["kept"])

    m.cmd(f"fetch https://a.test:{PORT['kept']}/ok f")
    m.cmd(f"fetch https://a.test:{PORT['kept']}/hop f")
    ok &= report(calls() == 1, "web", "three requests, one connection",
                 str(calls()))
    m.cmd(f"fetch https://a.test:{PORT['kept']}/trap f")
    ok &= report(calls() == 1, "web", "four", str(calls()))
    t = m.cmd(f"fetch https://a.test:{PORT['kept']}/ok f")
    ok &= report("18 bytes" in t and calls() == 2, "web",
                 "asks again when that one has died", f"{calls()}: {t}")
    return ok & report(m.close(), "web", "still running")


def group_secure():
    m = Machine("secure")
    ok = fetches(m, "secure", [
        ("P-256 certificate", "ec", "/ok", "18 bytes", TEXT),
        ("RSA certificate", "rsa", "/ok", "secure", TEXT),
        ("P-384 certificate", "ec384", "/ok", "secure", TEXT),
        ("AES-128-GCM", "aes", "/big", "secure", BIG),
        ("ChaCha20, or the server's choice", "ec", "/chunks", "secure", BIG),
        ("P-256 key exchange", "p256", "/ok", "secure", TEXT),
        ("asks for our certificate", "asks", "/ok", "secure", TEXT),
        ("sent on from http", "http", "/up", "secure", TEXT),
        ("sent back to http", "ec", "/down", "without encryption", None),
        ("wildcard", None, f"https://x.b.test:{PORT['ec']}/ok", "secure",
         None),
        ("wrong name", None, f"https://c.test:{PORT['ec']}/ok",
         "for a different site", None),
        ("expired", "expired", "/ok", "expired", None),
        ("self-signed", "selfsigned", "/ok", "authority Orvix knows", None),
        ("TLS 1.2 only", "old", "/ok", "older encryption", None),
        ("not TLS", None, f"https://a.test:{PORT['http']}/ok",
         "not a secure site", None),
    ])
    return ok & report(m.close(), "secure", "still running")


def seen(what, since, seconds=8):
    end = time.time() + seconds
    while time.time() < end:
        if any(what in s for s in SEEN[since:]):
            return True
        time.sleep(.2)
    return False


def group_pictures():
    m = Machine("pictures")
    ok = True

    def on_screen(name, *colours, there=True, least=9000):
        nonlocal ok
        path, end = m.path(".ppm"), time.time() + 12
        while True:
            m.m.sendall(f"screendump {path}\n".encode())
            time.sleep(.7)
            with Image.open(path) as im:
                have = {c: 0 for c in colours}
                for n, c in im.convert("RGB").getcolors(1 << 24):
                    for w in colours:   # JPEG is a shade out
                        if max(abs(a - b) for a, b in zip(c, w)) < 4:
                            have[w] += n
            good = all((n > least) == there for n in have.values())
            if good or time.time() > end:
                break
        ok &= report(good, "pictures", name, str(have))

    # The first request is on its own, so that it is the only one with
    # nothing to share.
    m.key("alt-3")
    time.sleep(1)
    at, calls = len(SEEN), len(CALLS)
    m.type(f"http://a.test:{PORT['pics']}/pics\n")
    on_screen("PNG, JPEG and GIF", RED_PNG, GREEN_JPG, BLUE_GIF)
    got = [s for s in SEEN[at:] if s.startswith("GET /")]
    ok &= report("GET /nothing.png" in got, "pictures", "all asked for",
                 str(got))
    ok &= report(got.count("GET /red.png") == 1, "pictures", "and only once",
                 str(got))
    ok &= report("GET /far.png" not in got, "pictures", "but not one that is "
                 "far away", str(got))
    n = CALLS[calls:].count(PORT["pics"])
    ok &= report(n <= 4, "pictures", "over a few shared connections", str(n))
    m.key("end")
    ok &= report(seen("GET /far.png", at), "pictures", "until it is wanted")
    on_screen("which then appears", FAR_PNG)
    m.key("home")
    on_screen("and the first are still there", RED_PNG, GREEN_JPG, BLUE_GIF)
    at = len(SEEN)
    m.key("tab", "ret")
    ok &= report(seen("GET /ok?blue", at), "pictures", "one that is a link")
    time.sleep(1)
    on_screen("gone with the page", RED_PNG, BLUE_GIF, there=False)
    m.key("ctrl-l")
    m.type(f"http://a.test:{PORT['pics']}/menu\n")
    on_screen("opens at what it is about", FAR_PNG)
    m.key("home")
    on_screen("with the menu above", RED_PNG)
    m.key("ctrl-l")
    m.type(f"http://a.test:{PORT['pics']}/red.png\n")
    on_screen("one on its own", RED_PNG)
    m.key("tab", "tab", "ret")          # past Open in Preview, to Save
    end = time.time() + 30
    while time.time() < end and "Downloads/red.png" not in \
            orvixvol.read(m.path(".img")):
        time.sleep(.5)
    ok &= report(orvixvol.read(m.path(".img")).get("Downloads/red.png") ==
                 PICS["/red.png"], "pictures", "saved")
    m.key("ctrl-l")
    m.type("about:start\n")
    on_screen("put away", RED_PNG, there=False)
    m.key("ctrl-l")
    m.type("file:Downloads/red.png\n")
    on_screen("and opened from the volume", RED_PNG)
    m.key("ctrl-l")
    m.type(f"http://a.test:{PORT['pics']}/red.png\n")
    time.sleep(2)
    m.key("tab", "ret")
    time.sleep(1.5)
    m.key("shift-equal", "shift-equal", "shift-equal", "shift-equal")
    on_screen("handed to Preview, and made bigger", RED_PNG, least=60000)
    return ok & report(m.close(), "pictures", "still running")


def group_browser():
    """With the keyboard, watched from the server's side."""
    m = Machine("browser")
    ok = True

    def expect(name, what, *keys):
        nonlocal ok
        at = len(SEEN)
        m.key(*keys)
        ok &= report(seen(what, at), "browser", name, f"wanted {what}\n" +
                     "\n".join(SEEN[-8:]))
        time.sleep(1)

    m.key("alt-3")                      # the third thing on the rail
    time.sleep(1)
    page = f"http://a.test:{PORT['http']}/page"
    m.type(page)
    expect("an address", "GET /page", "ret")
    expect("a link", "GET /ok?one", "tab", "ret")
    expect("back", "GET /page", "backspace")
    expect("a form, and Enter in it", "GET /find?q=a%26bcd%3D", "tab", "tab",
           "c", "d", "equal", "ret")
    expect("back again", "GET /page", "backspace")
    expect("a form that posts", "POST /post p=z+1&s=x&go=Send",
           "tab", "tab", "tab", "tab", "z", "spc", "1", "tab", "ret", "tab",
           "ret")
    m.key("ctrl-l")
    m.type(page)
    expect("the address again", "GET /page", "ret")
    # Past the two links that a page may not have, straight to the last.
    expect("a download", "GET /life.opk",
           *["tab"] * 7, "ret", "tab", "ret", "tab", "ret")
    m.key("tab", "ret")                 # Save
    end = time.time() + 30              # the volume is written after a lull
    while True:
        have = orvixvol.read(m.path(".img"))
        if "Downloads/life.opk" in have or time.time() > end:
            break
        time.sleep(.5)
    ok &= report(have.get("Downloads/life.opk") == FILES["life.opk"], "browser",
                 "which is saved", str(sorted(have)))
    ok &= report(not [f for f in have if "/download" in f],
                 "browser", "a page cannot use the browser's own links")
    return ok & report(m.close(), "browser", "still running")


SELF_TEST = r"""
#include "orvix.h"
static const struct ox_api *ox;
static int data = 41, bss[1000], good;
static int *where = &data;                      /* needs a fix-up */
static const char *const words[] = { "one", "two" };
static void ok(int n, int yes) { char b[40]; if (yes) good++; else {
    ox->format(b, sizeof(b), "check %d failed", n); ox->log(b); } }
static void draw(void) { static int once; int w, h; ox->size(&w, &h);
    if (!once++) ok(1, w >= 240);   /* it can be asked to draw again */
    ox->fill(0, 0, 9999, 9999, ox->color(OX_ACCENT)); ox->text(5, 5, words[1],
    OX_FONT, 0); ox->image(0, 0, 20, 20, (ox_u32 *)bss, 10, 10); }
static void tick(void) { char b[40]; ox->tick_every(0);
    ox->format(b, sizeof(b), "good %d", good); ox->log(b); ox->close(); }
static void closed(void) { ox->log("closed"); }
void ox_main(const struct ox_api *a) {
    static struct ox_app app; char b[16]; int i, z = 0; char *p;
    ox = a; app.title = "Self"; app.w = 300; app.h = 200; app.draw = draw;
    app.tick = tick; app.tick_ms = 900; app.closed = closed;
    ++*where; ok(2, data == 42);
    for (i = 0; i < 1000; i++) { z |= bss[i]; }
    ok(3, !z);
    ok(4, !strcmp(words[0], "one") && ox->version >= 1);
    p = ox->alloc(5000); ok(5, p && !p[4999]); ox->alloc(9); ox->free(p);
    ok(6, ox->write("self.txt", "hello", 5) == 5);
    ok(7, ox->read("self.txt", b, 16) == 5 && !memcmp(b, "hello", 5));
    ok(8, ox->write("../pkg.state", "x", 1) < 0);
    ok(9, ox->read("nothing", b, 16) < 0 && !ox->remove("self.txt"));
    ok(10, ox->random() != ox->random());
    ok(11, ox->open(&app) && !ox->open(&app)); }
"""

# An application that does its worst: one thing for each key.
ROGUE = r"""
#include "orvix.h"
#include "call.h"
static const struct ox_api *ox;
static unsigned char spare[8192];
static int ask(int n, const void *args) { int v;
    __asm__ volatile("int $0x80" : "=a"(v) : "a"(n), "d"(args) : "memory");
    return v; }
#define ASK(n, ...) ask(n, (const ox_u32[]){ __VA_ARGS__, 0, 0, 0, 0 })
#pragma GCC diagnostic ignored "-Winfinite-recursion"
static void __attribute__((noinline)) deep(int n) { volatile char b[4000];
    b[0] = (char)n; deep(n + 1); b[1] = b[0]; }
static void say(const char *what, int v) { char b[64];
    ox->format(b, sizeof(b), "%s %d", what, v); ox->log(b); }
static void quiet(void) {
    /* Things that are simply not done. */
    static const ox_u32 kernel = 0x100000; int i, bad = 0; char b[8];
    static char big[600 * 1024];
    bad |= ox->read("../../settings", b, 8) >= 0;
    bad |= ox->read("/pkg.state", b, 8) >= 0;
    bad |= ox->read("..", b, 8) >= 0;
    bad |= ox->write("a/b", b, 8) >= 0;
    bad |= ox->write("", b, 8) >= 0;
    say("names", bad);
    ox->write("x", "12345678", 8);
    bad = ASK(SYS_READ, (ox_u32)"x", kernel, 8) >= 0;
    bad |= ASK(SYS_READ, (ox_u32)"x", (ox_u32)quiet, 8) >= 0;
    bad |= ASK(SYS_READ, (ox_u32)"x", 0xfffffffc, 8) >= 0;
    bad |= ASK(SYS_READ, (ox_u32)"x", (ox_u32)b, 0x7fffffff) > 8;
    bad |= ASK(SYS_WRITE, (ox_u32)"y", kernel, 8) >= 0;
    bad |= ASK(SYS_WRITE, (ox_u32)"y", (ox_u32)b, 0xffffffff) >= 0;
    bad |= ASK(SYS_WRITE, kernel, (ox_u32)b, 8) >= 0;
    ASK(SYS_CLOCK, kernel); ASK(SYS_CLOCK, 0xfffffffe);
    ASK(SYS_LOG, kernel); ASK(SYS_LOG, 0); ASK(SYS_NOTICE, 0xffffffff);
    bad |= ASK(SYS_TEXT_W, kernel, 0) > 0;
    ASK(SYS_TEXT_W, (ox_u32)"x", 0x7fffffff); ASK(SYS_COLOR, 0x80000000);
    bad |= ASK(SYS_SHOW, kernel, 64) > 0;
    ASK(SYS_SHOW, (ox_u32)spare, 0xfffffffc);
    bad |= ASK(SYS_SOUND, kernel, 100, 22050) >= 0;
    bad |= ASK(SYS_SOUND, (ox_u32)quiet, 100, 22050) >= 0;
    bad |= ASK(SYS_SOUND, (ox_u32)spare, 0x40000001, 22050) >= 0;
    bad |= ASK(SYS_SOUND, (ox_u32)spare, 0xffffffff, 22050) >= 0;
    bad |= ASK(SYS_SOUND, (ox_u32)spare, 100, 0) >= 0;
    bad |= ASK(SYS_SOUND, (ox_u32)spare, 100, 0xffffffff) >= 0;
    say("pointers", bad);
    for (i = 0; i < 6 && ox->write((char[]){ 'f', (char)('0' + i), 0 }, big,
                                   sizeof(big)) > 0; i++) ;
    say("room for", i);
    for (i = 0; i < 100; i++) { char n[8]; ox->format(n, 8, "n%d", i);
        if (ox->write(n, "x", 1) < 0) break; }
    say("fewer than 65", i < 65);
}
static void junk(void) {
    /* Drawings made of nonsense, some of it nearly right. */
    static ox_u32 l[600]; int i, k, n;
    for (k = 0; k < 600; k++) {
        n = 0;
        while (n < 500) { int len = (int)(ox->random() % 9) + 4;
            l[n] = ox->random() % (OP_COUNT + (ox->random() % 40 == 0)) |
                   (ox_u32)len << 8;
            for (i = 1; i <= len; i++) { ox_u32 r = ox->random();
                l[n + i] = r & 1 ? r >> 23 : r & 2 ? r : r & 4 ? 0x7fffffff :
                           0x80000000; }
            n += len + 1; }
        ASK(SYS_SHOW, (ox_u32)l, (ox_u32)n * 4);
    }
    for (k = 0; k < 400; k++) {
        /* Pictures: as many pixels as they say, or not quite, anywhere. */
        static ox_u32 pic[8192]; int small = k & 1, w, h, words;
        w = (int)(ox->random() % 90) + 1; h = (int)(ox->random() % 80) + 1;
        words = 6 + (small ? 256 + (w * h + 3) / 4 : w * h);
        if (ox->random() % 4 == 0) words += (int)(ox->random() % 3) - 1;
        pic[0] = (ox_u32)(small ? OP_SCREEN : OP_IMAGE) | (ox_u32)words << 8;
        for (i = 1; i < 5; i++) { ox_u32 r = ox->random();
            pic[i] = r & 1 ? r >> 22 : r & 2 ? 0u - (r >> 22) :
                     r & 4 ? r : 0x7fffffff; }
        pic[5] = (ox_u32)w; pic[6] = (ox_u32)h;
        if (ox->random() % 16 == 0) pic[5 + (k >> 1 & 1)] = ox->random();
        ASK(SYS_SHOW, (ox_u32)pic, (ox_u32)(words + 1) * 4);
    }
    say("drew nonsense", 0);
}
static void key(int k) {
    ox_u32 *kernel = (ox_u32 *)0x100000; ox_u32 v = 0;
    switch (k) {
    case 'a': v = *kernel; break;
    case 'b': *kernel = 0; break;
    case 'c': *(volatile char *)key = 0; break;
    case 'd': spare[0] = 0xc3; ((void (*)(void))spare)(); break;
    case 'e': __asm__ volatile("cli"); break;
    case 'f': __asm__ volatile("outb %%al, $0x64" : : "a"(0xfe)); break;
    case 'g': __asm__ volatile("mov %%cr0, %0" : "=r"(v)); break;
    case 'h': __asm__ volatile("hlt"); break;
    case 'i': ask(77, spare); break;
    case 'j': ask(SYS_READ, (void *)0x100000); break;
    case 'k': deep(0); break;
    case 'l': __asm__ volatile("int $0x20"); break;
    case 'm': ((void (*)(void))0x100000)(); break;
    case 'n': v = *(volatile ox_u32 *)0; break;
    case 'o': __asm__ volatile("mov %0, %%ds; movl %%ds:0x100000, %0" :
                               "+r"((ox_u32){ 0x10 })); break;
    case 'p': __asm__ volatile("ljmp $0x08, $0x100000"); break;
    case 'q': __asm__ volatile("sysenter"); break;
    case 'r': __asm__ volatile("xor %esp, %esp; push %eax"); break;
    case 's': __asm__ volatile("pushf; orl $0x3000, (%esp); popf; cli");
              break;
    case 'u': __asm__ volatile("lgdt spare_gdt; .local spare_gdt;"
                               ".comm spare_gdt, 8"); break;
    case 'v': quiet(); return;
    case 'w': junk(); return;
    case 'x': for (;;) ;
    }
    say("GOT AWAY WITH IT", (int)v);
}
void ox_main(const struct ox_api *a) {
    static struct ox_app app; ox = a; app.title = "Rogue"; app.w = 300;
    app.h = 200; app.key = key; ox->open(&app); ox->log("ready"); }
"""
HARM = "abcdefghijklmnopqrsu"


def make_store():
    """A store with applications for the tests in it, and then some that
    are not what the list says."""
    apps = os.path.join(WORK, "apps")
    shutil.rmtree(apps, ignore_errors=True)

    def app(name, prog, version="1.0"):
        d = os.path.join(apps, name)
        os.makedirs(d, exist_ok=True)
        for f, text in (("main.c", prog), ("package.txt", f"""
name = {name}
version = {version}
title = {name.title()}
category = games
shelf = Arcade
summary = A test
about = A test of the App Store
program = main.c""")):
            with open(os.path.join(d, f), "w") as out:
                out.write(text)
        shutil.copy(ROOT + "/apps/life/icon.svg", d)

    app("self", SELF_TEST)
    app("rogue", ROGUE)
    app("other", ROGUE.replace("Rogue", "Other"))
    for n in ("bent", "short", "gone", "swapped", "slow"):
        app(n, SELF_TEST.replace("good %d", n + " %d"))
    for n in TORN:
        app(n, SELF_TEST)

    def build():
        subprocess.run([sys.executable, ROOT + "/tools/mkpkg.py", "--apps",
                        apps, "--list", WORK + "/storelist.c", "--place",
                        f"https://a.test:{PORT['ec']}/apps/"], check=True,
                       stdout=subprocess.DEVNULL)
    build()
    # These are on the list as they are, so it is the loader that has to
    # see what is wrong with them.
    for n, spoil in TORN.items():
        f = f"{apps}/built/{n}-1.0.opk"
        with open(f, "rb") as h:
            d = bytearray(h.read())
        with open(f, "wb") as h:
            h.write(spoil(d))
    build()
    for f in os.listdir(apps + "/built"):
        with open(os.path.join(apps, "built", f), "rb") as h:
            FILES["apps/" + f] = h.read()
    bad = bytearray(FILES["apps/bent-1.0.opk"])
    bad[len(bad) // 2] ^= 1
    FILES["apps/bent-1.0.opk"] = bytes(bad)
    FILES["apps/short-1.0.opk"] = FILES["apps/short-1.0.opk"][:-1]
    FILES["apps/swapped-1.0.opk"] = FILES["apps/self-1.0.opk"]
    del FILES["apps/gone-1.0.opk"]


# On the list as they are, and broken all the same. Many more of them, and
# without the machine, are in opk-test.py.
TORN = {
    "cut": lambda d: d[:len(d) * 2 // 3],
    "huge": lambda d: d[:8] + b"\x00\xf0\xff\xff" + d[12:],
    # Every place to correct is outside the image.
    "astray": lambda d: d[:36] + zlib.compress(
        b"\xf0\xff\xff\xff" + zlib.decompress(d[36:])[4:]),
}


def launch(m, name, seconds=4, want=""):
    """By its name: where it is on the dock depends on the others."""
    n = len(m.log())
    m.key("alt-f")
    time.sleep(.3)
    m.type(name + "\n")
    end = time.time() + seconds
    while time.time() < end and (not want or want not in m.log()[n:]):
        time.sleep(.1)
    return m.log()[n:]


def group_store():
    m = Machine("store")
    ok = True

    def cmd(name, line, *want):
        nonlocal ok
        t = m.cmd(line)
        ok &= report(all(w in t for w in want), "store", name, t)

    thrown = "thrown away"
    cmd("one that is on the list", "pkg install self", "installed self")
    cmd("one bit different", "pkg install bent", thrown)
    cmd("cut short", "pkg install short", thrown)
    cmd("another one in its place", "pkg install swapped", thrown)
    cmd("one that is not there", "pkg install gone", "not in the store yet")
    cmd("one that nobody knows", "pkg install stranger", "stranger")
    at = f"http://a.test:{PORT['http']}/life.opk"
    cmd("not from an address", f"pkg install {at}", "only what is")
    m.cmd(f"fetch {at} life.opk")
    cmd("nor from a file", "pkg install life.opk", "only what is")
    have = m.cmd("pkg installed")
    ok &= report("self" in have and "bent" not in have and "short" not in
                 have, "store", "only the good one is installed", have)
    return ok & report(m.close(), "store", "still running")


def group_store_torn():
    """Files that are what the list says, and are broken all the same."""
    m = Machine("store-torn")
    ok = True
    for n in TORN:
        t = m.cmd("pkg install " + n)
        got = "installed" in t
        t = launch(m, n, 1.5, "good")
        m.key("ret")                    # what it says about it
        time.sleep(.3)
        ok &= report(got and "good" not in t and "PANIC" not in t.upper(),
                     "store", f"torn: {n} does not run", t)
    m.cmd("pkg install self")
    t = launch(m, "self", 6, "Self: closed")
    ok &= report("Self: good 11" in t, "store", "torn: a good one does", t)
    return ok & report(m.close(), "store", "still running")


def group_store_kept():
    m = Machine("store-kept")
    ok = True

    def cmd(name, line, *want):
        nonlocal ok
        t = m.cmd(line)
        ok &= report(all(w in t for w in want), "store", name, t)

    m.cmd("pkg install self")
    m.cmd("sync")
    m.restart()
    cmd("there after a restart", "pkg installed", "self")
    for what in ("runs, and closes itself", "and runs afresh again"):
        t = launch(m, "self", 6, "Self: closed")
        ok &= report("Self: good 11" in t and "Self: closed" in t, "store",
                     what, t)

    # Changed on the disk: by another system, or whatever it was.
    m.cmd("sync")
    m.p.kill()
    m.p.wait()
    good = orvixvol.read(m.path(".img"))[".apps/self.opk"]
    ok &= report(good == FILES["apps/self-1.0.opk"], "store",
                 "kept as it came")
    with open(m.path(".img"), "r+b") as f:
        d = f.read()
        at = d.find(good[:512])
        n = d.count(good[:512])
        spot = d.find(good[1024:1536], at)
        f.seek(spot + 7)
        f.write(bytes([d[spot + 7] ^ 1]))
    m.boot()
    before = SEEN.count("GET /apps/self-1.0.opk")
    t = launch(m, "self", 3)
    ok &= report(n >= 1 and "Self: " not in t, "store",
                 "changed on the disk, it does not run", t)
    time.sleep(2)
    ok &= report(SEEN.count("GET /apps/self-1.0.opk") > before, "store",
                 "and is fetched again", str(SEEN[-5:]))
    t = launch(m, "self", 6, "Self: closed")
    ok &= report("Self: good 11" in t, "store", "after which it does", t)
    m.key("alt-w")                      # the App Store, which had opened
    cmd("remove", "pkg remove self", "removed self")
    m.cmd("sync")
    have = orvixvol.read(m.path(".img"))
    ok &= report(not [f for f in have if f.startswith(".apps/") and
                      f != ".apps/"], "store",
                 "nothing of it is left", str(have.keys()))
    return ok & report(m.close(), "store", "still running")


def rogue(tag, keys, cpu="max"):
    m = Machine("rogue-" + tag, extra=["-cpu", cpu])
    t = m.cmd("pkg install rogue")
    ok = report("installed" in t, "rogue", "installed", t)
    for k in keys:
        launch(m, "rogue", 4, "Rogue: ready")
        n = len(m.log())
        m.key(k)
        end = time.time() + 4
        while time.time() < end and "stopped rogue" not in m.log()[n:] and \
                "GOT AWAY" not in m.log()[n:]:
            time.sleep(.05)
        t = m.log()[n:]
        good = "stopped rogue" in t and "GOT AWAY" not in t and \
            "PANIC" not in t.upper()
        why = re.search("stopped rogue: (.*) at", t)
        ok &= report(good, "rogue", f"'{k}': " + (why.group(1) if why else
                                                  "it got away"), t)
        time.sleep(.4)
        m.key("ret")                    # the alert
        time.sleep(.2)
    t = m.cmd("mem")
    ok &= report("KiB" in t or "free" in t, "rogue", "Orvix goes on", t)
    return m, ok


def group_rogue_first():
    m, ok = rogue("first", HARM[:7])
    return ok & report(m.close(), "rogue", "still running")


def group_rogue_second():
    m, ok = rogue("second", HARM[7:14])
    return ok & report(m.close(), "rogue", "still running")


def group_rogue_third():
    m, ok = rogue("third", HARM[14:])
    return ok & report(m.close(), "rogue", "still running")


def group_rogue_old():
    """A processor that cannot tell data from code keeps the rest."""
    m, ok = rogue("old", "abcej", "pentium3")
    return ok & report(m.close(), "rogue", "still running")


def group_rogue_quiet():
    m = Machine("rogue-quiet")
    m.cmd("pkg install rogue")
    launch(m, "rogue", 4, "Rogue: ready")
    n = len(m.log())
    m.key("v")
    time.sleep(3)
    t = m.log()[n:]
    ok = True
    for what, want in (("names of other files", "names 0"),
                       ("pointers to other memory", "pointers 0"),
                       ("2 MB of files and no more", "room for 3"),
                       ("nor very many", "fewer than 65 1")):
        ok &= report("Rogue: " + want in t, "rogue", what, t)
    m.key("w")
    end = time.time() + 40
    while "drew nonsense" not in m.log() and time.time() < end:
        time.sleep(.2)
    ok &= report("drew nonsense" in m.log(), "rogue",
                 "600 drawings of nonsense", m.log()[n:])
    m.key("x")                          # and now it never comes back
    time.sleep(1)
    began = time.time()
    m.key("alt-1")
    t = m.cmd("echo the desktop is alive")
    ok &= report("desktop is alive" in t and time.time() - began < 6, "rogue",
                 "one that never stops does not stop the rest", t)
    time.sleep(4)
    launch(m, "rogue", 1)               # comes to the front
    m.key("alt-w")
    time.sleep(3)
    t = launch(m, "rogue", 5, "Rogue: ready")
    ok &= report("Rogue: ready" in t, "rogue", "closed, and opened again", t)
    return ok & report(m.close(), "rogue", "still running")


def group_home():
    """Pages from the internet, and what is at home."""
    m = Machine("home")
    ok = True
    m.key("alt-f")
    m.type("browser\n")
    time.sleep(1)
    far = f"http://outside.test:{PORT['http']}/far"

    def visit():
        m.key("ctrl-l")
        m.type(far + "\n")
        time.sleep(1.5)

    # With Tab, the links, fields and buttons of the page one by one.
    begin = len(SEEN)
    visit()
    got = SEEN[begin:]
    ok &= report("GET /far" in got, "home", "a page out there", str(got))
    ok &= report("GET /hop-home?pic" in got and not [
        s for s in got if "/router" in s], "home",
        "gets no pictures from in here", str(got))
    for name, n, keys in (("a link", 1, []), ("a link to a number", 2, []),
                          ("one that is sent on", 3, []),
                          ("a form", 5, []), ("a form that posts", 7, [])):
        visit()
        begin = len(SEEN)
        m.key(*["tab"] * n, "ret")
        time.sleep(1.2)
        got = [s for s in SEEN[begin:] if "/router" in s]
        ok &= report(not got, "home", name + " does not lead here", str(got))
        m.key("ctrl-r")
        time.sleep(1)
        got = [s for s in SEEN[begin:] if "/router" in s]
        ok &= report(not got, "home", "nor does trying again", str(got))
    # Unless whoever is looking at it says so.
    visit()
    begin = len(SEEN)
    m.key("tab", "ret")
    time.sleep(1.2)
    m.key("tab", "tab", "ret")
    time.sleep(1.2)
    ok &= report("GET /router?link" in SEEN[begin:], "home",
                 "open it anyway does", str(SEEN[begin:]))
    begin = len(SEEN)
    m.key("ctrl-l")
    m.type(f"http://home.test:{PORT['http']}/router?typed\n")
    time.sleep(1.2)
    ok &= report("GET /router?typed" in SEEN[begin:], "home",
                 "and so does typing it", str(SEEN[begin:]))
    return ok & report(m.close(), "home", "still running")


def group_quiet():
    """Orvix says nothing to anybody it was not talking to."""
    m = Machine("quiet")
    m.cmd(f"fetch http://a.test:{PORT['http']}/ok")
    c = m.cable
    ping = struct.pack(">BBHHH", 8, 0, 0, 1, 1) + b"x" * 32
    ping = ping[:2] + struct.pack(">H", csum(ping)) + ping[4:]
    me = c.HERE + bytes([10, 0, 2, 15])

    def tcp(flags, port):
        t = struct.pack(">HHIIBBHHH", 40000, port, 1, 1, 0x50, flags, 1000,
                        0, 0)
        return t[:16] + struct.pack(">H", csum(me + struct.pack(
            ">HH", 6, 20) + t)) + t[18:]
    ok = report(len(c.mac) == 6, "quiet", "it is on the network")
    del c.said[:]
    for i in range(3):
        c.knock(1, ping)
        for port in (22, 23, 80, 139, 443, 445, 3389, 8080, 50000):
            for flags in (2, 0x10, 1, 0, 0x29):
                c.knock(6, tcp(flags, port))
        for port in (53, 68, 137, 161, 1900, 5353):
            c.knock(17, struct.pack(">HHHH", 40000, port, 12, 0) + b"hey!")
        time.sleep(.3)
    # What it keeps up with the server from before does not count.
    said = [f for f in c.said if f[12:14] == b"\x08\0" and
            (f[23] != 6 or f[36:38] == struct.pack(">H", 40000))]
    ok &= report(not said, "quiet", "pings, ports, anything: no answer",
                 str(said[:3]))
    t = m.cmd("net")
    n = re.search(r"refused\s+(\d+)", t)
    ok &= report(n and int(n.group(1)) >= 40, "quiet", "and it counts them", t)
    t = m.cmd(f"fetch http://a.test:{PORT['http']}/ok")
    ok &= report("200, " in t, "quiet", "while its own still works", t)
    return ok & report(m.close(), "quiet", "still running")


def group_badcable():
    seed = int(os.environ.get("ORVIX_SEED") or random.randrange(1 << 30))
    m = Machine(f"badcable{seed}", faults=True, seed=seed)
    ok = fetches(m, "bad cable", [
        ("300 KB", "http", "/big", "200, ", BIG),
        ("300 KB, secure", "ec", "/big", "secure", BIG),
        ("again", "http", "/chunks", "200, ", BIG),
    ], 150)
    lost = m.cable.lost
    ok &= report(lost > 5, "bad cable", f"{lost} frames lost, seed {seed}")
    return ok & report(m.close(), "bad cable", "still running")


# ---- updating itself --------------------------------------------------
def edition(version, spoil=lambda k: k):
    """This build, going by another version."""
    mine = mkupdate.version()
    assert len(mine) == len(version)
    # The number is inside what is packed, and stage 2 knows how many sectors
    # that comes to.
    with tempfile.TemporaryDirectory(dir=WORK) as d:
        raw, out = os.path.join(d, "kernel.raw"), os.path.join(d, "kernel.bin")
        with open(os.path.join(WORK, "kernel.raw"), "rb") as f:
            was = f.read()
        with open(raw, "wb") as f:
            f.write(was.replace(mine.encode(), version.encode()))
        mkkernel.main(raw, os.path.join(WORK, "unzip.bin"), out)
        subprocess.run(["make", "-s", "-C", ROOT, f"BUILD={d}", "-o", out,
                        os.path.join(d, "stage1.bin")], check=True,
                       stdout=subprocess.DEVNULL)
        s1, s2, k = mkupdate.parts(d)
    return mkupdate.pack(s1, s2, spoil(k))


def publish(place, version, data, text=None):
    FILES[f"{place}/{version}.bin"] = data
    FILES[f"{place}/latest.txt"] = text if text is not None else \
        mkupdate.describe(version, version + ".bin", data, "A test").encode()
    return f"https://a.test:{PORT['ec']}/{place}/latest.txt"


SAID = re.compile(r"^\[orvix\] update: (.*)", re.M)


def updates(m, url=None, wait=60, line="update"):
    """Type `update`; return how it ended."""
    if url:
        m.cmd(f"update from {url}")
    at = len(m.log())
    m.type(line + "\n")
    end = time.time() + wait
    while time.time() < end:
        said = SAID.findall(m.log()[at:])
        if said:
            time.sleep(.6)
            return said[-1].strip()
        time.sleep(.1)
    return "*** nothing said ***"


def runs(m):
    t = re.findall(r"Orvix\D*(\d+\.\d+\.\d+)", m.cmd("ver"))
    return t[-1] if t else None


def sector0(m):
    with open(m.path(".img"), "rb") as f:
        return f.read(512)


def group_update_works():
    mine = mkupdate.version()
    url = publish("good", "9.9.1", edition("9.9.1"))
    m = Machine("upd-works")
    m.cmd("set system.updates off")
    old = sector0(m)
    m.cmd("write mine.txt still here")
    t = updates(m, url)
    ok = report(t == "Version 9.9.1 is installed, and starts next time",
                "update", "fetched and installed", t)
    ok &= report("notice: Orvix is updated: Version 9.9.1" in m.log(),
                 "update", "and it says so in the corner")
    ok &= report(runs(m) == mine, "update", "this one goes on running")
    m.restart()
    ok &= report(runs(m) == "9.9.1", "update", "the next start is the new one",
                 m.log()[-600:])
    now = sector0(m)
    ok &= report(now == old, "update", "on trial at first",
                 str([(i, old[i], now[i]) for i in range(512)
                      if old[i] != now[i]]))
    time.sleep(9)
    new = sector0(m)
    ok &= report("this version works" in m.log() and new != old and
                 new[430:] == old[430:], "update", "then for good")
    m.restart()
    mine_ok = lambda: (m.file("mine.txt") or b"").strip() == b"still here"
    ok &= report(runs(m) == "9.9.1" and mine_ok(), "update",
                 "and your files are still there")
    t = updates(m)
    ok &= report(t == "Orvix is up to date", "update", "nothing newer", t)
    # From the second slot into the first.
    t = updates(m, publish("good2", "9.9.2", edition("9.9.2")))
    m.restart()
    time.sleep(9)
    m.restart()
    ok &= report(runs(m) == "9.9.2", "update", "a second one, the other way",
                 t)
    t = m.cmd("update back")
    m.restart()
    ok &= report(runs(m) == "9.9.1", "update", "back to the one before", t)
    ok &= report(mine_ok(), "update", "with your files")
    return ok & report(m.close(), "update", "still running")


def dead(k):
    return b"\xfa\xf4\xeb\xfd" + k[4:]          # cli, hlt, and again


def group_update_broken():
    mine = mkupdate.version()
    m = Machine("upd-broken")
    m.cmd("set system.updates off")
    t = updates(m, publish("dead", "9.9.1", edition("9.9.1", dead)))
    ok = report("is installed" in t, "update", "one that cannot start", t)
    at = len(m.log())
    m.m.sendall(b"system_reset\n")
    time.sleep(6)
    ok &= report("desktop" not in m.log()[at:], "update", "does not start")
    m.restart()
    ok &= report(runs(m) == mine and
                 "Version 9.9.1 did not start properly" in m.log()[at:],
                 "update", "and the old one is back, saying so",
                 m.log()[at:][-800:])
    t = updates(m, publish("fixed", "9.9.2", edition("9.9.2")))
    m.restart()
    # Switched off before it has shown that it works.
    ok &= report(runs(m) == "9.9.2", "update", "a better one starts", t)
    m.restart()
    ok &= report(runs(m) == mine, "update", "cut short, it is not kept")
    return ok & report(m.close(), "update", "still running")


def group_update_refused():
    mine = mkupdate.version()
    m = Machine("upd-refused")
    m.cmd("set system.updates off")
    before = open(m.path(".img"), "rb").read(2048 * 512)
    good = edition("9.9.1")
    flip = bytearray(good)
    flip[300000] ^= 1
    text = mkupdate.describe("9.9.1", "9.9.1.bin", good).encode()
    broken = "arrived damaged"
    ok = True
    for i, (what, data, txt, want) in enumerate([
            ("one bit wrong", bytes(flip), text, broken),
            ("cut short", good[:-512], text, broken),
            ("longer than it says", good + bytes(512), text, broken),
            ("not an update at all", WORDS[:len(good)], None, broken),
            ("sizes that do not fit", good[:8] + struct.pack(
                "<II", 0xFFFFFE00, 0x1000) + good[16:], None, broken),
            ("for another disk", good[:512 + 404] + b"XXXX" +
             good[512 + 408:], None, broken),
            ("a size too large", good, re.sub(rb"size \d+", b"size 9999999",
                                              text), "not an update"),
            ("no sum", good, text[:text.index(b"sha256")], "not an update"),
            ("nonsense", good, bytes(range(256)) * 6, "not an update"),
            ("nothing", good, b"", "not an update"),
            ("an older one", good, text.replace(b"9.9.1\nfile",
                                                b"1.0.9\nfile"),
             "up to date"),
            ("this very one", good, text.replace(
                b"9.9.1\nfile", mine.encode() + b"\nfile"), "up to date"),
            ("a missing file", good, text.replace(b"9.9.1.bin", b"no.bin"),
             "published there yet")]):
        t = updates(m, publish(f"bad{i}", "9.9.1", data, txt))
        ok &= report(want in t, "update", what, t)
    t = m.cmd(f"update from http://a.test:{PORT['http']}/good/latest.txt")
    ok &= report("not an https" in t, "update", "an open address", t)
    t = updates(m, f"https://a.test:{PORT['expired']}/good/latest.txt")
    ok &= report("ertificate" in t, "update", "a site that is not itself", t)
    ok &= report(open(m.path(".img"), "rb").read(2048 * 512) == before,
                 "update", "the disk was left alone")
    m.restart()
    ok &= report(runs(m) == mine, "update", "and still starts")
    return ok & report(m.close(), "update", "still running")


def on_a_stick(what, image, ctl, uefi):
    """Twice, so into either place, and back; and one that does not work."""
    mine = mkupdate.version()
    m = Machine("upd-" + ctl + image[-3:], stick=(image, ctl), uefi=uefi)
    m.cmd("set system.updates off")
    m.cmd("write mine.txt still here")
    t = updates(m, publish(f"s1-{ctl}{image[-3:]}", "9.9.1",
                           edition("9.9.1")))
    m.restart()
    ok = report(runs(m) == "9.9.1", "update", f"{what}: the new one starts",
                t + m.log()[-600:])
    time.sleep(9)
    m.restart()
    ok &= report(runs(m) == "9.9.1", "update", f"{what}: and stays")
    t = updates(m, publish(f"s2-{ctl}{image[-3:]}", "9.9.2",
                           edition("9.9.2")))
    m.restart()
    time.sleep(9)
    m.restart()
    ok &= report(runs(m) == "9.9.2", "update", f"{what}: a second one", t)
    t = m.cmd("update back")
    m.restart()
    ok &= report(runs(m) == "9.9.1" and
                 (m.file("mine.txt") or b"").strip() == b"still here",
                 "update", f"{what}: back to the one before, with your files",
                 t)
    t = updates(m, publish(f"s3-{ctl}{image[-3:]}", "9.9.3",
                           edition("9.9.3", dead)))
    at = len(m.log())
    m.m.sendall(b"system_reset\n")
    time.sleep(25 if uefi else 10)
    ok &= report("desktop" not in m.log()[at:], "update",
                 f"{what}: one that cannot start", t)
    m.restart()
    ok &= report(runs(m) == "9.9.1", "update", f"{what}: is taken back")
    return ok & report(m.close(), "update", f"{what}: still running")


def group_update_stick_iso():
    return on_a_stick("a stick", "orvix.iso", "usb-ehci", False)


def group_update_stick_uefi():
    if not OVMF:
        return True
    return on_a_stick("UEFI", "orvix.img", "qemu-xhci", True)


def group_update_stick_uefi_iso():
    if not OVMF:
        return True
    return on_a_stick("UEFI, from the iso", "orvix.iso", "qemu-xhci", True)


def group_update_cut():
    """The power goes, at every stage of it."""
    mine = mkupdate.version()
    url = publish("cut", "9.9.1", edition("9.9.1"))
    m = Machine("upd-cut")
    m.cmd("set system.updates off")
    m.cmd("write mine.txt still here")
    m.cmd("sync")
    m.cmd(f"update from {url}")
    m.cmd("sync")
    ok, came = True, []
    for stage in ("Getting", "50%", "Installing", "Installing", "Installing"):
        at = len(m.log())
        m.type("update\n")
        end = time.time() + 30
        while stage not in m.log()[at:] and time.time() < end:
            time.sleep(.002)
        time.sleep(len(came) * .01)
        m.restart()
        came.append(runs(m))
        ok &= report(came[-1] in (mine, "9.9.1"), "update",
                     f"the power goes at {stage}", m.log()[at:][-600:])
        if came[-1] != mine:            # it had just finished
            m.restart()
    ok &= report((m.file("mine.txt") or b"").strip() == b"still here",
                 "update", "and nothing of yours is lost")
    t = updates(m)
    m.restart()
    ok &= report(runs(m) == "9.9.1", "update", "then it gets there", t)
    return ok & report(m.close(), "update", "still running")


def group_update_alone():
    """Nobody asks for it."""
    m = Machine("upd-alone")
    m.cmd(f"update from {publish('alone', '9.9.1', edition('9.9.1'))}")
    end = time.time() + 60
    while "is installed" not in m.log() and time.time() < end:
        time.sleep(.5)
    ok = report("Version 9.9.1 is installed" in m.log(), "update",
                "by itself, within a minute", m.log()[-500:])
    m.restart()
    ok &= report(runs(m) == "9.9.1", "update", "and starts next time")
    return ok & report(m.close(), "update", "still running")


def main():
    want = sys.argv[1] if len(sys.argv) > 1 else ""
    os.makedirs(WORK, exist_ok=True)
    A = ct.Authority()
    pems = []
    for i, r in enumerate(A.roots):
        pems.append(os.path.join(WORK, f"r{i}.crt"))
        with open(pems[-1], "wb") as f:
            f.write(ct.x509.load_der_x509_certificate(r)
                    .public_bytes(ct.Encoding.PEM))
    with open(WORK + "/roots.c", "w") as f:
        subprocess.run([sys.executable, "-W", "ignore",
                        ROOT + "/tools/mkroots.py", "--add", *pems],
                       stdout=f, stderr=subprocess.DEVNULL, check=True)
    # The list of what is in the store says where that is, so first the
    # servers and then Orvix.
    procs = []
    serve("http")
    serve("pics")
    secure_servers(A, procs)
    FILES["life.opk"] = random.Random(3).randbytes(9000)
    make_store()
    r = subprocess.run(["make", "-j4", "BUILD=build/net",
                        "ROOTS=build/net/roots.c",
                        "STORELIST=build/net/storelist.c", "fresh"], cwd=ROOT,
                       capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-2000:] + r.stderr[-4000:])
        for p in procs:
            p.kill()
        return 1

    groups = [f for n, f in globals().items()
              if n.startswith("group_") and re.search(want, n)]
    try:
        with ThreadPoolExecutor(os.cpu_count() or 2) as pool:
            fails = sum(not f.result() for f in
                        [pool.submit(g) for g in groups])
    finally:
        for p in procs:
            p.kill()
    print("DONE" if not fails else f"{RED}FAILED{OFF}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
