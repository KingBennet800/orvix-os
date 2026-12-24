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
FILES = {}                              # and packages they have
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
        elif p == "/page":
            self.reply(PAGE, Content_Type="text/html")
        elif p.startswith(("/ok?", "/find")):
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
        self.lost = 0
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

    def pump(self, src, dst, port, from_vm):
        held = None
        while True:
            try:
                f = src.recv(2048)
            except OSError:
                return
            if from_vm:
                a = self.name(f)
                if a:
                    self.vm.sendto(a, ("127.0.0.1", self.p[2]))
                    continue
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
                     b"\xc0\x0c\0\x01\0\x01\0\0\0\x3c\0\x04\x0a\0\x02\x02")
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


# ---- the machine ------------------------------------------------------
KEYS = {" ": "spc", ".": "dot", "-": "minus", "/": "slash", "\n": "ret",
        ":": "shift-semicolon", "=": "equal", "?": "shift-slash",
        "&": "shift-7", "_": "shift-minus", "+": "shift-equal"}


class Machine:
    def __init__(self, tag, model="e1000", faults=False, seed=1):
        self.path = lambda e: os.path.join(WORK, tag + e)
        shutil.copy(os.path.join(WORK, "orvix.img"), self.path(".img"))
        for e in (".log", ".sock"):
            if os.path.exists(self.path(e)):
                os.remove(self.path(e))
        self.cable = Cable(faults, seed)
        self.p = subprocess.Popen(
            ["qemu-system-i386", "-drive",
             f"file={self.path('.img')},format=raw,if=ide", "-m", "64M",
             "-rtc", "base=2026-06-15T12:00:00", "-display", "none",
             "-serial", f"file:{self.path('.log')}",
             "-monitor", f"unix:{self.path('.sock')},server=on,wait=off",
             *self.cable.args(model)],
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
    for model in ("e1000", "e1000e"):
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
    m.key("tab", "tab", "ret")          # Save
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


SELF_TEST = """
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
    ok(8, ox->write("pkg.state", "x", 1) < 0);
    ok(9, ox->read("nothing", b, 16) < 0 && !ox->remove("self.txt"));
    ok(10, ox->random() != ox->random());
    ok(11, ox->open(&app) && !ox->open(&app)); }
"""


def make_packages():
    def make(tag, files=(), prog=None, **kw):
        d = os.path.join(WORK, "pk-" + tag)
        os.makedirs(d, exist_ok=True)
        kw = {"name": tag, "version": "1.0", "summary": "A test",
              "category": "docs", **kw}
        lines = [f"{k} = {v}" for k, v in kw.items()]
        for name, text in files:
            with open(os.path.join(d, name), "w") as f:
                f.write(text)
            lines.append("file = " + name)
        if prog:
            with open(os.path.join(d, "main.c"), "w") as f:
                f.write(prog)
            lines.append("program = main.c")
        with open(os.path.join(d, "package.txt"), "w") as f:
            f.write("\n".join(lines))
        build(tag, d)

    def build(tag, d):
        out = os.path.join(WORK, tag + ".opk")
        subprocess.run([sys.executable, ROOT + "/tools/mkpkg.py", d, "-o",
                        out], check=True, stdout=subprocess.DEVNULL)
        with open(out, "rb") as f:
            FILES[tag + ".opk"] = f.read()

    build("life", ROOT + "/sdk/examples/life")
    make("self", prog=SELF_TEST, category="games")
    make("papers", [("a.txt", "first"), ("b.txt", "second")], needs="quotes")
    make("papers2", [("a.txt", "newer"), ("c.txt", "third")], name="papers",
         version="2.0")
    make("rude", [("motd.txt", "mine now")])
    make("fake", name="clock")
    make("lonely", needs="nobody")
    bad = bytearray(FILES["papers.opk"])
    bad[-3] ^= 4
    FILES["bent.opk"] = bytes(bad)


def group_packages():
    m = Machine("packages")
    ok = True
    at = f"http://a.test:{PORT['http']}/"

    def cmd(name, line, *want):
        nonlocal ok
        t = m.cmd(line)
        ok &= report(all(w in t for w in want), "packages", name, t)
        return t

    def files(name, want):
        nonlocal ok
        m.cmd("sync")
        have = orvixvol.read(m.path(".img"))
        good = all(have.get(k) == v for k, v in want.items())
        ok &= report(good, "packages", name, "\n".join(
            f"{k}: {have.get(k)!r}"[:200] for k in want))

    cmd("a program is not just installed", f"pkg install {at}self.opk",
        "full control", "yes")
    cmd("until told yes", f"pkg install {at}self.opk yes", "installed self")
    cmd("one with files", f"pkg install {at}papers.opk", "installed papers")
    cmd("brings what it needs", "pkg info quotes", "state      installed")
    files("files on the volume", {"a.txt": b"first", "b.txt": b"second",
                                  "papers.opk": FILES["papers.opk"]})
    cmd("a damaged one", f"pkg install {at}bent.opk", "damaged")
    cmd("over a file of yours", f"pkg install {at}rude.opk", "motd.txt")
    cmd("named like a built-in", f"pkg install {at}fake.opk", "already has")
    cmd("needing what is not here", f"pkg install {at}lonely.opk", "nobody")
    cmd("something else entirely", f"pkg install {at}big", "not an Orvix")
    cmd("nothing", f"pkg install {at}missing.opk", "404")
    cmd("still needed", "pkg remove quotes", "required by papers")

    m.restart()
    cmd("there after a restart", "pkg installed", "papers", "self")
    # Found by its name: where it is on the rail depends on the others.
    n = len(m.log())
    m.key("alt-f")
    m.type("self\n")
    time.sleep(4)
    t = m.log()[n:]
    ok &= report("Self: good 11" in t and "Self: closed" in t, "packages",
                 "a program runs, and closes itself", t)
    n = len(m.log())
    m.key("alt-f")
    m.type("self\n")
    time.sleep(4)
    t = m.log()[n:]
    ok &= report("Self: good 11" in t, "packages", "and runs afresh again", t)

    m.cmd("write b.txt changed")
    cmd("a newer version", f"pkg install {at}papers2.opk", "installed papers")
    cmd("takes its place", "pkg info papers", "2.0")
    m.cmd("sync")
    have = orvixvol.read(m.path(".img"))
    ok &= report(have.get("a.txt") == b"newer" and have.get("c.txt") ==
                 b"third" and b"changed" in have.get("b.txt", b""),
                 "packages", "and leaves what you changed", str(have.keys()))
    cmd("remove", "pkg remove papers", "removed papers")
    cmd("remove the program", "pkg remove self", "removed self")
    files("nothing of it is left", {"a.txt": None, "c.txt": None,
                                    "papers.opk": None, "self.opk": None})
    return ok & report(m.close(), "packages", "still running")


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


def group_update_broken():
    mine = mkupdate.version()
    dead = lambda k: b"\xfa\xf4\xeb\xfd" + k[4:]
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
    r = subprocess.run(["make", "-j4", "BUILD=build/net",
                        "ROOTS=build/net/roots.c", "fresh"], cwd=ROOT,
                       capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-2000:] + r.stderr[-4000:])
        return 1

    procs = []
    make_packages()
    serve("http")
    serve("pics")
    secure_servers(A, procs)
    groups = [f for n, f in globals().items()
              if n.startswith("group_") and want in n]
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
