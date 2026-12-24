/* Orvix OS - fonts in a PDF: from the bytes of a string to the letters
 *
 * A code can lead to a letter by name, by number, by what it means or
 * through a table, depending on the kind of font and on who made the file.
 * When the font is not in the file, one of ours stands in, squeezed to the
 * widths the file does give.
 */
#include "pdfint.h"

/* ------------------------------------------------------------------ *
 * CMaps: codes of one to four bytes to numbers
 * ------------------------------------------------------------------ */
#define HELP 0x8000

struct crange { u32 lo, hi, to; };
struct cmap {
	struct { u32 lo, hi; int n; } space[16];
	int nspace;
	struct crange *r;
	u32 n, cap;
	int wide;			/* two bytes unless told otherwise */
	int vertical;
};

static void cmap_free(struct cmap *m)
{
	if (m)
		kfree(m->r);
	kfree(m);
}

static int cmap_put(struct cmap *m, u32 lo, u32 hi, u32 to)
{
	if (m->n == m->cap) {
		u32 cap = m->cap ? m->cap * 2 : 64;
		struct crange *r = cap <= 1u << 17 ?
				   kmalloc(cap * sizeof(*r)) : NULL;

		if (!r)
			return 0;
		if (m->r)
			memcpy(r, m->r, m->n * sizeof(*r));
		kfree(m->r);
		m->r = r;
		m->cap = cap;
	}
	m->r[m->n].lo = lo;
	m->r[m->n].hi = hi;
	m->r[m->n++].to = to;
	return 1;
}

static u32 str_num(const struct ob *o)
{
	u32 v = 0, i;

	for (i = 0; i < o->n && i < 4; i++)
		v = v << 8 | o->s[i];
	return v;
}

/* What a ToUnicode string means, as far as one letter goes. */
static u32 str_uni(const struct ob *o)
{
	u32 v = o->n >= 2 ? (u32)o->s[0] << 8 | o->s[1] : str_num(o);

	if (o->n >= 4 && v >= 0xd800 && v < 0xdc00)
		v = 0x10000 + ((v & 0x3ff) << 10) +
		    (((u32)o->s[2] << 8 | o->s[3]) & 0x3ff);
	return v;
}

static struct cmap *cmap_read(struct pdf *p, const struct ob *s, int uni)
{
	struct cmap *m;
	struct arena tmp = { NULL, 0, 4u << 20 };
	struct lex l;
	struct blob b;
	struct ob o, was, a, c;
	int mode = 0;			/* 1 spaces, 2 one by one, 3 runs */
	u32 i, gap, k;

	if (!blob_open(p, s, &b, NULL, NULL))
		return NULL;
	m = kcalloc(1, sizeof(*m));
	if (!m) {
		blob_free(&b);
		return NULL;
	}
	m->vertical = ob_int(ob_get(p, s, "WMode"), 0) == 1;
	memset(&l, 0, sizeof(l));
	l.p = p;
	l.mem = &tmp;
	l.at = b.p;
	l.end = b.p + b.n;
	was = ob_nil;
	while (lex_ob(&l, &o)) {
		if (o.type == O_OP) {
			mode = ob_is(&o, "begincodespacerange") ? 1 :
			       ob_is(&o, "begincidchar") ||
			       ob_is(&o, "beginbfchar") ? 2 :
			       ob_is(&o, "begincidrange") ||
			       ob_is(&o, "beginbfrange") ? 3 : 0;
			if (ob_is(&o, "usecmap") &&
			    ob_is(&was, "Identity-V"))
				m->vertical = 1;
			was = o;
			continue;
		}
		was = o;
		if (!mode || o.type != O_STR)
			continue;
		if (!lex_ob(&l, &a))
			break;
		if (mode == 1) {
			if (m->nspace < 16 && o.n >= 1 && o.n <= 4) {
				m->space[m->nspace].lo = str_num(&o);
				m->space[m->nspace].hi = str_num(&a);
				m->space[m->nspace++].n = (int)o.n;
			}
			continue;
		}
		k = str_num(&o);
		if (mode == 2) {
			cmap_put(m, k, k, a.type == O_NUM ? (u32)a.i :
				 uni ? str_uni(&a) : str_num(&a));
			continue;
		}
		if (!lex_ob(&l, &c))
			break;
		if (c.type == O_ARR) {
			for (i = 0; i < c.n && k + i <= str_num(&a); i++)
				cmap_put(m, k + i, k + i, str_uni(&c.a[i]));
		} else {
			cmap_put(m, k, str_num(&a), c.type == O_NUM ?
				 (u32)c.i : uni ? str_uni(&c) : str_num(&c));
		}
	}
	/* In order, so that one can be found by halves. */
	for (gap = m->n / 2; gap; gap /= 2)
		for (i = gap; i < m->n; i++) {
			struct crange t = m->r[i];

			for (k = i; k >= gap && m->r[k - gap].lo > t.lo;
			     k -= gap)
				m->r[k] = m->r[k - gap];
			m->r[k] = t;
		}
	ar_free(&tmp);
	blob_free(&b);
	return m;
}

static int cmap_find(const struct cmap *m, u32 code, u32 *to)
{
	u32 lo = 0, hi = m->n;

	while (lo < hi) {
		u32 mid = (lo + hi) / 2;

		if (m->r[mid].lo <= code)
			lo = mid + 1;
		else
			hi = mid;
	}
	/* Runs may overlap a little; the closest one that has it. */
	for (hi = lo; hi && lo - hi < 8; hi--)
		if (code <= m->r[hi - 1].hi) {
			*to = m->r[hi - 1].to + (code - m->r[hi - 1].lo);
			return 1;
		}
	return 0;
}

static int cmap_code(const struct cmap *m, const u8 *s, u32 n, u32 *code)
{
	int i, len;

	*code = 0;
	for (len = 1; m && len <= 4 && (u32)len <= n; len++) {
		*code = *code << 8 | s[len - 1];
		for (i = 0; i < m->nspace; i++) {
			int k, ok = m->space[i].n == len;

			for (k = 0; ok && k < len; k++) {
				u32 c = *code >> (k * 8) & 255;

				ok = c >= (m->space[i].lo >> (k * 8) & 255) &&
				     c <= (m->space[i].hi >> (k * 8) & 255);
			}
			if (ok)
				return len;
		}
	}
	len = n >= 2 && (!m || !m->nspace || m->space[0].n > 1) ? 2 : 1;
	*code = len == 2 ? (u32)s[0] << 8 | s[1] : s[0];
	return len;
}

/* ------------------------------------------------------------------ *
 * Which of ours to use
 * ------------------------------------------------------------------ */
static int has(const char *name, const char *what)	/* any case */
{
	u32 n = (u32)strlen(what), i;

	for (; *name; name++) {
		for (i = 0; i < n && (name[i] | 32) == (what[i] | 32); i++)
			;
		if (i == n)
			return 1;
	}
	return 0;
}

static int any(const char *name, const char *const *what)
{
	while (*what)
		if (has(name, *what++))
			return 1;
	return 0;
}

static void stand_in(struct pdf *p, struct fnt *f, const char *name,
		     const struct ob *desc)
{
	static const char *const fixed[] = { "courier", "mono", "consol",
		"typewriter", "menlo", "fixed", NULL };
	static const char *const serif[] = { "times", "serif", "roman",
		"georgia", "garamond", "palatino", "cambria", "bookman",
		"schoolbook", "minion", "caslon", "baskerville", "symbol",
		"dingbats", "cmr", "cmmi", "cmsy", "cmti", "cmbx", "song",
		"ming", "nimbusrom", "tiempos", "charter", NULL };
	static const char *const sans[] = { "sans", "arial", "helvetica",
		NULL };
	static const char *const bold[] = { "bold", "black", "heavy",
		"cmbx", "semib", "demi", NULL };
	static const char *const italic[] = { "italic", "oblique", "cmti",
		"cmmi", NULL };
	int flags = ob_int(ob_get(p, desc, "Flags"), 0), which;
	int heavy = any(name, bold) || (flags & 1 << 18) ||
		    ob_int(ob_get(p, desc, "FontWeight"), 400) >= 600;

	if (any(name, fixed) || ((flags & 1) && !any(name, sans)))
		which = FACE_MONO;
	else if (!any(name, sans) && (any(name, serif) || (flags & 2)))
		which = heavy ? FACE_SERIF_BOLD : FACE_SERIF;
	else
		which = heavy ? FACE_SANS_BOLD : FACE_SANS;
	f->ours = which + 1;
	f->use = vf_face(which);
	f->slant = any(name, italic) || (flags & 64) ||
		   ob_fx(ob_get(p, desc, "ItalicAngle"), 0) != 0;
	f->heavy = heavy && which == FACE_MONO;	/* has no bold of its own */
	f->id = (u32)which + (f->heavy ? 8 : 0);
}

/* The few signs that Zapf Dingbats is actually used for. */
static u32 dingbat(int c)
{
	static const u16 t[][2] = {
		{ '3', 0x221a }, { '4', 0x221a }, { '5', 0xd7 }, { '6', 0xd7 },
		{ '7', 0xd7 }, { '8', 0xd7 }, { 'l', 0x25cf },
		{ 'm', 0x25cb }, { 'n', 0x25a0 }, { 'o', 0x25a1 },
		{ 'p', 0x25a1 }, { 'q', 0x25a1 }, { 'r', 0x25a1 },
		{ 's', 0x25b2 }, { 't', 0x25bc }, { 'u', 0x25ca },
		{ 0xa8, 0x2663 }, { 0xa9, 0x2666 }, { 0xaa, 0x2665 },
		{ 0xab, 0x2660 }, { 0xd4, 0x2192 }, { 0xd5, 0x2192 } };
	u32 i;

	for (i = 0; i < sizeof(t) / sizeof(t[0]); i++)
		if (t[i][0] == c)
			return t[i][1];
	return c == ' ' ? ' ' : 0;
}

static u32 other_way(u32 u)		/* one that looks the same */
{
	return u == 0x2010 || u == 0x2011 || u == 0xad ? '-' :
	       u == 0xa0 || (u >= 0x2000 && u <= 0x200a) ? ' ' :
	       u == 0x2212 ? 0x2013 : u == 0x3bc ? 0xb5 :
	       u == 0x2215 ? 0x2044 : u == 0x2219 || u == 0x22c5 ? 0xb7 :
	       u == 0x25cf || u == 0xf0b7 ? 0x2022 :
	       u == 0x2126 ? 0x3a9 : u == 0x394 ? 0x2206 : 0;
}

/* Find `u` in a face of ours. One of them has Greek and the signs, and helps
 * the others out: that is what HELP in a glyph's number means. */
static int our_glyph(struct fnt *f, u32 u)
{
	int g = f->use ? vf_unicode(f->use, u) : 0;

	if (!g && f->use)
		g = vf_unicode(f->use, other_way(u));
	if (!g && vf_face(FACE_SERIF)) {
		g = vf_unicode(vf_face(FACE_SERIF), u);
		if (!g)
			g = vf_unicode(vf_face(FACE_SERIF), other_way(u));
		if (g)
			g |= HELP;
	}
	return g;
}

struct vfont *font_face(const struct fnt *f, int *g)
{
	if (!f->ours || !(*g & HELP))
		return f->use;
	*g &= ~HELP;
	return vf_face(FACE_SERIF);
}

static fx our_width(const struct fnt *f, int g)
{
	struct vfont *v = font_face(f, &g);

	return v ? vf_advance(v, g) : 0;
}

/* ------------------------------------------------------------------ *
 * One byte, one letter
 * ------------------------------------------------------------------ */
struct what { const char *name; int len; u32 uni; int told; };

static const char *uni_name(u32 u)
{
	const char *s = glyph_names;
	int i;

	for (i = 0; i < glyph_name_count; i++, s += strlen(s) + 1)
		if (glyph_name_uni[i] == u)
			return s;
	return NULL;
}

static void by_table(struct what *w, const struct ob *name)
{
	int i, win = ob_is(name, "WinAnsiEncoding");
	int mac = ob_is(name, "MacRomanEncoding");

	for (i = 0; i < 256; i++) {
		u32 u = (u32)i;

		if (!win && !mac) {
			const char *s = std_string(enc_standard[i]);

			if (!enc_standard[i])
				continue;
			w[i].name = s;
			w[i].len = (int)strlen(s);
			w[i].uni = name_unicode(s, w[i].len);
			continue;
		}
		if (i < 32)
			continue;
		if (win)
			u = i == 127 ? 0x2022 : i >= 128 && i < 160 ?
			    enc_win[i - 128] : i == 173 ? '-' : (u32)i;
		else if (i >= 128)
			u = enc_mac[i - 128];
		if (u == 0xa0)
			u = ' ';
		w[i].uni = u;
		w[i].told = 1;
	}
}

static void simple(struct pdf *p, struct fnt *f, const struct ob *d,
		   const struct ob *desc, const char *name)
{
	const struct ob *enc = ob_get(p, d, "Encoding"), *base, *diff, *w;
	struct what *t = kcalloc(256, sizeof(*t));
	int i, first, sym = has(name, "symbol") && !f->vf.kind;
	int zapf = has(name, "dingbats") && !f->vf.kind;
	int flags = ob_int(ob_get(p, desc, "Flags"), 0), named;
	u32 k;

	if (!t)
		return;
	base = enc->type == O_NAME ? enc : ob_get(p, enc, "BaseEncoding");
	named = base->type == O_NAME;
	if (sym || zapf) {
		for (i = 32; i < 256; i++)
			t[i].uni = zapf ? dingbat(i) : i < 255 ?
				   enc_symbol[i - 32] : 0;
		if (!f->use)
			f->use = vf_face(FACE_SERIF);
	} else if (named || !f->vf.kind || (f->vf.kind == VF_TRUETYPE &&
					    !(flags & 4))) {
		by_table(t, base);
	}
	diff = ob_get(p, enc, "Differences");
	for (k = 0, i = 0; diff->type == O_ARR && k < diff->n; k++) {
		const struct ob *o = ob_at(p, diff, k);

		if (o->type == O_NUM) {
			i = o->i;
		} else if (o->type == O_NAME && i >= 0 && i < 256) {
			t[i].name = (const char *)o->s;
			t[i].len = (int)o->n;
			t[i].uni = name_unicode(t[i].name, t[i].len);
			t[i].told = 1;
			i++;
		}
	}
	for (i = 0; i < 256; i++) {
		u32 u = t[i].uni;
		int g = 0;

		if (!f->vf.kind) {
			g = our_glyph(f, u);
			if (!g && u > ' ')
				f->missing = 1;
		} else if (f->vf.kind == VF_TRUETYPE) {
			struct vfont *v = &f->vf;

			if ((!(flags & 4) || t[i].told) && u) {
				int m;

				g = vf_unicode(v, u);
				for (m = 0; !g && m < 128; m++)
					if (enc_mac[m] == u)
						g = vf_code(v, 1, 0,
							    (u32)m + 128);
				if (!g && u < 128)
					g = vf_code(v, 1, 0, u);
			}
			if (!g && t[i].name)
				g = vf_named(v, t[i].name, t[i].len);
			if (!g && t[i].told && t[i].len == 7 &&
			    !memcmp(t[i].name, ".notdef", 7))
				goto put;
			if (!g)
				g = vf_code(v, 3, 0, 0xf000u + (u32)i);
			if (!g)
				g = vf_code(v, 3, 0, (u32)i);
			if (!g)
				g = vf_code(v, 1, 0, (u32)i);
			if (!g && !v->ncmap)
				g = i;
			if (!g && !u)
				g = vf_unicode(v, (u32)i);
		} else {
			if (!t[i].name && u) {
				t[i].name = uni_name(u);
				t[i].len = t[i].name ?
					   (int)strlen(t[i].name) : 0;
			}
			if (t[i].name)
				g = vf_named(&f->vf, t[i].name, t[i].len);
			if (!g && !t[i].told)
				g = vf_builtin(&f->vf, i);
			if (!g && f->vf.cid)
				g = i < f->vf.nglyph ? i : 0;
		}
put:
		f->glyph[i] = (u16)g;
		if (f->ours && f->use)
			f->facewidth[i] = our_width(f, g);
		f->width[i] = -1;
	}
	w = ob_get(p, d, "Widths");
	first = ob_int(ob_get(p, d, "FirstChar"), 0);
	f->dw = ob_fx(ob_get(p, desc, "MissingWidth"), 0) / 1000;
	for (k = 0; w->type == O_ARR && k < w->n && first + (int)k < 256; k++)
		if (first + (int)k >= 0)
			f->width[first + (int)k] =
				ob_fx(ob_at(p, w, k), 0) / 1000;
	for (i = 0; i < 256; i++)
		if (f->width[i] < 0)
			f->width[i] = f->ours && w->type != O_ARR ?
				      f->facewidth[i] : w->type != O_ARR &&
				      f->vf.nhm ? vf_advance(&f->vf,
							     f->glyph[i]) :
				      f->dw;
	kfree(t);
}

/* ------------------------------------------------------------------ *
 * Two bytes or more
 * ------------------------------------------------------------------ */
static void many(struct pdf *p, struct fnt *f, const struct ob *d,
		 const struct ob *kid)
{
	const struct ob *e = ob_get(p, d, "Encoding");
	const struct ob *m = ob_get(p, kid, "CIDToGIDMap");
	struct blob b;

	f->kind = 2;
	if (e->type == O_STREAM) {
		f->cmap = cmap_read(p, e, 0);
		if (f->cmap)
			f->vertical = f->cmap->vertical;
	} else if (e->type == O_NAME && e->n && e->s[e->n - 1] == 'V') {
		f->vertical = 1;
	}
	if (e->type == O_NAME && !ob_is(e, "Identity-H") &&
	    !ob_is(e, "Identity-V"))
		f->missing = 1;		/* tables we do not carry */
	if (m->type == O_STREAM && blob_open(p, m, &b, NULL, NULL)) {
		u32 i;

		f->ncidgid = b.n / 2;
		f->cidgid = kmalloc(b.n + 2);
		if (!f->cidgid)
			f->ncidgid = 0;
		for (i = 0; i < f->ncidgid; i++)
			f->cidgid[i] = (u16)(b.p[i * 2] << 8 | b.p[i * 2 + 1]);
		blob_free(&b);
	}
	f->w = ob_get(p, kid, "W");
	f->dw = ob_fx(ob_get(p, kid, "DW"), FXI(1000)) / 1000;
}

static fx cid_width(struct pdf *p, const struct fnt *f, u32 cid)
{
	const struct ob *w = f->w;
	u32 i = 0;

	while (w->type == O_ARR && i + 1 < w->n) {
		const struct ob *a = ob_at(p, w, i), *b = ob_at(p, w, i + 1);
		u32 from = (u32)a->i;

		if (a->type != O_NUM)
			break;
		if (b->type == O_ARR) {
			if (cid >= from && cid - from < b->n)
				return ob_fx(ob_at(p, b, cid - from), 0) /
				       1000;
			i += 2;
		} else {
			if (cid >= from && cid <= (u32)b->i)
				return ob_fx(ob_at(p, w, i + 2), 0) / 1000;
			i += 3;
		}
	}
	return f->dw;
}

/* ------------------------------------------------------------------ *
 * Any of them
 * ------------------------------------------------------------------ */
static void font_free(struct fnt *f)
{
	vf_close(&f->vf);
	blob_free(&f->file);
	cmap_free(f->cmap);
	cmap_free(f->uni);
	kfree(f->cidgid);
	kfree(f);
}

void fonts_free(struct pdf *p)
{
	int i;

	for (i = 0; i < p->nfonts; i++)
		font_free(p->fonts[i]);
	kfree(p->fonts);
	p->fonts = NULL;
	p->nfonts = 0;
}

#define FONTS_MAX 400

void fonts_tidy(struct pdf *p)
{
	int i, at;

	while (p->nfonts > 32) {
		for (i = 1, at = 0; i < p->nfonts; i++)
			if (p->fonts[i]->clock < p->fonts[at]->clock)
				at = i;
		font_free(p->fonts[at]);
		p->fonts[at] = p->fonts[--p->nfonts];
	}
}

static void drawn(struct pdf *p, struct fnt *f, const struct ob *d)
{
	const struct ob *procs = ob_get(p, d, "CharProcs"), *w;
	const struct ob *diff = ob_get(p, ob_get(p, d, "Encoding"),
				       "Differences");
	fx v[6];
	int i = 0, first = ob_int(ob_get(p, d, "FirstChar"), 0);
	u32 k;

	f->kind = 3;
	f->dict = d;
	f->fm = vm_one;
	f->fm.a = f->fm.d = FX1 / 1000;
	if (ob_nums(p, ob_get(p, d, "FontMatrix"), v, 6) == 6)
		f->fm = (struct vmat){ v[0], v[1], v[2], v[3], v[4], v[5] };
	for (k = 0; diff->type == O_ARR && k < diff->n; k++) {
		const struct ob *o = ob_at(p, diff, k);

		if (o->type == O_NUM)
			i = o->i;
		else if (o->type == O_NAME && i >= 0 && i < 256)
			f->procs[i++] = ob_get(p, procs, (const char *)o->s);
	}
	w = ob_get(p, d, "Widths");
	for (k = 0; w->type == O_ARR && k < w->n && first + (int)k < 256; k++)
		if (first + (int)k >= 0)
			f->width[first + (int)k] = fx_mul(
				ob_fx(ob_at(p, w, k), 0),
				f->fm.a ? f->fm.a : f->fm.b);
}

struct fnt *font_get(struct pdf *p, const struct ob *d)
{
	const struct ob *kid, *desc, *file, *base;
	char name[64];
	struct fnt *f;
	u32 i, k = 0;
	int n;

	for (n = 0; n < p->nfonts; n++)
		if (p->fonts[n]->key == d) {
			p->fonts[n]->clock = ++p->clock;
			return p->fonts[n];
		}
	if (!ob_dict(d) || p->nfonts >= FONTS_MAX)
		return NULL;
	if (!p->fonts)
		p->fonts = kcalloc(FONTS_MAX, sizeof(*p->fonts));
	f = p->fonts ? kcalloc(1, sizeof(*f)) : NULL;
	if (!f)
		return NULL;
	f->key = d;
	f->kind = 1;
	f->clock = ++p->clock;
	f->id = 16 + p->fontids++;
	f->w = &ob_nil;
	for (i = 0; i < 256; i++)
		f->memo[i].code = 0xffffffff;
	p->fonts[p->nfonts++] = f;
	if (ob_is(ob_get(p, d, "Subtype"), "Type3")) {
		drawn(p, f, d);
		return f;
	}
	kid = ob_at(p, ob_get(p, d, "DescendantFonts"), 0);
	if (!ob_dict(kid))
		kid = d;
	desc = ob_get(p, kid, "FontDescriptor");
	base = ob_get(p, kid, "BaseFont");
	if (base->type == O_NAME) {
		i = base->n > 7 && base->s[6] == '+' ? 7 : 0;
		for (; i < base->n && k < sizeof(name) - 1; i++)
			name[k++] = (char)base->s[i];
	}
	name[k] = 0;
	file = ob_get(p, desc, "FontFile2");
	if (file->type != O_STREAM)
		file = ob_get(p, desc, "FontFile3");
	if (file->type != O_STREAM)
		file = ob_get(p, desc, "FontFile");
	if (file->type == O_STREAM && blob_open(p, file, &f->file, NULL, NULL)
	    && !vf_open(&f->vf, f->file.p, f->file.n)) {
		vf_close(&f->vf);
		blob_free(&f->file);
	}
	f->use = &f->vf;
	if (!f->vf.kind)
		stand_in(p, f, name, desc);
	if (kid != d) {
		const struct ob *u = ob_get(p, d, "ToUnicode");

		many(p, f, d, kid);
		if (f->ours && u->type == O_STREAM)
			f->uni = cmap_read(p, u, 1);
	} else {
		simple(p, f, d, desc, name);
	}
	return f;
}

int font_next(struct pdf *p, struct fnt *f, const u8 *s, u32 n,
	      struct letter *l)
{
	u32 code, cid, u;
	int at;

	if (!n)
		return 0;
	l->stretch = FX1;
	if (f->kind != 2) {
		code = s[0];
		l->code = code;
		l->bytes = 1;
		l->glyph = f->kind == 3 ? (int)code : f->glyph[code];
		l->width = f->width[code];
		if (f->ours && f->facewidth[code] > 0 && l->width > 0)
			l->stretch = fx_div(l->width, f->facewidth[code]);
	} else {
		l->bytes = cmap_code(f->cmap, s, n, &code);
		l->code = code;
		at = (int)(code & 255);
		if (f->memo[at].code != code) {
			int g = 0;

			cid = code;
			if (f->cmap && !cmap_find(f->cmap, code, &cid))
				cid = f->cmap->n ? 0 : code;
			if (f->ours) {
				/* With no word on what they mean, the order
				 * that Times New Roman and Arial have. */
				u = 0;
				if (!f->uni || !cmap_find(f->uni, code, &u))
					u = f->uni || cid < 3 ? 0 :
					    cid < 98 ? cid + 29 : cid < 226 ?
					    enc_mac[cid - 98] : 0;
				g = our_glyph(f, u);
				if (!g && u != ' ' && u != 0xa0 && u != 0x3000)
					f->missing = 1;
			} else if (cid < f->ncidgid) {
				g = f->cidgid[cid];
			} else if (f->vf.kind == VF_CFF) {
				g = vf_cid(&f->vf, cid);
			} else {
				g = (int)cid;
			}
			f->memo[at].code = code;
			f->memo[at].glyph = g;
			f->memo[at].width = cid_width(p, f, cid);
		}
		l->glyph = f->memo[at].glyph;
		l->width = f->memo[at].width;
		if (f->ours && l->glyph) {
			fx w = our_width(f, l->glyph);

			if (w > 0 && l->width > 0)
				l->stretch = fx_div(l->width, w);
		}
	}
	if (l->stretch < FX1 / 2)
		l->stretch = FX1 / 2;
	if (l->stretch > FX1 * 3 / 2)
		l->stretch = FX1 * 3 / 2;
	/* A hair is rounding, not a wish. */
	if (l->stretch > FX1 - FX1 / 64 && l->stretch < FX1 + FX1 / 64)
		l->stretch = FX1;
	return 1;
}
