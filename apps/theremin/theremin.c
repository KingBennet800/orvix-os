/* A theremin: one voice, that follows. */
#include "kit.h"

#define RATE 22050
static int on, hz256 = 440 * 256, loud, to_hz, to_loud, wobble = 1, scale, kind,
	   t, trail[80][2];
static u32 phase;
static const char *const sname[4] = { "Sliding", "Every key", "Major",
				      "Five notes" };

static int hz_of(int note256)		/* 256 to a half tone; in 256ths */
{
	static const ox_u16 up[13] = { 16384, 17358, 18390, 19484, 20643, 21870,
		23170, 24548, 26008, 27554, 29193, 30929, 32768 };
	int n = note256 >> 8, f = note256 & 255, o = n / 12, k = n % 12,
	    v = up[k] + (up[k + 1] - up[k]) * f / 256;

	return (int)((i64)4186 * v >> 14) << o;		/* C0 is 16.35 Hz */
}

static void aim(int x, int y)
{
	static const u8 maj[7] = { 0, 2, 4, 5, 7, 9, 11 }, five[5] = { 0, 2, 4, 7,
								      9 };
	int n = 36 * 256 + clamp(x, 0, W) * (48 * 256) / MAX(W, 1);

	if (scale == 1)
		n = (n + 128) & ~255;
	if (scale == 2) {
		int i = clamp(x, 0, W) * 28 / MAX(W, 1);

		n = (36 + i / 7 * 12 + maj[i % 7]) * 256;
	}
	if (scale == 3) {
		int i = clamp(x, 0, W) * 20 / MAX(W, 1);

		n = (36 + i / 5 * 12 + five[i % 5]) * 256;
	}
	to_hz = hz_of(n - 12 * 256);
	to_loud = clamp((H - 50 - y) * 9000 / MAX(H - 50, 1) + 600, 0, 9000);
	memmove(trail + 1, trail, sizeof(trail) - 8);
	trail[0][0] = x, trail[0][1] = y;
	redraw();
}

static void down(int x, int y)
{
	if (y > H - 50)
		return;
	on = 1;
	memset(trail, 0, sizeof(trail));
	aim(x, y);
	if (!loud)
		hz256 = to_hz;
}

static void move(int x, int y) { if (on) aim(x, y); }
static void up(int x, int y) { (void)x; (void)y; on = 0; to_loud = 0; redraw(); }

static void act(int k)
{
	if (k == 'v') wobble = !wobble;
	if (k == 's') scale = (scale + 1) % 4;
	if (k == 'k') kind = (kind + 1) % 3;
	redraw();
}

static void every(void)
{
	static short buf[512 * 2];
	static int quiet;
	int i;

	if (!on && !loud) {
		if (quiet > 6)
			return;
		quiet++;
	} else {
		quiet = 0;
	}
	for (;;) {
		u32 was = phase;
		int l0 = loud, h0 = hz256, t0 = t;

		for (i = 0; i < 256; i++) {
			int s, h = hz256;

			hz256 += (to_hz - hz256) / 220;
			loud += (to_loud - loud) / 160 + sgn(to_loud - loud);
			t++;
			if (wobble)
				h += h / 256 * (sn(t * 7 * 1024 / RATE) / 2048) /
				     2;
			phase += (u32)(((u64)(u32)h << 24) / RATE);
			s = kind == 0 ? sn((int)(phase >> 22)) : kind == 1 ?
			    (sn((int)(phase >> 22)) * 3 + sn((int)(phase >> 21))
			     + sn((int)(phase >> 22) * 3)) / 5 : ((int)(phase >>
			    17) - 16384) * 2 / 3;
			s = s * loud / 16384;
			buf[i * 2] = buf[i * 2 + 1] = (short)s;
		}
		if (ox->sound(buf, 256, RATE) == 256)
			continue;
		phase = was, loud = l0, hz256 = h0, t = t0;
		break;
	}
	if (loud < 4 && !on)
		loud = 0;
}

static void draw(void)
{
	int i, x, h = H - 50;

	for (i = 0; i < 16; i++)
		box(0, i * h / 16, W, h / 16 + 1, mix(0x2a1060, 0x0c0620, i *
						      16));
	for (i = 0; i < 48; i++)
		if (i % 12 == 0)
			box(i * W / 48, 0, 1, h, 0x5a3aa0);
	for (i = 1; i < 80 && trail[i][0]; i++)
		line(trail[i - 1][0], trail[i - 1][1], trail[i][0], trail[i][1],
		     3, mix(0x1a0c40, 0x7df9ff, 240 - i * 3));
	if (on) {
		abox(mx - 24, my - 24, 48, 48, 24, 0x7df9ff, 60);
		disc(mx, my, 10, 0xffffff);
		say(14, 12, F_BOLD, 0xffffff, "%d Hz", to_hz / 256);
	} else {
		mid(W / 2, h / 2 - 10, F_TEXT, 0xb0a0e0,
		    "Hold the button, and move");
	}
	x = chip('s', 14, H - 41, sname[scale], 0);
	x = chip('k', x, H - 41, kind == 0 ? "Soft" : kind == 1 ? "Full" :
		 "Sharp", 0);
	chip('v', x, H - 41, "Tremble", wobble);
}

APP("Theremin", 640, 420, 320, 240, 10, .draw = draw, .act = act,
    .every = every, .down = down, .move = move, .up = up);
