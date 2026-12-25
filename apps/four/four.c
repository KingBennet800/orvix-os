/* Four in a row. */
#include "kit.h"

static signed char b[6][7];
static int wait, over, fall = -1, fallr, won[4];

static int four(int side, int *at)
{
	static const signed char d[4][2] = { {0,1},{1,0},{1,1},{1,-1} };
	int r, c, i, k;

	for (r = 0; r < 6; r++)
		for (c = 0; c < 7; c++)
			for (i = 0; i < 4; i++) {
				for (k = 0; k < 4; k++) {
					int y = r + d[i][0] * k,
					    x = c + d[i][1] * k;

					if (y > 5 || x < 0 || x > 6 ||
					    b[y][x] != side)
						break;
				}
				if (k < 4)
					continue;
				for (k = 0; at && k < 4; k++)
					at[k] = (r + d[i][0] * k) * 7 + c +
						d[i][1] * k;
				return 1;
			}
	return 0;
}

static int drop(int c, int side)
{
	int r;

	for (r = 5; r >= 0; r--)
		if (!b[r][c]) {
			b[r][c] = (signed char)side;
			return r;
		}
	return -1;
}

static int value(int side)		/* lines that can still be filled */
{
	static const signed char d[4][2] = { {0,1},{1,0},{1,1},{1,-1} };
	static const u8 worth[4] = { 0, 1, 6, 30 };
	int r, c, i, k, v = 0;

	for (r = 0; r < 6; r++)
		for (c = 0; c < 7; c++)
			for (i = 0; i < 4; i++) {
				int us = 0, them = 0;

				if (r + d[i][0] * 3 > 5 || c + d[i][1] * 3 > 6 ||
				    c + d[i][1] * 3 < 0)
					continue;
				for (k = 0; k < 4; k++) {
					int q = b[r + d[i][0] * k]
						 [c + d[i][1] * k] * side;

					us += q > 0, them += q < 0;
				}
				if (!them)
					v += worth[us];
				else if (!us)
					v -= worth[them];
			}
	return v;
}

static int search(int side, int depth, int a, int z, int *at)
{
	static const u8 order[7] = { 3, 2, 4, 1, 5, 0, 6 };
	int i, v, top = -99999, r;

	if (four(-side, 0))
		return -10000 - depth;
	if (!depth)
		return value(side);
	for (i = 0; i < 7; i++) {
		int c = order[i];

		r = drop(c, side);
		if (r < 0)
			continue;
		v = -search(-side, depth - 1, -z, -a, 0);
		b[r][c] = 0;
		if (v > top) {
			top = v;
			if (at)
				*at = c;
		}
		a = MAX(a, v);
		if (a >= z)
			break;
	}
	return top == -99999 ? 0 : top;
}

static void start(void)
{
	memset(b, 0, sizeof(b));
	wait = over = 0;
	fall = -1;
}

static void put(int c, int side)
{
	int i, n = 0;

	fallr = drop(c, side);
	if (fallr < 0)
		return;
	fall = c;
	for (i = 0; i < 7; i++)
		n += b[0][i] != 0;
	over = four(side, won) ? side > 0 ? 1 : 2 : n == 7 ? 3 : 0;
	if (side > 0 && !over)
		wait = 5;
	ox->beep(side > 0 ? 500 : 380, 40);
}

static void every(void)
{
	int c = 3;

	if (!wait || --wait)
		return;
	search(-1, 6, -99999, 99999, &c);
	put(c, -1);
	redraw();
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		start();
	k -= k >= ID ? ID : '1';
	if (k >= 0 && k < 7 && !wait && !over)
		put(k, 1);
}

static void draw(void)
{
	int r, c, i;

	chip('n', 16, 12, "New", 0);
	rsay(W - 18, 18, F_TEXT, C_TEXT2, wait ? "Orvix is thinking" :
	     "You are yellow");
	grid(0, 7, 6, 56, H - 16);
	rbox(GX - 8, GY - 8, GS * 7 + 16, GS * 6 + 16, 16, 0x2458c8);
	for (c = 0; c < 7; c++)
		zone(ID + c, CX(c), 48, GS, H - 48);
	for (r = 0; r < 6; r++)
		for (c = 0; c < 7; c++) {
			int x = CX(c) + GS / 2, y = CY(r) + GS / 2;
			u32 k = b[r][c] > 0 ? 0xffd34d : 0xff5d4d;

			disc(x, y, GS * 2 / 5 + 1, 0x173e98);
			if (!b[r][c])
				disc(x, y + 1, GS * 2 / 5 - 1, 0x1d4bb0);
			else {
				disc(x, y, GS * 2 / 5 - 1, k);
				disc(x, y, GS / 4, mix(k, 0, 30));
			}
			if (c == fall && r == fallr)
				disc(x, y, GS / 14, 0xffffff);
		}
	if (over && over < 3)
		for (i = 0; i < 4; i++)
			ring(CX(won[i] % 7) + 3, CY(won[i] / 7) + 3, GS - 6,
			     GS - 6, GS / 2 - 3, 0xffffff, 3);
	if (over)
		ended(over == 1 ? "Four in a row" : over == 2 ? "Orvix has four"
		      : "Full", over == 1 ? "You won." : over == 2 ?
		      "Better luck next time." : "Nobody won.");
}

APP("Four", 480, 480, 340, 360, 50, .start = start, .draw = draw,
    .act = act, .every = every);
