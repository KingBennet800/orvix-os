/* Orvix OS - MP3
 *
 * A decoder for MPEG-1, 2 and 2.5 Layer III, in whole numbers, since the
 * kernel leaves the floating point registers alone. It follows ISO/IEC
 * 11172-3 and 13818-3 step by step:
 *
 *   header, side information   what this part has, and where its bits are
 *   scale factors, codes       576 whole numbers for each channel
 *   dequant()                  lines of a spectrum, 1.0 being 2^24
 *   stereo(), order(), alias() sides undone, short blocks sorted
 *   hybrid()                   36 or 3 x 12 lines to 18 moments of a band
 *   synth()                    32 bands to 32 samples
 *
 * A file can come from anywhere. So nothing in it is believed: how much a
 * part has is checked against how much there is, reading past the end finds
 * zeros, and what is too loud is cut off before it can overflow.
 */
#include "mp3.h"

#define FULL   24			/* bits after the point in a line */
#define MOST   (1 << (FULL + 3))	/* no line is louder than this */
#define KEEP   511u			/* bytes a part may reach back */
#define ROOM   2560u

struct head {
	int lsf, rate, mono;		/* `rate`: 0 to 8, a row of the tables */
	int mode, crc, side;
	u32 len, hz, kbits;
};

struct part {				/* of one channel, for half of it */
	u32 bits, big;
	int gain, comp, type, mixed, table[3], region[2], sub[3];
	int pre, scale, fours, again;	/* `mixed`: bands that are long */
	int bands, longs;		/* how many, and how many are long */
	u16 end[40];			/* where each ends, in lines */
};

struct mp3_state {
	u8  main[ROOM + 16];
	u32 have;
	s32 line[2][576];
	s32 over[2][576];		/* the second half of the one before */
	s32 band[18][32];
	s32 x[2][16][32];		/* what synth() goes back to */
	int turn;
	u8  scf[2][40], place[40];
	int top[2];			/* above it, all is 0 */
	s16 pcm[MP3_MOST * 2];
};

/* ------------------------------------------------------------------ *
 * Bits
 * ------------------------------------------------------------------ */
struct bits {
	const u8 *p;
	u32 at;
};

/* The next 1 to 25. Whoever calls knows that there is room behind. */
static inline u32 look(const struct bits *b, int n)
{
	const u8 *p = b->p + (b->at >> 3);
	u32 v = (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];

	return v << (b->at & 7) >> (32 - n);
}

static u32 get(struct bits *b, int n)
{
	u32 v;

	if (!n)
		return 0;
	v = look(b, n);
	b->at += (u32)n;
	return v;
}

static inline int code(struct bits *b, const struct mp3_book *k)
{
	const u16 *t = mp3_codes + k->at;
	u32 from = 0;
	int n = k->first;

	for (;;) {
		u16 e = t[from + look(b, n)];

		if (!(e & 0x8000)) {
			b->at += e >> 8;
			return e & 255;
		}
		b->at += (u32)n;
		from = e & 0xfff;
		n = (e >> 12 & 7) + 1;
	}
}

/* ------------------------------------------------------------------ *
 * What a part says of itself
 * ------------------------------------------------------------------ */
static int head(const u8 *p, u32 n, struct head *h)
{
	static const u16 kbits[2][15] = {
		{ 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224,
		  256, 320 },
		{ 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144,
		  160 } };
	static const u16 hz[3] = { 44100, 48000, 32000 };
	int ver, br, sr;

	if (n < 4 || p[0] != 0xff || (p[1] & 0xe6) != 0xe2)
		return 0;
	ver = p[1] >> 3 & 3;		/* 2.5, none, 2, 1 */
	br = p[2] >> 4;
	sr = p[2] >> 2 & 3;
	if (ver == 1 || br == 0 || br == 15 || sr == 3)
		return 0;
	h->lsf = ver != 3;
	h->rate = sr + (ver == 3 ? 0 : ver == 2 ? 3 : 6);
	h->hz = (u32)hz[sr] >> (ver == 3 ? 0 : ver == 2 ? 1 : 2);
	h->kbits = kbits[h->lsf][br];
	h->len = (h->lsf ? 72000u : 144000u) * h->kbits / h->hz +
		 (p[2] >> 1 & 1);
	h->mono = p[3] >> 6 == 3;
	h->mode = p[3] >> 6 == 1 ? p[3] >> 4 & 3 : 0;
	h->crc = !(p[1] & 1);
	h->side = h->lsf ? (h->mono ? 9 : 17) : (h->mono ? 17 : 32);
	return h->len > (u32)(4 + 2 * h->crc + h->side);
}

/* Do both belong to the same sound? */
static int alike(const u8 *a, const u8 *b)
{
	return a[1] >> 1 == b[1] >> 1 && (a[2] & 0x0c) == (b[2] & 0x0c);
}

/* A place where one starts, and then another: two bytes that look right are
 * found in anything. */
static int starts(const u8 *d, u32 n, u32 at, struct head *h)
{
	struct head g;
	u32 to = at;
	int i;

	if (!head(d + at, n - at, h) || h->len > n - at)
		return 0;
	g = *h;
	for (i = 0; i < 2; i++) {
		to += g.len;
		if (n - to < 4 || (n - to <= 260 &&
				   !memcmp(d + to, "TAG", 3)))
			return 1;
		if (!head(d + to, n - to, &g) || !alike(d + at, d + to))
			return 0;
		if (g.len > n - to)
			return 1;	/* the last one is cut off */
	}
	return 1;
}

static void side(struct bits *b, const struct head *h, struct part *g,
		 int again)
{
	const u16 *l = mp3_long[h->rate];
	const u8 *s = mp3_short[h->rate];
	int i, k, n = 0;

	memset(g, 0, sizeof(*g));
	g->again = again;
	g->bits = get(b, 12);
	g->big = get(b, 9) * 2;
	if (g->big > 576)
		g->big = 576;
	g->gain = (int)get(b, 8);
	g->comp = (int)get(b, h->lsf ? 9 : 4);
	if (get(b, 1)) {
		g->type = (int)get(b, 2);
		g->mixed = (int)get(b, 1);
		for (i = 0; i < 2; i++)
			g->table[i] = (int)get(b, 5);
		for (i = 0; i < 3; i++)
			g->sub[i] = (int)get(b, 3);
		g->region[0] = g->type == 2 ? (h->rate == 8 ? 72 : 36) : l[8];
		g->region[1] = 576;
	} else {
		for (i = 0; i < 3; i++)
			g->table[i] = (int)get(b, 5);
		i = (int)get(b, 4) + 1;
		k = i + (int)get(b, 3) + 1;
		g->region[0] = l[i];
		g->region[1] = l[k < 22 ? k : 22];
	}
	g->pre = h->lsf ? g->comp >= 500 : (int)get(b, 1);
	g->scale = (int)get(b, 1);
	g->fours = (int)get(b, 1);

	/* Its bands: long ones, or three short ones after each other for
	 * every width, or some of those first and some of these behind. */
	if (g->type != 2) {
		g->mixed *= 2;
		for (; n < 22; n++)
			g->end[n] = l[n + 1];
		g->longs = n;
	} else {
		k = 0;
		if (g->mixed) {
			for (; n < (h->lsf ? 6 : 8); n++)
				g->end[n] = l[n + 1];
			k = 3;		/* which is where those end */
			g->mixed = l[n] / 18;
		}
		g->longs = n;
		for (; k < 13; k++)
			for (i = 1; i <= 3; i++, n++)
				g->end[n] = (u16)(s[k] * 3 +
						  (s[k + 1] - s[k]) * i);
	}
	g->bands = n;
}

/* ------------------------------------------------------------------ *
 * Scale factors
 * ------------------------------------------------------------------ */
static void factors(struct bits *b, const struct head *h,
		    const struct part *g, u8 *scf, u8 *place)
{
	/* How many come in each size: for long blocks, short, and mixed.
	 * First as MPEG-1 has it, then the six ways of the others. */
	static const u8 many[3][7][4] = {
		{ { 6, 5, 5, 5 }, { 6, 5, 5, 5 }, { 6, 5, 7, 3 },
		  { 11, 10, 0, 0 }, { 7, 7, 7, 0 }, { 6, 6, 6, 3 },
		  { 8, 8, 5, 0 } },
		{ { 9, 9, 9, 9 }, { 9, 9, 9, 9 }, { 9, 9, 12, 6 },
		  { 18, 18, 0, 0 }, { 12, 12, 12, 0 }, { 12, 9, 9, 6 },
		  { 15, 12, 9, 0 } },
		{ { 8, 9, 9, 9 }, { 6, 9, 9, 9 }, { 6, 9, 12, 6 },
		  { 15, 18, 0, 0 }, { 6, 15, 12, 0 }, { 6, 12, 9, 6 },
		  { 6, 18, 9, 0 } } };
	static const u8 mpeg1[16] = {	/* the two sizes */
		0x00, 0x01, 0x02, 0x03, 0x30, 0x11, 0x12, 0x13,
		0x21, 0x22, 0x23, 0x31, 0x32, 0x33, 0x42, 0x43 };
	static const u8 ways[6][4] = {
		{ 5, 5, 4, 4 }, { 5, 5, 4, 1 }, { 4, 3, 1, 1 },
		{ 5, 6, 6, 1 }, { 4, 4, 4, 1 }, { 4, 3, 1, 1 } };
	int size[4], way = 0, i, k, at = 0, right = place != NULL;
	const u8 *m;

	if (!h->lsf) {
		size[0] = size[1] = mpeg1[g->comp] >> 4;
		size[2] = size[3] = mpeg1[g->comp] & 15;
	} else {
		int c = g->comp;

		if (right && h->mode & 1) {
			c >>= 1;
			way = 3;
		}
		for (;; way++) {
			const u8 *w = ways[way];
			int all = w[0] * w[1] * w[2] * w[3];

			if (c < all || way % 3 == 2)
				break;
			c -= all;
		}
		for (i = 3; i >= 0; i--) {
			size[i] = c % ways[way][i];
			c /= ways[way][i];
		}
		way++;
	}
	m = many[g->type != 2 ? 0 : g->mixed ? 2 : 1][way];
	for (i = 0; i < 4; i++) {
		/* Those of the first half can stand for the second too. */
		int same = !h->lsf && g->type != 2 && g->again >> (3 - i) & 1;

		for (k = 0; k < m[i]; k++, at++) {
			u32 v;

			if (same)
				continue;
			v = get(b, size[i]);
			scf[at] = (u8)v;
			/* All ones is no place, in MPEG-2. */
			if (right)
				place[at] = h->lsf && size[i] &&
					    v == (1u << size[i]) - 1 ?
					    255 : (u8)v;
		}
	}
	for (; at < 40; at++) {
		scf[at] = 0;
		if (right)
			place[at] = 0;
	}
}

/* ------------------------------------------------------------------ *
 * The lines
 * ------------------------------------------------------------------ */
/* `v` to the power of 4/3, times `m`, which has `down` bits too many. */
static inline s32 power(u32 v, u32 m, int down)
{
	u64 p;

	if (v < 1027) {
		p = (u64)mp3_pow[v] * m;
	} else {
		u32 a = mp3_pow[v >> 3], z = mp3_pow[(v >> 3) + 1];

		p = (u64)(a + ((z - a) * (v & 7) >> 3)) * m;
		down -= 4;
	}
	/* Never 0: whether there is anything matters to stereo(). */
	if (down > 63)
		return 1;
	if (down <= 0 || (p = ((p >> (down - 1)) + 1) >> 1) > MOST)
		return MOST;
	return p ? (s32)p : 1;
}

static void lines(struct bits *b, u32 end, const struct head *h,
		  const struct part *g, const u8 *scf, s32 *x, int *top)
{
	static const u8 pre[22] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				    1, 1, 1, 1, 2, 2, 3, 3, 3, 2, 0 };
	const struct mp3_book *k;
	int i = 0, r, n, last = 0;

	/* First the numbers. Two at a time, with one of three tables... */
	for (r = 0; r < 3; r++) {
		int to = r < 2 ? g->region[r] : 576;

		if (to > (int)g->big)
			to = (int)g->big;
		k = &mp3_books[g->table[r]];
		if (!k->first) {
			for (; i < to; i++)
				x[i] = 0;
			continue;
		}
		for (; i < to && b->at < end; i += 2) {
			int v = code(b, k), c;

			for (c = 0; c < 2; c++, v <<= 4) {
				u32 a = (u32)(v >> 4 & 15);

				if (a == 15 && k->more)
					a += get(b, k->more);
				x[i + c] = a && get(b, 1) ? -(s32)a : (s32)a;
				if (a)
					last = i + c + 1;
			}
		}
	}
	/* ...then four that are at most 1, for as long as there are bits. */
	k = &mp3_books[32 + g->fours];
	while (i <= 572 && b->at < end) {
		int v = code(b, k);

		for (n = 0; n < 4; n++, v <<= 1)
			x[i + n] = !(v & 8) ? 0 : get(b, 1) ? -1 : 1;
		if (b->at > end)
			break;		/* those were not meant */
		i += 4;
		if (v)
			last = i;
	}
	if (last > i)
		last = i;
	for (n = last; n < 576; n++)
		x[n] = 0;
	*top = last;

	/* Then what they stand for. */
	for (i = r = 0; i < last && r < g->bands; r++) {
		int e = g->gain - 210, f = scf[r];
		u32 m;

		if (r >= g->longs)
			e -= 8 * g->sub[(r - g->longs) % 3];
		else if (g->pre)
			f += pre[r];
		e -= 2 * (1 + g->scale) * f;
		if (h->mode & 2)
			e -= 2;		/* the root of a half: see stereo() */
		m = mp3_root[e & 3];
		n = 17 + 30 - FULL - (e >> 2);
		for (; i < g->end[r] && i < last; i++)
			if (x[i])
				x[i] = x[i] < 0 ? -power((u32)-x[i], m, n) :
				       power((u32)x[i], m, n);
	}
}

static inline s32 mul30(s32 a, s32 b)
{
	return (s32)(((s64)a * b + (1 << 29)) >> 30);
}

/* Middle and side to left and right; or a band that only the left one has,
 * and a place for it. */
static void stereo(struct mp3_state *s, const struct head *h,
		   const struct part *g)
{
	s32 *l = s->line[0], *r = s->line[1];
	int i, k, n = g->bands, most[3] = { -1, -1, -1 };
	int three = g->type == 2 ? 3 : 1;
	int top = s->top[0] > s->top[1] ? s->top[0] : s->top[1];

	if (!(h->mode & 1)) {
		for (i = 0; i < top; i++) {
			s32 a = l[i], b = r[i];

			l[i] = a + b;
			r[i] = a - b;
		}
		s->top[0] = s->top[1] = top;
		return;
	}
	/* It has places for all above the last band with something in it. */
	for (k = i = 0; k < n; k++)
		for (; i < g->end[k]; i++)
			if (r[i])
				most[k % 3] = k;
	if (g->longs) {
		if (most[1] > most[0])
			most[0] = most[1];
		if (most[2] > most[0])
			most[0] = most[2];
		most[1] = most[2] = most[0];
	}
	/* The last one has none of its own, and goes where the one before
	 * it does. */
	for (i = n - three; i < n; i++)
		s->place[i] = s->place[i - three];
	for (k = i = 0; k < n; k++) {
		int p = s->place[k];
		s32 a = 1 << 30, b = 1 << 30;

		if (k <= most[k % 3] || p >= (h->lsf ? 64 : 7)) {
			for (; h->mode & 2 && i < g->end[k]; i++) {
				a = l[i];
				l[i] = a + r[i];
				r[i] = a - r[i];
			}
			i = g->end[k];
			continue;
		}
		if (!h->lsf) {
			a = mp3_place[p];
			b = (1 << 30) - a;
		} else if (p) {
			int q = (p + 1) >> 1 << (g->comp & 1);

			q = (int)(mp3_root[-q & 3] >> ((q + 3) >> 2));
			if (p & 1)
				a = q;
			else
				b = q;
		}
		if (h->mode & 2) {	/* and the root of a half back */
			a = (s32)((u64)(u32)a * mp3_root[2] >> 30);
			b = (s32)((u64)(u32)b * mp3_root[2] >> 30);
		}
		for (; i < g->end[k]; i++) {
			r[i] = mul30(l[i], b);
			l[i] = mul30(l[i], a);
		}
	}
	s->top[0] = s->top[1] = top;
}

/* The three short blocks, from one after the other to side by side. */
static void order(const struct part *g, s32 *x, int *top)
{
	s32 t[576];
	int k = g->longs, at = k ? g->end[k - 1] : 0, i, n;

	for (; k < g->bands && at < *top; k += 3) {
		n = g->end[k] - at;
		for (i = 0; i < n; i++) {
			t[i * 3]     = x[at + i];
			t[i * 3 + 1] = x[at + n + i];
			t[i * 3 + 2] = x[at + n * 2 + i];
		}
		memcpy(x + at, t, (size_t)n * 3 * sizeof(*t));
		at += n * 3;
	}
	if (*top < at)
		*top = at;
}

static void alias(s32 *x, int bands)
{
	int b, i;

	for (b = 1; b < bands; b++)
		for (i = 0; i < 8; i++) {
			s32 *u = x + b * 18 - 1 - i, *d = x + b * 18 + i;
			s64 p = *u, q = *d;
			const s32 *c = mp3_alias[i];

			*u = (s32)((p * c[0] - q * c[1]) >> 30);
			*d = (s32)((q * c[0] + p * c[1]) >> 30);
		}
}

/* ------------------------------------------------------------------ *
 * From lines to moments
 * ------------------------------------------------------------------ */
static inline s32 fit(s64 v)
{
	const s32 most = 1 << 29;

	v >>= 30;
	return v > most ? most : v < -most ? -most : (s32)v;
}

static void hybrid(struct mp3_state *s, const struct part *g, int ch)
{
	s32 *x = s->line[ch], *o = s->over[ch], y[36];
	int b, i, k, w, bands = (s->top[ch] + 17) / 18;

	if (g->type != 2 || g->mixed) {
		/* Half of eight lines of the last one reach into the next. */
		if (g->type != 2)
			bands += bands < 32;
		alias(x, g->type == 2 ? g->mixed : bands);
		if (g->type == 2 && bands < g->mixed)
			bands = g->mixed;
	}
	for (b = 0; b < 32; b++, x += 18, o += 18) {
		int type = b < g->mixed ? 0 : g->type;

		if (b >= bands) {
			memset(y, 0, sizeof(y));
		} else if (type != 2) {
			const s32 *shape = mp3_shape[type];

			for (i = 0; i < 18; i++) {
				const s32 *c = mp3_cos36[i];
				s64 sum = 0;
				s32 v;

				for (k = 0; k < 18; k++)
					sum += (s64)x[k] * c[k];
				v = fit(sum);
				if (i < 9) {
					y[i] = mul30(v, shape[i]);
					y[17 - i] = -mul30(v, shape[17 - i]);
				} else {
					y[i + 9] = mul30(v, shape[i + 9]);
					y[44 - i] = mul30(v, shape[44 - i]);
				}
			}
		} else {
			const s32 *shape = mp3_shape[2];

			memset(y, 0, sizeof(y));
			for (w = 0; w < 3; w++)
				for (i = 0; i < 6; i++) {
					s32 *z = y + 6 + w * 6, v;
					int p = i < 3 ? i : i + 3;
					int q = i < 3 ? 5 - i : 14 - i;
					s64 sum = 0;

					for (k = 0; k < 6; k++)
						sum += (s64)x[k * 3 + w] *
						       mp3_cos12[i][k];
					v = fit(sum);
					z[p] += mul30(v, shape[p]);
					v = mul30(v, shape[q]);
					z[q] += i < 3 ? -v : v;
				}
		}
		for (i = 0; i < 18; i++) {
			s32 v = y[i] + o[i];

			s->band[i][b] = b & i & 1 ? -v : v;
			o[i] = y[i + 18];
		}
	}
}

/* ------------------------------------------------------------------ *
 * From bands to sound
 * ------------------------------------------------------------------ */
static inline s32 plus(s32 a, s32 b) { return (s32)((u32)a + (u32)b); }

/* out[m] = the sum of in[k] cos(pi (2k + 1) m / 2n): the even ones are the
 * same for half as many, and so, nearly, are the odd ones. */
static void cosines(s32 *x, int n, const s32 *half)
{
	s32 a[16], b[17];
	int i, h = n / 2;

	for (i = 0; i < h; i++) {
		s32 p = x[i], q = x[n - 1 - i];

		a[i] = plus(p, q);
		b[i] = (s32)(((s64)p - q) * half[i] >> 27);
	}
	if (h > 1) {
		cosines(a, h, half + h);
		cosines(b, h, half + h);
	}
	b[h] = 0;
	for (i = 0; i < h; i++) {
		x[i * 2] = a[i];
		x[i * 2 + 1] = plus(b[i], b[i + 1]);
	}
}

static void synth(struct mp3_state *s, int ch, s32 *band, s16 *out)
{
	s32 (*x)[32] = s->x[ch];
	int turn = s->turn, i, j;

	for (i = 0; i < 32; i++)
		band[i] >>= 2;		/* room for the sums */
	cosines(band, 32, mp3_half);
	memcpy(x[turn], band, 32 * sizeof(*band));
	for (i = 0; i < 32; i++) {
		int e = i < 16 ? 16 + i : 48 - i, o = i < 16 ? 16 - i : i - 16;
		s64 sum = 0, odd = 0;

		for (j = 0; j < 16; j += 4) {
			int n = i + j * 32;
			const s32 *w = mp3_window;

#define W(n) w[(n) > 256 ? 512 - (n) : (n)]
#define X(j) x[(turn + (j)) & 15]
			if (e < 32)
				sum += (s64)W(n) * X(j)[e] -
				       (s64)W(n + 64) * X(j + 2)[e];
			odd += (s64)W(n + 32) * X(j + 1)[o] -
			       (s64)W(n + 96) * X(j + 3)[o];
		}
		if (i > 16)
			sum = -sum;
		sum = (sum - odd + (1 << (FULL - 2))) >> (FULL - 2 + 1);
		out[i * 2] = (s16)(sum > 32767 ? 32767 :
				   sum < -32768 ? -32768 : sum);
	}
}

/* ------------------------------------------------------------------ *
 * One part
 * ------------------------------------------------------------------ */
static void decode(struct mp3 *m, u32 at)
{
	struct mp3_state *s = m->s;
	const u8 *p = m->d + m->part[at];
	struct part g[2][2];
	struct head h;
	struct bits b;
	u32 back, len, from, end;
	int half, halves, ch, chs, i, share[2] = { 0, 0 };

	memset(s->pcm, 0, sizeof(s->pcm));
	if (!head(p, m->n - m->part[at], &h))
		return;			/* it was one when it was opened */
	b.p = p + 4 + 2 * h.crc;
	b.at = 0;
	halves = h.lsf ? 1 : 2;
	chs = h.mono ? 1 : 2;
	back = get(&b, h.lsf ? 8 : 9);
	get(&b, h.lsf ? chs : h.mono ? 5 : 3);
	if (!h.lsf)
		for (ch = 0; ch < chs; ch++)
			share[ch] = (int)get(&b, 4);
	for (half = 0; half < halves; half++)
		for (ch = 0; ch < chs; ch++)
			side(&b, &h, &g[half][ch], half ? share[ch] : 0);

	/* Its bits start in what the ones before have left over. */
	p = b.p + h.side;
	len = h.len - (u32)(4 + 2 * h.crc + h.side);
	if (s->have > KEEP) {
		memmove(s->main, s->main + s->have - KEEP, KEEP);
		s->have = KEEP;
	}
	from = back <= s->have ? s->have - back : ~0u;
	memcpy(s->main + s->have, p, len);
	s->have += len;
	memset(s->main + s->have, 0, 16);
	b.p = s->main;
	b.at = from * 8;

	for (half = 0; half < halves; half++) {
		for (ch = 0; ch < chs; ch++) {
			struct part *q = &g[half][ch];

			end = b.at + q->bits;
			if (from == ~0u || end > s->have * 8) {
				/* It is not all there. */
				from = ~0u;
				memset(s->line[ch], 0, sizeof(s->line[ch]));
				s->top[ch] = 0;
				continue;
			}
			factors(&b, &h, q, s->scf[ch], ch ? s->place : NULL);
			lines(&b, end, &h, q, s->scf[ch], s->line[ch],
			      &s->top[ch]);
			b.at = end;
		}
		if (h.mode)
			stereo(s, &h, &g[half][1]);
		for (ch = 0; ch < chs; ch++) {
			struct part *q = &g[half][ch];

			if (q->type == 2)
				order(q, s->line[ch], &s->top[ch]);
			hybrid(s, q, ch);
			for (i = 0; i < 18; i++) {
				s->turn = (s->turn - 1) & 15;
				synth(s, ch, s->band[i], s->pcm +
				      (half * 18 + i) * 64 + ch);
			}
			s->turn = (s->turn + 18) & 15;
		}
		s->turn = (s->turn - 18) & 15;
	}
	if (h.mono)
		for (i = 0; i < halves * 576; i++)
			s->pcm[i * 2 + 1] = s->pcm[i * 2];
}

/* ------------------------------------------------------------------ *
 * The file
 * ------------------------------------------------------------------ */
static u32 be(const u8 *p, int n)
{
	u32 v = 0;

	while (n--)
		v = v << 8 | *p++;
	return v;
}

static u32 seven(const u8 *p)		/* bits in each byte */
{
	return (u32)(p[0] & 127) << 21 | (u32)(p[1] & 127) << 14 |
	       (u32)(p[2] & 127) << 7 | (p[3] & 127);
}

/* How much there is before the sound. */
static u32 tags(const u8 *d, u32 n)
{
	u32 at = 0, len;

	while (n - at > 10 && !memcmp(d + at, "ID3", 3) && d[at + 3] < 5 &&
	       d[at + 3] > 1) {
		len = 10 + seven(d + at + 6) + (d[at + 5] & 0x10 ? 10 : 0);
		if (len > n - at)
			return n;
		at += len;
	}
	return at;
}

static u32 put(char *out, u32 k, u32 room, u32 c)
{
	if (c < 32 || (c >= 0xd800 && c < 0xe000))
		return k;
	if (c < 0x80 && k + 1 < room) {
		out[k++] = (char)c;
	} else if (c >= 0x80 && c < 0x800 && k + 2 < room) {
		out[k++] = (char)(0xc0 | c >> 6);
		out[k++] = (char)(0x80 | (c & 63));
	} else if (c >= 0x800 && k + 3 < room) {
		out[k++] = (char)(0xe0 | c >> 12);
		out[k++] = (char)(0x80 | (c >> 6 & 63));
		out[k++] = (char)(0x80 | (c & 63));
	}
	return k;
}

/* What is written there, in one of four ways, as UTF-8. */
static void text(const u8 *p, u32 n, int how, char *out, u32 room)
{
	int big = how == 2;
	u32 i = 0, k = 0;

	if (how == 1 && n >= 2) {
		big = p[0] == 0xfe;
		i = 2;
	}
	if (how == 1 || how == 2) {
		for (; i + 1 < n; i += 2) {
			u32 c = big ? (u32)p[i] << 8 | p[i + 1] :
				(u32)p[i + 1] << 8 | p[i];

			if (!c)
				break;
			k = put(out, k, room, c);
		}
	} else if (how == 3) {
		for (; i < n && p[i] && k + 1 < room; i++)
			if (p[i] >= 32)
				out[k++] = (char)p[i];
		/* Not half a letter at the end. */
		if (i < n && p[i]) {
			while (k && (out[k - 1] & 0xc0) == 0x80)
				k--;
			if (k && out[k - 1] & 0x80)
				k--;
		}
	} else {
		for (; i < n && p[i]; i++)
			k = put(out, k, room, p[i]);
	}
	while (k && out[k - 1] == ' ')
		k--;
	out[k] = 0;
}

static void names(struct mp3 *m)
{
	const u8 *d = m->d;
	u32 at = 10, end, len, id;
	int old;

	if (m->n > 128 && !memcmp(d + m->n - 128, "TAG", 3)) {
		text(d + m->n - 125, 30, 0, m->title, sizeof(m->title));
		text(d + m->n - 95, 30, 0, m->artist, sizeof(m->artist));
	}
	if (m->n < 20 || memcmp(d, "ID3", 3) || d[5] & 0xc0)
		return;
	end = tags(d, m->n);
	old = d[3] == 2;		/* three letters, and no flags */
	id = old ? 3 : 4;
	while (at < end && end - at > 10) {
		const u8 *p = d + at;
		char *to = NULL;

		if (!p[0])
			break;
		len = old ? be(p + 3, 3) : d[3] == 4 ? seven(p + 4) :
		      be(p + 4, 4);
		at += old ? 6 : 10;
		if (len > end - at)
			break;
		if (!memcmp(p, old ? "TT2" : "TIT2", id))
			to = m->title;
		else if (!memcmp(p, old ? "TP1" : "TPE1", id))
			to = m->artist;
		if (to && len > 1 && d[at] < 4)
			text(d + at + 1, len - 1, d[at], to,
			     sizeof(m->title));
		at += len;
	}
}

/* The first part of a file is often not sound: it says how long the file is
 * and how much silence whoever made it had to add. */
static int about(struct mp3 *m, const struct head *h, u32 at, u32 *add)
{
	const u8 *p = m->d + at;
	u32 k = (u32)(4 + 2 * h->crc + h->side), flags;

	*add = 0;
	if (h->len > 40 && !memcmp(p + 36, "VBRI", 4))
		return 1;
	if (h->len < k + 8 ||
	    (memcmp(p + k, "Xing", 4) && memcmp(p + k, "Info", 4)))
		return 0;
	flags = be(p + k + 4, 4);
	k += 8 + (flags & 1 ? 4 : 0) + (flags & 2 ? 4 : 0) +
	     (flags & 4 ? 100 : 0) + (flags & 8 ? 4 : 0);
	if (h->len >= k + 24 && p[k] >= 'A') {
		m->skip = (be(p + k + 21, 3) >> 12) + 529;
		*add = be(p + k + 21, 3) & 0xfff;
	}
	return 1;
}

int is_mp3(const u8 *d, u32 n)
{
	u32 at = tags(d, n), i;
	struct head h;

	if (at >= n)
		return 0;
	if (!at)
		return starts(d, n, 0, &h);
	for (i = 0; i < 4096 && at < n; i++, at++)
		if (starts(d, n, at, &h))
			return 1;
	return 0;
}

/* Finds the next part, from `at` on. `like`: one that it has to go with. */
static u32 next(const struct mp3 *m, u32 at, u32 like, struct head *h)
{
	const u8 *d = m->d;

	if (like != ~0u && at < m->n && head(d + at, m->n - at, h) &&
	    alike(d + like, d + at))
		return h->len <= m->n - at ? at : ~0u;
	for (; at < m->n && m->n - at > 4; at++)
		if (d[at] == 0xff && starts(d, m->n, at, h) &&
		    (like == ~0u || alike(d + like, d + at)))
			return at;
	return ~0u;
}

int mp3_open(struct mp3 *m, const u8 *d, u32 n)
{
	u32 at, first, add, sum = 0, k;
	struct head h;

	memset(m, 0, sizeof(*m));
	m->d = d;
	m->n = n;
	first = next(m, tags(d, n), ~0u, &h);
	if (first == ~0u)
		return 0;
	m->rate = h.hz;
	m->channels = h.mono ? 1 : 2;
	m->each = h.lsf ? 576 : 1152;
	at = first;
	if (about(m, &h, at, &add))
		at += h.len;
	first = at;
	for (k = 0; (at = next(m, at, k ? first : ~0u, &h)) != ~0u; k++) {
		if (!k)
			first = at;
		at += h.len;
	}
	if (!k || k > 0xffffffffu / 1152 / 2)
		return 0;
	m->part = big_alloc(k * sizeof(u32));
	m->s = kcalloc(1, sizeof(*m->s));
	m->aside = kcalloc(1, sizeof(*m->s));
	if (!m->part || !m->s || !m->aside) {
		m->parts = k;
		mp3_close(m);
		return 0;
	}
	at = first;
	for (m->parts = 0; m->parts < k; m->parts++) {
		at = next(m, at, first, &h);
		m->part[m->parts] = at;
		sum += h.kbits;
		at += h.len;
	}
	m->kbits = (int)(sum / k);
	m->frames = k * m->each;
	if (m->skip + add < m->frames + 529)
		m->frames -= m->skip + add > 529 ? m->skip + add - 529 : 0;
	else
		m->skip = 0;
	names(m);
	return 1;
}

void mp3_close(struct mp3 *m)
{
	if (m->part)
		big_free(m->part, m->parts * sizeof(u32));
	kfree(m->s);
	kfree(m->aside);
	m->part = NULL;
	m->s = m->aside = NULL;
}

void mp3_seek(struct mp3 *m, u32 frame)
{
	u32 p, q, have = 0;
	struct head h;

	m->at = frame < m->frames ? frame : m->frames;
	p = (m->skip + m->at) / m->each;
	if (p > m->parts)
		p = m->parts;
	m->next = p;
	memset(m->s, 0, sizeof(*m->s));
	/* It sounds right after the one before it, and that needs what those
	 * before that have left over. */
	q = p ? p - 1 : 0;
	while (q && have < KEEP) {
		q--;
		head(m->d + m->part[q], m->n - m->part[q], &h);
		have += h.len - (u32)(4 + 2 * h.crc + h.side);
	}
	for (; q < p; q++)
		decode(m, q);
}

u32 mp3_read(struct mp3 *m, s16 *out)
{
	u32 off, n;

	for (;;) {
		if (m->at >= m->frames)
			return 0;
		off = m->skip + m->at - m->next * m->each;
		if (m->next < m->parts)
			decode(m, m->next);
		else
			memset(m->s->pcm, 0, sizeof(m->s->pcm));
		m->next++;
		if (off < m->each)
			break;
	}
	n = m->each - off;
	if (n > m->frames - m->at)
		n = m->frames - m->at;
	memcpy(out, m->s->pcm + off * 2, (size_t)n * 4);
	m->at += n;
	return n;
}

int mp3_loud(const struct mp3 *m, u32 frame)
{
	static s16 out[MP3_MOST * 2];
	struct mp3 a = *m;
	u32 i, n;
	int best = 0;

	a.s = m->aside;
	mp3_seek(&a, frame);
	n = mp3_read(&a, out);
	for (i = 0; i < n * 2; i++) {
		int v = out[i] < 0 ? -out[i] : out[i];

		if (v > best)
			best = v;
	}
	return best;
}
