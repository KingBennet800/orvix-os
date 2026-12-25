/* Walls, seen from within: one ray for each column. */
#include "kit.h"

#define RW 256
#define RH 160
#define N 25
static u8 m[N][N], seen[N][N], pix[RW * RH];
static u32 pal[256];
static int size = 9, x, y, a, map, won, lamps, level = 1, all, secs, ticks;

static void carve(int r, int c)
{
	static const signed char dr[4] = { -2, 0, 2, 0 }, dc[4] = { 0, 2, 0, -2 };
	u8 o[4];
	int i;

	m[r][c] = 0;
	deck(o, 4);
	for (i = 0; i < 4; i++) {
		int r2 = r + dr[o[i]], c2 = c + dc[o[i]];

		if (r2 > 0 && c2 > 0 && r2 < size && c2 < size && m[r2][c2]) {
			m[(r + r2) / 2][(c + c2) / 2] = 0;
			carve(r2, c2);
		}
	}
}

static void start(void)
{
	int i, k;

	size = MIN(9 + (level - 1) * 2, N);
	memset(m, 1, sizeof(m));
	memset(seen, 0, sizeof(seen));
	for (i = 0; i < size; i++)
		for (k = 0; k < size; k++)
			m[i][k] = (u8)(1 + (i / 3 + k / 3) % 3);
	carve(1, 1);
	for (i = 0; i < size / 2; i++) {	/* a few more ways */
		int r = 1 + rnd(size - 2), c = 1 + rnd(size - 2);

		if ((r + c) & 1)
			m[r][c] = 0;
	}
	m[size - 2][size - 1] = 4;		/* the way out */
	for (all = i = 0; i < size / 2; i++) {
		int r = 1 + rnd(size / 2) * 2, c = 1 + rnd(size / 2) * 2;

		if (r + c > 2 && !m[r][c])
			m[r][c] = 9, all++;
	}
	x = y = 1 * 256 + 128;
	a = m[1][2] ? 256 : 0;
	won = lamps = secs = ticks = 0;
}

static void begin(void)
{
	int i;

	load("level", &level, sizeof(level));
	start();
	for (i = 0; i < 32; i++) {
		pal[i] = mix(0x1a0f14, 0xc87a48, i * 8);
		pal[32 + i] = mix(0x1a0f14, 0xb05a6a, i * 8);
		pal[64 + i] = mix(0x1a0f14, 0x9a8a5a, i * 8);
		pal[96 + i] = mix(0x0a1f14, 0x4fe08a, i * 8);
		pal[128 + i] = mix(0x1a0f14, 0x5a4a4a, i * 6);
		pal[160 + i] = mix(0x1a0f14, 0x6a4a6a, i * 5);
	}
	pal[200] = 0xffe07a, pal[201] = 0xffffff;
}

static void act(int k)
{
	redraw();
	if (k == 'm')
		map = !map;
	if (won && (k == 'n' || k == ' ')) {
		level++;
		save("level", &level, sizeof(level));
		start();
	}
}

static int solid(int px, int py)
{
	int v = m[py >> 8][px >> 8];

	return v && v != 9;
}

static void go(int by)
{
	int nx = x + cs(a) * by / 16384, ny = y + sn(a) * by / 16384, r = 50;

	if (m[y >> 8][(nx + sgn(nx - x) * r) >> 8] == 4) {
		won = 1;
		ox->beep(800, 200);
	}
	if (!solid(nx + sgn(nx - x) * r, y))
		x = nx;
	if (!solid(x, ny + sgn(ny - y) * r))
		y = ny;
	if (m[y >> 8][x >> 8] == 9) {
		m[y >> 8][x >> 8] = 0;
		lamps++;
		ox->beep(1000, 80);
	}
	redraw();
}

static void every(void)
{
	int r, c;

	if (won)
		return;
	if (++ticks % 40 == 0)
		secs++, redraw();
	if (held(OX_LEFT)) a = (a - 14) & 1023, redraw();
	if (held(OX_RIGHT)) a = (a + 14) & 1023, redraw();
	if (held(OX_UP) || held('w')) go(16);
	if (held(OX_DOWN) || held('s')) go(-16);
	for (r = -1; r < 2; r++)
		for (c = -1; c < 2; c++)
			seen[(y >> 8) + r][(x >> 8) + c] = 1;
}

static void view(void)
{
	static int deep[RW];
	int i, k, r, c;

	for (i = 0; i < RW; i++) {
		int off = (i - RW / 2) * 160 / RW, da = a + off,
		    ux = cs(da), uy = sn(da), mapx = x >> 8, mapy = y >> 8,
		    sx = ux < 0 ? -1 : 1, sy = uy < 0 ? -1 : 1, side = 0, v = 0,
		    ddx = ux ? 16384 * 256 / absi(ux) : 1 << 24,
		    ddy = uy ? 16384 * 256 / absi(uy) : 1 << 24, dist, h, tx,
		    fx_ = x & 255, fy_ = y & 255,
		    nx = (ux < 0 ? fx_ : 256 - fx_) * (ddx >> 4) / 16,
		    ny = (uy < 0 ? fy_ : 256 - fy_) * (ddy >> 4) / 16;
		u8 *p = pix + i;

		for (k = 0; k < 60 && !v; k++) {
			if (nx < ny)
				nx += ddx, mapx += sx, side = 0;
			else
				ny += ddy, mapy += sy, side = 1;
			v = m[mapy][mapx];
			if (v == 9)
				v = 0;
		}
		dist = side ? ny - ddy : nx - ddx;
		tx = side ? x + dist * (ux / 64) / 256 : y + dist * (uy / 64) /
							 256;
		tx &= 255;
		dist = MAX(dist * (cs(off) / 64) / 256, 8);
		deep[i] = dist;
		h = MIN(RH * 256 / dist, 4000);
		for (k = 0; k < RH; k++, p += RW) {
			int d = k - RH / 2, s;

			if (d < -h / 2 || d >= h / 2) {
				s = clamp(absi(d) * 31 / (RH / 2), 2, 31);
				*p = (u8)((d > 0 ? 128 : 160) + s);
				continue;
			}
			s = clamp(31 - dist / 70 - side * 5, 3, 31);
			tx &= 255;
			{
				int ty = (d + h / 2) * 256 / h, row = ty / 64,
				    bx = (tx + (row & 1) * 64) & 255;

				if (v < 4 && (ty % 64 < 6 || bx % 128 < 5))
					s = s * 3 / 5;
				if (v == 4 && (tx < 20 || tx > 236 || ty < 20))
					s = s / 2;
			}
			*p = (u8)((v - 1) * 32 + s);
		}
	}
	for (r = 0; r < size; r++)		/* the lights */
		for (c = 0; c < size; c++) {
			int ex, ey, dz, dxs, q, cx, u, w;

			if (m[r][c] != 9)
				continue;
			ex = c * 256 + 128 - x, ey = r * 256 + 128 - y;
			dz = (ex * (cs(a) / 64) + ey * (sn(a) / 64)) / 256;
			dxs = (ey * (cs(a) / 64) - ex * (sn(a) / 64)) / 256;
			if (dz < 60)
				continue;
			cx = RW / 2 + dxs * 260 / dz;
			q = RH * 26 / dz;
			for (u = -q; u <= q; u++) {
				if (cx + u < 0 || cx + u >= RW ||
				    deep[cx + u] < dz)
					continue;
				for (w = -q; w <= q; w++) {
					int yy = RH / 2 + RH * 50 / dz + w;

					if (u * u + w * w <= q * q && yy >= 0 &&
					    yy < RH)
						pix[yy * RW + cx + u] = (u8)(u *
							u + w * w < q * q / 4 ?
							201 : 200);
				}
			}
		}
}

static void draw(void)
{
	int r, c, s;

	view();
	ox->screen(0, 0, W, H, pix, pal, RW, RH);
	say(14, 10, F_BOLD, 0xffffff, "%d of %d lights", lamps, all);
	mid(W / 2, 10, F_TEXT, 0xe0d0c8, "Halls %d", level);
	rsay(W - 14, 10, F_BOLD, 0xffffff, "%d:%02d", secs / 60, secs % 60);
	if (map) {
		s = MIN(W, H) / 2 / size;
		abox(10, 38, s * size + 8, s * size + 8, 6, 0x100810, 200);
		for (r = 0; r < size; r++)
			for (c = 0; c < size; c++)
				if (seen[r][c])
					box(14 + c * s, 42 + r * s, s, s,
					    m[r][c] == 4 ? 0x4fe08a : m[r][c] ==
					    9 ? 0xffe07a : m[r][c] ? 0xa87050 :
					    0x3a2428);
		disc(14 + x * s / 256, 42 + y * s / 256, MAX(s / 2, 3),
		     0xffffff);
	} else if (secs < 6) {
		mid(W / 2, H - 34, F_TEXT, 0xffffff,
		    "Arrow keys walk and turn. M is the map");
	}
	if (won) {
		ox->format(kb, sizeof(kb), "%d:%02d, with %d of %d lights.",
			   secs / 60, secs % 60, lamps, all);
		ended("Out", kb);
	}
}

APP("Halls", 640, 430, 360, 240, 25, .hold = 1, .start = begin, .draw = draw,
    .act = act, .every = every);
