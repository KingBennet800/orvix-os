/* Orvix OS - the cryptography TLS 1.3 needs, and nothing else
 *
 * SHA-256 and SHA-384, HMAC, ChaCha20-Poly1305, AES-128-GCM, X25519,
 * P-256, P-384 and RSA signature checking. tools/crypto-test.py runs all
 * of it against OpenSSL.
 *
 * It is written to be read, not to be fast, and it does not defend
 * against somebody timing it: Orvix has one user and one thread, and the
 * only secrets here live as long as one connection.
 */
#include "net.h"

static u32 be32(const u8 *p)
{
	return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}
static void put_be32(u8 *p, u32 v)
{
	p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16);
	p[2] = (u8)(v >> 8);  p[3] = (u8)v;
}
static u32 le32(const u8 *p)
{
	return ((u32)p[3] << 24) | ((u32)p[2] << 16) | ((u32)p[1] << 8) | p[0];
}
static void put_le32(u8 *p, u32 v)
{
	p[0] = (u8)v;         p[1] = (u8)(v >> 8);
	p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24);
}

/* ------------------------------------------------------------------ *
 * SHA-2
 *
 * One table serves both: the SHA-256 constants are the top halves of the
 * first 64 of the SHA-512 ones. SHA-384 is SHA-512 cut short.
 * ------------------------------------------------------------------ */
static const u64 K[80] = {
	0x428a2f98d728ae22ull, 0x7137449123ef65cdull, 0xb5c0fbcfec4d3b2full,
	0xe9b5dba58189dbbcull, 0x3956c25bf348b538ull, 0x59f111f1b605d019ull,
	0x923f82a4af194f9bull, 0xab1c5ed5da6d8118ull, 0xd807aa98a3030242ull,
	0x12835b0145706fbeull, 0x243185be4ee4b28cull, 0x550c7dc3d5ffb4e2ull,
	0x72be5d74f27b896full, 0x80deb1fe3b1696b1ull, 0x9bdc06a725c71235ull,
	0xc19bf174cf692694ull, 0xe49b69c19ef14ad2ull, 0xefbe4786384f25e3ull,
	0x0fc19dc68b8cd5b5ull, 0x240ca1cc77ac9c65ull, 0x2de92c6f592b0275ull,
	0x4a7484aa6ea6e483ull, 0x5cb0a9dcbd41fbd4ull, 0x76f988da831153b5ull,
	0x983e5152ee66dfabull, 0xa831c66d2db43210ull, 0xb00327c898fb213full,
	0xbf597fc7beef0ee4ull, 0xc6e00bf33da88fc2ull, 0xd5a79147930aa725ull,
	0x06ca6351e003826full, 0x142929670a0e6e70ull, 0x27b70a8546d22ffcull,
	0x2e1b21385c26c926ull, 0x4d2c6dfc5ac42aedull, 0x53380d139d95b3dfull,
	0x650a73548baf63deull, 0x766a0abb3c77b2a8ull, 0x81c2c92e47edaee6ull,
	0x92722c851482353bull, 0xa2bfe8a14cf10364ull, 0xa81a664bbc423001ull,
	0xc24b8b70d0f89791ull, 0xc76c51a30654be30ull, 0xd192e819d6ef5218ull,
	0xd69906245565a910ull, 0xf40e35855771202aull, 0x106aa07032bbd1b8ull,
	0x19a4c116b8d2d0c8ull, 0x1e376c085141ab53ull, 0x2748774cdf8eeb99ull,
	0x34b0bcb5e19b48a8ull, 0x391c0cb3c5c95a63ull, 0x4ed8aa4ae3418acbull,
	0x5b9cca4f7763e373ull, 0x682e6ff3d6b2b8a3ull, 0x748f82ee5defb2fcull,
	0x78a5636f43172f60ull, 0x84c87814a1f0ab72ull, 0x8cc702081a6439ecull,
	0x90befffa23631e28ull, 0xa4506cebde82bde9ull, 0xbef9a3f7b2c67915ull,
	0xc67178f2e372532bull, 0xca273eceea26619cull, 0xd186b8c721c0c207ull,
	0xeada7dd6cde0eb1eull, 0xf57d4f7fee6ed178ull, 0x06f067aa72176fbaull,
	0x0a637dc5a2c898a6ull, 0x113f9804bef90daeull, 0x1b710b35131c471bull,
	0x28db77f523047d84ull, 0x32caab7b40c72493ull, 0x3c9ebe0a15c9bebcull,
	0x431d67c49c100d4cull, 0x4cc5d4becb3e42b6ull, 0x597f299cfc657e2aull,
	0x5fcb6fab3ad6faecull, 0x6c44198c4a475817ull,
};

#define ROR32(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
#define ROR64(x, n) (((x) >> (n)) | ((x) << (64 - (n))))

static void sha256_block(u32 *h, const u8 *p)
{
	u32 w[64], s[8], t1, t2;
	int i;

	for (i = 0; i < 16; i++)
		w[i] = be32(p + i * 4);
	for (; i < 64; i++) {
		u32 a = w[i - 15], b = w[i - 2];

		w[i] = w[i - 16] + w[i - 7] +
		       (ROR32(a, 7) ^ ROR32(a, 18) ^ (a >> 3)) +
		       (ROR32(b, 17) ^ ROR32(b, 19) ^ (b >> 10));
	}
	memcpy(s, h, sizeof(s));
	for (i = 0; i < 64; i++) {
		t1 = s[7] + (ROR32(s[4], 6) ^ ROR32(s[4], 11) ^
			     ROR32(s[4], 25)) +
		     ((s[4] & s[5]) ^ (~s[4] & s[6])) + (u32)(K[i] >> 32) +
		     w[i];
		t2 = (ROR32(s[0], 2) ^ ROR32(s[0], 13) ^ ROR32(s[0], 22)) +
		     ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
		s[7] = s[6]; s[6] = s[5]; s[5] = s[4]; s[4] = s[3] + t1;
		s[3] = s[2]; s[2] = s[1]; s[1] = s[0]; s[0] = t1 + t2;
	}
	for (i = 0; i < 8; i++)
		h[i] += s[i];
}

static void sha512_block(u64 *h, const u8 *p)
{
	u64 w[80], s[8], t1, t2;
	int i;

	for (i = 0; i < 16; i++)
		w[i] = ((u64)be32(p + i * 8) << 32) | be32(p + i * 8 + 4);
	for (; i < 80; i++) {
		u64 a = w[i - 15], b = w[i - 2];

		w[i] = w[i - 16] + w[i - 7] +
		       (ROR64(a, 1) ^ ROR64(a, 8) ^ (a >> 7)) +
		       (ROR64(b, 19) ^ ROR64(b, 61) ^ (b >> 6));
	}
	memcpy(s, h, sizeof(s));
	for (i = 0; i < 80; i++) {
		t1 = s[7] + (ROR64(s[4], 14) ^ ROR64(s[4], 18) ^
			     ROR64(s[4], 41)) +
		     ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i];
		t2 = (ROR64(s[0], 28) ^ ROR64(s[0], 34) ^ ROR64(s[0], 39)) +
		     ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
		s[7] = s[6]; s[6] = s[5]; s[5] = s[4]; s[4] = s[3] + t1;
		s[3] = s[2]; s[2] = s[1]; s[1] = s[0]; s[0] = t1 + t2;
	}
	for (i = 0; i < 8; i++)
		h[i] += s[i];
}

void sha_init(struct sha *s, int len)
{
	static const u32 h256[8] = {
		0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
		0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
	};
	static const u64 h384[8] = {
		0xcbbb9d5dc1059ed8ull, 0x629a292a367cd507ull,
		0x9159015a3070dd17ull, 0x152fecd8f70e5939ull,
		0x67332667ffc00b31ull, 0x8eb44a8768581511ull,
		0xdb0c2e0d64f98fa7ull, 0x47b5481dbefa4fa4ull
	};

	static const u64 h512[8] = {
		0x6a09e667f3bcc908ull, 0xbb67ae8584caa73bull,
		0x3c6ef372fe94f82bull, 0xa54ff53a5f1d36f1ull,
		0x510e527fade682d1ull, 0x9b05688c2b3e6c1full,
		0x1f83d9abfb41bd6bull, 0x5be0cd19137e2179ull
	};

	memset(s, 0, sizeof(*s));
	s->len = len;
	memcpy(s->h32, h256, sizeof(h256));
	memcpy(s->h64, len == 64 ? h512 : h384, sizeof(h384));
}

void sha_add(struct sha *s, const void *data, u32 n)
{
	const u8 *p = data;
	u32 block = s->len == 32 ? 64 : 128;

	s->total += n;
	while (n) {
		u32 k = block - s->n;

		if (k > n)
			k = n;
		memcpy(s->buf + s->n, p, k);
		s->n += k;
		p += k;
		n -= k;
		if (s->n == block) {
			if (block == 64)
				sha256_block(s->h32, s->buf);
			else
				sha512_block(s->h64, s->buf);
			s->n = 0;
		}
	}
}

void sha_end(struct sha *s, u8 *out)
{
	u32 block = s->len == 32 ? 64 : 128;
	u32 lenat = block / 8 * 7;	/* the length takes an eighth */
	u64 bits = s->total * 8;
	u8 b = 0x80;
	int i;

	sha_add(s, &b, 1);
	b = 0;
	while (s->n != lenat)
		sha_add(s, &b, 1);
	{
		u8 l[16];

		memset(l, 0, 8);	/* SHA-512 has room for more */
		put_be32(l + 8, (u32)(bits >> 32));
		put_be32(l + 12, (u32)bits);
		sha_add(s, l + 16 - block / 8, block / 8);
	}
	for (i = 0; i < s->len / 4; i++)
		put_be32(out + i * 4, s->len == 32 ? s->h32[i]
			 : (u32)(s->h64[i / 2] >> ((i & 1) ? 0 : 32)));
}

void sha_of(int len, const void *p, u32 n, u8 *out)
{
	struct sha s;

	sha_init(&s, len);
	sha_add(&s, p, n);
	sha_end(&s, out);
}

void hmac256(const u8 *key, u32 klen, const void *msg, u32 mlen, u8 *out)
{
	struct sha s;
	u8 k[64], inner[32];
	int i;

	memset(k, 0, sizeof(k));
	if (klen > 64)
		sha_of(32, key, klen, k);
	else
		memcpy(k, key, klen);
	for (i = 0; i < 64; i++)
		k[i] ^= 0x36;
	sha_init(&s, 32);
	sha_add(&s, k, 64);
	sha_add(&s, msg, mlen);
	sha_end(&s, inner);
	for (i = 0; i < 64; i++)
		k[i] ^= 0x36 ^ 0x5c;
	sha_init(&s, 32);
	sha_add(&s, k, 64);
	sha_add(&s, inner, 32);
	sha_end(&s, out);
}

/* ------------------------------------------------------------------ *
 * ChaCha20-Poly1305 (RFC 8439)
 * ------------------------------------------------------------------ */
#define ROL32(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define QR(a, b, c, d) \
	a += b; d = ROL32(d ^ a, 16); c += d; b = ROL32(b ^ c, 12); \
	a += b; d = ROL32(d ^ a, 8);  c += d; b = ROL32(b ^ c, 7)

static void chacha_block(const u8 *key, const u8 *nonce, u32 counter, u8 *out)
{
	u32 s[16], x[16];
	int i;

	s[0] = 0x61707865; s[1] = 0x3320646e;
	s[2] = 0x79622d32; s[3] = 0x6b206574;
	for (i = 0; i < 8; i++)
		s[4 + i] = le32(key + i * 4);
	s[12] = counter;
	for (i = 0; i < 3; i++)
		s[13 + i] = le32(nonce + i * 4);
	memcpy(x, s, sizeof(x));
	for (i = 0; i < 10; i++) {
		QR(x[0], x[4], x[8], x[12]);  QR(x[1], x[5], x[9], x[13]);
		QR(x[2], x[6], x[10], x[14]); QR(x[3], x[7], x[11], x[15]);
		QR(x[0], x[5], x[10], x[15]); QR(x[1], x[6], x[11], x[12]);
		QR(x[2], x[7], x[8], x[13]);  QR(x[3], x[4], x[9], x[14]);
	}
	for (i = 0; i < 16; i++)
		put_le32(out + i * 4, x[i] + s[i]);
}

static void chacha_xor(const u8 *key, const u8 *nonce, u8 *p, u32 n)
{
	u8 b[64];
	u32 counter = 1, i, k;

	while (n) {
		chacha_block(key, nonce, counter++, b);
		k = n < 64 ? n : 64;
		for (i = 0; i < k; i++)
			p[i] ^= b[i];
		p += k;
		n -= k;
	}
}

struct poly { u32 r[5], h[5], pad[4]; };

/* One 16-byte block, short ones padded with zeros first: that is how the
 * AEAD construction feeds it, so there is no partial-block case. */
static void poly_block(struct poly *s, const u8 *m)
{
	u32 *h = s->h, *r = s->r, c;
	u64 d[5];
	int i, j;

	h[0] += le32(m) & 0x3ffffff;
	h[1] += (le32(m + 3) >> 2) & 0x3ffffff;
	h[2] += (le32(m + 6) >> 4) & 0x3ffffff;
	h[3] += (le32(m + 9) >> 6) & 0x3ffffff;
	h[4] += (le32(m + 12) >> 8) | (1u << 24);
	for (i = 0; i < 5; i++) {
		d[i] = 0;
		for (j = 0; j < 5; j++)
			d[i] += (u64)h[j] * (j <= i ? r[i - j]
						    : r[5 + i - j] * 5);
	}
	c = 0;
	for (i = 0; i < 5; i++) {
		d[i] += c;
		c = (u32)(d[i] >> 26);
		h[i] = (u32)d[i] & 0x3ffffff;
	}
	h[0] += c * 5;
	h[1] += h[0] >> 26;
	h[0] &= 0x3ffffff;
}

static void poly_add(struct poly *s, const u8 *p, u32 n)
{
	u8 b[16];

	for (; n >= 16; p += 16, n -= 16)
		poly_block(s, p);
	if (n) {
		memset(b, 0, 16);
		memcpy(b, p, n);
		poly_block(s, b);
	}
}

static void poly_end(struct poly *s, u8 *tag)
{
	u32 *h = s->h, g[5], w[4], c, mask;
	u64 f;
	int i;

	for (c = 0, i = 0; i < 5; i++) {
		h[i] += c;
		c = h[i] >> 26;
		h[i] &= 0x3ffffff;
	}
	h[0] += c * 5;
	h[1] += h[0] >> 26;
	h[0] &= 0x3ffffff;

	/* h - (2^130 - 5), kept if it did not go negative */
	for (c = 5, i = 0; i < 5; i++) {
		g[i] = h[i] + c;
		c = g[i] >> 26;
		g[i] &= 0x3ffffff;
	}
	mask = 0u - c;
	for (i = 0; i < 5; i++)
		h[i] = (h[i] & ~mask) | (g[i] & mask);

	w[0] = h[0] | (h[1] << 26);
	w[1] = (h[1] >> 6) | (h[2] << 20);
	w[2] = (h[2] >> 12) | (h[3] << 14);
	w[3] = (h[3] >> 18) | (h[4] << 8);
	for (f = 0, i = 0; i < 4; i++) {
		f += (u64)w[i] + s->pad[i];
		put_le32(tag + i * 4, (u32)f);
		f >>= 32;
	}
}

static void chacha_tag(const u8 *key, const u8 *nonce, const u8 *aad, u32 alen,
		       const u8 *data, u32 n, u8 *tag)
{
	struct poly s;
	u8 k[64], l[16];
	int i;

	chacha_block(key, nonce, 0, k);
	memset(&s, 0, sizeof(s));
	s.r[0] = le32(k) & 0x3ffffff;
	s.r[1] = (le32(k + 3) >> 2) & 0x3ffff03;
	s.r[2] = (le32(k + 6) >> 4) & 0x3ffc0ff;
	s.r[3] = (le32(k + 9) >> 6) & 0x3f03fff;
	s.r[4] = (le32(k + 12) >> 8) & 0x00fffff;
	for (i = 0; i < 4; i++)
		s.pad[i] = le32(k + 16 + i * 4);
	poly_add(&s, aad, alen);
	poly_add(&s, data, n);
	memset(l, 0, sizeof(l));
	put_le32(l, alen);
	put_le32(l + 8, n);
	poly_add(&s, l, 16);
	poly_end(&s, tag);
}

/* ------------------------------------------------------------------ *
 * AES-128-GCM. Only ever encrypts: that is all counter mode needs.
 * ------------------------------------------------------------------ */
static u8 sbox[256];

static u8 xtime(u8 x) { return (u8)((x << 1) ^ ((x >> 7) * 0x1b)); }

static void sbox_init(void)
{
	u8 p = 1, q = 1;

	/* p runs through every non-zero byte while q is its inverse. */
	do {
		u8 x;

		p = (u8)(p ^ xtime(p));
		q ^= (u8)(q << 1);
		q ^= (u8)(q << 2);
		q ^= (u8)(q << 4);
		if (q & 0x80)
			q ^= 0x09;
		x = (u8)(q ^ ((q << 1) | (q >> 7)) ^ ((q << 2) | (q >> 6)) ^
			 ((q << 3) | (q >> 5)) ^ ((q << 4) | (q >> 4)));
		sbox[p] = x ^ 0x63;
	} while (p != 1);
	sbox[0] = 0x63;
}

struct gcm { u8 rk[176]; u64 hh[16], hl[16]; };

static void aes_block(const u8 *rk, const u8 *in, u8 *out)
{
	u8 s[16], t[16];
	int r, i;

	for (i = 0; i < 16; i++)
		s[i] = in[i] ^ rk[i];
	for (r = 1; r <= 10; r++) {
		for (i = 0; i < 16; i++)	/* SubBytes and ShiftRows */
			t[i] = sbox[s[(i + (i & 3) * 4) & 15]];
		for (i = 0; i < 16; i += 4) {
			u8 *c = t + i, all = c[0] ^ c[1] ^ c[2] ^ c[3];
			u8 first = c[0];

			if (r < 10) {
				c[0] ^= all ^ xtime(c[0] ^ c[1]);
				c[1] ^= all ^ xtime(c[1] ^ c[2]);
				c[2] ^= all ^ xtime(c[2] ^ c[3]);
				c[3] ^= all ^ xtime(c[3] ^ first);
			}
		}
		for (i = 0; i < 16; i++)
			s[i] = t[i] ^ rk[r * 16 + i];
	}
	memcpy(out, s, 16);
}

static void gcm_init(struct gcm *g, const u8 *key)
{
	u8 h[16], rc = 1;
	u64 vh, vl;
	int i, j;

	if (!sbox[0])
		sbox_init();
	memcpy(g->rk, key, 16);
	for (i = 16; i < 176; i += 4) {
		u8 t[4], c;

		memcpy(t, g->rk + i - 4, 4);
		if (!(i & 15)) {
			c = t[0];
			t[0] = sbox[t[1]] ^ rc;
			t[1] = sbox[t[2]];
			t[2] = sbox[t[3]];
			t[3] = sbox[c];
			rc = xtime(rc);
		}
		for (j = 0; j < 4; j++)
			g->rk[i + j] = g->rk[i - 16 + j] ^ t[j];
	}

	memset(h, 0, 16);
	aes_block(g->rk, h, h);
	vh = ((u64)be32(h) << 32) | be32(h + 4);
	vl = ((u64)be32(h + 8) << 32) | be32(h + 12);
	g->hh[0] = g->hl[0] = 0;
	g->hh[8] = vh;
	g->hl[8] = vl;
	for (i = 4; i > 0; i >>= 1) {
		u64 carry = (vl & 1) ? 0xe100000000000000ull : 0;

		vl = (vh << 63) | (vl >> 1);
		vh = (vh >> 1) ^ carry;
		g->hh[i] = vh;
		g->hl[i] = vl;
	}
	for (i = 2; i < 16; i *= 2)
		for (j = 1; j < i; j++) {
			g->hh[i + j] = g->hh[i] ^ g->hh[j];
			g->hl[i + j] = g->hl[i] ^ g->hl[j];
		}
}

/* x = x * H, four bits at a time. */
static void gcm_mul(const struct gcm *g, u8 *x)
{
	static const u16 rem4[16] = {
		0x0000, 0x1c20, 0x3840, 0x2460, 0x7080, 0x6ca0, 0x48c0, 0x54e0,
		0xe100, 0xfd20, 0xd940, 0xc560, 0x9180, 0x8da0, 0xa9c0, 0xb5e0
	};
	u64 zh = 0, zl = 0;
	int i;

	for (i = 31; i >= 0; i--) {
		u8 nib = (i & 1) ? (x[i / 2] & 15) : (x[i / 2] >> 4);

		if (i != 31) {
			u8 r = (u8)(zl & 15);

			zl = (zh << 60) | (zl >> 4);
			zh = (zh >> 4) ^ ((u64)rem4[r] << 48);
		}
		zh ^= g->hh[nib];
		zl ^= g->hl[nib];
	}
	put_be32(x, (u32)(zh >> 32));
	put_be32(x + 4, (u32)zh);
	put_be32(x + 8, (u32)(zl >> 32));
	put_be32(x + 12, (u32)zl);
}

static void gcm_hash(const struct gcm *g, u8 *x, const u8 *p, u32 n)
{
	u32 i, k;

	while (n) {
		k = n < 16 ? n : 16;
		for (i = 0; i < k; i++)
			x[i] ^= p[i];
		gcm_mul(g, x);
		p += k;
		n -= k;
	}
}

static void gcm_xor(const struct gcm *g, const u8 *nonce, u8 *p, u32 n)
{
	u8 ctr[16], b[16];
	u32 c = 2, i, k;

	memcpy(ctr, nonce, 12);
	while (n) {
		put_be32(ctr + 12, c++);
		aes_block(g->rk, ctr, b);
		k = n < 16 ? n : 16;
		for (i = 0; i < k; i++)
			p[i] ^= b[i];
		p += k;
		n -= k;
	}
}

static void gcm_tag(const struct gcm *g, const u8 *nonce, const u8 *aad,
		    u32 alen, const u8 *data, u32 n, u8 *tag)
{
	u8 x[16], l[16], ctr[16];
	int i;

	memset(x, 0, 16);
	gcm_hash(g, x, aad, alen);
	gcm_hash(g, x, data, n);
	memset(l, 0, 16);
	put_be32(l + 4, alen * 8);
	put_be32(l + 12, n * 8);
	gcm_hash(g, x, l, 16);
	memcpy(ctr, nonce, 12);
	put_be32(ctr + 12, 1);
	aes_block(g->rk, ctr, tag);
	for (i = 0; i < 16; i++)
		tag[i] ^= x[i];
}

void aead_seal(int alg, const u8 *key, const u8 *nonce, const u8 *aad,
	       u32 alen, u8 *data, u32 n)
{
	if (alg == AEAD_CHACHA20) {
		chacha_xor(key, nonce, data, n);
		chacha_tag(key, nonce, aad, alen, data, n, data + n);
	} else {
		struct gcm g;

		gcm_init(&g, key);
		gcm_xor(&g, nonce, data, n);
		gcm_tag(&g, nonce, aad, alen, data, n, data + n);
	}
}

int aead_open(int alg, const u8 *key, const u8 *nonce, const u8 *aad,
	      u32 alen, u8 *data, u32 n)
{
	struct gcm g;
	u8 tag[16], bad = 0;
	int i;

	if (alg == AEAD_CHACHA20) {
		chacha_tag(key, nonce, aad, alen, data, n, tag);
	} else {
		gcm_init(&g, key);
		gcm_tag(&g, nonce, aad, alen, data, n, tag);
	}
	for (i = 0; i < 16; i++)
		bad |= tag[i] ^ data[n + (u32)i];
	if (bad)
		return 0;
	if (alg == AEAD_CHACHA20)
		chacha_xor(key, nonce, data, n);
	else
		gcm_xor(&g, nonce, data, n);
	return 1;
}

/* ------------------------------------------------------------------ *
 * Arithmetic modulo a big odd number, in Montgomery form
 *
 * Everything below is built on this one thing: RSA is a power modulo n,
 * and the curves are points whose coordinates are numbers modulo p.
 * Numbers are little-endian arrays of 32-bit words.
 * ------------------------------------------------------------------ */
#define WMAX 128			/* RSA-4096 */

struct mod {
	int n;				/* words */
	u32 inv;			/* -1/m modulo 2^32 */
	u32 m[WMAX];
	u32 rr[WMAX];			/* R^2, to get into the form */
};

static int big_cmp(const u32 *a, const u32 *b, int n)
{
	while (n-- > 0)
		if (a[n] != b[n])
			return a[n] > b[n] ? 1 : -1;
	return 0;
}

static u32 big_sub(u32 *r, const u32 *a, const u32 *b, int n)
{
	u64 c = 0;
	int i;

	for (i = 0; i < n; i++) {
		c = (u64)a[i] - b[i] - c;
		r[i] = (u32)c;
		c = (c >> 32) & 1;
	}
	return (u32)c;
}

static u32 big_add(u32 *r, const u32 *a, const u32 *b, int n)
{
	u64 c = 0;
	int i;

	for (i = 0; i < n; i++) {
		c += (u64)a[i] + b[i];
		r[i] = (u32)c;
		c >>= 32;
	}
	return (u32)c;
}

static int big_zero(const u32 *a, int n)
{
	while (n-- > 0)
		if (a[n])
			return 0;
	return 1;
}

static void big_from(u32 *r, int n, const u8 *p, u32 len)
{
	u32 i;

	memset(r, 0, (u32)n * 4);
	for (i = 0; i < len && i < (u32)n * 4; i++)
		r[i / 4] |= (u32)p[len - 1 - i] << ((i & 3) * 8);
}

static void big_to(u8 *p, u32 len, const u32 *a)
{
	u32 i;

	for (i = 0; i < len; i++)
		p[len - 1 - i] = (u8)(a[i / 4] >> ((i & 3) * 8));
}

static void mod_add(const struct mod *m, u32 *r, const u32 *a, const u32 *b)
{
	if (big_add(r, a, b, m->n) || big_cmp(r, m->m, m->n) >= 0)
		big_sub(r, r, m->m, m->n);
}

static void mod_sub(const struct mod *m, u32 *r, const u32 *a, const u32 *b)
{
	if (big_sub(r, a, b, m->n))
		big_add(r, r, m->m, m->n);
}

/* r = a * b / R mod m */
static void mod_mul(const struct mod *m, u32 *r, const u32 *a, const u32 *b)
{
	u32 t[WMAX + 2];
	int n = m->n, i, j;

	memset(t, 0, (u32)(n + 2) * 4);
	for (i = 0; i < n; i++) {
		u64 c = 0;
		u32 q;

		for (j = 0; j < n; j++) {
			c += (u64)a[j] * b[i] + t[j];
			t[j] = (u32)c;
			c >>= 32;
		}
		c += t[n];
		t[n] = (u32)c;
		t[n + 1] = (u32)(c >> 32);

		q = t[0] * m->inv;
		c = ((u64)q * m->m[0] + t[0]) >> 32;
		for (j = 1; j < n; j++) {
			c += (u64)q * m->m[j] + t[j];
			t[j - 1] = (u32)c;
			c >>= 32;
		}
		c += t[n];
		t[n - 1] = (u32)c;
		t[n] = t[n + 1] + (u32)(c >> 32);
	}
	if (t[n] || big_cmp(t, m->m, n) >= 0)
		big_sub(r, t, m->m, n);
	else
		memcpy(r, t, (u32)n * 4);
}

static void mod_init(struct mod *m, int n)
{
	u32 x = 1;
	int i;

	m->n = n;
	for (i = 0; i < 5; i++)			/* Newton, for 1/m[0] */
		x *= 2 - m->m[0] * x;
	m->inv = 0u - x;

	memset(m->rr, 0, sizeof(m->rr));
	m->rr[0] = 1;
	for (i = 0; i < n * 64; i++)
		mod_add(m, m->rr, m->rr, m->rr);
}

/* a and r in Montgomery form, e an ordinary number of en words. */
static void mod_pow(const struct mod *m, u32 *r, const u32 *a, const u32 *e,
		    int en)
{
	u32 x[WMAX], one[WMAX];
	int i;

	memset(one, 0, sizeof(one));
	one[0] = 1;
	mod_mul(m, x, one, m->rr);
	for (i = en * 32 - 1; i >= 0; i--) {
		mod_mul(m, x, x, x);
		if ((e[i / 32] >> (i & 31)) & 1)
			mod_mul(m, x, x, a);
	}
	memcpy(r, x, (u32)m->n * 4);
}

static void mod_leave(const struct mod *m, u32 *r, const u32 *a)
{
	u32 one[WMAX];

	memset(one, 0, sizeof(one));
	one[0] = 1;
	mod_mul(m, r, a, one);
}

/* 1/a, by Fermat: only for a prime modulus. */
static void mod_inverse(const struct mod *m, u32 *r, const u32 *a)
{
	u32 e[WMAX], two[WMAX];

	memset(two, 0, sizeof(two));
	two[0] = 2;
	big_sub(e, m->m, two, m->n);
	mod_pow(m, r, a, e, m->n);
}

/* ------------------------------------------------------------------ *
 * X25519 (RFC 7748)
 * ------------------------------------------------------------------ */
const u8 x25519_base[32] = { 9 };

void x25519(u8 out[32], const u8 scalar[32], const u8 point[32])
{
	static struct mod m;
	u32 x1[8], x2[8], z2[8], x3[8], z3[8], a24[8];
	u32 a[8], b[8], c[8], d[8], e[8], aa[8], bb[8], t[8];
	u8 k[32], p[32], be[32];
	int i, j;

	if (!m.n) {
		memset(m.m, 0, sizeof(m.m));
		for (i = 0; i < 8; i++)
			m.m[i] = 0xffffffffu;
		m.m[0] = 0xffffffedu;
		m.m[7] = 0x7fffffffu;
		mod_init(&m, 8);
	}
	memcpy(k, scalar, 32);
	k[0] &= 248;
	k[31] = (u8)((k[31] & 127) | 64);
	memcpy(p, point, 32);
	p[31] &= 127;
	for (i = 0; i < 32; i++)
		be[i] = p[31 - i];
	big_from(x1, 8, be, 32);
	if (big_cmp(x1, m.m, 8) >= 0)
		big_sub(x1, x1, m.m, 8);
	mod_mul(&m, x1, x1, m.rr);

	memset(t, 0, sizeof(t));
	t[0] = 121665;
	mod_mul(&m, a24, t, m.rr);
	t[0] = 1;
	mod_mul(&m, x2, t, m.rr);
	memcpy(z3, x2, 32);
	memset(z2, 0, 32);
	memcpy(x3, x1, 32);

	for (i = 254; i >= 0; i--) {
		u32 *px2 = x2, *pz2 = z2, *px3 = x3, *pz3 = z3;

		j = (k[i / 8] >> (i & 7)) & 1;
		if (j) {
			px2 = x3; pz2 = z3; px3 = x2; pz3 = z2;
		}
		mod_add(&m, a, px2, pz2);
		mod_sub(&m, b, px2, pz2);
		mod_add(&m, c, px3, pz3);
		mod_sub(&m, d, px3, pz3);
		mod_mul(&m, d, d, a);
		mod_mul(&m, c, c, b);
		mod_mul(&m, aa, a, a);
		mod_mul(&m, bb, b, b);
		mod_add(&m, t, d, c);
		mod_mul(&m, px3, t, t);
		mod_sub(&m, t, d, c);
		mod_mul(&m, t, t, t);
		mod_mul(&m, pz3, t, x1);
		mod_mul(&m, px2, aa, bb);
		mod_sub(&m, e, aa, bb);
		mod_mul(&m, t, a24, e);
		mod_add(&m, t, t, aa);
		mod_mul(&m, pz2, e, t);
	}
	mod_inverse(&m, z2, z2);
	mod_mul(&m, x2, x2, z2);
	mod_leave(&m, x2, x2);
	big_to(be, 32, x2);
	for (i = 0; i < 32; i++)
		out[i] = be[31 - i];
}

/* ------------------------------------------------------------------ *
 * P-256 and P-384
 * ------------------------------------------------------------------ */
#define EW 12				/* words in the larger field */

struct point { u32 x[EW], y[EW], z[EW]; };	/* Jacobian; z = 0 is infinity */

static struct curve {
	int ready, len;
	const char *hp, *hn, *hb, *hgx, *hgy;
	struct mod p, n;
	u32 b[EW];
	struct point g;
} curves[2] = {
	{ .len = 32,
	  .hp = "ffffffff00000001000000000000000000000000ffffffff"
		"ffffffffffffffff",
	  .hn = "ffffffff00000000ffffffffffffffffbce6faada7179e84"
		"f3b9cac2fc632551",
	  .hb = "5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f6"
		"3bce3c3e27d2604b",
	  .hgx = "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0"
		"f4a13945d898c296",
	  .hgy = "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ece"
		"cbb6406837bf51f5",
	},
	{ .len = 48,
	  .hp = "ffffffffffffffffffffffffffffffffffffffffffffffff"
		"fffffffffffffffeffffffff0000000000000000ffffffff",
	  .hn = "ffffffffffffffffffffffffffffffffffffffffffffffff"
		"c7634d81f4372ddf581a0db248b0a77aecec196accc52973",
	  .hb = "b3312fa7e23ee7e4988e056be3f82d19181d9c6efe814112"
		"0314088f5013875ac656398d8a2ed19d2a85c8edd3ec2aef",
	  .hgx = "aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b98"
		"59f741e082542a385502f25dbf55296c3a545e3872760ab7",
	  .hgy = "3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147c"
		"e9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f",
	},
};

static void unhex(u32 *r, int n, const char *s)
{
	int len = (int)strlen(s), i;

	memset(r, 0, (u32)n * 4);
	for (i = 0; i < len; i++) {
		char c = s[len - 1 - i];

		r[i / 8] |= (u32)(c <= '9' ? c - '0' : c - 'a' + 10)
			    << ((i & 7) * 4);
	}
}

static struct curve *curve_get(int which)
{
	struct curve *c = &curves[which];
	int n = c->len / 4;
	u32 one[EW] = { 1 };

	if (!c->ready) {
		unhex(c->p.m, n, c->hp);
		unhex(c->n.m, n, c->hn);
		mod_init(&c->p, n);
		mod_init(&c->n, n);
		unhex(c->b, n, c->hb);
		unhex(c->g.x, n, c->hgx);
		unhex(c->g.y, n, c->hgy);
		mod_mul(&c->p, c->b, c->b, c->p.rr);
		mod_mul(&c->p, c->g.x, c->g.x, c->p.rr);
		mod_mul(&c->p, c->g.y, c->g.y, c->p.rr);
		mod_mul(&c->p, c->g.z, one, c->p.rr);
		c->ready = 1;
	}
	return c;
}

static void pt_double(const struct mod *m, struct point *r,
		      const struct point *a)
{
	u32 d[EW], g[EW], b[EW], al[EW], t[EW], u[EW], z[EW];

	if (big_zero(a->z, m->n)) {
		*r = *a;
		return;
	}
	mod_mul(m, d, a->z, a->z);		/* delta */
	mod_mul(m, g, a->y, a->y);		/* gamma */
	mod_mul(m, b, a->x, g);			/* beta */
	mod_sub(m, t, a->x, d);
	mod_add(m, u, a->x, d);
	mod_mul(m, t, t, u);
	mod_add(m, al, t, t);
	mod_add(m, al, al, t);			/* alpha */
	mod_add(m, z, a->y, a->z);
	mod_mul(m, z, z, z);
	mod_sub(m, z, z, g);
	mod_sub(m, z, z, d);
	mod_add(m, b, b, b);
	mod_add(m, b, b, b);			/* 4 beta */
	mod_mul(m, t, al, al);
	mod_sub(m, t, t, b);
	mod_sub(m, r->x, t, b);
	mod_sub(m, t, b, r->x);
	mod_mul(m, t, t, al);
	mod_mul(m, g, g, g);
	mod_add(m, g, g, g);
	mod_add(m, g, g, g);
	mod_add(m, g, g, g);			/* 8 gamma^2 */
	mod_sub(m, r->y, t, g);
	memcpy(r->z, z, sizeof(z));
}

static void pt_add(const struct mod *m, struct point *r,
		   const struct point *a, const struct point *b)
{
	u32 z1[EW], z2[EW], u1[EW], u2[EW], s1[EW], s2[EW];
	u32 h[EW], h2[EW], h3[EW], q[EW], t[EW], z[EW];

	if (big_zero(a->z, m->n)) { *r = *b; return; }
	if (big_zero(b->z, m->n)) { *r = *a; return; }
	mod_mul(m, z1, a->z, a->z);
	mod_mul(m, z2, b->z, b->z);
	mod_mul(m, u1, a->x, z2);
	mod_mul(m, u2, b->x, z1);
	mod_mul(m, s1, a->y, b->z);
	mod_mul(m, s1, s1, z2);
	mod_mul(m, s2, b->y, a->z);
	mod_mul(m, s2, s2, z1);
	mod_sub(m, h, u2, u1);
	mod_sub(m, q, s2, s1);
	if (big_zero(h, m->n)) {
		if (big_zero(q, m->n)) {
			pt_double(m, r, a);
		} else {
			memset(r, 0, sizeof(*r));	/* a = -b */
		}
		return;
	}
	mod_mul(m, z, a->z, b->z);
	mod_mul(m, z, z, h);
	mod_mul(m, h2, h, h);
	mod_mul(m, h3, h2, h);
	mod_mul(m, u1, u1, h2);
	mod_mul(m, t, q, q);
	mod_sub(m, t, t, h3);
	mod_sub(m, t, t, u1);
	mod_sub(m, r->x, t, u1);
	mod_sub(m, t, u1, r->x);
	mod_mul(m, t, t, q);
	mod_mul(m, s1, s1, h3);
	mod_sub(m, r->y, t, s1);
	memcpy(r->z, z, sizeof(z));
}

/* r = u*G + v*Q, either of which may be left out. */
static void pt_mul2(const struct curve *c, struct point *r, const u32 *u,
		    const u32 *v, const struct point *q)
{
	struct point both, x;
	int i;

	if (u && v)
		pt_add(&c->p, &both, &c->g, q);
	memset(&x, 0, sizeof(x));
	for (i = c->len * 8 - 1; i >= 0; i--) {
		int bu = u ? (u[i / 32] >> (i & 31)) & 1 : 0;
		int bv = v ? (v[i / 32] >> (i & 31)) & 1 : 0;

		pt_double(&c->p, &x, &x);
		if (bu && bv)
			pt_add(&c->p, &x, &x, &both);
		else if (bu)
			pt_add(&c->p, &x, &x, &c->g);
		else if (bv)
			pt_add(&c->p, &x, &x, q);
	}
	*r = x;
}

/* Plain x and y out of a Jacobian point; 0 if it is infinity. */
static int pt_affine(const struct curve *c, const struct point *a, u32 *x,
		     u32 *y)
{
	u32 zi[EW], z2[EW];

	if (big_zero(a->z, c->p.n))
		return 0;
	mod_inverse(&c->p, zi, a->z);
	mod_mul(&c->p, z2, zi, zi);
	mod_mul(&c->p, x, a->x, z2);
	mod_leave(&c->p, x, x);
	if (y) {
		mod_mul(&c->p, z2, z2, zi);
		mod_mul(&c->p, y, a->y, z2);
		mod_leave(&c->p, y, y);
	}
	return 1;
}

/* A point somebody sent us. It has to be on the curve: arithmetic on one
 * that is not quietly happens on some other, weaker curve. */
static int pt_read(const struct curve *c, struct point *q, const u8 *pub)
{
	const struct mod *m = &c->p;
	u32 l[EW], r[EW], t[EW];
	int n = m->n;

	if (pub[0] != 4)
		return 0;
	memset(q, 0, sizeof(*q));
	big_from(q->x, n, pub + 1, (u32)c->len);
	big_from(q->y, n, pub + 1 + c->len, (u32)c->len);
	if (big_cmp(q->x, m->m, n) >= 0 || big_cmp(q->y, m->m, n) >= 0)
		return 0;
	mod_mul(m, q->x, q->x, m->rr);
	mod_mul(m, q->y, q->y, m->rr);
	memcpy(q->z, c->g.z, sizeof(q->z));

	mod_mul(m, l, q->y, q->y);		/* y^2 = x^3 - 3x + b */
	mod_mul(m, r, q->x, q->x);
	mod_mul(m, r, r, q->x);
	mod_add(m, t, q->x, q->x);
	mod_add(m, t, t, q->x);
	mod_sub(m, r, r, t);
	mod_add(m, r, r, c->b);
	return big_cmp(l, r, n) == 0;
}

int ec_public(int curve, const u8 *priv, u8 *pub)
{
	struct curve *c = curve_get(curve);
	struct point r;
	u32 k[EW], x[EW], y[EW];

	big_from(k, c->n.n, priv, (u32)c->len);
	if (big_zero(k, c->n.n) || big_cmp(k, c->n.m, c->n.n) >= 0)
		return 0;
	pt_mul2(c, &r, k, NULL, NULL);
	if (!pt_affine(c, &r, x, y))
		return 0;
	pub[0] = 4;
	big_to(pub + 1, (u32)c->len, x);
	big_to(pub + 1 + c->len, (u32)c->len, y);
	return 1;
}

int ec_shared(int curve, const u8 *priv, const u8 *pub, u8 *out)
{
	struct curve *c = curve_get(curve);
	struct point q, r;
	u32 k[EW], x[EW];

	if (!pt_read(c, &q, pub))
		return 0;
	big_from(k, c->n.n, priv, (u32)c->len);
	pt_mul2(c, &r, NULL, k, &q);
	if (!pt_affine(c, &r, x, NULL))
		return 0;
	big_to(out, (u32)c->len, x);
	return 1;
}

/* One INTEGER of a DER signature. */
static const u8 *der_int(const u8 *p, const u8 *end, u32 *r, int n)
{
	u32 len;

	if (end - p < 2 || p[0] != 2 || p[1] > 0x7f)
		return NULL;
	len = p[1];
	p += 2;
	if (!len || (u32)(end - p) < len)
		return NULL;
	if (p[0] & 0x80)			/* negative */
		return NULL;
	while (len > 1 && !p[0]) {
		p++;
		len--;
	}
	if (len > (u32)n * 4)
		return NULL;
	big_from(r, n, p, len);
	return p + len;
}

int ecdsa_verify(int curve, const u8 *pub, const u8 *hash, int hlen,
		 const u8 *sig, u32 siglen)
{
	struct curve *c = curve_get(curve);
	const struct mod *m = &c->n;
	const u8 *p = sig, *end = sig + siglen;
	struct point q, x;
	u32 r[EW], s[EW], z[EW], w[EW], u[EW], v[EW], ax[EW];
	int n = m->n;

	if (siglen < 8 || p[0] != 0x30)
		return 0;
	if (p[1] == 0x81) {
		if (p[2] != siglen - 3)
			return 0;
		p += 3;
	} else {
		if (p[1] != siglen - 2)
			return 0;
		p += 2;
	}
	p = der_int(p, end, r, n);
	if (p)
		p = der_int(p, end, s, n);
	if (!p || p != end)
		return 0;
	if (big_zero(r, n) || big_zero(s, n) || big_cmp(r, m->m, n) >= 0 ||
	    big_cmp(s, m->m, n) >= 0)
		return 0;
	if (!pt_read(c, &q, pub))
		return 0;

	big_from(z, n, hash, (u32)(hlen < c->len ? hlen : c->len));
	if (big_cmp(z, m->m, n) >= 0)
		big_sub(z, z, m->m, n);
	mod_mul(m, w, s, m->rr);
	mod_inverse(m, w, w);			/* 1/s, in the form */
	mod_mul(m, u, z, w);			/* and so these are not */
	mod_mul(m, v, r, w);
	pt_mul2(c, &x, u, v, &q);
	if (!pt_affine(c, &x, ax, NULL))
		return 0;
	if (big_cmp(ax, m->m, n) >= 0)
		big_sub(ax, ax, m->m, n);
	return big_cmp(ax, r, n) == 0;
}

/* ------------------------------------------------------------------ *
 * RSA, signatures only
 * ------------------------------------------------------------------ */
static int rsa_raw(const u8 *n, u32 nlen, u32 e, const u8 *sig, u32 siglen,
		   u8 *out)
{
	static struct mod m;
	u32 x[WMAX];
	int w = (int)(nlen + 3) / 4;

	if (nlen < 256 || nlen > WMAX * 4 || siglen != nlen)
		return 0;
	if (!(n[nlen - 1] & 1) || !n[0] || e < 3 || !(e & 1))
		return 0;
	big_from(m.m, w, n, nlen);
	big_from(x, w, sig, siglen);
	if (big_cmp(x, m.m, w) >= 0)
		return 0;
	mod_init(&m, w);
	mod_mul(&m, x, x, m.rr);
	mod_pow(&m, x, x, &e, 1);
	mod_leave(&m, x, x);
	big_to(out, nlen, x);
	return 1;
}

int rsa_verify_pkcs1(const u8 *n, u32 nlen, u32 e, int hlen, const u8 *hash,
		     const u8 *sig, u32 siglen)
{
	/* DigestInfo, up to the hash. Only the two lengths and the last
	 * byte of the OID differ. */
	u8 info[19] = { 0x30, 0, 0x30, 0x0d, 6, 9, 0x60, 0x86, 0x48, 1, 0x65,
			3, 4, 2, 0, 5, 0, 4, 0 };
	u8 em[WMAX * 4], want[WMAX * 4];
	u32 pad = nlen - 19 - (u32)hlen;

	if (!rsa_raw(n, nlen, e, sig, siglen, em))
		return 0;
	info[1] = (u8)(17 + hlen);
	info[14] = hlen == 32 ? 1 : hlen == 48 ? 2 : 3;
	info[18] = (u8)hlen;
	/* Built whole and compared whole: picking a signature apart
	 * leniently is how forged ones have got through before. */
	memset(want, 0xff, nlen);
	want[0] = 0;
	want[1] = 1;
	want[pad - 1] = 0;
	memcpy(want + pad, info, 19);
	memcpy(want + pad + 19, hash, (u32)hlen);
	return memcmp(em, want, nlen) == 0;
}

int rsa_verify_pss(const u8 *n, u32 nlen, u32 e, int hlen, const u8 *hash,
		   const u8 *sig, u32 siglen)
{
	u8 em[WMAX * 4], *db, h2[48], zeros[8], c[4];
	const u8 *h;
	struct sha s;
	u32 bits, dblen, i, k;

	if (!rsa_raw(n, nlen, e, sig, siglen, em))
		return 0;
	for (bits = nlen * 8, i = 0x80; !(n[0] & i); i >>= 1)
		bits--;
	bits--;				/* the encoding is one bit shorter */
	db = em;
	if ((bits & 7) == 0) {
		if (em[0])
			return 0;
		db++;
	}
	dblen = nlen - (u32)(db - em) - (u32)hlen - 1;
	h = db + dblen;
	if (h[hlen] != 0xbc)
		return 0;
	if ((bits & 7) && (db[0] >> (bits & 7)))
		return 0;
	for (i = 0; i < dblen; i += (u32)hlen) {
		put_be32(c, i / (u32)hlen);
		sha_init(&s, hlen);
		sha_add(&s, h, (u32)hlen);
		sha_add(&s, c, 4);
		sha_end(&s, h2);
		for (k = 0; k < (u32)hlen && i + k < dblen; k++)
			db[i + k] ^= h2[k];
	}
	if (bits & 7)
		db[0] &= (u8)(0xff >> (8 - (bits & 7)));
	/* zeros, a one, and a salt as long as the hash */
	if (dblen < (u32)hlen + 1)
		return 0;
	for (i = 0; i < dblen - (u32)hlen - 1; i++)
		if (db[i])
			return 0;
	if (db[i] != 1)
		return 0;
	memset(zeros, 0, 8);
	sha_init(&s, hlen);
	sha_add(&s, zeros, 8);
	sha_add(&s, hash, (u32)hlen);
	sha_add(&s, db + dblen - hlen, (u32)hlen);
	sha_end(&s, h2);
	return memcmp(h, h2, (u32)hlen) == 0;
}

/* ------------------------------------------------------------------ *
 * Random numbers
 *
 * A pool that everything unpredictable is hashed into: the processor's
 * own generator where there is one, and always the cycle counter at the
 * moments packets and key presses arrive. Each request hashes the pool
 * forward, so what was given out says nothing about what comes next.
 * ------------------------------------------------------------------ */
static u8 pool[32];

static u32 cycles(void)
{
	u32 lo = 0, hi;

	if (cpu_has_tsc())
		__asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
	return lo;
}

void rng_stir(u32 v)
{
	struct sha s;
	u32 x[6];
	int i;

	x[0] = v;
	x[1] = cycles();
	x[2] = timer_ms();
	for (i = 3; i < 6; i++) {
		x[i] = 0;
		if (cpu_has_rdrand())
			__asm__ volatile("rdrand %0" : "=r"(x[i]) :: "cc");
	}
	sha_init(&s, 32);
	sha_add(&s, pool, sizeof(pool));
	sha_add(&s, x, sizeof(x));
	sha_end(&s, pool);
}

void rng_bytes(void *out, u32 n)
{
	u8 *p = out, b[33], h[32];
	u32 k;

	while (n) {
		rng_stir(n);
		memcpy(b, pool, 32);
		b[32] = 1;		/* so it is not the pool itself */
		sha_of(32, b, 33, h);
		k = n < 32 ? n : 32;
		memcpy(p, h, k);
		p += k;
		n -= k;
	}
	rng_stir(0);
}

u32 rng_u32(void)
{
	u32 v;

	rng_bytes(&v, 4);
	return v;
}
