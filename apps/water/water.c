/* Water. */
#include "kit.h"

static struct { int goal, size, day, had[7], last; } d = { 8, 250, 0, { 0 }, 0 };
static int t, level;

static void turn(void)				/* a new day */
{
	int i, n = today() - d.day;

	if (!n)
		return;
	n = n < 0 || n > 7 ? 7 : n;
	for (i = 0; i < 7; i++)
		d.had[i] = i + n < 7 ? d.had[i + n] : 0;
	d.day = today();
}

static void start(void) { load("water", &d, sizeof(d)); turn(); }

static int minutes(void)
{
	struct ox_time c;

	ox->clock(&c);
	return today() * 1440 + c.hour * 60 + c.min;
}

static void act(int k)
{
	redraw();
	turn();
	if (k == ' ' || k == ID || k == '+') {
		d.had[6]++;
		d.last = minutes();
		play(79, SINE, 90, 120);
		if (d.had[6] == d.goal) play(84, PLUCK, 130, 500);
	}
	if ((k == '-' || k == '\b') && d.had[6]) d.had[6]--;
	if (k == OX_UP || k == ID + 1) d.goal = MIN(d.goal + 1, 20);
	if (k == OX_DOWN || k == ID + 2) d.goal = MAX(d.goal - 1, 1);
	if (k == 's') d.size = d.size >= 500 ? 150 : d.size + 50;
	save("water", &d, sizeof(d));
}

static void every(void)
{
	int want = clamp(d.had[6] * 1000 / d.goal, 0, 1000);

	sing();
	t++;
	level += (want - level) / 12 + sgn(want - level);
	if (t % 3 == 0)
		redraw();
}

static void draw(void)
{
	int i, gx = 40, gy = 30, gw = W / 2 - 60, gh = H - 100, top, x, bh, bx = W
		/ 2 + 20, bw = (W / 2 - 40) / 7, m;

	rbox(gx, gy, gw, gh, 22, mix(C_BACK, 0x5ac8f0, 40));
	top = gy + gh - 8 - (gh - 30) * level / 1000;
	if (level > 5) {
		rbox(gx + 8, top + 8, gw - 16, gy + gh - 16 - top, 14, 0x3a9ee8);
		for (x = 0; x < gw - 16; x += 4)
			box(gx + 8 + x, top + sn(x * 5 + t * 9) / 3600, 4, 22,
			    0x3a9ee8);
	}
	ring(gx, gy, gw, gh, 22, mix(C_BACK, 0x3a8ad0, 130), 4);
	mid(gx + gw / 2, gy + gh / 2 - 20, F_DIGITS, level > 560 ? 0xffffff :
	    C_TEXT, "%d", d.had[6]);
	mid(gx + gw / 2, gy + gh / 2 + 34, F_TEXT, level > 480 ? 0xffffff :
	    C_TEXT2, "of %d glasses", d.goal);
	zone(ID, gx, gy, gw, gh);
	btn('+', gx, H - 56, gw - 50, 36, "One more", 1);
	btn('-', gx + gw - 42, H - 56, 42, 36, "-", 0);
	say(bx, 26, F_TITLE, C_TEXT, "%d.%02d liters", d.had[6] * d.size / 1000,
	    d.had[6] * d.size / 10 % 100);
	m = minutes() - d.last;
	say(bx, 58, F_TEXT, C_TEXT2, !d.last || m > 1440 ? "None yet today" :
	    d.had[6] >= d.goal ? "That is enough for today" : m > 90 ?
	    "It is time for one" : m < 1 ? "Just now" : "The last %d min ago", m);
	bh = H - 230;
	for (i = 0; i < 7; i++) {
		int h = MIN(d.had[i], d.goal) * bh / d.goal;

		x = bx + i * bw;
		rbox(x + 2, 96, bw - 6, bh, 7, C_CHIP);
		if (h > 6)
			rbox(x + 2, 96 + bh - h, bw - 6, h, 7, d.had[i] >= d.goal
			     ? 0x3a9ee8 : 0x9accf0);
		mid(x + bw / 2 - 1, 100 + bh, F_TEXT, i == 6 ? C_ACCT : C_TEXT3,
		    "%c", day_name[weekday(today() - 6 + i)][0]);
	}
	x = chip(ID + 2, bx - 4, H - 92, "-", 0);
	say(x + 2, H - 86, F_TEXT, C_TEXT, "%d a day", d.goal);
	chip(ID + 1, x + 72, H - 92, "+", 0);
	ox->format(kb, sizeof(kb), "A glass is %d ml", d.size);
	chip('s', bx - 4, H - 52, kb, 0);
}

APP("Water", 520, 440, 440, 360, 20, .start = start, .draw = draw,
    .act = act, .every = every);
