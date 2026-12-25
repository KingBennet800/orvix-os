/* A wheel that decides. */
#include "kit.h"

static char text[400] = "Pizza, Soup, Salad, Pasta, Curry, Toast";
static char name[24][24];
static int n, a, v, chosen = -1, type;

static void read_(void)
{
	const char *p = text;
	int k;

	for (n = 0; *p && n < 24; ) {
		while (*p == ' ' || *p == ',')
			p++;
		for (k = 0; *p && *p != ','; p++)
			if (k < 23)
				name[n][k++] = *p;
		while (k && name[n][k - 1] == ' ')
			k--;
		name[n][k] = 0;
		if (k)
			n++;
	}
	chosen = -1;
}

static void start(void)
{
	load("names", text, sizeof(text));
	text[sizeof(text) - 1] = 0;
	read_();
}

static int at_top(void)
{
	return n ? (int)((i64)(((768 << 8) - a) & ((TURN << 8) - 1)) * n / (TURN
			 << 8)) : -1;
}

static void act(int k)
{
	int i;

	redraw();
	if (k == ID) {
		type = !type;
		return;
	}
	if (type && k == '\n') {
		type = 0;
	} else if (type && edit(text, sizeof(text), k)) {
		read_();
		save("names", text, sizeof(text));
	} else if ((k == ' ' || k == ID + 1) && !v && n > 1) {
		v = 11000 + rnd(9000);
		chosen = -1;
		type = 0;
	} else if (k == ID + 2 && chosen >= 0) {
		text[0] = 0;
		for (i = 0; i < n; i++)
			if (i != chosen) {
				if (*text)
					strlcat(text, ", ", sizeof(text));
				strlcat(text, name[i], sizeof(text));
			}
		read_();
		save("names", text, sizeof(text));
	}
}

static void every(void)
{
	int was = at_top();

	if (!v)
		return;
	a = (a + v) & ((TURN << 8) - 1);
	v -= v / 70 + 12;
	if (at_top() != was)
		ox->beep(900, 8);
	if (v <= 0) {
		v = 0;
		chosen = at_top();
		ox->beep(700, 250);
	}
	redraw();
}

static void draw(void)
{
	int r = MIN(W - 40, H - 170) / 2, cx = W / 2, cy = 34 + r, i, k;

	for (i = 0; i < n; i++) {
		int from = (a >> 8) + i * TURN / n, to = (a >> 8) + (i + 1) *
			   TURN / n, st = 8, p[2 * 140], q = 0;
		u32 c = hsv(i * 360 / n + 12, i & 1 ? 165 : 200, 240);

		p[q++] = cx, p[q++] = cy;
		for (k = from; k < to; k += st)
			p[q++] = cx + r * cs(k) / 16384, p[q++] = cy + r *
				 sn(k) / 16384;
		p[q++] = cx + r * cs(to) / 16384, p[q++] = cy + r * sn(to) /
			 16384;
		poly(p, q / 2, c);
	}
	for (i = 0; i < n; i++) {
		int m = (a >> 8) + (2 * i + 1) * TURN / n / 2;

		mid(cx + r * 63 / 100 * cs(m) / 16384, cy + r * 63 / 100 * sn(m)
		    / 16384 - 10, i == chosen ? F_BOLD : F_TEXT, 0x201418, "%s",
		    name[i]);
	}
	ring(cx - r - 3, cy - r - 3, 2 * r + 6, 2 * r + 6, r + 3, C_TEXT, 5);
	disc(cx, cy, r / 7, C_TEXT);
	disc(cx, cy, r / 12, C_BACK);
	tri(cx - 13, cy - r - 18, cx + 13, cy - r - 18, cx, cy - r + 12,
	    C_TEXT);
	if (chosen >= 0)
		mid(cx, cy + r + 10, F_TITLE, C_ACCT, "%s", name[chosen]);
	field(ID, 16, H - 92, W - 32, text, "Names, with commas between them",
	      type);
	btn(ID + 1, W / 2 - 128, H - 48, 124, 36, "Spin", 1);
	btn(chosen >= 0 ? ID + 2 : 0, W / 2 + 4, H - 48, 124, 36, "Remove it", 0);
}

APP("Wheel", 480, 620, 340, 420, 20, .start = start, .draw = draw, .act = act,
    .every = every);
