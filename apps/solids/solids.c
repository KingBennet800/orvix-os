/* Bodies in three dimensions. */
#include "kit.h"

#define MV 420
#define MF 420
static struct { int x, y, z; } v[MV], q[MV];
static struct { short p[5]; short n; int z; } f[MF];
static int nv, nf, kind = 4, ax = 60, ay = 100, dx, dy = 5, look, zoom = 256,
	   hue = 220, px, py, on;
static short order[MF];
static const char *const name[11] = { "Tetrahedron", "Cube", "Octahedron",
	"Dodecahedron", "Icosahedron", "Ring", "Ball", "Cone", "Prism", "Gem",
	"Star" };

static void vert(int x, int y, int z)
{
	v[nv].x = x, v[nv].y = y, v[nv++].z = z;
}

static void face(int n, int a, int b, int c, int d, int e)
{
	f[nf].n = (short)n;
	f[nf].p[0] = (short)a, f[nf].p[1] = (short)b, f[nf].p[2] = (short)c;
	f[nf].p[3] = (short)d, f[nf++].p[4] = (short)e;
}

/* Something turned around an axis: a line of (how far out, how high). */
static void lathe(const short *l, int m, int round_, int closed)
{
	int i, k;

	for (i = 0; i < round_; i++)
		for (k = 0; k < m; k++)
			vert(l[k * 2] * cs(i * TURN / round_) / 16384, l[k * 2 +
			     1], l[k * 2] * sn(i * TURN / round_) / 16384);
	for (i = 0; i < round_; i++)
		for (k = 0; k < (closed ? m : m - 1); k++) {
			int a = i * m, b = (i + 1) % round_ * m, k2 = (k + 1) %
				m;

			face(4, a + k, a + k2, b + k2, b + k, 0);
		}
}

static void build(void)
{
	int i, k;
	short l[40];

	nv = nf = 0;
	if (kind == 0) {
		vert(600, 600, 600), vert(600, -600, -600);
		vert(-600, 600, -600), vert(-600, -600, 600);
		face(3, 0, 1, 2, 0, 0), face(3, 0, 3, 1, 0, 0);
		face(3, 0, 2, 3, 0, 0), face(3, 1, 3, 2, 0, 0);
	} else if (kind == 1) {
		for (i = 0; i < 8; i++)
			vert(i & 1 ? 600 : -600, i & 2 ? 600 : -600, i & 4 ? 600
			     : -600);
		face(4, 0, 2, 3, 1, 0), face(4, 4, 5, 7, 6, 0);
		face(4, 0, 1, 5, 4, 0), face(4, 2, 6, 7, 3, 0);
		face(4, 0, 4, 6, 2, 0), face(4, 1, 3, 7, 5, 0);
	} else if (kind == 2 || kind == 9 || kind == 10) {
		int m = kind == 2 ? 4 : kind == 9 ? 9 : 10;

		vert(0, kind == 9 ? 420 : 900, 0), vert(0, -900, 0);
		for (i = 0; i < m; i++) {
			int r = kind == 10 ? i & 1 ? 360 : 900 : 900;

			vert(r * cs(i * TURN / m) / 16384, kind == 9 ? 250 : 0,
			     r * sn(i * TURN / m) / 16384);
		}
		if (kind == 10)
			v[0].y = 260, v[1].y = -260;
		for (i = 0; i < m; i++) {
			face(3, 0, 2 + i, 2 + (i + 1) % m, 0, 0);
			face(3, 1, 2 + (i + 1) % m, 2 + i, 0, 0);
		}
	} else if (kind == 3 || kind == 4) {
		/* Twenty triangles; their middles are the other one's corners. */
		static const u8 t[20][3] = { {0,8,4},{0,5,10},{2,4,9},{2,11,5},
			{1,6,8},{1,10,7},{3,9,6},{3,7,11},{0,10,8},{1,8,10},
			{2,9,11},{3,11,9},{4,2,0},{5,0,2},{6,1,3},{7,3,1},
			{8,6,4},{9,4,6},{10,5,7},{11,7,5} };
		static const short c[12][3] = { {530,0,858},{-530,0,858},
			{530,0,-858},{-530,0,-858},{858,530,0},{858,-530,0},
			{-858,530,0},{-858,-530,0},{0,858,530},{0,858,-530},
			{0,-858,530},{0,-858,-530} };

		if (kind == 4) {
			for (i = 0; i < 12; i++)
				vert(c[i][0], c[i][1], c[i][2]);
			for (i = 0; i < 20; i++)
				face(3, t[i][0], t[i][1], t[i][2], 0, 0);
			return;
		}
		for (i = 0; i < 20; i++) {
			int s[3] = { 0, 0, 0 };

			for (k = 0; k < 9; k++)
				s[k % 3] += c[t[i][k / 3]][k % 3];
			vert(s[0] * 5 / 12, s[1] * 5 / 12, s[2] * 5 / 12);
		}
		for (i = 0; i < 12; i++) {	/* five around each corner */
			int g[5], m = 0, a, b, j;

			for (k = 0; k < 20; k++)
				if (t[k][0] == i || t[k][1] == i || t[k][2] == i)
					g[m++] = k;
			for (a = 0; a < 4; a++)
				for (b = a + 1; b < 5; b++) {
					int same = 0;

					for (j = 0; j < 9; j++)
						same += t[g[a]][j / 3] ==
							t[g[b]][j % 3];
					if (same == 2) {
						k = g[a + 1], g[a + 1] = g[b],
						g[b] = k;
						break;
					}
				}
			face(5, g[0], g[1], g[2], g[3], g[4]);
		}
	} else if (kind == 5) {
		for (i = 0; i < 12; i++)
			l[i * 2] = (short)(620 + 280 * cs(i * TURN / 12) /
					   16384),
			l[i * 2 + 1] = (short)(280 * sn(i * TURN / 12) / 16384);
		lathe(l, 12, 24, 1);
	} else if (kind == 6) {
		for (i = 0; i <= 12; i++)
			l[i * 2] = (short)(850 * sn(i * 512 / 12) / 16384),
			l[i * 2 + 1] = (short)(850 * cs(i * 512 / 12) / 16384);
		lathe(l, 13, 24, 0);
	} else if (kind == 7) {
		static const short c[] = { 0, 800, 700, -600, 0, -600 };

		lathe(c, 3, 28, 0);
	} else {
		static const short c[] = { 0, 650, 700, 650, 700, -650, 0,
					   -650 };

		lathe(c, 4, 6, 0);
	}
}

static void act(int k)
{
	redraw();
	if (k == 'n' || k == OX_RIGHT) kind = (kind + 1) % 11, build();
	if (k == OX_LEFT) kind = (kind + 10) % 11, build();
	if (k == 'w') look = (look + 1) % 3;
	if (k == 'c') hue = (hue + 35) % 360;
	if (k == ' ') dx = dy = dx || dy ? 0 : 5;
}

static void wheel(int n) { zoom = clamp(zoom + n * 20, 100, 420); redraw(); }
static void down(int x, int y) { px = x, py = y, on = 1; }
static void up(int x, int y) { (void)x; (void)y; on = 0; }

static void move(int x, int y)
{
	dy = clamp((x - px) * 2 / 3, -40, 40);
	dx = clamp((y - py) * 2 / 3, -40, 40);
	ay += dy, ax += dx;
	px = x, py = y;
	redraw();
}

static void every(void)
{
	if (on || (!dx && !dy))
		return;
	ax += dx, ay += dy;
	redraw();
}

static void draw(void)
{
	int i, k, n = 0, r = MIN(W, H - 60) * zoom / 256, cx = W / 2, cy = (H -
		50) / 2, x;
	int sa = sn(ax), ca = cs(ax), sb = sn(ay), cb = cs(ay);

	for (i = 0; i < nv; i++) {
		int x1 = (v[i].x * cb + v[i].z * sb) / 16384,
		    z1 = (v[i].z * cb - v[i].x * sb) / 16384,
		    y1 = (v[i].y * ca - z1 * sa) / 16384,
		    z2 = (z1 * ca + v[i].y * sa) / 16384, d = 3600 + z2;

		q[i].x = cx + x1 * r / d * 3 / 2;
		q[i].y = cy - y1 * r / d * 3 / 2;
		q[i].z = z2;
	}
	for (i = 0; i < nf; i++) {
		f[i].z = 0;
		for (k = 0; k < f[i].n; k++)
			f[i].z += q[f[i].p[k]].z;
		f[i].z /= f[i].n;
		for (k = n++; k && f[order[k - 1]].z < f[i].z; k--)
			order[k] = order[k - 1];
		order[k] = (short)i;
	}
	for (i = 0; i < nf && look < 2; i++) {
		int o = order[i], p[10], m = f[o].n;

		for (k = 0; k < m; k++)
			p[k * 2] = q[f[o].p[k]].x, p[k * 2 + 1] =
				   q[f[o].p[k]].y;
		if (look == 0) {
			/* its light, from the way it faces */
			int *a = &q[f[o].p[0]].x, *b = &q[f[o].p[1]].x,
			    *c = &q[f[o].p[2]].x, e = 1500 / MAX(r / 150, 1),
			    ux = b[0] - a[0], uy = b[1] - a[1], uz = (b[2] -
			    a[2]) * r / 2400, wx = c[0] - a[0], wy = c[1] -
			    a[1], wz = (c[2] - a[2]) * r / 2400,
			    nx = uy * wz - uz * wy, ny = uz * wx - ux * wz,
			    nz = ux * wy - uy * wx, l, s;

			(void)e;
			while (absi(nx) + absi(ny) + absi(nz) > 20000)
				nx /= 2, ny /= 2, nz /= 2;
			l = (int)root((u32)(nx * nx + ny * ny + nz * nz)) + 1;
			if (nz < 0)
				nx = -nx, ny = -ny, nz = -nz;
			nx = nx * 256 / l, ny = ny * 256 / l, nz = nz * 256 / l;
			s = clamp(110 - nx * 80 / 256 - ny * 90 / 256 + nz * 70 /
				  256, 40, 255);
			/* which way out is does not matter: they are sorted */
			poly(p, m, hsv(hue, 150 - s / 4, s));
			for (k = 0; k < m; k++)		/* and no seams */
				line(p[k * 2], p[k * 2 + 1], p[(k + 1) % m * 2],
				     p[(k + 1) % m * 2 + 1], 1, hsv(hue, 150 - s
				     / 4, s));
		} else {
			for (k = 0; k < m; k++)
				line(p[k * 2], p[k * 2 + 1], p[(k + 1) % m * 2],
				     p[(k + 1) % m * 2 + 1], f[o].z < 0 ? 2 : 1,
				     mix(C_BACK, hsv(hue, 200, 220), f[o].z < 0
					 ? 256 : 110));
		}
	}
	for (i = 0; i < nv && look == 2; i++)
		disc(q[i].x, q[i].y, clamp(5 - q[i].z / 300, 2, 8),
		     mix(hsv(hue, 200, 230), C_BACK, clamp(q[i].z / 8 + 110, 0,
							   200)));
	x = chip(OX_LEFT, 14, H - 42, "<", 0);
	x = chip('n', x, H - 42, name[kind], 0);
	x = chip(OX_RIGHT, x, H - 42, ">", 0);
	x = chip('w', x, H - 42, look == 0 ? "Solid" : look == 1 ? "Wire" :
		 "Points", 0);
	x = chip('c', x, H - 42, "Color", 0);
	chip(' ', x, H - 42, dx || dy ? "Stop" : "Turn", 0);
}

APP("Solids", 540, 540, 430, 340, 25, .start = build, .draw = draw,
    .act = act, .every = every, .down = down, .move = move, .up = up,
    .wheel = wheel);
