/* A spirograph. */
#include "kit.h"

static int big = 96, small = 35, pen = 28, hue = 330, at, size;

static int turns(void)
{
	int a = big, b = small, t;

	while (b)
		t = a % b, a = b, b = t;
	return small / a;
}

static void again(void)
{
	at = 0;
	redraw();
}

static void act(int k)
{
	if (k == 'n') {
		big = 60 + rnd(60);
		small = 11 + rnd(big - 20);
		pen = 8 + rnd(small);
		hue = rnd(360);
	} else if (k == OX_LEFT) small = MAX(small - 1, 5);
	else if (k == OX_RIGHT) small = MIN(small + 1, big - 5);
	else if (k == OX_UP) pen = MIN(pen + 2, 90);
	else if (k == OX_DOWN) pen = MAX(pen - 2, 2);
	else if (k == 'b') { big = big == 120 ? 60 : big + 4; small = MIN(small,
								big - 5); }
	else if (k == 'c') hue = (hue + 40) % 360;
	else return;
	again();
}

static void every(void)
{
	int all = turns() * 128;

	if (at < all) {
		at = MIN(at + 6 + all / 200, all);
		redraw();
	}
}

static void point(int i, int *x, int *y)
{
	int a = i * 8, b = (int)(-(i64)a * (big - small) / small);

	*x = W / 2 + ((big - small) * cs(a) + pen * cs(b)) / 128 * size / 32768;
	*y = (H - 52) / 2 + ((big - small) * sn(a) + pen * sn(b)) / 128 * size /
	     32768;
}

static void draw(void)
{
	int i, x0, y0, x1, y1, all = turns() * 128, x = 14;

	size = (MIN(W, H - 52) / 2 - 12) * 256 / MAX(big - small + pen, 1);
	box(0, 0, W, H - 52, 0x101018);
	point(0, &x0, &y0);
	for (i = 1; i <= at; i++) {
		point(i, &x1, &y1);
		line(x0, y0, x1, y1, 2, hsv((hue + i * 180 / all) % 360, 170,
					    255));
		x0 = x1, y0 = y1;
	}
	if (at < all)
		disc(x0, y0, 5, 0xffffff);
	x = chip('n', x, H - 42, "Another", 0);
	x = chip(OX_LEFT, x, H - 42, "-", 0);
	x = chip(OX_RIGHT, x, H - 42, "Wheel +", 0);
	x = chip(OX_DOWN, x, H - 42, "-", 0);
	x = chip(OX_UP, x, H - 42, "Pen +", 0);
	x = chip('b', x, H - 42, "Ring", 0);
	chip('c', x, H - 42, "Color", 0);
	say(14, 10, F_TEXT, 0x8a8aa0, "%d in %d, pen at %d", small, big, pen);
}

APP("Spiro", 540, 580, 470, 380, 30, .draw = draw, .act = act, .every = every);
