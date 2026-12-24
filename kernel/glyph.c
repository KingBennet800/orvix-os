/* Orvix OS - letters as outlines
 *
 * TrueType, CFF (what is inside OpenType and most PDFs) and Type 1. Hints
 * for the pixels of 1990 are skipped over. A font comes out of the file
 * being looked at, so every offset in one is checked before it is used.
 */
#include "vec.h"
#include "picture.h"

static u32 r8(const struct vfont *f, u32 o)
{
	return o < f->n ? f->d[o] : 0;
}

static u32 r16(const struct vfont *f, u32 o)
{
	return f->n >= 2 && o <= f->n - 2 ?
	       (u32)f->d[o] << 8 | f->d[o + 1] : 0;
}

static int s16at(const struct vfont *f, u32 o) { return (s16)r16(f, o); }

static u32 r32(const struct vfont *f, u32 o)
{
	return r16(f, o) << 16 | r16(f, o + 2);
}

/* ------------------------------------------------------------------ *
 * Names
 * ------------------------------------------------------------------ */
static const char *name_at(int i)
{
	const char *p = glyph_names;

	while (i-- > 0)
		p += strlen(p) + 1;
	return p;
}

const char *std_string(int sid)
{
	return sid >= 0 && sid < STD_STRINGS ? name_at(sid) : "";
}

static int same(const char *s, const u8 *p, u32 n)
{
	return strlen(s) == n && !memcmp(s, p, n);
}

u32 name_unicode(const char *s, int len)
{
	const char *p = glyph_names;
	int i, k, hex = 0;
	u32 v = 0;

	for (i = 0; i < len; i++)	/* a.alt and f_i.liga */
		if (s[i] == '.' && i)
			len = i;
	for (i = 0; i < glyph_name_count; i++, p += strlen(p) + 1)
		if (same(p, (const u8 *)s, (u32)len))
			return glyph_name_uni[i];
	k = len > 6 && !memcmp(s, "uni", 3) ? 3 : len > 4 && s[0] == 'u' ?
	    1 : 0;
	if (!k)
		return 0;
	for (; k < len && hex < 6; k++, hex++) {
		char c = s[k];

		if (c >= '0' && c <= '9')
			v = v * 16 + (u32)(c - '0');
		else if (c >= 'A' && c <= 'F')
			v = v * 16 + (u32)(c - 'A' + 10);
		else
			return 0;
	}
	return v;
}

/* ------------------------------------------------------------------ *
 * TrueType
 * ------------------------------------------------------------------ */
static int tt_table(struct vfont *f, const char *tag, u32 base, u32 *off,
		    u32 *len)
{
	u32 n = r16(f, base + 4), i;

	for (i = 0; i < n && i < 100; i++) {
		u32 e = base + 12 + i * 16;

		if (e + 16 <= f->n && !memcmp(f->d + e, tag, 4)) {
			*off = r32(f, e + 8);
			*len = r32(f, e + 12);
			if (*off >= f->n)
				return 0;
			if (*len > f->n - *off)
				*len = f->n - *off;
			return 1;
		}
	}
	return 0;
}

/* How many to the letter's height: nearly always 1000 or a power of two. */
static int units(fx a)
{
	static const u16 usual[] = { 1000, 1024, 2000, 2048, 4096 };
	int u = (int)((FX1 + a / 2) / a), i;

	for (i = 0; i < 5; i++)
		if (u > usual[i] - usual[i] / 200 &&
		    u < usual[i] + usual[i] / 200)
			return usual[i] == 1024 && u < 1005 ? 1000 : usual[i];
	return u < 1 ? 1 : u;
}

static int cff_open(struct vfont *f, const u8 *d, u32 n);

static int tt_open(struct vfont *f)
{
	u32 base = 0, off, len, o2, l2;

	if (r32(f, 0) == 0x74746366)	/* several in one: the first */
		base = r32(f, 12);
	if (tt_table(f, "cmap", base, &off, &len)) {
		f->cmap = off;
		f->ncmap = len;
	}
	if (tt_table(f, "maxp", base, &off, &len))
		f->nglyph = (int)r16(f, off + 4);
	if (tt_table(f, "post", base, &off, &len) && len > 34) {
		f->post = off;
		f->npost = len;
	}
	if (tt_table(f, "hhea", base, &off, &len) && len >= 36)
		f->nhm = (int)r16(f, off + 34);
	if (tt_table(f, "hmtx", base, &off, &len)) {
		f->hmtx = off;
		f->nhmtx = len;
	}
	f->upem = 1000;
	if (tt_table(f, "head", base, &off, &len) && len >= 54) {
		f->upem = (int)r16(f, off + 18);
		f->longloca = r16(f, off + 50) != 0;
	}
	if (f->upem < 16 || f->upem > 16384)
		f->upem = 1000;
	if (tt_table(f, "CFF ", base, &off, &len)) {
		int up = f->upem;

		if (!cff_open(f, f->d + off, len))
			return 0;
		if (!f->upem)
			f->upem = up;
		return 1;
	}
	if (!tt_table(f, "glyf", base, &off, &len) ||
	    !tt_table(f, "loca", base, &o2, &l2))
		return 0;
	f->kind = VF_TRUETYPE;
	f->glyf = off;
	f->nglyf = len;
	f->loca = o2;
	f->nloca = l2;
	if (!f->nglyph || (u32)f->nglyph > l2 / (f->longloca ? 4 : 2))
		f->nglyph = (int)(l2 / (f->longloca ? 4 : 2));
	return 1;
}

struct tt_run {				/* one shape's points, as they come */
	struct vpath *p;
	const struct vmat *m;
	int n, off, first_off;
	fx fx0, fy0, cx, cy;		/* where it began; the last control */
};

static void tt_pt(struct tt_run *r, fx x, fx y, int on)
{
	if (!r->n++) {
		r->fx0 = x;
		r->fy0 = y;
		r->first_off = !on;
		r->off = 0;
		if (on)
			vp_move(r->p, r->m, x, y);
		else
			r->n = -1;	/* begins between this and the next */
		return;
	}
	if (r->n == 0) {		/* the second, after a first off it */
		fx mx = on ? x : (r->fx0 + x) / 2;
		fx my = on ? y : (r->fy0 + y) / 2;

		vp_move(r->p, r->m, mx, my);
		r->n = 2;
		if (on)
			return;
		r->cx = x;
		r->cy = y;
		r->off = 1;
		return;
	}
	if (on) {
		if (r->off)
			vp_quad(r->p, r->m, r->cx, r->cy, x, y);
		else
			vp_line(r->p, r->m, x, y);
		r->off = 0;
		return;
	}
	if (r->off)
		vp_quad(r->p, r->m, r->cx, r->cy, (r->cx + x) / 2,
			(r->cy + y) / 2);
	r->cx = x;
	r->cy = y;
	r->off = 1;
}

static void tt_end(struct tt_run *r)
{
	if (r->n > 1) {
		fx x = r->p->sx, y = r->p->sy;

		if (r->first_off)
			tt_pt(r, r->fx0, r->fy0, 0);
		if (r->off)
			vp_quad(r->p, r->m, r->cx, r->cy, x, y);
		vp_close(r->p);
	}
	r->n = 0;
}

static int tt_glyph(struct vfont *f, int g, struct vpath *p,
		    const struct vmat *m, int depth, int *budget)
{
	u32 a, b, o, end, nc, i, npt, flags, fo, xo, yo, want;
	struct tt_run r;
	int x = 0, y = 0, rep = 0;
	u8 fl = 0;

	if (g < 0 || g >= f->nglyph || depth > 6 || --*budget < 0)
		return 0;
	if (f->longloca) {
		a = r32(f, f->loca + (u32)g * 4);
		b = r32(f, f->loca + (u32)g * 4 + 4);
	} else {
		a = r16(f, f->loca + (u32)g * 2) * 2;
		b = r16(f, f->loca + (u32)g * 2 + 2) * 2;
	}
	if (((u32)g + 2) * (f->longloca ? 4 : 2) > f->nloca)
		b = f->nglyf;
	if (a >= f->nglyf)
		return 1;
	if (b > f->nglyf)
		b = f->nglyf;
	if (b < a + 10)
		return 1;		/* a space */
	o = f->glyf + a;
	end = f->glyf + b;
	nc = r16(f, o);
	o += 10;
	if (nc & 0x8000) {		/* made of others */
		u32 how;

		do {
			struct vmat c = { FX1, 0, 0, FX1, 0, 0 };
			int kid;

			how = r16(f, o);
			kid = (int)r16(f, o + 2);
			o += 4;
			if (how & 1) {
				c.e = FXI(s16at(f, o));
				c.f = FXI(s16at(f, o + 2));
				o += 4;
			} else {
				c.e = FXI((s8)r8(f, o));
				c.f = FXI((s8)r8(f, o + 1));
				o += 2;
			}
			if (!(how & 2))	/* matched by points: rare */
				c.e = c.f = 0;
			if (how & 8) {
				c.a = c.d = (fx)s16at(f, o) * 64;
				o += 2;
			} else if (how & 0x40) {
				c.a = (fx)s16at(f, o) * 64;
				c.d = (fx)s16at(f, o + 2) * 64;
				o += 4;
			} else if (how & 0x80) {
				c.a = (fx)s16at(f, o) * 64;
				c.b = (fx)s16at(f, o + 2) * 64;
				c.c = (fx)s16at(f, o + 4) * 64;
				c.d = (fx)s16at(f, o + 6) * 64;
				o += 8;
			}
			c = vm_mul(&c, m);
			tt_glyph(f, kid, p, &c, depth + 1, budget);
		} while ((how & 0x20) && o < end);
		return 1;
	}
	if (!nc || o + nc * 2 + 2 > end)
		return 1;
	npt = r16(f, o + nc * 2 - 2) + 1;
	flags = o + nc * 2 + 2 + r16(f, o + nc * 2);
	/* Once through the flags, to see where the numbers begin. */
	for (i = 0, fo = flags, want = 0; i < npt; ) {
		u32 k = 1;

		if (fo >= end)
			return 1;
		fl = f->d[fo++];
		if (fl & 8)
			k += r8(f, fo++);
		if (k > npt - i)
			k = npt - i;
		want += k * (fl & 2 ? 1 : fl & 16 ? 0 : 2);
		i += k;
	}
	xo = fo;
	yo = fo + want;
	memset(&r, 0, sizeof(r));
	r.p = p;
	r.m = m;
	for (i = 0, a = 0, fo = flags; i < npt; i++) {
		if (rep) {
			rep--;
		} else {
			fl = (u8)r8(f, fo++);
			if (fl & 8)
				rep = (int)r8(f, fo++);
		}
		if (fl & 2) {
			int v = (int)r8(f, xo++);

			x += fl & 16 ? v : -v;
		} else if (!(fl & 16)) {
			x += s16at(f, xo);
			xo += 2;
		}
		if (fl & 4) {
			int v = (int)r8(f, yo++);

			y += fl & 32 ? v : -v;
		} else if (!(fl & 32)) {
			y += s16at(f, yo);
			yo += 2;
		}
		tt_pt(&r, FXI(x), FXI(y), fl & 1);
		if (a < nc && i == r16(f, o + a * 2)) {
			tt_end(&r);
			a++;
		}
	}
	tt_end(&r);
	return 1;
}

/* By the name in the "post" table, for the names that are written out. */
static int tt_named(struct vfont *f, const char *name, u32 len)
{
	u32 n, i, o, end = f->post + f->npost, want = 0;

	if (!f->npost || r32(f, f->post) != 0x20000)
		return 0;
	n = r16(f, f->post + 32);
	o = f->post + 34 + n * 2;
	for (i = 258; o < end; o += r8(f, o) + 1, i++)
		if (r8(f, o) == len && o + 1 + len <= end &&
		    !memcmp(f->d + o + 1, name, len)) {
			want = i;
			break;
		}
	for (i = 0; want && i < n; i++)
		if (r16(f, f->post + 34 + i * 2) == want)
			return (int)i;
	return 0;
}

static int cmap_look(struct vfont *f, u32 t, u32 code)
{
	u32 kind = r16(f, t), i, n;

	switch (kind) {
	case 0:
		return code < 256 ? (int)r8(f, t + 6 + code) : 0;
	case 4:
		n = r16(f, t + 6) / 2;
		if (code > 0xffff)
			return 0;
		for (i = 0; i < n; i++) {
			u32 end = r16(f, t + 14 + i * 2), from, ro, at;

			if (code > end)
				continue;
			from = r16(f, t + 16 + n * 2 + i * 2);
			if (code < from)
				return 0;
			at = t + 16 + n * 6 + i * 2;
			ro = r16(f, at);
			if (ro) {
				u32 g = r16(f, at + ro + (code - from) * 2);

				if (!g)
					return 0;
				code = g;
			}
			return (int)((code + r16(f, t + 16 + n * 4 + i * 2)) &
				     0xffff);
		}
		return 0;
	case 6:
		i = r16(f, t + 6);
		n = r16(f, t + 8);
		return code >= i && code - i < n ?
		       (int)r16(f, t + 10 + (code - i) * 2) : 0;
	case 12:
		n = r32(f, t + 12);
		for (i = 0; i < n && t + 16 + i * 12 + 12 <= f->n &&
		     i < 65536; i++) {
			u32 e = t + 16 + i * 12, a = r32(f, e);

			if (code >= a && code <= r32(f, e + 4))
				return (int)((r32(f, e + 8) + code - a) &
					     0xffff);
		}
		return 0;
	}
	return 0;
}

int vf_code(struct vfont *f, int platform, int enc, u32 code)
{
	u32 n, i;

	if (!f->ncmap)
		return 0;
	n = r16(f, f->cmap + 2);
	for (i = 0; i < n && i < 40; i++) {
		u32 e = f->cmap + 4 + i * 8;

		if ((platform < 0 || (int)r16(f, e) == platform) &&
		    (enc < 0 || (int)r16(f, e + 2) == enc)) {
			u32 t = r32(f, e + 4);

			if (t >= f->ncmap)
				continue;
			return cmap_look(f, f->cmap + t, code);
		}
	}
	return 0;
}

fx vf_advance(struct vfont *f, int g)
{
	if (!f->nhm || g < 0)
		return 0;
	if (g >= f->nhm)
		g = f->nhm - 1;
	return FXI(r16(f, f->hmtx + (u32)g * 4)) / (f->upem ? f->upem : 1000);
}

/* ------------------------------------------------------------------ *
 * CFF
 * ------------------------------------------------------------------ */
/* An index: how many, how wide the offsets are, the offsets, the data. */
static u32 ix_count(const struct vfont *f, const u8 *ix)
{
	return ix && f->end - ix >= 3 ? (u32)ix[0] << 8 | ix[1] : 0;
}

static u32 ix_off(const u8 *p, int size)
{
	u32 v = 0;

	while (size--)
		v = v << 8 | *p++;
	return v;
}

static const u8 *ix_get(const struct vfont *f, const u8 *ix, u32 i, u32 *len)
{
	u32 n = ix_count(f, ix), size, a, b, room;
	const u8 *data;

	*len = 0;
	if (i >= n)
		return NULL;
	size = ix[2];
	room = (u32)(f->end - ix);
	if (size < 1 || size > 4 || 3 + (n + 1) * size > room)
		return NULL;
	a = ix_off(ix + 3 + i * size, (int)size);
	b = ix_off(ix + 3 + (i + 1) * size, (int)size);
	data = ix + 3 + (n + 1) * size - 1;
	room = (u32)(f->end - data);
	if (a < 1 || b < a || b > room)
		return NULL;
	*len = b - a;
	return data + a;
}

static const u8 *ix_skip(const struct vfont *f, const u8 *ix)
{
	u32 n = ix_count(f, ix), size, last;

	if (!ix || f->end - ix < 2)
		return NULL;
	if (!n)
		return ix + 2;
	size = ix[2];
	if (size < 1 || size > 4 || 3 + (n + 1) * size > (u32)(f->end - ix))
		return NULL;
	last = ix_off(ix + 3 + n * size, (int)size);
	ix += 3 + (n + 1) * size - 1;
	return last <= (u32)(f->end - ix) ? ix + last : NULL;
}

/* A dictionary's operands for `op`; 12 x is 1200 + x. */
static int cff_op(const u8 *p, u32 n, int op, fx *v, int max)
{
	const u8 *end = p + n;
	fx st[48];
	int k = 0;

	while (p < end) {
		int b = *p++;

		if (b <= 21) {
			if (b == 12 && p < end)
				b = 1200 + *p++;
			if (b == op) {
				if (k > max)
					k = max;
				memcpy(v, st, (u32)k * sizeof(fx));
				return k;
			}
			k = 0;
			continue;
		}
		if (k >= 48)
			return 0;
		if (b == 28 && end - p >= 2) {
			st[k++] = FXI((s16)(p[0] << 8 | p[1]));
			p += 2;
		} else if (b == 29 && end - p >= 4) {
			st[k++] = FXI((s32)((u32)p[0] << 24 | (u32)p[1] << 16 |
					    (u32)p[2] << 8 | p[3]));
			p += 4;
		} else if (b == 30) {
			static const char dig[] = "0123456789.EE?-";
			char t[40];
			int l = 0, stop = 0;

			while (p < end && !stop) {
				int c = *p++, h;

				for (h = 0; h < 2 && !stop; h++, c <<= 4) {
					int d = c >> 4 & 15;

					if (d == 15) {
						stop = 1;
					} else if (l < 38) {
						t[l++] = dig[d];
						if (d == 12)
							t[l++] = '-';
					}
				}
			}
			st[k] = 0;
			fx_parse((u8 *)t, (u8 *)t + l, &st[k]);
			k++;
		} else if (b >= 32 && b <= 246) {
			st[k++] = FXI(b - 139);
		} else if (b >= 247 && b <= 250 && p < end) {
			st[k++] = FXI((b - 247) * 256 + *p++ + 108);
		} else if (b >= 251 && b <= 254 && p < end) {
			st[k++] = FXI(-(b - 251) * 256 - *p++ - 108);
		}
	}
	return 0;
}

static u32 fxu(fx v) { return v < 0 ? 0 : (u32)(v >> FX_BITS); }

static const u8 *cff_private(struct vfont *f, const u8 *dict, u32 n)
{
	fx v[2];
	u32 off, len, base = f->cn, sub;
	const u8 *start = f->end - base;

	if (cff_op(dict, n, 18, v, 2) != 2)
		return NULL;
	len = fxu(v[0]);
	off = fxu(v[1]);
	if (off >= base || len > base - off)
		return NULL;
	if (cff_op(start + off, len, 19, v, 1) != 1)
		return NULL;
	sub = fxu(v[0]);
	return sub < base - off ? start + off + sub : NULL;
}

/* From here on offsets are from the start of the CFF part. */
static u32 c8(const struct vfont *f, u32 o)
{
	const u8 *s = f->end - f->cn;

	return o < f->cn ? s[o] : 0;
}

static u32 c16(const struct vfont *f, u32 o)
{
	return c8(f, o) << 8 | c8(f, o + 1);
}

static int cff_open(struct vfont *f, const u8 *d, u32 n)
{
	const u8 *names, *tops, *strings, *top;
	u32 ntop, off;
	fx v[6];

	if (n < 8 || d[0] != 1 || d[2] >= n)
		return 0;
	f->end = d + n;
	f->cn = n;
	names = d + d[2];
	tops = ix_skip(f, names);
	strings = tops ? ix_skip(f, tops) : NULL;
	f->gsub = strings ? ix_skip(f, strings) : NULL;
	top = ix_get(f, tops, 0, &ntop);
	if (!top || cff_op(top, ntop, 17, v, 1) != 1)
		return 0;
	off = fxu(v[0]);
	if (off >= n)
		return 0;
	f->cs = d + off;
	f->nglyph = (int)ix_count(f, f->cs);
	f->upem = 1000;
	f->fm = vm_one;
	if (cff_op(top, ntop, 1207, v, 6) == 6 && v[0] > 0) {
		f->upem = units(v[0]);
		f->topm = 1;
		f->fm.c = v[2] * f->upem;
	}
	f->charset = cff_op(top, ntop, 15, v, 1) ? fxu(v[0]) : 0;
	f->encoding = cff_op(top, ntop, 16, v, 1) ? fxu(v[0]) : 0;
	f->cid = cff_op(top, ntop, 1230, v, 3) == 3;
	if (f->cid) {
		f->fdarray = cff_op(top, ntop, 1236, v, 1) ? fxu(v[0]) : 0;
		f->fdselect = cff_op(top, ntop, 1237, v, 1) ? fxu(v[0]) : 0;
		if (f->fdarray >= n)
			f->fdarray = 0;
	} else {
		f->lsub = cff_private(f, top, ntop);
	}
	/* Strings, for the names, are found again from the top. */
	f->t1n = strings ? (u32)(strings - d) : 0;
	f->kind = VF_CFF;
	return 1;
}

static u32 cff_sid(const struct vfont *f, int g)
{
	u32 o = f->charset, kind, i = 1, a, left;

	if (g <= 0)
		return 0;
	if (o <= 2)
		return o == 0 && !f->cid && g < 229 ? (u32)g : f->cid ?
		       (u32)g : 0;
	kind = c8(f, o++);
	if (kind == 0)
		return c16(f, o + ((u32)g - 1) * 2);
	while (o < f->cn) {
		a = c16(f, o);
		left = kind == 1 ? c8(f, o + 2) : c16(f, o + 2);
		if ((u32)g <= i + left)
			return a + ((u32)g - i);
		i += left + 1;
		o += kind == 1 ? 3 : 4;
	}
	return 0;
}

int vf_cid(struct vfont *f, u32 cid)
{
	int g;

	if (f->kind != VF_CFF || !f->cid)
		return cid < (u32)f->nglyph ? (int)cid : 0;
	if (f->charset <= 2)
		return cid < (u32)f->nglyph ? (int)cid : 0;
	/* The usual case is that they are the same. */
	if (cid < (u32)f->nglyph && cff_sid(f, (int)cid) == cid)
		return (int)cid;
	for (g = 1; g < f->nglyph; g++)
		if (cff_sid(f, g) == cid)
			return g;
	return 0;
}

static int cff_named(struct vfont *f, const char *name, int len)
{
	const u8 *strings = f->end - f->cn + f->t1n, *s;
	int g;
	u32 n, std = 0;

	for (g = 0; g < STD_STRINGS; g++) {
		const char *t = g ? std_string(g) : ".notdef";

		if (same(t, (const u8 *)name, (u32)len)) {
			std = (u32)g + 1;
			break;
		}
	}
	for (g = 1; g < f->nglyph; g++) {
		u32 sid = cff_sid(f, g);

		if (std ? sid == std - 1 : sid >= STD_STRINGS &&
		    (s = ix_get(f, strings, sid - STD_STRINGS, &n)) != NULL &&
		    n == (u32)len && !memcmp(s, name, n))
			return g;
	}
	return 0;
}

static int cff_by_sid(struct vfont *f, u32 sid)
{
	int g;

	for (g = 1; sid && g < f->nglyph; g++)
		if (cff_sid(f, g) == sid)
			return g;
	return 0;
}

static int cff_builtin(struct vfont *f, int code)
{
	u32 o = f->encoding, kind, n, i, g = 1;

	if (o <= 1)
		return cff_by_sid(f, enc_standard[code & 255]);
	kind = c8(f, o);
	n = c8(f, o + 1);
	o += 2;
	if ((kind & 127) == 0) {
		for (i = 0; i < n; i++)
			if (c8(f, o + i) == (u32)code)
				return (int)(i + 1);
		o += n;
	} else {
		for (i = 0; i < n; i++, o += 2) {
			u32 a = c8(f, o), left = c8(f, o + 1);

			if ((u32)code >= a && (u32)code <= a + left)
				return (int)(g + (u32)code - a);
			g += left + 1;
		}
	}
	if (kind & 128) {
		n = c8(f, o++);
		for (i = 0; i < n; i++, o += 3)
			if (c8(f, o) == (u32)code)
				return cff_by_sid(f, c16(f, o + 1));
	}
	return 0;
}

struct cs {
	struct vfont *f;
	struct vpath *p;
	const struct vmat *m;
	fx  st[64];
	int n, hints, first, steps, done;
	fx  x, y;
	const u8 *lsub;
	/* Type 1 */
	fx  ps[24];
	int nps, flex, nflex;
	fx  fl[14];
	fx  sbx;
};

static void c_move(struct cs *c, fx dx, fx dy)
{
	vp_close(c->p);
	c->x = fx_clamp(c->x + dx);
	c->y = fx_clamp(c->y + dy);
	vp_move(c->p, c->m, c->x, c->y);
}

static void c_line(struct cs *c, fx dx, fx dy)
{
	c->x = fx_clamp(c->x + dx);
	c->y = fx_clamp(c->y + dy);
	vp_line(c->p, c->m, c->x, c->y);
}

static void c_curve(struct cs *c, fx a, fx b, fx d, fx e, fx g, fx h)
{
	fx x1 = fx_clamp(c->x + a), y1 = fx_clamp(c->y + b);
	fx x2 = fx_clamp(x1 + d), y2 = fx_clamp(y1 + e);

	c->x = fx_clamp(x2 + g);
	c->y = fx_clamp(y2 + h);
	vp_curve(c->p, c->m, x1, y1, x2, y2, c->x, c->y);
}

static int bias(u32 n) { return n < 1240 ? 107 : n < 33900 ? 1131 : 32768; }

static void cff_glyph(struct cs *c, int g, int depth);

static void cs2(struct cs *c, const u8 *p, u32 len, int depth)
{
	const u8 *end = p + len;
	fx *s = c->st, t;
	int i, k;

	if (depth > 10)
		return;
	while (p < end && !c->done && !c->p->bad) {
		int b = *p++;

		if (++c->steps > 200000)
			c->done = 1;
		if (b >= 32 || b == 28) {
			fx v = 0;

			if (b == 28 && end - p >= 2) {
				v = FXI((s16)(p[0] << 8 | p[1]));
				p += 2;
			} else if (b <= 246) {
				v = FXI(b - 139);
			} else if (b <= 250 && p < end) {
				v = FXI((b - 247) * 256 + *p++ + 108);
			} else if (b <= 254 && p < end) {
				v = FXI(-(b - 251) * 256 - *p++ - 108);
			} else if (b == 255 && end - p >= 4) {
				v = (fx)(s32)((u32)p[0] << 24 | (u32)p[1] <<
					      16 | (u32)p[2] << 8 | p[3]) *
				    16;
				p += 4;
			}
			if (c->n < 64)
				s[c->n++] = v;
			continue;
		}
		switch (b) {
		case 1: case 3: case 18: case 23:	/* stems */
			c->hints += c->n / 2;
			c->first = 0;
			break;
		case 19: case 20:
			c->hints += c->n / 2;
			c->first = 0;
			k = (c->hints + 7) / 8;
			if (k > end - p)
				k = (int)(end - p);
			p += k;
			break;
		case 21:
			if (c->n >= 2)
				c_move(c, s[c->n - 2], s[c->n - 1]);
			c->first = 0;
			break;
		case 22:
			if (c->n >= 1)
				c_move(c, s[c->n - 1], 0);
			c->first = 0;
			break;
		case 4:
			if (c->n >= 1)
				c_move(c, 0, s[c->n - 1]);
			c->first = 0;
			break;
		case 5:
			for (i = 0; i + 1 < c->n; i += 2)
				c_line(c, s[i], s[i + 1]);
			break;
		case 6: case 7:
			for (i = 0, k = b == 6; i < c->n; i++, k = !k)
				c_line(c, k ? s[i] : 0, k ? 0 : s[i]);
			break;
		case 8:
			for (i = 0; i + 5 < c->n; i += 6)
				c_curve(c, s[i], s[i + 1], s[i + 2], s[i + 3],
					s[i + 4], s[i + 5]);
			break;
		case 24:
			for (i = 0; i + 7 < c->n; i += 6)
				c_curve(c, s[i], s[i + 1], s[i + 2], s[i + 3],
					s[i + 4], s[i + 5]);
			if (i + 1 < c->n)
				c_line(c, s[i], s[i + 1]);
			break;
		case 25:
			for (i = 0; i + 7 < c->n; i += 2)
				c_line(c, s[i], s[i + 1]);
			if (i + 5 < c->n)
				c_curve(c, s[i], s[i + 1], s[i + 2], s[i + 3],
					s[i + 4], s[i + 5]);
			break;
		case 26: case 27:
			i = c->n & 1;
			t = i ? s[0] : 0;
			for (; i + 3 < c->n; i += 4, t = 0)
				if (b == 26)
					c_curve(c, t, s[i], s[i + 1],
						s[i + 2], 0, s[i + 3]);
				else
					c_curve(c, s[i], t, s[i + 1],
						s[i + 2], s[i + 3], 0);
			break;
		case 30: case 31:
			for (i = 0, k = b == 31; i + 3 < c->n; i += 4, k = !k) {
				t = c->n - i == 5 ? s[i + 4] : 0;
				if (k)
					c_curve(c, s[i], 0, s[i + 1],
						s[i + 2], t, s[i + 3]);
				else
					c_curve(c, 0, s[i], s[i + 1],
						s[i + 2], s[i + 3], t);
			}
			break;
		case 10: case 29: {
			const u8 *ix = b == 10 ? c->lsub : c->f->gsub, *q;
			u32 l;

			if (c->n < 1)
				break;
			k = (int)(s[--c->n] >> FX_BITS) +
			    bias(ix_count(c->f, ix));
			q = k >= 0 ? ix_get(c->f, ix, (u32)k, &l) : NULL;
			if (q)
				cs2(c, q, l, depth + 1);
			continue;	/* what is on the stack stays */
		}
		case 11:
			return;
		case 14:
			if (c->n >= 4) {	/* an accented one, the old way */
				fx dx = s[c->n - 4], dy = s[c->n - 3];
				int ba = (int)(s[c->n - 2] >> FX_BITS) & 255;
				int ac = (int)(s[c->n - 1] >> FX_BITS) & 255;

				vp_close(c->p);
				if (depth < 9) {
					ba = cff_by_sid(c->f, enc_standard[ba]);
					ac = cff_by_sid(c->f, enc_standard[ac]);
					c->n = 0;
					c->x = c->y = 0;
					cff_glyph(c, ba, 10);
					c->n = 0;
					c->x = dx;
					c->y = dy;
					c->done = 0;
					cff_glyph(c, ac, 10);
				}
			}
			vp_close(c->p);
			c->done = 1;
			return;
		case 12:
			b = p < end ? *p++ : 0;
			switch (b) {
			case 34:	/* hflex */
				if (c->n < 7)
					break;
				c_curve(c, s[0], 0, s[1], s[2], s[3], 0);
				c_curve(c, s[4], 0, s[5], -s[2], s[6], 0);
				break;
			case 35:	/* flex */
				if (c->n < 12)
					break;
				c_curve(c, s[0], s[1], s[2], s[3], s[4], s[5]);
				c_curve(c, s[6], s[7], s[8], s[9], s[10],
					s[11]);
				break;
			case 36:	/* hflex1 */
				if (c->n < 9)
					break;
				c_curve(c, s[0], s[1], s[2], s[3], s[4], 0);
				c_curve(c, s[5], 0, s[6], s[7], s[8],
					-(s[1] + s[3] + s[7]));
				break;
			case 37: {	/* flex1 */
				fx dx, dy;

				if (c->n < 11)
					break;
				dx = s[0] + s[2] + s[4] + s[6] + s[8];
				dy = s[1] + s[3] + s[5] + s[7] + s[9];
				k = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy);
				c_curve(c, s[0], s[1], s[2], s[3], s[4], s[5]);
				c_curve(c, s[6], s[7], s[8], s[9],
					k ? s[10] : -dx, k ? -dy : s[10]);
				break;
			}
			}
			break;
		}
		c->n = 0;
	}
}

static void cff_glyph(struct cs *c, int g, int depth)
{
	struct vfont *f = c->f;
	const struct vmat *was = c->m;
	struct vmat at;
	fx v[6];
	u32 n;
	const u8 *p = g >= 0 ? ix_get(f, f->cs, (u32)g, &n) : NULL;

	if (!p)
		return;
	c->lsub = f->lsub;
	if (f->cid && f->fdarray) {
		u32 o = f->fdselect, fd = 0, k, nd;
		const u8 *d;

		if (o && c8(f, o) == 0) {
			fd = c8(f, o + 1 + (u32)g);
		} else if (o && c8(f, o) == 3) {
			nd = c16(f, o + 1);
			for (k = 0; k < nd; k++)
				if (c16(f, o + 3 + k * 3) <= (u32)g &&
				    c16(f, o + 6 + k * 3) > (u32)g) {
					fd = c8(f, o + 5 + k * 3);
					break;
				}
		}
		d = ix_get(f, f->end - f->cn + f->fdarray, fd, &nd);
		c->lsub = d ? cff_private(f, d, nd) : NULL;
		if (d && cff_op(d, nd, 1207, v, 6) == 6 && v[0] > 0) {
			struct vmat in = vm_one;

			/* On top of the font's own, if it has one. */
			k = (u32)units(v[0]);
			in.a = FX1 / (fx)k;
			in.d = FX1 / (fx)k;
			in.c = v[2];
			if (!f->topm) {
				in.a = in.d = FX1 * 1000 / (fx)k;
				in.c *= 1000;
			}
			at = vm_mul(&in, c->m);
			c->m = &at;
		}
	}
	c->hints = 0;
	cs2(c, p, n, depth > 9 ? 9 : depth);
	vp_close(c->p);
	c->m = was;
}

/* ------------------------------------------------------------------ *
 * Type 1
 * ------------------------------------------------------------------ */
static u32 unscramble(const u8 *in, u32 n, u8 *out, u32 key, u32 skip)
{
	u32 i;

	for (i = 0; i < n; i++) {
		u8 c = in[i], v = (u8)(c ^ (key >> 8));

		key = ((c + key) * 52845 + 22719) & 0xffff;
		if (i >= skip)
			out[i - skip] = v;
	}
	return n > skip ? n - skip : 0;
}

static const u8 *find(const u8 *p, const u8 *end, const char *what)
{
	u32 n = (u32)strlen(what);

	for (; end - p >= (int)n; p++)
		if (*p == (u8)what[0] && !memcmp(p, what, n))
			return p + n;
	return NULL;
}

static int blank(int c)
{
	return c == ' ' || c == '\n' || c == '\r' || c == '\t' || !c;
}

static const u8 *t1_int(const u8 *p, const u8 *end, int *v)
{
	fx t = 0;
	int k;

	while (p < end && blank(*p))
		p++;
	k = fx_parse(p, end, &t);
	*v = (int)(t >> FX_BITS);
	return k && t >= 0 && t < FXI(1 << 20) ? p + k : NULL;
}

/* "<length> RD <bytes>": to the bytes. */
static const u8 *t1_bytes(const u8 *p, const u8 *end, int *len)
{
	p = t1_int(p, end, len);
	if (!p)
		return NULL;
	while (p < end && blank(*p))
		p++;
	while (p < end && !blank(*p))
		p++;
	p++;
	return p < end && *len <= end - p ? p : NULL;
}

static int hexval(int c)
{
	return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' &&
	       (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
}

static int t1_open(struct vfont *f)
{
	const u8 *d = f->d, *end = f->d + f->n, *p, *q, *priv, *pend;
	u8 *raw, *t;
	u32 n = 0, k;
	int iv = 4, cap, i;

	/* PFB wraps the parts in headers of six bytes; take those out. */
	raw = kmalloc(f->n + 1);
	t = kmalloc(f->n + 1);
	if (!raw || !t)
		goto no;
	if (d[0] == 0x80) {
		u32 o = 0;

		while (o + 6 <= f->n && d[o] == 0x80 && d[o + 1] != 3) {
			u32 l = (u32)d[o + 2] | (u32)d[o + 3] << 8 |
				(u32)d[o + 4] << 16 | (u32)d[o + 5] << 24;

			o += 6;
			if (l > f->n - o)
				l = f->n - o;
			memcpy(raw + n, d + o, l);
			n += l;
			o += l;
		}
	} else {
		memcpy(raw, d, f->n);
		n = f->n;
	}
	end = raw + n;
	p = find(raw, end, "eexec");
	if (!p)
		goto no;
	f->upem = 1000;
	f->fm = vm_one;
	q = find(raw, p, "/FontMatrix");
	if (q) {
		fx v = 0;

		while (q < p && (blank(*q) || *q == '[' || *q == '{'))
			q++;
		if (fx_parse(q, p, &v) && v > 0 && FX1 / v < 20000)
			f->upem = v > 1040 && v < 1058 ? 1000 :
				  (int)((FX1 + v / 2) / v);
	}
	/* Its own encoding: "dup 65 /A put", if it is not the standard one. */
	q = find(raw, p, "/Encoding");
	if (q) {
		const u8 *stop = find(q, p, "def");
		const u8 *s = find(q, p, "StandardEncoding");

		if (s && stop && s < stop) {
			for (i = 0; i < 256; i++) {
				const char *nm = std_string(enc_standard[i]);

				if (!enc_standard[i])
					continue;
				f->t1enc[i] = (const u8 *)nm;
				f->t1encn[i] = (u8)strlen(nm);
			}
		} else {
			const u8 *next;

			stop = find(q, p, "readonly");
			if (!stop)
				stop = p;
			while ((q = find(q, stop, "dup")) != NULL) {
				next = t1_int(q, stop, &i);
				if (!next)
					continue;
				while (next < stop && blank(*next))
					next++;
				if (next < stop && *next == '/' && i < 256) {
					const u8 *e = ++next;
					u32 at = (u32)(next - raw);

					while (e < stop && !blank(*e))
						e++;
					/* Kept where it will stay. */
					f->t1enc[i] = f->d[0] == 0x80 ?
						      f->d + at + 6 :
						      f->d + at;
					f->t1encn[i] = e - next > 60 ? 60 :
						       (u8)(e - next);
				}
			}
		}
	}
	while (p < end && blank(*p))
		p++;
	for (k = 0, i = 0; k < 4 && p + k < end; k++)
		i += hexval(p[k]) >= 0;
	if (i == 4) {			/* written out in letters */
		u32 o = 0;
		int hi = -1;

		for (q = p; q < end; q++) {
			int v = hexval(*q);

			if (v < 0)
				continue;
			if (hi < 0) {
				hi = v;
			} else {
				t[o++] = (u8)(hi << 4 | v);
				hi = -1;
			}
		}
		memcpy(raw, t, o);
		p = raw;
		end = raw + o;
	}
	k = unscramble(p, (u32)(end - p), t, 55665, 4);
	kfree(raw);
	raw = NULL;
	f->t1 = t;
	f->t1n = k;
	priv = t;
	pend = t + k;

	q = find(priv, pend, "/lenIV");
	if (q)
		t1_int(q, pend, &iv);
	if (iv < 0 || iv > 16)
		iv = 4;
	q = find(priv, pend, "/Subrs");
	if (q && t1_int(q, pend, &cap) && cap > 0 && cap < 20000) {
		const u8 *stop = find(q, pend, "/CharStrings");

		if (!stop)
			stop = pend;
		f->t1s = kcalloc((u32)cap, sizeof(*f->t1s));
		f->t1sn = kcalloc((u32)cap, sizeof(*f->t1sn));
		f->nt1s = f->t1s && f->t1sn ? cap : 0;
		while (f->nt1s && (q = find(q, stop, "dup")) != NULL) {
			const u8 *b;
			int len;

			b = t1_int(q, stop, &i);
			b = b ? t1_bytes(b, pend, &len) : NULL;
			if (!b)
				continue;
			if (i < cap && !f->t1s[i] && len < 65536) {
				u8 *w = t + (b - t);

				f->t1sn[i] = (u16)unscramble(b, (u32)len, w,
							     4330, (u32)iv);
				f->t1s[i] = w;
			}
			q = b + len;
			if (q >= stop)
				break;
		}
	}
	q = find(priv, pend, "/CharStrings");
	if (!q || !t1_int(q, pend, &cap) || cap < 1 || cap > 20000)
		goto no;
	cap++;
	f->t1g = kcalloc((u32)cap, sizeof(*f->t1g));
	if (!f->t1g)
		goto no;
	/* Number 0 is the one for what is missing. */
	f->nglyph = 1;
	while (q < pend && f->nglyph < cap) {
		const u8 *nm, *b;
		int len;

		while (q < pend && *q != '/' && *q != 'e')
			q++;
		if (q >= pend || (*q == 'e' && pend - q > 3 && q[1] == 'n' &&
				  q[2] == 'd'))
			break;
		if (*q++ != '/')
			continue;
		nm = q;
		while (q < pend && !blank(*q))
			q++;
		b = t1_bytes(q, pend, &len);
		if (b && len < 65536) {
			struct t1name *g = &f->t1g[f->nglyph];
			u8 *w = t + (b - t);
			u32 l = (u32)(q - nm);

			g->name = nm;
			g->nname = (u16)(l > 100 ? 100 : l);
			g->ncode = (u16)unscramble(b, (u32)len, w, 4330,
						   (u32)iv);
			g->code = w;
			if (same(".notdef", nm, l))
				f->t1g[0] = *g;
			else
				f->nglyph++;
			q = b + len;
		}
	}
	f->kind = VF_TYPE1;
	return 1;
no:
	kfree(raw);
	if (t != f->t1)
		kfree(t);
	return 0;
}

static int t1_named(struct vfont *f, const u8 *name, u32 len)
{
	int g;

	for (g = 1; g < f->nglyph; g++)
		if (f->t1g[g].nname == len &&
		    !memcmp(f->t1g[g].name, name, len))
			return g;
	return 0;
}

static void cs1(struct cs *c, const u8 *p, u32 len, int depth)
{
	const u8 *end = p + len;
	fx *s = c->st;
	int i, k;

	if (depth > 10)
		return;
	while (p < end && !c->done && !c->p->bad) {
		int b = *p++;

		if (++c->steps > 100000)
			c->done = 1;
		if (b >= 32) {
			fx v = 0;

			if (b <= 246) {
				v = FXI(b - 139);
			} else if (b <= 250 && p < end) {
				v = FXI((b - 247) * 256 + *p++ + 108);
			} else if (b <= 254 && p < end) {
				v = FXI(-(b - 251) * 256 - *p++ - 108);
			} else if (b == 255 && end - p >= 4) {
				v = FXI((s32)((u32)p[0] << 24 | (u32)p[1] <<
					      16 | (u32)p[2] << 8 | p[3]));
				p += 4;
			}
			if (c->n < 64)
				s[c->n++] = v;
			continue;
		}
		if (c->n < 6)		/* what a short one lacks is 0 */
			memset(s + c->n, 0, (u32)(6 - c->n) * sizeof(*s));
		switch (b) {
		case 4: case 21: case 22: {
			fx dx = b == 4 ? 0 : s[0];
			fx dy = b == 22 ? 0 : b == 4 ? s[0] : s[1];

			if (c->flex) {
				c->x = fx_clamp(c->x + dx);
				c->y = fx_clamp(c->y + dy);
				if (c->nflex < 14) {
					c->fl[c->nflex++] = c->x;
					c->fl[c->nflex++] = c->y;
				}
			} else {
				c_move(c, dx, dy);
			}
			break;
		}
		case 5: c_line(c, s[0], s[1]); break;
		case 6: c_line(c, s[0], 0); break;
		case 7: c_line(c, 0, s[0]); break;
		case 8:
			c_curve(c, s[0], s[1], s[2], s[3], s[4], s[5]);
			break;
		case 30: c_curve(c, 0, s[0], s[1], s[2], s[3], 0); break;
		case 31: c_curve(c, s[0], 0, s[1], s[2], 0, s[3]); break;
		case 9: vp_close(c->p); break;
		case 13:
			c->sbx = s[0];
			c->x = fx_clamp(c->x + s[0]);
			break;
		case 10:
			if (c->n < 1)
				break;
			k = (int)(s[--c->n] >> FX_BITS);
			if (k >= 0 && k < c->f->nt1s && c->f->t1s[k])
				cs1(c, c->f->t1s[k], c->f->t1sn[k], depth + 1);
			continue;
		case 11: return;
		case 14:
			vp_close(c->p);
			c->done = 1;
			return;
		case 12:
			b = p < end ? *p++ : 0;
			if (b == 12) {		/* div */
				if (c->n >= 2) {
					s[c->n - 2] = fx_div(s[c->n - 2],
							     s[c->n - 1]);
					c->n--;
				}
				continue;
			}
			if (b == 17) {		/* pop */
				if (c->n < 64)
					s[c->n++] = c->nps ?
						    c->ps[--c->nps] : 0;
				continue;
			}
			if (b == 16) {		/* callothersubr */
				int what, na;

				if (c->n < 2)
					break;
				what = (int)(s[--c->n] >> FX_BITS);
				na = (int)(s[--c->n] >> FX_BITS);
				if (na < 0 || na > c->n)
					na = c->n;
				c->nps = 0;
				if (what == 1) {
					c->flex = 1;
					c->nflex = 0;
				} else if (what == 0 && c->flex) {
					fx *l = c->fl;

					c->flex = 0;
					if (c->nflex == 14) {
						vp_curve(c->p, c->m, l[2],
							 l[3], l[4], l[5],
							 l[6], l[7]);
						vp_curve(c->p, c->m, l[8],
							 l[9], l[10], l[11],
							 l[12], l[13]);
					}
					c->ps[c->nps++] = c->y;
					c->ps[c->nps++] = c->x;
				} else if (what == 3) {
					c->ps[c->nps++] = FXI(3);
				} else if (what != 2) {
					for (i = 0; i < na && i < 24; i++)
						c->ps[c->nps++] =
							s[c->n - 1 - i];
				}
				c->n -= na;
				continue;
			}
			if (b == 6 && c->n >= 5 && depth < 9) {	/* seac */
				fx asb = s[0], dx = s[1], dy = s[2];
				int ba = (int)(s[3] >> FX_BITS) & 255, g;
				int ac = (int)(s[4] >> FX_BITS) & 255;
				fx sbx = c->sbx;
				const char *nm;

				vp_close(c->p);
				nm = std_string(enc_standard[ba]);
				g = t1_named(c->f, (const u8 *)nm,
					     (u32)strlen(nm));
				c->n = 0;
				c->x = c->y = 0;
				cs1(c, c->f->t1g[g].code, c->f->t1g[g].ncode,
				    9);
				nm = std_string(enc_standard[ac]);
				g = t1_named(c->f, (const u8 *)nm,
					     (u32)strlen(nm));
				c->n = 0;
				c->done = 0;
				c->x = sbx - asb + dx;
				c->y = dy;
				cs1(c, c->f->t1g[g].code, c->f->t1g[g].ncode,
				    9);
				c->done = 1;
				return;
			}
			if (b == 7) {		/* sbw */
				c->sbx = s[0];
				c->x = fx_clamp(c->x + s[0]);
				c->y = fx_clamp(c->y + s[1]);
			}
			break;
		}
		c->n = 0;
	}
}

/* ------------------------------------------------------------------ *
 * Any of them
 * ------------------------------------------------------------------ */
int vf_open(struct vfont *f, const u8 *d, u32 n)
{
	u32 tag;

	memset(f, 0, sizeof(*f));
	f->d = d;
	f->n = n;
	if (n < 16)
		return 0;
	tag = r32(f, 0);
	if (tag == 0x00010000 || tag == 0x74727565 || tag == 0x74746366 ||
	    tag == 0x4f54544f)
		return tt_open(f);
	if (d[0] == 1 && d[1] < 4 && d[2] >= 4 && d[2] < 32)
		return cff_open(f, d, n);
	if (d[0] == 0x80 || (d[0] == '%' && d[1] == '!'))
		return t1_open(f);
	return 0;
}

void vf_close(struct vfont *f)
{
	kfree(f->t1);
	kfree(f->t1g);
	kfree(f->t1s);
	kfree(f->t1sn);
	memset(f, 0, sizeof(*f));
}

int vf_glyph(struct vfont *f, int g, struct vpath *p, const struct vmat *m)
{
	struct vmat k = *m;
	struct cs *c;
	int budget = 60;

	if (g < 0 || g >= f->nglyph || f->kind == VF_NONE || !f->upem)
		return 0;
	k.a /= f->upem;
	k.b /= f->upem;
	k.c /= f->upem;
	k.d /= f->upem;
	if (f->kind == VF_TRUETYPE)
		return tt_glyph(f, g, p, &k, 0, &budget);
	k = vm_mul(&f->fm, &k);
	c = kcalloc(1, sizeof(*c));
	if (!c)
		return 0;
	c->f = f;
	c->p = p;
	c->m = &k;
	if (f->kind == VF_CFF)
		cff_glyph(c, g, 0);
	else if (f->t1g[g].code)
		cs1(c, f->t1g[g].code, f->t1g[g].ncode, 0);
	vp_close(p);
	kfree(c);
	return 1;
}

int vf_unicode(struct vfont *f, u32 u)
{
	int g;

	if (!u)
		return 0;
	g = vf_code(f, 3, 10, u);
	if (!g)
		g = vf_code(f, 3, 1, u);
	if (!g)
		g = vf_code(f, 0, -1, u);
	return g;
}

int vf_named(struct vfont *f, const char *name, int len)
{
	if (f->kind == VF_CFF)
		return f->cid ? 0 : cff_named(f, name, len);
	if (f->kind == VF_TYPE1)
		return t1_named(f, (const u8 *)name, (u32)len);
	return f->kind == VF_TRUETYPE ? tt_named(f, name, (u32)len) : 0;
}

int vf_builtin(struct vfont *f, int code)
{
	code &= 255;
	if (f->kind == VF_CFF)
		return f->cid ? 0 : cff_builtin(f, code);
	if (f->kind == VF_TYPE1)
		return f->t1encn[code] ? t1_named(f, f->t1enc[code],
						  f->t1encn[code]) : 0;
	return 0;
}

/* The built-in faces are unpacked when something first needs one. */
static struct vfont face[FACES];

void vf_faces_free(void)
{
	int i;

	for (i = 0; i < FACES; i++)
		if (face[i].kind) {
			u8 *d = (u8 *)face[i].d;

			vf_close(&face[i]);
			kfree(d);
		}
}

struct vfont *vf_face(int which)
{
	struct vfont *f;
	u8 *d;
	u32 n;

	if (which < 0 || which >= FACES)
		which = 0;
	f = &face[which];
	if (f->kind)
		return f;
	d = kmalloc(face_n[which]);
	if (!d)
		return NULL;
	if (gunzip(face_gz[which], face_gz_n[which], d, face_n[which], &n) !=
	    1 || !vf_open(f, d, n)) {
		kfree(d);
		return NULL;
	}
	return f;
}
