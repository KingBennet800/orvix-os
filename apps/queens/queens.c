/* The queens. */
#include "kit.h"

static signed char q[10];
static int n = 8, won, found[11];

static void start(void)
{
	memset(q, -1, sizeof(q));
	won = 0;
}

static int hits(int r, int c, int s)	/* the queen of row s */
{
	return s != r && q[s] >= 0 && (q[s] == c || absi(q[s] - c) ==
				       absi(s - r));
}

static int free_(int r, int c)
{
	int s;

	for (s = 0; s < n; s++)
		if (hits(r, c, s))
			return 0;
	return 1;
}

static int solve(int r)
{
	int c;

	while (r < n && q[r] >= 0)
		r++;
	if (r == n)
		return 1;
	for (c = 0; c < n; c++)
		if (free_(r, c)) {
			q[r] = (signed char)c;
			if (solve(r + 1))
				return 1;
			q[r] = -1;
		}
	return 0;
}

static void act(int k)
{
	int r, all = 1;
	signed char keep[10], done[10];

	redraw();
	if (k == 's')
		n = n == 10 ? 4 : n + 1;
	if (k == 's' || k == 'n')
		start();
	if (k == 'h' && !won) {
		memcpy(keep, q, 10);
		for (r = 0; r < n; r++)
			if (q[r] >= 0 && !free_(r, q[r]))
				all = 0;
		if (!all || !solve(0)) {
			memcpy(q, keep, 10);
			ox->notice("Not from here: one of them has to move.");
			return;
		}
		memcpy(done, q, 10);
		memcpy(q, keep, 10);
		for (r = 0; r < n; r++)
			if (q[r] < 0) {
				q[r] = done[r];
				break;
			}
	} else if (k >= ID && k < ID + n * n && !won) {
		k -= ID;
		q[k / n] = (signed char)(q[k / n] == k % n ? -1 : k % n);
	}
	for (won = 1, r = 0; r < n; r++)
		won &= q[r] >= 0 && free_(r, q[r]);
	if (won)
		found[n]++;
}

static void draw(void)
{
	int i, x = chip('n', 16, 12, "Clear", 0), k = 0;

	for (i = 0; i < n; i++)
		k += q[i] >= 0;
	ox->format(kb, sizeof(kb), "%d queens", n);
	x = chip('s', x, 12, kb, 0);
	chip('h', x, 12, "Help", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "%d of %d", k, n);
	grid(ID, n, n, 54, H - 14);
	for (i = 0; i < n * n; i++) {
		int r = i / n, c = i % n, u = GS / 8, x0 = CX(c) + GS / 2,
		    y0 = CY(r) + GS / 2;
		u32 k2 = (r + c) & 1 ? 0xb48ab0 : 0xf0e2ee;

		if (q[r] != c && !free_(r, c))
			k2 = mix(k2, 0x3a2038, 90);
		if (q[r] == c && !free_(r, c))
			k2 = 0xe8503a;
		box(CX(c), CY(r), GS, GS, k2);
		if (q[r] == c) {
			const int p[] = { x0 - 3 * u, y0 - 2 * u, x0 - 2 * u,
				y0 + 2 * u, x0 + 2 * u, y0 + 2 * u, x0 + 3 * u,
				y0 - 2 * u, x0 + u, y0, x0, y0 - 3 * u, x0 - u,
				y0 };

			poly(p, 7, 0x2a1030);
			disc(x0 - 3 * u, y0 - 2 * u, u / 2 + 1, 0xffc83a);
			disc(x0 + 3 * u, y0 - 2 * u, u / 2 + 1, 0xffc83a);
			disc(x0, y0 - 3 * u, u / 2 + 1, 0xffc83a);
		}
	}
	if (won)
		ended("None can take another", "Is there another way?");
}

APP("Queens", 460, 510, 340, 390, .start = start, .draw = draw, .act = act);
