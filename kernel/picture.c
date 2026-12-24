/* Orvix OS - PNG, JPEG and GIF
 *
 * Whatever the kind, rows leave the decoder from top to bottom and go
 * straight into a shrinker that averages them down to the size they will
 * be shown at. A photograph of twelve megapixels shown in a column of
 * text therefore costs about what the column does.
 *
 * Every byte of input is somebody else's. Nothing in it is used as a size
 * or an index before it has been checked, and tools/picture-test.py feeds
 * all of this damaged files under a sanitizer.
 */
#include "picture.h"

#define SIDE_MAX  16384
#define AREA_MAX  (40u * 1000 * 1000)

static u32 be16(const u8 *p) { return (u32)p[0] << 8 | p[1]; }
static u32 be32(const u8 *p) { return be16(p) << 16 | be16(p + 2); }
static u32 le16(const u8 *p) { return (u32)p[1] << 8 | p[0]; }

static int sane(u32 w, u32 h)
{
	return w && h && w <= SIDE_MAX && h <= SIDE_MAX && w * h <= AREA_MAX;
}

/* ------------------------------------------------------------------ *
 * Shrinking
 *
 * Widths are measured so that one pixel of the result is `sw` wide and one
 * of the source is `tw`. Everything then divides exactly.
 * ------------------------------------------------------------------ */
void pic_row(struct pic_out *o, const u8 *p)
{
	u32 *l = o->line, sw = (u32)o->sw, tw = (u32)o->tw;
	u32 sh = (u32)o->sh, th = (u32)o->th, x, pos, left;
	int c;

	if (o->y >= o->sh)
		return;
	work_beat();
	memset(l, 0, tw * 16);
	for (x = 0; x < sw; x++, p += 4) {
		u32 a = p[3], v[4], at = x * tw, d = at / sw * 4;
		u32 k = (d / 4 + 1) * sw - at;

		v[0] = p[0]; v[1] = p[1]; v[2] = p[2]; v[3] = a;
		if (a != 255) {
			o->alpha = 1;
			for (c = 0; c < 3; c++)
				v[c] = (v[c] * a + 127) / 255;
		}
		if (k >= tw) {
			for (c = 0; c < 4; c++)
				l[d + (u32)c] += v[c] * tw;
		} else {
			for (c = 0; c < 4; c++) {
				l[d + (u32)c] += v[c] * k;
				l[d + 4 + (u32)c] += v[c] * (tw - k);
			}
		}
	}
	for (x = 0; x < tw * 4; x++)		/* four bits to spare */
		l[x] = (l[x] * 16 + sw / 2) / sw;

	pos = (u32)o->y++ * th;
	for (left = th; left; ) {
		u32 ty = pos / sh, k = (ty + 1) * sh - pos;

		if (k > left)
			k = left;
		for (x = 0; x < tw * 4; x++)
			o->acc[x] += l[x] * k;
		pos += k;
		left -= k;
		if (pos % sh == 0) {
			u32 *q = o->dst + ty * tw, *a = o->acc, m = sh * 16;

			for (x = 0; x < tw; x++, a += 4)
				q[x] = (a[3] + m / 2) / m << 24 |
				       (a[0] + m / 2) / m << 16 |
				       (a[1] + m / 2) / m << 8 |
				       (a[2] + m / 2) / m;
			memset(o->acc, 0, tw * 16);
		}
	}
}

/* ------------------------------------------------------------------ *
 * PNG
 * ------------------------------------------------------------------ */
struct png {
	const u8 *src;
	u32 n, at;
	int w, h, depth, type, lace;
	int chans;
	u8  pal[256][4];
	int key;			/* one colour is see-through */
	u32 keyv[3];
	u8  *cur, *prev;		/* w * 8 + 1 at most */
	u32 rowb, have;
	int pass, pw, ph, py;
	u8  *full;			/* interlaced: all of it, RGBA */
	u8  *rgba;
	struct pic_out *o;
};

static const u8 lace_x[] = { 0, 4, 0, 2, 0, 1, 0 };
static const u8 lace_y[] = { 0, 0, 4, 0, 2, 0, 1 };
static const u8 lace_dx[] = { 8, 8, 4, 4, 2, 2, 1 };
static const u8 lace_dy[] = { 8, 8, 8, 4, 4, 2, 2 };

/* Set up the next pass that has anything in it. */
static int png_pass(struct png *g)
{
	for (; g->pass < 7; g->pass++) {
		int k = g->pass;

		g->pw = (g->w - lace_x[k] + lace_dx[k] - 1) / lace_dx[k];
		g->ph = (g->h - lace_y[k] + lace_dy[k] - 1) / lace_dy[k];
		if (g->pw > 0 && g->ph > 0) {
			g->py = 0;
			g->rowb = ((u32)g->pw * (u32)(g->chans * g->depth) +
				   7) / 8;
			memset(g->prev, 0, g->rowb + 1);
			return 1;
		}
	}
	return 0;
}

static void png_unfilter(struct png *g)
{
	u8 *c = g->cur + 1, *b = g->prev + 1;
	u32 bpp = (u32)(g->chans * g->depth + 7) / 8, i;

	for (i = 0; i < g->rowb; i++) {
		int l = i >= bpp ? c[i - bpp] : 0, u = b[i];
		int ul = i >= bpp ? b[i - bpp] : 0, p;

		switch (g->cur[0]) {
		case 1: c[i] = (u8)(c[i] + l); break;
		case 2: c[i] = (u8)(c[i] + u); break;
		case 3: c[i] = (u8)(c[i] + (l + u) / 2); break;
		case 4: {
			int pa = u - ul, pb = l - ul, pc = pa + pb;

			pa = pa < 0 ? -pa : pa;
			pb = pb < 0 ? -pb : pb;
			pc = pc < 0 ? -pc : pc;
			p = pa <= pb && pa <= pc ? l : pb <= pc ? u : ul;
			c[i] = (u8)(c[i] + p);
		}
		}
	}
}

static void png_expand(struct png *g)
{
	const u8 *c = g->cur + 1;
	u8 *q = g->rgba;
	int x, k;

	for (x = 0; x < g->pw; x++, q += 4) {
		u32 v[4] = { 0, 0, 0, 0 };

		for (k = 0; k < g->chans; k++) {
			u32 i = (u32)(x * g->chans + k);

			if (g->depth == 8)
				v[k] = c[i];
			else if (g->depth == 16)
				v[k] = be16(c + i * 2);
			else
				v[k] = (u32)c[i * (u32)g->depth / 8] >>
				       (8 - g->depth - (int)(i *
					(u32)g->depth % 8)) &
				       ((1u << g->depth) - 1);
		}
		if (g->type == 3) {
			memcpy(q, g->pal[v[0]], 4);
			continue;
		}
		q[3] = 255;
		if (g->key && v[0] == g->keyv[0] &&
		    (g->type == 0 || (v[1] == g->keyv[1] &&
				      v[2] == g->keyv[2])))
			q[3] = 0;
		for (k = 0; k < g->chans; k++)
			if (g->depth == 16)
				v[k] >>= 8;
			else if (g->depth < 8)
				v[k] = v[k] * 255 / ((1u << g->depth) - 1);
		if (g->chans < 3) {
			q[0] = q[1] = q[2] = (u8)v[0];
			if (g->chans == 2)
				q[3] = (u8)v[1];
		} else {
			q[0] = (u8)v[0];
			q[1] = (u8)v[1];
			q[2] = (u8)v[2];
			if (g->chans == 4)
				q[3] = (u8)v[3];
		}
	}
}

static int png_out(void *ctx, const u8 *p, u32 n)
{
	struct png *g = ctx;

	while (n) {
		u32 k = g->rowb + 1 - g->have;
		u8 *t;

		if (k > n)
			k = n;
		memcpy(g->cur + g->have, p, k);
		g->have += k;
		p += k;
		n -= k;
		if (g->have <= g->rowb)
			return 1;
		g->have = 0;
		png_unfilter(g);
		png_expand(g);
		t = g->cur;
		g->cur = g->prev;
		g->prev = t;
		if (!g->lace) {
			pic_row(g->o, g->rgba);
			if (++g->py >= g->h)
				return 0;
			continue;
		}
		{
			u32 *d = (u32 *)g->full + (u32)(lace_y[g->pass] +
				 g->py * lace_dy[g->pass]) * (u32)g->w +
				 lace_x[g->pass];
			int x;

			for (x = 0; x < g->pw; x++, d += lace_dx[g->pass])
				memcpy(d, g->rgba + x * 4, 4);
		}
		if (++g->py >= g->ph) {
			g->pass++;
			if (!png_pass(g))
				return 0;
		}
	}
	return 1;
}

/* The next chunk that matters. IDAT's data, wherever the pieces are, is
 * one stream. */
static int png_more(void *ctx, const u8 **p, const u8 **end)
{
	struct png *g = ctx;

	while (g->n - g->at >= 12) {
		const u8 *c = g->src + g->at;
		u32 len = be32(c), i;

		if (len > g->n - g->at - 8)
			len = g->n - g->at - 8;		/* it was cut */
		c += 4;
		g->at += 8 + len;
		g->at += g->n - g->at < 4 ? g->n - g->at : 4;
		if (!memcmp(c, "IDAT", 4)) {
			if (!len)
				continue;
			*p = c + 4;
			*end = *p + len;
			return 1;
		}
		if (!memcmp(c, "IEND", 4))
			return 0;
		c += 4;
		if (!memcmp(c - 4, "PLTE", 4)) {
			for (i = 0; i < len / 3 && i < 256; i++)
				memcpy(g->pal[i], c + i * 3, 3);
		} else if (!memcmp(c - 4, "tRNS", 4)) {
			if (g->type == 3) {
				for (i = 0; i < len && i < 256; i++)
					g->pal[i][3] = c[i];
			} else if (g->type == 0 && len >= 2) {
				g->key = 1;
				g->keyv[0] = be16(c);
			} else if (g->type == 2 && len >= 6) {
				g->key = 1;
				for (i = 0; i < 3; i++)
					g->keyv[i] = be16(c + i * 2);
			}
		}
	}
	return 0;
}

static int is_png(const u8 *s, u32 n)
{
	return n >= 33 && !memcmp(s, "\x89PNG\r\n\x1a\n", 8) &&
	       !memcmp(s + 12, "IHDR", 4);
}

int png_decode(const u8 *src, u32 n, struct pic_out *o)
{
	static const u8 chans[] = { 1, 0, 3, 1, 2, 0, 4 };
	struct png *g = kcalloc(1, sizeof(*g));
	struct inflate_io io = { png_more, png_out, g };
	u32 line = (u32)o->sw * 8 + 16, full = (u32)o->sw * (u32)o->sh * 4;
	int i, d;

	if (!g)
		return 0;
	g->src = src;
	g->n = n;
	g->at = 33;
	g->o = o;
	g->w = g->pw = o->sw;
	g->h = o->sh;
	d = g->depth = src[24];
	g->type = src[25];
	g->lace = src[28];
	g->chans = g->type < 7 ? chans[g->type] : 0;
	for (i = 0; i < 256; i++)
		g->pal[i][3] = 255;
	if (g->chans && (d == 8 || (d == 16 && g->type != 3) ||
			 ((d == 1 || d == 2 || d == 4) &&
			  (g->type == 0 || g->type == 3)))) {
		g->cur = kcalloc(1, line);
		g->prev = kcalloc(1, line);
		g->rgba = kmalloc((u32)g->w * 4);
		if (g->lace)
			g->full = big_alloc(full);
		if (g->cur && g->prev && g->rgba && (!g->lace || g->full)) {
			if (g->lace) {
				memset(g->full, 0, full);
				png_pass(g);
			} else {
				g->rowb = ((u32)g->w * (u32)(g->chans * d) +
					   7) / 8;
			}
			inflate(&io, 1);
			if (g->lace && (g->pass || g->py))
				for (i = 0; i < g->h; i++)
					pic_row(o, g->full + (u32)i * (u32)g->w *
					       4);
		}
	}
	if (g->full)
		big_free(g->full, full);
	kfree(g->rgba);
	kfree(g->prev);
	kfree(g->cur);
	kfree(g);
	return o->y > 0;
}

/* ------------------------------------------------------------------ *
 * GIF, the first frame of it
 * ------------------------------------------------------------------ */
struct gif {
	const u8 *p, *end;		/* data blocks */
	u32 block;			/* left in this one */
	u32 bits;
	int nbits, over;
	u16 prefix[4096];
	u8  suffix[4096], stack[4097];
};

static int gif_code(struct gif *g, int n)
{
	int v;

	while (g->nbits < n) {
		if (!g->block) {
			if (g->p >= g->end || !*g->p) {
				g->over = 1;
				return -1;
			}
			g->block = *g->p++;
		}
		if (g->p >= g->end) {
			g->over = 1;
			return -1;
		}
		g->bits |= (u32)*g->p++ << g->nbits;
		g->nbits += 8;
		g->block--;
	}
	v = (int)(g->bits & ((1u << n) - 1));
	g->bits >>= n;
	g->nbits -= n;
	return v;
}

static int is_gif(const u8 *s, u32 n)
{
	return n >= 14 && (!memcmp(s, "GIF87a", 6) || !memcmp(s, "GIF89a", 6));
}

static int gif_frame(const u8 *p, const u8 *end, const u8 *pal, u32 npal,
		     int clear_ix, u8 *full, int w, int h)
{
	static const u8 from[] = { 0, 4, 2, 1 }, by[] = { 8, 8, 4, 2 };
	struct gif *g;
	int fx, fy, fw, fh, lace, min, size, clear, next, old = -1, first = 0;
	int x = 0, y, pass = 0, any = 0, c;

	if (end - p < 11)
		return 0;
	fx = (int)le16(p);
	fy = (int)le16(p + 2);
	fw = (int)le16(p + 4);
	fh = (int)le16(p + 6);
	lace = p[8] & 0x40;
	if (p[8] & 0x80) {
		npal = 2u << (p[8] & 7);
		pal = p + 9;
		if ((u32)(end - p) < 11 + npal * 3)
			return 0;
		p += npal * 3;
	}
	p += 9;
	min = *p++;
	if (min < 1 || min > 8 || !fw || !fh || !pal)
		return 0;
	g = kmalloc(sizeof(*g));
	if (!g)
		return 0;
	memset(g, 0, sizeof(*g));
	g->p = p;
	g->end = end;
	clear = 1 << min;
	next = clear + 2;
	size = min + 1;
	y = 0;
	while ((c = gif_code(g, size)) >= 0) {
		int in = c, n = 0;

		if (c == clear) {
			next = clear + 2;
			size = min + 1;
			old = -1;
			continue;
		}
		if (c == clear + 1 || c > next || (old < 0 && c >= clear))
			break;
		if (c == next) {		/* not made yet: it is this */
			if (old < 0)
				break;
			g->stack[n++] = (u8)first;
			c = old;
		}
		while (c >= clear) {
			if (n > 4095)
				break;
			g->stack[n++] = g->suffix[c];
			c = g->prefix[c];
		}
		first = c;
		g->stack[n++] = (u8)c;
		while (n && y < fh) {
			u32 ix = g->stack[--n];
			int px = fx + x, py = fy + y;

			if (px < w && py < h && ix < npal &&
			    (int)ix != clear_ix) {
				u8 *q = full + ((u32)py * (u32)w + (u32)px) *
					4;

				memcpy(q, pal + ix * 3, 3);
				q[3] = 255;
			}
			any = 1;
			if (++x < fw)
				continue;
			x = 0;
			if (!lace) {
				y++;
				continue;
			}
			y += by[pass];
			while (y >= fh && pass < 3)
				y = from[++pass];
		}
		if (y >= fh)
			break;
		if (old >= 0 && next < 4096) {
			g->prefix[next] = (u16)old;
			g->suffix[next] = (u8)first;
			if (++next == 1 << size && size < 12)
				size++;
		}
		old = in;
	}
	kfree(g);
	return any;
}

/* On to the next frame: its place, or NULL at the end. `ctl` gets the four
 * bytes that say how long it stays and what becomes of it. */
static const u8 *gif_next(const u8 *p, const u8 *end, u8 *ctl)
{
	memset(ctl, 0, 4);
	while (end - p > 2) {
		if (*p == 0x2c)
			return p + 1;
		if (*p != 0x21)
			break;
		if (p[1] == 0xf9 && end - p > 7 && p[2] == 4)
			memcpy(ctl, p + 3, 4);
		for (p += 2; p < end && *p; p += *p + 1)
			if (end - p <= *p)
				return NULL;
		p++;
	}
	return NULL;
}

/* Past a frame that starts at `p`. */
static const u8 *gif_skip(const u8 *p, const u8 *end)
{
	if (end - p < 11)
		return end;
	if (p[8] & 0x80)
		p += 6u << (p[8] & 7);
	for (p += 10; p < end && *p; p += *p + 1)
		if (end - p <= *p)
			return end;
	return p < end ? p + 1 : end;
}

static const u8 *gif_pal(const u8 *src, const u8 *end, const u8 **pal,
			 u32 *npal)
{
	const u8 *p = src + 13;

	*pal = NULL;
	*npal = 0;
	if (src[10] & 0x80) {
		*npal = 2u << (src[10] & 7);
		*pal = p;
		if ((u32)(end - p) < *npal * 3)
			return NULL;
		p += *npal * 3;
	}
	return p;
}

static int gif_decode(const u8 *src, u32 n, struct pic_out *o)
{
	const u8 *p, *end = src + n, *pal;
	u32 npal, size = (u32)o->sw * (u32)o->sh * 4;
	int ok, i;
	u8 *full, ctl[4];

	p = gif_pal(src, end, &pal, &npal);
	p = p ? gif_next(p, end, ctl) : NULL;
	full = p ? big_alloc(size) : NULL;
	if (!full)
		return 0;
	memset(full, 0, size);
	ok = gif_frame(p, end, pal, npal, ctl[0] & 1 ? ctl[3] : -1, full,
		       o->sw, o->sh);
	for (i = 0; ok && i < o->sh; i++)
		pic_row(o, full + (u32)i * (u32)o->sw * 4);
	big_free(full, size);
	return ok;
}

int gif_open(struct gif_film *g, const u8 *src, u32 n)
{
	const u8 *p, *pal;
	u8 ctl[4];
	u32 npal;

	memset(g, 0, sizeof(*g));
	if (!is_gif(src, n) || !pic_size(src, n, &g->w, &g->h))
		return 0;
	g->src = src;
	g->n = n;
	for (p = gif_pal(src, src + n, &pal, &npal); p &&
	     (p = gif_next(p, src + n, ctl)) != NULL; g->frames++)
		p = gif_skip(p, src + n);
	if (g->frames < 2)
		return 0;
	g->size = (u32)g->w * (u32)g->h * 4;
	g->full = big_alloc(g->size);
	g->kept = g->full ? big_alloc(g->size) : NULL;
	if (!g->kept) {
		gif_close(g);
		return 0;
	}
	return 1;
}

void gif_close(struct gif_film *g)
{
	if (g->full)
		big_free(g->full, g->size);
	if (g->kept)
		big_free(g->kept, g->size);
	memset(g, 0, sizeof(*g));
}

int gif_step(struct gif_film *g, u32 *px)
{
	const u8 *end = g->src + g->n, *pal, *p;
	u8 ctl[4], *q;
	u32 npal, i;
	int x, y, ms;

	p = gif_pal(g->src, end, &pal, &npal);
	if (g->at)
		p = g->src + g->at;
	p = p ? gif_next(p, end, ctl) : NULL;
	if (!p) {
		if (!g->at)
			return 0;
		g->at = 0;		/* and round again */
		p = gif_pal(g->src, end, &pal, &npal);
		p = p ? gif_next(p, end, ctl) : NULL;
		if (!p)
			return 0;
	}
	if (!g->at) {
		memset(g->full, 0, g->size);
		g->undo = 0;
	}
	/* First, what the one before wanted done with it. */
	if (g->undo == 3)
		memcpy(g->full, g->kept, g->size);
	for (y = g->uy; g->undo == 2 && y < g->uy + g->uh && y < g->h; y++)
		for (x = g->ux; x < g->ux + g->uw && x < g->w; x++)
			memset(g->full + ((u32)y * (u32)g->w + (u32)x) * 4, 0,
			       4);
	g->undo = ctl[0] >> 2 & 7;
	if (g->undo == 3)
		memcpy(g->kept, g->full, g->size);
	if (end - p >= 11) {
		g->ux = (int)le16(p);
		g->uy = (int)le16(p + 2);
		g->uw = (int)le16(p + 4);
		g->uh = (int)le16(p + 6);
	}
	gif_frame(p, end, pal, npal, ctl[0] & 1 ? ctl[3] : -1, g->full, g->w,
		  g->h);
	g->at = (u32)(gif_skip(p, end) - g->src);
	for (i = 0, q = g->full; i < g->size / 4; i++, q += 4)
		px[i] = q[3] ? 0xff000000 | (u32)q[0] << 16 | (u32)q[1] << 8 |
			q[2] : 0;
	ms = (int)le16(ctl + 1) * 10;
	return ms < 20 ? 100 : ms;	/* as browsers do */
}

/* ------------------------------------------------------------------ *
 * JPEG, baseline and progressive
 * ------------------------------------------------------------------ */
struct jhuff {
	u16 fast[512];			/* value << 4 | length, or 0 */
	s32 max[17];			/* the last code of each length + 1 */
	s32 off[17];
	u8  val[256];
	int ok;
};

struct comp {
	int id, h, v, tq, td, ta;
	int bw, bh;			/* blocks, rounded up to whole MCUs */
	int nw, nh;			/* blocks there really are */
	int dc;
	s16 *coef;			/* all of them, or one row of MCUs */
	u32 ncoef;
	u8  *pix;			/* one row of MCUs */
	u32 npix;
};

struct jpeg {
	const u8 *p, *end;
	u32 bits;
	int nbits, marker;		/* ran into one */
	int w, h, nc, hmax, vmax, mx, my;
	int prog, whole, ri, eob, adobe;
	int ss, se, ah, al;
	struct comp c[4];
	u16 q[4][64];
	struct jhuff dc[4], ac[4];
	u8 *rgba;
	struct pic_out *o;
};

static const u8 zig[64] = {
	0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26,
	33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57,
	50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31,
	39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };

static void jneed(struct jpeg *j, int n)
{
	while (j->nbits < n) {
		u32 b = 0;

		if (!j->marker && j->p < j->end) {
			b = *j->p++;
			if (b == 0xff) {
				while (j->p < j->end && *j->p == 0xff)
					j->p++;
				if (j->p < j->end && !*j->p) {
					j->p++;
				} else {
					j->marker = 1;	/* zeros from here */
					j->p--;
					b = 0;
				}
			}
		} else {
			j->marker++;
		}
		j->bits = j->bits << 8 | b;
		j->nbits += 8;
	}
}

static int jbits(struct jpeg *j, int n)
{
	if (!n)
		return 0;
	jneed(j, n);
	j->nbits -= n;
	return (int)(j->bits >> j->nbits & ((1u << n) - 1));
}

/* A signed number of n bits, the way JPEG writes them. */
static int jsigned(struct jpeg *j, int n)
{
	int v = jbits(j, n);

	return n && v < 1 << (n - 1) ? v - (1 << n) + 1 : v;
}

static int jsym(struct jpeg *j, const struct jhuff *h)
{
	u32 look, f;
	int l;

	jneed(j, 16);
	look = j->bits >> (j->nbits - 16) & 0xffff;
	f = h->fast[look >> 7];
	if (f) {
		j->nbits -= (int)(f & 15);
		return (int)(f >> 4);
	}
	for (l = 10; l <= 16; l++) {
		s32 c = (s32)(look >> (16 - l));

		if (c < h->max[l]) {
			j->nbits -= l;
			return h->val[(c + h->off[l]) & 255];
		}
	}
	j->nbits -= 16;
	return 0;
}

static int jhuff_make(struct jhuff *h, const u8 *count, const u8 *vals, int n)
{
	int l, i, k = 0, code = 0;

	memset(h, 0, sizeof(*h));
	memcpy(h->val, vals, (u32)n);
	for (l = 1; l <= 16; l++) {
		h->off[l] = k - code;
		for (i = 0; i < count[l - 1]; i++, k++, code++) {
			int a, s = 9 - l;

			if (code >= 1 << l)
				return 0;
			for (a = 0; s >= 0 && a < 1 << s; a++)
				h->fast[(code << s) + a] =
					(u16)(vals[k] << 4 | l);
		}
		h->max[l] = code;
		code <<= 1;
	}
	h->ok = 1;
	return 1;
}

static void block_base(struct jpeg *j, struct comp *c, s16 *b)
{
	const struct jhuff *a = &j->ac[c->ta];
	int k, t = jsym(j, &j->dc[c->td]) & 15;

	c->dc = (s16)(c->dc + jsigned(j, t));
	b[0] = (s16)c->dc;
	for (k = 1; k < 64; k++) {
		int rs = jsym(j, a), s = rs & 15;

		if (!s) {
			if (rs != 0xf0)
				break;
			k += 15;
			continue;
		}
		k += rs >> 4;
		t = jsigned(j, s);
		if (k < 64)
			b[zig[k]] = (s16)t;
	}
}

/* One step of a picture that comes in from blurred to sharp. */
static void block_prog(struct jpeg *j, struct comp *c, s16 *b)
{
	const struct jhuff *a = &j->ac[c->ta];
	int k = j->ss, bit = 1 << j->al;

	if (!k) {
		if (!j->ah) {
			c->dc = (s16)(c->dc + jsigned(j, jsym(j,
						&j->dc[c->td]) & 15));
			b[0] = (s16)((u32)c->dc << j->al);
		} else if (jbits(j, 1)) {
			b[0] = (s16)(b[0] | bit);
		}
		return;
	}
	if (!j->ah) {
		if (j->eob) {
			j->eob--;
			return;
		}
		for (; k <= j->se; k++) {
			int rs = jsym(j, a), r = rs >> 4, s = rs & 15;

			if (!s) {
				if (r < 15) {
					j->eob = (1 << r) - 1 + jbits(j, r);
					break;
				}
				k += 15;
				continue;
			}
			k += r;
			s = jsigned(j, s);
			if (k < 64)
				b[zig[k]] = (s16)((u32)s << j->al);
		}
		return;
	}
	/* Sharpening: one more bit for each that is not zero, and new ones
	 * slipped in between them. */
	while (k <= j->se) {
		int r = 0, v = 0;

		if (!j->eob) {
			int rs = jsym(j, a);

			r = rs >> 4;
			if (rs & 15) {
				v = jbits(j, 1) ? bit : -bit;
			} else if (r < 15) {
				j->eob = (1 << r) + jbits(j, r);
				r = 0;
			}
		}
		for (; k <= j->se; k++) {
			s16 *x = &b[zig[k]];

			if (*x) {
				if (jbits(j, 1) && !(*x & bit))
					*x = (s16)(*x + (*x > 0 ? bit : -bit));
			} else if (!j->eob) {
				if (!r--) {
					if (v)
						*x = (s16)v;
					k++;
					break;
				}
			}
		}
	}
	if (j->eob)
		j->eob--;
}

#define FX(v) ((s32)((v) * 4096 + 0.5))

static void idct8(const s32 *in, int step, s32 *e, s32 *o)
{
	s32 a = in[0], b = in[step], c = in[step * 2], d = in[step * 3];
	s32 f = in[step * 4], g = in[step * 5], h = in[step * 6];
	s32 i = in[step * 7], z, p1, p2, p3, p4, p5, t2, t3;

	z = (c + h) * FX(0.541196100);
	t2 = z - h * FX(1.847759065);
	t3 = z + c * FX(0.765366865);
	e[0] = (a + f) * 4096 + t3;
	e[3] = (a + f) * 4096 - t3;
	e[1] = (a - f) * 4096 + t2;
	e[2] = (a - f) * 4096 - t2;
	p3 = i + d;
	p4 = g + b;
	p5 = (p3 + p4) * FX(1.175875602);
	p1 = p5 - (i + b) * FX(0.899976223);
	p2 = p5 - (g + d) * FX(2.562915447);
	p3 *= -FX(1.961570560);
	p4 *= -FX(0.390180644);
	o[0] = b * FX(1.501321110) + p1 + p4;
	o[1] = d * FX(3.072711026) + p2 + p3;
	o[2] = g * FX(2.053119869) + p2 + p4;
	o[3] = i * FX(0.298631336) + p1 + p3;
}

static s32 within(s32 v, s32 m) { return v < -m ? -m : v > m ? m : v; }

static void idct(const s16 *b, const u16 *q, u8 *out, u32 stride)
{
	s32 t[64], e[4], o[4];
	int i, k, flat = 1;

	for (i = 0; i < 64; i++) {
		/* Honest numbers are well inside this, and nothing inside
		 * it can overflow what follows. */
		t[i] = within(b[i] * (s32)q[i], 4095);
		if (i && t[i])
			flat = 0;
	}
	if (flat) {
		k = within((t[0] + 4) >> 3, 128) + 128;
		for (i = 0; i < 8; i++)
			memset(out + (u32)i * stride, k > 255 ? 255 : k, 8);
		return;
	}
	for (i = 0; i < 8; i++) {
		idct8(t + i, 8, e, o);
		for (k = 0; k < 4; k++) {
			t[i + k * 8] = within((e[k] + o[k] + 512) >> 10,
					      16383);
			t[i + (7 - k) * 8] = within((e[k] - o[k] + 512) >> 10,
						    16383);
		}
	}
	for (i = 0; i < 8; i++, out += stride) {
		idct8(t + i * 8, 1, e, o);
		for (k = 0; k < 4; k++) {
			s32 r = 65536 + (128 << 17);
			s32 v = (e[k] + r + o[k]) >> 17;
			s32 w = (e[k] + r - o[k]) >> 17;

			out[k] = (u8)(v < 0 ? 0 : v > 255 ? 255 : v);
			out[7 - k] = (u8)(w < 0 ? 0 : w > 255 ? 255 : w);
		}
	}
}

static u8 clamp8(s32 v) { return (u8)(v < 0 ? 0 : v > 255 ? 255 : v); }

static void unyuv(int *v)
{
	int cb = v[1] - 128, cr = v[2] - 128, k = v[0] * 65536 + 32768;

	v[0] = clamp8((k + 91881 * cr) >> 16);
	v[1] = clamp8((k - 22554 * cb - 46802 * cr) >> 16);
	v[2] = clamp8((k + 116130 * cb) >> 16);
}

/* A row of MCUs is ready: `my` says which. */
static void jrows(struct jpeg *j, int my)
{
	const u8 *l[4];
	int i, x, y;

	for (i = 0; i < j->nc; i++) {
		struct comp *c = &j->c[i];
		const s16 *b = c->coef;

		if (j->whole)
			b += (u32)(my * c->v) * (u32)c->bw * 64;
		for (y = 0; y < c->v; y++)
			for (x = 0; x < c->bw; x++, b += 64)
				idct(b, j->q[c->tq], c->pix + ((u32)y *
				     (u32)c->bw * 8 + (u32)x) * 8,
				     (u32)c->bw * 8);
	}
	for (y = 0; y < j->vmax * 8 && my * j->vmax * 8 + y < j->h; y++) {
		u8 *q = j->rgba;

		for (i = 0; i < j->nc; i++)
			l[i] = j->c[i].pix + (u32)(y * j->c[i].v / j->vmax) *
			       (u32)j->c[i].bw * 8;
		for (x = 0; x < j->w; x++, q += 4) {
			int v[4] = { 0, 0, 0, 255 };

			for (i = 0; i < j->nc; i++)
				v[i] = l[i][x * j->c[i].h / j->hmax];
			if (j->o->map) {	/* as they are, then */
				if (j->adobe && j->nc > 2)
					unyuv(v);
				for (i = 0; i < 4; i++)
					q[i] = (u8)v[i];
				continue;
			}
			q[3] = 255;
			if (j->nc == 1) {
				q[0] = q[1] = q[2] = (u8)v[0];
				continue;
			}
			if (j->adobe != 0)
				unyuv(v);
			for (i = 0; i < 3; i++)
				q[i] = (u8)(j->nc == 4 ? v[i] * v[3] / 255 :
						      v[i]);
		}
		if (j->o->map)
			j->o->map(j->o->ctx, j->rgba, j->w, j->nc);
		pic_row(j->o, j->rgba);
	}
}

/* Between restarts, and at the start of each scan. */
static void jreset(struct jpeg *j)
{
	int i;

	j->bits = 0;
	j->nbits = j->marker = j->eob = 0;
	for (i = 0; i < 4; i++)
		j->c[i].dc = 0;
}

static int jrestart(struct jpeg *j)
{
	while (j->end - j->p >= 2) {
		if (j->p[0] == 0xff && j->p[1] >= 0xd0 && j->p[1] <= 0xd7) {
			j->p += 2;
			jreset(j);
			return 1;
		}
		if (j->p[0] == 0xff && j->p[1] && j->p[1] != 0xff)
			return 0;		/* something else begins */
		j->p++;
	}
	return 0;
}

static int jscan(struct jpeg *j, struct comp **s, int ns)
{
	int one = ns == 1, mw = one ? s[0]->nw : j->mx;
	int mh = one ? s[0]->nh : j->my, x, y, i, a, b, count = 0;

	jreset(j);
	for (y = 0; y < mh; y++) {
		if (work_beat())
			return 0;
		if (!j->whole)
			for (i = 0; i < j->nc; i++)
				memset(j->c[i].coef, 0, j->c[i].ncoef * 2);
		for (x = 0; x < mw; x++) {
			if (j->ri && count == j->ri) {
				if (!jrestart(j))
					return 0;
				count = 0;
			}
			count++;
			for (i = 0; i < ns; i++) {
				struct comp *c = s[i];
				int cw = one ? 1 : c->h, ch = one ? 1 : c->v;

				for (b = 0; b < ch; b++)
					for (a = 0; a < cw; a++) {
						int by = (j->whole || one ?
							  y * ch : 0) + b;
						s16 *k;

						if (!j->whole && one)
							by = 0;
						k = c->coef + ((u32)by *
						    (u32)c->bw + (u32)(x * cw +
						    a)) * 64;
						if (j->prog)
							block_prog(j, c, k);
						else
							block_base(j, c, k);
					}
			}
			/* Past the end and still going: all zeros. */
			if (j->marker > 64 && j->p >= j->end)
				break;
		}
		if (!j->whole)
			jrows(j, y);
		if (j->marker > 64 && j->p >= j->end)
			return 0;
	}
	return 1;
}

static int jframe(struct jpeg *j, const u8 *p, u32 n)
{
	int i;

	j->nc = p[5];
	if (p[0] != 8 || (j->nc != 1 && j->nc != 3 && j->nc != 4) ||
	    n < 6 + (u32)j->nc * 3)
		return 0;
	if ((int)be16(p + 1) != j->h || (int)be16(p + 3) != j->w)
		return 0;
	j->hmax = j->vmax = 1;
	for (i = 0; i < j->nc; i++) {
		struct comp *c = &j->c[i];

		c->id = p[6 + i * 3];
		c->h = p[7 + i * 3] >> 4;
		c->v = p[7 + i * 3] & 15;
		c->tq = p[8 + i * 3] & 3;
		if (c->h < 1 || c->h > 4 || c->v < 1 || c->v > 4)
			return 0;
		if (j->nc == 1)
			c->h = c->v = 1;
		if (c->h > j->hmax)
			j->hmax = c->h;
		if (c->v > j->vmax)
			j->vmax = c->v;
	}
	j->mx = (j->w + j->hmax * 8 - 1) / (j->hmax * 8);
	j->my = (j->h + j->vmax * 8 - 1) / (j->vmax * 8);
	for (i = 0; i < j->nc; i++) {
		struct comp *c = &j->c[i];

		c->bw = j->mx * c->h;
		c->bh = j->my * c->v;
		c->nw = ((j->w * c->h + j->hmax - 1) / j->hmax + 7) / 8;
		c->nh = ((j->h * c->v + j->vmax - 1) / j->vmax + 7) / 8;
	}
	if (j->nc >= 3 && j->adobe < 0 && j->c[0].id == 'R' &&
	    j->c[1].id == 'G' && j->c[2].id == 'B')
		j->adobe = 0;
	if (j->nc == 4 && j->adobe < 0)
		j->adobe = 0;
	return 1;
}

static int jroom(struct jpeg *j)
{
	int i;

	for (i = 0; i < j->nc; i++) {
		struct comp *c = &j->c[i];

		if (c->coef)
			continue;
		c->ncoef = (u32)c->bw * (u32)(j->whole ? c->bh : c->v) * 64;
		c->npix = (u32)c->bw * (u32)c->v * 64;
		c->coef = big_alloc(c->ncoef * 2);
		c->pix = big_alloc(c->npix);
		if (!c->coef || !c->pix)
			return 0;
		memset(c->coef, 0, c->ncoef * 2);
	}
	return 1;
}

static int is_jpeg(const u8 *s, u32 n)
{
	return n > 10 && s[0] == 0xff && s[1] == 0xd8 && s[2] == 0xff;
}

/* The next marker and what belongs to it. */
static int jmark(const u8 **p, const u8 *end, const u8 **data, u32 *n)
{
	const u8 *q = *p;
	int m;

	for (;;) {
		while (q < end && *q != 0xff)
			q++;
		while (q < end && *q == 0xff)
			q++;
		if (q >= end)
			return -1;
		m = *q++;
		if (!m || m == 1 || (m >= 0xd0 && m <= 0xd8))
			continue;
		break;
	}
	*n = 0;
	*data = q;
	if (m != 0xd9) {
		if (end - q < 2 || be16(q) < 2 || be16(q) > (u32)(end - q))
			return -1;
		*data = q + 2;
		*n = be16(q) - 2;
		q += be16(q);
	}
	*p = q;
	return m;
}

static int is_sof(int m)
{
	return m >= 0xc0 && m <= 0xcf && m != 0xc4 && m != 0xc8 && m != 0xcc;
}

static void jmain(struct jpeg *j)
{
	const u8 *d;
	u32 n, k;
	int m, i, scans = 0;

	while ((m = jmark(&j->p, j->end, &d, &n)) >= 0 && m != 0xd9) {
		if (m == 0xdb) {
			while (n >= 65) {
				int wide = d[0] >> 4 ? 2 : 1;
				u16 *q = j->q[d[0] & 3];

				if (n < 1 + 64u * (u32)wide)
					break;
				for (i = 0; i < 64; i++)
					q[zig[i]] = (u16)(wide == 2 ?
						be16(d + 1 + i * 2) :
						d[1 + i]);
				d += 1 + 64 * wide;
				n -= 1 + 64u * (u32)wide;
			}
		} else if (m == 0xc4) {
			while (n >= 17) {
				struct jhuff *h = (d[0] >> 4 & 1 ? j->ac :
						   j->dc) + (d[0] & 3);

				for (k = 0, i = 1; i <= 16; i++)
					k += d[i];
				if (k > 256 || n < 17 + k ||
				    !jhuff_make(h, d + 1, d + 17, (int)k))
					return;
				d += 17 + k;
				n -= 17 + k;
			}
		} else if (m == 0xdd && n >= 2) {
			j->ri = (int)be16(d);
		} else if (m == 0xee && n >= 12 && !memcmp(d, "Adobe", 5)) {
			j->adobe = d[11];
		} else if (is_sof(m)) {
			if (m > 0xc2 || j->nc || n < 6)
				return;
			j->prog = m == 0xc2;
			if (!jframe(j, d, n)) {
				j->nc = 0;
				return;
			}
		} else if (m == 0xda) {
			struct comp *s[4];
			int ns = n ? d[0] : 0, c;

			if (!j->nc || ns < 1 || ns > j->nc ||
			    n < 4 + (u32)ns * 2)
				return;
			for (i = 0; i < ns; i++) {
				for (c = 0; c < j->nc; c++)
					if (j->c[c].id == d[1 + i * 2])
						break;
				if (c == j->nc)
					return;
				s[i] = &j->c[c];
				s[i]->td = d[2 + i * 2] >> 4 & 3;
				s[i]->ta = d[2 + i * 2] & 3;
			}
			d += 1 + ns * 2;
			j->ss = d[0];
			j->se = d[1];
			j->ah = d[2] >> 4;
			j->al = d[2] & 15;
			if (j->prog && (j->ss > j->se || j->se > 63 ||
					j->al > 13 || (!j->ss && j->se) ||
					(j->ss && ns > 1)))
				return;
			if (!scans)
				j->whole = j->prog || ns != j->nc;
			if (!jroom(j))
				return;
			/* A row costs something even when there is nothing
			 * in it, so there is a limit to how many times. */
			if (++scans > 100)
				break;
			if (!jscan(j, s, ns) || !j->whole)
				break;
		}
	}
	if (scans && j->whole)
		for (i = 0; i < j->my; i++)
			jrows(j, i);
}

static int jpeg_decode(const u8 *src, u32 n, struct pic_out *o)
{
	struct jpeg *j = kcalloc(1, sizeof(*j));
	int i;

	if (!j)
		return 0;
	j->p = src + 2;
	j->end = src + n;
	j->w = o->sw;
	j->h = o->sh;
	j->adobe = -1;
	j->o = o;
	j->rgba = kmalloc((u32)j->w * 4);
	if (j->rgba)
		jmain(j);
	for (i = 0; i < 4; i++) {
		if (j->c[i].coef)
			big_free(j->c[i].coef, j->c[i].ncoef * 2);
		if (j->c[i].pix)
			big_free(j->c[i].pix, j->c[i].npix);
	}
	kfree(j->rgba);
	kfree(j);
	return o->y > 0;
}

/* ------------------------------------------------------------------ *
 * Any of them
 * ------------------------------------------------------------------ */
static int stored_size(const u8 *s, u32 n, int *w, int *h);

/* Photographs say which way up the camera was. */
static int jpeg_turn(const u8 *s, u32 n)
{
	const u8 *p = s + 2, *d;
	u32 k;
	int m;

	while ((m = jmark(&p, s + n, &d, &k)) >= 0 && m != 0xd9 && m != 0xda)
		if (m == 0xe1 && k > 14 && !memcmp(d, "Exif\0", 6))
			return tiff_turn(d + 6, k - 6);
	return 1;
}

int pic_comps(const u8 *s, u32 n, int *w, int *h)
{
	const u8 *p = s + 2, *d;
	u32 k;
	int m;

	if (!is_jpeg(s, n) || !stored_size(s, n, w, h))
		return 0;
	while ((m = jmark(&p, s + n, &d, &k)) >= 0 && m != 0xd9 && m != 0xda)
		if (is_sof(m) && k >= 6)
			return d[5];
	return 0;
}

static int turn_of(const u8 *s, u32 n)
{
	return is_jpeg(s, n) ? jpeg_turn(s, n) : tiff_turn(s, n);
}

static int stored_size(const u8 *s, u32 n, int *w, int *h)
{
	u32 a = 0, b = 0;

	if (is_png(s, n)) {
		a = be32(s + 16);
		b = be32(s + 20);
	} else if (is_gif(s, n)) {
		a = le16(s + 6);
		b = le16(s + 8);
	} else if (is_jpeg(s, n)) {
		const u8 *p = s + 2, *d;
		u32 k;
		int m;

		while ((m = jmark(&p, s + n, &d, &k)) >= 0 && m != 0xd9 &&
		       m != 0xda)
			if (is_sof(m) && k >= 6) {
				b = be16(d + 1);
				a = be16(d + 3);
				break;
			}
	} else if (!webp_size(s, n, &a, &b) && !more_size(s, n, &a, &b)) {
		a = b = 0;
	}
	*w = (int)a;
	*h = (int)b;
	return sane(a, b);
}

int pic_size(const u8 *s, u32 n, int *w, int *h)
{
	int t;

	if (is_svg(s, n))
		return svg_size(s, n, w, h);
	if (!stored_size(s, n, w, h))
		return 0;
	if (turn_of(s, n) > 4) {
		t = *w;
		*w = *h;
		*h = t;
	}
	return 1;
}

const char *pic_kind(const u8 *s, u32 n)
{
	u32 a, b;

	return is_png(s, n) ? "PNG" : is_gif(s, n) ? "GIF" :
	       is_jpeg(s, n) ? "JPEG" : webp_size(s, n, &a, &b) ? "WebP" :
	       is_svg(s, n) ? "SVG" : more_kind(s, n);
}

int pic_begin(struct pic_out *o, u32 *dst, int tw, int th)
{
	o->tw = tw;
	o->th = th;
	o->dst = dst;
	o->line = kmalloc((u32)tw * 16);
	o->acc = kcalloc(1, (u32)tw * 16);
	memset(dst, 0, (u32)tw * (u32)th * 4);
	return o->line && o->acc;
}

void pic_end(struct pic_out *o)
{
	kfree(o->line);
	kfree(o->acc);
}

int pic_jpeg(const u8 *src, u32 n, u32 *dst, int tw, int th,
	     void (*map)(void *, u8 *, int, int), void *ctx)
{
	struct pic_out o;
	int ok;

	memset(&o, 0, sizeof(o));
	o.map = map;
	o.ctx = ctx;
	if (!is_jpeg(src, n) || !stored_size(src, n, &o.sw, &o.sh) || tw < 1 ||
	    th < 1 || tw > o.sw || th > o.sh)
		return 0;
	ok = pic_begin(&o, dst, tw, th) && jpeg_decode(src, n, &o);
	pic_end(&o);
	return ok;
}

static int stored_decode(const u8 *src, u32 n, u32 *dst, int tw, int th,
			 int *alpha)
{
	struct pic_out o;
	int ok = 0;

	memset(&o, 0, sizeof(o));
	*alpha = 0;
	if (!stored_size(src, n, &o.sw, &o.sh) || tw < 1 || th < 1 ||
	    tw > o.sw || th > o.sh)
		return 0;
	if (pic_begin(&o, dst, tw, th))
		ok = is_png(src, n) ? png_decode(src, n, &o) :
		     is_gif(src, n) ? gif_decode(src, n, &o) :
		     is_jpeg(src, n) ? jpeg_decode(src, n, &o) :
		     webp_decode(src, n, &o) || more_decode(src, n, &o);
	/* What never arrived is see-through. */
	*alpha = o.alpha || o.y < o.sh;
	pic_end(&o);
	return ok;
}

int pic_decode(const u8 *src, u32 n, u32 *dst, int tw, int th, int *alpha)
{
	int t, x, y, ok;
	u32 *px, size;

	if (is_svg(src, n)) {
		*alpha = 1;
		return tw > 0 && th > 0 && tw <= SIDE_MAX && th <= SIDE_MAX &&
		       svg_draw(src, n, dst, tw, th);
	}
	t = turn_of(src, n);
	if (t == 1)
		return stored_decode(src, n, dst, tw, th, alpha);
	*alpha = 0;
	if (tw < 1 || th < 1 || tw > SIDE_MAX || th > SIDE_MAX)
		return 0;
	size = (u32)tw * (u32)th * 4;
	px = big_alloc(size);
	if (!px)
		return 0;
	ok = t > 4 ? stored_decode(src, n, px, th, tw, alpha) :
	     stored_decode(src, n, px, tw, th, alpha);
	for (y = 0; ok && y < th; y++)
		for (x = 0; x < tw; x++) {
			int a = t == 2 || t == 3 || t == 6 || t == 7 ?
				tw - 1 - x : x;
			int b = t == 3 || t == 4 || t == 7 || t == 8 ?
				th - 1 - y : y;

			dst[y * tw + x] = t > 4 ? px[a * th + b] :
						  px[b * tw + a];
		}
	big_free(px, size);
	return ok;
}
