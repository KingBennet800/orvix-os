/* A sequencer. */
#include "kit.h"

#define ROWS 10
static struct { ox_u16 p[4][ROWS]; int bpm; } d = { { { 0x1111, 0x1010, 0x5555,
	0x0080, 0x0101, 0x0040, 0x0410, 0x1004, 0x0201, 0x0000 } }, 112 };
static int now, step, on, paint = -1, lit;
static u32 due;
static const char *const name[ROWS] = { "Kick", "Snare", "Hat", "Clap", "C bass",
	"G bass", "A", "E", "G", "C" };

static void start(void)
{
	load("patterns", &d, sizeof(d));
}

static void hit(int r)
{
	static const u8 n[6] = { 36, 43, 69, 64, 67, 72 };

	switch (r) {
	case 0: play(36, KICK, 230, 260); break;
	case 1: play(60, SNARE, 170, 180); break;
	case 2: play(60, HAT, 90, 60); break;
	case 3: play(60, NOISE, 110, 110); break;
	default: play(n[r - 4], r < 6 ? SAW : PLUCK, r < 6 ? 110 : 150, r < 6 ?
		      220 : 500);
	}
}

static void every(void)
{
	int r, gap = 15000 / d.bpm;
	u32 t = ox->ms();

	if (on && (int)(t - due) >= 0) {
		due += (u32)gap;
		if ((int)(t - due) > 200)
			due = t + (u32)gap;
		for (r = 0; r < ROWS; r++)
			if (d.p[now][r] >> step & 1)
				hit(r);
		lit = step;
		step = (step + 1) % 16;
		redraw();
	}
	sing();
}

static void act(int k)
{
	redraw();
	if (k == ' ') {
		on = !on;
		step = 0;
		due = ox->ms();
		if (!on)
			hush();
	}
	if (k == OX_UP || k == '+') d.bpm = MIN(d.bpm + 4, 200);
	if (k == OX_DOWN || k == '-') d.bpm = MAX(d.bpm - 4, 60);
	if (k >= '1' && k <= '4') now = k - '1';
	if (k == 'n') memset(d.p[now], 0, sizeof(d.p[now]));
	if (k == 'r') {
		int r, i;

		for (r = 0; r < ROWS; r++)
			for (d.p[now][r] = 0, i = 0; i < 16; i++)
				if (r == 0 ? i % 4 == 0 : r == 1 ? i % 8 == 4 :
				    !rnd(r == 2 ? 2 : 6))
					d.p[now][r] |= (ox_u16)(1 << i);
	}
	save("patterns", &d, sizeof(d));
}

static int under(int x, int y)
{
	int c = (x - GX) / GS, r = (y - 56) / GY;

	return x < GX || y < 56 || c > 15 || r >= ROWS ? -1 : r * 16 + c;
}

static void down(int x, int y)
{
	int s = under(x, y), r = (y - 56) / GY;

	paint = -1;
	if (s >= 0) {
		paint = !(d.p[now][s / 16] >> s % 16 & 1);
		d.p[now][s / 16] ^= (ox_u16)(1 << s % 16);
		if (paint && !on)
			hit(s / 16);
	} else if (y > 56 && r < ROWS) {
		hit(r);
	}
	redraw();
}

static void move(int x, int y)
{
	int s = under(x, y);

	if (s < 0 || paint < 0 || (d.p[now][s / 16] >> s % 16 & 1) == paint)
		return;
	d.p[now][s / 16] ^= (ox_u16)(1 << s % 16);
	redraw();
}

static void up(int x, int y)
{
	(void)x; (void)y;
	paint = -1;
	save("patterns", &d, sizeof(d));
}

static void draw(void)
{
	int r, c, x;
	char t[2] = "1";

	x = chip(' ', 14, 11, on ? "Stop" : "Play", on);
	x = chip('-', x, 11, "-", 0);
	ox->format(kb, sizeof(kb), "%d a minute", d.bpm);
	say(x + 2, 17, F_TEXT, C_TEXT, "%d a minute", d.bpm);
	x = chip('+', x + ox->text_w(kb, F_TEXT) + 10, 11, "+", 0);
	for (r = 0; r < 4; r++) {
		t[0] = (char)('1' + r);
		x = chip('1' + r, x, 11, t, now == r);
	}
	x = chip('r', x, 11, "Surprise", 0);
	chip('n', x, 11, "Clear", 0);
	GX = 74;
	GS = (W - GX - 12) / 16;
	GY = (H - 68) / ROWS;
	for (r = 0; r < ROWS; r++) {
		say(16, 56 + r * GY + GY / 2 - 10, F_TEXT, C_TEXT2, "%s",
		    name[r]);
		for (c = 0; c < 16; c++) {
			int i = d.p[now][r] >> c & 1, hot = on && c == lit;
			u32 k = hsv(r * 33 + 10, 180, 240);

			rbox(GX + c * GS + 2, 56 + r * GY + 2, GS - 4, GY - 4, 7,
			     i ? hot ? mix(k, 0xffffff, 130) : k : hot ?
			     mix(C_CHIP, C_ACC, 60) : c / 4 & 1 ? C_CHIP :
			     C_FIELD);
		}
	}
}

APP("Loops", 720, 460, 600, 360, 15, .start = start, .draw = draw, .act = act,
    .every = every, .down = down, .move = move, .up = up);
