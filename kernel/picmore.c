/* Orvix OS - BMP, icons, TIFF, TGA, QOI and the PNM family
 *
 * All of them are read a row at a time into the same shrinker as the rest.
 * As ever, the file says how big it is and nobody believes it.
 */
#include "picture.h"
#include "unpack.h"

static u32 g16(const u8 *s, u32 n, u32 o, int big)
{
	if (n < 2 || o > n - 2)
		return 0;
	return big ? (u32)s[o] << 8 | s[o + 1] : (u32)s[o + 1] << 8 | s[o];
}

static u32 g32(const u8 *s, u32 n, u32 o, int big)
{
	return big ? g16(s, n, o, 1) << 16 | g16(s, n, o + 2, 1) :
		     g16(s, n, o + 2, 0) << 16 | g16(s, n, o, 0);
}

#define L16(o) g16(s, n, o, 0)
#define L32(o) g32(s, n, o, 0)

/* ------------------------------------------------------------------ *
 * BMP, and the icons that are made of them
 * ------------------------------------------------------------------ */
struct bmp {
	int w, h, flip, bits, icon;
	u32 how, pal, npal, psize, data;
	u32 mask[4];
};

static int bmp_head(const u8 *s, u32 n, u32 o, u32 data, int icon,
		    struct bmp *b)
{
	u32 hs = L32(o);
	s32 h;

	memset(b, 0, sizeof(*b));
	if (hs == 12) {
		b->w = (int)L16(o + 4);
		h = (s32)L16(o + 6);
		b->bits = (int)L16(o + 10);
		b->psize = 3;
	} else if (hs >= 40 && hs < 1024) {
		b->w = (int)L32(o + 4);
		h = (s32)L32(o + 8);
		b->bits = (int)L16(o + 14);
		b->how = L32(o + 16);
		b->npal = L32(o + 32);
		b->psize = 4;
	} else {
		return 0;
	}
	if (h == (s32)0x80000000)
		return 0;
	b->flip = h > 0;
	b->h = h < 0 ? -h : h;
	b->icon = icon;
	if (icon)
		b->h /= 2;		/* its second half is the mask */
	b->pal = o + hs;
	if (b->how == 3 || b->how == 6) {
		b->mask[0] = L32(o + 40);
		b->mask[1] = L32(o + 44);
		b->mask[2] = L32(o + 48);
		if (hs >= 56 || b->how == 6)
			b->mask[3] = L32(o + 52);
		if (hs == 40)
			b->pal += b->how == 6 ? 16 : 12;
		if (b->bits != 16 && b->bits != 32)
			return 0;
	} else if (b->bits == 16) {
		b->mask[0] = 0x7c00;
		b->mask[1] = 0x3e0;
		b->mask[2] = 0x1f;
	} else if (b->bits == 32) {
		b->mask[0] = 0xff0000;
		b->mask[1] = 0xff00;
		b->mask[2] = 0xff;
	}
	if (b->bits <= 8) {
		if (!b->npal || b->npal > 256)
			b->npal = 1u << b->bits;
	} else {
		b->npal = 0;
	}
	b->data = data ? data : b->pal + b->npal * b->psize;
	return (b->bits == 1 || b->bits == 2 || b->bits == 4 ||
		b->bits == 8 || b->bits == 16 || b->bits == 24 ||
		b->bits == 32) && b->how != 4 && b->how != 5 && b->w > 0;
}

static u8 masked(u32 v, u32 mask)
{
	int lo = 0;
	u32 top;

	if (!mask)
		return 0;
	while (!(mask >> lo & 1))
		lo++;
	top = mask >> lo;
	v = (v & mask) >> lo;
	while (top > 0xffff) {
		top >>= 8;
		v >>= 8;
	}
	return (u8)((v * 255 + top / 2) / top);
}

static void bmp_rle(const u8 *s, u32 n, const struct bmp *b, u8 *px)
{
	u32 o = b->data;
	int x = 0, y = 0;

	while (o + 1 < n && y < b->h) {
		int k = s[o++], v = s[o++], i;

		if (k) {
			for (i = 0; i < k; i++, x++)
				if (x < b->w)
					px[(u32)y * (u32)b->w + (u32)x] =
						(u8)(b->how == 1 ? v :
						     i & 1 ? v & 15 : v >> 4);
		} else if (v == 0) {
			x = 0;
			y++;
		} else if (v == 1) {
			break;
		} else if (v == 2) {
			if (o + 1 >= n)
				break;
			x += s[o++];
			y += s[o++];
		} else {
			u32 used = b->how == 1 ? (u32)v : (u32)(v + 1) / 2;

			if (used > n - o)
				break;
			for (i = 0; i < v; i++, x++)
				if (x < b->w)
					px[(u32)y * (u32)b->w + (u32)x] =
						(u8)(b->how == 1 ? s[o + (u32)i]
						     : i & 1 ? s[o + (u32)i / 2]
						     & 15 : s[o + (u32)i / 2]
						     >> 4);
			o += (used + 1) & ~1u;
		}
	}
}

static int bmp_rows(const u8 *s, u32 n, const struct bmp *b,
		    struct pic_out *o)
{
	u32 line = ((u32)b->w * (u32)b->bits + 31) / 32 * 4;
	u32 mline = ((u32)b->w + 31) / 32 * 4;
	u32 area = (u32)b->w * (u32)b->h, i;
	u8 *rgba = kmalloc((u32)b->w * 4), *px = NULL;
	int y, x, solid = 1;

	if (!rgba)
		return 0;
	if (b->how == 1 || b->how == 2) {
		if (b->bits != (b->how == 1 ? 8 : 4) ||
		    !(px = big_alloc(area))) {
			kfree(rgba);
			return 0;
		}
		memset(px, 0, area);
		bmp_rle(s, n, b, px);
	}
	/* Plenty of 32 bit ones have an alpha of nothing but zeros. */
	if (b->bits == 32 && (b->icon || b->mask[3]))
		for (i = b->data; i + 3 < n && i - b->data < area * 4; i += 4)
			if (s[i + 3]) {
				solid = 0;
				break;
			}
	for (y = 0; y < b->h; y++) {
		u32 r = (u32)(b->flip ? b->h - 1 - y : y);
		u32 at = b->data + r * line;
		u8 *d = rgba;

		if (!px && (at >= n || line > n - at)) {
			if (b->flip) {	/* cut short: the top is missing */
				memset(rgba, 0, (u32)b->w * 4);
				pic_row(o, rgba);
				continue;
			}
			break;
		}
		for (x = 0; x < b->w; x++, d += 4) {
			u32 v;

			d[3] = 255;
			if (b->bits <= 8) {
				if (px)
					v = px[r * (u32)b->w + (u32)x];
				else
					v = s[at + (u32)(x * b->bits) / 8] >>
					    (8 - b->bits - x * b->bits % 8) &
					    ((1 << b->bits) - 1);
				v = b->pal + v * b->psize;
				if (v + 2 < n && v + 2 < b->pal + b->npal *
				    b->psize) {
					d[0] = s[v + 2];
					d[1] = s[v + 1];
					d[2] = s[v];
				} else {
					d[0] = d[1] = d[2] = 0;
				}
			} else if (b->bits == 24) {
				const u8 *q = s + at + (u32)x * 3;

				d[0] = q[2];
				d[1] = q[1];
				d[2] = q[0];
			} else {
				v = b->bits == 16 ? L16(at + (u32)x * 2) :
				    L32(at + (u32)x * 4);
				d[0] = masked(v, b->mask[0]);
				d[1] = masked(v, b->mask[1]);
				d[2] = masked(v, b->mask[2]);
				if (!solid)
					d[3] = b->icon ? (u8)(v >> 24) :
					       masked(v, b->mask[3]);
			}
			if (b->icon && solid) {
				u32 m = b->data + (u32)b->h * line +
					r * mline + (u32)x / 8;

				if (m < n && (s[m] >> (7 - x % 8) & 1))
					d[3] = 0;
			}
		}
		pic_row(o, rgba);
	}
	if (px)
		big_free(px, area);
	kfree(rgba);
	return 1;
}

static int bmp_open(const u8 *s, u32 n, struct bmp *b)
{
	return n >= 26 && s[0] == 'B' && s[1] == 'M' &&
	       bmp_head(s, n, 14, L32(10), 0, b);
}

/* The biggest in an icon file, with the most colours. */
static int ico_best(const u8 *s, u32 n, u32 *off, u32 *len)
{
	u32 k, i, best = 0, kind = L16(2);

	if (n < 22 || L16(0) || (kind != 1 && kind != 2))
		return 0;
	k = L16(4);
	if (!k || k > 200)
		return 0;
	for (i = 0; i < k; i++) {
		u32 e = 6 + i * 16, w, v, a, l;

		if (e + 16 > n)
			break;
		w = s[e] ? s[e] : 256;
		v = w * 64 + (kind == 1 ? L16(e + 6) : 0);
		l = L32(e + 8);
		a = L32(e + 12);
		if (a >= n || l > n - a || l < 40)
			continue;
		if (v > best) {
			best = v;
			*off = a;
			*len = l;
		}
	}
	return best > 0;
}

/* ------------------------------------------------------------------ *
 * QOI, and the family of PBM, PGM and PPM
 * ------------------------------------------------------------------ */
static int is_qoi(const u8 *s, u32 n)
{
	return n > 22 && !memcmp(s, "qoif", 4);
}

static int qoi_rows(const u8 *s, u32 n, struct pic_out *o)
{
	u8 seen[64][4], c[4] = { 0, 0, 0, 255 };
	u8 *row = kmalloc((u32)o->sw * 4);
	u32 p = 14;
	int run = 0, x, y;

	if (!row)
		return 0;
	memset(seen, 0, sizeof(seen));
	for (y = 0; y < o->sh; y++) {
		if (p >= n)
			break;
		for (x = 0; x < o->sw; x++) {
			if (run) {
				run--;
			} else if (p < n) {
				u32 b = s[p++], v;

				if (b == 254 && n - p >= 3) {
					memcpy(c, s + p, 3);
					p += 3;
				} else if (b == 255 && n - p >= 4) {
					memcpy(c, s + p, 4);
					p += 4;
				} else if (b >> 6 == 0) {
					memcpy(c, seen[b], 4);
				} else if (b >> 6 == 1) {
					c[0] = (u8)(c[0] + (b >> 4 & 3) - 2);
					c[1] = (u8)(c[1] + (b >> 2 & 3) - 2);
					c[2] = (u8)(c[2] + (b & 3) - 2);
				} else if (b >> 6 == 2) {
					u32 g = (b & 63) - 32;

					v = p < n ? s[p++] : 0;
					c[0] = (u8)(c[0] + g - 8 + (v >> 4));
					c[1] = (u8)(c[1] + g);
					c[2] = (u8)(c[2] + g - 8 + (v & 15));
				} else {
					run = (int)(b & 63);
				}
				memcpy(seen[(c[0] * 3 + c[1] * 5 + c[2] * 7 +
					     c[3] * 11) & 63], c, 4);
			}
			memcpy(row + x * 4, c, 4);
		}
		pic_row(o, row);
	}
	kfree(row);
	return 1;
}

static u32 pnm_num(const u8 *s, u32 n, u32 *o)
{
	u32 v = 0;

	while (*o < n && (s[*o] < '0' || s[*o] > '9')) {
		if (s[*o] == '#')
			while (*o < n && s[*o] != '\n')
				++*o;
		if (*o < n)
			++*o;
	}
	for (; *o < n && s[*o] >= '0' && s[*o] <= '9'; ++*o)
		if (v < 100000)
			v = v * 10 + (s[*o] - '0');
	return v;
}

static int pnm_head(const u8 *s, u32 n, u32 *w, u32 *h, u32 *top, u32 *data)
{
	u32 o = 2;

	if (n < 8 || s[0] != 'P' || s[1] < '1' || s[1] > '6' ||
	    (s[2] != '\n' && s[2] != ' ' && s[2] != '\r' && s[2] != '\t'))
		return 0;
	*w = pnm_num(s, n, &o);
	*h = pnm_num(s, n, &o);
	*top = s[1] == '1' || s[1] == '4' ? 1 : pnm_num(s, n, &o);
	*data = o + 1;
	return *w && *h && *top && *top < 65536 && o < n;
}

static int pnm_rows(const u8 *s, u32 n, struct pic_out *o)
{
	u32 w, h, top, p, i, v, k = 0;
	int kind = s[1] - '0', c, chans = kind == 3 || kind == 6 ? 3 : 1, y;
	u8 *row = kmalloc((u32)o->sw * 4);

	if (!row || !pnm_head(s, n, &w, &h, &top, &p)) {
		kfree(row);
		return 0;
	}
	if (kind < 4)
		p--;
	for (y = 0; y < o->sh && p < n; y++) {
		for (i = 0; i < w; i++) {
			for (c = 0; c < chans; c++) {
				if (kind == 1) {
					while (p < n && s[p] != '0' &&
					       s[p] != '1')
						p++;
					v = p < n && s[p++] == '0';
				} else if (kind < 4) {
					v = pnm_num(s, n, &p);
				} else if (kind == 4) {
					if (!(i & 7))
						k = p < n ? s[p++] : 0;
					v = !(k >> (7 - (i & 7)) & 1);
				} else if (top > 255) {
					v = g16(s, n, p, 1);
					p += 2;
				} else {
					v = p < n ? s[p] : 0;
					p++;
				}
				if (v > top)
					v = top;
				row[i * 4 + (u32)c] = (u8)(v * 255 / top);
			}
			if (chans == 1)
				row[i * 4 + 1] = row[i * 4 + 2] = row[i * 4];
			row[i * 4 + 3] = 255;
		}
		pic_row(o, row);
	}
	kfree(row);
	return 1;
}

/* ------------------------------------------------------------------ *
 * TGA, which has nothing at the front to know it by
 * ------------------------------------------------------------------ */
static int is_tga(const u8 *s, u32 n)
{
	u32 kind, bits;

	if (n < 18 + 4 || s[1] > 1)
		return 0;
	kind = s[2] & ~8u;
	bits = s[16];
	if (s[2] > 11 || kind < 1 || kind > 3 || (s[17] & 0xc0) ||
	    (kind == 1) != (s[1] == 1))
		return 0;
	if (kind == 1 && (bits != 8 || (s[7] != 24 && s[7] != 32 &&
					s[7] != 16 && s[7] != 15)))
		return 0;
	if (kind == 2 && bits != 16 && bits != 24 && bits != 32 && bits != 15)
		return 0;
	if (kind == 3 && bits != 8)
		return 0;
	if (kind != 1 && (s[3] | s[4] | s[5] | s[6] | s[7]))
		return 0;
	/* Without packing the length has to add up as well. */
	if (!(s[2] & 8) && 18 + s[0] + L16(12) * L16(14) * ((bits + 7) / 8) >
	    n)
		return 0;
	return L16(12) && L16(14);
}

static void tga_px(const u8 *q, int bits, u8 *d, int alpha)
{
	d[3] = 255;
	if (bits == 8) {
		d[0] = d[1] = d[2] = q[0];
	} else if (bits <= 16) {
		u32 v = (u32)q[1] << 8 | q[0];

		d[0] = (u8)((v >> 10 & 31) * 255 / 31);
		d[1] = (u8)((v >> 5 & 31) * 255 / 31);
		d[2] = (u8)((v & 31) * 255 / 31);
	} else {
		d[0] = q[2];
		d[1] = q[1];
		d[2] = q[0];
		if (bits == 32 && alpha)
			d[3] = q[3];
	}
}

static int tga_rows(const u8 *s, u32 n, struct pic_out *o)
{
	u32 w = (u32)o->sw, h = (u32)o->sh, area = w * h, size = area * 4;
	u32 bpp = (u32)(s[16] + 7) / 8, pal = 18 + s[0], p, i = 0, y;
	u32 psize = (u32)(s[7] + 7) / 8, npal = s[1] ? L16(5) : 0;
	int pack = s[2] & 8, kind = s[2] & 7, alpha = (s[17] & 15) != 0;
	u8 *px = big_alloc(size), one[4];

	if (!px)
		return 0;
	memset(px, 0, size);
	p = pal + npal * psize;
	while (i < area) {
		u32 k = 1, same = 0;

		if (pack) {
			if (p >= n)
				break;
			k = (s[p] & 127u) + 1;
			same = s[p++] & 128u;
		} else {
			k = area;
		}
		for (; k && i < area; k--, i++) {
			if (p >= n || bpp > n - p)
				goto done;
			if (kind == 1) {
				u32 c = s[p] - L16(3);

				memset(one, 0, 4);
				one[3] = 255;
				if (c < npal && pal + (c + 1) * psize <= n)
					tga_px(s + pal + c * psize, s[7], one,
					       1);
			} else {
				tga_px(s + p, s[16], one, alpha);
			}
			y = i / w;
			if (!(s[17] & 32))
				y = h - 1 - y;
			memcpy(px + (y * w + (s[17] & 16 ? w - 1 - i % w :
					      i % w)) * 4, one, 4);
			if (!same || k == 1)
				p += bpp;
		}
	}
done:
	for (y = 0; y < h; y++)
		pic_row(o, px + y * w * 4);
	big_free(px, size);
	return i > 0;
}

/* ------------------------------------------------------------------ *
 * TIFF
 * ------------------------------------------------------------------ */
struct tiff {
	const u8 *s;
	u32 n;
	int big;
	u32 w, h, comp, photo, bits, spp, rps, planar, pred, tw, th, fill;
	u32 t4, extra, fmt;
	u32 off, noff, offt, cnt, ncnt, cntt, pal, turn;
};

static u32 tag_val(const struct tiff *t, u32 at, u32 kind, u32 i)
{
	return kind == 3 ? g16(t->s, t->n, at + i * 2, t->big) :
	       kind == 1 ? (at + i < t->n ? t->s[at + i] : 0) :
	       g32(t->s, t->n, at + i * 4, t->big);
}

static int tiff_open(const u8 *s, u32 n, struct tiff *t)
{
	u32 dir, k, i;

	memset(t, 0, sizeof(*t));
	if (n < 16 || !((s[0] == 'I' && s[1] == 'I') ||
			(s[0] == 'M' && s[1] == 'M')))
		return 0;
	t->s = s;
	t->n = n;
	t->big = s[0] == 'M';
	if (g16(s, n, 2, t->big) != 42)
		return 0;
	t->comp = t->bits = t->spp = t->planar = t->pred = t->fill = 1;
	t->fmt = t->turn = 1;
	t->rps = 0xffffffff;
	dir = g32(s, n, 4, t->big);
	k = g16(s, n, dir, t->big);
	for (i = 0; i < k && i < 200; i++) {
		u32 e = dir + 2 + i * 12, tag, kind, cnt, at, v;

		if (e < dir || e + 12 > n)
			break;
		tag = g16(s, n, e, t->big);
		kind = g16(s, n, e + 2, t->big);
		cnt = g32(s, n, e + 4, t->big);
		at = e + 8;
		if (cnt > (kind == 3 ? 2u : kind == 1 ? 4u : 1u))
			at = g32(s, n, e + 8, t->big);
		v = tag_val(t, at, kind, 0);
		switch (tag) {
		case 256: t->w = v; break;
		case 257: t->h = v; break;
		case 258: t->bits = v; break;
		case 259: t->comp = v; break;
		case 262: t->photo = v; break;
		case 266: t->fill = v; break;
		case 273: case 324:
			t->off = at; t->noff = cnt; t->offt = kind;
			break;
		case 274: t->turn = v; break;
		case 277: t->spp = v; break;
		case 278: t->rps = v; break;
		case 279: case 325:
			t->cnt = at; t->ncnt = cnt; t->cntt = kind;
			break;
		case 284: t->planar = v; break;
		case 292: t->t4 = v; break;
		case 317: t->pred = v; break;
		case 320: t->pal = at; break;
		case 322: t->tw = v; break;
		case 323: t->th = v; break;
		case 338: t->extra = v; break;
		case 339: t->fmt = v; break;
		}
	}
	return t->w && t->h && t->noff;
}

static void tiff_px(const struct tiff *t, const u8 *r, u32 x, u8 *d)
{
	u32 v[4] = { 0, 0, 0, 0 }, c, top = t->bits >= 16 ? 255 :
		    (1u << t->bits) - 1, a = 255;
	u32 per = t->planar == 1 ? t->spp : 1;

	for (c = 0; c < per && c < 4; c++) {
		u32 i = x * per + c;

		if (t->bits == 8)
			v[c] = r[i];
		else if (t->bits == 16)
			v[c] = r[i * 2 + !t->big];
		else
			v[c] = r[i * t->bits / 8] >>
			       (8 - t->bits - i * t->bits % 8) & top;
	}
	if (t->photo == 3) {
		u32 k = t->pal, all = 1u << t->bits;

		d[0] = (u8)(g16(t->s, t->n, k + v[0] * 2, t->big) >> 8);
		d[1] = (u8)(g16(t->s, t->n, k + (all + v[0]) * 2, t->big) >> 8);
		d[2] = (u8)(g16(t->s, t->n, k + (all * 2 + v[0]) * 2,
				t->big) >> 8);
	} else if (t->photo == 5 && per >= 4) {
		for (c = 0; c < 3; c++)
			d[c] = (u8)((255 - v[c]) * (255 - v[3]) / 255);
	} else if (per >= 3) {
		for (c = 0; c < 3; c++)
			d[c] = (u8)(v[c] * 255 / top);
		if (per >= 4)
			a = v[3] * 255 / top;
	} else {
		v[0] = v[0] * 255 / top;
		if (t->photo == 0)
			v[0] = 255 - v[0];
		d[0] = d[1] = d[2] = (u8)v[0];
		if (per == 2)
			a = v[1] * 255 / top;
	}
	d[3] = (u8)a;
	/* Already multiplied in, which the shrinker does not expect. */
	if (t->extra == 1 && a && a < 255)
		for (c = 0; c < 3; c++) {
			u32 q = d[c] * 255u / a;

			d[c] = (u8)(q > 255 ? 255 : q);
		}
}

static int tiff_rows(const struct tiff *tt, struct pic_out *o)
{
	struct tiff t = *tt;
	u32 bw = t.tw ? t.tw : t.w, bh = t.tw ? t.th : t.rps, across, i, y, x;
	u32 line, per = t.planar == 1 ? t.spp : 1, size, base = 0;
	u8 *band;
	struct grow g;
	int ok = 0;

	if (bh > t.h && !t.tw)
		bh = t.h;
	if (!bw || !bh || bw > 32768 || bh > 32768 || !t.spp || t.spp > 8 ||
	    (t.bits != 1 && t.bits != 2 && t.bits != 4 && t.bits != 8 &&
	     t.bits != 16) || t.fmt > 2 || t.photo > 5 || t.photo == 4)
		return 0;
	across = (t.w + bw - 1) / bw;
	line = (bw * per * t.bits + 7) / 8;
	size = t.w * bh;
	if (size / bh != t.w || size > 1u << 28 || line * bh > 1u << 28)
		return 0;
	size *= 4;
	band = big_alloc(size);
	if (!band)
		return 0;
	for (i = 0; i < t.noff; i++) {
		u32 at = tag_val(&t, t.off, t.offt, i), len, col, rows;
		const u8 *p;

		col = i % across;
		if (!col)
			memset(band, 0, size);
		rows = t.h - base;
		if (rows > bh)
			rows = bh;
		len = i < t.ncnt ? tag_val(&t, t.cnt, t.cntt, i) : t.n;
		gr_init(&g, line * bh + 16);
		if (at < t.n) {
			if (len > t.n - at)
				len = t.n - at;
			p = t.s + at;
			if (t.comp == 1) {
				gr_put(&g, p, len > line * bh ? line * bh :
				       len);
			} else if (t.comp == 5) {
				un_lzw(p, len, &g, 1);
			} else if (t.comp == 8 || t.comp == 32946) {
				un_flate(p, len, &g);
			} else if (t.comp == 32773) {
				un_runs(p, len, &g);
			} else if (t.comp >= 2 && t.comp <= 4 && per == 1 &&
				   t.bits == 1) {
				struct fax f = { t.comp == 4 ? -1 :
						 t.comp == 3 && (t.t4 & 1),
						 (int)bw, (int)rows,
						 t.comp == 2, 1 };
				u8 *turned = NULL;

				if (t.fill == 2 && (turned = kmalloc(len + 1))) {
					for (x = 0; x < len; x++) {
						u32 b = p[x];

						b = (b & 15) << 4 | b >> 4;
						b = (b & 51) << 2 |
						    (b >> 2 & 51);
						b = (b & 85) << 1 |
						    (b >> 1 & 85);
						turned[x] = (u8)b;
					}
					p = turned;
				}
				un_fax(p, len, &g, &f);
				kfree(turned);
			}
		}
		ok |= g.n > 0;
		for (y = 0; y < rows && g.p; y++) {
			u8 *r = g.p + y * line;

			if ((y + 1) * line > g.n)
				break;
			if (t.pred == 2 && t.bits == 8)
				for (x = per; x < line; x++)
					r[x] = (u8)(r[x] + r[x - per]);
			else if (t.pred == 2 && t.bits == 16)
				for (x = per * 2; x + 1 < line; x += 2) {
					u32 v = g16(r, line, x, t.big) +
						g16(r, line, x - per * 2,
						    t.big);

					r[x + t.big] = (u8)v;
					r[x + !t.big] = (u8)(v >> 8);
				}
			for (x = 0; x < bw && col * bw + x < t.w; x++)
				tiff_px(&t, r, x, band + (y * t.w + col * bw +
							  x) * 4);
		}
		gr_free(&g);
		if (col == across - 1) {
			for (y = 0; y < rows; y++)
				pic_row(o, band + y * t.w * 4);
			base += rows;
			if (base >= t.h)
				break;
		}
	}
	big_free(band, size);
	return ok;
}

/* ------------------------------------------------------------------ *
 * Any of these
 * ------------------------------------------------------------------ */
int more_size(const u8 *s, u32 n, u32 *w, u32 *h)
{
	struct bmp b;
	struct tiff t;
	u32 off = 0, len = 0, x, y;

	if (bmp_open(s, n, &b)) {
		*w = (u32)b.w;
		*h = (u32)b.h;
	} else if (is_qoi(s, n)) {
		*w = g32(s, n, 4, 1);
		*h = g32(s, n, 8, 1);
	} else if (tiff_open(s, n, &t)) {
		*w = t.w;
		*h = t.h;
	} else if (pnm_head(s, n, &x, &y, &off, &len)) {
		*w = x;
		*h = y;
	} else if (ico_best(s, n, &off, &len)) {
		if (!memcmp(s + off, "\x89PNG", 4)) {
			*w = g32(s + off, len, 16, 1);
			*h = g32(s + off, len, 20, 1);
		} else if (bmp_head(s + off, len, 0, 0, 1, &b)) {
			*w = (u32)b.w;
			*h = (u32)b.h;
		} else {
			return 0;
		}
	} else if (is_tga(s, n)) {
		*w = L16(12);
		*h = L16(14);
	} else {
		return 0;
	}
	return 1;
}

int more_decode(const u8 *s, u32 n, struct pic_out *o)
{
	struct bmp b;
	struct tiff t;
	u32 off = 0, len = 0, x, y;

	if (bmp_open(s, n, &b))
		return bmp_rows(s, n, &b, o);
	if (is_qoi(s, n))
		return qoi_rows(s, n, o);
	if (tiff_open(s, n, &t))
		return tiff_rows(&t, o);
	if (pnm_head(s, n, &x, &y, &off, &len))
		return pnm_rows(s, n, o);
	if (ico_best(s, n, &off, &len)) {
		if (!memcmp(s + off, "\x89PNG", 4))
			return png_decode(s + off, len, o);
		return bmp_head(s + off, len, 0, 0, 1, &b) &&
		       bmp_rows(s + off, len, &b, o);
	}
	return is_tga(s, n) && tga_rows(s, n, o);
}

const char *more_kind(const u8 *s, u32 n)
{
	struct bmp b;
	struct tiff t;
	u32 o = 0, k = 0, x, y;

	return bmp_open(s, n, &b) ? "BMP" : is_qoi(s, n) ? "QOI" :
	       tiff_open(s, n, &t) ? "TIFF" :
	       pnm_head(s, n, &x, &y, &o, &k) ? "PNM" :
	       ico_best(s, n, &o, &k) ? "icon" : is_tga(s, n) ? "TGA" : "";
}

/* Which way up a TIFF or a photograph says it is: 1 to 8, as in EXIF. */
int tiff_turn(const u8 *s, u32 n)
{
	struct tiff t;

	tiff_open(s, n, &t);
	return t.s && t.turn >= 1 && t.turn <= 8 ? (int)t.turn : 1;
}
