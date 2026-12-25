/* Gems. */
#include "kit.h"

#define N 8
static u8 b[N * N], gone[N * N];
static int sel = -1, score, moves, over, busy, chain, most, fell[N * N];
static const u32 col[7] = { 0, 0xe84d5b, 0x3a83ee, 0xf2b52e, 0x3fb56b,
			    0x9a5cf0, 0xf08a3d };

static int lines(void)
{
	int i, n = 0, d, k;

	memset(gone, 0, sizeof(gone));
	for (i = 0; i < N * N; i++)
		for (d = 0; d < 2; d++) {
			int st = d ? N : 1;

			if (!b[i] || (d ? i / N : i % N) > N - 3 ||
			    b[i + st] != b[i] || b[i + 2 * st] != b[i])
				continue;
			for (k = 0; k < 3; k++)
				gone[i + k * st] = 1;
		}
	for (i = 0; i < N * N; i++)
		n += gone[i];
	return n;
}

static int any(void)			/* is there a move at all? */
{
	int i, d, n = 0;

	for (i = 0; i < N * N && !n; i++)
		for (d = 1; d <= N && !n; d += N - 1) {
			u8 t;

			if (d == 1 ? i % N == N - 1 : i / N == N - 1)
				continue;
			t = b[i], b[i] = b[i + d], b[i + d] = t;
			n = lines();
			t = b[i], b[i] = b[i + d], b[i + d] = t;
		}
	return n;
}

static void start(void)
{
	int i;

	do
		for (i = 0; i < N * N; i++)
			do
				b[i] = (u8)(1 + rnd(6));
			while ((i % N > 1 && b[i - 1] == b[i] &&
				b[i - 2] == b[i]) || (i / N > 1 &&
				b[i - N] == b[i] && b[i - 2 * N] == b[i]));
	while (!any());
	memset(gone, 0, sizeof(gone));
	sel = -1;
	score = over = busy = 0;
	moves = 30;
	most = best(0);
}

static void swap(int x, int y)
{
	int d = absi(x - y);
	u8 t = b[x];

	sel = -1;
	if (d != N && (d != 1 || x / N != y / N))
		return;
	b[x] = b[y], b[y] = t;
	if (!lines()) {
		b[y] = b[x], b[x] = t;
		ox->beep(200, 40);
		return;
	}
	moves--;
	chain = 0;
	busy = 5;
}

static void every(void)
{
	int i, n, c, r, w;

	if (!busy)
		return;
	redraw();
	for (n = i = 0; i < N * N; i++)
		if (fell[i])
			fell[i]--, n++;
	if (n || --busy)
		return;
	n = lines();
	if (!n) {
		if (moves <= 0) {
			over = 1;
			most = best(score);
		}
		while (!any())
			for (i = 0; i < N * N; i++)
				b[i] = (u8)(1 + rnd(6));
		memset(gone, 0, sizeof(gone));
		return;
	}
	chain++;
	score += n * n * 5 * chain;
	ox->beep(400 + chain * 90, 60);
	for (c = 0; c < N; c++) {
		for (r = w = N - 1; r >= 0; r--)
			if (!gone[r * N + c]) {
				b[w * N + c] = b[r * N + c];
				fell[w * N + c] = (w - r) * 2;
				w--;
			}
		for (i = w; i >= 0; i--) {
			b[i * N + c] = (u8)(1 + rnd(6));
			fell[i * N + c] = (w + 1) * 2;
		}
	}
	lines();
	busy = 4;
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		start();
	k -= ID;
	if (k < 0 || k >= N * N || busy || over)
		return;
	if (sel < 0)
		sel = k;
	else
		swap(sel, k);
}

static void move(int x, int y)
{
	int c = (x - GX) / GS, r = (y - GY) / GS;

	if (sel < 0 || busy || x < GX || y < GY || c >= N || r >= N ||
	    r * N + c == sel)
		return;
	swap(sel, r * N + c);
	redraw();
}

static void gem(int x, int y, int r, int k)
{
	u32 c = col[k], l = mix(c, 0xffffff, 110), d = mix(c, 0, 60);

	switch (k) {
	case 1: disc(x, y, r, d); disc(x, y, r - 2, c); break;
	case 2: rbox(x - r + 1, y - r + 1, 2 * r - 2, 2 * r - 2, 5, d);
		rbox(x - r + 3, y - r + 3, 2 * r - 6, 2 * r - 6, 4, c); break;
	case 3: tri(x, y - r, x - r, y, x + r, y, c);
		tri(x, y + r, x - r, y, x + r, y, d); break;
	case 4: tri(x, y - r, x - r, y + r - 2, x + r, y + r - 2, c); break;
	case 5: { const int q[] = { x - r / 2, y - r, x + r / 2, y - r, x + r,
			y, x + r / 2, y + r, x - r / 2, y + r, x - r, y };
		poly(q, 6, c); break; }
	default: { const int q[] = { x - r, y - r / 3, x, y - r, x + r,
			y - r / 3, x + r * 2 / 3, y + r, x - r * 2 / 3, y + r };
		poly(q, 5, c); }
	}
	disc(x - r / 3, y - r / 4, r / 4, l);
}

static void draw(void)
{
	int i;

	chip('n', 16, 12, "New", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "%d   %d moves   Best %d", score,
	     moves, most);
	grid(ID, N, N, 54, H - 14);
	for (i = 0; i < N * N; i++) {
		int x = CX(i % N), y = CY(i / N);

		rbox(x + 1, y + 1, GS - 2, GS - 2, 8, i == sel ? C_ACC :
		     (i / N + i) & 1 ? C_FIELD : C_CHIP);
	}
	for (i = 0; i < N * N; i++) {
		int y = CY(i / N) + GS / 2 - fell[i] * GS / 2;

		if (y > GY)
			gem(CX(i % N) + GS / 2, y, busy && gone[i] && !fell[i] ?
			    GS / 5 : GS * 3 / 10, b[i]);
	}
	if (over) {
		ox->format(kb, sizeof(kb), "%d points. The best is %d.", score,
			   most);
		ended("That was the last move", kb);
	}
}

APP("Gems", 460, 510, 340, 390, 40, .start = start, .draw = draw, .act = act,
    .every = every, .move = move);
