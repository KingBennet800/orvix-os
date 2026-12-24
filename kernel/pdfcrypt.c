/* Orvix OS - the ciphers PDF uses
 *
 * Old ones, and good for nothing else. They are here because plenty of
 * documents are "protected" with no password at all: anyone may open them,
 * but only after going through the motions.
 */
#include "pdfint.h"
#include "net.h"

static const u32 md5_k[64] = {
	0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a,
	0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
	0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340,
	0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
	0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8,
	0x676f02d9, 0x8d2a4c8a, 0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
	0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa,
	0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
	0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92,
	0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
	0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391 };

static void md5_block(u32 *h, const u8 *p)
{
	static const u8 rot[16] = { 7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23,
				    6, 10, 15, 21 };
	u32 a = h[0], b = h[1], c = h[2], d = h[3], f, w[16], t;
	int i, g;

	for (i = 0; i < 16; i++, p += 4)
		w[i] = p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 |
		       (u32)p[3] << 24;
	for (i = 0; i < 64; i++) {
		int r = rot[(i >> 4) * 4 + (i & 3)];

		if (i < 16) {
			f = (b & c) | (~b & d);
			g = i;
		} else if (i < 32) {
			f = (d & b) | (~d & c);
			g = (5 * i + 1) & 15;
		} else if (i < 48) {
			f = b ^ c ^ d;
			g = (3 * i + 5) & 15;
		} else {
			f = c ^ (b | ~d);
			g = 7 * i & 15;
		}
		t = a + f + md5_k[i] + w[g];
		a = d;
		d = c;
		c = b;
		b += t << r | t >> (32 - r);
	}
	h[0] += a;
	h[1] += b;
	h[2] += c;
	h[3] += d;
}

void md5_of(const void *data, u32 n, u8 out[16])
{
	u32 h[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
	const u8 *p = data;
	u32 left = n, i;
	u8 last[128];

	for (; left >= 64; left -= 64, p += 64)
		md5_block(h, p);
	memset(last, 0, sizeof(last));
	memcpy(last, p, left);
	last[left] = 0x80;
	i = left < 56 ? 56 : 120;
	last[i] = (u8)(n << 3);
	last[i + 1] = (u8)(n >> 5);
	last[i + 2] = (u8)(n >> 13);
	last[i + 3] = (u8)(n >> 21);
	last[i + 4] = (u8)(n >> 29);
	md5_block(h, last);
	if (i > 56)
		md5_block(h, last + 64);
	for (i = 0; i < 16; i++)
		out[i] = (u8)(h[i / 4] >> (i % 4 * 8));
}

void rc4(const u8 *key, int keyn, u8 *p, u32 n)
{
	u8 s[256], t;
	u32 i, j = 0, k;

	for (i = 0; i < 256; i++)
		s[i] = (u8)i;
	for (i = 0; i < 256; i++) {
		j = (j + s[i] + key[i % (u32)keyn]) & 255;
		t = s[i];
		s[i] = s[j];
		s[j] = t;
	}
	for (i = j = k = 0; k < n; k++) {
		i = (i + 1) & 255;
		j = (j + s[i]) & 255;
		t = s[i];
		s[i] = s[j];
		s[j] = t;
		p[k] ^= s[(s[i] + s[j]) & 255];
	}
}

/* ------------------------------------------------------------------ *
 * AES, both ways, and slowly
 * ------------------------------------------------------------------ */
static u8 box[256], unbox[256];

static u8 twice(u8 x) { return (u8)(x << 1 ^ (x >> 7) * 0x1b); }

static u8 times(u8 x, int k)
{
	u8 r = 0;

	for (; k; k >>= 1, x = twice(x))
		if (k & 1)
			r ^= x;
	return r;
}

static void boxes(void)
{
	u8 p = 1, q = 1;

	if (box[0])
		return;
	do {				/* p times 3, q divided by 3 */
		u8 x;

		p = (u8)(p ^ twice(p));
		q ^= (u8)(q << 1);
		q ^= (u8)(q << 2);
		q ^= (u8)(q << 4);
		if (q & 0x80)
			q ^= 0x09;
		x = (u8)(q ^ (u8)(q << 1 | q >> 7) ^ (u8)(q << 2 | q >> 6) ^
			 (u8)(q << 3 | q >> 5) ^ (u8)(q << 4 | q >> 4));
		box[p] = x ^ 0x63;
		unbox[x ^ 0x63] = p;
	} while (p != 1);
	box[0] = 0x63;
	unbox[0x63] = 0;
}

static int aes_keys(const u8 *key, int keyn, u8 *rk)
{
	int nk = keyn / 4, rounds = nk + 6, i, k;
	u8 rc = 1;

	boxes();
	memcpy(rk, key, (u32)keyn);
	for (i = nk; i < 4 * (rounds + 1); i++) {
		u8 t[4], x;

		memcpy(t, rk + (i - 1) * 4, 4);
		if (i % nk == 0) {
			x = t[0];
			t[0] = box[t[1]] ^ rc;
			t[1] = box[t[2]];
			t[2] = box[t[3]];
			t[3] = box[x];
			rc = twice(rc);
		} else if (nk > 6 && i % nk == 4) {
			for (k = 0; k < 4; k++)
				t[k] = box[t[k]];
		}
		for (k = 0; k < 4; k++)
			rk[i * 4 + k] = rk[(i - nk) * 4 + k] ^ t[k];
	}
	return rounds;
}

static void mix(u8 *b, const u8 *rk)
{
	int i;

	for (i = 0; i < 16; i++)
		b[i] ^= rk[i];
}

static void seal_block(const u8 *rk, int rounds, u8 *b)
{
	u8 t[16];
	int r, i;

	mix(b, rk);
	for (r = 1; r <= rounds; r++) {
		for (i = 0; i < 16; i++)
			t[i] = box[b[(i + (i & 3) * 4) & 15]];
		for (i = 0; i < 16; i += 4) {
			u8 *c = t + i, all = c[0] ^ c[1] ^ c[2] ^ c[3];
			int k;

			for (k = 0; k < 4; k++)
				b[i + k] = r == rounds ? c[k] :
					   c[k] ^ all ^ twice(c[k] ^
							     c[(k + 1) & 3]);
		}
		mix(b, rk + r * 16);
	}
}

static void open_block(const u8 *rk, int rounds, u8 *b)
{
	static u8 t9[256], tb[256], td[256], te[256];
	u8 t[16];
	int r, i;

	if (!t9[1])
		for (i = 0; i < 256; i++) {
			t9[i] = times((u8)i, 9);
			tb[i] = times((u8)i, 11);
			td[i] = times((u8)i, 13);
			te[i] = times((u8)i, 14);
		}
	mix(b, rk + rounds * 16);
	for (r = rounds - 1; r >= 0; r--) {
		for (i = 0; i < 16; i++)
			t[(i + (i & 3) * 4) & 15] = unbox[b[i]];
		mix(t, rk + r * 16);
		for (i = 0; i < 16; i += 4) {
			const u8 *c = t + i;

			if (!r) {
				memcpy(b + i, c, 4);
				continue;
			}
			b[i] = te[c[0]] ^ tb[c[1]] ^ td[c[2]] ^ t9[c[3]];
			b[i + 1] = t9[c[0]] ^ te[c[1]] ^ tb[c[2]] ^ td[c[3]];
			b[i + 2] = td[c[0]] ^ t9[c[1]] ^ te[c[2]] ^ tb[c[3]];
			b[i + 3] = tb[c[0]] ^ td[c[1]] ^ t9[c[2]] ^ te[c[3]];
		}
	}
}

void aes_cbc(const u8 *key, int keyn, const u8 *iv, u8 *p, u32 n, int open)
{
	u8 rk[240], was[16], now[16];
	int rounds = aes_keys(key, keyn, rk);

	memcpy(was, iv, 16);
	for (; n >= 16; n -= 16, p += 16) {
		if (open) {
			memcpy(now, p, 16);
			open_block(rk, rounds, p);
			mix(p, was);
			memcpy(was, now, 16);
		} else {
			mix(p, was);
			seal_block(rk, rounds, p);
			memcpy(was, p, 16);
		}
	}
}

u32 aes_cbc_open(const u8 *key, int keyn, u8 *p, u32 n)
{
	u8 iv[16];

	if (n < 32)
		return 0;
	memcpy(iv, p, 16);
	n = (n - 16) & ~15u;
	memmove(p, p + 16, n);
	aes_cbc(key, keyn, iv, p, n, 1);
	return p[n - 1] >= 1 && p[n - 1] <= 16 ? n - p[n - 1] : n;
}

/* The key to the key, in the newest version. Meant to take a while. */
void pdf_hash6(const u8 *salt, u8 out[32])
{
	u8 k[64], *big = kmalloc(64 * 64);
	int i, j, n = 32;

	sha_of(32, salt, 8, k);
	for (i = 0; big; i++) {
		u32 sum = 0;

		for (j = 0; j < 64; j++)
			memcpy(big + j * n, k, (u32)n);
		aes_cbc(k, 16, k + 16, big, (u32)n * 64, 0);
		for (j = 0; j < 16; j++)
			sum += big[j];
		j = n * 64;
		n = sum % 3 == 0 ? 32 : sum % 3 == 1 ? 48 : 64;
		sha_of(n, big, (u32)j, k);
		if (i >= 63 && big[j - 1] <= i - 31)
			break;
	}
	kfree(big);
	memcpy(out, k, 32);
}
