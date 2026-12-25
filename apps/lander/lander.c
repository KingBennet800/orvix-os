/* A landing on the moon, 640 by 440. */
#include "kit.h"

#define SW 640
#define SH 440
#define N 33
static int land[N], pad[3], x, y, dx, dy, a, fuel, score, over, burn, most,
	   down_, wait, landed;

static void ground(void)
{
	int i, k;

	land[0] = 340;
	for (i = 1; i < N; i++)
		land[i] = clamp(land[i - 1] + rnd(121) - 60, 230, 415);
	for (i = 0; i < 3; i++) {
		pad[i] = 2 + i * 11 + rnd(7);
		for (k = 1; k <= 3 - i; k++)
			land[pad[i] + k] = land[pad[i]];
	}
}

static void ship(void)
{
	x = 40 << 8, y = 40 << 8;
	dx = 500, dy = 0, a = 0;
	wait = 0;
}

static void start(void)
{
	fuel = 1000;
	score = over = landed = 0;
	most = best(0);
	ground();
	ship();
}

static int height(int at)
{
	int i = clamp(at / 20, 0, N - 2);

	return land[i] + (land[i + 1] - land[i]) * (at - i * 20) / 20;
}

static int good(void)
{
	return absi(dx) < 130 && dy < 300 && absi(a) < 40;
}

static void act(int k)
{
	if (over && (k == 'n' || k == ' '))
		start();
}

static void every(void)
{
	int i, px, py;

	if (over)
		return;
	redraw();
	if (wait) {
		if (--wait)
			return;
		if (!fuel) {
			over = 1;
			most = best(score);
		} else {
			if (down_)
				ground();
			ship();
		}
		return;
	}
	if (held(OX_LEFT)) a = MAX(a - 8, -256);
	if (held(OX_RIGHT)) a = MIN(a + 8, 256);
	burn = held(OX_UP) && fuel > 0;
	dy += 7;
	if (burn) {
		fuel -= MIN(fuel, 2);
		dx += sn(a) * 20 / 16384;
		dy -= cs(a) * 20 / 16384;
	}
	x += dx, y += dy;
	x = clamp(x, 0, (SW - 1) << 8);
	if (y < 0)
		y = 0, dy = MAX(dy, 0);
	px = x >> 8, py = y >> 8;
	if (py + 12 < MIN(height(MAX(px - 9, 0)), height(px + 9)))
		return;
	down_ = 0;
	for (i = 0; i < 3; i++)
		if (px - 8 >= pad[i] * 20 && px + 8 <= (pad[i] + 3 - i) * 20 &&
		    good())
			down_ = i + 1;
	wait = 70;
	burn = 0;
	if (down_) {
		score += 50 * down_ * down_;
		fuel = MIN(fuel + 100 * down_, 1000);
		landed++;
		a = 0;
		ox->beep(700, 200);
	} else {
		fuel -= MIN(fuel, 200);
		ox->beep(80, 400);
	}
}

static void draw(void)
{
	int i, px = x >> 8, py = y >> 8, q[8];

	stage(SW, SH, 0x0c0e1c);
	for (i = 0; i < 60; i++)
		box(PX(i * 7919 % SW), PY(i * 5417 % 220), 1 + i % 2, 1 + i % 2,
		    0x6a6a88);
	disc(PX(540), PY(70), PS(22), 0x4a7ac0);
	disc(PX(533), PY(64), PS(8), 0x6aa880);
	for (i = 0; i < N - 1; i++) {
		int k, p[8] = { PX(i * 20), PY(land[i]), PX(i * 20 + 20),
				PY(land[i + 1]), PX(i * 20 + 20), H,
				PX(i * 20), H };

		poly(p, 4, 0x4a4c60);
		line(p[0], p[1], p[2], p[3], 2, 0xb8bad0);
		for (k = 0; k < 3; k++)
			if (i >= pad[k] && i < pad[k] + 3 - k)
				box(p[0], p[1] - 1, p[2] - p[0], 4, 0x4fe08a);
	}
	for (i = 0; i < 3; i++)
		mid(PX(pad[i] * 20 + (3 - i) * 10), PY(land[pad[i]] + 8),
		    F_BOLD, 0x8ff0b0, "%d", 50 * (i + 1) * (i + 1));
	if (wait && !down_) {
		for (i = 0; i < 12; i++)
			disc(PX(px + (70 - wait) * cs(i * 85) / 16384 / 2),
			     PY(py + (70 - wait) * sn(i * 85) / 16384 / 2),
			     PS(4), mix(0xffb02e, 0x4a4c60, (70 - wait) * 3));
	} else {
		static const signed char s[4][2] = { {-6,-9},{6,-9},{9,3},{-9,3} };
		int c = cs(a), n = sn(a);
#define RX(u, v) PX(px + ((u) * c - (v) * n) / 16384)
#define RY(u, v) PY(py + ((u) * n + (v) * c) / 16384)

		if (burn)
			tri(RX(-4, 5), RY(-4, 5), RX(4, 5), RY(4, 5), RX(0, 14 +
			    rnd(10)), RY(0, 14 + rnd(10)), 0xffb02e);
		for (i = 0; i < 4; i++)
			q[i * 2] = RX(s[i][0], s[i][1]), q[i * 2 + 1] =
				   RY(s[i][0], s[i][1]);
		poly(q, 4, 0xe8eaf4);
		line(RX(-8, 3), RY(-8, 3), RX(-11, 12), RY(-11, 12), 2,
		     0xe8eaf4);
		line(RX(8, 3), RY(8, 3), RX(11, 12), RY(11, 12), 2, 0xe8eaf4);
	}
	say(PX(12), PY(10), F_BOLD, 0xffffff, "%d points", score);
	mid(W / 2, PY(10), F_TEXT, fuel < 200 ? 0xff7a5a : 0xb0b4d0,
	    "Fuel %d", fuel);
	rsay(PX(SW - 12), PY(10), F_BOLD, good() ? 0x4fe08a : 0xffffff,
	     "Down %d   Across %d", dy / 10, absi(dx) / 10);
	if (wait)
		mid(W / 2, PY(130), F_TITLE, 0xffffff, down_ ? "Landed" :
		    "Too hard");
	if (over) {
		ox->format(kb, sizeof(kb), "%d landings, %d points. Best %d.",
			   landed, score, most);
		ended("The fuel is gone", kb);
	}
}

APP("Lander", 700, 482, 400, 280, 20, .hold = 1, .start = start, .draw = draw,
    .act = act, .every = every);
