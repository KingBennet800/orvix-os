/* Orvix OS - LZW, fax codes and the rest of the older packings
 *
 * Whatever comes in, the worst that comes out is nonsense of a limited
 * size: `grow` has a ceiling, and every loop eats input.
 */
#include "unpack.h"
#include "picture.h"

/* ------------------------------------------------------------------ *
 * Room for what comes out
 * ------------------------------------------------------------------ */
#define SMALL 32768			/* more than this comes in pages */

void gr_init(struct grow *g, u32 max)
{
	memset(g, 0, sizeof(*g));
	g->max = max;
}

static void let_go(u8 *p, u32 cap)
{
	if (cap > SMALL)
		big_free(p, cap);
	else
		kfree(p);
}

void gr_free(struct grow *g)
{
	if (g->p)
		let_go(g->p, g->cap);
	g->p = NULL;
	g->n = g->cap = 0;
}

static int gr_room(struct grow *g, u32 n)
{
	u32 cap = g->cap ? g->cap : 1024;
	u8 *q;

	if (g->full || n > g->max || g->n > g->max - n) {
		g->full = 1;
		return 0;
	}
	if (g->n + n <= g->cap)
		return 1;
	while (cap < g->n + n)
		cap *= 2;
	q = cap > SMALL ? big_alloc(cap) : kmalloc(cap);
	if (!q) {
		g->full = 1;
		return 0;
	}
	if (g->p) {
		memcpy(q, g->p, g->n);
		let_go(g->p, g->cap);
	}
	g->p = q;
	g->cap = cap;
	return 1;
}

int gr_put(struct grow *g, const u8 *p, u32 n)
{
	if (!gr_room(g, n))
		return 0;
	memcpy(g->p + g->n, p, n);
	g->n += n;
	return 1;
}

int gr_byte(struct grow *g, u8 c)
{
	if (g->n >= g->cap && !gr_room(g, 1))
		return 0;
	if (g->n >= g->max)
		return 0;
	g->p[g->n++] = c;
	return 1;
}

/* ------------------------------------------------------------------ *
 * The easy ones
 * ------------------------------------------------------------------ */
struct whole { const u8 *p; u32 n; struct grow *g; };

static int fl_more(void *ctx, const u8 **p, const u8 **end)
{
	struct whole *w = ctx;

	*p = w->p;
	*end = w->p + w->n;
	w->p += w->n;
	if (!w->n)
		return 0;
	w->n = 0;
	return 1;
}

static int fl_out(void *ctx, const u8 *p, u32 n)
{
	return gr_put(((struct whole *)ctx)->g, p, n);
}

void un_flate(const u8 *p, u32 n, struct grow *g)
{
	struct whole w = { p, n, g };
	struct inflate_io io = { fl_more, fl_out, &w };

	while (w.n && (*w.p == '\r' || *w.p == '\n')) {	/* some leave a line end first */
		w.p++;
		w.n--;
	}
	inflate(&io, 1);
}

void un_runs(const u8 *p, u32 n, struct grow *g)
{
	const u8 *end = p + n;

	while (p < end && !g->full) {
		u32 c = *p++, k;

		if (c < 128) {
			k = c + 1;
			if (k > (u32)(end - p))
				k = (u32)(end - p);
			gr_put(g, p, k);
			p += k;
		} else if (c > 128 && p < end) {
			for (k = 257 - c; k; k--)
				gr_byte(g, *p);
			p++;
		}
	}
}

void un_ascii85(const u8 *p, u32 n, struct grow *g)
{
	const u8 *end = p + n;
	u32 v = 0;
	int k = 0, i;

	for (; p < end && *p != '~' && !g->full; p++) {
		if (*p == 'z' && !k) {
			gr_put(g, (const u8 *)"\0\0\0\0", 4);
			continue;
		}
		if (*p < '!' || *p > 'u')
			continue;
		v = v * 85 + (*p - 33u);
		if (++k == 5) {
			for (i = 24; i >= 0; i -= 8)
				gr_byte(g, (u8)(v >> i));
			v = 0;
			k = 0;
		}
	}
	if (k > 1) {
		for (i = k; i < 5; i++)
			v = v * 85 + 84;
		for (i = 0; i < k - 1; i++)
			gr_byte(g, (u8)(v >> (24 - i * 8)));
	}
}

void un_hex(const u8 *p, u32 n, struct grow *g)
{
	int hi = -1;

	for (; n && *p != '>' && !g->full; p++, n--) {
		int c = *p, v = c >= '0' && c <= '9' ? c - '0' :
			(c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 87 : -1;

		if (v < 0)
			continue;
		if (hi < 0) {
			hi = v;
		} else {
			gr_byte(g, (u8)(hi << 4 | v));
			hi = -1;
		}
	}
	if (hi >= 0)
		gr_byte(g, (u8)(hi << 4));
}

/* ------------------------------------------------------------------ *
 * LZW, the longest bits first
 * ------------------------------------------------------------------ */
struct lzw { u16 prev[4096]; u8 last[4096], first[4096], out[4097]; };

void un_lzw(const u8 *p, u32 n, struct grow *g, int early)
{
	const u8 *end = p + n;
	struct lzw *t = kmalloc(sizeof(*t));
	u32 bits = 0;
	int nb = 0, size = 9, next = 258, old = -1, i;

	if (!t)
		return;
	for (i = 0; i < 256; i++) {
		t->prev[i] = 0;
		t->last[i] = t->first[i] = (u8)i;
	}
	while (!g->full) {
		int c, k, at = 4097;

		while (nb < size) {
			if (p >= end)
				goto out;
			bits = bits << 8 | *p++;
			nb += 8;
		}
		c = (int)(bits >> (nb - size)) & ((1 << size) - 1);
		nb -= size;
		if (c == 257)
			break;
		if (c == 256) {
			size = 9;
			next = 258;
			old = -1;
			continue;
		}
		if (old < 0) {
			if (c > 255)
				break;
			gr_byte(g, (u8)c);
			old = c;
			continue;
		}
		if (c > next || (c == next && next >= 4096))
			break;
		k = c;
		if (c == next) {
			t->out[--at] = t->first[old];
			k = old;
		}
		for (; k > 257; k = t->prev[k])
			t->out[--at] = t->last[k];
		t->out[--at] = (u8)k;
		gr_put(g, t->out + at, (u32)(4097 - at));
		if (next < 4096) {
			t->prev[next] = (u16)old;
			t->first[next] = t->first[old];
			t->last[next] = (u8)k;
			next++;
		}
		if (next + early >= 1 << size && size < 12)
			size++;
		old = c;
	}
out:
	kfree(t);
}

/* ------------------------------------------------------------------ *
 * Fax
 *
 * Each code is written here with a 1 in front of it, which says how long
 * it is. First the runs of 0 to 63, then in steps of 64.
 * ------------------------------------------------------------------ */
static const u16 white[104] = {
	309, 71, 23, 24, 27, 28, 30, 31, 51, 52, 39,
	40, 72, 67, 116, 117, 106, 107, 167, 140, 136, 151,
	131, 132, 168, 171, 147, 164, 152, 258, 259, 282, 283,
	274, 275, 276, 277, 278, 279, 296, 297, 298, 299, 300,
	301, 260, 261, 266, 267, 338, 339, 340, 341, 292, 293,
	344, 345, 346, 347, 330, 331, 306, 307, 308, 59, 50,
	87, 183, 310, 311, 356, 357, 360, 359, 716, 717, 722,
	723, 724, 725, 726, 727, 728, 729, 730, 731, 664, 665,
	666, 88, 667, 2056, 2060, 2061, 4114, 4115, 4116, 4117, 4118,
	4119, 4124, 4125, 4126, 4127,
};
static const u16 black[104] = {
	1079, 10, 7, 6, 11, 19, 18, 35, 69, 68, 132,
	133, 135, 260, 263, 536, 1047, 1048, 1032, 2151, 2152, 2156,
	2103, 2088, 2071, 2072, 4298, 4299, 4300, 4301, 4200, 4201, 4202,
	4203, 4306, 4307, 4308, 4309, 4310, 4311, 4204, 4205, 4314, 4315,
	4180, 4181, 4182, 4183, 4196, 4197, 4178, 4179, 4132, 4151, 4152,
	4135, 4136, 4184, 4185, 4139, 4140, 4186, 4198, 4199, 1039, 4296,
	4297, 4187, 4147, 4148, 4149, 8300, 8301, 8266, 8267, 8268, 8269,
	8306, 8307, 8308, 8309, 8310, 8311, 8274, 8275, 8276, 8277, 8282,
	8283, 8292, 8293, 2056, 2060, 2061, 4114, 4115, 4116, 4117, 4118,
	4119, 4124, 4125, 4126, 4127,
};

#define LOOK 13
struct bits {
	const u8 *p, *end;
	u32 v;
	int n, over;
	u16 *run[2];			/* length << 7 | which + 1 */
	int bad;
};

static u32 peek(struct bits *b, int n)
{
	while (b->n < n) {
		b->v = b->v << 8 | (b->p < b->end ? *b->p : 0);
		if (b->p >= b->end)
			b->over++;
		else
			b->p++;
		b->n += 8;
	}
	return b->v >> (b->n - n) & ((1u << n) - 1);
}

static void skip(struct bits *b, int n) { b->n -= n; }

static void look_make(u16 *t, const u16 *codes)
{
	int i, len;

	memset(t, 0, 2u << LOOK);
	for (i = 0; i < 104; i++) {
		u32 c = codes[i], at, k;

		for (len = 0; c >> (len + 1); len++)
			;
		at = (c - (1u << len)) << (LOOK - len);
		for (k = 0; k < 1u << (LOOK - len); k++)
			t[at + k] = (u16)(len << 7 | (i + 1));
	}
}

static int a_run(struct bits *b, int black)
{
	int all = 0, i, e;

	for (;;) {
		e = b->run[black][peek(b, LOOK)];
		if (!e) {
			b->bad = 1;
			return all;
		}
		skip(b, e >> 7);
		i = (e & 127) - 1;
		if (i < 64)
			return all + i;
		all += (i - 63) * 64;
		if (all > 1 << 20) {
			b->bad = 1;
			return 0;
		}
	}
}

/* `was` and `now` hold where the colour changes, ending in `cols` a few
 * times over. */
static int row_2d(struct bits *b, const int *was, int *now, int cols)
{
	int a = 0, n = 0, k = 0, black = 0, first = 1;

	while (a < cols) {
		int b1, b2, d;
		u32 v;

		/* The next change above, to the other colour than ours. */
		while (k > 0 && was[k - 1] > a)
			k--;
		while (was[k] < cols && (was[k] < a || (was[k] == a &&
							!first)))
			k++;
		if ((k & 1) != black && was[k] < cols)
			k++;
		b1 = was[k];
		b2 = b1 < cols ? was[k + 1] : cols;
		v = peek(b, 7);
		if (v & 64) {
			skip(b, 1);
			d = 0;
		} else if (v >> 4 == 3 || v >> 4 == 2) {
			skip(b, 3);
			d = v >> 4 == 3 ? 1 : -1;
		} else if (v >> 4 == 1) {	/* two runs, as they are */
			int r1, r2;

			skip(b, 3);
			r1 = a_run(b, black);
			r2 = a_run(b, !black);
			if (b->bad)
				return -1;
			if (r1 > cols - a)
				r1 = cols - a;
			a += r1;
			now[n++] = a;
			if (r2 > cols - a)
				r2 = cols - a;
			a += r2;
			now[n++] = a;
			first = 0;
			if (n > cols)
				return -1;
			continue;
		} else if (v >> 3 == 1) {	/* past it */
			skip(b, 4);
			a = b2;
			first = 0;
			continue;
		} else if (v >> 1 == 3 || v >> 1 == 2) {
			skip(b, 6);
			d = v >> 1 == 3 ? 2 : -2;
		} else if (v == 3 || v == 2) {
			skip(b, 7);
			d = v == 3 ? 3 : -3;
		} else {
			return -1;
		}
		d += b1;
		if (d < a)
			d = a;
		if (d > cols)
			d = cols;
		a = d;
		now[n++] = a;
		black = !black;
		first = 0;
		if (n > cols)
			return -1;
	}
	return n;
}

static int row_1d(struct bits *b, int *now, int cols)
{
	int a = 0, n = 0, black = 0;

	while (a < cols && n <= cols) {
		int r = a_run(b, black);

		if (b->bad)
			return -1;
		a = r > cols - a ? cols : a + r;
		now[n++] = a;
		black = !black;
	}
	return n;
}

static void row_out(const int *now, int n, int cols, u8 *row, struct grow *g,
		    int black1)
{
	u32 len = (u32)(cols + 7) / 8, i;
	int k, x;

	memset(row, 0, len);
	for (k = 0; k < n; k += 2) {
		int to = k + 1 < n ? now[k + 1] : cols;

		for (x = now[k]; x < to; ) {
			if (!(x & 7) && to - x >= 8) {
				row[x >> 3] = 255;
				x += 8;
			} else {
				row[x >> 3] |= (u8)(128 >> (x & 7));
				x++;
			}
		}
	}
	if (!black1)
		for (i = 0; i < len; i++)
			row[i] = (u8)~row[i];
	gr_put(g, row, len);
}

static int eol(struct bits *b)		/* eleven zeros or more, and a one */
{
	int z = 0;

	if (peek(b, 11))
		return 0;
	while (!peek(b, 1) && b->over < 4 && z++ < 4096)
		skip(b, 1);
	skip(b, 1);
	return b->over < 4;
}

void un_fax(const u8 *p, u32 n, struct grow *g, const struct fax *f)
{
	struct bits b;
	int cols = f->cols, y, *was, *now, k, bad = 0;
	u16 *t;
	u8 *row;

	if (cols < 1 || cols > 32000)
		return;
	memset(&b, 0, sizeof(b));
	b.p = p;
	b.end = p + n;
	t = kmalloc(4u << LOOK);
	was = kmalloc(((u32)cols + 8) * 8);
	row = kmalloc((u32)(cols + 7) / 8);
	if (!t || !was || !row)
		goto out;
	now = was + cols + 8;
	b.run[0] = t;
	b.run[1] = t + (1 << LOOK);
	look_make(b.run[0], white);
	look_make(b.run[1], black);
	for (k = 0; k < 4; k++)
		was[k] = cols;
	for (y = 0; (!f->rows || y < f->rows) && y < 65000 && !g->full; y++) {
		int flat = f->k == 0, r = 0;

		if (b.p >= b.end && b.n < 8 && !f->rows)
			break;
		if (b.over > 4)
			break;
		if (f->k >= 0) {
			while (r < 6 && eol(&b)) {
				r++;
				if (f->k > 0) {
					flat = (int)peek(&b, 1);
					skip(&b, 1);
				}
			}
			if (r > 2)	/* that many in a row is the end */
				break;
			if (f->k > 0 && !r) {
				flat = (int)peek(&b, 1);
				skip(&b, 1);
			}
		} else if (peek(&b, 12) == 1) {
			break;
		}
		if (f->align && !r)
			skip(&b, b.n & 7);
		b.bad = 0;
		k = flat ? row_1d(&b, now, cols) : row_2d(&b, was, now, cols);
		if (k < 0) {
			if (f->k < 0 || ++bad > 100)
				break;
			/* On to the next line's start; this one again. */
			while (b.over < 4 && peek(&b, 11))
				skip(&b, 1);
			for (k = 0; was[k] < cols; k++)
				now[k] = was[k];
		}
		row_out(now, k, cols, row, g, f->black1);
		for (r = 0; r < 4; r++)
			now[k + r] = cols;
		{
			int *s = was;

			was = now;
			now = s;
		}
	}
	if (now < was)
		was = now;
out:
	/* The two halves change places, so the lower one is the block. */
	kfree(t);
	kfree(was);
	kfree(row);
}
