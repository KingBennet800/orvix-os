/* Orvix OS - TLS 1.3 (RFC 8446), the client's side of it
 *
 * Only version 1.3, only the key exchanges and ciphers that nearly every
 * server has, and no way to go on when something does not check out.
 * There is no setting for that and no button in the browser: a server
 * that cannot prove who it is does not get talked to.
 *
 * Like everything in networking here it never waits. tls_poll() takes
 * what has arrived as far as it goes and says where that is.
 */
#include "net.h"

/* The part in brackets is for whoever has to find out why. */
#define NO_SENSE(what) "The site's answer made no sense (" what ")."

#define REC_MAX (16384 + 256)
#define HS_MAX  49152			/* the longest certificate chain */

enum { W_TCP, W_HELLO, W_EXT, W_CERT_OR_REQ, W_CERT, W_VERIFY, W_FINISHED,
       W_DONE, W_FAILED };

struct half {				/* one direction */
	int on;
	u8 secret[32], key[32], iv[12];
	u32 seq;
};

struct tls {
	int tcp, step, alg;
	char host[128];
	char error[96];
	struct sha log;			/* every handshake message so far */
	u8 xpriv[32], ppriv[32];
	u8 session[32];
	u8 master[32];
	u8 chs[32];			/* client handshake secret */
	struct half rd, wr;
	struct pubkey key;		/* the server's; p points at keybuf */
	u8 keybuf[520];
	u8 req_ctx[256];		/* they asked for our certificate */
	int req_n;			/* -1: they did not */
	int goodbye;
	u8 rec[5 + REC_MAX];
	u32 rec_n;
	u32 app_at, app_n;		/* plaintext still in rec */
	u8 *hs;
	u32 hs_n;
	u8 out[REC_MAX + 1024];		/* encrypted, waiting for TCP */
	u32 out_n;
};

static u32 get16(const u8 *p) { return ((u32)p[0] << 8) | p[1]; }
static u32 get24(const u8 *p) { return ((u32)p[0] << 16) | get16(p + 1); }
static u8 *put16(u8 *p, u32 v)
{
	p[0] = (u8)(v >> 8);
	p[1] = (u8)v;
	return p + 2;
}

static int fail(struct tls *t, const char *why)
{
	if (t->step != W_FAILED) {
		strzcpy(t->error, why, sizeof(t->error));
		t->step = W_FAILED;
	}
	return 0;
}

/* ------------------------------------------------------------------ *
 * Keys
 * ------------------------------------------------------------------ */
static void expand(const u8 *secret, const char *label, const u8 *ctx,
		   u32 clen, u8 *out, u32 n)
{
	u8 info[80], h[32];
	u32 l = (u32)strlen(label), i = 0;

	info[i++] = 0;
	info[i++] = (u8)n;
	info[i++] = (u8)(6 + l);
	memcpy(info + i, "tls13 ", 6);
	memcpy(info + i + 6, label, l);
	i += 6 + l;
	info[i++] = (u8)clen;
	memcpy(info + i, ctx, clen);
	i += clen;
	info[i++] = 1;			/* one block of HKDF is enough */
	hmac256(secret, 32, info, i, h);
	memcpy(out, h, n);
}

static void log_hash(const struct tls *t, u8 *h)
{
	struct sha s = t->log;		/* the log goes on */

	sha_end(&s, h);
}

static void half_set(struct tls *t, struct half *d, const u8 *secret)
{
	memcpy(d->secret, secret, 32);
	expand(secret, "key", NULL, 0, d->key,
	       t->alg == AEAD_CHACHA20 ? 32 : 16);
	expand(secret, "iv", NULL, 0, d->iv, 12);
	d->seq = 0;
	d->on = 1;
}

static void half_nonce(const struct half *d, u8 *nonce)
{
	int i;

	memcpy(nonce, d->iv, 12);
	for (i = 0; i < 4; i++)
		nonce[11 - i] ^= (u8)(d->seq >> (i * 8));
}

/* ------------------------------------------------------------------ *
 * Records going out
 * ------------------------------------------------------------------ */
static void flush(struct tls *t)
{
	int n;

	if (!t->out_n)
		return;
	n = tcp_send(t->tcp, t->out, t->out_n);
	t->out_n -= (u32)n;
	memmove(t->out, t->out + n, t->out_n);
}

static int put_record(struct tls *t, u8 type, const void *p, u32 n)
{
	u8 *r = t->out + t->out_n, nonce[12];
	u32 len = n;

	if (t->out_n + n + 32 > sizeof(t->out))
		return 0;
	memcpy(r + 5, p, n);
	if (t->wr.on) {
		r[5 + n] = type;
		type = 23;
		len = n + 1 + 16;
	}
	r[0] = type;
	r[1] = 3;
	r[2] = 3;
	put16(r + 3, len);
	if (t->wr.on) {
		half_nonce(&t->wr, nonce);
		aead_seal(t->alg, t->wr.key, nonce, r, 5, r + 5, n + 1);
		t->wr.seq++;
	}
	t->out_n += 5 + len;
	flush(t);
	return 1;
}

static void put_handshake(struct tls *t, u8 *msg, u32 n)
{
	msg[1] = 0;
	put16(msg + 2, n - 4);
	sha_add(&t->log, msg, n);
	put_record(t, 22, msg, n);
}

static void send_hello(struct tls *t)
{
	u8 m[640], *p = m + 4, *ext, *e;
	u32 ip, hl = (u32)strlen(t->host);

	rng_bytes(t->xpriv, 32);
	rng_bytes(t->session, 32);
	m[0] = 1;
	p = put16(p, 0x0303);
	rng_bytes(p, 32);
	p += 32;
	*p++ = 32;
	memcpy(p, t->session, 32);
	p += 32;
	p = put16(p, 4);
	p = put16(p, 0x1303);			/* ChaCha20-Poly1305 */
	p = put16(p, 0x1301);			/* AES-128-GCM */
	*p++ = 1;
	*p++ = 0;
	ext = p;
	p += 2;

	if (!ip_parse(t->host, &ip)) {		/* the name we want */
		p = put16(p, 0);
		p = put16(p, hl + 5);
		p = put16(p, hl + 3);
		*p++ = 0;
		p = put16(p, hl);
		memcpy(p, t->host, hl);
		p += hl;
	}
	p = put16(p, 43); p = put16(p, 3);	/* versions: 1.3 */
	*p++ = 2;
	p = put16(p, 0x0304);
	p = put16(p, 10); p = put16(p, 6);	/* groups */
	p = put16(p, 4);
	p = put16(p, 29);
	p = put16(p, 23);
	p = put16(p, 13); p = put16(p, 14);	/* signatures */
	p = put16(p, 12);
	p = put16(p, 0x0403);
	p = put16(p, 0x0503);
	p = put16(p, 0x0804);
	p = put16(p, 0x0805);
	p = put16(p, 0x0401);			/* in certificates only */
	p = put16(p, 0x0501);
	p = put16(p, 16); p = put16(p, 11);	/* ALPN */
	p = put16(p, 9);
	*p++ = 8;
	memcpy(p, "http/1.1", 8);
	p += 8;

	p = put16(p, 51);			/* a key for each group */
	e = p;
	p += 4;
	p = put16(p, 29);
	p = put16(p, 32);
	x25519(p, t->xpriv, x25519_base);
	p += 32;
	p = put16(p, 23);
	p = put16(p, 65);
	do
		rng_bytes(t->ppriv, 32);
	while (!ec_public(EC_P256, t->ppriv, p));
	p += 65;
	put16(e, (u32)(p - e - 2));
	put16(e + 2, (u32)(p - e - 4));

	put16(ext, (u32)(p - ext - 2));
	put_handshake(t, m, (u32)(p - m));
	t->step = W_HELLO;
}

static void send_finished(struct tls *t)
{
	u8 m[300], k[32], h[32], ap[32];
	static const u8 one = 1;

	/* The keys for data come from the log as it stands now, before
	 * anything of ours is added to it. */
	log_hash(t, h);
	expand(t->master, "s ap traffic", h, 32, ap, 32);
	half_set(t, &t->rd, ap);
	expand(t->master, "c ap traffic", h, 32, ap, 32);

	put_record(t, 20, &one, 1);		/* for old middleboxes */
	half_set(t, &t->wr, t->chs);
	if (t->req_n >= 0) {			/* "I have no certificate" */
		m[0] = 11;
		m[4] = (u8)t->req_n;
		memcpy(m + 5, t->req_ctx, (u32)t->req_n);
		m[5 + t->req_n] = m[6 + t->req_n] = m[7 + t->req_n] = 0;
		put_handshake(t, m, 8 + (u32)t->req_n);
	}
	expand(t->chs, "finished", NULL, 0, k, 32);
	log_hash(t, h);
	m[0] = 20;
	hmac256(k, 32, h, 32, m + 4);
	put_handshake(t, m, 36);
	half_set(t, &t->wr, ap);
	t->step = W_DONE;
}

/* ------------------------------------------------------------------ *
 * The server's messages
 * ------------------------------------------------------------------ */
static int on_hello(struct tls *t, const u8 *p, u32 n)
{
	static const u8 retry[8] = { 0xcf, 0x21, 0xad, 0x74,
				     0xe5, 0x9a, 0x61, 0x11 };
	u8 shared[32], early[32], hs[32], d[32], h[32], zero[32], empty[32];
	u32 i, end, suite, group = 0, klen = 0;
	const u8 *kp = NULL;
	int v13 = 0, ok = 0;

	if (n < 38 || p[34] > 32 || 35u + p[34] + 3 > n)
		return fail(t, NO_SENSE("its hello"));
	if (!memcmp(p + 2, retry, 8))
		return fail(t, "The site wants a key exchange Orvix does "
			       "not have.");
	i = 35u + p[34];
	suite = get16(p + i);
	i += 3;
	if (i + 2 <= n) {
		end = i + 2 + get16(p + i);
		i += 2;
		if (end != n)
			return fail(t, NO_SENSE("its hello's end"));
		while (i + 4 <= end) {
			u32 type = get16(p + i), len = get16(p + i + 2);

			i += 4;
			if (i + len > end)
				return fail(t, NO_SENSE("its hello's parts"));
			if (type == 43 && len == 2)
				v13 = get16(p + i) == 0x0304;
			if (type == 51 && len >= 4) {
				group = get16(p + i);
				klen = get16(p + i + 2);
				kp = p + i + 4;
				if (klen + 4 != len)
					kp = NULL;
			}
			i += len;
		}
	}
	if (!v13)
		return fail(t, "The site only has older encryption than "
			       "Orvix supports (TLS 1.3).");
	if (p[34] != 32 || memcmp(p + 35, t->session, 32))
		return fail(t, NO_SENSE("its session"));
	if (suite != 0x1303 && suite != 0x1301)
		return fail(t, "The site chose a cipher that was not "
			       "offered.");
	t->alg = suite == 0x1303 ? AEAD_CHACHA20 : AEAD_AES128;
	if (kp && group == 29 && klen == 32) {
		u8 or = 0;

		x25519(shared, t->xpriv, kp);
		for (i = 0; i < 32; i++)
			or |= shared[i];
		ok = or != 0;
	} else if (kp && group == 23 && klen == 65) {
		ok = ec_shared(EC_P256, t->ppriv, kp, shared);
	}
	memset(t->xpriv, 0, 32);
	memset(t->ppriv, 0, 32);
	if (!ok)
		return fail(t, "The key exchange with the site failed.");

	memset(zero, 0, 32);
	sha_of(32, NULL, 0, empty);
	hmac256(zero, 32, zero, 32, early);
	expand(early, "derived", empty, 32, d, 32);
	hmac256(d, 32, shared, 32, hs);
	log_hash(t, h);
	expand(hs, "c hs traffic", h, 32, t->chs, 32);
	expand(hs, "s hs traffic", h, 32, d, 32);
	half_set(t, &t->rd, d);
	expand(hs, "derived", empty, 32, d, 32);
	hmac256(d, 32, zero, 32, t->master);
	t->step = W_EXT;
	return 1;
}

static int on_certificate(struct tls *t, const u8 *p, u32 n)
{
	struct der c[12];
	const char *why;
	u32 i, end;
	int k = 0;

	if (n < 4 || p[0] || get24(p + 1) + 4 != n)
		return fail(t, "The site's certificate made no sense.");
	for (i = 4, end = n; i + 3 <= end; ) {
		u32 len = get24(p + i), x;

		i += 3;
		if (i + len + 2 > end)
			return fail(t, "The site's certificate made no "
				       "sense.");
		if (k < 12) {
			c[k].p = p + i;
			c[k++].n = len;
		}
		i += len;
		x = get16(p + i);
		i += 2 + x;
	}
	if (i != end)
		return fail(t, "The site's certificate made no sense.");
	why = x509_verify(c, k, t->host, x509_now(), &t->key);
	if (why)
		return fail(t, why);
	if (t->key.kind == KEY_NONE || t->key.n > sizeof(t->keybuf))
		return fail(t, "The site's key is of a kind Orvix cannot "
			       "check.");
	memcpy(t->keybuf, t->key.p, t->key.n);	/* the message is going */
	t->key.p = t->keybuf;
	t->step = W_VERIFY;
	return 1;
}

/* The certificate says whose key it is. This is the proof that the other
 * end has that key: a signature over this very conversation. */
static int on_verify(struct tls *t, const u8 *p, u32 n, const u8 *log)
{
	static const char what[] = "TLS 1.3, server CertificateVerify";
	u8 m[64 + sizeof(what) + 32], h[48];
	u32 alg, len;
	int ok = 0, hl;

	if (n < 4 || get16(p + 2) + 4 != n)
		return fail(t, "The site could not prove who it is.");
	alg = get16(p);
	len = n - 4;
	p += 4;
	memset(m, ' ', 64);
	memcpy(m + 64, what, sizeof(what));
	memcpy(m + 64 + sizeof(what), log, 32);
	hl = (alg == 0x0503 || alg == 0x0805) ? 48 : 32;
	sha_of(hl, m, sizeof(m), h);
	if (alg == 0x0403 && t->key.kind == KEY_EC256)
		ok = ecdsa_verify(EC_P256, t->key.p, h, hl, p, len);
	else if (alg == 0x0503 && t->key.kind == KEY_EC384)
		ok = ecdsa_verify(EC_P384, t->key.p, h, hl, p, len);
	else if ((alg == 0x0804 || alg == 0x0805) && t->key.kind == KEY_RSA)
		ok = rsa_verify_pss(t->key.p, t->key.n, t->key.e, hl, h, p,
				    len);
	if (!ok)
		return fail(t, "The site could not prove who it is.");
	t->step = W_FINISHED;
	return 1;
}

static int on_message(struct tls *t, const u8 *m, u32 n)
{
	u8 before[32], k[32], want[32];
	const u8 *p = m + 4;
	int type = m[0];

	if (t->step == W_DONE) {
		if (type == 24 && n == 5) {	/* new keys, please */
			u8 s[32];

			expand(t->rd.secret, "traffic upd", NULL, 0, s, 32);
			half_set(t, &t->rd, s);
			if (p[0] == 1) {
				u8 up[5] = { 24, 0, 0, 1, 0 };

				if (!put_record(t, 22, up, 5))
					return fail(t, "The connection got "
						       "stuck.");
				expand(t->wr.secret, "traffic upd", NULL, 0,
				       s, 32);
				half_set(t, &t->wr, s);
			}
		}
		return 1;		/* 4 is a ticket for next time */
	}

	log_hash(t, before);
	sha_add(&t->log, m, n);
	n -= 4;
	if (t->step == W_HELLO && type == 2)
		return on_hello(t, p, n);
	if (t->step == W_EXT && type == 8) {
		t->step = W_CERT_OR_REQ;
		return 1;
	}
	if (t->step == W_CERT_OR_REQ && type == 13 && n > 1 && p[0] < n) {
		t->req_n = p[0];
		memcpy(t->req_ctx, p + 1, p[0]);
		t->step = W_CERT;
		return 1;
	}
	if ((t->step == W_CERT_OR_REQ || t->step == W_CERT) && type == 11)
		return on_certificate(t, p, n);
	if (t->step == W_VERIFY && type == 15)
		return on_verify(t, p, n, before);
	if (t->step == W_FINISHED && type == 20 && n == 32) {
		expand(t->rd.secret, "finished", NULL, 0, k, 32);
		hmac256(k, 32, before, 32, want);
		if (memcmp(want, p, 32))
			return fail(t, "The conversation with the site was "
				       "tampered with.");
		send_finished(t);
		return 1;
	}
	return fail(t, NO_SENSE("a message out of order"));
}

static int on_handshake(struct tls *t, const u8 *p, u32 n)
{
	if (t->hs_n + n > HS_MAX)
		return fail(t, "The site's certificate is too long.");
	memcpy(t->hs + t->hs_n, p, n);
	t->hs_n += n;
	while (t->hs_n >= 4) {
		u32 len = 4 + get24(t->hs + 1);
		int was = t->step;

		if (len > HS_MAX)
			return fail(t, "The site's certificate is too long.");
		if (t->hs_n < len)
			break;
		if (!on_message(t, t->hs, len))
			return 0;
		t->hs_n -= len;
		memmove(t->hs, t->hs + len, t->hs_n);
		/* The keys change here, so nothing sent under the old
		 * ones may run on past it. */
		if (t->hs_n && (was == W_HELLO || was == W_FINISHED))
			return fail(t, NO_SENSE("a message run on"));
	}
	return 1;
}

static int on_alert(struct tls *t, const u8 *p, u32 n)
{
	char b[96];

	if (n != 2)
		return fail(t, NO_SENSE("an alert"));
	if (p[1] == 0) {			/* close_notify */
		t->goodbye = 1;
		return 1;
	}
	if (p[1] == 70)
		return fail(t, "The site only has older encryption than "
			       "Orvix supports (TLS 1.3).");
	if (p[1] == 40 || p[1] == 71)
		return fail(t, "The site and Orvix have no encryption in "
			       "common.");
	if (p[1] == 112)
		return fail(t, "The server there does not know this site.");
	snprintf(b, sizeof(b), "The site refused the connection (alert %d).",
		 p[1]);
	return fail(t, b);
}

/* One record, if a whole one is here. */
static int step(struct tls *t)
{
	u8 *r = t->rec, type, nonce[12];
	u32 len, need;
	int n;

	if (t->app_n)
		return 0;			/* the last is still being read */
	need = t->rec_n < 5 ? 5 : 5 + get16(r + 3);
	if (need > sizeof(t->rec))
		return fail(t, NO_SENSE("a record's length"));
	n = tcp_recv(t->tcp, r + t->rec_n, need - t->rec_n);
	t->rec_n += (u32)n;
	if (t->rec_n < need)
		return 0;
	if (need == 5) {
		if (r[0] < 20 || r[0] > 23 || r[1] != 3)
			return fail(t, "This is not a secure site.");
		if (get16(r + 3))
			return 1;
	}
	t->rec_n = 0;
	len = need - 5;
	type = r[0];

	if (type == 20)				/* a leftover from TLS 1.2 */
		return t->step == W_DONE ?
			fail(t, NO_SENSE("a late change of cipher")) : 1;
	if (t->rd.on) {
		if (type != 23 || len < 17)
			return fail(t, NO_SENSE("an open record"));
		len -= 16;
		half_nonce(&t->rd, nonce);
		if (!aead_open(t->alg, t->rd.key, nonce, r, 5, r + 5, len))
			return fail(t, "The conversation with the site was "
				       "tampered with.");
		t->rd.seq++;
		while (len && !r[5 + len - 1])	/* padding */
			len--;
		if (!len)
			return fail(t, NO_SENSE("an empty record"));
		type = r[5 + --len];
	} else if (type == 23) {
		return fail(t, NO_SENSE("an early record"));
	}
	if (type == 21)
		return on_alert(t, r + 5, len);
	if (type == 22)
		return on_handshake(t, r + 5, len);
	if (type == 23 && t->step == W_DONE) {
		t->app_at = 5;
		t->app_n = len;
		return 1;
	}
	return fail(t, NO_SENSE("a kind of record"));
}

/* ------------------------------------------------------------------ *
 * Outside
 * ------------------------------------------------------------------ */
struct tls *tls_open(int tcp, const char *host)
{
	struct tls *t = kcalloc(1, sizeof(*t));

	if (!t)
		return NULL;
	t->hs = kmalloc(HS_MAX);
	if (!t->hs) {
		kfree(t);
		return NULL;
	}
	t->tcp = tcp;
	t->req_n = -1;
	strzcpy(t->host, host, sizeof(t->host));
	sha_init(&t->log, 32);
	return t;
}

int tls_poll(struct tls *t)
{
	if (t->step == W_TCP && tcp_state(t->tcp) == TCP_OPEN)
		send_hello(t);
	if (t->step != W_TCP && t->step != W_FAILED) {
		flush(t);
		while (!t->goodbye && step(t))
			;
	}
	if (t->step < W_DONE && t->step != W_TCP &&
	    (tcp_eof(t->tcp) || t->goodbye))
		fail(t, tcp_error(t->tcp) ? tcp_error(t->tcp) :
		     "The site hung up before the connection was secure.");
	return t->step == W_FAILED ? TLS_FAILED
	     : t->step == W_DONE ? TLS_READY : TLS_BUSY;
}

int tls_send(struct tls *t, const void *p, u32 n)
{
	if (t->step != W_DONE)
		return 0;
	flush(t);
	if (t->out_n)
		return 0;
	if (n > 4096)
		n = 4096;
	return put_record(t, 23, p, n) ? (int)n : 0;
}

int tls_recv(struct tls *t, void *p, u32 n)
{
	if (tls_poll(t) != TLS_READY && !t->app_n)
		return 0;
	if (n > t->app_n)
		n = t->app_n;
	memcpy(p, t->rec + t->app_at, n);
	t->app_at += n;
	t->app_n -= n;
	return (int)n;
}

int tls_eof(struct tls *t) { return t->goodbye && !t->app_n; }
const char *tls_error(struct tls *t) { return t->error; }

const char *tls_cipher(struct tls *t)
{
	return t->alg == AEAD_CHACHA20 ? "ChaCha20-Poly1305" : "AES-128-GCM";
}

void tls_close(struct tls *t)
{
	static const u8 bye[2] = { 1, 0 };

	if (!t)
		return;
	if (t->step == W_DONE)
		put_record(t, 21, bye, 2);
	kfree(t->hs);
	memset(t, 0, sizeof(*t));		/* the keys are in there */
	kfree(t);
}
