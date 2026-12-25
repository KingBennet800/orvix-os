/* Gravity. */
#include "kit.h"

#define N 24
static struct { int x, y, dx, dy, m, on; short tx[60], ty[60]; int n; } p[N];
static int suns = 1, aim, ax, ay, big, lost;

static void add(int x, int y, int dx, int dy, int m)
{
	int i;

	for (i = 0; i < N; i++)
		if (!p[i].on) {
			memset(&p[i], 0, sizeof(p[i]));
			p[i].x = x << 8, p[i].y = y << 8;
			p[i].dx = dx * 16, p[i].dy = dy * 16, p[i].m = m, p[i].on = 1;
			return;
		}
}

static void start(void)
{
	memset(p, 0, sizeof(p));
	lost = 0;
	/* These stay where they are thrown; places are from the middle. */
	add(110, 0, 0, 780, 1);
	add(-180, 0, 0, -610, 2);
	add(0, 60, -1050, 0, 1);
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		start();
	if (k == '1' || k == '2') {
		suns = k - '0';
		start();
	}
	if (k == 'b')
		big = !big;
}

static void down(int x, int y)
{
	if (y < 50)
		return;
	aim = 1;
	ax = x, ay = y;
}

static void move(int x, int y) { (void)x; (void)y; redraw(); }

static void up(int x, int y)
{
	if (aim)
		add(ax - W / 2, ay - H / 2, (x - ax) * 8, (y - ay) * 8, big ? 12
		    : 1);
	aim = 0;
	redraw();
}

static void pull(int i, int x, int y, int m)
{
	int ex = (x - p[i].x) / 256, ey = (y - p[i].y) / 256,
	    d2 = ex * ex + ey * ey + 40, d = (int)root((u32)d2), f;

	f = m * 16384 / d2;
	p[i].dx += ex * 256 / d * f / 256, p[i].dy += ey * 256 / d * f / 256;
}

static void every(void)
{
	int i, k, s;

	for (s = 0; s < 2; s++)
		for (i = 0; i < N; i++) {
			if (!p[i].on)
				continue;
			for (k = 0; k < suns; k++) {
				int sx = suns == 1 ? 0 : k ? 90 : -90,
				    ex = (p[i].x >> 8) - sx, ey = p[i].y >> 8;

				pull(i, sx << 8, 0, suns == 1 ? 65 : 42);
				if (ex * ex + ey * ey < 20 * 20 && p[i].on)
					p[i].on = 0, lost++, ox->beep(110, 60);
			}
			for (k = 0; k < N; k++)
				if (k != i && p[k].on && p[k].m > 4)
					pull(i, p[k].x, p[k].y, p[k].m / 3);
			p[i].x += p[i].dx / 64, p[i].y += p[i].dy / 64;
			if (absi(p[i].x) + absi(p[i].y) > 3000 << 8)
				p[i].on = 0, lost++;
		}
	for (i = 0; i < N; i++)
		if (p[i].on) {
			k = p[i].n++ % 60;
			p[i].tx[k] = (short)(p[i].x >> 8);
			p[i].ty[k] = (short)(p[i].y >> 8);
		}
	redraw();
}

static void draw(void)
{
	int i, k, n = 0, x = 14, cx = W / 2, cy = H / 2;

	box(0, 0, W, H, 0x0b0a1c);
	for (i = 0; i < 60; i++)
		box(i * i * 97 % MAX(W, 1), i * 5417 % MAX(H, 1), 1, 1, 0x6a6a90);
	for (i = 0; i < N; i++) {
		u32 c = hsv(i * 67 % 360, 130, 255);

		if (!p[i].on)
			continue;
		n++;
		for (k = 0; k < MIN(p[i].n, 60) - 1; k++) {
			int q = (p[i].n - 1 - k + 6000) % 60;

			box(cx + p[i].tx[q], cy + p[i].ty[q], 2, 2,
			    mix(0x0b0a1c, c, 200 - k * 3));
		}
		disc(cx + (p[i].x >> 8), cy + (p[i].y >> 8), p[i].m > 1 ? 8 : 5,
		     c);
	}
	for (k = 0; k < suns; k++) {
		int sx = cx + (suns == 1 ? 0 : k ? 90 : -90);

		abox(sx - 30, cy - 30, 60, 60, 30, 0xffb02e, 50);
		disc(sx, cy, 18, 0xffc83a);
		disc(sx, cy, 12, 0xffe890);
	}
	if (aim) {
		disc(ax, ay, big ? 8 : 5, 0xffffff);
		line(ax, ay, mx, my, 2, 0xffffff);
	}
	x = chip('n', x, 11, "Again", 0);
	x = chip('1', x, 11, "One sun", suns == 1);
	x = chip('2', x, 11, "Two suns", suns == 2);
	chip('b', x, 11, "Heavy planets", big);
	rsay(W - 14, 17, F_TEXT, 0xc0c0e0, "%d up, %d lost", n, lost);
}

APP("Orbits", 720, 540, 520, 360, 25, .start = start, .draw = draw,
    .act = act, .every = every, .down = down, .move = move, .up = up);
