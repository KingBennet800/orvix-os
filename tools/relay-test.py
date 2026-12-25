#!/usr/bin/env python3
"""site/relay.php, which fetches pages for the demo on the website.

Somebody will try to use it for something else. This asks it for what it must
not do, and counts what it lets through. It needs php with curl. There is no
internet in this: what it would fetch is taken by a proxy here that only says
who was asked for.
"""
import http.client
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
from urllib.parse import quote

HERE = os.path.dirname(os.path.abspath(__file__))
SITE = os.path.join(HERE, "..", "site")
OK = {"X-Orvix": "1"}
bad = 0
ASKED = []


def report(good, what, note=""):
    global bad
    bad += not good
    print(f"  {'pass' if good else 'FAIL'}  {what}" +
          (f"\n        {note}" if not good and note != "" else ""), flush=True)


def proxy(s):
    """Writes down where each connection wanted to go, and refuses it."""
    while True:
        try:
            c, _ = s.accept()
        except OSError:
            return
        line = c.recv(4096).split(b"\r\n")[0].decode("latin-1")
        ASKED.append(line)
        c.sendall(b"HTTP/1.1 502 No\r\nContent-Length: 0\r\n\r\n")
        c.close()


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def main():
    if not shutil.which("php"):
        sys.exit("this needs php")
    tmp = tempfile.mkdtemp()
    s = socket.create_server(("127.0.0.1", 0))
    threading.Thread(target=proxy, args=(s,), daemon=True).start()
    port = free_port()
    env = {k: v for k, v in os.environ.items() if "proxy" not in k.lower()}
    env["https_proxy"] = f"http://127.0.0.1:{s.getsockname()[1]}"
    p = subprocess.Popen(
        ["php", "-d", f"sys_temp_dir={tmp}", "-S", f"127.0.0.1:{port}", "-t",
         SITE], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def ask(u, headers=OK, method="GET"):
        c = http.client.HTTPConnection("127.0.0.1", port, timeout=20)
        c.request(method, "/relay.php" + ("" if u is None else "?u=" +
                                          quote(u, safe="")), headers=headers)
        r = c.getresponse()
        r.read()
        return r.status, r.getheader("X-Relay-Why"), r

    try:
        for _ in range(100):
            try:
                socket.create_connection(("127.0.0.1", port), 1).close()
                break
            except OSError:
                time.sleep(.05)

        good = "https://example.com/"
        for name, h, m in (
                ("without its header", {}, "GET"),
                ("from another site", {**OK, "Sec-Fetch-Site": "cross-site"},
                 "GET"),
                ("opened by itself", {**OK, "Sec-Fetch-Site": "none"}, "GET"),
                ("sending something", OK, "POST")):
            st, why, _ = ask(good, h, m)
            report((st, why) == (403, "page"), f"not {name}", (st, why))

        for u in ("https://google.com/", "https://notwikipedia.org/",
                  "https://wikipedia.org.evil.test/", "https://localhost/",
                  "https://evil.test/wikipedia.org",
                  "https://evil.test/https://wikipedia.org/",
                  "https://127.0.0.1/", "https://169.254.169.254/latest/",
                  "https://en.wikipedia.org@evil.test/",
                  "https://evil.test#.wikipedia.org/",
                  "https://evil.test?.wikipedia.org/",
                  "https://evil.test\\.wikipedia.org/",
                  "https://EN.wikipedia.org/", "https://wikipedia.org:22/",
                  "https://a:b@wikipedia.org/", "http://example.com/",
                  "file:///etc/passwd", "ftp://example.com/", "//example.com/",
                  "https://example.com/\r\nX: y", "https://example.com/a b",
                  "https://example.com/\0", "https://example.com/\n",
                  "https://.example.com/", "https://example.com./",
                  "https://example.com/" + "a" * 3000, "", None):
            st, why, _ = ask(u)
            report(st in (400, 403) and why in ("site", "address"),
                   f"not {str(u)[:44]!r}", (st, why))
        report(not ASKED, "and nobody was asked for any of them", ASKED)

        for u, host in ((good, "example.com"),
                        ("https://en.wikipedia.org/wiki/A?b=c%20d&e",
                         "en.wikipedia.org"),
                        ("https://bennettholland.com", "bennettholland.com")):
            ASKED.clear()
            st, why, r = ask(u)
            report((st, why) == (502, "down") and
                   ASKED == [f"CONNECT {host}:443 HTTP/1.1"],
                   f"{u} goes to {host}", (st, why, ASKED))
        report(r.getheader("Content-Type") == "application/octet-stream" and
               r.getheader("X-Content-Type-Options") == "nosniff" and
               "sandbox" in r.getheader("Content-Security-Policy", "") and
               "attachment" in r.getheader("Content-Disposition", "") and
               not r.getheader("Access-Control-Allow-Origin") and
               not r.getheader("Set-Cookie"),
               "an answer can never run as a page of this site", r.headers)

        # Three have been counted. The rest of the minute is soon used up,
        # unless the clock goes past one in the middle of this.
        def fill(headers):
            n = 0
            while ask(good, headers)[0] == 502 and n < 400:
                n += 1
            return n
        time.sleep(max(0, 61 - time.time() % 60) if time.time() % 60 > 40
                   else 0)
        n = fill(OK)
        report(140 <= n <= 150, "one visitor can only ask so much", n)
        report(ask(good, {**OK, "X-Forwarded-For": "192.0.2.7"})[0] == 502,
               "and another can still ask")
        report(140 <= fill({**OK, "X-Forwarded-For": "192.0.2.7"}) < 150 and
               ask(good, {**OK, "X-Forwarded-For": "192.0.2.9, 192.0.2.7"})[1]
               == "much", "who cannot say to be somebody else")
        where = [os.path.join(d, f) for d, _, fs in os.walk(tmp) for f in fs]
        kept = open(where[0]).read()
        report(len(where) == 1 and "192.0.2.7" not in kept and
               "127.0.0.1" not in kept, "no address is written down", kept)
        c = json.loads(kept)
        c["all"] = 30000
        with open(where[0], "w") as f:
            json.dump(c, f)
        report(ask(good, {**OK, "X-Forwarded-For": "192.0.2.8"})[1] == "much",
               "nor can everybody together")
    finally:
        p.kill()
        p.wait()
        s.close()
        shutil.rmtree(tmp)
    print("FAILURES" if bad else "DONE")
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
