/* Orvix OS - liquid glass
 *
 * A piece of glass with a rounded edge, lying on whatever has been painted
 * already: it bends what is behind it, splits the colours a little where it
 * bends the most, and catches the light along its rim.
 *
 * This is the shader of liquid-glass-webgpu, which runs on a graphics card,
 * worked out here by the processor and without fractions:
 *
 *   https://github.com/arya3d/liquid-glass-webgpu
 *
 *   MIT License. Copyright (c) 2026 arya3d
 *
 *   Permission is hereby granted, free of charge, to any person obtaining a
 *   copy of this software and associated documentation files (the
 *   "Software"), to deal in the Software without restriction, including
 *   without limitation the rights to use, copy, modify, merge, publish,
 *   distribute, sublicense, and/or sell copies of the Software, and to
 *   permit persons to whom the Software is furnished to do so, subject to
 *   the following conditions:
 *
 *   The above copyright notice and this permission notice shall be included
 *   in all copies or substantial portions of the Software.
 *
 *   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 *   OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 *   MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 *   IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 *   CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 *   TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 *   SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * What is the same: the distance to a rounded edge decides everything; the
 * height of the glass is the fourth root of how far in a point is; the page
 * is looked up at position * sin(height * 90 degrees), for red and for blue
 * at a slightly different height; Schlick's Fresnel, a rim that goes with
 * the third power of how far the glass is turned away, and a highlight from
 * the same lamp, up and to the right.
 *
 * What is not: `position` counts from the nearest point of the middle line
 * and not from the middle. The shader draws a pill two and a half times as
 * wide as it is high; a dock is twenty times as wide, and would show at its
 * ends what is half a screen away. And the glass is turned away for real at
 * the rim, so that the light has something to do at the size of a button.
 *
 * All of that depends on nothing but the distance, so it is worked out once
 * for each quarter of a pixel and kept.
 */
#include "glass.h"
#include "vec.h"

#define LAMP_X  0x84			/* (0.3, -0.5) made one long, */
#define LAMP_Y  (-0xdb)			/* in 256ths */
#define STEPS   (4 * 128)		/* quarter pixels: a radius of 128 */

struct lens {
	int  r;				/* 0: not made yet */
	u16  shift[3][STEPS + 1];	/* red, green, blue: 256ths of a pixel
					 * towards the middle */
	u8   deep[STEPS + 1];		/* 0 at the rim, 255 where it is flat */
	u8   ring[STEPS + 1];		/* light that is there all round */
	u8   lamp[STEPS + 1];		/* and what is the lamp's */
	u8   dark[STEPS + 1];
};

static struct lens lenses[4];		/* the last few radii */

static fx fx_cube(fx a) { return fx_mul(fx_mul(a, a), a); }

static u8 byte(fx a)
{
	return a <= 0 ? 0 : a >= FX1 ? 255 : (u8)(a * 255 >> FX_BITS);
}

static const struct lens *lens_of(int r)
{
	static const int bends[3] = { 98, 100, 102 };	/* hundredths */
	static int next;
	struct lens *l;
	int i, c;

	for (i = 0; i < 4; i++)
		if (lenses[i].r == r)
			return &lenses[i];
	l = &lenses[next++ & 3];
	l->r = r;
	for (i = 0; i <= r * 4; i++) {
		/* The glass is flat from three quarters of the way in. */
		fx in = fx_div(FXI(i) / 4, FXI(r * 3) / 4), high, face, away;
		fx line, s, co;

		if (in > FX1)
			in = FX1;
		high = fx_sqrt(fx_sqrt(in));
		for (c = 0; c < 3; c++) {
			fx turn = high * 90 * bends[c] / 100;

			if (turn > FXI(90) || in == FX1)
				turn = FXI(90);
			fx_sincos(turn, &s, &co);
			l->shift[c][i] = (u16)((FXI(r * 4 - i) / 4 >> 12) *
					       ((FX1 - s) >> 4) >> 16);
		}
		l->deep[i] = byte(fx_mul(in, FXI(2) - in));

		/* How far it faces us: a quarter of a circle, over the outer
		 * third. */
		in = fx_div(FXI(i) / 4, FXI(r) / 3 + FX1);
		if (in > FX1)
			in = FX1;
		face = fx_sqrt(FX1 - fx_mul(FX1 - in, FX1 - in));
		away = FX1 - face;
		/* A line a pixel or so wide, and Schlick: 0.04 + 0.96 x^5. */
		line = FX1 - fx_div(FXI(i) / 4, FX1 + FXI(r) / 40);
		if (line < 0)
			line = 0;
		l->ring[i] = byte(fx_mul(fx_cube(away), fx_mul(away, away)) *
				  35 / 100 + line * 25 / 100);
		l->lamp[i] = byte(fx_cube(away) * 45 / 100 + line * 55 / 100);
		in = fx_div(FXI(i) / 4, FXI(r) / 2 + FX1);
		l->dark[i] = in >= FX1 ? 0 : byte(fx_mul(FX1 - in, FX1 - in));
	}
	return l;
}

/* ------------------------------------------------------------------ *
 * Colours
 * ------------------------------------------------------------------ */
static inline u32 mix(u32 a, u32 b, u32 t)	/* t 256ths of the way to b */
{
	u32 k = 256 - t;

	return (((a & 0xff00ff) * k + (b & 0xff00ff) * t + 0x800080) >> 8
		& 0xff00ff) |
	       (((a & 0x00ff00) * k + (b & 0x00ff00) * t + 0x008000) >> 8
		& 0x00ff00);
}

static inline int of256(int a) { return a + (a >> 7); }

/* What was painted under the glass: a copy. */
struct under {
	u32 *px;
	int  w, h;
};

/* One of the three colours at u, v: 256ths of a pixel from the corner. */
static inline u32 look(const struct under *b, int u, int v, int k)
{
	const u32 *a, *c;
	int x = u >> 8, y = v >> 8;
	u32 fx = (u32)u & 255, fy = (u32)v & 255, t, n;

	if (x < 0) x = 0, fx = 0;
	if (y < 0) y = 0, fy = 0;
	if (x >= b->w - 1) x = b->w - 1, fx = 0;
	if (y >= b->h - 1) y = b->h - 1, fy = 0;
	a = b->px + y * b->w + x;
	c = fy ? a + b->w : a;
	t = (a[0] >> k & 255) << 8;
	n = (c[0] >> k & 255) << 8;
	if (fx) {
		t += ((a[1] >> k & 255) - (a[0] >> k & 255)) * fx;
		n += ((c[1] >> k & 255) - (c[0] >> k & 255)) * fx;
	}
	return ((t * (256 - fy) + n * fy) >> 16) << k;
}

/* A row of it, each colour from its own height. */
static void look_row(const struct under *b, const int v[3], int x0, int x1,
		     u32 *out)
{
	const u32 *a[3], *c[3];
	u32 f[3];
	int i, k;

	for (k = 0; k < 3; k++) {
		int y = v[k] >> 8;

		f[k] = (u32)v[k] & 255;
		if (y < 0) y = 0, f[k] = 0;
		if (y >= b->h - 1) y = b->h - 1, f[k] = 0;
		a[k] = b->px + y * b->w;
		c[k] = f[k] ? a[k] + b->w : a[k];
	}
	for (i = x0; i < x1; i++) {
		u32 red = (a[0][i] >> 16 & 255) * (256 - f[0]) +
			  (c[0][i] >> 16 & 255) * f[0];
		u32 green = (a[1][i] >> 8 & 255) * (256 - f[1]) +
			    (c[1][i] >> 8 & 255) * f[1];
		u32 blue = (a[2][i] & 255) * (256 - f[2]) +
			   (c[2][i] & 255) * f[2];

		out[i] = (red & 0xff00) << 8 | (green & 0xff00) | blue >> 8;
	}
}

/* A copy of what is behind the glass. */
static void take(struct under *b, const u32 *px, int stride,
		 const struct rect *see, int x, int y)
{
	int i, yy, y1 = see->y + see->h - 1;
	int from = x < see->x ? see->x : x, to = see->x + see->w;

	if (to > x + b->w)
		to = x + b->w;
	for (yy = 0; yy < b->h; yy++) {
		int sy = y + yy;
		u32 *d = b->px + yy * b->w;

		sy = sy < see->y ? see->y : sy > y1 ? y1 : sy;
		memcpy(d + from - x, px + sy * stride + from,
		       (size_t)(to - from) * 4);
		for (i = 0; i < from - x; i++)
			d[i] = d[from - x];
		for (i = to - x; i < b->w; i++)
			d[i] = d[to - x - 1];
	}
}

/* The glass itself, over what came through it. `i` is how far in, `lit` how
 * far this part of the rim is turned to the lamp, of 256. */
static inline u32 glaze(u32 c, const struct lens *l, int i, int lit,
			const struct glass *g)
{
	/* The dye can be thinner at the rim, where the bending is. */
	u32 dye = g->edge + (((int)g->dye - g->edge) * of256(l->deep[i]) >> 8);
	u32 light = l->ring[i] + ((u32)l->lamp[i] * (u32)lit >> 8);
	u32 dark = (u32)l->dark[i] * g->shade >> 8;

	c = mix(c, g->tint, (u32)of256((int)dye));
	if (dark)
		c = mix(c, 0, (u32)of256((int)dark));
	light = light * g->shine >> 8;
	if (light)
		c = mix(c, 0xffffff,
			(u32)of256(light > 255 ? 255 : (int)light));
	return c;
}

static int toward(int nx, int ny)	/* the lamp; a unit is 256 */
{
	int t = (nx * LAMP_X + ny * LAMP_Y) >> 8;

	/* The far side gets what has gone through the glass. */
	return t > 0 ? (t * t >> 8) : (t * t >> 9);
}

static u32 *room;			/* kept: it is wanted again at once */
static u32 room_n;

void glass_paint(u32 *px, int stride, const struct rect *see, int x, int y,
		 int w, int h, int r, const struct glass *g)
{
	const struct lens *l;
	struct under b;
	u32 need, *line;
	int x0, y0, x1, y1, xx, yy, k;

	if (r * 2 > w) r = w / 2;
	if (r * 2 > h) r = h / 2;
	if (r > STEPS / 4) r = STEPS / 4;
	x0 = x > see->x ? x : see->x;
	y0 = y > see->y ? y : see->y;
	x1 = x + w < see->x + see->w ? x + w : see->x + see->w;
	y1 = y + h < see->y + see->h ? y + h : see->y + see->h;
	if (r < 1 || x0 >= x1 || y0 >= y1)
		return;

	b.w = w;
	b.h = h;
	need = (u32)(w * h + w) * 4;
	if (need > room_n) {
		if (room)
			big_free(room, room_n);
		room = big_alloc(need);
		room_n = room ? need : 0;
		if (!room)
			return;
	}
	b.px = room;
	line = room + w * h;
	l = lens_of(r);
	take(&b, px, stride, see, x, y);

	for (yy = y0; yy < y1; yy++) {
		int py = yy - y, up = py < r;
		/* Half pixels from the middle line, 0 if beside it. */
		int ey = up ? r * 2 - py * 2 - 1 :
			 py >= h - r ? (py - h + r) * 2 + 1 : 0;
		u32 *d = px + yy * stride;
		int m0 = x + r, m1 = x + w - r;		/* the straight part */
		int len = r * 16;

		for (xx = x0; xx < x1; xx++) {
			int p = xx - x, left = p < r;
			int ex = left ? r * 2 - p * 2 - 1 :
				 p >= w - r ? (p - w + r) * 2 + 1 : 0;
			int in, i, nx, ny, sx = left ? 1 : -1;
			int sy = up ? 1 : -1, cover = 256;
			u32 c;

			if (xx >= m0 && xx < m1) {
				xx = m1 - 1;	/* below, a row at a time */
				continue;
			}
			if (ey) {
				int n = (ex * ex + ey * ey) << 8;

				/* The root of it, from the one next door:
				 * they are 16 apart at most. */
				if (xx == x0 || xx == m1)
					len = (int)isqrt64((u32)n) + 1;
				len = (len + n / len) >> 1;
				len = (len + n / len) >> 1;
				if (len < 1) len = 1;
				in = (4096 << 8) / len;
				nx = ex * in >> 8;
				ny = ey * in >> 8;
			} else {
				len = ex * 16;
				nx = 256;
				ny = 0;
			}
			in = r * 32 - len;	/* 32nds, from the edge */
			if (in <= -16)
				continue;
			if (in < 16)
				cover = (in + 16) * 8;
			i = in < 0 ? 0 : (in + 4) >> 3;
			if (l->deep[i] == 255) {
				c = b.px[py * w + p];
			} else {
				for (c = 0, k = 0; k < 3; k++) {
					int t = l->shift[k][i];

					c |= look(&b, p * 256 +
						  sx * (t * nx >> 8),
						  py * 256 +
						  sy * (t * ny >> 8),
						  16 - k * 8);
				}
			}
			c = glaze(c, l, i, toward(-sx * nx, -sy * ny), g);
			d[xx] = cover == 256 ? c : mix(d[xx], c, (u32)cover);
		}

		/* Between the round ends nothing changes along a row. */
		if (m0 < x0) m0 = x0;
		if (m1 > x1) m1 = x1;
		if (m0 < m1) {
			int i = ey ? (r * 2 - ey) * 2 : r * 4;
			int lit = ey ? toward(0, up ? -256 : 256) : 0;
			u32 black = glaze(0, l, i, lit, g);
			u32 part = (u32)of256((int)((glaze(0xff00, l, i, lit, g)
				   >> 8 & 255) - (black >> 8 & 255)));
			u32 rb = ((black & 0xff00ff) << 8) + 0x800080;
			u32 gr = (black & 0xff00) + 0x80;
			int v[3];

			/* All that glaze() does to a colour is to take so
			 * much of it, `part`, and to add a colour, `black`:
			 * the same all along the row. */
			for (k = 0; k < 3; k++) {
				int by = ey ? l->shift[k][i] : 0;

				v[k] = py * 256 + (up ? by : -by);
			}
			m0 -= x;
			m1 -= x;
			look_row(&b, v, m0, m1, line);
			for (xx = m0; xx < m1; xx++) {
				u32 c = line[xx];

				line[xx] = (((c & 0xff00ff) * part + rb) >> 8 &
					    0xff00ff) |
					   (((c >> 8 & 0xff) * part + gr) &
					    0xff00);
			}
			memcpy(d + x + m0, line + m0, (size_t)(m1 - m0) * 4);
		}
	}
}
