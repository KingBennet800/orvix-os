/* Orvix OS - colours and pictures in a PDF */
#include "pdfint.h"
#include "picture.h"

/* ------------------------------------------------------------------ *
 * Colours
 * ------------------------------------------------------------------ */
static struct cspace *plain(struct arena *m, int kind, int n)
{
	struct cspace *c = ar_get(m, sizeof(*c));

	if (c) {
		c->kind = kind;
		c->n = n;
	}
	return c;
}

struct cspace *cs_make(struct pdf *p, struct arena *m, const struct ob *o,
		       const struct ob *res, int depth)
{
	const struct ob *k, *t;
	struct cspace *c;
	int i;

	if (depth > 8)
		return plain(m, CS_GRAY, 1);
	if (o->type == O_NAME) {
		if (ob_is(o, "DeviceGray") || ob_is(o, "G") ||
		    ob_is(o, "CalGray"))
			return plain(m, CS_GRAY, 1);
		if (ob_is(o, "DeviceRGB") || ob_is(o, "RGB") ||
		    ob_is(o, "CalRGB"))
			return plain(m, CS_RGB, 3);
		if (ob_is(o, "DeviceCMYK") || ob_is(o, "CMYK"))
			return plain(m, CS_CMYK, 4);
		if (ob_is(o, "Pattern"))
			return plain(m, CS_PATTERN, 0);
		t = ob_get(p, ob_get(p, res, "ColorSpace"),
			   (const char *)o->s);
		if (t->type == O_NULL || t == o)
			return plain(m, CS_GRAY, 1);
		return cs_make(p, m, t, res, depth + 1);
	}
	k = ob_at(p, o, 0);
	if (o->type != O_ARR || k->type != O_NAME)
		return plain(m, CS_GRAY, 1);
	if (ob_is(k, "ICCBased")) {
		t = ob_at(p, o, 1);
		i = ob_int(ob_get(p, t, "N"), 0);
		if (i != 1 && i != 3 && i != 4)
			return cs_make(p, m, ob_get(p, t, "Alternate"), res,
				       depth + 1);
		t = ob_get(p, t, "Alternate");
		if (t->type == O_ARR && ob_is(ob_at(p, t, 0), "Lab"))
			return cs_make(p, m, t, res, depth + 1);
		return plain(m, i == 1 ? CS_GRAY : i == 3 ? CS_RGB : CS_CMYK,
			     i);
	}
	if (ob_is(k, "Lab")) {
		c = plain(m, CS_LAB, 3);
		if (!c)
			return NULL;
		t = ob_at(p, o, 1);
		c->white[0] = c->white[1] = c->white[2] = FX1;
		ob_nums(p, ob_get(p, t, "WhitePoint"), c->white, 3);
		c->range[0] = c->range[2] = -FXI(100);
		c->range[1] = c->range[3] = FXI(100);
		ob_nums(p, ob_get(p, t, "Range"), c->range, 4);
		return c;
	}
	if (ob_is(k, "Indexed") || ob_is(k, "I")) {
		struct blob b;

		c = plain(m, CS_INDEX, 1);
		if (!c)
			return NULL;
		c->base = cs_make(p, m, ob_at(p, o, 1), res, depth + 1);
		c->top = ob_int(ob_at(p, o, 2), 255);
		t = ob_at(p, o, 3);
		memset(&b, 0, sizeof(b));
		if (t->type == O_STR) {
			b.p = t->s;
			b.n = t->n;
		} else if (!blob_open(p, t, &b, NULL, NULL)) {
			b.n = 0;
		}
		c->table = ar_get(m, b.n + 1);
		if (c->table && b.n) {
			memcpy((u8 *)c->table, b.p, b.n);
			c->ntable = b.n;
		}
		if (t->type != O_STR)
			blob_free(&b);
		return c->base && c->base->kind != CS_PATTERN &&
		       c->base->kind != CS_INDEX ? c : plain(m, CS_GRAY, 1);
	}
	if (ob_is(k, "Separation") || ob_is(k, "DeviceN")) {
		t = ob_at(p, o, 1);
		i = t->type == O_ARR ? (int)t->n : 1;
		c = plain(m, CS_TINT, i > COMPS ? COMPS : i);
		if (!c)
			return NULL;
		c->none = ob_is(t, "None");
		c->base = cs_make(p, m, ob_at(p, o, 2), res, depth + 1);
		c->tint = func_make(p, m, ob_at(p, o, 3));
		return c;
	}
	if (ob_is(k, "Pattern")) {
		c = plain(m, CS_PATTERN, 0);
		if (c && o->n > 1) {
			c->base = cs_make(p, m, ob_at(p, o, 1), res,
					  depth + 1);
			c->n = c->base ? c->base->n : 0;
		}
		return c;
	}
	return cs_make(p, m, k, res, depth + 1);
}

void cs_first(const struct cspace *c, fx *v)
{
	int i;

	for (i = 0; i < COMPS; i++)
		v[i] = c->kind == CS_TINT ? FX1 : 0;
	if (c->kind == CS_CMYK)
		v[3] = FX1;
}

static u32 to8(fx v)
{
	return v <= 0 ? 0 : v >= FX1 ? 255 : (u32)((v * 255 + FX1 / 2) >>
						   FX_BITS);
}

/* Inks on paper are not lamps in the dark: full cyan is not #00ffff. What
 * each mixture of the three looks like, and black pulls it down. */
static u32 inks(u32 c, u32 m, u32 y, u32 k)
{
	static const u8 on[8][3] = {
		{ 255, 255, 255 }, { 0, 174, 239 }, { 236, 0, 140 },
		{ 46, 49, 146 }, { 255, 242, 0 }, { 0, 166, 81 },
		{ 237, 28, 36 }, { 54, 54, 57 } };
	static const u8 black[3] = { 35, 31, 32 };
	u32 w[8], out = 0;
	int i, j;

	if (!(c | m | y | k))
		return 0xffffff;
	for (i = 0; i < 8; i++)
		w[i] = (i & 1 ? c : 255 - c) * (i & 2 ? m : 255 - m) / 255 *
		       (i & 4 ? y : 255 - y) / 255;
	for (j = 0; j < 3; j++) {
		u32 v = 0;

		for (i = 0; i < 8; i++)
			v += w[i] * on[i][j];
		v = v / 255;
		if (v > 255)
			v = 255;
		v = (v * (255 - k) + v * black[j] / 255 * k + 127) / 255;
		out = out << 8 | v;
	}
	return out;
}

static u32 lab_rgb(const fx *v)
{
	/* CIE to linear light to sRGB, in 2^-20ths. */
	fx f[3], xyz[3], lin;
	static const s32 m[3][3] = {	/* for D50, which is usual */
		{ 3286086, -1695408, -514447 },
		{ -1026313, 2009220, 35079 },
		{ 75440, -240115, 1473504 } };
	u32 out = 0;
	int i, j;

	f[1] = (v[0] + FXI(16)) / 116;
	f[0] = f[1] + v[1] / 500;
	f[2] = f[1] - v[2] / 200;
	for (i = 0; i < 3; i++)
		xyz[i] = f[i] > 216947 ? fx_mul(f[i], fx_mul(f[i], f[i])) :
			 fx_mul(f[i] - 144631, 134657);
	/* The white it was measured under becomes ours. */
	xyz[0] = fx_mul(xyz[0], 1011037);
	xyz[2] = fx_mul(xyz[2], 864970);
	for (i = 0; i < 3; i++) {
		for (lin = 0, j = 0; j < 3; j++)
			lin += fx_mul(xyz[j], m[i][j]);
		lin = lin <= 3283 ? lin * 1292 / 100 :
		      fx_mul(1106248, fx_pow(lin, 436907)) - 57672;
		out = out << 8 | to8(lin);
	}
	return out;
}

u32 cs_rgb(const struct cspace *c, const fx *v)
{
	fx t[COMPS];
	int i;
	u32 g;

	switch (c->kind) {
	case CS_GRAY:
		return to8(v[0]) * 0x10101;
	case CS_RGB:
		return to8(v[0]) << 16 | to8(v[1]) << 8 | to8(v[2]);
	case CS_CMYK:
		return inks(to8(v[0]), to8(v[1]), to8(v[2]), to8(v[3]));
	case CS_LAB:
		return lab_rgb(v);
	case CS_INDEX:
		i = (int)(v[0] >> FX_BITS);
		i = i < 0 ? 0 : i > c->top ? c->top : i;
		memset(t, 0, sizeof(t));
		for (g = 0; g < (u32)c->base->n; g++) {
			u32 at = (u32)i * (u32)c->base->n + g;
			fx b = at < c->ntable ? FXI(c->table[at]) / 255 : 0;

			if (c->base->kind == CS_LAB)
				b = g ? c->base->range[g * 2 - 2] + fx_mul(b,
					c->base->range[g * 2 - 1] -
					c->base->range[g * 2 - 2]) : b * 100;
			t[g] = b;
		}
		return cs_rgb(c->base, t);
	case CS_TINT:
		if (!c->tint || !c->base || c->base->kind == CS_PATTERN)
			return (255 - to8(v[0])) * 0x10101;
		memset(t, 0, sizeof(t));
		func_run(c->tint, v, c->n, t, COMPS);
		return cs_rgb(c->base, t);
	}
	return 0;
}

/* ------------------------------------------------------------------ *
 * Pictures
 * ------------------------------------------------------------------ */
struct img {
	struct cspace *cs;
	int n, bits, plain;		/* nothing to work out */
	fx  dec[COMPS * 2];
	u32 one[256];			/* with one component: all of them */
	int key[COMPS * 2], keyed;
	int stencil;
	u32 last[2], rgb;		/* the last one, often the next too */
	int warm;
};

static u32 look_up(struct img *m, const u8 *s)
{
	int i, top = m->bits < 8 ? (1 << m->bits) - 1 : 255;
	fx v[COMPS];

	for (i = 0; i < m->n; i++)
		v[i] = m->dec[i * 2] + (m->dec[i * 2 + 1] - m->dec[i * 2]) *
		       s[i] / top;
	return cs_rgb(m->cs, v);
}

static void one_px(struct img *m, const u8 *s, u8 *d)
{
	u32 c, k[2] = { 0, 0 };
	int i;

	if (m->n == 1) {
		c = m->one[s[0]];
	} else if (m->plain) {
		c = (u32)s[0] << 16 | (u32)s[1] << 8 | s[2];
	} else {
		if (m->n <= 8) {
			memcpy(k, s, (u32)m->n);
			if (!m->warm || k[0] != m->last[0] ||
			    k[1] != m->last[1]) {
				m->rgb = look_up(m, s);
				m->last[0] = k[0];
				m->last[1] = k[1];
				m->warm = 1;
			}
			c = m->rgb;
		} else {
			c = look_up(m, s);
		}
	}
	if (m->keyed) {
		for (i = 0; i < m->n; i++)
			if (s[i] < m->key[i * 2] || s[i] > m->key[i * 2 + 1])
				break;
		if (i == m->n) {
			memset(d, 0, 4);
			return;
		}
	}
	d[0] = (u8)(c >> 16);
	d[1] = (u8)(c >> 8);
	d[2] = (u8)c;
	d[3] = m->stencil ? (u8)(c >> 24) : 255;
}

static void jpeg_row(void *ctx, u8 *px, int n, int comps)
{
	struct img *m = ctx;
	u8 s[COMPS];

	memset(s, 0, sizeof(s));
	for (; n--; px += 4) {
		memcpy(s, px, 4);
		if (comps != m->n) {		/* the two disagree */
			if (comps == 1) {
				px[1] = px[2] = px[0];
			} else if (comps == 4) {
				u32 c = inks(s[0], s[1], s[2], s[3]);

				px[0] = (u8)(c >> 16);
				px[1] = (u8)(c >> 8);
				px[2] = (u8)c;
			}
			px[3] = 255;
			continue;
		}
		one_px(m, s, px);
	}
}

void pic_drop(struct pic *c)
{
	if (c->px)
		big_free(c->px, (u32)c->w * (u32)c->h * 4);
	c->px = NULL;
}

/* Take a mask's word for how solid each pixel is. */
static void masked(struct pic *c, const struct pic *m, int stencil)
{
	int x, y, w = c->w > m->w ? c->w : m->w, h = c->h > m->h ? c->h :
							m->h;
	u32 *px = c->px;

	if (w != c->w || h != c->h) {	/* the mask is the finer of the two */
		px = big_alloc((u32)w * (u32)h * 4);
		if (!px)
			return;
	}
	for (y = h - 1; y >= 0; y--) {
		const u32 *q = m->px + (u32)(y * m->h / h) * (u32)m->w;
		const u32 *s = c->px + (u32)(y * c->h / h) * (u32)c->w;

		for (x = w - 1; x >= 0; x--) {
			u32 k = q[x * m->w / w], v = s[x * c->w / w], a, r, i;

			a = stencil ? k >> 24 : k & 255;
			for (r = i = 0; i < 32; i += 8)
				r |= ((v >> i & 255) * a + 127) / 255 << i;
			px[(u32)y * (u32)w + (u32)x] = r;
		}
	}
	if (px != c->px) {
		pic_drop(c);
		c->px = px;
		c->w = w;
		c->h = h;
	}
}

static int load(struct pdf *p, struct arena *mem, const struct ob *d,
		const u8 *inl, u32 ninl, const struct ob *res, int tw, int th,
		u32 rgb, struct pic *out, int *missing, int as_mask)
{
	const struct ob *o, *parms = &ob_nil;
	int w = ob_int(ob_get2(p, d, "Width", "W"), 0), last, i, x, y, ok = 0;
	int h = ob_int(ob_get2(p, d, "Height", "H"), 0);
	int mw = tw, mh = th, parts = 0;
	struct pic_out po;
	struct img *m;
	struct blob b;
	u8 *row = NULL, s[COMPS];
	u32 line;

	memset(out, 0, sizeof(*out));
	if (w < 1 || h < 1 || w > 32000 || h > 32000 ||
	    (u32)w * (u32)h > 100000000)
		return 0;
	m = kcalloc(1, sizeof(*m));
	if (!m)
		return 0;
	memset(&b, 0, sizeof(b));
	memset(&po, 0, sizeof(po));
	ok = inl ? blob_unpack(p, d, inl, ninl, &b, &last, &parms) :
		   blob_open(p, d, &b, &last, &parms);
	if (!ok)
		goto out;
	ok = 0;
	if (last == F_JPX || last == F_JBIG2) {
		*missing |= PDF_NO_PICTURE;
		goto out;
	}
	if (last == F_DCT) {		/* it may not be the size it says */
		parts = pic_comps(b.p, b.n, &w, &h);
		if (parts != 1 && parts != 3 && parts != 4)
			goto out;
	}
	out->sw = w;
	out->sh = h;
	o = ob_get2(p, d, "ImageMask", "IM");
	m->stencil = o->type == O_BOOL && o->i;
	m->bits = ob_int(ob_get2(p, d, "BitsPerComponent", "BPC"), 8);
	if (m->stencil || last == F_FAX)
		m->bits = 1;
	if (last == F_DCT)
		m->bits = 8;
	if (m->bits != 1 && m->bits != 2 && m->bits != 4 && m->bits != 8 &&
	    m->bits != 16)
		goto out;
	o = ob_get2(p, d, "ColorSpace", "CS");
	if (m->stencil) {
		m->n = 1;
	} else {
		if (o->type == O_NULL && last == F_DCT) {
			m->cs = plain(mem, CS_RGB, parts);
			if (m->cs)
				m->cs->kind = m->cs->n == 1 ? CS_GRAY :
					      m->cs->n == 4 ? CS_CMYK :
					      CS_RGB;
		} else {
			m->cs = cs_make(p, mem, o, res, 0);
		}
		if (!m->cs || m->cs->kind == CS_PATTERN || m->cs->n < 1)
			goto out;
		m->n = m->cs->n;
	}
	for (i = 0; i < m->n; i++) {
		m->dec[i * 2 + 1] = FX1;
		if (m->cs && m->cs->kind == CS_INDEX)
			m->dec[1] = FXI((1 << (m->bits > 8 ? 8 : m->bits)) -
					1);
		if (m->cs && m->cs->kind == CS_LAB) {
			m->dec[i * 2] = i ? m->cs->range[i * 2 - 2] : 0;
			m->dec[i * 2 + 1] = i ? m->cs->range[i * 2 - 1] :
					    FXI(100);
		}
	}
	m->plain = m->cs && m->cs->kind == CS_RGB && m->bits >= 8;
	o = ob_get2(p, d, "Decode", "D");
	if (o->type == O_ARR && (int)o->n >= m->n * 2) {
		ob_nums(p, o, m->dec, m->n * 2);
		for (i = 0; i < m->n; i++)
			if (m->dec[i * 2] || m->dec[i * 2 + 1] != FX1)
				m->plain = 0;
	}
	if (m->n == 1)
		for (i = 0; i < 256; i++) {
			s[0] = (u8)i;
			if (m->stencil)		/* 0 is where the ink goes */
				m->one[i] = (i & 1) == (m->dec[0] != 0) ?
					    0xff000000 | rgb : 0;
			else if (m->bits >= 8 || i < 1 << m->bits)
				m->one[i] = look_up(m, s);
		}
	o = ob_get(p, d, "Mask");
	if (o->type == O_ARR && (int)o->n >= m->n * 2) {
		m->keyed = 1;
		for (i = 0; i < m->n * 2; i++)
			m->key[i] = ob_int(ob_at(p, o, (u32)i), 0);
	}

	if (tw > w)
		tw = w;
	if (th > h)
		th = h;
	out->px = big_alloc((u32)tw * (u32)th * 4);
	if (!out->px)
		goto out;
	out->w = tw;
	out->h = th;
	if (last == F_DCT) {
		ok = pic_jpeg(b.p, b.n, out->px, tw, th, jpeg_row, m);
		goto out;
	}
	if (last == F_FAX) {
		struct fax f;
		struct grow g;

		f.k = ob_int(ob_get(p, parms, "K"), 0);
		f.cols = ob_int(ob_get(p, parms, "Columns"), 1728);
		f.rows = h;
		o = ob_get(p, parms, "EncodedByteAlign");
		f.align = o->type == O_BOOL && o->i;
		o = ob_get(p, parms, "BlackIs1");
		f.black1 = o->type == O_BOOL && o->i;
		if (f.cols != w)
			goto out;
		gr_init(&g, (u32)(w + 7) / 8 * (u32)h + 16);
		un_fax(b.p, b.n, &g, &f);
		blob_free(&b);
		b.g = g;
		b.p = g.p;
		b.n = g.n;
	}
	po.sw = w;
	po.sh = h;
	row = kmalloc((u32)w * 4);
	if (!pic_begin(&po, out->px, tw, th) || !row)
		goto out;
	line = ((u32)w * (u32)m->n * (u32)m->bits + 7) / 8;
	for (y = 0; y < h; y++) {
		const u8 *q = b.p + (u32)y * line;
		u32 at = 0;

		if ((u32)y * line >= b.n || line > b.n - (u32)y * line)
			break;
		for (x = 0; x < w; x++) {
			if (m->bits == 8) {
				one_px(m, q + at, row + x * 4);
				at += (u32)m->n;
				continue;
			}
			for (i = 0; i < m->n; i++) {
				if (m->bits == 16) {
					s[i] = q[at * 2];
					at++;
					continue;
				}
				s[i] = q[at >> 3] >> (8 - m->bits -
				       (int)(at & 7)) & ((1 << m->bits) - 1);
				at += (u32)m->bits;
			}
			one_px(m, s, row + x * 4);
		}
		pic_row(&po, row);
	}
	ok = y > 0;
out:
	pic_end(&po);
	kfree(row);
	blob_free(&b);
	if (ok && !as_mask) {
		struct pic k;

		o = ob_get(p, d, "SMask");
		i = o->type == O_STREAM;
		if (!i)
			o = ob_get(p, d, "Mask");
		if (o->type == O_STREAM && !m->stencil &&
		    load(p, mem, o, NULL, 0, res, mw, mh, 0, &k, missing, 1)) {
			masked(out, &k, !i);
			pic_drop(&k);
		}
	}
	kfree(m);
	if (!ok)
		pic_drop(out);
	return ok;
}

int pic_load(struct pdf *p, struct arena *mem, const struct ob *d,
	     const u8 *inl, u32 ninl, const struct ob *res, int tw, int th,
	     u32 rgb, struct pic *out, int *missing)
{
	return load(p, mem, d, inl, ninl, res, tw, th, rgb, out, missing, 0);
}
