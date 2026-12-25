/* A metronome. */
#include "kit.h"

static struct { int bpm, bar, sub; } d = { 100, 4, 1 };
static int on, beat, flash;
static u32 due, last, taps[6];
static int nt;

static void start(void) { load("speed", &d, sizeof(d)); }

static const char *word(int b)
{
	return b < 60 ? "Largo" : b < 76 ? "Adagio" : b < 108 ? "Andante" : b <
	       120 ? "Moderato" : b < 156 ? "Allegro" : b < 176 ? "Vivace" :
	       "Presto";
}

static void speed(int v)
{
	d.bpm = clamp(v, 30, 240);
	save("speed", &d, sizeof(d));
	redraw();
}

static void act(int k)
{
	redraw();
	if (k == ' ') {
		on = !on;
		beat = 0;
		due = last = ox->ms();
	}
	if (k == OX_UP || k == OX_RIGHT) speed(d.bpm + 1);
	if (k == OX_DOWN || k == OX_LEFT) speed(d.bpm - 1);
	if (k == OX_PGUP) speed(d.bpm + 10);
	if (k == OX_PGDN) speed(d.bpm - 10);
	if (k == 'b') d.bar = d.bar % 9 + 1, speed(d.bpm);
	if (k == 's') d.sub = d.sub % 4 + 1, speed(d.bpm);
	if (k == 't') {
		u32 t = ox->ms();

		play(84, SQUARE, 60, 25);
		if (nt && t - taps[nt - 1] > 2200)
			nt = 0;
		if (nt == 6)
			memmove(taps, taps + 1, 5 * 4), nt--;
		taps[nt++] = t;
		if (nt > 1)
			speed((int)(60000 * (u32)(nt - 1) / MAX(t - taps[0],
								1)));
	}
}

static void wheel(int n) { speed(d.bpm + n); }

static void every(void)
{
	int gap = 60000 / d.bpm / d.sub;

	if (flash)
		flash--;
	if (on) {
		redraw();
		if ((int)(ox->ms() - due) >= 0) {
			last = due;
			due += (u32)gap;
			if (beat % d.sub)
				play(72, SQUARE, 45, 25);
			else if (beat == 0)
				play(91, SQUARE, 130, 50), flash = 8;
			else
				play(79, SQUARE, 100, 40), flash = 5;
			beat = (beat + 1) % (d.bar * d.sub);
		}
	}
	sing();
}

static void draw(void)
{
	int cx = W / 2, by = H - 128, l = by - 40, i, a, x, y, whole = 60000 /
		d.bpm, at = beat ? (beat - 1) / d.sub : d.bar - 1;
	int part = on ? (int)(ox->ms() - last) + ((beat + d.sub * d.bar - 1) %
		   d.sub) * (whole / d.sub) : whole / 2;

	a = sn(part * 512 / whole + 256) / 100;	/* there and back */
	if (at & 1)
		a = -a;
	if (!on)
		a = 0;
	i = (l < 220 ? l : 220);
	tri(cx, by - i * 11 / 10, cx - 90, by + 16, cx + 90, by + 16, C_CHIP);
	rbox(cx - 100, by + 8, 200, 18, 8, C_FILL);
	x = cx + i * sn(a) / 16384, y = by - i * cs(a) / 16384;
	line(cx, by, x, y, 5, C_TEXT);
	{
		int w = i * (250 - d.bpm) / 260 + 20;

		disc(cx + w * sn(a) / 16384, by - w * cs(a) / 16384, 13,
		     flash ? 0xffb02e : C_ACC);
	}
	disc(cx, by, 7, C_TEXT);
	zone(' ', cx - 110, 20, 220, by);
	say(20, 14, F_DIGITS, C_TEXT, "%d", d.bpm);
	say(22, 74, F_TEXT, C_TEXT2, "%s", word(d.bpm));
	for (i = 0; i < d.bar; i++)
		disc(W - 24 - (d.bar - 1 - i) * 20, 34, 7, on && i == at ? i ?
		     C_ACC : 0xffb02e : C_CHIP);
	x = chip(' ', 16, H - 84, on ? "Stop" : "Start", on);
	x = chip(OX_DOWN, x, H - 84, "-", 0);
	x = chip(OX_UP, x, H - 84, "+", 0);
	chip('t', x, H - 84, "Tap", 0);
	ox->format(kb, sizeof(kb), "%d in a bar", d.bar);
	x = chip('b', 16, H - 44, kb, 0);
	chip('s', x, H - 44, d.sub == 1 ? "Quarters" : d.sub == 2 ? "Eighths" :
	     d.sub == 3 ? "Triplets" : "Sixteenths", 0);
}

APP("Metronome", 380, 480, 320, 400, 15, .start = start, .draw = draw,
    .act = act, .every = every, .wheel = wheel);
