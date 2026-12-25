/* Pairs. The pictures are drawn, eighteen of them: six shapes in three
 * colors. */
#include "kit.h"

static u8 d[36], open[36];
static int a = -1, b = -1, wait, turns, found, set = 1, most[3];
static const u8 cols[3] = { 4, 6, 6 }, rows[3] = { 4, 4, 6 };

#define N (cols[set] * rows[set])

static void start(void)
{
	int i;

	deck(d, 18);
	for (i = 0; i < N / 2; i++)
		d[N / 2 + i] = d[i];
	shuffle(d, N);
	memset(open, 0, sizeof(open));
	a = b = -1;
	wait = turns = found = 0;
	load("best", most, sizeof(most));
}

static void every(void)
{
	if (!wait || --wait)
		return;
	open[a] = open[b] = 0;
	a = b = -1;
	redraw();
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		start();
	if (k == 's') {
		set = (set + 1) % 3;
		start();
	}
	k -= ID;
	if (k < 0 || k >= N || open[k])
		return;
	if (wait) {			/* no need to wait for it */
		wait = 1;
		every();
	}
	open[k] = 1;
	if (a < 0) {
		a = k;
		return;
	}
	b = k;
	turns++;
	if (d[a] != d[b]) {
		wait = 20;
		return;
	}
	ox->beep(620, 60);
	a = b = -1;
	if (++found == N / 2 && (!most[set] || turns < most[set])) {
		most[set] = turns;
		save("best", most, sizeof(most));
	}
}

static void picture(int x, int y, int r, int n)
{
	static const u32 col[3] = { 0xe8503a, 0x2f7de0, 0x22a06b };
	u32 c = col[n / 6];
	int i;

	switch (n % 6) {
	case 0: disc(x, y, r, c); disc(x, y, r / 2, 0xffffff); break;
	case 1: rbox(x - r, y - r, 2 * r, 2 * r, r / 3, c); break;
	case 2: tri(x, y - r, x - r, y + r, x + r, y + r, c); break;
	case 3:
		for (i = 0; i < 6; i++)
			disc(x + r * 2 / 3 * cs(i * 171) / 16384,
			     y + r * 2 / 3 * sn(i * 171) / 16384, r / 3, c);
		disc(x, y, r / 3, 0xffc83a);
		break;
	case 4:
		rbox(x - r, y - r / 3, 2 * r, r * 2 / 3, 3, c);
		rbox(x - r / 3, y - r, r * 2 / 3, 2 * r, 3, c);
		break;
	default: suit(x, y, 2 * r, 1, c);
	}
}

static void draw(void)
{
	int i, x = chip('n', 16, 12, "New", 0), p;

	chip('s', x, 12, set == 0 ? "8 pairs" : set == 1 ? "12 pairs" :
	     "18 pairs", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, most[set] ? "%d turns   Best %d" :
	     "%d turns", turns, most[set]);
	grid(ID, cols[set], rows[set], 54, H - 14);
	p = GS / 16;
	for (i = 0; i < N; i++) {
		int cx = CX(i % cols[set]) + p, cy = CY(i / cols[set]) + p,
		    s = GS - 2 * p, k;

		if (!open[i]) {
			rbox(cx, cy, s, s, s / 6, C_FILL);
			for (k = 0; k < 3; k++)
				abox(cx + s * 3 / 10, cy + s * 2 / 5 + k * s / 9,
				     k == 1 ? s / 4 : s * 2 / 5, s / 18 + 1, 1,
				     0xffffff, 170);
			continue;
		}
		rbox(cx, cy, s, s, s / 6, 0xfbfbfd);
		ring(cx, cy, s, s, s / 6, i == a || i == b ? C_ACC : 0xc8c8d0,
		     2);
		picture(cx + s / 2, cy + s / 2, s / 4, d[i]);
	}
	if (found == N / 2)
		ended("All found", most[set] == turns ? "That is your best." :
		      "Can you do it in fewer turns?");
}

APP("Pairs", 480, 400, 340, 320, 50, .start = start, .draw = draw,
    .act = act, .every = every);
