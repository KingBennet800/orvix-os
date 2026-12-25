/* Gomoku. Every empty point is worth what it would make for either side. */
#include "kit.h"

#define N 15
static signed char b[N * N];
static u8 done[N * N];
static int n, wait, over;

static int run(int s, int side, int dy, int dx, int *open)
{
	int k = 0, y = s / N, x = s % N;

	for (;;) {
		y += dy, x += dx;
		if (y < 0 || x < 0 || y >= N || x >= N)
			break;
		if (b[y * N + x] != side) {
			*open += !b[y * N + x];
			break;
		}
		k++;
	}
	return k;
}

static int worth(int s, int side)
{
	static const signed char d[4][2] = { {0,1},{1,0},{1,1},{1,-1} };
	static const int w[3][5] = { { 0, 0, 0, 0, 100000 },
		{ 1, 8, 60, 700, 100000 }, { 4, 40, 600, 9000, 100000 } };
	int i, v = 0;

	for (i = 0; i < 4; i++) {
		int open = 0, k = run(s, side, d[i][0], d[i][1], &open) +
				  run(s, side, -d[i][0], -d[i][1], &open);

		v += w[open][MIN(k, 4)];
	}
	return v;
}

static void put(int s, int side)
{
	b[s] = (signed char)side;
	done[n++] = (u8)s;
	b[s] = 0;
	if (worth(s, side) >= 100000)
		over = side > 0 ? 1 : 2;
	else if (n == N * N)
		over = 3;
	b[s] = (signed char)side;
}

static void every(void)
{
	int s, v, top = -1, at = 0;

	if (!wait || --wait)
		return;
	for (s = 0; s < N * N; s++) {
		if (b[s])
			continue;
		v = worth(s, -1) * 11 / 10 + worth(s, 1);
		v = v * 8 + 14 - absi(s / N - 7) - absi(s % N - 7) + rnd(4);
		if (v > top)
			top = v, at = s;
	}
	put(at, -1);
	redraw();
}

static void act(int k)
{
	redraw();
	if (k == 'n') {
		memset(b, 0, sizeof(b));
		n = wait = over = 0;
	} else if (k == 'u' && n > 1 && !wait) {
		b[done[--n]] = 0;
		if (n & 1)
			b[done[--n]] = 0;
		over = 0;
	}
	k -= ID;
	if (k < 0 || k >= N * N || b[k] || wait || over)
		return;
	put(k, 1);
	if (!over)
		wait = 5;
}

static void draw(void)
{
	int i, x = chip('n', 16, 12, "New", 0);

	chip('u', x, 12, "Undo", 0);
	rsay(W - 18, 18, F_TEXT, C_TEXT2, "%d stones", n);
	grid(ID, N, N, 52, H - 12);
	rbox(GX - 4, GY - 4, GS * N + 8, GS * N + 8, 8, 0xdcb673);
	for (i = 0; i < N; i++) {
		box(GX + GS / 2, CY(i) + GS / 2, GS * (N - 1), 1, 0x8a6832);
		box(CX(i) + GS / 2, GY + GS / 2, 1, GS * (N - 1), 0x8a6832);
	}
	for (i = 0; i < 9; i++)
		disc(CX(3 + i % 3 * 4) + GS / 2, CY(3 + i / 3 * 4) + GS / 2, 3,
		     0x8a6832);
	for (i = 0; i < N * N; i++)
		if (b[i]) {
			int cx = CX(i % N) + GS / 2, cy = CY(i / N) + GS / 2;

			disc(cx + 1, cy + 2, GS * 9 / 20, 0xa88446);
			disc(cx, cy, GS * 9 / 20, b[i] > 0 ? 0x1c1c22 : 0xf8f8f8);
			if (i == done[n - 1])
				disc(cx, cy, 3, 0xe0523f);
		}
	if (over)
		ended(over == 1 ? "Five in a row" : over == 2 ?
		      "Orvix has five" : "Full", over == 1 ? "You won." :
		      over == 2 ? "It was watching." : "Nobody won.");
}

APP("Five", 500, 548, 380, 430, 50, .draw = draw, .act = act, .every = every);
