/* Flood. */
#include "kit.h"

#define N 14
static u8 b[N * N];
static int used, most, over, wins;
static const u32 col[6] = { 0xe84d5b, 0xf0962e, 0xf2cf3a, 0x3fb56b, 0x3a83ee,
			    0x9a5cf0 };

static int fill(u8 *q, int to)		/* how many are ours then */
{
	u8 st[N * N], in[N * N];
	int n = 1, k = 0, was = q[0];

	memset(in, 0, sizeof(in));
	st[0] = 0;
	in[0] = 1;
	while (k < n) {
		static const signed char d[4] = { 1, -1, N, -N };
		int s = st[k++], i;

		for (i = 0; i < 4; i++) {
			int t = s + d[i];

			if (t < 0 || t >= N * N || in[t] ||
			    (i < 2 && t / N != s / N) ||
			    (q[t] != was && q[t] != to))
				continue;
			if (q[s] == to && q[t] == was && was != to)
				continue;
			in[t] = 1;
			st[n++] = (u8)t;
		}
	}
	for (k = 0; k < n; k++)
		q[st[k]] = (u8)to;
	return n;
}

static void start(void)
{
	u8 t[N * N];
	int i, n = 0, k, top, c;

	for (i = 0; i < N * N; i++)
		b[i] = (u8)rnd(6);
	/* What a greedy one needs, is what you get. */
	memcpy(t, b, sizeof(b));
	for (most = 0; n < N * N; most++) {
		for (top = c = i = 0; i < 6; i++) {
			u8 u[N * N];

			memcpy(u, t, sizeof(t));
			fill(u, i);
			k = fill(u, i);
			if (k > top && i != t[0])
				top = k, c = i;
		}
		fill(t, c);
		n = fill(t, c);
	}
	used = over = 0;
}

static void act(int k)
{
	int i;

	redraw();
	if (k == 'n')
		start();
	k = k >= ID && k < ID + N * N ? b[k - ID] : k - '1';
	if (k < 0 || k > 5 || over || k == b[0])
		return;
	fill(b, k);
	used++;
	for (over = 1, i = 0; i < N * N; i++)
		if (b[i] != b[0])
			over = 0;
	if (over)
		wins++;
	else if (used >= most)
		over = 2;
}

static void draw(void)
{
	int i, s;

	chip('n', 16, 12, "New", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "%d of %d", used, most);
	grid(ID, N, N, 54, H - 74);
	for (i = 0; i < N * N; i++)
		box(CX(i % N), CY(i / N), GS, GS, col[b[i]]);
	s = MIN((W - 32) / 6, 60);
	for (i = 0; i < 6; i++) {
		int x = W / 2 - s * 3 + i * s + 4;

		rbox(x, H - 60, s - 8, 46, 14, col[i]);
		if (i == b[0])
			ring(x + 3, H - 57, s - 14, 40, 11, 0xffffff, 3);
		zone('1' + i, x, H - 60, s - 8, 46);
	}
	if (over)
		ended(over == 1 ? "One color" : "Out of pours", over == 1 ?
		      "The whole board is yours." : "So close?");
}

APP("Flood", 420, 510, 320, 400, .start = start, .draw = draw, .act = act);
