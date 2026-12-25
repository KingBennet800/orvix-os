/* Bodies in three dimensions. */
#include "kit.h"

#define MV 420
#define MF 420
static struct { int x, y, z; } v[MV];
static struct { int x, y, z, a, b, u, v; } q[MV];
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
		static const u8 t[20][3] = { {0,1,8},{0,1,10},{0,4,5},{0,4,8},
			{0,5,10},{1,6,7},{1,6,8},{1,7,10},{2,3,9},
			{2,3,11},{2,4,5},{2,4,9},{2,5,11},{3,6,7},
			{3,6,9},{3,7,11},{4,8,9},{5,10,11},{6,8,9},{7,10,11} };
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
			l[i * 2 + 1] = (short)(-280 * sn(i * TURN / 12) / 16384);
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

/* A solid one is painted into a picture, twice as fine as the window each
 * way, so that its edges come out smooth and there are no seams. */
#define MOST   560000
#define SHADES 60
#define NOTHING 255
static u8 fine[MOST * 4], px8[MOST];
static u32 pal[256];
static int fw, fh, div_;

static void fill(const int *p, int n, u8 c)
{
	int i, y, lo = p[1], hi = p[1];

	for (i = 1; i < n; i++) {
		lo = MIN(lo, p[i * 2 + 1]);
		hi = MAX(hi, p[i * 2 + 1]);
	}
	for (y = MAX(lo, 0); y < hi && y < fh; y++) {
		int a = fw, b = 0;	/* no body here has a hollow side */

		for (i = 0; i < n; i++) {
			const int *u = p + i * 2, *w = p + (i + 1) % n * 2;
			int x;

			if ((u[1] <= y) == (w[1] <= y))
				continue;
			x = u[0] + (w[0] - u[0]) * (2 * (y - u[1]) + 1) /
			    (2 * (w[1] - u[1]));
			a = MIN(a, x), b = MAX(b, x);
		}
		a = MAX(a, 0), b = MIN(b + 1, fw);
		if (b > a)
			memset(fine + y * fw + a, c, (u32)(b - a));
	}
}

/* Four points to one, and how many of them there is nothing in. */
static void shrink(int top, int end)
{
	int x, y, k, w = fw / 2;

	memset(px8, NOTHING, (u32)(w * (fh / 2)));
	for (y = top / 2; y < end / 2; y++)
		for (x = 0; x < w; x++) {
			const u8 *a = fine + y * 2 * fw + x * 2;
			u8 t[4] = { a[0], a[1], a[fw], a[fw + 1] };
			int none = 0, sum = 0;

			if (t[0] == t[1] && t[2] == t[3] && t[0] == t[2]) {
				px8[y * w + x] = t[0];
				continue;
			}
			for (k = 0; k < 4; k++)
				if (t[k] == NOTHING) none++;
				else sum += t[k];
			px8[y * w + x] = (u8)(none * SHADES + sum / (4 - none));
		}
}

static void solid(void)
{
	int i, k, top = fh, end = 0;

	for (i = 0; i < nv; i++) {
		top = MIN(top, q[i].v), end = MAX(end, q[i].v);
	}
	top = clamp(top - 4, 0, fh) & ~1, end = clamp(end + 4, 0, fh) & ~1;
	if (end > top)
		memset(fine + top * fw, NOTHING, (u32)((end - top) * fw));
	for (i = 0; i < nf; i++) {
		const int o = order[i], m = f[o].n;
		int p[10], g = 0, ux, uy, uz, wx, wy, wz, nx, ny, nz, l, t;
		const short *c = f[o].p, last = c[m == 4 ? 3 : 0];

		for (k = 0; k < m; k++)
			p[k * 2] = q[c[k]].u, p[k * 2 + 1] = q[c[k]].v;
		for (k = 0; k < m; k++) {
			int w = (k + 1) % m;

			g += p[k * 2] * p[w * 2 + 1] - p[w * 2] * p[k * 2 + 1];
		}
		/* What is made on the lathe is wound all one way, and its far
		 * side need not be painted. */
		if (kind >= 5 && kind <= 8 && g >= 0)
			continue;
		/* Its light, from the way it faces: two sides say that, or of
		 * four corners the diagonals, since at the poles of the ball
		 * a side has no length. */
		ux = q[c[1]].a - q[last].a, uy = q[c[1]].b - q[last].b;
		uz = q[c[1]].z - q[last].z;
		wx = q[c[2]].a - q[c[0]].a, wy = q[c[2]].b - q[c[0]].b;
		wz = q[c[2]].z - q[c[0]].z;
		nx = uy * wz - uz * wy, ny = uz * wx - ux * wz;
		nz = ux * wy - uy * wx;
		while (absi(nx) + absi(ny) + absi(nz) > 20000)
			nx /= 2, ny /= 2, nz /= 2;
		l = (int)root((u32)(nx * nx + ny * ny + nz * nz)) + 1;
		if (g < 0)			/* towards whoever looks */
			nx = -nx, ny = -ny, nz = -nz;
		t = clamp(120 - (nx * 80 - ny * 90 + nz * 70) / l, 40, 255);
		fill(p, m, (u8)((t - 40) * (SHADES - 1) / 215));
	}
	shrink(top, end);
	for (i = 0; i < 4; i++)
		for (k = 0; k < SHADES; k++) {
			int t = 40 + k * 215 / (SHADES - 1);

			pal[i * SHADES + k] = mix(hsv(hue, 150 - t / 4, t),
						  C_BACK, i * 64);
		}
	pal[NOTHING] = C_BACK;
	ox->screen(0, 0, fw / 2 * div_, fh / 2 * div_, px8, pal, fw / 2,
		   fh / 2);
}

static void draw(void)
{
	int i, k, n = 0, r = MIN(W, H - 60) * zoom / 256, cx = W / 2, cy = (H -
		50) / 2, x;
	int sa = sn(ax), ca = cs(ax), sb = sn(ay), cb = cs(ay);

	for (div_ = 1; W / div_ > 1000 || (H - 50) / div_ > 1000 ||
	     W / div_ * ((H - 50) / div_) > MOST; div_++)
		;
	fw = W / div_ * 2, fh = (H - 50) / div_ * 2;
	for (i = 0; i < nv; i++) {
		int x1 = (v[i].x * cb + v[i].z * sb) / 16384,
		    z1 = (v[i].z * cb - v[i].x * sb) / 16384,
		    y1 = (v[i].y * ca - z1 * sa) / 16384,
		    z2 = (z1 * ca + v[i].y * sa) / 16384, d = 3600 + z2;

		q[i].x = cx + x1 * r / d * 3 / 2;
		q[i].y = cy - y1 * r / d * 3 / 2;
		q[i].z = z2, q[i].a = x1, q[i].b = y1;
		q[i].u = fw / 2 + x1 * r / div_ * 3 / d;
		q[i].v = fh / 2 - y1 * r / div_ * 3 / d;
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
	if (look == 0)
		solid();
	for (i = 0; i < nf && look == 1; i++) {
		const int o = order[i], m = f[o].n;

		for (k = 0; k < m; k++) {
			const int a = f[o].p[k], b = f[o].p[(k + 1) % m];

			line(q[a].x, q[a].y, q[b].x, q[b].y, f[o].z < 0 ? 2 : 1,
			     mix(C_BACK, hsv(hue, 200, 220), f[o].z < 0 ? 256 :
				 110));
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
