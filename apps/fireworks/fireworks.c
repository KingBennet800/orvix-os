/* Fireworks. */
#include "kit.h"

#define N 700
static struct { int x, y, dx, dy; short left, all; u32 c; u8 fall, crack; } p[N];
static struct { int x, y, dy, to, kind, on; u32 c; } up_[12];
static int next_, idle, finale;

static void spark(int x, int y, int a, int v, int left, u32 c, int fall,
		  int crack)
{
	p[next_] = (typeof(p[0])){ x, y, cs(a) * v / 16384, sn(a) * v / 16384,
				   (short)left, (short)left, c, (u8)fall,
				   (u8)crack };
	next_ = (next_ + 1) % N;
}

static void burst(int x, int y, int kind, u32 c)
{
	int i;
	u32 c2 = hsv(rnd(360), 160, 255);

	if (kind == 0)
		for (i = 0; i < 70; i++)
			spark(x, y, rnd(TURN), 150 + rnd(900), 40 + rnd(25), c,
			      9, 0);
	else if (kind == 1)
		for (i = 0; i < 60; i++)
			spark(x, y, i * TURN / 30, i < 30 ? 900 : 520, 48,
			      i < 30 ? c : c2, 6, 0);
	else if (kind == 2)
		for (i = 0; i < 60; i++)
			spark(x, y, rnd(TURN), 300 + rnd(450), 80 + rnd(30),
			      0xffc860, 11, 0);
	else if (kind == 3)
		for (i = 0; i < 45; i++)
			spark(x, y, rnd(TURN), 200 + rnd(700), 35 + rnd(20), c,
			      9, 1);
	else
		for (i = 0; i < 48; i++) {
			int a = i * TURN / 48, s = sn(a),
			    hx = s * 16 / 128 * (s / 128) / 128 * (s / 128) /
				 128, hy = -(13 * cs(a) - 5 * cs(2 * a) - 2 *
				 cs(3 * a) - cs(4 * a)) / 128;

			p[next_] = (typeof(p[0])){ x, y, hx * 45 / 128, hy * 45
				/ 128, 60, 60, 0xff4a7a, 3, 0 };
			next_ = (next_ + 1) % N;
		}
	ox->beep(70 + rnd(40), 90);
}

static void rocket(int x, int y)
{
	int i;

	for (i = 0; i < 12; i++)
		if (!up_[i].on) {
			up_[i] = (typeof(up_[0])){ x << 8, H << 8, -(int)root(
				(u32)MAX(H - y, 40)) * 560, y, rnd(5), 1,
				hsv(rnd(360), 190, 255) };
			return;
		}
}

static void down(int x, int y)
{
	rocket(x, y);
	idle = 0;
}

static void act(int k)
{
	if (k == ' ')
		finale = 60;
}

static void every(void)
{
	int i;

	redraw();
	if (++idle > 130 && idle % 40 == 0)
		rocket(60 + rnd(MAX(W - 120, 1)), 50 + rnd(H / 2));
	if (finale && --finale % 4 == 0)
		rocket(60 + rnd(MAX(W - 120, 1)), 40 + rnd(H / 2));
	for (i = 0; i < 12; i++) {
		if (!up_[i].on)
			continue;
		up_[i].y += up_[i].dy / 5;
		up_[i].dy += 120;
		spark(up_[i].x, up_[i].y, 256 + rnd(60) - 30, 150, 12, 0xffd890,
		      2, 0);
		if (up_[i].dy > -400 || up_[i].y >> 8 < up_[i].to) {
			up_[i].on = 0;
			burst(up_[i].x, up_[i].y, up_[i].kind, up_[i].c);
		}
	}
	for (i = 0; i < N; i++) {
		if (!p[i].left)
			continue;
		p[i].x += p[i].dx, p[i].y += p[i].dy;
		p[i].dx -= p[i].dx / 26, p[i].dy -= p[i].dy / 26;
		p[i].dy += p[i].fall;
		if (!--p[i].left && p[i].crack) {
			int x = p[i].x, y = p[i].y, k;

			for (k = 0; k < 4; k++)
				spark(x, y, rnd(TURN), 350, 10, 0xffffff, 0, 0);
		}
	}
}

static void draw(void)
{
	int i;

	for (i = 0; i < 12; i++)
		box(0, i * H / 12, W, H / 12 + 1, mix(0x06061a, 0x241840, i *
						      21));
	for (i = 0; i < 40; i++)
		box(i * 7919 % MAX(W, 1), i * 5417 % MAX(H * 2 / 3, 1), 1, 1,
		    0x8a8ab0);
	for (i = 0; i < N; i++)
		if (p[i].left) {
			int s = p[i].left * 256 / p[i].all, x = p[i].x >> 8,
			    y = p[i].y >> 8;

			line(x - p[i].dx / 100, y - p[i].dy / 100, x, y, s > 150
			     ? 3 : 2, mix(0x140e30, p[i].c, MIN(s + 40, 256)));
		}
	for (i = 0; i < 26; i++) {
		int h = 14 + i * 37 % 34;

		box(i * W / 26, H - h, W / 26 + 1, h, 0x04040e);
		if (i % 3 == 0)
			box(i * W / 26 + 6, H - h + 6, 3, 4, 0xffd070);
	}
	if (idle < 40 && !next_)
		mid(W / 2, H / 2, F_TEXT, 0xc0c0e0, "Click anywhere");
}

APP("Fireworks", 700, 480, 340, 260, 25, .draw = draw, .act = act,
    .every = every, .down = down);
