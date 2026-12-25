/* Five dice and thirteen lines. */
#include "kit.h"

static const char *const name[13] = { "Ones", "Twos", "Threes", "Fours",
	"Fives", "Sixes", "Three alike", "Four alike", "Three and two",
	"Four in a row", "Five in a row", "All five alike", "Any" };
static int d[5], keep[5], thrown, got[13], most, over;

static void start(void)
{
	int i;

	for (i = 0; i < 13; i++)
		got[i] = -1;
	memset(keep, 0, sizeof(keep));
	thrown = over = 0;
	most = best(0);
}

static int worth(int l)
{
	int n[7] = { 0 }, i, sum = 0, m = 0, pair = 0, run = 0, r = 0;

	for (i = 0; i < 5; i++)
		n[d[i]]++, sum += d[i];
	for (i = 1; i < 7; i++) {
		m = MAX(m, n[i]);
		pair |= n[i] == 2;
		r = n[i] ? r + 1 : 0;
		run = MAX(run, r);
	}
	switch (l) {
	case 6:  return m > 2 ? sum : 0;
	case 7:  return m > 3 ? sum : 0;
	case 8:  return m == 3 && pair ? 25 : 0;
	case 9:  return run > 3 ? 30 : 0;
	case 10: return run > 4 ? 40 : 0;
	case 11: return m > 4 ? 50 : 0;
	case 12: return sum;
	default: return n[l + 1] * (l + 1);
	}
}

static int total(int *upper)
{
	int i, a = 0, b = 0;

	for (i = 0; i < 13; i++)
		if (got[i] >= 0)
			*(i < 6 ? &a : &b) += got[i];
	*upper = a;
	return a + b + (a > 62 ? 35 : 0);
}

static void act(int k)
{
	int i, n = 0, u;

	redraw();
	if (k == 'n')
		start();
	if (over)
		return;
	if (k == ' ' && thrown < 3) {
		for (i = 0; i < 5; i++)
			if (!keep[i] || !thrown)
				d[i] = 1 + rnd(6);
		thrown++;
		ox->beep(240, 30);
	}
	if (!thrown)
		return;
	if (k >= '1' && k <= '5')
		keep[k - '1'] = !keep[k - '1'];
	k -= ID;
	if (k < 0 || k > 12 || got[k] >= 0)
		return;
	got[k] = worth(k);
	thrown = 0;
	memset(keep, 0, sizeof(keep));
	for (i = 0; i < 13; i++)
		n += got[i] < 0;
	if (!n) {
		over = 1;
		most = best(total(&u));
	}
}

static void draw(void)
{
	int i, u, t = total(&u), x, y, s = 58, cw = (W - 54) / 2;

	chip('n', 16, 12, "New", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "%d   Best %d", t, most);
	x = W / 2 - (5 * s + 48) / 2;
	for (i = 0; i < 5; i++) {
		if (thrown)
			die(x + i * (s + 12), 58, s, d[i], keep[i]);
		else
			ring(x + i * (s + 12), 58, s, s, 12, C_LINE, 2);
		zone('1' + i, x + i * (s + 12), 58, s, s);
	}
	btn(thrown < 3 ? ' ' : 0, W / 2 - 90, 130, 180, 36, !thrown ? "Throw" :
	    thrown == 1 ? "Throw again (2)" : thrown == 2 ? "Throw again (1)" :
	    "Choose a line", 1);
	for (i = 0; i < 13; i++) {
		int h = (H - 196) / 7, up = i < 6;

		x = up ? 20 : 34 + cw;
		y = 182 + (up ? i : i - 6) * h;
		rbox(x, y, cw, h - 5, 8, got[i] >= 0 ? C_FIELD : C_CHIP);
		say(x + 12, y + (h - 5) / 2 - 10, F_TEXT, got[i] >= 0 ? C_TEXT3
		    : C_TEXT, "%s", name[i]);
		if (got[i] >= 0)
			rsay(x + cw - 14, y + (h - 5) / 2 - 10, F_BOLD, C_TEXT,
			     "%d", got[i]);
		else if (thrown) {
			rsay(x + cw - 14, y + (h - 5) / 2 - 10, F_BOLD, C_ACCT,
			     "%d", worth(i));
			zone(ID + i, x, y, cw, h - 5);
		}
		if (i == 5) {
			y += h;
			say(x + 12, y + (h - 5) / 2 - 10, F_TEXT, C_TEXT2,
			    u > 62 ? "35 for the upper six" :
			    "%d more for the 35", 63 - u);
		}
	}
	if (over) {
		char b[40];

		ox->format(b, sizeof(b), "The best so far is %d.", most);
		ox->format(kb, sizeof(kb), "%d points", t);
		memcpy(b + 32, "", 1);
		ended(t >= most ? "Your best yet" : "All thirteen are full",
		      t >= most ? kb : b);
	}
}

APP("Five Dice", 500, 500, 420, 430, .start = start, .draw = draw, .act = act);
