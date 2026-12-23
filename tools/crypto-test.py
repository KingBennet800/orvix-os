#!/usr/bin/env python3
"""Check kernel/crypto.c and kernel/x509.c against somebody else's.

The two files are compiled for Linux, 32-bit as in the kernel, and given
the same work as the python3-cryptography package (which is OpenSSL).
Then a small certificate authority is made up on the spot, and chains
that should be believed and chains that should not are put to the
verifier.

Needs gcc-multilib and python3-cryptography.
"""
import datetime
import os
import random
import subprocess
import sys
import tempfile

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives import hmac as chmac
from cryptography.hazmat.primitives.asymmetric import ec, padding, rsa
from cryptography.hazmat.primitives.asymmetric import x25519 as cx
from cryptography.hazmat.primitives.ciphers.aead import (AESGCM,
                                                         ChaCha20Poly1305)
from cryptography.hazmat.primitives.serialization import (Encoding,
                                                          PublicFormat)
from cryptography.x509.oid import ExtendedKeyUsageOID as EKU
from cryptography.x509.oid import NameOID

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GREEN, RED, OFF = "\033[32m", "\033[31m", "\033[0m"

HARNESS = r"""
#include "net.h"
int printf(const char *, ...);
int getchar(void);
int fflush(void *);
void exit(int);
/* what the rest of the kernel would provide */
u32 timer_ms(void) { return 0; }
int cpu_has_tsc(void) { return 1; }
int cpu_has_rdrand(void) { return 0; }
void rtc_read(struct rtc_time *t) { memset(t, 0, sizeof(*t)); }
int ip_parse(const char *s, u32 *ip)
{
	int i, v;
	*ip = 0;
	for (i = 0; i < 4; i++) {
		if (*s < '0' || *s > '9') return 0;
		for (v = 0; *s >= '0' && *s <= '9'; s++) v = v * 10 + *s - '0';
		*ip = *ip << 8 | (u32)v;
		if (*s && *s++ != '.') return 0;
	}
	return !*s;
}
static u8 a[16][70000];
static u32 l[16];
static int args(void)
{
	int n = 0, c, hi = -1;
	l[0] = 0;
	while ((c = getchar()) != '\n') {
		if (c < 0) exit(0);
		if (c == ' ') { l[++n] = 0; continue; }
		c = c <= '9' ? c - '0' : c - 'a' + 10;
		if (hi < 0) hi = c;
		else { a[n][l[n]++] = (u8)(hi << 4 | c); hi = -1; }
	}
	return n + 1;
}
static void hex(const u8 *p, u32 n)
{
	while (n--) printf("%02x", *p++);
	printf("\n");
}
int main(void)
{
	static u8 out[70100];
	for (;;) {
		int n = args(), op = a[0][0];
		if (op == 1) { sha_of(a[1][0], a[2], l[2], out); hex(out, a[1][0]); }
		if (op == 2) { hmac256(a[1], l[1], a[2], l[2], out); hex(out, 32); }
		if (op == 3) {
			memcpy(out, a[5], l[5]);
			aead_seal(a[1][0], a[2], a[3], a[4], l[4], out, l[5]);
			hex(out, l[5] + 16);
		}
		if (op == 4) {
			int ok = aead_open(a[1][0], a[2], a[3], a[4], l[4],
					   a[5], l[5] - 16);
			if (ok) hex(a[5], l[5] - 16); else printf("bad\n");
		}
		if (op == 5) { x25519(out, a[1], a[2]); hex(out, 32); }
		if (op == 6) { ec_public(a[1][0], a[2], out); hex(out, a[1][0] ? 97 : 65); }
		if (op == 7) {
			if (ec_shared(a[1][0], a[2], a[3], out)) hex(out, a[1][0] ? 48 : 32);
			else printf("bad\n");
		}
		if (op == 8) printf("%d\n", ecdsa_verify(a[1][0], a[2], a[3], l[3], a[4], l[4]));
		if (op == 9 || op == 10)
			printf("%d\n", (op == 9 ? rsa_verify_pkcs1 : rsa_verify_pss)
			       (a[1], l[1], 65537, l[2], a[2], a[3], l[3]));
		if (op == 11) {
			struct der c[12];
			struct pubkey k;
			u64 now = 0;
			const char *e;
			int i;
			for (i = 0; i < 7; i++) now = now * 100 + a[2][i];
			a[1][l[1]] = 0;
			for (i = 3; i < n; i++) { c[i - 3].p = a[i]; c[i - 3].n = l[i]; }
			e = x509_verify(c, n - 3, (char *)a[1], now, &k);
			printf("%s\n", e ? e : "ok");
		}
		if (op == 12) { rng_bytes(out, 100); hex(out, 100); }
		fflush(NULL);
	}
}
"""


class Kernel:
    def __init__(self, exe):
        self.p = subprocess.Popen([exe], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, text=True)

    def __call__(self, op, *args):
        a = [bytes([op])] + [bytes([x]) if isinstance(x, int) else x
                             for x in args]
        self.p.stdin.write(" ".join(x.hex() for x in a) + "\n")
        self.p.stdin.flush()
        return self.p.stdout.readline().strip()


fails = 0


def report(ok, name, note=""):
    global fails
    fails += not ok
    print("  %s%s%s %-12s %s" % (GREEN if ok else RED,
                                 "pass" if ok else "FAIL", OFF, name, note),
          flush=True)


def flip(b, rnd):
    b = bytearray(b)
    b[rnd.randrange(len(b))] ^= 1 << rnd.randrange(8)
    return bytes(b)


def primitives(k, rnd):
    def digest(alg, m):
        h = hashes.Hash(alg)
        h.update(m)
        return h.finalize()

    S = {32: hashes.SHA256(), 48: hashes.SHA384()}
    sizes = list(range(0, 260)) + [1000, 4096, 65000]
    ok = all(k(1, n, m) == digest(S[n], m).hex() for n in S
             for m in map(rnd.randbytes, sizes))
    report(ok, "sha", f"{len(sizes) * 2} messages")

    ok = True
    for n in list(range(0, 140, 7)):
        key, m = rnd.randbytes(n + 1), rnd.randbytes(n * 3)
        h = chmac.HMAC(key, hashes.SHA256())
        h.update(m)
        ok &= k(2, key, m) == h.finalize().hex()
    report(ok, "hmac")

    for alg, cls, kl in ((0, ChaCha20Poly1305, 32), (1, AESGCM, 16)):
        ok = True
        for n in list(range(0, 80)) + [255, 256, 1000, 16384]:
            key, nonce = rnd.randbytes(kl), rnd.randbytes(12)
            aad, m = rnd.randbytes(n % 37), rnd.randbytes(n)
            c = cls(key).encrypt(nonce, m, aad)
            ok &= k(3, alg, key, nonce, aad, m) == c.hex()
            ok &= k(4, alg, key, nonce, aad, c) == m.hex()
            ok &= k(4, alg, key, nonce, aad, flip(c, rnd)) == "bad"
        report(ok, cls.__name__[:12], "84 messages, each also altered")

    ok = True
    for _ in range(30):
        a, b = cx.X25519PrivateKey.generate(), cx.X25519PrivateKey.generate()
        raw = a.private_bytes_raw()
        pub = a.public_key().public_bytes_raw()
        ok &= k(5, raw, bytes([9]) + bytes(31)) == pub.hex()
        ok &= k(5, raw, b.public_key().public_bytes_raw()) == \
            a.exchange(b.public_key()).hex()
    report(ok, "x25519", "30 exchanges")

    for c, cv, n in ((0, ec.SECP256R1(), 32), (1, ec.SECP384R1(), 48)):
        ok = True
        for i in range(25):
            a, b = ec.generate_private_key(cv), ec.generate_private_key(cv)
            pt = [x.public_key().public_bytes(
                Encoding.X962, PublicFormat.UncompressedPoint)
                for x in (a, b)]
            raw = a.private_numbers().private_value.to_bytes(n, "big")
            ok &= k(6, c, raw) == pt[0].hex()
            ok &= k(7, c, raw, pt[1]) == a.exchange(ec.ECDH(),
                                                    b.public_key()).hex()
            ok &= k(7, c, raw, flip(pt[1], rnd)) == "bad"
            m = rnd.randbytes(50)
            for h in S:
                d = digest(S[h], m)
                s = a.sign(m, ec.ECDSA(S[h]))
                ok &= k(8, c, pt[0], d, s) == "1"
                ok &= k(8, c, pt[1], d, s) == "0"
                ok &= k(8, c, pt[0], flip(d[:n], rnd) + d[n:], s) == "0"
                ok &= k(8, c, pt[0], d, flip(s, rnd)) == "0"
                ok &= k(8, c, pt[0], d, s + b"\0") == "0"
            # r = s = 0, the signature that fits everything if let through
            ok &= k(8, c, pt[0], d, bytes.fromhex("3006020100020100")) == "0"
        report(ok, cv.name, "25 keys, right and wrong")

    for bits in (2048, 2056, 3072, 4096):
        a = rsa.generate_private_key(65537, bits)
        n = a.public_key().public_numbers().n
        n = n.to_bytes((n.bit_length() + 7) // 8, "big")
        ok = True
        for h in S:
            m = rnd.randbytes(99)
            d = digest(S[h], m)
            v15 = a.sign(m, padding.PKCS1v15(), S[h])
            pss = a.sign(m, padding.PSS(padding.MGF1(S[h]), h), S[h])
            ok &= k(9, n, d, v15) == "1" and k(10, n, d, pss) == "1"
            ok &= k(9, n, d, pss) == "0" and k(10, n, d, v15) == "0"
            for _ in range(5):
                ok &= k(9, n, d, flip(v15, rnd)) == "0"
                ok &= k(10, n, d, flip(pss, rnd)) == "0"
                ok &= k(9, n, flip(d, rnd), v15) == "0"
                ok &= k(10, n, flip(d, rnd), pss) == "0"
            ok &= k(9, n, d, a.sign(m, padding.PKCS1v15(),
                                    hashes.SHA1())) == "0"
        report(ok, f"rsa-{bits}")

    got = {k(12) for _ in range(50)}
    report(len(got) == 50, "random", "50 draws, no two alike")


NOW = datetime.datetime(2026, 6, 15, 12, 0, 0)
DAY = datetime.timedelta(days=1)


def make(subject, key, issuer, ikey, ca=False, sans=(), frm=-10, to=300,
         pathlen=None, usage=None, eku=None, odd=None, alg=None, pss=False,
         critical_san=False):
    name = lambda s: x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, s)])
    b = (x509.CertificateBuilder().subject_name(name(subject))
         .issuer_name(name(issuer)).public_key(key.public_key())
         .serial_number(x509.random_serial_number())
         .not_valid_before(NOW + DAY * frm).not_valid_after(NOW + DAY * to))
    if ca is not None:
        b = b.add_extension(x509.BasicConstraints(ca, pathlen), True)
    if sans:
        b = b.add_extension(x509.SubjectAlternativeName(
            [x509.DNSName(s) if isinstance(s, str) else x509.IPAddress(s)
             for s in sans]), critical_san)
    if usage is not None:
        flags = dict.fromkeys(("digital_signature content_commitment "
                               "key_encipherment data_encipherment "
                               "key_agreement key_cert_sign crl_sign "
                               "encipher_only decipher_only").split(), False)
        flags.update(dict.fromkeys(usage, True))
        b = b.add_extension(x509.KeyUsage(**flags), True)
    if eku:
        b = b.add_extension(x509.ExtendedKeyUsage(eku), False)
    if odd is not None:
        b = b.add_extension(x509.UnrecognizedExtension(
            x509.ObjectIdentifier("1.3.6.1.4.1.99999.1"), b"\x05\0"), odd)
    kw = {}
    if pss:
        kw["rsa_padding"] = padding.PSS(padding.MGF1(alg or hashes.SHA256()),
                                        padding.PSS.DIGEST_LENGTH)
    c = b.sign(ikey, alg or hashes.SHA256(), **kw)
    return c.public_bytes(Encoding.DER)


class Authority:
    """A root whose certificate goes into the list the kernel trusts."""

    def __init__(self):
        self.rsa = rsa.generate_private_key(65537, 2048)
        self.ec = ec.generate_private_key(ec.SECP384R1())
        self.roots = [make("Test RSA Root", self.rsa, "Test RSA Root",
                           self.rsa, True),
                      make("Test EC Root", self.ec, "Test EC Root",
                           self.ec, True)]


def chains(k, A):
    P256 = lambda: ec.generate_private_key(ec.SECP256R1())
    P384 = lambda: ec.generate_private_key(ec.SECP384R1())
    R = lambda: rsa.generate_private_key(65537, 2048)
    H = ["www.example.com", "*.sites.example.com"]
    now = bytes([20, 26, 6, 15, 12, 0, 0])
    ik, lk, other = P256(), P256(), P256()
    CA = dict(ca=True, pathlen=0, usage=["key_cert_sign"])
    rr, er = "Test RSA Root", "Test EC Root"
    i1 = make("Inter", ik, rr, A.rsa, **CA)
    leaf = make("leaf", lk, "Inter", ik, sans=H,
                usage=["digital_signature"], eku=[EKU.SERVER_AUTH])
    rk = R()
    irsa = make("Inter R", rk, er, A.ec, alg=hashes.SHA384(), **CA)
    deep = P384()

    def bad(**kw):
        return make("leaf", lk, "Inter", ik, **{"sans": H, **kw})

    def inter(**kw):
        return make("Inter", ik, rr, A.rsa, **{**CA, **kw})

    good = [
        ("plain", H[0], [leaf, i1]),
        ("capitals", "WWW.Example.COM", [leaf, i1]),
        ("wildcard", "a.sites.example.com", [leaf, i1]),
        ("straight from the root", "x.org",
         [make("x", lk, er, A.ec, sans=["x.org"])]),
        ("out of order, with strangers", H[0], [leaf, irsa, i1]),
        ("root sent as well", H[0], [leaf, i1, A.roots[0]]),
        ("RSA under EC, SHA-384", H[0],
         [make("l", R(), "Inter R", rk, sans=H, alg=hashes.SHA384()), irsa]),
        ("RSA-PSS", H[0],
         [make("l", lk, "Inter R", rk, sans=H, pss=True), irsa]),
        ("two intermediates", H[0],
         [make("l", lk, "I2", deep, sans=H),
          make("I2", deep, "I1", ik, **CA),
          make("I1", ik, rr, A.rsa, ca=True, pathlen=1)]),
        ("by address", "10.0.2.2", [bad(
            sans=[__import__("ipaddress").ip_address("10.0.2.2")]), i1]),
        ("unknown extension, not critical", H[0], [bad(odd=False), i1]),
        ("critical names", H[0], [bad(critical_san=True), i1]),
        ("two with one name, one expired", H[0],
         [leaf, inter(frm=-90, to=-30), i1]),
    ]
    name = "for a different site"
    bads = [
        ("another host", "www.example.org", [leaf, i1], name),
        ("bare domain", "example.com", [leaf, i1], name),
        ("star over two labels", "a.b.sites.example.com", [leaf, i1], name),
        ("star over none", "sites.example.com", [leaf, i1], name),
        ("star over a whole country", "example.com",
         [bad(sans=["*.com"]), i1], name),
        ("name only in the subject", "leaf", [bad(sans=()), i1], name),
        ("hidden zero byte", "www.example.com",
         [bad(sans=["www.example.com\0.evil.org"]), i1], name),
        ("address as a name", "10.0.2.2",
         [bad(sans=["10.0.2.2"]), i1], name),
        ("expired", H[0], [bad(frm=-90, to=-1), i1], "expired"),
        ("not yet valid", H[0], [bad(frm=5), i1], "not valid yet"),
        ("expired intermediate", H[0], [leaf, inter(frm=-90, to=-1)],
         "expired"),
        ("self-signed", H[0], [make("leaf", lk, "leaf", lk, sans=H)],
         "not signed by an authority"),
        ("missing intermediate", H[0], [leaf], "not signed by an authority"),
        ("our root's name, not its key", H[0],
         [make("leaf", lk, rr, other, sans=H)],
         "not signed by an authority"),
        ("signed by another key", H[0],
         [make("leaf", lk, "Inter", other, sans=H), i1],
         "signature on its certificate is wrong"),
        ("intermediate is no CA", H[0], [leaf, inter(ca=False, pathlen=None)],
         "not allowed to"),
        ("intermediate does not say", H[0], [leaf, inter(ca=None)],
         "not allowed to"),
        ("may not sign certificates", H[0],
         [leaf, inter(usage=["digital_signature"])], "not allowed to"),
        ("only for mail", H[0], [leaf, inter(eku=[EKU.EMAIL_PROTECTION])],
         "not allowed to"),
        ("path too long", H[0],
         [make("l", lk, "I2", deep, sans=H), make("I2", deep, "Inter", ik,
                                                  **CA), i1],
         "not allowed to"),
        ("a site's own certificate as CA", "evil.org",
         [make("e", other, "leaf", lk, sans=["evil.org"]), leaf, i1],
         "not allowed to"),
        ("critical unknown extension", H[0], [bad(odd=True), i1],
         "not meant for this"),
        ("same, on the intermediate", H[0], [leaf, inter(odd=True)],
         "not allowed to"),
        ("client certificate", H[0], [bad(eku=[EKU.CLIENT_AUTH]), i1],
         "not meant for this"),
        ("key for something else", H[0], [bad(usage=["crl_sign"]), i1],
         "not meant for this"),
        ("a hash we do not have", H[0], [make("l", lk, "Inter R", rk, sans=H,
                              alg=hashes.SHA512()), irsa],
         "signature on its certificate is wrong"),
        ("nothing at all", H[0], [b""], "could not be read"),
        ("cut short", H[0], [leaf[:-9], i1], "could not be read"),
        ("trailing rubbish", H[0], [leaf + b"\0", i1], "could not be read"),
    ]
    for title, host, cs in good:
        got = k(11, host.encode(), now, *cs)
        report(got == "ok", "believed", title + ("" if got == "ok"
                                                 else f": {got}"))
    for title, host, cs, want in bads:
        got = k(11, host.encode(), now, *cs)
        report(want in got, "refused",
               title + ("" if want in got else f": {got}"))

    # Any one bit wrong anywhere in the chain: never believed, never a crash.
    rnd = random.Random(7)
    ok = True
    for i in range(1500):
        cs = [leaf, i1]
        cs[i % 2] = flip(cs[i % 2], rnd)
        ok &= k(11, H[0].encode(), now, *cs) not in ("ok", "")
    report(ok, "refused", "1500 chains with one bit changed")


def main():
    seed = int(sys.argv[1]) if len(sys.argv) > 1 else random.randrange(1 << 30)
    print(f"  seed {seed}")
    A = Authority()
    with tempfile.TemporaryDirectory() as d:
        pems = []
        for i, r in enumerate(A.roots):
            pems.append(os.path.join(d, f"r{i}.crt"))
            with open(pems[-1], "wb") as f:
                f.write(x509.load_der_x509_certificate(r)
                        .public_bytes(Encoding.PEM))
        with open(d + "/roots.c", "w") as f:
            subprocess.run([sys.executable, "-W", "ignore",
                            ROOT + "/tools/mkroots.py", "--add", *pems],
                           stdout=f, stderr=subprocess.DEVNULL, check=True)
        with open(d + "/h.c", "w") as f:
            f.write(HARNESS)
        subprocess.run(
            ["gcc", "-m32", "-std=gnu11", "-O2", "-g", "-fno-builtin",
             "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
             "-fno-strict-aliasing", "-I", ROOT + "/kernel",
             d + "/h.c", d + "/roots.c", ROOT + "/kernel/crypto.c",
             ROOT + "/kernel/x509.c", "-o", d + "/t"], check=True)
        k = Kernel(d + "/t")
        primitives(k, random.Random(seed))
        chains(k, A)
    print("DONE" if not fails else f"{RED}FAILURES: {fails}{OFF}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
