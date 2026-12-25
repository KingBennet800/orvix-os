/* Quiet noises, all made here. */
#include "kit.h"

#define RATE 22050
static struct { int v[5]; } d = { { 160, 60, 0, 0, 0 } };
static int on = 1, t, timer, fade = 256, grab = -1, lp[8];
static u32 since, noise = 1;
static struct { int x, y, l; } drop[70];
static const char *const name[5] = { "Rain", "Wind", "Sea", "Fire", "Hum" };

static int white(void)
{
	noise ^= noise << 13, noise ^= noise >> 17, noise ^= noise << 5;
	return (int)(noise & 0xffff) - 32768;
}

static int sample(void)
{
	static int crack, drip, wv, sv;
	int n = white(), s = 0;

	if (t % 64 == 0) {
		wv = 90 + sn(t / 640) / 260 + sn(t / 270) / 400;
		sv = sn(t / 160) / 128;
		sv = sv > 0 ? sv * sv / 64 + 20 : 20;
	}
	t++;
	/* Rain: noise without its lows, and a drop now and then. */
	lp[0] += (n - lp[0]) / 3, lp[1] += (lp[0] - lp[1]) / 12;
	if (!(noise >> 8 & 2047))
		drip = 5000;
	drip -= drip / 60;
	s += ((lp[0] - lp[1]) / 5 + drip * sn(t * 90) / 32768) * d.v[0] / 256;
	/* Wind: a low noise, whose height comes and goes. */
	lp[2] += (n - lp[2]) * MAX(wv, 12) / 4000;
	lp[3] += (lp[2] - lp[3]) * MAX(wv, 12) / 3000;
	s += lp[3] * 5 / 2 * d.v[1] / 256;
	/* The sea: the same, in waves. */
	lp[4] += (n - lp[4]) / 9;
	s += lp[4] * sv / 300 * d.v[2] / 256;
	/* Fire: a rumble and crackling. */
	lp[5] += (n - lp[5]) / 60;
	if (!(noise >> 9 & 1023))
		crack = 26000;
	crack = crack * 15 / 17;
	s += (lp[5] * 2 + crack / 2 * (n / 256) / 128) * d.v[3] / 256;
	s += (sn(t * 5 / 2) + sn(t * 101 / 40) + sn(t * 5)) / 9 * d.v[4] / 256;
	return clamp(s * fade / 256, -32000, 32000);
}

static void start(void)
{
	load("mix", &d, sizeof(d));
	since = ox->ms();
}

static void every(void)
{
	static short buf[512];
	static int have;
	int i;
	u32 gone = (ox->ms() - since) / 1000;

	fade = timer && gone > (u32)timer * 60 ? MAX(256 - (int)(gone - (u32)
	       timer * 60) * 4, 0) : 256;
	for (; on;) {
		if (!have)
			for (i = 0; i < 256; i++)
				buf[i * 2] = buf[i * 2 + 1] = (short)sample();
		have = 1;
		if (ox->sound(buf, 256, RATE) != 256)
			break;
		have = 0;
	}
	if (++i, ox->ms() / 40 != (ox->ms() - 15) / 40)
		redraw();
}

static void act(int k)
{
	redraw();
	if (k == ' ') on = !on;
	if (k == 't') {
		timer = timer == 0 ? 30 : timer == 30 ? 60 : 0;
		since = ox->ms();
	}
}

static void move(int x, int y)
{
	(void)y;
	if (grab < 0)
		return;
	d.v[grab] = clamp((x - 90) * 256 / MAX(W - 120, 1), 0, 256);
	redraw();
}

static void down(int x, int y)
{
	int i = (y - (H - 250)) / 38;

	grab = y > H - 250 && i < 5 ? i : -1;
	move(x, y);
}

static void up(int x, int y)
{
	(void)x; (void)y;
	grab = -1;
	save("mix", &d, sizeof(d));
}

static void draw(void)
{
	int i, top = H - 262, x;

	for (i = 0; i < 12; i++)
		box(0, i * top / 12, W, top / 12 + 1, mix(0x24364e, 0x6a86a0, i *
							  20));
	for (i = 0; i < 9; i++)
		disc(W * i / 8, 8 + i * 37 % 22, 34, 0x46586e);
	for (i = 0; i < 70 && on; i++) {
		if (drop[i].y > top || !drop[i].l)
			drop[i].x = rnd(MAX(W, 1)), drop[i].y = -rnd(60),
			drop[i].l = 8 + rnd(10);
		drop[i].y += drop[i].l;
		if (i < d.v[0] * 70 / 256 && drop[i].y < top - 12)
			line(drop[i].x, drop[i].y, drop[i].x - d.v[1] / 40,
			     drop[i].y + drop[i].l, 1, 0xb8d8f0);
	}
	if (d.v[3])
		for (i = 0; i < 5; i++)
			tri(W - 90 + i * 9, top, W - 70 + i * 9, top, W - 80 + i *
			    9 + rnd(5), top - 14 - rnd(6 + d.v[3] / 6), i & 1 ?
			    0xffb02e : 0xff7a2e);
	box(0, top, W, H - top, C_BACK);
	for (i = 0; i < 5; i++) {
		int y = H - 250 + i * 38, w = W - 120, at = w * d.v[i] / 256;

		say(18, y + 8, F_TEXT, C_TEXT, "%s", name[i]);
		rbox(90, y + 16, w, 6, 3, C_CHIP);
		if (at > 4)
			rbox(90, y + 16, at, 6, 3, C_FILL);
		disc(90 + at, y + 19, 9, C_FILL);
	}
	x = chip(' ', 16, H - 46, on ? "Quiet" : "Play", 0);
	chip('t', x, H - 46, timer == 30 ? "Half an hour" : timer ? "An hour" :
	     "No timer", timer > 0);
}

APP("Rain", 460, 470, 320, 380, 15, .start = start, .draw = draw, .act = act,
    .every = every, .down = down, .move = move, .up = up);
