/* Points. */
#include "kit.h"

static struct { int n; struct { char t[16]; int p; } s[6]; int len; struct {
	signed char who; short by; } log[300]; } d;
static int more, name = -1;

static void start(void)
{
	int i;

	if (load("score", &d, sizeof(d)))
		return;
	d.n = 2;
	for (i = 0; i < 6; i++)
		ox->format(d.s[i].t, 16, "Player %d", i + 1);
}

static void give(int i, int by)
{
	if (d.len == 300)
		memmove(d.log, d.log + 1, sizeof(d.log[0]) * 299), d.len--;
	d.log[d.len].who = (signed char)i;
	d.log[d.len++].by = (short)by;
	d.s[i].p += by;
	more = 0;
	ox->beep(by > 0 ? 620 + i * 60 : 260, 40);
}

static void act(int k)
{
	int i;

	redraw();
	if (k >= ID && k < ID + 6) {
		if (name >= 0) name = -1;
		else give(k - ID, more ? more : 1);
	} else if (k >= ID + 10 && k < ID + 16) give(k - ID - 10, more ? -more :
							 -1);
	else if (k >= ID + 20 && k < ID + 26) name = k - ID - 20;
	else if (k == ID + 30) {
		if (d.len) {
			d.len--;
			d.s[d.log[d.len].who].p -= d.log[d.len].by;
		}
	} else if (k == ID + 31) {
		for (i = 0; i < 6; i++) d.s[i].p = 0;
		d.len = 0;
	} else if (k == ID + 32) d.n = MIN(d.n + 1, 6);
	else if (k == ID + 33) d.n = MAX(d.n - 1, 2);
	else if (name >= 0) {
		if (k == '\n') name = -1;
		else edit(d.s[name].t, 14, k);
	} else if (k >= '0' && k <= '9') more = (more * 10 + k - '0') % 1000;
	else if (k == '\b') more /= 10;
	save("score", &d, sizeof(d));
}

static void draw(void)
{
	static const u32 col[6] = { 0xe0503a, 0x2a6fd8, 0x2f9a5a, 0xc08a1a,
				    0x8a4ad0, 0x2a9aa8 };
	int i, k, x = 14, cols = d.n <= 3 ? d.n : (d.n + 1) / 2, rows = d.n <= 3 ?
		1 : 2, w = (W - 16) / cols, h = (H - 60) / rows, top = -9999;

	for (i = 0; i < d.n; i++)
		top = MAX(top, d.s[i].p);
	x = chip(ID + 30, x, 11, "Undo", 0);
	x = chip(ID + 33, x, 11, "-", 0);
	say(x + 2, 17, F_TEXT, C_TEXT, "%d sides", d.n);
	x = chip(ID + 32, x + 60, 11, "+", 0);
	x = chip(ID + 31, x, 11, "Begin again", 0);
	if (more)
		rsay(W - 18, 15, F_BOLD, C_ACCT, "Next: %d points", more);
	else
		rsay(W - 18, 17, F_TEXT, C_TEXT3, "Type a number for more");
	for (i = 0; i < d.n; i++) {
		int x0 = 8 + i % cols * w, y0 = 52 + i / cols * h, sum = 0, lo =
			0, hi = 1, lx = 0, ly = 0, n = 0;
		char t[12];

		rbox(x0 + 4, y0 + 4, w - 8, h - 8, 18, col[i]);
		zone(ID + i, x0 + 4, y0 + 4, w - 8, h - 8);
		mid(x0 + w / 2, y0 + 18, F_BOLD, 0xffffff, name == i ? "%s_" :
		    "%s", d.s[i].t);
		zone(ID + 20 + i, x0 + w / 4, y0 + 10, w / 2, 34);
		if (d.s[i].p == top && d.len)
			mid(x0 + w / 2, y0 + 40, F_TEXT, 0xffe9a0, "ahead");
		ox->format(t, sizeof(t), "%d", d.s[i].p);
		mid(x0 + w / 2, y0 + h / 2 - 26, F_DIGITS, 0xffffff, "%s", t);
		for (k = 0; k < d.len; k++) {
			if (d.log[k].who == i)
				sum += d.log[k].by;
			lo = MIN(lo, sum), hi = MAX(hi, sum);
		}
		for (k = sum = 0; k < d.len; k++) {
			int px, py;

			if (d.log[k].who == i)
				sum += d.log[k].by;
			if (d.len > 60 && k % (d.len / 60 + 1))
				continue;
			px = x0 + 24 + (w - 90) * k / MAX(d.len - 1, 1);
			py = y0 + h - 24 - (sum - lo) * 24 / (hi - lo);
			if (n++)
				line(lx, ly, px, py, 2, mix(col[i], 0xffffff,
				     150));
			lx = px, ly = py;
		}
		rbox(x0 + w - 52, y0 + h - 48, 34, 32, 10, mix(col[i], 0, 50));
		mid(x0 + w - 35, y0 + h - 43, F_BOLD, 0xffffff, "-");
		zone(ID + 10 + i, x0 + w - 52, y0 + h - 48, 34, 32);
	}
}

APP("Score", 600, 400, 480, 300, .start = start, .draw = draw, .act = act);
