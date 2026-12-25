/* Pipes. The net is a tree that reaches every square. */
#include "kit.h"

#define MOST 11
static u8 b[MOST * MOST], wet[MOST * MOST];
static int n = 7, turns, won;
static const signed char dy[4] = { -1, 0, 1, 0 }, dx[4] = { 0, 1, 0, -1 };

static int flow(void)
{
	u8 q[MOST * MOST];
	int a = 0, z = 1, i;

	memset(wet, 0, sizeof(wet));
	q[0] = (u8)(n / 2 * n + n / 2);
	wet[q[0]] = 1;
	while (a < z) {
		int s = q[a++];

		for (i = 0; i < 4; i++) {
			int y = s / n + dy[i], x = s % n + dx[i], t = y * n + x;

			if (y < 0 || x < 0 || y >= n || x >= n || wet[t] ||
			    !(b[s] >> i & 1) || !(b[t] >> (i + 2) % 4 & 1))
				continue;
			wet[t] = 1;
			q[z++] = (u8)t;
		}
	}
	return z;
}

static void start(void)
{
	u8 in[MOST * MOST];
	int got = 1, i, k;

	memset(b, 0, sizeof(b));
	memset(in, 0, sizeof(in));
	in[n / 2 * n + n / 2] = 1;
	while (got < n * n) {
		int s = rnd(n * n), d = rnd(4), y = s / n + dy[d],
		    x = s % n + dx[d];

		for (k = i = 0; i < 4; i++)
			k += b[s] >> i & 1;
		if (!in[s] || k > 2 || y < 0 || x < 0 || y >= n || x >= n ||
		    in[y * n + x])
			if (!in[s] || y < 0 || x < 0 || y >= n || x >= n ||
			    in[y * n + x] || rnd(40))
				continue;
		in[y * n + x] = 1;
		b[s] |= (u8)(1 << d);
		b[y * n + x] |= (u8)(1 << (d + 2) % 4);
		got++;
	}
	for (i = 0; i < n * n; i++)
		for (k = rnd(4); k; k--)
			b[i] = (u8)((b[i] << 1 | b[i] >> 3) & 15);
	turns = 0;
	won = flow() == n * n;
	if (won)
		start();
}

static void act(int k)
{
	redraw();
	if (k == 's')
		n = n == 11 ? 5 : n + 2;
	if (k == 's' || k == 'n')
		start();
	k -= ID;
	if (k < 0 || k >= n * n || won)
		return;
	b[k] = (u8)((b[k] << 1 | b[k] >> 3) & 15);
	turns++;
	won = flow() == n * n;
	ox->beep(won ? 700 : 360, 30);
}

static void draw(void)
{
	int i, k, pass, x = chip('n', 16, 12, "New", 0);

	ox->format(kb, sizeof(kb), "%d by %d", n, n);
	chip('s', x, 12, kb, 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "%d of %d wet   %d turns", flow(),
	     n * n, turns);
	grid(ID, n, n, 54, H - 14);
	for (i = 0; i < n * n; i++) {
		int cx = CX(i % n), cy = CY(i / n), u = GS / 2, ends = 0;

		rbox(cx + 1, cy + 1, GS - 2, GS - 2, 6, C_FIELD);
		cx += u, cy += u;
		for (pass = 0; pass < 2; pass++) {
			int t = pass ? GS / 7 : GS / 3;
			u32 c = pass ? wet[i] ? 0x3aa8f8 : 0x5a6270 :
				0xaab4c4;

			for (ends = k = 0; k < 4; k++) {
				if (!(b[i] >> k & 1))
					continue;
				ends++;
				if (dx[k])
					box(dx[k] > 0 ? cx : cx - u, cy - t / 2,
					    u, t, c);
				else
					box(cx - t / 2, dy[k] > 0 ? cy : cy - u,
					    t, u, c);
			}
			disc(cx, cy, t / 2, c);
		}
		if (i == n / 2 * n + n / 2)
			rbox(cx - GS / 4, cy - GS / 4, GS / 2, GS / 2, 5,
			     0x1f6fd8);
		else if (ends == 1) {
			disc(cx, cy, GS / 4, 0xaab4c4);
			disc(cx, cy, GS / 6, wet[i] ? 0x3aa8f8 : 0x5a6270);
		}
	}
	if (won)
		ended("Not a drop is lost", "Every end has water.");
}

APP("Pipes", 460, 510, 340, 390, .start = start, .draw = draw, .act = act);
