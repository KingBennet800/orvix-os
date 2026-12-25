/* The bill. */
#include "kit.h"

static struct { char t[12]; int tip, people, round_, share[12]; } d = { "48.60",
	15, 2, 0, { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } };

static void start(void) { load("bill", &d, sizeof(d)); }

static void act(int k)
{
	int i;

	redraw();
	if (k == OX_UP || k == ID) d.people = MIN(d.people + 1, 12);
	else if (k == OX_DOWN || k == ID + 1) d.people = MAX(d.people - 1, 1);
	else if (k == OX_RIGHT || k == ID + 2) d.tip = MIN(d.tip + 1, 50);
	else if (k == OX_LEFT || k == ID + 3) d.tip = MAX(d.tip - 1, 0);
	else if (k == 'r') d.round_ = !d.round_;
	else if (k >= ID + 10 && k < ID + 15) d.tip = (k - ID - 10) * 5;
	else if (k >= ID + 20 && k < ID + 32) {
		i = k - ID - 20;
		d.share[i] = d.share[i] % 3 + 1;
	} else if ((k >= '0' && k <= '9') || k == '.' || k == '\b')
		edit(d.t, 10, k);
	save("bill", &d, sizeof(d));
}

static void draw(void)
{
	i64 bill = (fread(d.t, 0) * 100 + FX(1) / 2) >> 24, tip = (bill * d.tip +
		50) / 100, all = bill + tip, one, got;
	int i, n = 0, x, w;

	for (i = 0; i < d.people; i++)
		n += d.share[i];
	one = (all + n - 1) / n;
	if (d.round_)
		one = (one + 99) / 100 * 100;
	got = one * n;
	say(20, 14, F_TEXT, C_TEXT2, "The bill");
	field(0, 18, 38, 150, d.t, "0.00", 1);
	say(200, 14, F_TEXT, C_TEXT2, "Tip");
	btn(ID + 3, 200, 38, 34, 34, "-", 0);
	mid(262, 45, F_BOLD, C_TEXT, "%d%%", d.tip);
	btn(ID + 2, 290, 38, 34, 34, "+", 0);
	for (i = 0, x = 200; i < 5; i++) {
		ox->format(kb, sizeof(kb), "%d", i * 5);
		x = chip(ID + 10 + i, x, 80, kb, d.tip == i * 5);
	}
	say(20, 86, F_TEXT, C_TEXT2, "People");
	btn(ID + 1, 18, 110, 34, 34, "-", 0);
	mid(80, 117, F_BOLD, C_TEXT, "%d", d.people);
	btn(ID, 108, 110, 34, 34, "+", 0);
	btn('r', 200, 124, 160, 34, d.round_ ? "Rounded up" : "Round it up",
	    d.round_);
	rbox(18, 172, W - 36, 96, 16, C_FILL);
	mid(W / 2, 182, F_TEXT, 0xffffff, n == d.people ? "Everybody pays" :
	    "A share is");
	mid(W / 2, 206, F_DIGITS, 0xffffff, "%d.%02d", (int)(one / 100),
	    (int)(one % 100));
	w = (W - 36) / 6;
	for (i = 0; i < d.people; i++) {
		int cx = 18 + i % 6 * w + w / 2, y = 284 + i / 6 * 62;

		disc(cx, y + 10, 9, hsv(i * 55 + 10, 150, 230));
		rbox(cx - 13, y + 21, 26, 14, 7, hsv(i * 55 + 10, 150, 230));
		mid(cx, y + 37, F_TEXT, C_TEXT, "%s", money(one * d.share[i]));
		if (d.share[i] > 1)
			mid(cx + 20, y, F_BOLD, C_ACCT, "x%d", d.share[i]);
		zone(ID + 20 + i, cx - w / 2, y, w, 58);
	}
	mid(W / 2, H - 32, F_TEXT, C_TEXT2, "%s and %s tip, %s together",
	    money(bill), money(got - bill), money(got));
}

APP("Split", 440, 450, 390, 440, .start = start, .draw = draw, .act = act);
