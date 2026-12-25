/* Nim, where the last one loses. */
#include "kit.h"

static int row[5], rows = 4, wait, over, seen[5], wins, games;
static const char *said = "You begin. Or press P and Orvix does.";

static void start(void)
{
	int i;

	rows = 3 + rnd(3);
	for (i = 0; i < 5; i++)
		row[i] = seen[i] = i < rows ? games ? 1 + rnd(8) : i * 2 + 1 : 0;
	row[0] += rows == 3 && !games;
	seen[0] = row[0];
	wait = over = 0;
}

static int all(void)
{
	return row[0] + row[1] + row[2] + row[3] + row[4];
}

static void taken(int us)
{
	if (all())
		return;
	over = us ? 2 : 1;
	wins += !us;
	games++;
}

static void every(void)
{
	int i, k, x = 0, big = 0, r = -1, n = 1;

	if (!wait || --wait)
		return;
	for (i = 0; i < 5; i++)
		x ^= row[i], big += row[i] > 1;
	for (i = 0; i < 5 && r < 0; i++) {
		if (big > 1 && (row[i] ^ x) < row[i])
			r = i, n = row[i] - (row[i] ^ x);
		if (big == 1 && row[i] > 1) {	/* leave an odd number of ones */
			for (k = 0; k < 5; k++)
				big += k != i && row[k];
			r = i, n = row[i] - (big & 1);
			big = 1;
		}
	}
	if (r < 0 || !rnd(7)) {
		do
			r = rnd(5);
		while (!row[r]);
		n = 1;
	}
	row[r] -= n;
	taken(0);
	said = "Your turn.";
	redraw();
}

static void act(int k)
{
	int r = (k - ID) / 16, c = (k - ID) % 16;

	redraw();
	if (k == 'n')
		start(), said = "You begin. Or press P and Orvix does.";
	if (wait || over)
		return;
	if (k == 'p' && all() == seen[0] + seen[1] + seen[2] + seen[3] + seen[4])
		wait = 10;
	else if (k >= ID && r < 5 && c < row[r]) {
		row[r] = c;
		taken(1);
		wait = over ? 0 : 14;
	}
	if (wait)
		said = "Orvix is taking some.";
}

static void draw(void)
{
	int r, c, h = (H - 110) / rows, m = MIN(h - 14, 70), x, y;

	chip('n', 16, 12, "New", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "Won %d of %d", wins, games);
	for (r = 0; r < rows; r++) {
		x = W / 2 - seen[r] * 16;
		y = 60 + r * h + (h - m) / 2;
		for (c = 0; c < seen[r]; c++, x += 32) {
			if (c >= row[r]) {
				rbox(x + 14, y + m / 2, 4, 4, 2, C_CHIP);
				continue;
			}
			rbox(x + 13, y + 6, 6, m - 6, 2, 0xe8c48a);
			rbox(x + 11, y, 10, 15, 5, 0xe0483a);
			zone(ID + r * 16 + c, x, y - 4, 32, m + 8);
		}
	}
	mid(W / 2, H - 38, F_TEXT, C_TEXT2, "%s", said);
	if (over)
		ended(over == 1 ? "You won" : "That was the last one",
		      over == 1 ? "Orvix had to take the last match." :
		      "And it was yours.");
}

APP("Matches", 460, 420, 340, 340, 50, .start = start, .draw = draw,
    .act = act, .every = every);
