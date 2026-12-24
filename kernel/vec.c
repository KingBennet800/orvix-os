/* Orvix OS - shapes with smooth edges
 *
 * A path is turned into straight lines as it is built. Filling goes down
 * the rows of the canvas, looks along eight lines in each, and adds up how
 * much of every pixel is inside. Everything drawn here comes out of files
 * other people made, so no number in one is ever trusted to be small.
 */
#include "vec.h"
#include "picture.h"

/* ------------------------------------------------------------------ *
 * Numbers
 * ------------------------------------------------------------------ */
fx fx_clamp(fx a)
{
	return a > FX_MAX ? FX_MAX : a < -FX_MAX ? -FX_MAX : a;
}

fx fx_mul(fx a, fx b)
{
	fx hi;

	a = fx_clamp(a);
	b = fx_clamp(b);
	hi = a >> FX_BITS;
	return fx_clamp(hi * b + (((a & (FX1 - 1)) * b) >> FX_BITS));
}

fx fx_div(fx a, fx b)
{
	if (!b)
		return a < 0 ? -FX_MAX : FX_MAX;
	a = fx_clamp(a);
	return fx_clamp(a * FX1 / b);
}

u32 isqrt64(u64 v)
{
	u64 r = 0, bit = 1ull << 62;

	while (bit > v)
		bit >>= 2;
	for (; bit; bit >>= 2) {
		if (v >= r + bit) {
			v -= r + bit;
			r = (r >> 1) + bit;
		} else {
			r >>= 1;
		}
	}
	return (u32)r;
}

fx fx_sqrt(fx a)
{
	return a <= 0 ? 0 : (fx)isqrt64((u64)fx_clamp(a) << FX_BITS);
}

/* How many times 2 has to be doubled to make x, which is above 0. */
fx fx_log2(fx x)
{
	u64 m;
	fx r;
	int i, e;

	if (x <= 0)
		return -FXI(64);
	x = fx_clamp(x);
	e = 63 - __builtin_clzll((u64)x);
	m = e > 30 ? (u64)x >> (e - 30) : (u64)x << (30 - e);
	r = FXI(e - FX_BITS);
	for (i = FX_BITS - 1; i >= 0; i--) {
		m = m * m >> 30;
		if (m >> 31) {
			m >>= 1;
			r += (fx)1 << i;
		}
	}
	return r;
}

fx fx_exp2(fx y)
{
	static const u32 step[20] = {	/* 2^(1/2), 2^(1/4), ... */
	1518500250, 1276901417, 1170923762, 1121280436, 1097253708, 1085434106,
	1079572136, 1076653033, 1075196443, 1074468888, 1074105294, 1073923544,
	1073832680, 1073787251, 1073764537, 1073753181, 1073747502, 1073744663,
	1073743244, 1073742534,
	};
	u64 m = 1u << 30;
	int i, e;

	if (y >= FXI(21))
		return FX_MAX;
	if (y < -FXI(21))
		return 0;
	e = (int)(y >> FX_BITS);
	for (i = 0; i < 20; i++)
		if (y >> (FX_BITS - 1 - i) & 1)
			m = m * step[i] >> 30;
	return (fx)(e >= 10 ? m << (e - 10) : m >> (10 - e));
}

fx fx_pow(fx x, fx y)
{
	fx r;

	if (!y)
		return FX1;
	if (y == FX1)
		return x;
	if (y == 2 * FX1)
		return fx_mul(x, x);
	if (!x)
		return 0;
	if (x < 0) {
		if (y & (FX1 - 1))
			return 0;
		r = fx_exp2(fx_mul(y, fx_log2(-x)));
		return y >> FX_BITS & 1 ? -r : r;
	}
	return fx_exp2(fx_mul(y, fx_log2(x)));
}

/* Turning a little at a time: 45 degrees, then about half, and so on. */
static const u32 turns[20] = {		/* atan(2^-i) in degrees, 2^20ths */
	47185920, 27855475, 14718068, 7471121, 3750058, 1876857, 938658,
	469357, 234682, 117342, 58671, 29335, 14668, 7334, 3667, 1833, 917,
	458, 229, 115
};

void fx_sincos(fx deg, fx *s, fx *c)
{
	s64 x = 636751, y = 0, z, t;	/* 0.607253 */
	int i, flip = 0;

	deg = fx_clamp(deg) % FXI(360);
	if (deg > FXI(180))
		deg -= FXI(360);
	if (deg < -FXI(180))
		deg += FXI(360);
	if (deg > FXI(90)) {
		deg -= FXI(180);
		flip = 1;
	} else if (deg < -FXI(90)) {
		deg += FXI(180);
		flip = 1;
	}
	x <<= 8;
	for (z = deg, i = 0; i < 20; i++) {
		t = x;
		if (z >= 0) {
			x -= y >> i;
			y += t >> i;
			z -= turns[i];
		} else {
			x += y >> i;
			y -= t >> i;
			z += turns[i];
		}
	}
	x = (x + 128) >> 8;
	y = (y + 128) >> 8;
	*c = flip ? -x : x;
	*s = flip ? -y : y;
}

fx fx_atan2(fx y, fx x)
{
	s64 z = 0, t;
	int i;

	x = fx_clamp(x);
	y = fx_clamp(y);
	if (!x && !y)
		return 0;
	if (x < 0) {
		z = y < 0 ? -FXI(180) : FXI(180);
		x = -x;
		y = -y;
	}
	x *= 256;
	y *= 256;
	for (i = 0; i < 20; i++) {
		t = x;
		if (y > 0) {
			x += y >> i;
			y -= t >> i;
			z += turns[i];
		} else {
			x -= y >> i;
			y += t >> i;
			z -= turns[i];
		}
	}
	return z;
}

int fx_parse(const u8 *p, const u8 *end, fx *out)
{
	const u8 *s = p;
	s64 v = 0, frac = 0, unit = 1;
	int neg = 0, digits = 0, e = 0, eneg = 0;

	if (p < end && (*p == '-' || *p == '+'))
		neg = *p++ == '-';
	for (; p < end && *p >= '0' && *p <= '9'; p++, digits = 1)
		if (v < ((s64)1 << 38))
			v = v * 10 + (*p - '0');
	if (p < end && *p == '.')
		for (p++; p < end && *p >= '0' && *p <= '9'; p++, digits = 1)
			if (unit < 100000000) {
				frac = frac * 10 + (*p - '0');
				unit *= 10;
			}
	if (!digits)
		return 0;
	v = v * FX1 + ((frac << FX_BITS) + unit / 2) / unit;
	if (end - p > 1 && (*p | 32) == 'e' &&
	    ((p[1] >= '0' && p[1] <= '9') ||
	     (end - p > 2 && (p[1] == '-' || p[1] == '+') &&
	      p[2] >= '0' && p[2] <= '9'))) {
		p++;
		if (*p == '-' || *p == '+')
			eneg = *p++ == '-';
		for (; p < end && *p >= '0' && *p <= '9'; p++)
			if (e < 100)
				e = e * 10 + (*p - '0');
		for (; e; e--) {
			if (eneg)
				v /= 10;
			else if (v < ((s64)1 << 58))
				v *= 10;
		}
	}
	*out = neg ? -v : v;
	return (int)(p - s);
}

/* ------------------------------------------------------------------ *
 * Matrices
 * ------------------------------------------------------------------ */
const struct vmat vm_one = { FX1, 0, 0, FX1, 0, 0 };

struct vmat vm_mul(const struct vmat *p, const struct vmat *q)
{
	struct vmat r;

	r.a = fx_clamp(fx_mul(p->a, q->a) + fx_mul(p->b, q->c));
	r.b = fx_clamp(fx_mul(p->a, q->b) + fx_mul(p->b, q->d));
	r.c = fx_clamp(fx_mul(p->c, q->a) + fx_mul(p->d, q->c));
	r.d = fx_clamp(fx_mul(p->c, q->b) + fx_mul(p->d, q->d));
	vm_pt(q, p->e, p->f, &r.e, &r.f);
	return r;
}

void vm_pt(const struct vmat *m, fx x, fx y, fx *ox, fx *oy)
{
	fx a = fx_mul(m->a, x) + fx_mul(m->c, y) + m->e;
	fx b = fx_mul(m->b, x) + fx_mul(m->d, y) + m->f;

	*ox = fx_clamp(a);
	*oy = fx_clamp(b);
}

int vm_inv(const struct vmat *m, struct vmat *o)
{
	fx det = fx_mul(m->a, m->d) - fx_mul(m->b, m->c);
	fx big = 0, v[4] = { m->a, m->b, m->c, m->d }, up = FX1;
	struct vmat t;
	int i;

	for (i = 0; i < 4; i++)
		if ((v[i] < 0 ? -v[i] : v[i]) > big)
			big = v[i] < 0 ? -v[i] : v[i];
	if (!big)
		return 0;
	/* Very small ones lose their last digits: work on a bigger copy. */
	while (big < FX1 && up < FXI(1 << 16)) {
		big *= 2;
		up *= 2;
	}
	t = *m;
	if (up != FX1) {
		for (i = 0; i < 4; i++)
			v[i] = v[i] * (up / FX1);
		t.a = v[0]; t.b = v[1]; t.c = v[2]; t.d = v[3];
		det = fx_mul(t.a, t.d) - fx_mul(t.b, t.c);
	}
	if (!det)
		return 0;
	o->a = fx_mul(fx_div(t.d, det), up);
	o->b = fx_mul(fx_div(-t.b, det), up);
	o->c = fx_mul(fx_div(-t.c, det), up);
	o->d = fx_mul(fx_div(t.a, det), up);
	o->e = fx_clamp(-(fx_mul(m->e, o->a) + fx_mul(m->f, o->c)));
	o->f = fx_clamp(-(fx_mul(m->e, o->b) + fx_mul(m->f, o->d)));
	return 1;
}

fx vm_scale(const struct vmat *m)
{
	fx a = fx_sqrt(fx_mul(m->a, m->a) + fx_mul(m->b, m->b));
	fx b = fx_sqrt(fx_mul(m->c, m->c) + fx_mul(m->d, m->d));

	return (a + b) / 2;
}

/* ------------------------------------------------------------------ *
 * Paths
 * ------------------------------------------------------------------ */
#define POINTS_MAX 400000
#define FAR        (1 << 28)		/* a million pixels away */

void vp_init(struct vpath *p) { memset(p, 0, sizeof(*p)); }

void vp_free(struct vpath *p)
{
	kfree(p->p);
	kfree(p->tag);
	vp_init(p);
}

void vp_clear(struct vpath *p)
{
	p->n = p->start = 0;
	p->open = p->bad = 0;
	p->cx = p->cy = p->sx = p->sy = 0;
}

static void put(struct vpath *p, s32 x, s32 y, int tag)
{
	if (p->bad)
		return;
	if (p->n >= p->cap) {
		u32 cap = p->cap ? p->cap * 2 : 256;
		struct vpt *q = cap > POINTS_MAX * 2 ? NULL :
				kmalloc(cap * sizeof(*q));
		u8 *t = q ? kmalloc(cap) : NULL;

		if (!t) {
			kfree(q);
			p->bad = 1;
			return;
		}
		if (p->n) {
			memcpy(q, p->p, p->n * sizeof(*q));
			memcpy(t, p->tag, p->n);
		}
		kfree(p->p);
		kfree(p->tag);
		p->p = q;
		p->tag = t;
		p->cap = cap;
	}
	p->p[p->n].x = x;
	p->p[p->n].y = y;
	p->tag[p->n++] = (u8)tag;
}

static s32 px256(fx v)
{
	v = (v + (1 << (FX_BITS - 9))) >> (FX_BITS - 8);
	return v > FAR ? FAR : v < -FAR ? -FAR : (s32)v;
}

static void at(const struct vmat *m, fx x, fx y, s32 *ox, s32 *oy)
{
	fx a, b;

	vm_pt(m, x, y, &a, &b);
	*ox = px256(a);
	*oy = px256(b);
}

void vp_move(struct vpath *p, const struct vmat *m, fx x, fx y)
{
	s32 a, b;

	at(m, x, y, &a, &b);
	if (p->open && p->n == p->start + 1)
		p->n = p->start;	/* the last one went nowhere */
	p->start = p->n;
	put(p, a, b, VP_START);
	p->open = 1;
	p->cx = p->sx = x;
	p->cy = p->sy = y;
}

/* After closing, a line goes on from where that shape began. */
static void reopen(struct vpath *p, const struct vmat *m)
{
	if (!p->open)
		vp_move(p, m, p->sx, p->sy);
}

void vp_line(struct vpath *p, const struct vmat *m, fx x, fx y)
{
	s32 a, b;

	reopen(p, m);
	at(m, x, y, &a, &b);
	put(p, a, b, 0);
	p->cx = x;
	p->cy = y;
}

static s32 far2(s32 a, s32 b, s32 c)	/* how bent it is there */
{
	s64 v = (s64)a - 2 * (s64)b + c;

	v = v < 0 ? -v : v;
	return v > FAR ? FAR : (s32)v;
}

void vp_curve(struct vpath *p, const struct vmat *m, fx x1, fx y1, fx x2,
	      fx y2, fx x, fx y)
{
	s32 X[4], Y[4], d;
	int i, n;

	reopen(p, m);
	at(m, p->cx, p->cy, &X[0], &Y[0]);
	at(m, x1, y1, &X[1], &Y[1]);
	at(m, x2, y2, &X[2], &Y[2]);
	at(m, x, y, &X[3], &Y[3]);
	d = far2(X[0], X[1], X[2]) + far2(Y[0], Y[1], Y[2]);
	i = far2(X[1], X[2], X[3]) + far2(Y[1], Y[2], Y[3]);
	if (i > d)
		d = i;
	n = (int)isqrt64((u32)d / 28) + 1;
	if (n > 200)
		n = 200;
	for (i = 1; i < n; i++) {
		s64 t = i * 65536 / n, u = 65536 - t;
		s64 k0 = (u * u >> 16) * u >> 16, k1 = 3 * (u * u >> 16) * t
			>> 16, k2 = 3 * (t * t >> 16) * u >> 16;
		s64 k3 = 65536 - k0 - k1 - k2;

		put(p, (s32)((X[0] * k0 + X[1] * k1 + X[2] * k2 + X[3] * k3 +
			      32768) >> 16),
		    (s32)((Y[0] * k0 + Y[1] * k1 + Y[2] * k2 + Y[3] * k3 +
			   32768) >> 16), 0);
	}
	put(p, X[3], Y[3], 0);
	p->cx = x;
	p->cy = y;
}

void vp_quad(struct vpath *p, const struct vmat *m, fx x1, fx y1, fx x, fx y)
{
	fx a = p->cx, b = p->cy;

	if (!p->open) {
		a = p->sx;
		b = p->sy;
	}
	vp_curve(p, m, a + (x1 - a) * 2 / 3, b + (y1 - b) * 2 / 3,
		 x + (x1 - x) * 2 / 3, y + (y1 - y) * 2 / 3, x, y);
}

void vp_close(struct vpath *p)
{
	if (!p->open)
		return;
	if (p->n > p->start && !p->bad)
		p->tag[p->start] |= VP_CLOSED;
	p->open = 0;
	p->cx = p->sx;
	p->cy = p->sy;
}

void vp_rect(struct vpath *p, const struct vmat *m, fx x, fx y, fx w, fx h)
{
	vp_move(p, m, x, y);
	vp_line(p, m, x + w, y);
	vp_line(p, m, x + w, y + h);
	vp_line(p, m, x, y + h);
	vp_close(p);
}

#define ROUND 579113			/* how far out a quarter circle pulls */

void vp_ellipse(struct vpath *p, const struct vmat *m, fx cx, fx cy, fx rx,
		fx ry)
{
	fx kx = fx_mul(rx, ROUND), ky = fx_mul(ry, ROUND);

	vp_move(p, m, cx + rx, cy);
	vp_curve(p, m, cx + rx, cy + ky, cx + kx, cy + ry, cx, cy + ry);
	vp_curve(p, m, cx - kx, cy + ry, cx - rx, cy + ky, cx - rx, cy);
	vp_curve(p, m, cx - rx, cy - ky, cx - kx, cy - ry, cx, cy - ry);
	vp_curve(p, m, cx + kx, cy - ry, cx + rx, cy - ky, cx + rx, cy);
	vp_close(p);
}

int vp_box(const struct vpath *p, s32 b[4])
{
	u32 i;

	b[0] = b[1] = FAR;
	b[2] = b[3] = -FAR;
	for (i = 0; i < p->n; i++) {
		if (p->p[i].x < b[0]) b[0] = p->p[i].x;
		if (p->p[i].y < b[1]) b[1] = p->p[i].y;
		if (p->p[i].x > b[2]) b[2] = p->p[i].x;
		if (p->p[i].y > b[3]) b[3] = p->p[i].y;
	}
	return p->n > 0;
}

/* ------------------------------------------------------------------ *
 * Lines with a width
 *
 * Every straight piece becomes a box, and every corner and end a shape of
 * its own. They all go round the same way, so where they overlap is simply
 * inside.
 * ------------------------------------------------------------------ */
struct pen {
	struct vpath *out;
	const struct vstroke *s;
	s32 half;			/* 256ths */
	int fan;			/* steps in a whole turn */
};

static void poly(struct vpath *o, const struct vpt *v, int n)
{
	s64 area = 0;
	int i;

	for (i = 0; i < n; i++) {
		const struct vpt *a = &v[i], *b = &v[(i + 1) % n];

		area += (s64)a->x * b->y - (s64)b->x * a->y;
	}
	for (i = 0; i < n; i++) {
		const struct vpt *a = &v[area < 0 ? n - 1 - i : i];

		put(o, a->x, a->y, i ? 0 : VP_START | VP_CLOSED);
	}
}

static void dot(struct pen *q, struct vpt c)
{
	struct vpt v[48];
	int i;

	for (i = 0; i < q->fan; i++) {
		fx s, k;

		fx_sincos(FXI(360) * i / q->fan, &s, &k);
		v[i].x = c.x + (s32)((k * q->half) >> FX_BITS);
		v[i].y = c.y + (s32)((s * q->half) >> FX_BITS);
	}
	poly(q->out, v, q->fan);
}

/* Half the width, straight out from the line a to b. */
static int across(struct pen *q, struct vpt a, struct vpt b, struct vpt *n)
{
	s64 dx = (s64)b.x - a.x, dy = (s64)b.y - a.y;
	s64 len = isqrt64((u64)(dx * dx + dy * dy) << 8);	/* 4096ths */

	if (!len)
		return 0;
	n->x = (s32)(-dy * q->half * 16 / len);
	n->y = (s32)(dx * q->half * 16 / len);
	return 1;
}

static void corner(struct pen *q, struct vpt c, struct vpt n, struct vpt m)
{
	s64 cross = (s64)n.x * m.y - (s64)n.y * m.x;
	s64 dot2 = (s64)n.x * m.x + (s64)n.y * m.y;
	s64 h2 = (s64)q->half * q->half;
	struct vpt v[4];

	if (!h2 || (dot2 > h2 - h2 / 256 && dot2 > 0))
		return;			/* hardly a corner at all */
	if (q->s->join == 1) {
		dot(q, c);
		return;
	}
	if (cross > 0) {		/* the gap is on the other side */
		n.x = -n.x; n.y = -n.y;
		m.x = -m.x; m.y = -m.y;
	}
	v[0] = c;
	v[1].x = c.x + n.x; v[1].y = c.y + n.y;
	v[3].x = c.x + m.x; v[3].y = c.y + m.y;
	/* The point sticks out by 1 / cos(half the turn), and the square of
	 * that is 2 h2 / (h2 + dot). */
	if (q->s->join == 0 && h2 + dot2 > h2 / 512 &&
	    fx_div(2 * h2 > FX_MAX ? FX_MAX : 2 * h2,
		   h2 + dot2 > FX_MAX ? FX_MAX : h2 + dot2) <=
	    fx_mul(q->s->miter, q->s->miter)) {
		s64 k = (h2 << 14) / (h2 + dot2);

		v[2].x = c.x + (s32)((((s64)n.x + m.x) * k) >> 14);
		v[2].y = c.y + (s32)((((s64)n.y + m.y) * k) >> 14);
		poly(q->out, v, 4);
	} else {
		v[2] = v[3];
		poly(q->out, v, 3);
	}
}

static void run(struct pen *q, const struct vpt *p, u32 n, int closed)
{
	struct vpt nor, was = { 0, 0 }, first = { 0, 0 }, last = p[0], v[4];
	int any = 0;
	u32 i;

	for (i = 1; i < n + (u32)(closed != 0); i++) {
		struct vpt b = p[i % n], a = last;

		if (!across(q, a, b, &nor))
			continue;
		if (any)
			corner(q, a, was, nor);
		else
			first = nor;
		if (q->s->cap == 2 && !closed) {
			struct vpt o = { nor.y, -nor.x };	/* along it */
			u32 k;

			if (!any) {
				a.x -= o.x;
				a.y -= o.y;
			}
			for (k = i + 1; k < n && p[k].x == b.x &&
			     p[k].y == b.y; k++)
				;
			if (k >= n) {
				last = b;
				b.x += o.x;
				b.y += o.y;
			}
		}
		v[0].x = a.x + nor.x; v[0].y = a.y + nor.y;
		v[1].x = b.x + nor.x; v[1].y = b.y + nor.y;
		v[2].x = b.x - nor.x; v[2].y = b.y - nor.y;
		v[3].x = a.x - nor.x; v[3].y = a.y - nor.y;
		poly(q->out, v, 4);
		if (q->s->cap == 1 && !closed && !any)
			dot(q, p[0]);
		any = 1;
		was = nor;
		last = p[i % n];
	}
	if (!any) {			/* a dot, if its ends have a shape */
		if (q->s->cap == 1) {
			dot(q, p[0]);
		} else if (q->s->cap == 2) {
			v[0].x = v[3].x = p[0].x - q->half;
			v[1].x = v[2].x = p[0].x + q->half;
			v[0].y = v[1].y = p[0].y - q->half;
			v[2].y = v[3].y = p[0].y + q->half;
			poly(q->out, v, 4);
		}
		return;
	}
	if (closed)
		corner(q, p[0], was, first);
	else if (q->s->cap == 1)
		dot(q, last);
}

static void dashes(struct pen *q, const struct vpt *p, u32 n, int closed)
{
	struct vpath cut;
	s64 left, total = 0;
	int k = 0, on, i, made = 0;
	u32 j;

	for (i = 0; i < q->s->ndash; i++)
		total += px256(q->s->dash[i]);
	if (total < 64) {		/* finer than anybody could see */
		run(q, p, n, closed);
		return;
	}
	left = q->s->phase > 0 ? (q->s->phase >> (FX_BITS - 8)) %
				 (total * 2) : 0;
	for (;; k++) {
		s64 d = px256(q->s->dash[k % q->s->ndash]);

		if (left < d || (!left && !d))	/* no length: a dot */
			break;
		left -= d;
	}
	left = px256(q->s->dash[k % q->s->ndash]) - left;
	on = !(k & 1);
	vp_init(&cut);
	if (on)
		put(&cut, p[0].x, p[0].y, 0);
	for (j = 1; j < n + (u32)(closed != 0); j++) {
		struct vpt a = p[j - 1], b = p[j % n];
		s64 dx = (s64)b.x - a.x, dy = (s64)b.y - a.y, done = 0;
		s64 len = isqrt64((u64)(dx * dx + dy * dy));

		while (len - done >= left && len) {
			struct vpt c;

			done += left;
			c.x = a.x + (s32)(dx * done / len);
			c.y = a.y + (s32)(dy * done / len);
			if (on) {
				put(&cut, c.x, c.y, 0);
				if (cut.n && !cut.bad)
					run(q, cut.p, cut.n, 0);
			}
			cut.n = 0;
			on = !on;
			if (on)
				put(&cut, c.x, c.y, 0);
			k++;
			left = px256(q->s->dash[k % q->s->ndash]);
			if (++made > 20000)
				goto out;
		}
		left -= len - done;
		if (on)
			put(&cut, b.x, b.y, 0);
	}
	if (on && cut.n > 1 && !cut.bad)
		run(q, cut.p, cut.n, 0);
out:
	vp_free(&cut);
}

void vp_stroke(const struct vpath *p, const struct vstroke *s,
	       struct vpath *out)
{
	struct pen q;
	u32 i, k;
	int d;

	q.out = out;
	q.s = s;
	q.half = px256(s->width / 2);
	if (q.half < 80)		/* thinner than this fades away */
		q.half = 80;
	if (q.half > 1 << 22)
		q.half = 1 << 22;
	q.fan = 8 + (int)isqrt64((u32)q.half / 8);
	if (q.fan > 48)
		q.fan = 48;
	for (i = 0; i < p->n && !out->bad; i = k) {
		for (k = i + 1; k < p->n && !(p->tag[k] & VP_START); k++)
			;
		for (d = 0; d < s->ndash; d++)
			if (s->dash[d] < 0)
				break;
		if (s->ndash && d == s->ndash)
			dashes(&q, p->p + i, k - i, p->tag[i] & VP_CLOSED);
		else
			run(&q, p->p + i, k - i, p->tag[i] & VP_CLOSED);
	}
}

/* ------------------------------------------------------------------ *
 * Inside and outside
 * ------------------------------------------------------------------ */
#define SUB 8				/* lines looked along in a row */
#define STEP (256 / SUB)

struct edge {
	s32 y0, y1;			/* lines, first and one past last */
	s64 x, dx;			/* 65536ths of a 256th */
	int dir;
};

struct scan {
	struct edge *e;
	u32 n, next, bytes;
	u32 *on;			/* the ones this row crosses */
	u32 non;
	s32 *acc;			/* changes in how much is covered */
	struct hit { s32 x; u32 e; } *hit;
	int x0, x1, y, y1, evenodd;
};

u32 vec_work;

static int later(const struct edge *a, const struct edge *b)
{
	return a->y0 != b->y0 ? a->y0 > b->y0 : a->x > b->x;
}

/* By their first line and then across, without recursion. */
static void sort_edges(struct edge *e, u32 n)
{
	u32 i, k, root, child;
	struct edge t;

	if (n < 2)
		return;
	for (i = n / 2, k = n; ; ) {
		if (i) {
			t = e[--i];
		} else {
			if (!--k)
				break;
			t = e[k];
			e[k] = e[0];
		}
		for (root = i; (child = root * 2 + 1) < k; root = child) {
			if (child + 1 < k && later(&e[child + 1], &e[child]))
				child++;
			if (!later(&e[child], &t))
				break;
			e[root] = e[child];
		}
		e[root] = t;
	}
}

/* 1 if there is anything to go through. The box is in pixels. */
static int scan_open(struct scan *s, const struct vpath *p, int evenodd,
		     int x0, int y0, int x1, int y1)
{
	s32 box[4];
	u32 i, first = 0;
	int w;

	memset(s, 0, sizeof(*s));
	if (p->bad || !vp_box(p, box))
		return 0;
	if (box[0] >> 8 > x0) x0 = box[0] >> 8;
	if (box[1] >> 8 > y0) y0 = box[1] >> 8;
	if ((box[2] >> 8) + 1 < x1) x1 = (box[2] >> 8) + 1;
	if ((box[3] >> 8) + 1 < y1) y1 = (box[3] >> 8) + 1;
	if (x0 >= x1 || y0 >= y1)
		return 0;
	w = x1 - x0;
	s->x0 = x0; s->x1 = x1; s->y = y0; s->y1 = y1;
	s->evenodd = evenodd;
	s->bytes = p->n * (sizeof(*s->e) + sizeof(*s->on) + sizeof(*s->hit)) +
		   (u32)(w + 3) * 4;
	s->e = s->bytes > 32768 ? big_alloc(s->bytes) : kmalloc(s->bytes);
	if (!s->e)
		return 0;
	s->on = (u32 *)(s->e + p->n);
	s->hit = (void *)(s->on + p->n);
	s->acc = (s32 *)(s->hit + p->n);
	memset(s->acc, 0, (u32)(w + 3) * 4);
	for (i = 0; i < p->n; i++) {
		struct vpt a = p->p[i], b;
		struct edge *e = &s->e[s->n];
		s32 t0, t1;

		if (p->tag[i] & VP_START)
			first = i;
		b = i + 1 < p->n && !(p->tag[i + 1] & VP_START) ? p->p[i + 1] :
		    p->p[first];
		e->dir = 1;
		if (a.y > b.y) {
			struct vpt t = a;

			a = b;
			b = t;
			e->dir = -1;
		}
		/* The lines go through the middle of their share. */
		t0 = (a.y + STEP / 2 - 1) >> 5;
		t1 = (b.y + STEP / 2 - 1) >> 5;
		if (t0 < y0 * SUB) t0 = y0 * SUB;
		if (t1 > y1 * SUB) t1 = y1 * SUB;
		if (t0 >= t1)
			continue;
		e->y0 = t0;
		e->y1 = t1;
		if (b.x == a.x)
			e->dx = 0;
		else if (b.x - a.x < 32768 && a.x - b.x < 32768)
			e->dx = (b.x - a.x) * 65536 / (b.y - a.y);
		else
			e->dx = ((s64)b.x - a.x) * 65536 / (b.y - a.y);
		e->x = (s64)a.x * 65536 +
		       e->dx * ((s64)t0 * STEP + STEP / 2 - a.y);
		e->dx *= STEP;
		s->n++;
	}
	if (!s->n)
		s->y = s->y1;
	sort_edges(s->e, s->n);
	return 1;
}

static void scan_close(struct scan *s)
{
	if (s->bytes > 32768)
		big_free(s->e, s->bytes);
	else
		kfree(s->e);
}

static void mark(struct scan *s, s32 a, s32 b)
{
	s32 lo = s->x0 * 256, hi = s->x1 * 256;
	s32 *c;

	if (a < lo) a = lo;
	if (b > hi) b = hi;
	if (a >= b)
		return;
	a -= lo;
	b -= lo;
	c = s->acc + (a >> 8);
	c[0] += 256 - (a & 255);
	c[1] += a & 255;
	c = s->acc + (b >> 8);
	c[0] -= 256 - (b & 255);
	c[1] -= b & 255;
}

/* Nearly in order already, as a rule. When it is not, a heap. */
static void sort_hits(struct hit *a, u32 n)
{
	u32 i, k, root, child, left = n * 16;
	struct hit t;

	for (i = 1; i < n && left; i++) {
		t = a[i];
		for (k = i; k && a[k - 1].x > t.x; k--) {
			a[k] = a[k - 1];
			if (left)
				left--;
		}
		a[k] = t;
	}
	if (i >= n)
		return;
	for (i = n / 2, k = n; ; ) {
		if (i) {
			t = a[--i];
		} else {
			if (!--k)
				break;
			t = a[k];
			a[k] = a[0];
		}
		for (root = i; (child = root * 2 + 1) < k; root = child) {
			if (child + 1 < k && a[child + 1].x > a[child].x)
				child++;
			if (a[child].x <= t.x)
				break;
			a[root] = a[child];
		}
		a[root] = t;
	}
}

/* The next row that has anything in it: how much of every pixel, 0 to
 * 255, from x0 on. */
static int scan_row(struct scan *s, u8 *cov, int *from, int *to)
{
	int k, sum = 0, x, a = -1, b = 0;

	if (s->y >= s->y1 || work_beat())
		return 0;
	vec_work += 1 + ((u32)(s->x1 - s->x0) >> 5);
	if (!s->non) {
		if (s->next >= s->n)
			return 0;
		if (s->e[s->next].y0 >> 3 > s->y)
			s->y = s->e[s->next].y0 >> 3;
	}
	for (k = 0; k < SUB; k++) {
		s32 line = s->y * SUB + k;
		u32 i, n = 0;
		int wind = 0;

		while (s->next < s->n && s->e[s->next].y0 <= line)
			s->on[s->non++] = s->next++;
		for (i = 0; i < s->non; i++) {
			struct edge *e = &s->e[s->on[i]];

			if (e->y1 <= line)
				continue;
			s->hit[n].x = (s32)(e->x >> 16);
			s->hit[n++].e = s->on[i];
			e->x += e->dx;
		}
		/* In order for the next line too, where hardly any will
		 * have to move. */
		sort_hits(s->hit, n);
		s->non = n;
		for (i = 0; i < n; i++)
			s->on[i] = s->hit[i].e;
		for (i = 0; i + 1 < n; i++) {
			wind += s->e[s->hit[i].e].dir;
			if (s->evenodd ? !(i & 1) : wind != 0)
				mark(s, s->hit[i].x, s->hit[i + 1].x);
		}
	}
	for (x = 0; x < s->x1 - s->x0; x++) {
		int c;

		sum += s->acc[x];
		s->acc[x] = 0;
		c = (sum * 255 + 1024) >> 11;
		cov[x] = (u8)(c > 255 ? 255 : c < 0 ? 0 : c);
		if (cov[x]) {
			if (a < 0)
				a = x;
			b = x + 1;
		}
	}
	s->acc[x] = s->acc[x + 1] = 0;
	*from = a < 0 ? 0 : a;
	*to = b;
	s->y++;
	return 1;
}

/* ------------------------------------------------------------------ *
 * Clips
 * ------------------------------------------------------------------ */
struct vclip *vc_new(int w, int h)
{
	struct vclip *c = kcalloc(1, sizeof(*c));

	if (c) {
		c->refs = 1;
		c->x1 = w;
		c->y1 = h;
	}
	return c;
}

struct vclip *vc_hold(struct vclip *c)
{
	if (c)
		c->refs++;
	return c;
}

void vc_drop(struct vclip *c)
{
	if (!c || --c->refs)
		return;
	if (c->mask)
		big_free(c->mask, c->bytes);
	kfree(c);
}

/* A box along the pixels, or as good as. */
static int is_box(const struct vpath *p, s32 b[4])
{
	u32 i, n = p->n;

	if (n == 5 && p->p[4].x == p->p[0].x && p->p[4].y == p->p[0].y)
		n = 4;
	if (n != 4 || !vp_box(p, b))
		return 0;
	for (i = 0; i < 4; i++) {
		const struct vpt *v = &p->p[i], *w = &p->p[(i + 1) & 3];

		if (i && (p->tag[i] & VP_START))
			return 0;
		if (v->x != w->x && v->y != w->y)
			return 0;
	}
	return p->p[0].x != p->p[2].x && p->p[0].y != p->p[2].y;
}

struct vclip *vc_and(struct vclip *c, struct vpath *p, int evenodd)
{
	struct vclip *n;
	struct scan s;
	s32 b[4];
	u8 *row;
	int from, to, x;

	if (!c)
		return NULL;
	n = kcalloc(1, sizeof(*n));
	if (!n)
		return c;
	n->refs = 1;
	if (is_box(p, b)) {
		n->x0 = (b[0] + 128) >> 8;
		n->y0 = (b[1] + 128) >> 8;
		n->x1 = (b[2] + 128) >> 8;
		n->y1 = (b[3] + 128) >> 8;
		/* Something was meant to show, if only a hair of it. */
		if (n->x1 == n->x0) n->x1++;
		if (n->y1 == n->y0) n->y1++;
	} else if (vp_box(p, b) && !p->bad) {
		n->x0 = b[0] >> 8;
		n->y0 = b[1] >> 8;
		n->x1 = (b[2] >> 8) + 1;
		n->y1 = (b[3] >> 8) + 1;
	}
	if (n->x0 < c->x0) n->x0 = c->x0;
	if (n->y0 < c->y0) n->y0 = c->y0;
	if (n->x1 > c->x1) n->x1 = c->x1;
	if (n->y1 > c->y1) n->y1 = c->y1;
	if (n->x0 >= n->x1 || n->y0 >= n->y1) {
		n->x1 = n->x0;
		n->y1 = n->y0;
		vc_drop(c);
		return n;
	}
	if (is_box(p, b) && !c->mask) {
		vc_drop(c);
		return n;
	}
	n->w = n->x1 - n->x0;
	n->bytes = (u32)n->w * (u32)(n->y1 - n->y0);
	n->mask = big_alloc(n->bytes);
	vec_work += n->bytes >> 5;
	row = kmalloc((u32)n->w + 1);
	if (!n->mask || !row) {
		if (n->mask)
			big_free(n->mask, n->bytes);
		n->mask = NULL;		/* too much is better than nothing */
		kfree(row);
		vc_drop(c);
		return n;
	}
	memset(n->mask, 0, n->bytes);
	if (is_box(p, b)) {
		for (x = n->y0; x < n->y1; x++)
			memcpy(n->mask + (u32)(x - n->y0) * (u32)n->w,
			       c->mask + (u32)(x - c->y0) * (u32)c->w +
			       (n->x0 - c->x0), (u32)n->w);
	} else if (scan_open(&s, p, evenodd, n->x0, n->y0, n->x1, n->y1)) {
		while (scan_row(&s, row, &from, &to)) {
			int y = s.y - 1;
			u8 *q = n->mask + (u32)(y - n->y0) * (u32)n->w +
				(s.x0 - n->x0);
			const u8 *m = c->mask ? c->mask + (u32)(y - c->y0) *
				      (u32)c->w + (s.x0 - c->x0) : NULL;

			for (x = from; x < to; x++)
				q[x] = m ? (u8)((row[x] * m[x] + 127) / 255) :
				       row[x];
		}
		scan_close(&s);
	}
	kfree(row);
	vc_drop(c);
	return n;
}

/* ------------------------------------------------------------------ *
 * Colour
 * ------------------------------------------------------------------ */
static u32 scale8(u32 c, u32 a)		/* all four parts, times a / 255 */
{
	u32 rb = (c & 0xff00ff) * a + 0x800080;
	u32 ag = (c >> 8 & 0xff00ff) * a + 0x800080;

	rb = (rb + (rb >> 8 & 0xff00ff)) >> 8 & 0xff00ff;
	ag = (ag + (ag >> 8 & 0xff00ff)) & 0xff00ff00;
	return rb | ag;
}

/* One part of a colour over another, both solid. */
static u32 mix1(int how, u32 s, u32 d)
{
	switch (how) {
	case VB_MULTIPLY:
		return (s * d + 127) / 255;
	case VB_SCREEN:
		return s + d - (s * d + 127) / 255;
	case VB_DARKEN:
		return s < d ? s : d;
	case VB_LIGHTEN:
		return s > d ? s : d;
	case VB_OVERLAY:
		return d < 128 ? (2 * s * d + 127) / 255 :
		       255 - (2 * (255 - s) * (255 - d) + 127) / 255;
	case VB_HARD:
		return mix1(VB_OVERLAY, d, s);
	case VB_SOFT: {
		int k = 2 * (int)s - 255, b = (int)d, r;

		if (k <= 0) {
			r = b + k * b / 255 * (255 - b) / 255;
		} else {
			r = d < 64 ? ((16 * b - 12 * 255) * b / 255 + 4 * 255) *
				     b / 255 :
			    (int)(isqrt64((u64)d * 255 << 8) >> 4);
			r = b + k * (r - b) / 255;
		}
		return r < 0 ? 0 : r > 255 ? 255 : (u32)r;
	}
	case VB_DODGE:
		return !d ? 0 : s + d >= 255 ? 255 : d * 255 / (255 - s);
	case VB_BURN:
		return d == 255 ? 255 : s + d <= 255 ? 0 :
		       255 - (255 - d) * 255 / s;
	case VB_DIFFERENCE:
		return s > d ? s - d : d - s;
	case VB_EXCLUSION:
		return s + d - (2 * s * d + 127) / 255;
	}
	return s;
}

static int lum(const int *c)
{
	return (77 * c[0] + 151 * c[1] + 28 * c[2]) >> 8;
}

/* Hue, saturation and lightness cannot be told from one part alone. */
static void mix3(int how, const int *s, const int *d, int *o)
{
	const int *hue = how == VB_HUE || how == VB_COLOR ? s : d;
	const int *sat = how == VB_SATURATION || how == VB_COLOR ? s : d;
	int i, l = lum(how == VB_LUMINOSITY ? s : d), lo, hi, w;

	lo = hi = sat[0];
	for (i = 1; i < 3; i++) {
		lo = sat[i] < lo ? sat[i] : lo;
		hi = sat[i] > hi ? sat[i] : hi;
	}
	w = hi - lo;
	lo = hi = hue[0];
	for (i = 1; i < 3; i++) {
		lo = hue[i] < lo ? hue[i] : lo;
		hi = hue[i] > hi ? hue[i] : hi;
	}
	for (i = 0; i < 3; i++)
		o[i] = how == VB_LUMINOSITY ? d[i] :
		       hi == lo ? 0 : (hue[i] - lo) * w / (hi - lo);
	w = l - lum(o);
	lo = 255;
	hi = 0;
	for (i = 0; i < 3; i++) {
		o[i] += w;
		lo = o[i] < lo ? o[i] : lo;
		hi = o[i] > hi ? o[i] : hi;
	}
	for (i = 0; i < 3; i++) {
		if (lo < 0 && l > lo)
			o[i] = l + (o[i] - l) * l / (l - lo);
		if (hi > 255 && hi > l)
			o[i] = l + (o[i] - l) * (255 - l) / (hi - l);
		o[i] = o[i] < 0 ? 0 : o[i] > 255 ? 255 : o[i];
	}
}

static u32 blend(u32 d, u32 s, int how)
{
	u32 a = s >> 24, da = d >> 24, out;
	int sc[3], dc[3], r[3], i;

	if (!a)
		return d;
	if (!da)
		return s;
	for (i = 0; i < 3; i++) {
		u32 p = s >> (16 - i * 8) & 255, q = d >> (16 - i * 8) & 255;

		sc[i] = (int)(a == 255 ? p : p >= a ? 255 : p * 255 / a);
		dc[i] = (int)(da == 255 ? q : q >= da ? 255 : q * 255 / da);
	}
	if (how >= VB_HUE)
		mix3(how, sc, dc, r);
	else
		for (i = 0; i < 3; i++)
			r[i] = (int)mix1(how, (u32)sc[i], (u32)dc[i]);
	out = a + da - (a * da + 127) / 255;
	for (i = 0; i < 3; i++) {
		u32 p = s >> (16 - i * 8) & 255, q = d >> (16 - i * 8) & 255;
		u32 v = (p * (255 - da) + q * (255 - a) +
			 a * da / 255 * (u32)r[i] + 127) / 255;

		out = out << 8 | (v > 255 ? 255 : v);
	}
	return out;
}

static inline void over(u32 *d, u32 s, int how)
{
	u32 a = s >> 24;

	if (how != VB_NORMAL)
		*d = blend(*d, s, how);
	else if (a == 255)
		*d = s;
	else if (a)
		*d = s + scale8(*d, 255 - a);
}

static int shade_at(const struct vpaint *p, fx t, u32 *c)
{
	if (p->spread && (t < 0 || t > FX1)) {
		t &= p->spread == 1 ? 2 * FX1 - 1 : FX1 - 1;
		if (t > FX1)
			t = 2 * FX1 - t;
	}
	if (t < 0) {
		if (!p->before)
			return 0;
		t = 0;
	}
	if (t > FX1) {
		if (!p->after)
			return 0;
		t = FX1;
	}
	*c = p->lut[(t * 255 + FX1 / 2) >> FX_BITS];
	return 1;
}

/* Between two circles, the furthest along whose edge goes through here. */
static int round_at(const struct vpaint *p, fx x, fx y, u32 *c)
{
	fx dx = p->x1 - p->x0, dy = p->y1 - p->y0, dr = p->r1 - p->r0;
	fx px = x - p->x0, py = y - p->y0, a, b, q, d, t;

	a = fx_mul(dx, dx) + fx_mul(dy, dy) - fx_mul(dr, dr);
	b = fx_mul(px, dx) + fx_mul(py, dy) + fx_mul(p->r0, dr);
	q = fx_mul(px, px) + fx_mul(py, py) - fx_mul(p->r0, p->r0);
	if (a > -16 && a < 16) {
		if (!b)
			return 0;
		t = fx_div(q, 2 * b);
		return p->r0 + fx_mul(t, dr) >= 0 && shade_at(p, t, c);
	}
	d = fx_mul(b, b) - fx_mul(a, q);
	if (d < 0)
		return 0;
	d = fx_sqrt(d);
	t = fx_div(b + (a > 0 ? d : -d), a);
	if (p->r0 + fx_mul(t, dr) >= 0 && shade_at(p, t, c))
		return 1;
	t = fx_div(b - (a > 0 ? d : -d), a);
	return p->r0 + fx_mul(t, dr) >= 0 && shade_at(p, t, c);
}

static u32 blend4(const u32 *a, const u32 *b, int dx, u32 u, u32 v)
{
	u32 w00 = (256 - u) * (256 - v) >> 8, w01 = u * (256 - v) >> 8;
	u32 w10 = (256 - u) * v >> 8, w11 = 256 - w00 - w01 - w10;
	u32 rb = (a[0] & 0xff00ff) * w00 + (a[dx] & 0xff00ff) * w01 +
		 (b[0] & 0xff00ff) * w10 + (b[dx] & 0xff00ff) * w11;
	u32 ag = (a[0] >> 8 & 0xff00ff) * w00 + (a[dx] >> 8 & 0xff00ff) * w01 +
		 (b[0] >> 8 & 0xff00ff) * w10 + (b[dx] >> 8 & 0xff00ff) * w11;

	return (rb >> 8 & 0xff00ff) | (ag & 0xff00ff00);
}

static u32 pixel_at(const struct vpaint *p, fx x, fx y)
{
	int ix, iy, u, v;

	if (p->tile) {
		fx w = FXI(p->pw), h = FXI(p->ph);

		x %= w;
		y %= h;
		if (x < 0) x += w;
		if (y < 0) y += h;
	}
	if (p->hard || p->tile) {
		ix = (int)(x >> FX_BITS);
		iy = (int)(y >> FX_BITS);
		ix = ix < 0 ? 0 : ix >= p->pw ? p->pw - 1 : ix;
		iy = iy < 0 ? 0 : iy >= p->ph ? p->ph - 1 : iy;
		return p->px[(u32)iy * (u32)p->pw + (u32)ix];
	}
	x -= FX1 / 2;
	y -= FX1 / 2;
	if (x < 0) x = 0;
	if (y < 0) y = 0;
	if (x > FXI(p->pw - 1)) x = FXI(p->pw - 1);
	if (y > FXI(p->ph - 1)) y = FXI(p->ph - 1);
	ix = (int)(x >> FX_BITS);
	iy = (int)(y >> FX_BITS);
	u = (int)(x >> (FX_BITS - 8)) & 255;
	v = (int)(y >> (FX_BITS - 8)) & 255;
	return blend4(p->px + (u32)iy * (u32)p->pw + ix,
		      p->px + (u32)(iy + (iy < p->ph - 1)) * (u32)p->pw + ix,
		      ix < p->pw - 1, (u32)u, (u32)v);
}

int vec_fill(struct vcanvas *cv, struct vclip *clip, struct vpath *p,
	     int evenodd, const struct vpaint *t)
{
	struct scan s;
	u8 *cov;
	int from, to, x;
	u32 solid = 255u << 24 | (t->rgb & 0xffffff);

	if (!clip || t->alpha <= 0 || clip->x0 >= clip->x1)
		return 0;
	if (!scan_open(&s, p, evenodd, clip->x0, clip->y0, clip->x1,
		       clip->y1))
		return 0;
	cov = kmalloc((u32)(s.x1 - s.x0) + 1);
	if (!cov) {
		scan_close(&s);
		return 0;
	}
	while (scan_row(&s, cov, &from, &to)) {
		int y = s.y - 1;
		u32 *d = cv->px + (u32)y * (u32)cv->w + s.x0;
		const u8 *m = clip->mask ? clip->mask + (u32)(y - clip->y0) *
			      (u32)clip->w + (s.x0 - clip->x0) : NULL;
		fx gx = 0, gy = 0, sx = 0, sy = 0;

		if (from >= to)
			continue;
		if (t->kind != VK_SOLID) {
			vm_pt(&t->inv, FXI(s.x0 + from) + FX1 / 2,
			      FXI(y) + FX1 / 2, &gx, &gy);
			sx = t->inv.a;
			sy = t->inv.b;
		}
		for (x = from; x < to; x++, gx += sx, gy += sy) {
			u32 a = cov[x], c = solid;

			if (m)
				a = (a * m[x] + 127) / 255;
			if (!a)
				continue;
			if (t->kind == VK_LINEAR) {
				if (!shade_at(t, fx_clamp(gx), &c))
					continue;
			} else if (t->kind == VK_RADIAL) {
				if (!round_at(t, fx_clamp(gx), fx_clamp(gy),
					      &c))
					continue;
			} else if (t->kind == VK_IMAGE) {
				c = pixel_at(t, fx_clamp(gx), fx_clamp(gy));
			}
			if (t->alpha < 255)
				a = (a * (u32)t->alpha + 127) / 255;
			over(&d[x], a == 255 ? c : scale8(c, a), t->blend);
		}
	}
	kfree(cov);
	scan_close(&s);
	return 1;
}

/* How much of each pixel in a box a shape covers. */
int vec_cover(struct vpath *p, u8 *out, int x0, int y0, int w, int h)
{
	struct scan s;
	int from, to;
	u8 *row;

	memset(out, 0, (u32)w * (u32)h);
	if (!scan_open(&s, p, 0, x0, y0, x0 + w, y0 + h))
		return 0;
	row = kmalloc((u32)(s.x1 - s.x0) + 1);
	while (row && scan_row(&s, row, &from, &to))
		if (from < to)
			memcpy(out + (u32)(s.y - 1 - y0) * (u32)w +
			       (s.x0 - x0) + from, row + from,
			       (u32)(to - from));
	kfree(row);
	scan_close(&s);
	return row != NULL;
}

/* Paint through one of those. */
void vec_mask(struct vcanvas *cv, const struct vclip *c, const u8 *m, int x0,
	      int y0, int w, int h, u32 rgb, int alpha, int blend)
{
	u32 solid = 255u << 24 | (rgb & 0xffffff);
	int x, y, xa = x0 > c->x0 ? x0 : c->x0, ya = y0 > c->y0 ? y0 : c->y0;
	int xb = x0 + w < c->x1 ? x0 + w : c->x1;
	int yb = y0 + h < c->y1 ? y0 + h : c->y1;

	for (y = ya; y < yb; y++) {
		u32 *d = cv->px + (u32)y * (u32)cv->w;
		const u8 *q = m + (u32)(y - y0) * (u32)w - x0;
		const u8 *k = c->mask ? c->mask + (u32)(y - c->y0) *
			      (u32)c->w - c->x0 : NULL;

		for (x = xa; x < xb; x++) {
			u32 a = q[x];

			if (!a)
				continue;
			if (k)
				a = (a * k[x] + 127) / 255;
			if (alpha < 255)
				a = (a * (u32)alpha + 127) / 255;
			over(&d[x], a == 255 ? solid : scale8(solid, a),
			     blend);
		}
	}
}

/* A whole other canvas, of the same size, on top of this one. */
void vec_layer(struct vcanvas *cv, const struct vclip *c, const u32 *px,
	       int alpha, int blend)
{
	int x, y;

	for (y = c->y0; y < c->y1; y++) {
		u32 *d = cv->px + (u32)y * (u32)cv->w;
		const u32 *s = px + (u32)y * (u32)cv->w;
		const u8 *k = c->mask ? c->mask + (u32)(y - c->y0) *
			      (u32)c->w - c->x0 : NULL;

		vec_work += 1 + ((u32)(c->x1 - c->x0) >> 5);
		if (work_beat())
			break;
		for (x = c->x0; x < c->x1; x++) {
			u32 a = (u32)alpha;

			if (!s[x])
				continue;
			if (k)
				a = (a * k[x] + 127) / 255;
			if (a)
				over(&d[x], a == 255 ? s[x] :
				     scale8(s[x], a), blend);
		}
	}
}

/* Both at once; neither is let go of. */
struct vclip *vc_both(const struct vclip *a, const struct vclip *b)
{
	struct vclip *n = kcalloc(1, sizeof(*n));
	int x, y;

	if (!n)
		return NULL;
	n->refs = 1;
	n->x0 = a->x0 > b->x0 ? a->x0 : b->x0;
	n->y0 = a->y0 > b->y0 ? a->y0 : b->y0;
	n->x1 = a->x1 < b->x1 ? a->x1 : b->x1;
	n->y1 = a->y1 < b->y1 ? a->y1 : b->y1;
	if (n->x0 >= n->x1 || n->y0 >= n->y1) {
		n->x1 = n->x0;
		n->y1 = n->y0;
		return n;
	}
	if (!a->mask && !b->mask)
		return n;
	n->w = n->x1 - n->x0;
	n->bytes = (u32)n->w * (u32)(n->y1 - n->y0);
	n->mask = big_alloc(n->bytes);
	vec_work += n->bytes >> 5;
	for (y = n->y0; n->mask && y < n->y1; y++) {
		const u8 *p = a->mask ? a->mask + (u32)(y - a->y0) *
			      (u32)a->w - a->x0 : NULL;
		const u8 *q = b->mask ? b->mask + (u32)(y - b->y0) *
			      (u32)b->w - b->x0 : NULL;
		u8 *d = n->mask + (u32)(y - n->y0) * (u32)n->w - n->x0;

		for (x = n->x0; x < n->x1; x++)
			d[x] = p && q ? (u8)((p[x] * q[x] + 127) / 255) :
			       p ? p[x] : q[x];
	}
	return n;
}

void vec_image(struct vcanvas *cv, struct vclip *clip, const struct vmat *m,
	       const u32 *px, int pw, int ph, int alpha, int blend, int hard)
{
	struct vpaint t;
	struct vpath p;
	struct vmat at_px = { FX1 / pw, 0, 0, FX1 / ph, 0, 0 }, all = *m;
	fx *w = NULL, *h = NULL, *e = NULL, *f = NULL;

	/* Pictures that stand straight are often one of several strips, so
	 * they are given whole pixels and no soft edge to see between. */
	if (!m->b && !m->c) {
		w = &all.a; h = &all.d;
	} else if (!m->a && !m->d) {
		w = &all.c; h = &all.b;
	}
	if (w) {
		fx lo, hi, *v[2], *o[2];
		int i;

		e = &all.e; f = &all.f;
		v[0] = w; v[1] = h; o[0] = e; o[1] = f;
		for (i = 0; i < 2; i++) {
			lo = *v[i] < 0 ? *o[i] + *v[i] : *o[i];
			hi = *v[i] < 0 ? *o[i] : *o[i] + *v[i];
			lo = (lo + FX1 / 8) & ~(FX1 - 1);
			hi = (hi + FX1 - FX1 / 8) & ~(FX1 - 1);
			if (hi <= lo)
				hi = lo + FX1;
			*o[i] = *v[i] < 0 ? hi : lo;
			*v[i] = *v[i] < 0 ? lo - hi : hi - lo;
		}
	}
	memset(&t, 0, sizeof(t));
	t.kind = VK_IMAGE;
	t.alpha = alpha;
	t.blend = blend;
	t.px = px;
	t.pw = pw;
	t.ph = ph;
	t.hard = hard;
	if (pw < 1 || ph < 1)
		return;
	/* The other way: from a pixel here to one there. */
	if (!vm_inv(&all, &t.inv))
		return;
	at_px.a = FXI(pw);
	at_px.d = FXI(ph);
	t.inv = vm_mul(&t.inv, &at_px);
	vp_init(&p);
	vp_rect(&p, &all, 0, 0, FX1, FX1);
	vec_fill(cv, clip, &p, 0, &t);
	vp_free(&p);
}
