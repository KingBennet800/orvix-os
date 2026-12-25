/* Stars. */
#include "kit.h"

#define N 420
static struct { int x, y, z; } s[N];
static int v = 12, cx, cy, clock_ = 1, sx, sy;

static void far(int i, int z)
{
	s[i].x = rnd(4000) - 2000;
	s[i].y = rnd(3000) - 1500;
	s[i].z = z;
}

static void start(void)
{
	int i;

	for (i = 0; i < N; i++)
		far(i, 1 + rnd(1000));
}

static void act(int k)
{
	if (k == OX_UP) v = MIN(v + 3, 70);
	if (k == OX_DOWN) v = MAX(v - 3, 1);
	if (k == 't') clock_ = !clock_;
}

static void wheel(int n) { act(n > 0 ? OX_UP : OX_DOWN); }

static void move(int x, int y)
{
	sx = (W / 2 - x) / 3, sy = (H / 2 - y) / 3;
}

static void every(void)
{
	int i;

	cx += (sx - cx) / 12, cy += (sy - cy) / 12;
	for (i = 0; i < N; i++) {
		s[i].z -= v;
		s[i].x += cx * v / 40, s[i].y += cy * v / 40;
		if (s[i].z < 4)
			far(i, 1000);
	}
	redraw();
}

static void draw(void)
{
	int i;

	box(0, 0, W, H, 0x04040c);
	for (i = 0; i < N; i++) {
		int x = W / 2 + s[i].x * 300 / s[i].z, y = H / 2 + s[i].y * 300 /
			s[i].z, z = s[i].z + v * 2, x0, y0;
		u32 c;

		if (x < 0 || y < 0 || x >= W || y >= H)
			continue;
		x0 = W / 2 + s[i].x * 300 / z, y0 = H / 2 + s[i].y * 300 / z;
		c = mix(0x04040c, i % 7 ? 0xffffff : i % 2 ? 0x9ac8ff :
			0xffd8a0, 256 - s[i].z / 4);
		if (absi(x - x0) + absi(y - y0) > 2)
			line(x0, y0, x, y, s[i].z < 250 ? 3 : s[i].z < 550 ? 2 :
			     1, c);
		else
			box(x, y, s[i].z < 500 ? 2 : 1, s[i].z < 500 ? 2 : 1, c);
	}
	if (clock_) {
		struct ox_time t;

		ox->clock(&t);
		mid(W / 2, H / 2 - 30, F_DIGITS, 0xffffff, "%d:%02d", t.hour,
		    t.min);
	}
}

APP("Starfield", 700, 460, 240, 180, 30, .start = start, .draw = draw,
    .act = act, .every = every, .move = move, .down = move, .wheel = wheel);
