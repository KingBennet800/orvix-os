/* Ships on two seas of ten by ten. */
#include "kit.h"

static u8 sea[2][100], shot[2][100];	/* 0 is theirs; a ship is 1 to 5 */
static u8 left[2][6];
static int wait, over, fired;
static const u8 len[6] = { 0, 5, 4, 3, 3, 2 };

static void hide(int who)
{
	int i, k, s, d;

	memset(sea[who], 0, 100);
	for (i = 1; i < 6; i++) {
		do {
			d = rnd(2) ? 10 : 1;
			s = d == 1 ? rnd(10) * 10 + rnd(11 - len[i]) :
			    rnd(11 - len[i]) * 10 + rnd(10);
			for (k = 0; k < len[i] && !sea[who][s + k * d]; k++)
				;
		} while (k < len[i]);
		for (k = 0; k < len[i]; k++)
			sea[who][s + k * d] = (u8)i;
		left[who][i] = len[i];
	}
}

static void start(void)
{
	memset(shot, 0, sizeof(shot));
	hide(0);
	hide(1);
	wait = over = fired = 0;
}

static int fire(int who, int s)		/* 1: a hit */
{
	int k = sea[who][s], i, n = 0;

	shot[who][s] = 1;
	if (!k) {
		ox->beep(200, 40);
		return 0;
	}
	ox->beep(520, 60);
	if (!--left[who][k])
		for (i = 0; i < 100; i++)
			if (sea[who][i] == k)
				shot[who][i] = 2;	/* and down it goes */
	for (i = 1; i < 6; i++)
		n += left[who][i];
	if (!n)
		over = who ? 2 : 1;
	return 1;
}

/* Beside a hit that has not sunk, best in line with another; or else
 * where the longest that is left could be. */
static int aim(void)
{
	static const signed char d[4] = { 1, -1, 10, -10 };
	int s, i, k, v, top = -1, at = 0, most = 0;

	for (i = 1; i < 6; i++)
		if (left[1][i])
			most = MAX(most, len[i]);
	for (s = 0; s < 100; s++) {
		if (shot[1][s])
			continue;
		v = rnd(6);
		for (i = 0; i < 4; i++) {
			int q = s, run = 0, hits = 0;

			for (k = 0; k < 4; k++) {
				if ((d[i] == 1 && q % 10 == 9) ||
				    (d[i] == -1 && q % 10 == 0))
					break;
				q += d[i];
				if (q < 0 || q > 99 || shot[1][q] == 2 ||
				    (shot[1][q] && !sea[1][q]))
					break;
				run++;
				if (hits == k && shot[1][q])
					hits++;
			}
			v += hits * hits * 100 + (hits ? 100 : 0) +
			     (run >= most - 1 ? 8 : run);
		}
		if ((s / 10 + s) & 1)
			v += 5;
		if (v > top)
			top = v, at = s;
	}
	return at;
}

static void every(void)
{
	if (!wait || --wait)
		return;
	if (fire(1, aim()) && !over)
		wait = 9;
	redraw();
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		start();
	if (k == 'm' && !fired)
		hide(1);
	k -= ID;
	if (k < 0 || k >= 100 || wait || over || shot[0][k])
		return;
	fired = 1;
	if (!fire(0, k))
		wait = 9;
}

static void side(int who)
{
	int s;

	rbox(GX - 3, GY - 3, GS * 10 + 6, GS * 10 + 6, 6, 0x0f3557);
	for (s = 0; s < 100; s++) {
		int x = CX(s % 10), y = CY(s / 10), k = sea[who][s],
		    t = shot[who][s];

		box(x + 1, y + 1, GS - 2, GS - 2, 0x2a78ad);
		if (k && (who || t == 2 || over))
			rbox(x + 2, y + 2, GS - 4, GS - 4, 4, t == 2 ? 0x5a3030 :
			     0xb9c4d0);
		x += GS / 2, y += GS / 2;
		if (t && k) {
			disc(x, y, GS / 3, 0xf0603d);
			disc(x, y + GS / 10, GS / 6, 0xffd34d);
		} else if (t) {
			ring(x - GS / 4, y - GS / 4, GS / 4 * 2, GS / 4 * 2,
			     GS / 4, 0xd8ecfa, 2);
		}
	}
}

static void draw(void)
{
	int i, k, half = W / 2, w = W, x;

	x = chip('n', 16, 12, "New", 0);
	if (!fired)
		chip('m', x, 12, "Move my ships", 0);
	rsay(w - 18, 18, F_TEXT, C_TEXT2, wait ? "Orvix fires" : "Your shot");
	W = half;
	grid(ID, 10, 10, 78, H - 46);
	side(0);
	grid(0, 10, 10, 78, H - 46);
	GX += half;
	side(1);
	W = w;
	for (k = 0; k < 2; k++) {
		mid(half / 2 + k * half, 54, F_BOLD, C_TEXT, k ? "You" : "Orvix");
		for (i = 1, x = k * half + half / 2 - 100; i < 6; i++) {
			rbox(x, H - 28, len[i] * 9, 10, 5, left[k][i] ?
			     C_FILL : C_CHIP);
			x += len[i] * 9 + 10;
		}
	}
	if (over)
		ended(over == 1 ? "The sea is yours" : "Your fleet is gone",
		      over == 1 ? "All five of theirs are sunk." :
		      "Orvix found all five.");
}

APP("Fleet", 700, 440, 560, 360, 60, .start = start, .draw = draw,
    .act = act, .every = every);
