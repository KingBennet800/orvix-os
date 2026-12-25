/* A kaleidoscope: strokes that are kept, and drawn in every mirror. */
#include "kit.h"

#define N 1500
static struct { short x, y; ox_u16 hue; u8 w, first; } p[N];
static int n, fold = 6, thick = 3, hue, self, t;

static void add(int x, int y, int first)
{
	int cx = W / 2, cy = (H - 52) / 2, r = MIN(cx, cy);

	if (n == N) {
		memmove(p, p + 200, sizeof(p[0]) * (N - 200));
		n -= 200;
		p[0].first = 1;
	}
	if (!first && n && absi(p[n - 1].x - (x - cx) * 1000 / r) + absi(p[n -
	    1].y - (y - cy) * 1000 / r) < 14)
		return;
	hue = (hue + 3) % 360;
	p[n++] = (typeof(p[0])){ (short)((x - cx) * 1000 / r), (short)((y - cy) *
		 1000 / r), (ox_u16)hue, (u8)thick, (u8)first };
	redraw();
}

static void down(int x, int y)
{
	if (y < H - 52)
		add(x, y, 1);
}

static void move(int x, int y)
{
	if (n && y < H - 52)
		add(x, y, 0);
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		n = 0;
	if (k == 'm')
		fold = fold == 12 ? 3 : fold + 1;
	if (k == 't')
		thick = thick == 9 ? 1 : thick + 2;
	if (k == 'p')
		self = !self, t = 0;
	if (k == 'u' && n)
		while (n && !p[--n].first)
			;
}

static void every(void)
{
	int r = MIN(W, H - 52) / 2, a, l;

	if (!self)
		return;
	a = t * 5, l = r * (400 + sn(t * 7) / 60 + sn(t * 11) / 90) / 1000;
	add(W / 2 + cs(a) * l / 16384 * 3 / 4, (H - 52) / 2 + sn(a) * l / 16384,
	    !t);
	t++;
	if (n > 700)
		n = 0, t = 1 + rnd(900), p[0].first = 1;
}

static void draw(void)
{
	int i, m, f, cx = W / 2, cy = (H - 52) / 2, r = MIN(cx, cy), x;

	box(0, 0, W, H - 52, 0x0c0c14);
	for (m = 0; m < fold; m++) {
		int c = cs(m * TURN / fold), s = sn(m * TURN / fold);

		for (f = 0; f < 2; f++) {
			int lx = 0, ly = 0;

			for (i = 0; i < n; i++) {
				int px = f ? -p[i].x : p[i].x, qx, qy;

				qx = cx + (px * (c / 8) - p[i].y * (s / 8)) /
				     2048 * r / 1000;
				qy = cy + (px * (s / 8) + p[i].y * (c / 8)) /
				     2048 * r / 1000;
				if (!p[i].first && i)
					line(lx, ly, qx, qy, p[i].w,
					     hsv(p[i].hue, 180, 255));
				lx = qx, ly = qy;
			}
		}
	}
	if (!n)
		mid(cx, cy - 10, F_TEXT, 0x9090a8, "Draw here");
	x = chip('n', 14, H - 42, "Clear", 0);
	x = chip('u', x, H - 42, "Undo", 0);
	ox->format(kb, sizeof(kb), "%d mirrors", fold * 2);
	x = chip('m', x, H - 42, kb, 0);
	ox->format(kb, sizeof(kb), "Pen %d", thick);
	x = chip('t', x, H - 42, kb, 0);
	chip('p', x, H - 42, "By itself", self);
}

APP("Kaleidoscope", 540, 580, 420, 360, 40, .draw = draw, .act = act,
    .every = every, .down = down, .move = move);
