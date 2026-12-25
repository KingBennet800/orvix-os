/* Breathing. */
#include "kit.h"

static struct { int how, tone, total; } d = { 0, 1, 0 };
static const u8 beat[3][4] = { { 5, 0, 5, 0 }, { 4, 4, 4, 4 }, { 4, 7, 8, 0 } };
static const char *const hn[3] = { "Even", "Square", "4-7-8" };
static const char *const pn[4] = { "Breathe in", "Hold", "Breathe out", "Hold" };
static int on, part, t, rounds, ms;

static void start(void) { load("breath", &d, sizeof(d)); }

static void act(int k)
{
	redraw();
	if (k == ' ' || k == ID || k == '\n') {
		on = !on;
		part = t = 0;
		if (on) rounds = ms = 0;
		else d.total += ms / 1000;
		if (on && d.tone) play(52, SINE, 60, 4000);
		if (!on) hush();
	}
	if (k >= '1' && k <= '3') d.how = k - '1', part = t = 0;
	if (k == 's') d.tone = !d.tone;
	save("breath", &d, sizeof(d));
}

static void closed(void)
{
	if (on) {
		d.total += ms / 1000;
		save("breath", &d, sizeof(d));
	}
}

static void every(void)
{
	static u32 was;
	u32 now = ox->ms();
	int dt = (int)(now - was);

	was = now;
	sing();
	if (!on || dt > 500)
		return;
	t += dt, ms += dt;
	while (!beat[d.how][part] || t >= beat[d.how][part] * 1000) {
		t -= beat[d.how][part] * 1000;
		part = (part + 1) & 3;
		if (!part) rounds++;
		if (d.tone && beat[d.how][part])
			play(part == 0 ? 52 : part == 2 ? 45 : 57, SINE, part & 1
			     ? 30 : 60, beat[d.how][part] * 900);
	}
	redraw();
}

static void draw(void)
{
	int i, x = 14, all = beat[d.how][part] * 1000, big, lo, r, cy = H / 2 -
		14, v;

	box(0, 0, W, H, 0x12304a);
	for (i = 0; i < 3; i++)
		x = chip('1' + i, x, 11, hn[i], d.how == i);
	chip('s', W - 74, 11, "Tones", d.tone);
	big = MIN(W, H - 130) / 2 - 10, lo = big * 2 / 5;
	v = all ? t * 512 / all : 0;		/* half a turn, so it is soft */
	v = (16384 - cs(v)) / 128;
	if (!on) v = 0;
	else if (part == 1) v = 256;
	else if (part == 2) v = 256 - v;
	else if (part == 3) v = 0;
	r = lo + (big - lo) * v / 256;
	for (i = 4; i >= 0; i--)
		disc(W / 2, cy, r * (6 + i) / 10, mix(0x1b4a66, 0x7ae0d0, 256 - i
		     * 52));
	mid(W / 2, cy - 14, F_TITLE, 0x0c2436, "%s", on ? pn[part] : "Ready?");
	if (on)
		mid(W / 2, cy + 14, F_BOLD, 0x0c2436, "%d", beat[d.how][part] - t
		    / 1000);
	btn(ID, W / 2 - 60, H - 78, 120, 36, on ? "Enough" : "Begin", 1);
	mid(W / 2, H - 32, F_TEXT, 0x9ac4d8, "%d:%02d   %d breaths   %d minutes "
	    "in all", ms / 60000, ms / 1000 % 60, rounds, (d.total + (on ? ms /
	    1000 : 0)) / 60);
}

APP("Breathe", 440, 480, 340, 340, 20, .start = start, .draw = draw,
    .act = act, .every = every, .closed = closed);
