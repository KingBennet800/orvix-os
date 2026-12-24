/* Orvix OS - undoing DEFLATE, which is what PNG, gzip and zlib all are
 *
 * Input comes in pieces and output leaves through a 32 KB window, so a
 * picture never has to be in memory whole.
 */
#include "picture.h"

#define WIN   32768u
#define FAST  9

struct huff {
	u16 fast[1 << FAST];		/* symbol << 4 | length, or 0 */
	u16 count[16];
	u16 sym[288];
};

int (*work_pulse)(void);
int work_whole;

struct inf {
	const struct inflate_io *io;
	const u8 *p, *end;
	u32 bits;
	int nbits, dry;			/* bytes made up past the end */
	u32 at;
	int wrapped, stop;
	struct huff lit, dist;
	u8 win[WIN];
};

static int byte(struct inf *s)
{
	while (s->p == s->end)
		if (s->dry || !s->io->more(s->io->ctx, &s->p, &s->end)) {
			s->dry++;
			return 0;
		}
	return *s->p++;
}

/* Looking ahead past the end is normal; using what is not there is not. */
static int over(const struct inf *s) { return s->dry * 8 > s->nbits; }

static void need(struct inf *s, int n)
{
	while (s->nbits < n) {
		s->bits |= (u32)byte(s) << s->nbits;
		s->nbits += 8;
	}
}

static u32 take(struct inf *s, int n)
{
	u32 v;

	need(s, n);
	v = s->bits & ((1u << n) - 1);
	s->bits >>= n;
	s->nbits -= n;
	return v;
}

static int build(struct huff *h, const u8 *len, int n)
{
	u16 at[16], next[16];
	int i, k, left = 1, code = 0;

	memset(h, 0, sizeof(*h));
	for (i = 0; i < n; i++)
		h->count[len[i]]++;
	h->count[0] = 0;
	at[1] = 0;
	for (i = 1; i < 16; i++) {
		left = left * 2 - h->count[i];
		if (left < 0)
			return 0;
		next[i] = (u16)code;
		code = (code + h->count[i]) << 1;
		if (i < 15)
			at[i + 1] = (u16)(at[i] + h->count[i]);
	}
	for (i = 0; i < n; i++) {
		int l = len[i], c, r = 0;

		if (!l)
			continue;
		h->sym[at[l]++] = (u16)i;
		c = next[l]++;
		if (l > FAST)
			continue;
		for (k = 0; k < l; k++)
			r |= ((c >> k) & 1) << (l - 1 - k);
		for (; r < 1 << FAST; r += 1 << l)
			h->fast[r] = (u16)(i << 4 | l);
	}
	return 1;
}

static int symbol(struct inf *s, const struct huff *h)
{
	int code = 0, first = 0, index = 0, l;
	u32 f;

	need(s, 15);
	f = h->fast[s->bits & ((1 << FAST) - 1)];
	if (f) {
		s->bits >>= f & 15;
		s->nbits -= (int)(f & 15);
		return (int)(f >> 4);
	}
	for (l = 1; l < 16; l++) {
		int c = h->count[l];

		code |= (int)(s->bits >> (l - 1)) & 1;
		if (code - c < first) {
			s->bits >>= l;
			s->nbits -= l;
			return h->sym[index + code - first];
		}
		index += c;
		first = (first + c) << 1;
		code <<= 1;
	}
	return -1;
}

static int put(struct inf *s, u8 c)
{
	s->win[s->at++] = c;
	if (s->at < WIN)
		return 1;
	s->at = 0;
	s->wrapped = 1;
	if (!work_beat() && s->io->out(s->io->ctx, s->win, WIN))
		return 1;
	s->stop = 1;
	return 0;
}

static int coded(struct inf *s)
{
	static const u16 lbase[] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17,
		19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195,
		227, 258 };
	static const u8 lbits[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2,
		2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
	static const u16 dbase[] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49,
		65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073,
		4097, 6145, 8193, 12289, 16385, 24577 };

	for (;;) {
		int c = symbol(s, &s->lit), d;
		u32 len, dist;

		if (c < 0 || over(s))
			return 0;
		if (c < 256) {
			if (!put(s, (u8)c))
				return 1;
			continue;
		}
		if (c == 256)
			return 1;
		c -= 257;
		if (c > 28)
			return 0;
		len = lbase[c] + take(s, lbits[c]);
		d = symbol(s, &s->dist);
		if (d < 0 || d > 29)
			return 0;
		dist = dbase[d] + take(s, d < 4 ? 0 : d / 2 - 1);
		if (over(s) || (dist > s->at && !s->wrapped))
			return 0;
		while (len--)
			if (!put(s, s->win[(s->at - dist) & (WIN - 1)]))
				return 1;
	}
}

static int tables(struct inf *s)
{
	static const u8 order[] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4,
				    12, 3, 13, 2, 14, 1, 15 };
	u8 len[320];
	int nl = (int)take(s, 5) + 257, nd = (int)take(s, 5) + 1;
	int nc = (int)take(s, 4) + 4, i;

	if (nl > 286 || nd > 30)
		return 0;
	memset(len, 0, sizeof(len));
	for (i = 0; i < nc; i++)
		len[order[i]] = (u8)take(s, 3);
	if (!build(&s->lit, len, 19))
		return 0;
	for (i = 0; i < nl + nd; ) {
		int c = symbol(s, &s->lit), n;
		u8 v = 0;

		if (c < 0 || over(s))
			return 0;
		if (c < 16) {
			len[i++] = (u8)c;
			continue;
		}
		if (c == 16) {
			if (!i)
				return 0;
			v = len[i - 1];
			n = 3 + (int)take(s, 2);
		} else {
			n = c == 17 ? 3 + (int)take(s, 3) :
				      11 + (int)take(s, 7);
		}
		if (i + n > nl + nd)
			return 0;
		while (n--)
			len[i++] = v;
	}
	return len[256] && build(&s->dist, len + nl, nd) &&
	       build(&s->lit, len, nl);
}

static int blocks(struct inf *s)
{
	int last, kind, i;
	u8 len[288];

	do {
		last = (int)take(s, 1);
		kind = (int)take(s, 2);
		if (kind == 0) {
			u32 n;

			take(s, s->nbits & 7);
			n = take(s, 16);
			if ((take(s, 16) ^ n) != 0xffff)
				return 0;
			while (n--) {
				u8 c = (u8)take(s, 8);

				if (over(s) || !put(s, c))
					return s->stop;
			}
		} else if (kind == 3) {
			return 0;
		} else {
			if (kind == 1) {
				for (i = 0; i < 288; i++)
					len[i] = i < 144 ? 8 : i < 256 ? 9 :
						 i < 280 ? 7 : 8;
				build(&s->lit, len, 288);
				memset(len, 5, 30);
				build(&s->dist, len, 30);
			} else if (!tables(s)) {
				return 0;
			}
			if (!coded(s))
				return 0;
		}
	} while (!last && !s->stop && !over(s));
	return !over(s);
}

int inflate(const struct inflate_io *io, int zlib)
{
	struct inf *s = kmalloc(sizeof(*s));
	int ok;

	if (!s)
		return 0;
	memset(s, 0, sizeof(*s));
	s->io = io;
	if (zlib) {
		u32 a = take(s, 8), b = take(s, 8);

		if ((a & 15) != 8 || (b & 32) || (a * 256 + b) % 31) {
			kfree(s);
			return 0;
		}
	}
	ok = blocks(s);
	if (s->at && !s->stop)
		io->out(io->ctx, s->win, s->at);
	kfree(s);
	return ok;
}

/* ---- a whole one in memory ------------------------------------------ */
struct whole {
	const u8 *src;
	u32 n;
	u8 *dst;
	u32 cap, len;
	int full;
};

static int whole_more(void *ctx, const u8 **p, const u8 **end)
{
	struct whole *w = ctx;

	*p = w->src;
	*end = w->src + w->n;
	w->src = *end;
	return w->n ? (w->n = 0, 1) : 0;
}

static int whole_out(void *ctx, const u8 *p, u32 n)
{
	struct whole *w = ctx;

	if (n > w->cap - w->len) {
		n = w->cap - w->len;
		w->full = 1;
	}
	memcpy(w->dst + w->len, p, n);
	w->len += n;
	return !w->full;
}

static u32 crc32(const u8 *p, u32 n)
{
	u32 c = ~0u;
	int k;

	while (n--) {
		c ^= *p++;
		for (k = 0; k < 8; k++)
			c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1)));
	}
	return ~c;
}

int gunzip(const u8 *src, u32 n, u8 *dst, u32 cap, u32 *len)
{
	struct whole w = { src, n, dst, cap, 0, 0 };
	struct inflate_io io = { whole_more, whole_out, &w };
	int ok, gz = n >= 18 && src[0] == 0x1f && src[1] == 0x8b;
	u32 at = 10, end = n;

	*len = 0;
	if (gz) {
		u32 f = src[3];

		if (src[2] != 8 || (f & 0xe0))
			return 0;
		if (f & 4)
			at += 2u + src[10] + src[11] * 256u;
		if (f & 8) {
			while (at < n && src[at])
				at++;
			at++;
		}
		if (f & 16) {
			while (at < n && src[at])
				at++;
			at++;
		}
		if (f & 2)
			at += 2;
		if (at + 8 > n)
			return 0;
		end = n - 8;
		w.src = src + at;
		w.n = end - at;
	}
	/* "deflate" is meant to be zlib, and is not always. */
	ok = inflate(&io, !gz && n > 2 && (src[0] & 15) == 8 &&
			  !((src[0] * 256u + src[1]) % 31));
	*len = w.len;
	if (w.full)
		return 2;
	if (ok && gz) {
		const u8 *t = src + end;

		ok = crc32(dst, w.len) == (t[0] | (u32)t[1] << 8 |
					   (u32)t[2] << 16 | (u32)t[3] << 24);
	}
	return ok;
}
