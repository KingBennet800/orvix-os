/* Noughts and crosses. */
#include "kit.h"

static signed char b[9];
static int side = 1, wait, over, mode, wins[3], line3 = -1;
static const u8 row[8][3] = { {0,1,2},{3,4,5},{6,7,8},{0,3,6},{1,4,7},
			      {2,5,8},{0,4,8},{2,4,6} };

static int won(int s)
{
	int i;

	for (i = 0; i < 8; i++)
		if (b[row[i][0]] == s && b[row[i][1]] == s && b[row[i][2]] == s)
			return i + 1;
	return 0;
}

static int search(int s, int *at)
{
	int i, v, top = -9, n = 0;

	if (won(-s))
		return -5;
	for (i = 0; i < 9; i++) {
		if (b[i])
			continue;
		n++;
		b[i] = (signed char)s;
		v = -search(-s, 0);
		b[i] = 0;
		if (v > top || (at && v == top && !rnd(3))) {
			top = v;
			if (at)
				*at = i;
		}
	}
	return n ? top - sgn(top) : 0;
}

static void start(void)
{
	memset(b, 0, 9);
	side = 1;
	wait = over = 0;
	line3 = -1;
}

static void put(int s)
{
	int i, n = 0;

	b[s] = (signed char)side;
	for (i = 0; i < 9; i++)
		n += b[i] != 0;
	line3 = won(side) - 1;
	if (line3 >= 0)
		over = side > 0 ? 1 : 2;
	else if (n == 9)
		over = 3;
	if (over)
		wins[over - 1]++;
	side = -side;
	if (!over && mode < 2 && side < 0)
		wait = 5;
}

static void every(void)
{
	int s = 0;

	if (!wait || --wait)
		return;
	if (!mode && !rnd(3))
		do
			s = rnd(9);
		while (b[s]);
	else
		search(-1, &s);
	put(s);
	redraw();
}

static void act(int k)
{
	redraw();
	if (k == 'n' || (over && k >= ID)) {
		start();
		return;
	}
	if (k == 't') {
		mode = (mode + 1) % 3;
		memset(wins, 0, sizeof(wins));
		start();
	}
	k -= k >= ID ? ID : '1';
	if (k >= 0 && k < 9 && !wait && !over && !b[k])
		put(k);
}

static void draw(void)
{
	static const char *const who[3] = { "Orvix", "Orvix, at its best",
					    "Two players" };
	int i, x;

	x = chip('n', 16, 12, "New", 0);
	chip('t', x, 12, who[mode], 0);
	grid(ID, 3, 3, 56, H - 50);
	for (i = 1; i < 3; i++) {
		rbox(CX(i) - 3, GY, 6, GS * 3, 3, C_LINE);
		rbox(GX, CY(i) - 3, GS * 3, 6, 3, C_LINE);
	}
	for (i = 0; i < 9; i++) {
		int cx = CX(i % 3) + GS / 2, cy = CY(i / 3) + GS / 2, r = GS / 4;

		if (b[i] > 0) {
			line(cx - r, cy - r, cx + r, cy + r, GS / 9, 0xf0603d);
			line(cx + r, cy - r, cx - r, cy + r, GS / 9, 0xf0603d);
		} else if (b[i]) {
			ring(cx - r - 4, cy - r - 4, 2 * r + 8, 2 * r + 8,
			     r + 4, 0x3d8df0, GS / 9);
		}
	}
	if (line3 >= 0) {
		int a = row[line3][0], z = row[line3][2];

		line(CX(a % 3) + GS / 2, CY(a / 3) + GS / 2, CX(z % 3) + GS / 2,
		     CY(z / 3) + GS / 2, 5, C_TEXT);
	}
	mid(W / 2, H - 36, F_BOLD, over ? C_ACCT : C_TEXT2, over ? over == 3 ?
	    "A draw. Click for another" : over == 1 ?
	    "Crosses won. Click for another" : "Noughts won. Click for another"
	    : "Crosses %d   Noughts %d   Draws %d", wins[0], wins[1], wins[2]);
}

APP("Noughts", 380, 460, 300, 360, 50, .start = start, .draw = draw,
    .act = act, .every = every);
