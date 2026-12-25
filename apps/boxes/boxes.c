/* Dots and boxes. h[r][c] is the line above box r, c; v the one left. */
#include "kit.h"

static u8 h[9][9], v[9][9], own[8][8];
static int n = 5, side, wait, count[2], over, lx = -1, ly, lv;

static int sides(int r, int c)
{
	return !!h[r][c] + !!h[r + 1][c] + !!v[r][c] + !!v[r][c + 1];
}

static void start(void)
{
	memset(h, 0, sizeof(h));
	memset(v, 0, sizeof(v));
	memset(own, 0, sizeof(own));
	side = wait = over = count[0] = count[1] = 0;
	lx = -1;
}

static void rule(int up, int r, int c)
{
	int k, got = 0;

	*(up ? &v[r][c] : &h[r][c]) = (u8)(side + 1);
	lv = up, ly = r, lx = c;
	for (k = 0; k < 2; k++) {
		int y = up ? r : r - k, x = up ? c - k : c;

		if (y >= 0 && x >= 0 && y < n && x < n && sides(y, x) == 4) {
			own[y][x] = (u8)(side + 1);
			count[side]++;
			got = 1;
		}
	}
	if (!got)
		side = !side;
	over = count[0] + count[1] == n * n;
	wait = side && !over ? 7 : 0;
}

/* The most sides either box beside it has. */
static int near(int up, int r, int c)
{
	int k, m = 0;

	for (k = 0; k < 2; k++) {
		int y = up ? r : r - k, x = up ? c - k : c;

		if (y >= 0 && x >= 0 && y < n && x < n)
			m = MAX(m, sides(y, x));
	}
	return m;
}

/* How many boxes the other one gets if this line is drawn. */
static int gives(int up, int r, int c)
{
	u8 kh[9][9], kv[9][9];
	int y, x, got = 0, more = 1;

	memcpy(kh, h, sizeof(h));
	memcpy(kv, v, sizeof(v));
	*(up ? &v[r][c] : &h[r][c]) = 1;
	while (more)
		for (more = y = 0; y < n; y++)
			for (x = 0; x < n; x++)
				if (sides(y, x) == 3) {
					h[y][x] = h[y + 1][x] = 1;
					v[y][x] = v[y][x + 1] = 1;
					got++;
					more = 1;
				}
	memcpy(h, kh, sizeof(h));
	memcpy(v, kv, sizeof(v));
	return got;
}

static void every(void)
{
	int up, r, c, top = -9999, bu = 0, br = 0, bc = 0, w;

	if (!wait || --wait)
		return;
	for (up = 0; up < 2; up++)
		for (r = 0; r <= n - up; r++)
			for (c = 0; c < n + up; c++) {
				if (up ? v[r][c] : h[r][c])
					continue;
				w = near(up, r, c);
				w = (w == 3 ? 1000 : w < 2 ? 500 :
				     -gives(up, r, c) * 10) + rnd(9);
				if (w > top)
					top = w, bu = up, br = r, bc = c;
			}
	rule(bu, br, bc);
	redraw();
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		start();
	if (k == 's') {
		n = n == 7 ? 4 : n + 1;
		start();
	}
	k -= ID;
	if (k >= 0 && k < 200 && !wait && !over &&
	    !(k >= 100 ? v[k % 100 / 10][k % 10] : h[k / 10][k % 10]))
		rule(k >= 100, k % 100 / 10, k % 10);
}

static void draw(void)
{
	static const u32 col[3] = { 0, 0x3d8df0, 0xf0603d };
	int r, c, x = chip('n', 16, 12, "New", 0), t;

	chip('s', x, 12, n == 4 ? "4 by 4" : n == 5 ? "5 by 5" : n == 6 ?
	     "6 by 6" : "7 by 7", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "You %d   Orvix %d", count[0],
	     count[1]);
	grid(0, n, n, 66, H - 24);
	t = GS / 4;
	for (r = 0; r < n; r++)
		for (c = 0; c < n; c++)
			if (own[r][c])
				abox(CX(c) + 5, CY(r) + 5, GS - 10, GS - 10, 8,
				     col[own[r][c]], 110);
	for (r = 0; r <= n; r++)
		for (c = 0; c <= n; c++) {
			if (c < n) {
				rbox(CX(c) + 8, CY(r) - 3, GS - 16, 6, 3,
				     h[r][c] ? col[h[r][c]] : C_CHIP);
				if (lx == c && ly == r && !lv)
					rbox(CX(c) + 8, CY(r) - 4, GS - 16, 8,
					     4, col[h[r][c]]);
				zone(ID + r * 10 + c, CX(c) + t, CY(r) - t,
				     GS - 2 * t, 2 * t);
			}
			if (r < n) {
				rbox(CX(c) - 3, CY(r) + 8, 6, GS - 16, 3,
				     v[r][c] ? col[v[r][c]] : C_CHIP);
				zone(ID + 100 + r * 10 + c, CX(c) - t,
				     CY(r) + t, 2 * t, GS - 2 * t);
			}
		}
	for (r = 0; r <= n; r++)
		for (c = 0; c <= n; c++)
			disc(CX(c), CY(r), 6, C_TEXT);
	if (over)
		ended(count[0] > count[1] ? "You won" : count[0] < count[1] ?
		      "Orvix won" : "A draw", "Every box has somebody's color.");
}

APP("Boxes", 440, 490, 330, 370, 50, .start = start, .draw = draw,
    .act = act, .every = every);
