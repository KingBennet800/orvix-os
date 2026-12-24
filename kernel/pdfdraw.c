/* Orvix OS - drawing a page of a PDF
 *
 * A page is a program: numbers are pushed, and words use them up. "72 700 m
 * 200 700 l S" draws a line. Most of what is here is the hundred or so
 * words, and what they share: where on the page they are, in what colour,
 * through what stencil, and in which letters.
 */
#include "pdfint.h"
#include "picture.h"

/* ------------------------------------------------------------------ *
 * What is being kept in mind
 * ------------------------------------------------------------------ */
struct ink {
	struct cspace *cs;
	fx  v[COMPS];
	u32 rgb;
	const struct ob *pat;		/* a pattern, over the colour */
};

struct gs {
	struct gs *up;
	struct vmat m;
	struct vclip *clip, *soft, *both;	/* both: made when needed */
	struct ink fill, line;
	int fa, la, blend;
	struct vstroke st;		/* widths not yet in pixels */
	/* text */
	struct fnt *font;
	fx  size, tc, tw, th, tl, rise;
	int mode;
};

struct spot {				/* a letter, already drawn */
	u32 font, glyph;
	s32 m[4];
	u16 sub, w, h;
	s16 x, y;
	u32 at;
};
#define SPOTS  1024
#define INKPOT (768u << 10)		/* bytes of letters */

struct kept {				/* a picture or a pattern's tile */
	const struct ob *key;
	int w, h;
	u32 rgb, used;
	struct pic pic;
	struct vmat m;
	int tile;
};
#define KEPT 12

struct draw {
	struct pdf *p;
	struct vcanvas cv;
	struct arena mem, op;
	struct gs *g;
	int depth, ngs;
	struct vmat base;		/* the page itself, for patterns */
	struct vpath path, tmp, line;
	int clipping;			/* W said so: 1, or 2 for even-odd */
	struct vmat tm, tlm;
	struct vpath letters;		/* that will become a clip */
	int uncoloured;			/* these words may not choose */
	int marks, hide;		/* depth of marks; hidden from here on */
	int stop, missing;
	u32 ops, tick, clock;
	struct spot *spot;
	u8  *pot;
	u32 inpot;
	struct kept kept[KEPT];
};

static void run(struct draw *d, const u8 *s, u32 n, const struct ob *res);
static void form(struct draw *d, const struct ob *f, const struct ob *res);

static int stopped(struct draw *d)
{
	if (!d->stop && ++d->tick > 24) {
		d->tick = 0;
		if (work_beat())
			d->stop = 1;
	}
	return d->stop;
}

static struct vclip *clip_of(struct draw *d)
{
	struct gs *g = d->g;

	if (!g->soft)
		return g->clip;
	if (!g->both)
		g->both = vc_both(g->clip, g->soft);
	return g->both ? g->both : g->clip;
}

static void unclip(struct gs *g)	/* one of the two has changed */
{
	vc_drop(g->both);
	g->both = NULL;
}

static int gs_push(struct draw *d)
{
	struct gs *n = d->ngs < 400 ? kmalloc(sizeof(*n)) : NULL;

	if (!n)
		return 0;
	*n = *d->g;
	vc_hold(n->clip);
	vc_hold(n->soft);
	vc_hold(n->both);
	n->up = d->g;
	d->g = n;
	d->ngs++;
	return 1;
}

static void gs_pop(struct draw *d)
{
	struct gs *g = d->g;

	if (!g->up)
		return;
	d->g = g->up;
	vc_drop(g->clip);
	vc_drop(g->soft);
	vc_drop(g->both);
	kfree(g);
	d->ngs--;
}

static void colour(struct draw *d, struct ink *k)
{
	k->rgb = k->cs && k->cs->kind != CS_PATTERN ? cs_rgb(k->cs, k->v) : 0;
	(void)d;
}

static void set_space(struct draw *d, struct ink *k, const struct ob *o,
		      const struct ob *res)
{
	k->cs = cs_make(d->p, &d->mem, o, res, 0);
	k->pat = NULL;
	if (k->cs)
		cs_first(k->cs, k->v);
	colour(d, k);
}

static void set_plain(struct draw *d, struct ink *k, const char *name,
		      const struct ob *st, int n, int want)
{
	static struct cspace gray = { .kind = CS_GRAY, .n = 1 };
	static struct cspace rgb = { .kind = CS_RGB, .n = 3 };
	static struct cspace cmyk = { .kind = CS_CMYK, .n = 4 };
	int i;

	if (n < want)
		return;
	k->cs = want == 1 ? &gray : want == 3 ? &rgb : &cmyk;
	k->pat = NULL;
	for (i = 0; i < want; i++)
		k->v[i] = ob_fx(&st[n - want + i], 0);
	colour(d, k);
	(void)name;
}

/* ------------------------------------------------------------------ *
 * Slopes of colour
 * ------------------------------------------------------------------ */
struct shade {
	struct vpaint t;
	u32 lut[256];
	int back;			/* a colour for everywhere else */
	u32 rgb;
	int box;
	fx  bbox[4];
	int mesh;
};

static struct vmat matrix_of(struct pdf *p, const struct ob *o)
{
	fx v[6];

	if (ob_nums(p, o, v, 6) != 6)
		return vm_one;
	return (struct vmat){ v[0], v[1], v[2], v[3], v[4], v[5] };
}

/* A canvas-sized picture of a mesh, for the kinds made of many patches. */
static u32 *mesh_draw(struct draw *d, const struct ob *o, struct cspace *cs,
		      struct func *f, const struct vmat *m, int kind);

static int shade_make(struct draw *d, const struct ob *o, const struct ob *res,
		      const struct vmat *m, struct shade *s, u32 **mesh)
{
	struct pdf *p = d->p;
	int kind = ob_int(ob_get(p, o, "ShadingType"), 0), i, n;
	struct cspace *cs = cs_make(p, &d->mem, ob_get(p, o, "ColorSpace"),
				    res, 0);
	struct func *f = func_make(p, &d->mem, ob_get(p, o, "Function"));
	const struct ob *e = ob_get(p, o, "Extend");
	fx c[6], dom[2] = { 0, FX1 }, v[COMPS], t;
	struct vmat inv;

	memset(s, 0, sizeof(*s));
	*mesh = NULL;
	if (!cs || cs->kind == CS_PATTERN || !vm_inv(m, &inv))
		return 0;
	s->t.alpha = 255;
	s->t.lut = s->lut;
	n = ob_nums(p, ob_get(p, o, "Background"), v, COMPS);
	if (n == cs->n) {
		s->back = 1;
		s->rgb = cs_rgb(cs, v);
	}
	s->box = ob_nums(p, ob_get(p, o, "BBox"), s->bbox, 4) == 4;
	if (kind == 1 || (kind >= 4 && kind <= 7)) {
		s->mesh = 1;
		*mesh = mesh_draw(d, o, cs, f, m, kind);
		return *mesh != NULL;
	}
	if (!f || (kind != 2 && kind != 3))
		return 0;
	n = kind == 2 ? 4 : 6;
	if (ob_nums(p, ob_get(p, o, "Coords"), c, n) != n)
		return 0;
	ob_nums(p, ob_get(p, o, "Domain"), dom, 2);
	for (i = 0; i < 256; i++) {
		t = dom[0] + (dom[1] - dom[0]) * i / 255;
		memset(v, 0, sizeof(v));
		func_run(f, &t, 1, v, COMPS);
		s->lut[i] = 0xff000000 | cs_rgb(cs, v);
	}
	e = e->type == O_ARR ? e : &ob_nil;
	s->t.before = ob_at(p, e, 0)->type == O_BOOL && ob_at(p, e, 0)->i;
	s->t.after = ob_at(p, e, 1)->type == O_BOOL && ob_at(p, e, 1)->i;
	if (kind == 2) {
		fx dx = c[2] - c[0], dy = c[3] - c[1], len;
		struct vmat to;

		/* Turned and scaled so that it goes from 0 to 1 along x. The
		 * length is taken out twice, to stay inside the numbers. */
		len = fx_sqrt(fx_mul(dx, dx) + fx_mul(dy, dy));
		if (len < 16)
			return 0;
		dx = fx_div(dx, len);
		dy = fx_div(dy, len);
		to.a = fx_div(dx, len);
		to.c = fx_div(dy, len);
		to.b = to.d = 0;
		to.e = -fx_div(fx_mul(c[0], dx) + fx_mul(c[1], dy), len);
		to.f = 0;
		s->t.kind = VK_LINEAR;
		s->t.inv = vm_mul(&inv, &to);
	} else {
		fx k = c[2] > c[5] ? c[2] : c[5], far;
		struct vmat to = { 0, 0, 0, 0, 0, 0 };

		far = fx_sqrt(fx_mul(c[3] - c[0], c[3] - c[0]) +
			      fx_mul(c[4] - c[1], c[4] - c[1]));
		k = (k > far ? k : far) / 16;
		if (k < 16)
			return 0;
		/* Made about sixteen across, as it takes fourth powers. */
		to.a = to.d = fx_div(FX1, k);
		to.e = -fx_div(c[0], k);
		to.f = -fx_div(c[1], k);
		s->t.kind = VK_RADIAL;
		s->t.inv = vm_mul(&inv, &to);
		s->t.r0 = fx_div(c[2], k);
		s->t.x1 = fx_div(c[3] - c[0], k);
		s->t.y1 = fx_div(c[4] - c[1], k);
		s->t.r1 = fx_div(c[5], k);
	}
	return 1;
}

static void shade_fill(struct draw *d, struct shade *s, u32 *mesh,
		       struct vpath *path, int eo, int alpha,
		       const struct vmat *m)
{
	struct vclip *c = clip_of(d), *in = c;
	struct vpaint t;

	if (s->back) {
		memset(&t, 0, sizeof(t));
		t.rgb = s->rgb;
		t.alpha = alpha;
		t.blend = d->g->blend;
		vec_fill(&d->cv, c, path, eo, &t);
	}
	if (s->box) {
		struct vpath b;

		vp_init(&b);
		vp_rect(&b, m, s->bbox[0], s->bbox[1], s->bbox[2] - s->bbox[0],
			s->bbox[3] - s->bbox[1]);
		in = vc_and(vc_hold(c), &b, 0);
		vp_free(&b);
	}
	if (s->mesh) {
		struct vclip *k = vc_and(vc_hold(in), path, eo);

		vec_layer(&d->cv, k, mesh, alpha, d->g->blend);
		vc_drop(k);
	} else {
		s->t.alpha = alpha;
		s->t.blend = d->g->blend;
		vec_fill(&d->cv, in, path, eo, &s->t);
	}
	if (in != c)
		vc_drop(in);
}

/* ---- the ones made of triangles ---- */
struct corner { s32 x, y; fx c[4]; };	/* 1/16ths of a pixel */
struct mesh {
	struct draw *d;
	struct cspace *cs;
	struct func *f;
	fx  lo, hi;			/* the function's range of input */
	u32 *px;
	int n;
};

static u32 mesh_rgb(struct mesh *k, const fx *c)
{
	fx v[COMPS];
	u32 rgb = 0;
	int i;

	if (!k->f && k->n > 4) {
		memset(v, 0, sizeof(v));
		return cs_rgb(k->cs, v);
	}
	if (!k->f && k->cs->kind != CS_RGB && k->cs->kind != CS_GRAY) {
		memset(v, 0, sizeof(v));
		memcpy(v, c, sizeof(fx) * 4);
		return cs_rgb(k->cs, v);
	}
	if (k->f) {
		func_run(k->f, c, 1, v, COMPS);
		return cs_rgb(k->cs, v);
	}
	for (i = 0; i < 3; i++) {
		fx a = c[k->n == 1 ? 0 : i];

		rgb = rgb << 8 | (a <= 0 ? 0 : a >= FX1 ? 255 :
				  (u32)(a * 255 >> FX_BITS));
	}
	return rgb;
}

static void triangle(struct mesh *k, const struct corner *a,
		     const struct corner *b, const struct corner *c)
{
	const struct corner *t;
	int w = k->d->cv.w, h = k->d->cv.h, y, x, y0, y1, i;

	if (a->y > b->y) { t = a; a = b; b = t; }
	if (b->y > c->y) { t = b; b = c; c = t; }
	if (a->y > b->y) { t = a; a = b; b = t; }
	y0 = (a->y + 7) >> 4;		/* rows whose middle is inside */
	y1 = (c->y + 7) >> 4;
	if (y0 < 0)
		y0 = 0;
	if (y1 > h)
		y1 = h;
	for (y = y0; y < y1; y++) {
		s32 at = y * 16 + 8, xl, xr;
		fx cl[4], cr[4], s, u;
		const struct corner *p = at < b->y ? a : b;
		const struct corner *q = at < b->y ? b : c;

		if (c->y == a->y)
			break;
		s = FXI(at - a->y) / (c->y - a->y);
		u = q->y == p->y ? 0 : FXI(at - p->y) / (q->y - p->y);
		xl = a->x + (s32)(((c->x - a->x) * s) >> FX_BITS);
		xr = p->x + (s32)(((q->x - p->x) * u) >> FX_BITS);
		for (i = 0; i < 4; i++) {
			cl[i] = a->c[i] + fx_mul(s, c->c[i] - a->c[i]);
			cr[i] = p->c[i] + fx_mul(u, q->c[i] - p->c[i]);
		}
		if (xl > xr) {
			s32 z = xl;

			xl = xr;
			xr = z;
			for (i = 0; i < 4; i++) {
				s = cl[i];
				cl[i] = cr[i];
				cr[i] = s;
			}
		}
		/* A little over, so that neighbours leave no gaps. */
		x = xl < 0 ? 0 : xl >> 4;
		for (; x < w && x * 16 <= xr + 8; x++) {
			fx v[4];
			s32 in = x * 16 + 8 - xl;

			in = in < 0 ? 0 : in > xr - xl ? xr - xl : in;
			for (i = 0; i < 4; i++)
				v[i] = xr == xl ? cl[i] : cl[i] +
				       (cr[i] - cl[i]) / (xr - xl) * in;
			k->px[(u32)y * (u32)w + (u32)x] = 0xff000000 |
							  mesh_rgb(k, v);
		}
	}
}

struct reader { const u8 *p; u32 n, bit; };

static u32 take(struct reader *r, int n)
{
	u32 v = 0;

	while (n--) {
		u32 at = r->bit >> 3;

		v = v << 1 | (at < r->n ? r->p[at] >> (7 - (r->bit & 7)) & 1 :
			      0);
		r->bit++;
	}
	return v;
}

static fx part(struct reader *r, int bits, const fx *dec)
{
	u32 v = take(r, bits), top = bits >= 32 ? 0xffffffff :
				     (1u << bits) - 1;

	return dec[0] + fx_mul((fx)(((u64)v << FX_BITS) / top),
			       dec[1] - dec[0]);
}

static void place(const struct vmat *m, fx x, fx y, struct corner *c)
{
	fx a, b;

	vm_pt(m, x, y, &a, &b);
	a = a > FXI(60000) ? FXI(60000) : a < -FXI(60000) ? -FXI(60000) : a;
	b = b > FXI(60000) ? FXI(60000) : b < -FXI(60000) ? -FXI(60000) : b;
	c->x = (s32)(a >> (FX_BITS - 4));
	c->y = (s32)(b >> (FX_BITS - 4));
}

#define CUTS 9

static fx bez(const fx *w, const fx p[4][4][2], int j, int k)
{
	return fx_mul(w[0], p[0][j][k]) + fx_mul(w[1], p[1][j][k]) +
	       fx_mul(w[2], p[2][j][k]) + fx_mul(w[3], p[3][j][k]);
}

static void patch(struct mesh *k, const struct vmat *m, const fx p[4][4][2],
		  const fx c[4][4])
{
	struct corner *g = kmalloc(sizeof(*g) * (CUTS + 1) * (CUTS + 1));
	fx w[CUTS + 1][4];
	int i, j, q;

	if (!g)
		return;
	for (i = 0; i <= CUTS; i++) {
		fx t = FXI(i) / CUTS, u = FX1 - t;

		w[i][0] = fx_mul(fx_mul(u, u), u);
		w[i][1] = 3 * fx_mul(fx_mul(u, u), t);
		w[i][2] = 3 * fx_mul(fx_mul(u, t), t);
		w[i][3] = fx_mul(fx_mul(t, t), t);
	}
	for (i = 0; i <= CUTS; i++)
		for (j = 0; j <= CUTS; j++) {
			struct corner *o = &g[i * (CUTS + 1) + j];
			fx x = 0, y = 0, s = FXI(i) / CUTS, t = FXI(j) / CUTS;

			for (q = 0; q < 4; q++) {
				x += fx_mul(w[j][q], bez(w[i], p, q, 0));
				y += fx_mul(w[j][q], bez(w[i], p, q, 1));
			}
			place(m, x, y, o);
			for (q = 0; q < 4; q++)
				o->c[q] = fx_mul(FX1 - s,
						 fx_mul(FX1 - t, c[0][q]) +
						 fx_mul(t, c[1][q])) +
					  fx_mul(s, fx_mul(t, c[2][q]) +
						 fx_mul(FX1 - t, c[3][q]));
		}
	for (i = 0; i < CUTS; i++)
		for (j = 0; j < CUTS; j++) {
			struct corner *o = &g[i * (CUTS + 1) + j];

			triangle(k, o, o + 1, o + CUTS + 1);
			triangle(k, o + 1, o + CUTS + 1, o + CUTS + 2);
		}
	kfree(g);
}

static void patches(struct mesh *k, struct reader *r, const struct vmat *m,
		    int bc, int bp, int bf, const fx *dec, int nc, int tensor)
{
	/* Round the edge, and then the four in the middle. */
	static const u8 at[16][2] = { { 0, 0 }, { 0, 1 }, { 0, 2 }, { 0, 3 },
		{ 1, 3 }, { 2, 3 }, { 3, 3 }, { 3, 2 }, { 3, 1 }, { 3, 0 },
		{ 2, 0 }, { 1, 0 }, { 1, 1 }, { 1, 2 }, { 2, 2 }, { 2, 1 } };
	fx p[4][4][2], c[4][4];
	int i, j, count = 0;

	memset(p, 0, sizeof(p));
	memset(c, 0, sizeof(c));
	while (r->bit / 8 + 4 < r->n && count++ < 20000 && !stopped(k->d)) {
		u32 f = take(r, bf) & 3;
		int from = 0;

		if (f && count > 1) {
			fx q[4][2], a[4], b[4];

			for (i = 0; i < 4; i++) {
				const u8 *w = at[(f * 3 + (u32)i) % 12];

				memcpy(q[i], p[w[0]][w[1]], sizeof(q[i]));
			}
			memcpy(a, c[f], sizeof(a));
			memcpy(b, c[(f + 1) & 3], sizeof(b));
			for (i = 0; i < 4; i++)
				memcpy(p[0][i], q[i], sizeof(q[i]));
			memcpy(c[0], a, sizeof(a));
			memcpy(c[1], b, sizeof(b));
			from = 4;
		}
		for (i = from; i < (tensor ? 16 : 12); i++) {
			p[at[i][0]][at[i][1]][0] = part(r, bc, dec);
			p[at[i][0]][at[i][1]][1] = part(r, bc, dec + 2);
		}
		for (i = from ? 2 : 0; i < 4; i++)
			for (j = 0; j < nc; j++) {
				fx v = part(r, bp, dec + 4 + j * 2);

				if (j < 4)
					c[i][j] = v;
			}
		r->bit = (r->bit + 7) & ~7u;
		for (j = 0; !tensor && j < 2; j++) {
#define P(a, b) p[a][b][j]
			P(1, 1) = (-4 * P(0, 0) + 6 * (P(0, 1) + P(1, 0)) -
				   2 * (P(0, 3) + P(3, 0)) +
				   3 * (P(3, 1) + P(1, 3)) - P(3, 3)) / 9;
			P(1, 2) = (-4 * P(0, 3) + 6 * (P(0, 2) + P(1, 3)) -
				   2 * (P(0, 0) + P(3, 3)) +
				   3 * (P(3, 2) + P(1, 0)) - P(3, 0)) / 9;
			P(2, 1) = (-4 * P(3, 0) + 6 * (P(3, 1) + P(2, 0)) -
				   2 * (P(3, 3) + P(0, 0)) +
				   3 * (P(0, 1) + P(2, 3)) - P(0, 3)) / 9;
			P(2, 2) = (-4 * P(3, 3) + 6 * (P(3, 2) + P(2, 3)) -
				   2 * (P(3, 0) + P(0, 3)) +
				   3 * (P(0, 2) + P(2, 0)) - P(0, 0)) / 9;
#undef P
		}
		patch(k, m, (const fx (*)[4][2])p, (const fx (*)[4])c);
	}
}

static u32 *mesh_draw(struct draw *d, const struct ob *o, struct cspace *cs,
		      struct func *f, const struct vmat *m, int kind)
{
	struct pdf *p = d->p;
	u32 size = (u32)d->cv.w * (u32)d->cv.h * 4;
	struct mesh k = { d, cs, f, 0, FX1, NULL, cs->n };
	int bc = ob_int(ob_get(p, o, "BitsPerCoordinate"), 8), i, j;
	int bp = ob_int(ob_get(p, o, "BitsPerComponent"), 8);
	int bf = ob_int(ob_get(p, o, "BitsPerFlag"), 8), nc;
	fx dec[4 + COMPS * 2], dom[4] = { 0, FX1, 0, FX1 };
	struct corner v[3], *row;
	struct reader r;
	struct blob b;

	k.px = big_alloc(size);
	if (!k.px)
		return NULL;
	memset(k.px, 0, size);
	if (kind == 1) {		/* any colour anywhere */
		struct vmat own = matrix_of(p, ob_get(p, o, "Matrix")), inv;
		int x, y;

		own = vm_mul(&own, m);
		ob_nums(p, ob_get(p, o, "Domain"), dom, 4);
		if (!f || !vm_inv(&own, &inv))
			return k.px;
		for (y = 0; y < d->cv.h && !stopped(d); y++)
			for (x = 0; x < d->cv.w; x++) {
				fx in[2], c[COMPS];

				vm_pt(&inv, FXI(x) + FX1 / 2, FXI(y) + FX1 / 2,
				      &in[0], &in[1]);
				if (in[0] < dom[0] || in[0] > dom[1] ||
				    in[1] < dom[2] || in[1] > dom[3])
					continue;
				func_run(f, in, 2, c, COMPS);
				k.px[y * d->cv.w + x] = 0xff000000 |
							cs_rgb(cs, c);
			}
		return k.px;
	}
	nc = f ? 1 : cs->n;
	memset(dec, 0, sizeof(dec));
	ob_nums(p, ob_get(p, o, "Decode"), dec, 4 + COMPS * 2);
	if (bc < 1 || bc > 32 || bp < 1 || bp > 16 || bf < 1 || bf > 8 ||
	    !blob_open(p, o, &b, NULL, NULL))
		return k.px;
	r.p = b.p;
	r.n = b.n;
	r.bit = 0;
	memset(v, 0, sizeof(v));
	if (kind == 4) {
		for (i = 0; r.bit / 8 < r.n && !stopped(d); i++) {
			u32 fl = take(&r, bf) & 3;
			struct corner c;
			fx x = part(&r, bc, dec), y = part(&r, bc, dec + 2);

			memset(&c, 0, sizeof(c));
			for (j = 0; j < nc; j++) {
				fx q = part(&r, bp, dec + 4 + j * 2);

				if (j < 4)
					c.c[j] = q;
			}
			r.bit = (r.bit + 7) & ~7u;
			place(m, x, y, &c);
			if (!fl && i >= 3)
				i = 0;
			if (i < 3) {
				v[i] = c;
				if (i < 2)
					continue;
			} else {
				if (fl == 1)
					v[0] = v[1];
				v[1] = v[2];
				v[2] = c;
			}
			triangle(&k, &v[0], &v[1], &v[2]);
		}
	} else if (kind == 5) {
		int per = ob_int(ob_get(p, o, "VerticesPerRow"), 0);

		row = per > 1 && per < 5000 ?
		      kcalloc((u32)per * 2, sizeof(*row)) : NULL;
		for (i = 0; row && r.bit / 8 < r.n && !stopped(d); i++) {
			struct corner *was = row, *now = row + per;

			memcpy(was, now, (u32)per * sizeof(*row));
			for (j = 0; j < per; j++) {
				fx x = part(&r, bc, dec);
				fx y = part(&r, bc, dec + 2);
				int q;

				place(m, x, y, &now[j]);
				for (q = 0; q < nc; q++) {
					x = part(&r, bp, dec + 4 + q * 2);
					if (q < 4)
						now[j].c[q] = x;
				}
			}
			for (j = 0; i && j + 1 < per; j++) {
				triangle(&k, &was[j], &was[j + 1], &now[j]);
				triangle(&k, &was[j + 1], &now[j],
					 &now[j + 1]);
			}
		}
		kfree(row);
	} else {
		patches(&k, &r, m, bc, bp, bf, dec, nc, kind == 7);
	}
	blob_free(&b);
	return k.px;
}

/* ------------------------------------------------------------------ *
 * Filling, plain and otherwise
 * ------------------------------------------------------------------ */
static struct kept *keep_find(struct draw *d, const struct ob *key, int w,
			      int h, u32 rgb, int tile)
{
	int i;

	for (i = 0; i < KEPT; i++) {
		struct kept *k = &d->kept[i];

		if (k->pic.px && k->key == key && k->w == w && k->h == h &&
		    k->rgb == rgb && k->tile == tile) {
			k->used = ++d->clock;
			return k;
		}
	}
	return NULL;
}

static struct kept *keep_new(struct draw *d)
{
	int i, at = 0;

	for (i = 1; i < KEPT; i++)
		if (d->kept[i].used < d->kept[at].used)
			at = i;
	pic_drop(&d->kept[at].pic);
	memset(&d->kept[at], 0, sizeof(d->kept[at]));
	d->kept[at].used = ++d->clock;
	return &d->kept[at];
}

/* One copy of a pattern, with `m` as where its corner is. */
static void tile_draw(struct draw *d, const struct blob *code,
		      const struct vmat *m, const fx *b, int kind, u32 rgb,
		      const struct ob *res)
{
	struct ob z = { .type = O_NUM };
	struct vpath box;
	struct gs *g;

	if (!gs_push(d))
		return;
	g = d->g;
	g->m = d->base = *m;
	vp_init(&box);
	vp_rect(&box, m, b[0], b[1], b[2] - b[0], b[3] - b[1]);
	unclip(g);
	g->clip = vc_and(g->clip, &box, 0);
	vp_free(&box);
	g->fill.pat = g->line.pat = NULL;
	d->uncoloured = 0;
	if (kind == 2) {
		g->fill.rgb = g->line.rgb = rgb;
		d->uncoloured = 1;
	} else {
		set_plain(d, &g->fill, "g", &z, 1, 1);
		set_plain(d, &g->line, "G", &z, 1, 1);
	}
	run(d, code->p, code->n, res);
	gs_pop(d);
}

/* What a pattern draws with may be in use by whoever wants it filled. */
struct busy { struct vpath path, tmp, line; struct vmat base, tm, tlm; int un; };

static void put_by(struct draw *d, struct busy *b)
{
	*b = (struct busy){ d->path, d->tmp, d->line, d->base, d->tm, d->tlm,
			    d->uncoloured };
	vp_init(&d->path);
	vp_init(&d->tmp);
	vp_init(&d->line);
	d->depth++;
}

static void take_up(struct draw *d, struct busy *b)
{
	vp_free(&d->path);
	vp_free(&d->tmp);
	vp_free(&d->line);
	d->path = b->path;
	d->tmp = b->tmp;
	d->line = b->line;
	d->base = b->base;
	d->tm = b->tm;
	d->tlm = b->tlm;
	d->uncoloured = b->un;
	d->depth--;
}

/* A pattern that repeats: one of it is drawn on a canvas of its own. When
 * that would be larger than the page, straight onto the page instead,
 * through `path`, and nothing comes back. */
static struct kept *tile_make(struct draw *d, const struct ob *o,
			      const struct vmat *m, u32 rgb,
			      struct vpath *path, int eo, int alpha)
{
	struct pdf *p = d->p;
	fx b[4], xs = ob_fx(ob_get(p, o, "XStep"), 0);
	fx ys = ob_fx(ob_get(p, o, "YStep"), 0), sx, sy;
	int w, h, kind = ob_int(ob_get(p, o, "PaintType"), 1);
	const struct ob *res = ob_get(p, o, "Resources");
	struct vcanvas cv = d->cv;
	struct vmat at, inv;
	struct blob code;
	struct busy busy;
	struct kept *k;
	struct pic pic;
	struct gs *g;
	int ix, iy, n = 0;
	s32 box[4];

	xs = xs < 0 ? -xs : xs;
	ys = ys < 0 ? -ys : ys;
	if (ob_nums(p, ob_get(p, o, "BBox"), b, 4) != 4 || d->depth > 8)
		return NULL;
	if (!xs)
		xs = b[2] - b[0];
	if (!ys)
		ys = b[3] - b[1];
	if (xs <= 0 || ys <= 0 || b[2] <= b[0] || b[3] <= b[1])
		return NULL;
	sx = fx_mul(xs, fx_sqrt(fx_mul(m->a, m->a) + fx_mul(m->b, m->b)));
	sy = fx_mul(ys, fx_sqrt(fx_mul(m->c, m->c) + fx_mul(m->d, m->d)));
	w = (int)((sx + FX1 / 2) >> FX_BITS);
	h = (int)((sy + FX1 / 2) >> FX_BITS);
	w = w < 1 ? 1 : w;
	h = h < 1 ? 1 : h;
	if (kind != 2)
		rgb = 0;
	if (w > d->cv.w / 2 || h > d->cv.h / 2) {
		fx x, y, lo[2] = { 0, 0 }, hi[2] = { 0, 0 };

		if (!vm_inv(m, &inv) || !vp_box(path, box) ||
		    !blob_open(p, o, &code, NULL, NULL))
			return NULL;
		for (ix = 0; ix < 4; ix++) {
			vm_pt(&inv, (fx)box[ix & 1 ? 2 : 0] * (FX1 / 256),
			      (fx)box[ix & 2 ? 3 : 1] * (FX1 / 256), &x,
			      &y);
			lo[0] = !ix || x < lo[0] ? x : lo[0];
			hi[0] = !ix || x > hi[0] ? x : hi[0];
			lo[1] = !ix || y < lo[1] ? y : lo[1];
			hi[1] = !ix || y > hi[1] ? y : hi[1];
		}
		if (gs_push(d)) {
			g = d->g;
			unclip(g);
			g->clip = vc_and(g->clip, path, eo);
			g->fa = g->la = alpha;
			put_by(d, &busy);
			for (y = (fx_div(lo[1] - b[3], ys) >> FX_BITS) * ys;
			     y + b[1] < hi[1] && !d->stop; y += ys)
				for (x = (fx_div(lo[0] - b[2], xs) >> FX_BITS) *
					 xs; x + b[0] < hi[0] && n < 200 &&
				     !d->stop; x += xs) {
					if (x + b[2] <= lo[0] ||
					    y + b[3] <= lo[1])
						continue;
					at = *m;
					vm_pt(m, x, y, &at.e, &at.f);
					tile_draw(d, &code, &at, b, kind, rgb,
						  res);
					n++;
				}
			take_up(d, &busy);
			gs_pop(d);
		}
		blob_free(&code);
		return NULL;
	}
	k = keep_find(d, o, w, h, rgb, 1);
	if (k)
		return k;
	if (!blob_open(p, o, &code, NULL, NULL))
		return NULL;
	pic.w = w;
	pic.h = h;
	pic.px = big_alloc((u32)w * (u32)h * 4);
	if (!pic.px || !gs_push(d)) {
		if (pic.px)
			big_free(pic.px, (u32)w * (u32)h * 4);
		blob_free(&code);
		return NULL;
	}
	memset(pic.px, 0, (u32)w * (u32)h * 4);
	inv = (struct vmat){ fx_div(FXI(w), xs), 0, 0, fx_div(FXI(h), ys), 0,
			     0 };
	put_by(d, &busy);
	d->cv.px = pic.px;
	d->cv.w = w;
	d->cv.h = h;
	g = d->g;
	unclip(g);
	vc_drop(g->clip);
	vc_drop(g->soft);
	g->soft = NULL;
	g->clip = vc_new(w, h);
	g->fa = g->la = 255;
	g->blend = VB_NORMAL;
	/* What sticks out on one side comes in again on the other. */
	for (iy = -2; iy <= 2; iy++)
		for (ix = -2; ix <= 2 && !d->stop; ix++) {
			fx ex = b[0] + ix * xs, ey = b[1] + iy * ys;

			/* Does this copy reach into the cell at all? */
			if (ex >= xs || ey >= ys || ex + (b[2] - b[0]) <= 0 ||
			    ey + (b[3] - b[1]) <= 0)
				continue;
			at = inv;
			at.e = fx_mul(ix * xs, at.a);
			at.f = fx_mul(iy * ys, at.d);
			tile_draw(d, &code, &at, b, kind, rgb, res);
		}
	gs_pop(d);
	d->cv = cv;
	take_up(d, &busy);
	blob_free(&code);
	k = keep_new(d);
	k->key = o;
	k->w = w;
	k->h = h;
	k->rgb = rgb;
	k->tile = 1;
	k->pic = pic;
	k->m = inv;
	return k;
}

static void fill_with(struct draw *d, struct vpath *path, int eo,
		      const struct ink *k, int alpha, const struct ob *res)
{
	struct pdf *p = d->p;
	struct vpaint t;
	struct vmat m;

	if (d->hide || !alpha || (k->cs && k->cs->none))
		return;
	memset(&t, 0, sizeof(t));
	t.alpha = alpha;
	t.blend = d->g->blend;
	t.rgb = k->rgb;
	if (!k->pat) {
		vec_fill(&d->cv, clip_of(d), path, eo, &t);
		return;
	}
	m = matrix_of(p, ob_get(p, k->pat, "Matrix"));
	m = vm_mul(&m, &d->base);
	if (ob_int(ob_get(p, k->pat, "PatternType"), 1) == 2) {
		struct shade *s = kmalloc(sizeof(*s));
		u32 *mesh = NULL;

		if (s && shade_make(d, ob_get(p, k->pat, "Shading"), res, &m,
				    s, &mesh))
			shade_fill(d, s, mesh, path, eo, alpha, &m);
		if (mesh)
			big_free(mesh, (u32)d->cv.w * (u32)d->cv.h * 4);
		kfree(s);
	} else {
		struct kept *q = tile_make(d, k->pat, &m, k->cs &&
					   k->cs->base ? cs_rgb(k->cs->base,
								k->v) : 0,
					   path, eo, alpha);
		struct vmat inv;

		if (!q || !vm_inv(&m, &inv))
			return;
		t.kind = VK_IMAGE;
		t.tile = 1;
		t.px = q->pic.px;
		t.pw = q->pic.w;
		t.ph = q->pic.h;
		t.inv = vm_mul(&inv, &q->m);
		vec_fill(&d->cv, clip_of(d), path, eo, &t);
	}
}

static void stroke(struct draw *d, struct vpath *path, fx least,
		   const struct ob *res)
{
	struct vstroke s = d->g->st;
	fx k = vm_scale(&d->g->m);
	int i;

	if (d->hide)
		return;
	s.width = fx_mul(s.width, k);
	if (s.width < least)		/* thinner would only be fainter */
		s.width = least;
	for (i = 0; i < s.ndash; i++)
		s.dash[i] = fx_mul(s.dash[i], k);
	s.phase = fx_mul(s.phase, k);
	vp_clear(&d->line);
	vp_stroke(path, &s, &d->line);
	fill_with(d, &d->line, 0, &d->g->line, d->g->la, res);
}

/* The end of a path: paint it, and then maybe let it narrow things. */
static void paint(struct draw *d, int fill, int line, const struct ob *res)
{
	if (fill)
		fill_with(d, &d->path, fill == 2, &d->g->fill, d->g->fa, res);
	if (line)
		stroke(d, &d->path, FX1, res);
	if (d->clipping) {
		unclip(d->g);
		d->g->clip = vc_and(d->g->clip, &d->path, d->clipping == 2);
		d->clipping = 0;
	}
	vp_clear(&d->path);
}

/* ------------------------------------------------------------------ *
 * Letters
 * ------------------------------------------------------------------ */
static const struct spot *spot_get(struct draw *d, struct vfont *f, u32 font,
				   int glyph, const struct vmat *m, int sub,
				   int heavy)
{
	struct vmat at = *m;
	struct spot want, *s;
	s32 box[4];
	u32 h, size, i;

	memset(&want, 0, sizeof(want));
	want.font = font + 1;
	want.glyph = (u32)glyph;
	want.m[0] = (s32)m->a;
	want.m[1] = (s32)m->b;
	want.m[2] = (s32)m->c;
	want.m[3] = (s32)m->d;
	want.sub = (u16)sub;
	h = want.font * 31 + want.glyph * 2654435761u + (u32)want.m[0] * 7 +
	    (u32)want.m[3] * 13 + (u32)want.m[1] * 3 + (u32)sub * 97;
	h ^= h >> 15;
	for (i = 0; i < 4; i++) {
		s = &d->spot[(h + i) % SPOTS];
		if (!s->font)
			break;
		if (s->font == want.font && s->glyph == want.glyph &&
		    !memcmp(s->m, want.m, sizeof(want.m)) &&
		    s->sub == want.sub)
			return s;
	}
	if (i == 4)
		s = &d->spot[h % SPOTS];
	at.e = FX1 / 4 * (sub & 3);
	at.f = FX1 / 4 * (sub >> 2);
	vp_clear(&d->tmp);
	vf_glyph(f, glyph, &d->tmp, &at);
	if (heavy) {			/* twice, a little apart */
		at.e += m->a / 24;
		at.f += m->b / 24;
		vf_glyph(f, glyph, &d->tmp, &at);
	}
	if (vp_box(&d->tmp, box) && !d->tmp.bad) {
		want.x = (s16)(box[0] >> 8);
		want.y = (s16)(box[1] >> 8);
		want.w = (u16)((box[2] >> 8) - (box[0] >> 8) + 1);
		want.h = (u16)((box[3] >> 8) - (box[1] >> 8) + 1);
		if (box[2] - box[0] > 300 * 256 || box[3] - box[1] > 300 * 256)
			return NULL;
	}
	size = (u32)want.w * want.h;
	if (size > INKPOT - d->inpot) {		/* start over */
		memset(d->spot, 0, SPOTS * sizeof(*s));
		d->inpot = 0;
	}
	want.at = d->inpot;
	if (size)
		vec_cover(&d->tmp, d->pot + want.at, want.x, want.y, want.w,
			  want.h);
	d->inpot += size;
	*s = want;
	return s;
}

static fx larger(fx a, fx b)
{
	a = a < 0 ? -a : a;
	b = b < 0 ? -b : b;
	return a > b ? a : b;
}

static void letter(struct draw *d, struct fnt *f, const struct letter *l,
		   const struct ob *res)
{
	struct gs *g = d->g;
	struct vmat m = { fx_mul(g->size, g->th), 0, 0, g->size, 0, g->rise };
	struct vfont *v;
	int mode = g->mode & 3, glyph = l->glyph;
	fx big;

	m = vm_mul(&m, &d->tm);
	m = vm_mul(&m, &g->m);
	if (f->kind == 3) {
		struct blob b;
		struct vmat tm = d->tm, tlm = d->tlm;
		const struct ob *o = l->code < 256 ? f->procs[l->code] : NULL;
		const struct ob *r = ob_get(d->p, f->dict, "Resources");
		int un = d->uncoloured;

		if (mode == 3 || !o || d->depth > 8 || !gs_push(d))
			return;
		if (blob_open(d->p, o, &b, NULL, NULL)) {
			d->g->m = vm_mul(&f->fm, &m);
			d->g->line = d->g->fill;
			d->g->mode = 0;
			d->depth++;
			run(d, b.p, b.n, ob_dict(r) ? r : res);
			d->depth--;
			blob_free(&b);
		}
		d->uncoloured = un;
		gs_pop(d);
		d->tm = tm;
		d->tlm = tlm;
		return;
	}
	v = font_face(f, &glyph);
	if (!v || !v->kind || (!glyph && f->ours))
		return;
	if (f->ours) {
		m.a = fx_mul(m.a, l->stretch);
		m.b = fx_mul(m.b, l->stretch);
	}
	if (f->slant && f->ours) {
		m.c += m.a / 5;
		m.d += m.b / 5;
	}
	if (f->vertical) {
		m.e -= fx_mul(m.a, l->width / 2) + fx_mul(m.c, FX1 * 22 / 25);
		m.f -= fx_mul(m.b, l->width / 2) + fx_mul(m.d, FX1 * 22 / 25);
	}
	big = larger(m.a, m.b);
	if (larger(m.c, m.d) > big)
		big = larger(m.c, m.d);
	if (!g->mode && !g->fill.pat && d->spot && big < FXI(80)) {
		const struct spot *s;
		int x, y;

		if (d->hide || (g->fill.cs && g->fill.cs->none))
			return;
		x = (int)((m.e + FX1 / 8) >> (FX_BITS - 2));
		y = (int)((m.f + FX1 / 8) >> (FX_BITS - 2));
		if (x < -4000 || y < -4000 || x > d->cv.w * 4 + 4000 ||
		    y > d->cv.h * 4 + 4000)
			return;
		s = spot_get(d, v, f->ours && !(l->glyph & 0x8000) ?
			     f->id : f->ours ? FACE_SERIF : f->id, glyph, &m,
			     (x & 3) | (y & 3) << 2, f->heavy);
		if (s) {
			if (s->w)
				vec_mask(&d->cv, clip_of(d), d->pot + s->at,
					 (x >> 2) + s->x, (y >> 2) + s->y,
					 s->w, s->h, g->fill.rgb, g->fa,
					 g->blend);
			return;
		}
	}
	vp_clear(&d->tmp);
	vf_glyph(v, glyph, &d->tmp, &m);
	if (mode == 0 || mode == 2)
		fill_with(d, &d->tmp, 0, &g->fill, g->fa, res);
	if (mode == 1 || mode == 2)
		stroke(d, &d->tmp, FX1 / 3, res);
	if (g->mode >= 4)
		vf_glyph(v, glyph, &d->letters, &m);
}

static void move_text(struct draw *d, fx x, fx y)
{
	struct vmat t = { FX1, 0, 0, FX1, x, y };

	d->tm = vm_mul(&t, &d->tm);
}

static void show(struct draw *d, const struct ob *s, const struct ob *res)
{
	struct gs *g = d->g;
	struct fnt *f = g->font;
	struct letter l;
	const u8 *p = s->s;
	u32 n = s->n;
	fx w;

	if (s->type != O_STR || !f)
		return;
	while (n && !stopped(d) && font_next(d->p, f, p, n, &l)) {
		letter(d, f, &l, res);
		g = d->g;
		w = g->tc + (l.bytes == 1 && l.code == ' ' ? g->tw : 0);
		if (f->vertical)
			move_text(d, 0, -g->size + w);
		else
			move_text(d, fx_mul(fx_mul(l.width, g->size) + w,
					    g->th), 0);
		p += l.bytes;
		n -= (u32)l.bytes;
	}
}

static void set_font(struct draw *d, const struct ob *o, fx size)
{
	if (ob_dict(o)) {
		d->g->font = font_get(d->p, o);
		if (!d->g->font)
			d->missing |= PDF_NO_FONT;
	}
	d->g->size = size;
}

static void end_text(struct draw *d)
{
	if (d->g->mode >= 4 && d->letters.n) {
		unclip(d->g);
		d->g->clip = vc_and(d->g->clip, &d->letters, 0);
	}
	vp_clear(&d->letters);
}

/* ------------------------------------------------------------------ *
 * Pictures, and pages within pages
 * ------------------------------------------------------------------ */
static void picture(struct draw *d, const struct ob *o, const u8 *inl,
		    u32 ninl, const struct ob *res)
{
	struct gs *g = d->g;
	struct vmat m = { FX1, 0, 0, -FX1, 0, FX1 };
	const struct ob *im = ob_get2(d->p, o, "ImageMask", "IM");
	int stencil = im->type == O_BOOL && im->i, tw, th, hard;
	struct kept *k, one;
	u32 rgb = stencil ? g->fill.rgb : 0;
	fx w, h;

	if (d->hide || !clip_of(d) || clip_of(d)->x0 >= clip_of(d)->x1)
		return;
	m = vm_mul(&m, &g->m);
	w = fx_sqrt(fx_mul(m.a, m.a) + fx_mul(m.b, m.b));
	h = fx_sqrt(fx_mul(m.c, m.c) + fx_mul(m.d, m.d));
	tw = w > FXI(4000) ? 4000 : (int)(w >> FX_BITS) + 1;
	th = h > FXI(4000) ? 4000 : (int)(h >> FX_BITS) + 1;
	if (stencil && g->fill.pat)
		rgb = 0x808080;
	k = inl ? NULL : keep_find(d, o, tw, th, rgb, 0);
	if (!k) {
		memset(&one, 0, sizeof(one));
		if (!pic_load(d->p, &d->mem, o, inl, ninl, res, tw, th, rgb,
			      &one.pic, &d->missing))
			return;
		if (inl) {
			k = &one;
		} else {
			k = keep_new(d);
			one.key = o;
			one.w = tw;
			one.h = th;
			one.rgb = rgb;
			one.used = k->used;
			*k = one;
		}
	}
	/* Blown up a lot, squares are more honest than a blur. */
	hard = w > FXI(k->pic.sw) * 4 || h > FXI(k->pic.sh) * 4;
	vec_image(&d->cv, clip_of(d), &m, k->pic.px, k->pic.w, k->pic.h, g->fa,
		  g->blend, hard);
	if (k == &one)
		pic_drop(&one.pic);
}

static int hidden(struct draw *d, const struct ob *ref)
{
	struct pdf *p = d->p;
	const struct ob *o = ob_real(p, ref), *g;
	u32 i, off = 0;

	if (!p->off)
		return 0;
	if (ref->type == O_REF && ref->num < p->nx && p->off[ref->num])
		return 1;
	if (!ob_is(ob_get(p, o, "Type"), "OCMD"))
		return 0;
	g = ob_raw(o, "OCGs");
	if (g->type == O_REF && ob_real(p, g)->type != O_ARR)
		return g->num < p->nx && p->off[g->num];
	g = ob_real(p, g);
	for (i = 0; g->type == O_ARR && i < g->n; i++)
		off += g->a[i].type == O_REF && g->a[i].num < p->nx &&
		       p->off[g->a[i].num];
	return g->type == O_ARR && g->n && off == g->n;
}

/* The inside of a form, where the state already is what it should be. */
static void form_in(struct draw *d, const struct ob *f, const struct ob *res)
{
	struct pdf *p = d->p;
	const struct ob *r = ob_get(p, f, "Resources");
	struct vmat m = matrix_of(p, ob_get(p, f, "Matrix"));
	struct vpath path = d->path;
	struct vmat tm = d->tm, tlm = d->tlm, base = d->base;
	struct blob b;
	fx v[4];

	if (!blob_open(p, f, &b, NULL, NULL))
		return;
	vp_init(&d->path);
	d->g->m = vm_mul(&m, &d->g->m);
	if (ob_nums(p, ob_get(p, f, "BBox"), v, 4) == 4) {
		vp_rect(&d->path, &d->g->m, v[0], v[1], v[2] - v[0],
			v[3] - v[1]);
		unclip(d->g);
		d->g->clip = vc_and(d->g->clip, &d->path, 0);
		vp_clear(&d->path);
	}
	d->base = d->g->m;		/* patterns are laid out from here */
	d->depth++;
	run(d, b.p, b.n, ob_dict(r) ? r : res);
	d->depth--;
	d->base = base;
	blob_free(&b);
	vp_free(&d->path);
	d->path = path;
	d->tm = tm;
	d->tlm = tlm;
}

/* On a canvas of its own, clear to begin with. */
static u32 *apart(struct draw *d, const struct ob *f, const struct ob *res,
		  const struct vmat *m)
{
	u32 size = (u32)d->cv.w * (u32)d->cv.h * 4;
	u32 *px = big_alloc(size), *was = d->cv.px;

	if (!px)
		return NULL;
	memset(px, 0, size);
	if (!gs_push(d)) {
		big_free(px, size);
		return NULL;
	}
	d->cv.px = px;
	d->g->fa = d->g->la = 255;
	d->g->blend = VB_NORMAL;
	vc_drop(d->g->soft);
	d->g->soft = NULL;
	unclip(d->g);
	if (m)
		d->g->m = *m;
	form_in(d, f, res);
	gs_pop(d);
	d->cv.px = was;
	return px;
}

static void form(struct draw *d, const struct ob *f, const struct ob *res)
{
	struct pdf *p = d->p;
	struct gs *g = d->g;
	u32 *px;

	if (d->depth > 12 || d->stop || d->hide)
		return;
	if (ob_is(ob_get(p, ob_get(p, f, "Group"), "S"), "Transparency") &&
	    (g->fa < 255 || g->blend != VB_NORMAL || g->soft)) {
		px = apart(d, f, res, NULL);
		if (px) {
			vec_layer(&d->cv, clip_of(d), px, g->fa, g->blend);
			big_free(px, (u32)d->cv.w * (u32)d->cv.h * 4);
			return;
		}
	}
	if (gs_push(d)) {
		form_in(d, f, res);
		gs_pop(d);
	}
}

/* A mask made by drawing something: how light it is, or how solid. */
static void soft_mask(struct draw *d, const struct ob *o,
		      const struct ob *res)
{
	struct pdf *p = d->p;
	const struct ob *f = ob_get(p, o, "G"), *tr = ob_get(p, o, "TR");
	int light = ob_is(ob_get(p, o, "S"), "Luminosity"), n;
	u32 i, all = (u32)d->cv.w * (u32)d->cv.h, back = 0, *px;
	struct gs *g = d->g;
	struct vclip *c, *clip;
	u8 map[256];
	fx v[COMPS];

	unclip(g);
	vc_drop(g->soft);
	g->soft = NULL;
	if (f->type != O_STREAM || d->depth > 6)
		return;
	clip = g->clip;
	g->clip = vc_new(d->cv.w, d->cv.h);
	px = apart(d, f, res, NULL);
	vc_drop(g->clip);
	g->clip = clip;
	c = px ? vc_new(d->cv.w, d->cv.h) : NULL;
	if (c) {
		c->w = d->cv.w;
		c->bytes = all;
		c->mask = big_alloc(all);
	}
	n = ob_nums(p, ob_get(p, o, "BC"), v, COMPS);
	if (light && n) {
		struct cspace *cs = cs_make(p, &d->mem, ob_get(p, ob_get(p, f,
					    "Group"), "CS"), res, 0);

		if (cs && cs->n == n && cs->kind != CS_PATTERN)
			back = cs_rgb(cs, v);
		back = ((back >> 16) * 77 + (back >> 8 & 255) * 151 +
			(back & 255) * 28) >> 8;
	}
	for (i = 0; i < 256; i++)
		map[i] = (u8)i;
	if (ob_dict(tr)) {
		struct func *t = func_make(p, &d->mem, tr);

		for (i = 0; t && i < 256; i++) {
			fx x = FXI(i) / 255, y = 0;

			func_run(t, &x, 1, &y, 1);
			map[i] = (u8)(y <= 0 ? 0 : y >= FX1 ? 255 :
				      (y * 255 + FX1 / 2) >> FX_BITS);
		}
	}
	for (i = 0; c && c->mask && i < all; i++) {
		u32 q = px[i], a = q >> 24;

		if (light)
			a = (((q >> 16 & 255) * 77 + (q >> 8 & 255) * 151 +
			      (q & 255) * 28) >> 8) +
			    back * (255 - a) / 255;
		c->mask[i] = map[a > 255 ? 255 : a];
	}
	if (px)
		big_free(px, all * 4);
	if (c && !c->mask) {
		vc_drop(c);
		c = NULL;
	}
	g->soft = c;
}

/* ------------------------------------------------------------------ *
 * The words
 * ------------------------------------------------------------------ */
static int blend_of(struct pdf *p, const struct ob *o)
{
	static const char *const name[] = {	/* as in vec.h */
		"Multiply", "Screen", "Darken", "Lighten", "Overlay",
		"HardLight", "SoftLight", "ColorDodge", "ColorBurn",
		"Difference", "Exclusion", "Hue", "Saturation", "Color",
		"Luminosity" };
	u32 i;

	if (o->type == O_ARR)
		o = ob_at(p, o, 0);
	for (i = 0; i < sizeof(name) / sizeof(name[0]); i++)
		if (ob_is(o, name[i]))
			return (int)i + 1;
	return VB_NORMAL;
}

static void set_dash(struct draw *d, const struct ob *a, fx phase)
{
	struct vstroke *s = &d->g->st;
	fx sum = 0;
	int i;

	s->ndash = ob_nums(d->p, a, s->dash, 8);
	for (i = 0; i < s->ndash; i++) {
		if (s->dash[i] < 0)
			s->dash[i] = 0;
		sum += s->dash[i];
	}
	if (sum <= 0)
		s->ndash = 0;
	if (s->ndash == 1 || s->ndash == 3) {	/* round twice */
		for (i = 0; i < s->ndash; i++)
			s->dash[s->ndash + i] = s->dash[i];
		s->ndash *= 2;
	}
	s->phase = phase;
}

static int to_alpha(const struct ob *o)
{
	fx v = ob_fx(o, FX1);

	return v <= 0 ? 0 : v >= FX1 ? 255 :
	       (int)((v * 255 + FX1 / 2) >> FX_BITS);
}

static void ext_state(struct draw *d, const struct ob *o, const struct ob *res)
{
	struct gs *g = d->g;
	struct pdf *p = d->p;
	u32 i;

	for (i = 0; ob_dict(o) && i < o->n; i++) {
		const struct ob *k = &o->a[i * 2], *v;

		v = ob_real(p, &o->a[i * 2 + 1]);
		if (ob_is(k, "ca"))
			g->fa = to_alpha(v);
		else if (ob_is(k, "CA"))
			g->la = to_alpha(v);
		else if (ob_is(k, "BM"))
			g->blend = blend_of(p, v);
		else if (ob_is(k, "LW"))
			g->st.width = ob_fx(v, FX1);
		else if (ob_is(k, "LC"))
			g->st.cap = ob_int(v, 0);
		else if (ob_is(k, "LJ"))
			g->st.join = ob_int(v, 0);
		else if (ob_is(k, "ML"))
			g->st.miter = ob_fx(v, FXI(10));
		else if (ob_is(k, "D"))
			set_dash(d, ob_at(p, v, 0), ob_fx(ob_at(p, v, 1), 0));
		else if (ob_is(k, "Font"))
			set_font(d, ob_at(p, v, 0), ob_fx(ob_at(p, v, 1), 0));
		else if (ob_is(k, "SMask"))
			soft_mask(d, v, res);
	}
}

static void set_colour(struct draw *d, struct ink *k, const struct ob *st,
		       int n, const struct ob *res)
{
	int i, m = n;

	if (n && st[n - 1].type == O_NAME) {
		m--;
		k->pat = ob_get(d->p, ob_get(d->p, res, "Pattern"),
				(const char *)st[n - 1].s);
		if (!ob_dict(k->pat))
			k->pat = NULL;
	} else {
		k->pat = NULL;
	}
	for (i = 0; i < m && i < COMPS; i++)
		k->v[i] = ob_fx(&st[i], 0);
	if (!k->pat)
		colour(d, k);
}

/* "BI ... ID ... EI": a picture in among the words. */
static void inline_pic(struct draw *d, struct lex *l, const struct ob *res)
{
	struct pdf *p = d->p;
	struct ob dict, v, *a;
	const u8 *from, *q;
	const struct ob *cs;
	u32 n = 0, size;
	int w, h, bits, comps;

	memset(&dict, 0, sizeof(dict));
	a = ar_get(&d->op, 40 * sizeof(*a));
	if (!a)
		return;
	while (lex_ob(l, &v)) {
		if (v.type == O_OP)
			break;
		if (n < 40)
			a[n++] = v;
	}
	if (v.type != O_OP || !ob_is(&v, "ID"))
		return;
	dict.type = O_DICT;
	dict.a = a;
	dict.n = n / 2;
	from = l->at + (l->at < l->end);	/* one blank */
	q = from;
	/* Without a filter its length is known; the bytes may say anything. */
	if (ob_get2(p, &dict, "Filter", "F")->type == O_NULL) {
		w = ob_int(ob_get2(p, &dict, "Width", "W"), 0);
		h = ob_int(ob_get2(p, &dict, "Height", "H"), 0);
		bits = ob_int(ob_get2(p, &dict, "BitsPerComponent", "BPC"),
			      1);
		cs = ob_get2(p, &dict, "ColorSpace", "CS");
		comps = 1;
		if (cs->type != O_NULL) {
			struct cspace *c = cs_make(p, &d->mem, cs, res, 0);

			comps = c ? c->n : 1;
		}
		if (w > 0 && h > 0 && w < 32768 && h < 32768 && bits > 0 &&
		    bits <= 16) {
			size = ((u32)w * (u32)comps * (u32)bits + 7) / 8 *
			       (u32)h;
			if (size < (u32)(l->end - from))
				q = from + size;
		}
	}
	for (; l->end - q > 2; q++) {
		const u8 *z = q + 3;
		int k;

		if (q[0] != 'E' || q[1] != 'I' ||
		    (q > from && q[-1] != '\n' && q[-1] != '\r' &&
		     q[-1] != ' ' && q[-1] != '\t' && q[-1] != '>') ||
		    (q[2] != '\n' && q[2] != '\r' && q[2] != ' ' &&
		     q[2] != '\t'))
			continue;
		/* What follows should be words, not more picture. */
		for (k = 0; k < 10 && z + k < l->end; k++)
			if (z[k] > 126 || (z[k] < 32 && z[k] != '\n' &&
					   z[k] != '\r' && z[k] != '\t' &&
					   z[k]))
				break;
		if (k == 10 || z + k >= l->end)
			break;
	}
	if (l->end - q <= 2)
		q = l->end;
	picture(d, &dict, from, (u32)(q - from), res);
	l->at = q + (l->end - q >= 2 ? 2 : 0);
}

#define W1(a)       (u32)(a)
#define W2(a, b)    ((u32)(a) << 8 | (u32)(b))
#define W3(a, b, c) ((u32)(a) << 16 | (u32)(b) << 8 | (u32)(c))
#define OPS_MAX     6000000

static void word(struct draw *d, u32 w, const struct ob *st, int n,
		 struct lex *l, const struct ob *res)
{
	struct pdf *p = d->p;
	struct gs *g = d->g;
	struct vmat *m = &g->m, t;
	const struct ob *o;
	fx v[6];
	int i;

	/* The last six numbers, or zeros: nearly everything wants those. */
	for (i = 0; i < 6; i++)
		v[i] = i < n ? ob_fx(&st[i], 0) : 0;
	switch (w) {
	/* ---- shapes ---- */
	case W1('m'): vp_move(&d->path, m, v[0], v[1]); return;
	case W1('l'): vp_line(&d->path, m, v[0], v[1]); return;
	case W1('c'):
		vp_curve(&d->path, m, v[0], v[1], v[2], v[3], v[4], v[5]);
		return;
	case W1('v'):
		vp_curve(&d->path, m, d->path.cx, d->path.cy, v[0], v[1], v[2],
			 v[3]);
		return;
	case W1('y'):
		vp_curve(&d->path, m, v[0], v[1], v[2], v[3], v[2], v[3]);
		return;
	case W1('h'): vp_close(&d->path); return;
	case W2('r', 'e'):
		vp_rect(&d->path, m, v[0], v[1], v[2], v[3]);
		return;
	case W1('S'): paint(d, 0, 1, res); return;
	case W1('s'): vp_close(&d->path); paint(d, 0, 1, res); return;
	case W1('f'): case W1('F'): paint(d, 1, 0, res); return;
	case W2('f', '*'): paint(d, 2, 0, res); return;
	case W1('B'): paint(d, 1, 1, res); return;
	case W2('B', '*'): paint(d, 2, 1, res); return;
	case W1('b'): vp_close(&d->path); paint(d, 1, 1, res); return;
	case W2('b', '*'): vp_close(&d->path); paint(d, 2, 1, res); return;
	case W1('n'): paint(d, 0, 0, res); return;
	case W1('W'): d->clipping = 1; return;
	case W2('W', '*'): d->clipping = 2; return;
	/* ---- how ---- */
	case W1('q'): gs_push(d); return;
	case W1('Q'): gs_pop(d); return;
	case W2('c', 'm'):
		if (n < 6)
			return;
		t = (struct vmat){ v[0], v[1], v[2], v[3], v[4], v[5] };
		*m = vm_mul(&t, m);
		return;
	case W1('w'): g->st.width = v[0] < 0 ? -v[0] : v[0]; return;
	case W1('J'): g->st.cap = (int)(v[0] >> FX_BITS); return;
	case W1('j'): g->st.join = (int)(v[0] >> FX_BITS); return;
	case W1('M'): g->st.miter = v[0]; return;
	case W1('d'): if (n) set_dash(d, &st[0], v[1]); return;
	case W2('g', 's'):
		if (n && st[0].type == O_NAME)
			ext_state(d, ob_get(p, ob_get(p, res, "ExtGState"),
					    (const char *)st[0].s), res);
		return;
	/* ---- what colour ---- */
	case W1('g'): case W1('G'): case W2('r', 'g'): case W2('R', 'G'):
	case W1('k'): case W1('K'):
		if (d->uncoloured)
			return;
		i = w == W1('g') || w == W1('G') ? 1 :
		    w == W1('k') || w == W1('K') ? 4 : 3;
		set_plain(d, w == W1('g') || w == W2('r', 'g') ||
			  w == W1('k') ? &g->fill : &g->line, "", st, n, i);
		return;
	case W2('c', 's'): case W2('C', 'S'):
		if (n && !d->uncoloured)
			set_space(d, w == W2('c', 's') ? &g->fill : &g->line,
				  &st[0], res);
		return;
	case W2('s', 'c'): case W3('s', 'c', 'n'):
		if (!d->uncoloured)
			set_colour(d, &g->fill, st, n, res);
		return;
	case W2('S', 'C'): case W3('S', 'C', 'N'):
		if (!d->uncoloured)
			set_colour(d, &g->line, st, n, res);
		return;
	case W2('d', '1'): d->uncoloured = 1; return;
	case W2('s', 'h'): {
		struct shade *s;
		u32 *mesh = NULL;

		if (!n || st[0].type != O_NAME || d->hide)
			return;
		o = ob_get(p, ob_get(p, res, "Shading"),
			   (const char *)st[0].s);
		s = kmalloc(sizeof(*s));
		if (s && shade_make(d, o, res, m, s, &mesh)) {
			vp_clear(&d->tmp);
			vp_rect(&d->tmp, &vm_one, 0, 0, FXI(d->cv.w),
				FXI(d->cv.h));
			s->back = 0;	/* only patterns have one */
			shade_fill(d, s, mesh, &d->tmp, 0, g->fa, m);
		}
		if (mesh)
			big_free(mesh, (u32)d->cv.w * (u32)d->cv.h * 4);
		kfree(s);
		return;
	}
	/* ---- letters ---- */
	case W2('B', 'T'): d->tm = d->tlm = vm_one; vp_clear(&d->letters);
		return;
	case W2('E', 'T'): end_text(d); return;
	case W2('T', 'f'):
		if (n >= 2 && st[0].type == O_NAME)
			set_font(d, ob_get(p, ob_get(p, res, "Font"),
					   (const char *)st[0].s), v[1]);
		return;
	case W2('T', 'c'): g->tc = v[0]; return;
	case W2('T', 'w'): g->tw = v[0]; return;
	case W2('T', 'z'): g->th = v[0] / 100; return;
	case W2('T', 'L'): g->tl = v[0]; return;
	case W2('T', 's'): g->rise = v[0]; return;
	case W2('T', 'r'): g->mode = (int)(v[0] >> FX_BITS) & 7; return;
	case W2('T', 'd'): case W2('T', 'D'): case W2('T', '*'):
		if (w == W2('T', 'D'))
			g->tl = -v[1];
		if (w == W2('T', '*')) {
			v[0] = 0;
			v[1] = -g->tl;
		}
		d->tm = d->tlm;
		move_text(d, v[0], v[1]);
		d->tlm = d->tm;
		return;
	case W2('T', 'm'):
		if (n < 6)
			return;
		d->tm = d->tlm = (struct vmat){ v[0], v[1], v[2], v[3], v[4],
						v[5] };
		return;
	case W1('"'):
		g->tw = v[0];
		g->tc = v[1];
		/* fall through */
	case W1('\''):
		d->tm = d->tlm;
		move_text(d, 0, -g->tl);
		d->tlm = d->tm;
		/* fall through */
	case W2('T', 'j'):
		if (n)
			show(d, &st[n - 1], res);
		return;
	case W2('T', 'J'):
		for (i = 0; n && st[0].type == O_ARR && (u32)i < st[0].n &&
		     !d->stop; i++) {
			o = &st[0].a[i];
			g = d->g;
			if (o->type == O_STR) {
				show(d, o, res);
			} else if (o->type == O_NUM) {
				fx k = -fx_mul(o->f / 1000, g->size);

				if (g->font && g->font->vertical)
					move_text(d, 0, k);
				else
					move_text(d, fx_mul(k, g->th), 0);
			}
		}
		return;
	/* ---- others ---- */
	case W2('D', 'o'):
		if (!n || st[0].type != O_NAME)
			return;
		o = ob_get(p, ob_get(p, res, "XObject"),
			   (const char *)st[0].s);
		if (hidden(d, ob_raw(o, "OC")))
			return;
		if (ob_is(ob_get(p, o, "Subtype"), "Image"))
			picture(d, o, NULL, 0, res);
		else if (ob_is(ob_get(p, o, "Subtype"), "Form"))
			form(d, o, res);
		return;
	case W2('B', 'I'): inline_pic(d, l, res); return;
	case W3('B', 'M', 'C'): case W3('B', 'D', 'C'):
		d->marks++;
		if (!d->hide && n >= 2 && ob_is(&st[0], "OC") &&
		    st[1].type == O_NAME &&
		    hidden(d, ob_raw(ob_get(p, res, "Properties"),
				     (const char *)st[1].s)))
			d->hide = d->marks;
		return;
	case W3('E', 'M', 'C'):
		if (d->hide == d->marks)
			d->hide = 0;
		if (d->marks)
			d->marks--;
		return;
	}
}

static void run(struct draw *d, const u8 *s, u32 n, const struct ob *res)
{
	struct ob *st = kmalloc(40 * sizeof(*st)), o;
	struct gs *floor = d->g;
	struct lex l;
	int k = 0;

	if (!st)
		return;
	if (!gs_push(d)) {		/* so that a stray Q cannot get out */
		kfree(st);
		return;
	}
	memset(&l, 0, sizeof(l));
	l.p = d->p;
	l.mem = &d->op;
	l.at = s;
	l.end = s + n;
	while (!d->stop && lex_ob(&l, &o)) {
		if (o.type != O_OP) {
			if (o.type == O_END)
				continue;
			if (k == 40) {	/* the oldest falls off */
				memmove(st, st + 1, 39 * sizeof(*st));
				k--;
			}
			st[k++] = o;
			continue;
		}
		if (o.n <= 3) {
			u32 w = 0, i;

			for (i = 0; i < o.n; i++)
				w = w << 8 | o.s[i];
			if (w == W1('Q') && d->g->up == floor)
				w = 0;	/* one too many */
			word(d, w, st, k, &l, res);
		}
		k = 0;
		/* Whoever called may still be using what is in there. */
		if (!d->depth)
			ar_reset(&d->op);
		if (++d->ops > OPS_MAX) {
			d->stop = 1;
			d->missing |= PDF_TOO_MUCH;
		}
		stopped(d);
	}
	while (d->g != floor)
		gs_pop(d);
	kfree(st);
}

/* ------------------------------------------------------------------ *
 * A page
 * ------------------------------------------------------------------ */
static void page_box(struct pdf *p, const struct ob *page, fx *b, int *turn)
{
	const struct ob *o = page_attr(p, page, "MediaBox");
	fx c[4], t;
	int i;

	if (ob_nums(p, o, b, 4) != 4) {
		b[0] = b[1] = 0;
		b[2] = FXI(612);
		b[3] = FXI(792);
	}
	for (i = 0; i < 2; i++)
		if (b[i] > b[i + 2]) {
			t = b[i];
			b[i] = b[i + 2];
			b[i + 2] = t;
		}
	if (ob_nums(p, page_attr(p, page, "CropBox"), c, 4) == 4) {
		for (i = 0; i < 2; i++) {
			if (c[i] > c[i + 2]) {
				t = c[i];
				c[i] = c[i + 2];
				c[i + 2] = t;
			}
			if (c[i] < b[i])
				c[i] = b[i];
			if (c[i + 2] > b[i + 2])
				c[i + 2] = b[i + 2];
		}
		if (c[2] - c[0] > FX1 && c[3] - c[1] > FX1)
			memcpy(b, c, sizeof(c));
	}
	if (b[2] - b[0] < FX1 || b[3] - b[1] < FX1) {
		b[0] = b[1] = 0;
		b[2] = FXI(612);
		b[3] = FXI(792);
	}
	i = ob_int(page_attr(p, page, "Rotate"), 0) % 360;
	*turn = (i < 0 ? i + 360 : i) / 90;
}

void pdf_page_size(struct pdf *p, int n, int *w, int *h)
{
	int turn, a, b;
	fx v[4];

	page_box(p, ob_load(p, n >= 0 && n < p->npages ? p->page[n] : 0), v,
		 &turn);
	a = (int)((v[2] - v[0] + FX1 / 2) >> FX_BITS);
	b = (int)((v[3] - v[1] + FX1 / 2) >> FX_BITS);
	/* 200 inches is as far as the format goes. */
	a = a < 1 ? 1 : a > 14400 ? 14400 : a;
	b = b < 1 ? 1 : b > 14400 ? 14400 : b;
	*w = turn & 1 ? b : a;
	*h = turn & 1 ? a : b;
}

/* What was added on top: forms that were filled in, notes, stamps. */
static void extras(struct draw *d, const struct ob *page)
{
	struct pdf *p = d->p;
	const struct ob *all = ob_get(p, page, "Annots");
	u32 i;

	for (i = 0; all->type == O_ARR && i < all->n && i < 5000 && !d->stop;
	     i++) {
		const struct ob *a = ob_at(p, all, i), *ap;
		int flags = ob_int(ob_get(p, a, "F"), 0), k;
		fx r[4], b[4], x[2] = { 0, 0 }, y[2] = { 0, 0 };
		struct vmat m, fit = vm_one;

		ap = ob_get(p, ob_get(p, a, "AP"), "N");
		if (ap->type == O_DICT) {
			const struct ob *as = ob_get(p, a, "AS");

			ap = as->type == O_NAME ? ob_get(p, ap, (const char *)
							 as->s) : &ob_nil;
		}
		if (ap->type != O_STREAM || (flags & (2 | 32)) ||
		    ob_is(ob_get(p, a, "Subtype"), "Popup") ||
		    hidden(d, ob_raw(a, "OC")) ||
		    ob_nums(p, ob_get(p, a, "Rect"), r, 4) != 4 ||
		    ob_nums(p, ob_get(p, ap, "BBox"), b, 4) != 4)
			continue;
		m = matrix_of(p, ob_get(p, ap, "Matrix"));
		for (k = 0; k < 4; k++) {
			fx u, v;

			vm_pt(&m, b[k & 1 ? 2 : 0], b[k & 2 ? 3 : 1], &u, &v);
			if (!k || u < x[0]) x[0] = u;
			if (!k || u > x[1]) x[1] = u;
			if (!k || v < y[0]) y[0] = v;
			if (!k || v > y[1]) y[1] = v;
		}
		for (k = 0; k < 2; k++)
			if (r[k] > r[k + 2]) {
				fx t = r[k];

				r[k] = r[k + 2];
				r[k + 2] = t;
			}
		if (x[1] <= x[0] || y[1] <= y[0])
			continue;
		fit.a = fx_div(r[2] - r[0], x[1] - x[0]);
		fit.d = fx_div(r[3] - r[1], y[1] - y[0]);
		fit.e = r[0] - fx_mul(x[0], fit.a);
		fit.f = r[1] - fx_mul(y[0], fit.d);
		if (!gs_push(d))
			return;
		d->g->m = vm_mul(&fit, &d->g->m);
		form(d, ap, &ob_nil);
		gs_pop(d);
	}
}

int pdf_draw(struct pdf *p, int n, struct vcanvas *cv, int *missing)
{
	struct draw *d = kcalloc(1, sizeof(*d));
	const struct ob *page, *o;
	struct ob zero = { .type = O_NUM };
	struct grow all;
	struct gs *g;
	int turn, i, ok = 0;
	fx b[4], w, h;
	u32 k;

	if (missing)
		*missing = 0;
	memset(cv->px, 255, (u32)cv->w * (u32)cv->h * 4);
	if (!d || n < 0 || n >= p->npages) {
		kfree(d);
		return 0;
	}
	fonts_tidy(p);
	d->p = p;
	d->cv = *cv;
	d->mem.max = d->op.max = 16u << 20;
	vp_init(&d->path);
	vp_init(&d->tmp);
	vp_init(&d->line);
	vp_init(&d->letters);
	d->spot = kcalloc(SPOTS, sizeof(*d->spot));
	d->pot = big_alloc(INKPOT);
	if (!d->pot) {			/* slower, but it works */
		kfree(d->spot);
		d->spot = NULL;
	}
	g = d->g = kcalloc(1, sizeof(*g));
	page = ob_load(p, p->page[n]);
	if (!g || !ob_dict(page))
		goto out;
	page_box(p, page, b, &turn);
	w = b[2] - b[0];
	h = b[3] - b[1];
	switch (turn) {
	case 0:
		g->m = (struct vmat){ fx_div(FXI(cv->w), w), 0, 0,
				      -fx_div(FXI(cv->h), h), 0, FXI(cv->h) };
		break;
	case 1:
		g->m = (struct vmat){ 0, fx_div(FXI(cv->h), w),
				      fx_div(FXI(cv->w), h), 0, 0, 0 };
		break;
	case 2:
		g->m = (struct vmat){ -fx_div(FXI(cv->w), w), 0, 0,
				      fx_div(FXI(cv->h), h), FXI(cv->w), 0 };
		break;
	default:
		g->m = (struct vmat){ 0, -fx_div(FXI(cv->h), w),
				      -fx_div(FXI(cv->w), h), 0, FXI(cv->w),
				      FXI(cv->h) };
		break;
	}
	{
		struct vmat t = { FX1, 0, 0, FX1, -b[0], -b[1] };

		g->m = vm_mul(&t, &g->m);
	}
	d->base = g->m;
	g->clip = vc_new(cv->w, cv->h);
	g->fa = g->la = 255;
	g->st.width = FX1;
	g->st.miter = FXI(10);
	g->th = FX1;
	set_plain(d, &g->fill, "g", &zero, 1, 1);
	set_plain(d, &g->line, "G", &zero, 1, 1);

	/* The pieces are one program, cut anywhere between two words. */
	gr_init(&all, 64u << 20);
	o = ob_get(p, page, "Contents");
	for (k = 0; k < (o->type == O_ARR ? o->n : 1); k++) {
		struct blob t;

		if (blob_open(p, o->type == O_ARR ? ob_at(p, o, k) : o, &t,
			      NULL, NULL)) {
			gr_put(&all, t.p, t.n);
			gr_byte(&all, '\n');
			blob_free(&t);
		}
	}
	if (all.p)
		run(d, all.p, all.n, page_attr(p, page, "Resources"));
	gr_free(&all);
	d->hide = d->marks = 0;
	d->uncoloured = 0;
	d->clipping = 0;
	extras(d, page);
	for (i = 0; i < p->nfonts; i++)
		if (p->fonts[i]->missing && p->fonts[i]->clock)
			d->missing |= PDF_NO_FONT;
	ok = !(d->stop && !(d->missing & PDF_TOO_MUCH));
out:
	while (d->g && d->g->up)
		gs_pop(d);
	if (d->g) {
		vc_drop(d->g->clip);
		vc_drop(d->g->soft);
		vc_drop(d->g->both);
		kfree(d->g);
	}
	for (i = 0; i < KEPT; i++)
		pic_drop(&d->kept[i].pic);
	if (d->pot)
		big_free(d->pot, INKPOT);
	kfree(d->spot);
	vp_free(&d->path);
	vp_free(&d->tmp);
	vp_free(&d->line);
	vp_free(&d->letters);
	ar_free(&d->mem);
	ar_free(&d->op);
	if (missing)
		*missing = d->missing;
	kfree(d);
	return ok;
}
