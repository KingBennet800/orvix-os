/* A flock. */
#include "kit.h"

#define N 90
static struct { int x, y, dx, dy; } b[N];
static int rule[3] = { 3, 3, 3 }, fright, fx_, fy_;

static void start(void)
{
	int i;

	for (i = 0; i < N; i++) {
		int a = rnd(TURN);

		b[i] = (typeof(b[0])){ rnd(640) * 256, rnd(400) * 256, cs(a) /
				       24, sn(a) / 24 };
	}
}

static void every(void)
{
	int i, k;

	redraw();
	if (fright)
		fright--;
	for (i = 0; i < N; i++) {
		int n = 0, sx = 0, sy = 0, vx = 0, vy = 0, ax = 0, ay = 0, v;

		for (k = 0; k < N; k++) {
			int ex = (b[k].x - b[i].x) >> 8, ey = (b[k].y - b[i].y)
				 >> 8, d = ex * ex + ey * ey;

			if (k == i || d > 50 * 50)
				continue;
			n++;
			sx += ex, sy += ey;
			vx += b[k].dx, vy += b[k].dy;
			if (d < 18 * 18)
				ax -= ex * 3, ay -= ey * 3;
		}
		if (n) {
			b[i].dx += (vx / n - b[i].dx) * rule[1] / 60 + sx / n *
				   rule[2] / 6 + ax * rule[0] / 5;
			b[i].dy += (vy / n - b[i].dy) * rule[1] / 60 + sy / n *
				   rule[2] / 6 + ay * rule[0] / 5;
		}
		if (fright) {
			int ex = (b[i].x >> 8) - fx_, ey = (b[i].y >> 8) - fy_;

			if (ex * ex + ey * ey < 130 * 130)
				b[i].dx += sgn(ex) * 90, b[i].dy += sgn(ey) *
								    90;
		}
		if (b[i].x < 40 << 8) b[i].dx += 40;
		if (b[i].x > (W - 40) << 8) b[i].dx -= 40;
		if (b[i].y < 40 << 8) b[i].dy += 40;
		if (b[i].y > (H - 96) << 8) b[i].dy -= 40;
		v = (int)root((u32)(b[i].dx * b[i].dx + b[i].dy * b[i].dy)) + 1;
		if (v > 900)
			b[i].dx = b[i].dx * 900 / v, b[i].dy = b[i].dy * 900 / v;
		if (v < 450)
			b[i].dx = b[i].dx * 470 / v, b[i].dy = b[i].dy * 470 / v;
		b[i].x += b[i].dx, b[i].y += b[i].dy;
	}
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		start();
	k -= ID;
	if (k >= 0 && k < 18)
		rule[k / 6] = k % 6;
}

static void down(int x, int y)
{
	if (y > H - 56)
		return;
	fx_ = x, fy_ = y;
	fright = 25;
}

static void draw(void)
{
	static const char *const n[3] = { "Apart", "Along", "Together" };
	int i, k, w = W / 3;

	for (i = 0; i < 16; i++)
		box(0, i * (H - 56) / 16, W, (H - 56) / 16 + 1, mix(0x5aa8e8,
		    0xf8e0c0, i * 16));
	for (i = 0; i < N; i++) {
		int a = angle(b[i].dy, b[i].dx), x = b[i].x >> 8, y = b[i].y >>
			8;

		tri(x + cs(a) * 9 / 16384, y + sn(a) * 9 / 16384, x + cs(a +
		    390) * 7 / 16384, y + sn(a + 390) * 7 / 16384, x + cs(a -
		    390) * 7 / 16384, y + sn(a - 390) * 7 / 16384, i % 9 ?
		    0x1f3a5a : 0xe0503a);
	}
	if (fright)
		ring(fx_ - 60 + fright, fy_ - 60 + fright, 120 - 2 * fright, 120
		     - 2 * fright, 60 - fright, 0xffffff, 2);
	box(0, H - 56, W, 56, C_BACK);
	for (i = 0; i < 3; i++) {
		say(14 + i * w, H - 38, F_TEXT, C_TEXT, "%s", n[i]);
		for (k = 0; k < 6; k++) {
			int x = 84 + i * w + k * 17;

			rbox(x, H - 22 - (6 + k * 4), 13, 6 + k * 4, 3, k <=
			     rule[i] && rule[i] ? C_FILL : C_CHIP);
			zone(ID + i * 6 + k, x - 2, H - 52, 17, 46);
		}
	}
}

APP("Flock", 680, 480, 560, 320, 30, .start = start, .draw = draw, .act = act,
    .every = every, .down = down);
