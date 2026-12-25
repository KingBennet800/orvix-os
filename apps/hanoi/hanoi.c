/* The towers of Hanoi. */
#include "kit.h"

static u8 p[3][9], n[3];
static int disks = 4, hand = -1, moves, won, showing;

static void start(void)
{
	int i;

	memset(n, 0, 3);
	for (i = disks; i; i--)
		p[0][n[0]++] = (u8)i;
	hand = -1;
	moves = won = showing = 0;
}

static void put(int a, int b)
{
	if (!n[a] || (n[b] && p[b][n[b] - 1] < p[a][n[a] - 1])) {
		ox->beep(180, 60);
		return;
	}
	p[b][n[b]++] = p[a][--n[a]];
	moves++;
	won = n[2] == disks;
	ox->beep(300 + p[b][n[b] - 1] * 40, 30);
}

/* What comes next, wherever it stands: the largest one that is not where it
 * should be has to go there, and all smaller ones out of its way first. */
static void one(void)
{
	int k, to = 2, at, i, from = 0, dest = 0;

	for (k = disks; k; k--) {
		for (at = i = 0; i < 9; i++) {
			int q;

			for (q = 0; q < 3; q++)
				if (i < n[q] && p[q][i] == k)
					at = q;
		}
		if (at != to) {
			from = at, dest = to;
			to = 3 - at - to;
		}
	}
	if (from != dest)
		put(from, dest);
}

static void every(void)
{
	if (!showing || won)
		return;
	one();
	redraw();
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		start();
	if (k == 's') {
		disks = disks == 8 ? 3 : disks + 1;
		start();
	}
	if (k == 'p')
		showing = !showing;
	k -= k >= ID ? ID : '1';
	if (k < 0 || k > 2 || won || showing)
		return;
	if (hand < 0)
		hand = n[k] ? k : -1;
	else {
		if (hand != k)
			put(hand, k);
		hand = -1;
	}
}

static void draw(void)
{
	int i, k, x = chip('n', 16, 12, "New", 0), w = (W - 32) / 3, y = H - 50,
	    h = MIN((H - 160) / 8, 30);

	ox->format(kb, sizeof(kb), "%d disks", disks);
	x = chip('s', x, 12, kb, 0);
	chip('p', x, 12, "Show me", showing);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "%d moves of %d", moves,
	     (1 << disks) - 1);
	rbox(24, y, W - 48, 12, 6, 0x8a5a2a);
	for (i = 0; i < 3; i++) {
		int cx = 16 + w * i + w / 2;

		rbox(cx - 4, y - h * 8 - 24, 8, h * 8 + 26, 4, 0xa8703a);
		for (k = 0; k < n[i]; k++) {
			int d = p[i][k], dw = 34 + (w - 50) * d / 8;
			int up = i == hand && k == n[i] - 1;

			rbox(cx - dw / 2, up ? y - h * 8 - 34 - h : y - h *
			     (k + 1), dw, h - 2, h / 3, hsv(d * 42, 190, 235));
		}
		zone(ID + i, 16 + w * i, 50, w, H - 50);
	}
	if (won)
		ended("The tower stands", moves == (1 << disks) - 1 ?
		      "And in as few moves as there are." :
		      "It can be done in fewer.");
}

APP("Towers", 560, 420, 420, 340, 420, .start = start, .draw = draw,
    .act = act, .every = every);
