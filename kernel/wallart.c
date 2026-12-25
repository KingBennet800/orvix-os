/* Orvix OS - the wallpapers
 *
 * None of them is a picture file. Each is worked out for the size of the
 * display, as one byte a pixel that says how brightly lit it is; wall.c
 * colours that in the accent. The same code at the size of a stamp makes
 * the previews in Settings.
 *
 * No floating point: the kernel is built without it. What a pixel comes to
 * is kept in sixteenths until the last moment, and then dithered: the dark
 * end of the colours has few steps in it, and would show them.
 */
#include "gui.h"

/* Sine of a/65536 of a turn, as -4096..4096: a parabola, corrected. */
static int wave(u32 a)
{
	int x = (int)(a & 0xffff), s = 1, y;

	if (x >= 32768) {
		x -= 32768;
		s = -1;
	}
	y = ((x >> 3) * ((32768 - x) >> 3)) >> 10;
	y = (y * 794 + ((y * y) >> 12) * 230) >> 10;
	return s * y;
}

static u8 dithered(int v, int x, int y)
{
	static const u8 bayer[4][4] = {
		{ 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 }
	};

	v = (v + bayer[y & 3][x & 3]) >> 4;
	return (u8)(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* ------------------------------------------------------------------ *
 * Noise: random heights on a grid, joined smoothly
 * ------------------------------------------------------------------ */
static u32 scramble(u32 x, u32 y)
{
	u32 h = x * 0x9e3779b1u ^ y * 0x85ebca77u;

	h = (h ^ h >> 15) * 0x2c1b3c6du;
	h = (h ^ h >> 12) * 0x297a2d39u;
	return h ^ h >> 15;
}

/* 0..1024 to 0..1024, level at both ends. */
static int ease(int t)
{
	return ((t * t) >> 10) * (3072 - 2 * t) >> 10;
}

/* The same in 32768ths, for where 1024 steps can be seen as steps. */
static int finer(int at, int of)
{
	u32 t = (u32)at * 32767 / (u32)of;

	return (int)((t * t >> 15) * (98304 - 2 * t) >> 15);
}

/* 0..4096, at x/1024 of the way along row y of the grid. */
static int noise1(u32 x, u32 y)
{
	int a = (int)(scramble(x >> 10, y) & 4095);
	int b = (int)(scramble((x >> 10) + 1, y) & 4095);

	return a + ((b - a) * ease((int)(x & 1023)) >> 10);
}

/* A row of it at a time: across is one multiplication a pixel. */
struct field {
	int  cell, across;		/* pixels to a square; squares */
	u32  seed;
	short *at;			/* how far into its square each x is */
	int  *knot;
};

static int field_open(struct field *f, int cell, int w, u32 seed)
{
	int x;

	f->cell = cell < 1 ? 1 : cell;
	f->across = w / f->cell + 2;
	f->seed = seed;
	f->at = kmalloc((u32)w * sizeof(short));
	f->knot = kmalloc((u32)f->across * sizeof(int));
	if (!f->at || !f->knot)
		return 0;
	for (x = 0; x < w; x++)
		f->at[x] = (short)finer(x % f->cell, f->cell);
	return 1;
}

static void field_close(struct field *f)
{
	kfree(f->at);
	kfree(f->knot);
}

/* Adds much/1024 of 0..65536 to each of a row of numbers. */
static void field_row(struct field *f, int y, int w, int much, int *sum)
{
	int i, x, t = finer(y % f->cell, f->cell);
	u32 row = (u32)(y / f->cell) + f->seed;

	for (i = 0; i < f->across; i++) {
		int a = (int)(scramble((u32)i, row) & 65535);
		int b = (int)(scramble((u32)i, row + 1) & 65535);

		f->knot[i] = (a + ((b - a) * t >> 15)) * much >> 10;
	}
	for (i = 0, x = 0; x < w; i++) {
		int a = f->knot[i], d = f->knot[i + 1] - a, n;

		for (n = 0; n < f->cell && x < w; n++, x++)
			sum[x] += a + (d * f->at[x] >> 15);
	}
}

/* ------------------------------------------------------------------ *
 * Folds: cloth, lit from above
 * ------------------------------------------------------------------ */
#define FOLDS 7

/* Heights in thousandths of the screen's, along the left edge and then
 * how far the crest climbs by the right one; two waves on top of that,
 * each a size, a frequency and a phase in 65536ths of a turn; and the
 * light: what the cloth has everywhere, and what its crest catches. */
struct fold {
	short y, rise, a1, a2;
	u16   f1, p1, f2, p2;
	u8    base, rim;
	u16   glow;
};

static const struct fold folds[FOLDS] = {
	{  420, 560, 70, 24, 34000,  6000, 24464, 20000, 10,  60, 22000 },
	{  600, 600, 84, 26, 36000, 12000, 14464,  4000, 14, 104, 30000 },
	{  735, 560, 90, 22, 38000, 17000, 20464, 30000, 12, 150, 36000 },
	{  850, 500, 88, 26, 40000, 23000, 10464, 12000, 16, 232, 40000 },
	{  950, 430, 84, 20, 42000, 29000, 24464, 44000, 10, 128, 46000 },
	{ 1040, 350, 76, 22, 44000, 36000, 18464, 26000, 12,  84, 52000 },
	{ 1120, 260, 66, 18, 46000, 43000, 26464, 10000,  7,  50, 58000 },
};

static int make_folds(u8 *p, int w, int h)
{
	int *crest;			/* in 1/256 of a pixel */
	u8  *rim;
	u8   fall[1024];
	u32  depth;
	int  x, y, k, i;

	crest = kmalloc((u32)(w * FOLDS) * sizeof(*crest));
	rim   = kmalloc((u32)(w * FOLDS));
	if (!crest || !rim) {
		kfree(crest);
		kfree(rim);
		return 0;
	}

	for (k = 0; k < FOLDS; k++) {
		const struct fold *f = &folds[k];

		for (x = 0; x < w; x++) {
			u32 t = (u32)x * 65535 / (u32)w;
			int v = f->y * 1024 - f->rise * (int)(t >> 6)
			      + f->a1 * wave((t * f->f1 >> 16) + f->p1) / 4
			      + f->a2 * wave((t * f->f2 >> 16) + f->p2) / 4;
			int l = 560 + 116 * wave((t * 53760u >> 16) + f->glow)
				      / 1024;

			crest[k * w + x] = v / 125 * h / 32;
			rim[k * w + x] = (u8)(f->rim * l / 1024);
		}
	}

	/* How the light dies away below a crest. */
	for (i = 0; i < 1024; i++) {
		int n = 1024 - i;

		fall[i] = (u8)(((n * n) >> 10) * n / 1024 * 255 / 1024);
	}
	depth = 1024u * 65536u / (u32)(h * 87);	/* over a third of the height */

	for (y = 0; y < h; y++) {
		int py = y * 256;
		int sky = 6 * 16 + (h - y) * 160 / h;

		for (x = 0; x < w; x++) {
			int v[2], n, cov = 256;

			for (k = FOLDS - 1; k >= 0; k--)
				if (py + 256 > crest[k * w + x])
					break;
			if (k >= 0 && py < crest[k * w + x])
				cov = py + 256 - crest[k * w + x];

			/* This fold, and at its edge the one behind it. */
			for (n = 0; n < (cov < 256 ? 2 : 1); n++) {
				int d;

				if (k - n < 0) {
					v[n] = sky;
					continue;
				}
				d = py - crest[(k - n) * w + x];
				d = d < 0 ? 0 : (int)(((u32)d * depth) >> 16);
				v[n] = folds[k - n].base * 16;
				if (d < 1024)
					v[n] += rim[(k - n) * w + x] * fall[d]
						>> 4;
			}
			*p++ = dithered(cov < 256 ? (v[0] * cov + v[1] *
						     (256 - cov)) >> 8 : v[0],
					x, y);
		}
	}

	kfree(crest);
	kfree(rim);
	return 1;
}

/* ------------------------------------------------------------------ *
 * Peaks: one range behind another, and the sun going down
 * ------------------------------------------------------------------ */
#define PEAKS 6

static int make_peaks(u8 *p, int w, int h)
{
	/* Where each range is, how high it goes, how long its slopes are,
	 * and what it is at the top and in the mist below; in thousandths
	 * of the height, and 0..255. */
	static const struct { short y, up, run; u8 top, mist; } r[PEAKS] = {
		{ 500, 120, 420, 112, 150 },
		{ 590, 170, 520,  84, 124 },
		{ 690, 190, 460,  58,  98 },
		{ 790, 180, 560,  34,  70 },
		{ 890, 170, 420,  15,  40 },
		{ 990, 130, 520,   3,  12 },
	};
	int *crest = kmalloc((u32)(w * PEAKS) * sizeof(*crest));
	int sx = w * 66 / 100, sy = h * 37 / 100, sr = h * 78 / 1000;
	int reach = h * 62 / 100;	/* of the glow round the sun */
	int x, y, k;

	if (!crest)
		return 0;
	for (k = 0; k < PEAKS; k++)
		for (x = 0; x < w; x++) {
			int run = h * r[k].run / 1000 + 1, o, v = 0, much = 512;
			u32 at = (u32)x * 1024 / (u32)run + (u32)k * 7000 + 300;

			for (o = 0; o < 6; o++, at *= 2, much /= 2) {
				int n = noise1(at, (u32)(k * 8 + o)) - 2048;

				/* Sharp at the top, as mountains are. */
				if (o < 3)
					n = 2048 - (n < 0 ? -n : n) * 2;
				v += n * much / 512;
			}
			crest[k * w + x] = h * r[k].y / 1000 * 256 -
				v * (h * r[k].up / 1000) / 16;
		}

	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++) {
			int dx = x - sx, dy = y - sy, v[2], n, cov = 256;
			int py = y * 256, sky;

			for (k = PEAKS - 1; k >= 0; k--)
				if (py + 256 > crest[k * w + x])
					break;
			if (k >= 0 && py < crest[k * w + x])
				cov = py + 256 - crest[k * w + x];
			for (n = 0; n < (cov < 256 ? 2 : 1); n++) {
				int d;

				if (k - n >= 0) {
					d = (py - crest[(k - n) * w + x]) / h;
					d = d < 0 ? 0 : d > 72 ? 72 : d;
					v[n] = (r[k - n].top * (72 - d) +
						r[k - n].mist * d) * 16 / 72;
					continue;
				}
				sky = 700 + y * 3400 / h;
				if (dx < reach && dx > -reach && dy < reach) {
					int q = (dx * dx + dy * dy) /
						(reach * reach / 1024 + 1);

					if (q < 1024) {
						q = 1024 - q;
						q = q * q >> 10;
						sky += (q * q >> 10) * 1300 >> 10;
					}
					/* and the sun, with a soft edge */
					q = (sr * sr - dx * dx - dy * dy) * 128 /
					    (sr + 1) + 128;
					if (q > 0)
						sky += (4080 - sky) *
						       (q > 256 ? 256 : q) >> 8;
				}
				v[n] = sky;
			}
			*p++ = dithered(cov < 256 ? (v[0] * cov + v[1] *
						     (256 - cov)) >> 8 : v[0],
					x, y);
		}
	kfree(crest);
	return 1;
}

/* ------------------------------------------------------------------ *
 * Contours: the lines of a map
 * ------------------------------------------------------------------ */
static int make_contours(u8 *p, int w, int h)
{
	struct field f[2] = { { 0 } };
	int *a = kmalloc((u32)(w + 1) * sizeof(int));
	int *b = kmalloc((u32)(w + 1) * sizeof(int));
	int ok = a && b, x, y, i;

	/* No bitwise shortcut: both have to be opened to be closed. */
	if (!field_open(&f[0], h * 40 / 100, w + 1, 9))
		ok = 0;
	if (!field_open(&f[1], h * 17 / 100, w + 1, 77))
		ok = 0;
	if (ok) {
		memset(a, 0, (u32)(w + 1) * sizeof(int));
		field_row(&f[0], 0, w + 1, 800, a);
		field_row(&f[1], 0, w + 1, 224, a);
	}
	for (y = 0; ok && y < h; y++) {
		int *t;

		memset(b, 0, (u32)(w + 1) * sizeof(int));
		field_row(&f[0], y + 1, w + 1, 800, b);
		field_row(&f[1], y + 1, w + 1, 224, b);
		for (x = 0; x < w; x++) {
			/* A line every 2048; how near it is in pixels comes
			 * from how steep it is here. */
			int v = a[x], g = a[x + 1] - v, e = b[x] - v, d, l;
			int which = (v + 1024) >> 11, wide = h / 9 + 90;

			g = g < 0 ? -g : g;
			e = e < 0 ? -e : e;
			g = (g > e ? g + e * 3 / 8 : e + g * 3 / 8) + 3;
			d = v - (which << 11);
			d = (d < 0 ? -d : d) * 256 / g;
			l = which & 3 ? wide : wide * 2;
			d = l + 128 - d;
			d = d < 0 ? 0 : d > 256 ? 256 : d;
			l = v >> 4;			/* 0..4096 */
			l = 130 + (l * l >> 12) * 1500 / 4096;
			/* On level ground it would be a smear. */
			if (g < 24000 / h)
				d = d * g / (24000 / h);
			*p++ = dithered(l + d * (which & 3 ? 420 + l / 2 :
						 900 + l) / 256, x, y);
		}
		t = a; a = b; b = t;
	}
	for (i = 0; i < 2; i++)
		field_close(&f[i]);
	kfree(a);
	kfree(b);
	return ok;
}

/* ------------------------------------------------------------------ *
 * Aurora: curtains of light, over hills at night
 * ------------------------------------------------------------------ */
/* A few stars, brighter ones fewer. 0 for nearly every pixel. */
static int star(int x, int y, int h)
{
	int cell = h / 28 + 3, cx = x / cell, cy = y / cell, dx, dy, r;
	u32 s = scramble((u32)cx, (u32)cy + 4000);

	if (s % 5)
		return 0;
	r = h / 700 + 1;
	dx = x - cx * cell - r - (int)((s >> 8) % (u32)(cell - r * 2));
	dy = y - cy * cell - r - (int)((s >> 16) % (u32)(cell - r * 2));
	if (dx * dx + dy * dy >= r * r)
		return 0;
	return 500 + (int)(s >> 24) * (s >> 24 > 200 ? 13 : 5);
}

#define VEILS 3

static int make_aurora(u8 *p, int w, int h)
{
	static const struct { short y, a1, a2, tall; u16 f1, p1, f2, p2; short lit; }
	veil[VEILS] = {
		{ 400, 120, 26, 340, 30000, 60000, 30000, 21000, 1100 },
		{ 560, 170, 34, 520, 26000, 22000, 24000, 48000, 2900 },
		{ 730, 110, 22, 420, 34000, 43000, 34000,  9000, 1500 },
	};
	int *foot = kmalloc((u32)(w * (VEILS + 1)) * sizeof(int));
	short *lit = kmalloc((u32)(w * VEILS) * sizeof(short));
	short up[1025];
	int x, y, k;

	if (!foot || !lit) {
		kfree(foot);
		kfree(lit);
		return 0;
	}
	for (k = 0; k <= 1024; k++) {		/* up from the foot */
		int n = 1024 - k;

		up[k] = (short)((n * n >> 10) * n >> 10);
		if (k < 110)			/* which is soft too */
			up[k] = (short)(up[k] * ease(k * 1024 / 110) >> 10);
	}
	for (x = 0; x < w; x++) {
		u32 t = (u32)x * 65535 / (u32)w;

		for (k = 0; k < VEILS; k++) {
			int run = h * 9 / 1000 + 1, v;
			u32 at = (u32)x * 1024 / (u32)run;

			foot[k * w + x] = (veil[k].y * 4 +
				veil[k].a1 * wave((t * veil[k].f1 >> 15) +
						  veil[k].p1) / 1024 +
				veil[k].a2 * wave((t * veil[k].f2 >> 14) +
						  veil[k].p2) / 1024) * h / 4000;
			/* Rays, and long stretches with more and less. */
			v = noise1(at / 2, 60 + (u32)k) / 4 +
			    noise1(at / 9, 70 + (u32)k) / 3 +
			    noise1(at / 60, 80 + (u32)k) * 5 / 12;
			v = v * v >> 12;
			lit[k * w + x] = (short)(v * veil[k].lit >> 11);
		}
		k = h * 60 / 100 + 1;
		foot[VEILS * w + x] = h * 90 / 100 -
			(noise1((u32)x * 1024 / (u32)k + 5000, 90) - 2048) * h /
			22000 - noise1((u32)x * 9000 / (u32)k, 91) * h / 90000;
	}
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++) {
			int v = 50 + y * 330 / h, over = y - foot[VEILS * w + x];

			for (k = 0; k < VEILS; k++) {
				int d = foot[k * w + x] - y;

				if (d < 0)
					continue;
				d = d * 1024 / (h * veil[k].tall / 1000);
				if (d <= 1024)
					v += lit[k * w + x] * up[d] >> 10;
			}
			if (v < 900)
				v += star(x, y, h) * (900 - v) / 900;
			if (over >= 0)
				v = 12;
			*p++ = dithered(v, x, y);
		}
	kfree(foot);
	kfree(lit);
	return 1;
}

/* ------------------------------------------------------------------ *
 * Orbit: the edge of a world, with the sun about to come round it
 * ------------------------------------------------------------------ */
static int make_orbit(u8 *p, int w, int h)
{
	struct field f[2] = { { 0 } };
	int *sum = kmalloc((u32)w * sizeof(int));
	int R = h * 150 / 100, cx = w * 40 / 100, cy = h * 58 / 100 + R;
	int lx = w * 74 / 100, unit = h > 2600 ? 4 : 8, ok = sum != NULL, x, y;

	if (!field_open(&f[0], h * 11 / 100, w, 300))
		ok = 0;
	if (!field_open(&f[1], h * 5 / 100, w, 340))
		ok = 0;
	for (y = 0; ok && y < h; y++) {
		u32 s = (u32)(R * unit), dy = (u32)((cy - y) * unit);

		memset(sum, 0, (u32)w * sizeof(int));
		field_row(&f[0], y * 3, w, 640, sum);	/* clouds, drawn out */
		field_row(&f[1], y * 3, w, 384, sum);
		for (x = 0; x < w; x++) {
			int dx = (x - cx) * unit, d, v, near, i;
			u32 q = (u32)(dx * dx) + dy * dy;

			/* The root is nearly what it was one pixel ago. */
			for (i = x ? 1 : 12; i; i--)
				s = (s + q / s) / 2;
			d = ((int)s - R * unit) * 256 / unit;	/* off the edge */
			near = x - lx;
			near = 1024 - (near < 0 ? -near : near) * 1024 /
				      (h * 105 / 100);
			near = near < 0 ? 0 : near;
			near = 90 + (near * near >> 10) * 934 / 1024;

			if (d >= 0) {		/* the air, and the dark */
				int a = d / 256 * 1024 / (h * 30 / 100);
				int b = d / (h / 40 + 1);

				v = 50 + star(x, y, h);
				if (a < 1024) {
					a = 1024 - a;
					a = (a * a >> 10) * a >> 10;
					v = v * (1024 - a) / 1024 +
					    (a * 2100 >> 10) * near / 1024;
				}
				if (b < 1024) {
					b = 1024 - b;
					b = (b * b >> 10) * b >> 10;
					v += (b * 3300 >> 10) * near / 1024;
				}
			} else {
				int in = -d / 256 * 1024 / (h * 34 / 100);
				int c = sum[x] >> 6;	/* 0..1024 */

				c = c < 420 ? 0 : (c - 420) * 2;
				v = 46;
				if (in < 1024) {
					in = 1024 - in;
					in = (in * in >> 10) * in >> 10;
					v += (in * (900 + c * 2) >> 10) *
					     near / 1024;
				}
				if (d > -256)		/* the edge itself */
					v += (256 + d) * 6;
			}
			*p++ = dithered(v, x, y);
		}
	}
	field_close(&f[0]);
	field_close(&f[1]);
	kfree(sum);
	return ok;
}

/* ------------------------------------------------------------------ *
 * Bloom: lights out of focus, running into each other
 * ------------------------------------------------------------------ */
#define BLOOMS 7

static int make_bloom(u8 *p, int w, int h)
{
	/* Middle in thousandths of the screen, size in those of its height,
	 * and how much light; some take it away. */
	static const struct { short x, y, r, lit; } b[BLOOMS] = {
		{  120,  160, 900,  1500 }, { 900,   60, 700, 1100 },
		{  660,  800, 900,  2500 }, {   0, 1050, 700,  700 },
		{ 1040,  900, 620, -1500 }, { 440,  420, 560, -900 },
		{  700,  720, 460,  1100 },
	};
	struct field f = { 0 };
	int *sum = kmalloc((u32)w * sizeof(int));
	int ok = sum != NULL, x, y, k;

	if (!field_open(&f, h * 55 / 100, w, 500))
		ok = 0;
	for (y = 0; ok && y < h; y++) {
		memset(sum, 0, (u32)w * sizeof(int));
		field_row(&f, y, w, 1024, sum);
		for (x = 0; x < w; x++) {
			/* Pushed about a little, so that none is a circle. */
			int n = (sum[x] >> 8) - 128, v = 420;
			int px = x + n * h / 1100, py = y - n * h / 1500;

			for (k = 0; k < BLOOMS; k++) {
				int r = h * b[k].r / 1000;
				int dx = px - w * b[k].x / 1000;
				int dy = py - h * b[k].y / 1000, q;

				if (dx >= r || dx <= -r || dy >= r || dy <= -r)
					continue;
				q = (dx * dx + dy * dy) / (r * r / 1024 + 1);
				if (q >= 1024)
					continue;
				q = 1024 - q;
				v += (q * q >> 10) * b[k].lit >> 10;
			}
			*p++ = dithered(v < 90 ? 90 : v, x, y);
		}
	}
	field_close(&f);
	kfree(sum);
	return ok;
}

/* ------------------------------------------------------------------ *
 * Strokes: the three of the mark, and a great many more of them
 * ------------------------------------------------------------------ */
static int make_strokes(u8 *p, int w, int h)
{
	int pitch = h * 13 / 100 + 2, r = pitch * 37 / 100 + 1, x, y;

	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++) {
			/* Along and across, a third of the way up to level. */
			int u = (x * 958 - y * 362) / 1024 + h * 2;
			int v = (x * 362 + y * 958) / 1024 + pitch;
			int lane = v / pitch, c = v % pitch - pitch / 2, k;
			int val = 110 + y * 120 / h, len, at, to = 0, from = 0;
			u32 s = 0;

			/* Which of the ones in this lane it is at. */
			at = -(int)(scramble((u32)lane, 700) % (u32)(h * 2));
			for (k = 0; k < 12; k++) {
				s = scramble((u32)lane, 710 + (u32)k);
				len = pitch + (int)(s % (u32)(h * 9 / 10));
				from = at;
				to = at + len;
				at = to + pitch * 5 / 4;
				if (u < at - r - 2)	/* its round end */
					break;
			}
			/* Its shadow, and then itself. */
			for (k = 1; k >= 0; k--) {
				int e = u < from ? from - u : u > to ? u - to : 0;
				int d = c - (k ? r / 3 : 0), q, lit;

				if (e > r + 1 || d > r + 1 || d < -r - 1)
					continue;
				q = (r * r - e * e - d * d) * 128 / r;
				if (k) {	/* soft */
					q = q / (r / 4 + 1);
					q = q < 0 ? 0 : q > 256 ? 256 : q;
					val -= val * q * 7 / 2560;
					continue;
				}
				q += 128;
				q = q < 0 ? 0 : q > 256 ? 256 : q;
				lit = (int)(s >> 20 & 7);
				lit = lit == 7 ? 2700 : lit > 4 ? 1500 :
				      380 + lit * 170;
				/* Round: from the light down to the shade, and
				 * brighter towards one end. */
				lit = lit * (1240 - d * 420 / r) / 1024;
				lit = lit * (560 + 464 * (u - from + r) /
					     (to - from + r * 2)) / 1024;
				val += (lit - val) * q >> 8;
			}
			*p++ = dithered(val, x, y);
		}
	return 1;
}

int wall_make(int which, u8 *out, int w, int h)
{
	static int (*const make[])(u8 *, int, int) = {
		make_folds, make_peaks, make_contours, make_aurora, make_orbit,
		make_bloom, make_strokes
	};

	if (which < 0 || which >= (int)(sizeof(make) / sizeof(make[0])) ||
	    w < 8 || h < 8)
		return 0;
	return make[which](out, w, h);
}
