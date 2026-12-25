/* Ear training. */
#include "kit.h"

static struct { int level, right, all; } d = { 3, 0, 0 };
static int a, b, row, told = -1, wait, second;
static const char *const name[12] = { "Minor second", "Major second",
	"Minor third", "Major third", "Fourth", "Tritone", "Fifth",
	"Minor sixth", "Major sixth", "Minor seventh", "Major seventh",
	"Octave" };
static const u8 order[12] = { 12, 7, 4, 3, 5, 2, 9, 8, 10, 11, 1, 6 };
static const char *const song[12] = { "a shark that comes near", "Happy Birthday",
	"Greensleeves", "When the Saints", "a wedding march", "a siren",
	"Twinkle, twinkle", "", "My Bonnie", "", "", "Over the rainbow" };

static void hear(void)
{
	hush();
	play(a, PLUCK, 200, 900);
	second = 45;
}

static void ask(void)
{
	a = 52 + rnd(14);
	b = a + order[rnd(d.level)];
	told = -1;
	hear();
	redraw();
}

static void start(void)
{
	load("score", &d, sizeof(d));
	d.level = clamp(d.level, 3, 12);
	ask();
}

static void act(int k)
{
	if (k == ' ')
		hear();
	if (k == 'r') {
		d.level = 3, d.right = d.all = row = 0;
		ask();
	}
	if (k <= ID || k > ID + 12 || told >= 0)
		return;
	told = k - ID;
	d.all++;
	if (told == b - a) {
		d.right++;
		if (++row % 5 == 0 && d.level < 12)
			d.level++;
		wait = 70;
	} else {
		row = 0;
		wait = 160;
		hear();
	}
	save("score", &d, sizeof(d));
	redraw();
}

static void every(void)
{
	if (second && !--second)
		play(b, PLUCK, 200, 1000);
	if (told >= 0 && !--wait)
		ask();
	sing();
}

static void draw(void)
{
	int i, k, n = 0, w = (W - 40) / 2, h = MIN((H - 170) / 6, 48);

	say(18, 14, F_BOLD, C_TEXT, "%d of %d right", d.right, d.all);
	rsay(W - 18, 14, F_BOLD, C_TEXT2, "%d in a row", row);
	btn(' ', W / 2 - 90, 48, 180, 44, "Hear it again", 1);
	if (told < 0)
		mid(W / 2, 104, F_TEXT, C_TEXT2, "How far apart are they?");
	else if (told == b - a)
		mid(W / 2, 104, F_BOLD, 0x2f9a4a, "Yes");
	else
		mid(W / 2, 104, F_BOLD, 0xe0402f, *song[b - a - 1] ?
		    "%s, as in: %s" : "%s", name[b - a - 1], song[b - a - 1]);
	for (i = 1; i <= 12; i++) {
		int on = 0, x, y;

		for (k = 0; k < d.level; k++)
			on |= order[k] == i;
		if (!on)
			continue;
		x = 16 + n % 2 * (w + 8), y = 138 + n / 2 * h;
		n++;
		btn(ID + i, x, y, w, h - 8, name[i - 1], 0);
		if (told >= 0 && i == b - a)
			ring(x, y, w, h - 8, 12, 0x2f9a4a, 3);
		else if (told == i)
			ring(x, y, w, h - 8, 12, 0xe0402f, 3);
	}
}

APP("Intervals", 440, 460, 340, 380, 15, .start = start, .draw = draw,
    .act = act, .every = every);
