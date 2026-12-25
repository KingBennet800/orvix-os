/* Pyramid. */
#include "kit.h"

static u8 d[52], gone[52];		/* 0-27 the pyramid, the rest stock */
static int at, sel, rounds, over, score;

static int open(int i)			/* does anything lie on it? */
{
	int r = 0, s = 0;

	while (s + r + 1 <= i)
		s += ++r;
	return r == 6 || (gone[i + r + 1] && gone[i + r + 2]);
}

static int left(void)
{
	int i, n = 0;

	for (i = 0; i < 28; i++)
		n += !gone[i];
	return n;
}

static void start(void)
{
	deck(d, 52);
	memset(gone, 0, sizeof(gone));
	at = 27;
	sel = -1;
	rounds = 3;
	over = score = 0;
}

static void turn(void)
{
	int k = at;

	do {
		if (++k > 51) {
			if (rounds < 2) {
				over = 2;
				return;
			}
			rounds--;
			k = 27;
			at = 27;
			return;
		}
	} while (gone[k]);
	at = k;
}

static void take(int i)
{
	gone[i] = 1;
	score += i < 28 ? 10 : 5;
	while (at > 27 && gone[at])		/* the one that was under it */
		at--;
}

static void act(int k)
{
	int i;

	redraw();
	if (k == 'n')
		start();
	if (over)
		return;
	if (k == 'd')
		turn(), sel = -1;
	i = k - ID;
	if (i < 0 || i > 51 || gone[i] || (i < 28 && !open(i)))
		return;
	if (d[i] % 13 == 12) {
		take(i);
		sel = -1;
	} else if (sel < 0) {
		sel = i;
	} else {
		if (sel != i && d[i] % 13 + d[sel] % 13 == 11) {
			take(MAX(i, sel));
			take(MIN(i, sel));
			sel = -1;
		} else {
			sel = sel == i ? -1 : i;
		}
	}
	if (!left()) {
		over = 1;
		best(score += rounds * 50);
	}
}

static void draw(void)
{
	int r, c, i = 0, cw = MIN((W - 40) / 8, (H - 90) / 6 * 5 / 7),
	    ch = cw * 7 / 5, x, y, k, n = 0;

	chip('n', 16, 10, "New", 0);
	rsay(W - 18, 16, F_BOLD, C_TEXT, "%d points", score);
	for (r = 0; r < 7; r++)
		for (c = 0; c <= r; c++, i++) {
			if (gone[i])
				continue;
			x = W / 2 - (r + 1) * (cw + 6) / 2 + c * (cw + 6) + 3;
			y = 52 + r * ch / 2;
			card(x, y, cw, ch, d[i]);
			if (!open(i))
				abox(x, y, cw, ch, 7, 0x202028, 70);
			else
				zone(ID + i, x, y, cw, ch);
			if (sel == i)
				ring(x, y, cw, ch, 7, 0xffb02e, 3);
		}
	y = H - ch - 16;
	for (k = at + 1; k < 52; k++)
		n += !gone[k];
	card(W / 2 - cw - 8, y, cw, ch, n ? -1 : -2);
	zone('d', W / 2 - cw - 8, y, cw, ch);
	card(W / 2 + 8, y, cw, ch, at > 27 ? d[at] : -2);
	if (at > 27)
		zone(ID + at, W / 2 + 8, y, cw, ch);
	if (sel == at && at > 27)
		ring(W / 2 + 8, y, cw, ch, 7, 0xffb02e, 3);
	rsay(W / 2 - cw - 20, y + ch / 2 - 10, F_TEXT, C_TEXT2,
	     "%d in the stock", n);
	say(W / 2 + cw + 20, y + ch / 2 - 10, F_TEXT, C_TEXT2, rounds > 1 ?
	    "%d times left" : "The last time", rounds);
	if (over)
		ended(over == 1 ? "All gone" : "Nothing left to turn",
		      over == 1 ? "The pyramid is cleared." :
		      "Some of it still stands.");
}

APP("Pyramid", 640, 520, 500, 420, .start = start, .draw = draw, .act = act);
