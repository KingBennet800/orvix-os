/* Orvix OS - is this really the server it says it is?
 *
 * A certificate says "this key belongs to example.com" and is signed by
 * somebody. The server sends a few of them, each signed by the next, and
 * the last has to be signed by one of the authorities in roots.c. All of
 * it is checked: signatures, dates, names, and that everybody who signed
 * a certificate was allowed to.
 *
 * What is not checked is whether a certificate has been withdrawn since.
 *
 * Anything not understood and marked critical is refused, as the
 * standard asks. tools/crypto-test.py has a set of bad chains, and every
 * one of them has to fail for the reason it was made to.
 */
#include "net.h"

struct cert {
	struct der tbs, issuer, subject, san, sig;
	int sigalg;
	struct pubkey key;
	u64 from, until;
	int is_ca, pathlen;		/* pathlen -1: no limit */
	int key_usage;			/* -1: not stated */
	int eku, eku_server;
	int unknown;			/* a critical extension we cannot read */
	int v3;
};

enum { SIG_NONE, SIG_RSA, SIG_PSS, SIG_ECDSA };
#define SIGALG(kind, hash) ((kind) << 8 | (hash))

/* ------------------------------------------------------------------ *
 * DER: a tag, a length, and that many bytes
 * ------------------------------------------------------------------ */
static int der_next(struct der *in, u8 *tag, struct der *body)
{
	const u8 *p = in->p;
	u32 n = in->n, len, k;

	if (n < 2 || (p[0] & 0x1f) == 0x1f)
		return 0;
	*tag = p[0];
	len = p[1];
	p += 2;
	n -= 2;
	if (len & 0x80) {
		k = len & 0x7f;
		if (!k || k > 3 || k > n)
			return 0;
		for (len = 0; k; k--, n--)
			len = (len << 8) | *p++;
	}
	if (len > n)
		return 0;
	body->p = p;
	body->n = len;
	in->n = n - len;
	in->p = p + len;
	return 1;
}

static int der_want(struct der *in, u8 tag, struct der *body)
{
	struct der save = *in;
	u8 t;

	if (der_next(in, &t, body) && t == tag)
		return 1;
	*in = save;
	return 0;
}

static int der_is(const struct der *d, const char *bytes, u32 n)
{
	return d->n == n && memcmp(d->p, bytes, n) == 0;
}
#define OID(d, s) der_is(d, s, sizeof(s) - 1)

static int same(const struct der *a, const struct der *b)
{
	return a->n == b->n && memcmp(a->p, b->p, a->n) == 0;
}

static int der_time(struct der *in, u64 *out)
{
	struct der t;
	u8 tag;
	u64 v = 0;
	u32 i, digits;

	if (!der_next(in, &tag, &t))
		return 0;
	digits = tag == 0x17 ? 12 : tag == 0x18 ? 14 : 0;
	if (!digits || t.n != digits + 1 || t.p[digits] != 'Z')
		return 0;
	for (i = 0; i < digits; i++) {
		if (t.p[i] < '0' || t.p[i] > '9')
			return 0;
		v = v * 10 + (u32)(t.p[i] - '0');
	}
	if (tag == 0x17)		/* two-digit year: 1950 to 2049 */
		v += (t.p[0] >= '5' ? 19ull : 20ull) * 1000000000000ull;
	*out = v;
	return 1;
}

/* ------------------------------------------------------------------ *
 * Reading one
 * ------------------------------------------------------------------ */
static int hash_of_oid(const struct der *o)
{
	if (OID(o, "\x60\x86\x48\x01\x65\x03\x04\x02\x01"))
		return 32;
	if (OID(o, "\x60\x86\x48\x01\x65\x03\x04\x02\x02"))
		return 48;
	return 0;
}

static int read_sigalg(struct der a)
{
	struct der oid, par, x, y;
	int h;

	if (!der_want(&a, 6, &oid))
		return SIG_NONE;
	if (OID(&oid, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x0b"))
		return SIGALG(SIG_RSA, 32);
	if (OID(&oid, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x0c"))
		return SIGALG(SIG_RSA, 48);
	if (OID(&oid, "\x2a\x86\x48\xce\x3d\x04\x03\x02"))
		return SIGALG(SIG_ECDSA, 32);
	if (OID(&oid, "\x2a\x86\x48\xce\x3d\x04\x03\x03"))
		return SIGALG(SIG_ECDSA, 48);
	if (OID(&oid, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x0a")) {
		/* PSS names its hash inside [0]. The mask and the salt are
		 * taken to match it, and the signature fails if not. */
		if (!der_want(&a, 0x30, &par) || !der_want(&par, 0xa0, &x) ||
		    !der_want(&x, 0x30, &y) || !der_want(&y, 6, &oid))
			return SIG_NONE;
		h = hash_of_oid(&oid);
		return h ? SIGALG(SIG_PSS, h) : SIG_NONE;
	}
	return SIG_NONE;
}

static void read_key(struct der spki, struct pubkey *k)
{
	struct der alg, oid, bits, seq, n, e;
	u32 i;

	k->kind = KEY_NONE;
	if (!der_want(&spki, 0x30, &alg) || !der_want(&alg, 6, &oid) ||
	    !der_want(&spki, 3, &bits) || bits.n < 2 || bits.p[0])
		return;
	bits.p++;
	bits.n--;
	if (OID(&oid, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x01")) {
		if (!der_want(&bits, 0x30, &seq) || !der_want(&seq, 2, &n) ||
		    !der_want(&seq, 2, &e) || !e.n || e.n > 4)
			return;
		while (n.n && !n.p[0]) {
			n.p++;
			n.n--;
		}
		for (k->e = 0, i = 0; i < e.n; i++)
			k->e = (k->e << 8) | e.p[i];
		k->p = n.p;
		k->n = n.n;
		k->kind = KEY_RSA;
	} else if (OID(&oid, "\x2a\x86\x48\xce\x3d\x02\x01")) {
		if (!der_want(&alg, 6, &oid))
			return;
		k->p = bits.p;
		k->n = bits.n;
		if (OID(&oid, "\x2a\x86\x48\xce\x3d\x03\x01\x07") &&
		    bits.n == 65)
			k->kind = KEY_EC256;
		else if (OID(&oid, "\x2b\x81\x04\x00\x22") && bits.n == 97)
			k->kind = KEY_EC384;
	}
}

static int read_extension(struct cert *c, struct der ext)
{
	struct der oid, crit, val, in, x;
	int critical = 0;

	if (!der_want(&ext, 6, &oid))
		return 0;
	if (der_want(&ext, 1, &crit))
		critical = crit.n == 1 && crit.p[0];
	if (!der_want(&ext, 4, &val))
		return 0;

	if (OID(&oid, "\x55\x1d\x13")) {		/* basicConstraints */
		if (!der_want(&val, 0x30, &in))
			return 0;
		if (der_want(&in, 1, &x))
			c->is_ca = x.n == 1 && x.p[0];
		if (der_want(&in, 2, &x))
			c->pathlen = x.n == 1 ? x.p[0] : 0;
	} else if (OID(&oid, "\x55\x1d\x0f")) {		/* keyUsage */
		if (!der_want(&val, 3, &x) || x.n < 2)
			return 0;
		c->key_usage = x.p[1];
	} else if (OID(&oid, "\x55\x1d\x25")) {		/* extKeyUsage */
		if (!der_want(&val, 0x30, &in))
			return 0;
		c->eku = 1;
		while (der_want(&in, 6, &x))
			if (OID(&x, "\x2b\x06\x01\x05\x05\x07\x03\x01") ||
			    OID(&x, "\x55\x1d\x25\x00"))
				c->eku_server = 1;
	} else if (OID(&oid, "\x55\x1d\x11")) {		/* subjectAltName */
		if (!der_want(&val, 0x30, &c->san))
			return 0;
	} else if (critical) {
		c->unknown = 1;
	}
	return 1;
}

static int cert_read(const struct der *raw, struct cert *c)
{
	struct der in = *raw, whole, tbs, x, y, alg1, alg2;
	const u8 *start;

	memset(c, 0, sizeof(*c));
	c->pathlen = -1;
	c->key_usage = -1;
	if (!der_want(&in, 0x30, &whole) || in.n)
		return 0;
	start = whole.p;
	if (!der_want(&whole, 0x30, &tbs))
		return 0;
	c->tbs.p = start;		/* what is signed includes its header */
	c->tbs.n = (u32)(whole.p - start);
	if (!der_want(&whole, 0x30, &alg1) || !der_want(&whole, 3, &c->sig) ||
	    c->sig.n < 2 || c->sig.p[0])
		return 0;
	c->sig.p++;
	c->sig.n--;

	if (der_want(&tbs, 0xa0, &x))
		c->v3 = der_want(&x, 2, &y) && y.n == 1 && y.p[0] == 2;
	if (!der_want(&tbs, 2, &x) || !der_want(&tbs, 0x30, &alg2))
		return 0;
	if (!same(&alg1, &alg2))
		return 0;
	c->sigalg = read_sigalg(alg1);
	if (!der_want(&tbs, 0x30, &c->issuer) || !der_want(&tbs, 0x30, &x) ||
	    !der_time(&x, &c->from) || !der_time(&x, &c->until) ||
	    !der_want(&tbs, 0x30, &c->subject) || !der_want(&tbs, 0x30, &x))
		return 0;
	read_key(x, &c->key);
	der_want(&tbs, 0x81, &x);
	der_want(&tbs, 0x82, &x);
	if (der_want(&tbs, 0xa3, &x)) {
		if (!der_want(&x, 0x30, &y))
			return 0;
		while (y.n)
			if (!der_want(&y, 0x30, &x) || !read_extension(c, x))
				return 0;
	}
	return 1;
}

/* ------------------------------------------------------------------ *
 * Checking
 * ------------------------------------------------------------------ */
static int signed_by(const struct cert *c, const struct pubkey *k)
{
	u8 h[48];
	int hlen = c->sigalg & 0xff, kind = c->sigalg >> 8;

	if (!kind)
		return 0;
	sha_of(hlen, c->tbs.p, c->tbs.n, h);
	if (k->kind == KEY_RSA && kind == SIG_RSA)
		return rsa_verify_pkcs1(k->p, k->n, k->e, hlen, h, c->sig.p,
					c->sig.n);
	if (k->kind == KEY_RSA && kind == SIG_PSS)
		return rsa_verify_pss(k->p, k->n, k->e, hlen, h, c->sig.p,
				      c->sig.n);
	if ((k->kind == KEY_EC256 || k->kind == KEY_EC384) &&
	    kind == SIG_ECDSA)
		return ecdsa_verify(k->kind == KEY_EC256 ? EC_P256 : EC_P384,
				    k->p, h, hlen, c->sig.p, c->sig.n);
	return 0;
}

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

/* One name from the certificate against the one asked for. A star stands
 * for exactly one label, and only the first. */
static int name_matches(const struct der *pat, const char *host)
{
	const char *p = (const char *)pat->p, *dot;
	u32 n = pat->n, i;

	if (n > 2 && p[0] == '*' && p[1] == '.') {
		dot = strchr(host, '.');
		if (!dot || dot == host || !strchr(dot + 1, '.'))
			return 0;
		p++;
		n--;
		host = dot;
	}
	if (strlen(host) != n)
		return 0;
	for (i = 0; i < n; i++)
		if (lower(p[i]) != lower(host[i]))
			return 0;
	return 1;
}

static int host_matches(const struct cert *c, const char *host)
{
	struct der san = c->san, x;
	u32 ip;
	u8 tag;
	int is_ip = ip_parse(host, &ip);

	while (san.n && der_next(&san, &tag, &x)) {
		if (tag == 0x82 && !is_ip && name_matches(&x, host))
			return 1;
		if (tag == 0x87 && is_ip && x.n == 4 &&
		    ip == (((u32)x.p[0] << 24) | ((u32)x.p[1] << 16) |
			   ((u32)x.p[2] << 8) | x.p[3]))
			return 1;
	}
	return 0;
}

static const char *in_date(const struct cert *c, u64 now)
{
	if (now < c->from)
		return "Its certificate is not valid yet. Is the date on "
		       "this computer right?";
	if (now > c->until)
		return "Its certificate has expired. Is the date on this "
		       "computer right?";
	return NULL;
}

#define CHAIN_MAX 8

static int root_signed(const struct cert *c)
{
	struct pubkey k;
	u8 h[32];
	int i;

	sha_of(32, c->issuer.p, c->issuer.n, h);
	for (i = 0; i < root_ca_count; i++) {
		const struct root_ca *r = &root_cas[i];

		if (memcmp(r->subject, h, sizeof(r->subject)))
			continue;
		k.kind = r->kind;
		k.p = root_keys + r->off;
		k.n = r->n;
		k.e = 65537;
		if (signed_by(c, &k))
			return 1;
	}
	return 0;
}

/* Is there a way from cs[at] up to a root? `depth` is how many
 * intermediates are already below it. */
static int climb(const struct cert *cs, int n, int at, int depth, u64 now,
		 u32 used, const char **why)
{
	int i;

	if (root_signed(&cs[at]))
		return 1;
	for (i = 1; i < n; i++) {
		const struct cert *up = &cs[i];

		if ((used >> i) & 1 || !same(&up->subject, &cs[at].issuer))
			continue;
		if (!up->v3 || !up->is_ca || up->unknown ||
		    (up->pathlen >= 0 && depth > up->pathlen) ||
		    (up->key_usage >= 0 && !(up->key_usage & 0x04)) ||
		    (up->eku && !up->eku_server)) {
			*why = "Its certificate was signed by somebody who "
			       "is not allowed to.";
			continue;
		}
		if (in_date(up, now)) {
			*why = in_date(up, now);
			continue;
		}
		if (!signed_by(&cs[at], &up->key)) {
			*why = "The signature on its certificate is wrong.";
			continue;
		}
		if (climb(cs, n, i, depth + 1, now, used | (1u << i), why))
			return 1;
	}
	return 0;
}

const char *x509_verify(const struct der *raw, int n, const char *host,
			u64 now, struct pubkey *key)
{
	static struct cert cs[CHAIN_MAX];
	const char *why;
	int i, k;

	memset(key, 0, sizeof(*key));
	if (n < 1 || !cert_read(&raw[0], &cs[0]))
		return "Its certificate could not be read.";
	*key = cs[0].key;
	/* Servers send all sorts after their own. One that makes no sense
	 * is left out: if it was needed, the chain fails without it. */
	for (k = 1, i = 1; i < n && k < CHAIN_MAX; i++)
		if (cert_read(&raw[i], &cs[k]))
			k++;

	if (!host_matches(&cs[0], host))
		return "Its certificate is for a different site.";
	why = in_date(&cs[0], now);
	if (why)
		return why;
	if (cs[0].unknown || (cs[0].eku && !cs[0].eku_server) ||
	    (cs[0].key_usage >= 0 && !(cs[0].key_usage & 0x80)))
		return "Its certificate is not meant for this.";
	why = "Its certificate is not signed by an authority Orvix knows.";
	if (climb(cs, k, 0, 0, now, 1, &why))
		return NULL;
	return why;
}

u64 x509_now(void)
{
	struct rtc_time t;

	rtc_read(&t);
	return ((((((u64)t.year * 100 + t.month) * 100 + t.day) * 100 +
		  t.hour) * 100 + t.min) * 100) + t.sec;
}
