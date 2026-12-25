/* A type scale. */
#include "kit.h"

static struct { int base, r; } d = { 16, 3 };
static const struct { const char *name; int v; } ratio[8] = {
	{ "Minor second", 1067 }, { "Major second", 1125 }, { "Minor third", 1200 },
	{ "Major third", 1250 }, { "Perfect fourth", 1333 }, { "Tritone", 1414 },
	{ "Perfect fifth", 1500 }, { "Golden section", 1618 } };
static const char *const step[9] = { "xs", "sm", "base", "lg", "xl", "2xl",
				     "3xl", "4xl", "5xl" };

static void start(void) { load("scale", &d, sizeof(d)); }

static int size(int i)				/* in thousandths of a pixel */
{
	i64 v = d.base * 1000;
	int k;

	for (k = 2; k < i; k++) v = v * ratio[d.r].v / 1000;
	for (k = i; k < 2; k++) v = v * 1000 / ratio[d.r].v;
	return (int)v;
}

static int tall(int px)				/* on a grid of 4 */
{
	int t = px * (px < 20000 ? 150 : px < 34000 ? 130 : 112) / 100000;

	return (t + 3) / 4 * 4;
}

static void act(int k)
{
	redraw();
	if (k == OX_UP || k == '+') d.base = MIN(d.base + 1, 24);
	if (k == OX_DOWN || k == '-') d.base = MAX(d.base - 1, 10);
	if (k == OX_RIGHT || k == 'r') d.r = (d.r + 1) % 8;
	if (k == OX_LEFT) d.r = (d.r + 7) % 8;
	if (k == 's') {
		static char t[900];
		int i, n;

		strlcpy(t, ":root {\n", sizeof(t));
		for (i = 0; i < 9; i++) {
			int rem = size(i) / 16;

			n = (int)strlen(t);
			ox->format(t + n, (int)sizeof(t) - n, "  --text-%s: "
				   "%d.%03drem; --leading-%s: %dpx;\n", step[i],
				   rem / 1000, rem % 1000, step[i],
				   tall(size(i)));
		}
		strlcat(t, "}\n", sizeof(t));
		ox->notice(ox->write("scale.css", t, (int)strlen(t)) > 0 ?
			   "It is in Files, Apps, Type Scale: scale.css" :
			   "There is no room for it.");
	}
	save("scale", &d, sizeof(d));
}

static void wheel(int n) { act(n > 0 ? OX_UP : OX_DOWN); }

/* An A of any size, since there are only three real ones here. */
static void letter(int x, int y, int px, u32 c)
{
	int w = px * 66 / 100, t = MAX(px / 9, 1);

	line(x, y, x + w / 2, y - px * 7 / 10, t, c);
	line(x + w / 2, y - px * 7 / 10, x + w, y, t, c);
	line(x + w / 6, y - px / 4, x + w * 5 / 6, y - px / 4, t, c);
}

static void draw(void)
{
	int i, x = 14, y = H - 14;

	x = chip('-', x, 11, "-", 0);
	say(x + 2, 17, F_BOLD, C_TEXT, "%d px", d.base);
	x = chip('+', x + 56, 11, "+", 0);
	x = chip('r', x, 11, ratio[d.r].name, 0);
	say(x + 2, 17, F_TEXT, C_TEXT2, "%d.%03d", ratio[d.r].v / 1000,
	    ratio[d.r].v % 1000);
	chip('s', W - 70, 11, "Save", 0);
	for (i = 0; i < 9; i++) {
		int px = size(i), h = MAX(px * 8 / 10000, 24), rem = px / 16;

		if (y - h < 56)
			break;
		box(14, y + 1, W - 28, 1, C_LINE);
		say(18, y - 20, F_BOLD, i == 2 ? C_ACCT : C_TEXT, "%s", step[i]);
		say(66, y - 20, F_TEXT, C_TEXT2, "%d.%d px", px / 1000, px % 1000
		    / 100);
		say(148, y - 20, F_TEXT, C_TEXT2, "%d.%03d rem", rem / 1000, rem %
		    1000);
		say(248, y - 20, F_TEXT, C_TEXT3, "/ %d", tall(px));
		for (x = 310; x + px * 7 / 10000 < W - 14 && x < 310 + px * 32 /
		     10000; x += px * 8 / 10000)
			letter(x, y - 3, px / 1000, i == 2 ? C_ACC : C_TEXT);
		y -= h + 6;
	}
}

APP("Type Scale", 640, 470, 470, 360, .start = start, .draw = draw,
    .act = act, .wheel = wheel);
