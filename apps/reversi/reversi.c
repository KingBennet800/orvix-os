/* Reversi. */
#include "kit.h"

static signed char b[64];
static int wait, over, last = -1;

static int put(signed char *q, int s, int side, int really)
{
	int dy, dx, k, n = 0, r = s >> 3, c = s & 7;

	if (q[s])
		return 0;
	for (dy = -1; dy <= 1; dy++)
		for (dx = -1; dx <= 1; dx++) {
			int y = r, x = c;

			for (k = 0; ; k++) {
				y += dy, x += dx;
				if ((!dy && !dx) || ((y | x) & ~7) ||
				    !q[y * 8 + x]) {
					k = 0;
					break;
				}
				if (q[y * 8 + x] == side)
					break;
			}
			n += k;
			while (really && k--)
				y -= dy, x -= dx, q[y * 8 + x] = (signed char)side;
		}
	if (really && n)
		q[s] = (signed char)side;
	return n;
}

static int any(signed char *q, int side)
{
	int s, n = 0;

	for (s = 0; s < 64; s++)
		n += put(q, s, side, 0) > 0;
	return n;
}

static int value(signed char *q, int side)
{
	static const signed char w[4][4] = { { 100, -20, 10, 5 },
		{ -20, -50, -2, -2 }, { 10, -2, 1, 1 }, { 5, -2, 1, 1 } };
	int s, v = 0, full = 0, d = 0;

	for (s = 0; s < 64; s++) {
		int r = s >> 3, c = s & 7;

		v += q[s] * w[MIN(r, 7 - r)][MIN(c, 7 - c)];
		d += q[s];
		full += q[s] != 0;
	}
	return full == 64 ? d * side * 100 :
	       v * side + 6 * (any(q, side) - any(q, -side));
}

static int search(signed char *q, int side, int depth, int a, int z, int *at)
{
	signed char t[64];
	int s, v, top = -99999, moved = 0;

	if (!depth)
		return value(q, side);
	for (s = 0; s < 64; s++) {
		if (!put(q, s, side, 0))
			continue;
		moved = 1;
		memcpy(t, q, 64);
		put(t, s, side, 1);
		v = -search(t, -side, depth - 1, -z, -a, 0);
		if (v > top) {
			top = v;
			if (at)
				*at = s;
		}
		a = MAX(a, v);
		if (a >= z)
			break;
	}
	if (moved)
		return top;
	return any(q, -side) ? -search(q, -side, depth - 1, -z, -a, 0) :
	       value(q, side);
}

static void start(void)
{
	memset(b, 0, 64);
	b[27] = b[36] = -1;
	b[28] = b[35] = 1;
	wait = over = 0;
	last = -1;
}

static void next(int side)		/* whose turn it would be */
{
	if (!any(b, side))
		side = -side;
	if (!any(b, side))
		over = 1;
	else if (side < 0)
		wait = 8;
}

static void every(void)
{
	int s = -1;

	if (!wait || --wait)
		return;
	search(b, -1, 4, -99999, 99999, &s);
	if (s >= 0)
		put(b, s, -1, 1);
	last = s;
	next(1);
	redraw();
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		start();
	k -= ID;
	if (k >= 0 && k < 64 && !wait && !over && put(b, k, 1, 1)) {
		last = k;
		next(-1);
	}
}

static void draw(void)
{
	int i, us = 0, them = 0;

	for (i = 0; i < 64; i++)
		us += b[i] > 0, them += b[i] < 0;
	chip('n', 16, 12, "New", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "Black %d   White %d", us, them);
	grid(ID, 8, 8, 52, H - 12);
	rbox(GX - 4, GY - 4, GS * 8 + 8, GS * 8 + 8, 8, 0x0f5236);
	for (i = 0; i < 64; i++) {
		int x = CX(i & 7), y = CY(i >> 3);

		box(x + 1, y + 1, GS - 2, GS - 2, 0x2a8f5e);
		x += GS / 2, y += GS / 2;
		if (b[i]) {
			disc(x, y + 2, GS * 2 / 5, 0x0c3f29);
			disc(x, y, GS * 2 / 5, b[i] > 0 ? 0x1a1a20 : 0xf6f6f8);
			if (i == last)
				disc(x, y, GS / 12, 0xe0523f);
		} else if (!wait && !over && put(b, i, 1, 0)) {
			disc(x, y, GS / 9, 0x0f5236);
		}
	}
	if (over) {
		char t[40];

		ox->format(t, sizeof(t), "%d to %d", us, them);
		ended(us > them ? "Black won" : us < them ? "White won" :
		      "A draw", t);
	}
}

APP("Reversi", 440, 490, 320, 370, 40, .start = start, .draw = draw,
    .act = act, .every = every);
