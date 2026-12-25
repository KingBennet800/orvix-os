/* The kitchen. */
#include "kit.h"

static struct { int set, left, on, ring_; } t[4] = { { 360, 360, 0, 0 }, { 600,
	600, 0, 0 }, { 180, 180, 0, 0 }, { 1500, 1500, 0, 0 } };
static const struct { const char *s; int sec; } quick[6] = { { "Soft egg", 360 },
	{ "Hard egg", 600 }, { "Pasta", 540 }, { "Tea", 180 }, { "Rice", 1080 }, {
	"Pizza", 720 } };
static const struct { const char *s; int g; } food[8] = { { "Flour", 125 }, {
	"Sugar", 200 }, { "Brown sugar", 220 }, { "Butter", 227 }, { "Milk", 245
	}, { "Oats", 90 }, { "Cocoa", 85 }, { "Honey", 340 } };
static int what, amount = 4, heat = 180, sel;	/* amount in quarter cups */

static void act(int k)
{
	int i = (k - ID) % 10;

	redraw();
	if (k >= ID && k < ID + 40) {
		sel = (k - ID) / 10;
		if (i == 0) {
			if (t[sel].ring_ || !t[sel].left)
				t[sel].ring_ = 0, t[sel].left = t[sel].set,
					t[sel].on = 0;
			else
				t[sel].on = !t[sel].on;
		} else if (i == 1 || i == 2 || i == 3) {
			int by = i == 1 ? 60 : i == 2 ? -60 : 10;

			t[sel].left = clamp(t[sel].left + by, 0, 35999);
			if (!t[sel].on) t[sel].set = t[sel].left;
		} else if (i == 4) {
			t[sel].on = t[sel].ring_ = 0;
			t[sel].left = t[sel].set;
		}
	}
	if (k >= ID + 50 && k < ID + 56) {	/* the first that is free */
		for (i = 0; i < 3 && (t[i].on || t[i].ring_); i++)
			;
		sel = i;
		t[i].set = t[i].left = quick[k - ID - 50].sec;
		t[i].on = 1, t[i].ring_ = 0;
	}
	if (k == ' ') act(ID + sel * 10);
	if (k == ID + 60) what = (what + 1) % 8;
	if (k == ID + 61 || k == OX_LEFT) amount = MAX(amount - 1, 1);
	if (k == ID + 62 || k == OX_RIGHT) amount = MIN(amount + 1, 40);
	if (k == ID + 63 || k == OX_DOWN) heat = MAX(heat - 5, 50);
	if (k == ID + 64 || k == OX_UP) heat = MIN(heat + 5, 300);
}

static void every(void)
{
	static u32 was;
	static int part, beat;
	u32 now = ox->ms();
	int i, s, any = 0;

	if (!was) was = now;
	part += (int)(now - was);
	was = now;
	s = part / 1000;
	part %= 1000;
	for (i = 0; i < 4; i++) {
		if (t[i].on && s) {
			t[i].left -= s;
			if (t[i].left <= 0) {
				t[i].left = t[i].on = 0, t[i].ring_ = 1;
				ox->notice("A timer in Kitchen is done");
			}
		}
		any |= t[i].ring_;
	}
	if (any && ++beat % 10 == 0)
		ox->beep(beat % 20 ? 880 : 1100, 160);
	if (s || any)
		redraw();
}

static void draw(void)
{
	static const char *const frac[4] = { "", " 1/4", " 1/2", " 3/4" };
	int i, w = (W - 24) / 4, x, y, v = food[what].g * amount / 4;

	for (i = 0; i < 4; i++) {
		int x0 = 12 + i * w, r = MIN(w / 2 - 14, 62), cx = x0 + w / 2, cy
			= 24 + r, k, n = t[i].set ? (int)((i64)t[i].left * 60 /
			t[i].set) : 0, s = t[i].left;
		u32 c = t[i].ring_ ? 0xe0402f : t[i].on ? C_ACC : C_TEXT3;

		for (k = 0; k < 60; k++) {
			int a = k * 1024 / 60 - 256;

			line(cx + (r - 8) * cs(a) / 16384, cy + (r - 8) * sn(a) /
			     16384, cx + r * cs(a) / 16384, cy + r * sn(a) / 16384,
			     3, k < n || t[i].ring_ ? c : C_CHIP);
		}
		if (s >= 3600)
			mid(cx, cy - 14, F_TITLE, C_TEXT, "%d:%02d:%02d", s / 3600,
			    s / 60 % 60, s % 60);
		else
			mid(cx, cy - 14, F_TITLE, t[i].ring_ ? c : C_TEXT,
			    "%d:%02d", s / 60, s % 60);
		zone(ID + i * 10, cx - r, cy - r, 2 * r, 2 * r);
		y = cy + r + 12;
		btn(ID + i * 10, x0 + 6, y, w - 12, 32, t[i].ring_ ? "Done!" :
		    t[i].on ? "Stop" : "Start", t[i].on || t[i].ring_);
		btn(ID + i * 10 + 2, x0 + 6, y + 38, (w - 16) / 3, 28, "-1", 0);
		btn(ID + i * 10 + 1, x0 + 8 + (w - 16) / 3, y + 38, (w - 16) / 3,
		    28, "+1", 0);
		btn(ID + i * 10 + 4, x0 + 10 + (w - 16) / 3 * 2, y + 38, (w - 16)
		    / 3, 28, "0", 0);
	}
	y = 24 + 2 * MIN(w / 2 - 14, 62) + 96;
	x = 14;
	for (i = 0; i < 6; i++)
		x = chip(ID + 50 + i, x, y, quick[i].s, 0);
	y += 48;
	box(14, y - 8, W - 28, 1, C_LINE);
	x = chip(ID + 61, 14, y + 6, "-", 0);
	ox->format(kb, sizeof(kb), "%d", amount / 4);
	{
		char q[32];

		ox->format(q, sizeof(q), "%s%s cup%s of", amount > 3 ? kb : "",
			   frac[amount & 3], amount > 4 ? "s" : "");
		mid(x + 66, y + 12, F_BOLD, C_TEXT, "%s", q);
	}
	x = chip(ID + 62, x + 136, y + 6, "+", 0);
	x = chip(ID + 60, x, y + 6, food[what].s, 0);
	say(x + 6, y + 10, F_BOLD, C_ACCT, "= %d g, or %d tablespoons", v, amount * 4);
	x = chip(ID + 63, 14, y + 46, "-", 0);
	mid(x + 66, y + 52, F_BOLD, C_TEXT, "%d C", heat);
	x = chip(ID + 64, x + 136, y + 46, "+", 0);
	say(x + 6, y + 52, F_BOLD, C_ACCT, "= %d F", heat * 9 / 5 + 32);
	i = (heat - 121) * 10 / 139 + 5;	/* gas mark, in tenths */
	i = (heat - 121) / 14;
	if (i > 0 && i < 10)
		say(x + 90, y + 52, F_TEXT, C_TEXT2, "Gas mark %d", i);
	rsay(W - 18, y + 52, F_TEXT, C_TEXT3, "With a fan: %d C", heat - 20);
}

APP("Kitchen", 620, 420, 540, 400, 100, .draw = draw, .act = act,
    .every = every);
