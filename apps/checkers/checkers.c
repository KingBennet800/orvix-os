/* Checkers, by the rules played in America. */
#include "kit.h"

struct cb { signed char b[64]; };		/* 1 a man, 2 a king */
struct jump { u8 a, b; };

static struct cb p;
static int sel = -1, chain = -1, wait, over;

static int steps(const struct cb *q, int s, int side, struct jump *o, int jumps)
{
	int v = q->b[s] * side, dy, dx, k = 0, r = s >> 3, c = s & 7;

	if (v <= 0)
		return 0;
	for (dy = -1; dy <= 1; dy += 2)
		for (dx = -1; dx <= 1; dx += 2) {
			int y = r + dy, x = c + dx;

			if ((v == 1 && dy == side) || ((y | x) & ~7))
				continue;
			if (!jumps) {
				if (!q->b[y * 8 + x])
					o[k++] = (struct jump){ s, y * 8 + x };
				continue;
			}
			if (q->b[y * 8 + x] * side < 0) {
				y += dy, x += dx;
				if (!((y | x) & ~7) && !q->b[y * 8 + x])
					o[k++] = (struct jump){ s, y * 8 + x };
			}
		}
	return k;
}

static int all(const struct cb *q, int side, struct jump *o, int *jumps)
{
	int s, n = 0;

	for (*jumps = 1; *jumps >= 0 && !n; --*jumps)
		for (s = 0; s < 64; s++)
			n += steps(q, s, side, o + n, *jumps);
	++*jumps;
	return n;
}

/* 1: it jumped and has more to jump. */
static int go(struct cb *q, struct jump m, int side)
{
	struct jump o[4];
	int j = absi(m.a - m.b) > 10, was = q->b[m.a];

	q->b[m.b] = q->b[m.a];
	q->b[m.a] = 0;
	if (j)
		q->b[(m.a + m.b) / 2] = 0;
	if (m.b >> 3 == (side > 0 ? 0 : 7))
		q->b[m.b] = (signed char)(2 * side);
	return j && was == q->b[m.b] && steps(q, m.b, side, o, 1);
}

static int search(const struct cb *q, int side, int from, int depth, int a,
		  int b, struct jump *pick)
{
	struct jump m[48];
	int n, i, j, v, top = -9999;

	if (depth <= 0 && from < 0) {
		for (v = i = 0; i < 64; i++) {
			int k = q->b[i], r = i >> 3;

			v += k == 1 ? 100 + (7 - r) * 3 : k == -1 ?
			     -100 - r * 3 : k * 90;
		}
		return v * side + rnd(5);
	}
	n = from >= 0 ? steps(q, from, side, m, 1) : all(q, side, m, &j);
	for (i = 0; i < n; i++) {
		struct cb t = *q;

		if (go(&t, m[i], side))
			v = search(&t, side, m[i].b, depth, a, b, 0);
		else
			v = -search(&t, -side, -1, depth - 1, -b, -a, 0);
		if (v > top) {
			top = v;
			if (pick)
				*pick = m[i];
		}
		a = MAX(a, v);
		if (a >= b)
			break;
	}
	return top;
}

static void start(void)
{
	int i;

	for (i = 0; i < 64; i++)
		p.b[i] = ((i >> 3) + i) & 1 ? i < 24 ? -1 : i > 39 ? 1 : 0 : 0;
	sel = chain = -1;
	wait = over = 0;
}

static void every(void)
{
	struct jump m = { 0, 0 }, o[48];
	int j;

	if (!wait || --wait)
		return;
	search(&p, -1, chain, 6, -9999, 9999, &m);
	if (go(&p, m, -1)) {
		chain = m.b;
		wait = 6;
	} else {
		chain = -1;
		if (!all(&p, 1, o, &j))
			over = 2;
	}
	redraw();
}

static void act(int k)
{
	int s = k - ID, i, n, j;
	struct jump m[48];

	redraw();
	if (k == 'n')
		start();
	if (s < 0 || s > 63 || wait || over)
		return;
	n = all(&p, 1, m, &j);
	for (i = 0; i < n; i++)
		if (m[i].a == sel && m[i].b == s) {
			if (go(&p, m[i], 1)) {
				sel = chain = s;
				return;
			}
			sel = chain = -1;
			if (all(&p, -1, m, &j))
				wait = 8;
			else
				over = 1;
			return;
		}
	if (chain < 0)
		sel = p.b[s] > 0 ? s : -1;
}

static void draw(void)
{
	int i, n, j, us = 0, them = 0;
	struct jump m[48];

	for (i = 0; i < 64; i++)
		us += p.b[i] > 0, them += p.b[i] < 0;
	chip('n', 16, 12, "New", 0);
	rsay(W - 18, 18, F_TEXT, C_TEXT2, "You %d, Orvix %d", us, them);
	grid(ID, 8, 8, 52, H - 12);
	n = wait || over ? 0 : all(&p, 1, m, &j);
	for (i = 0; i < 64; i++) {
		int c = i & 7, r = i >> 3, x = CX(c), y = CY(r), q, f = 0;

		box(x, y, GS, GS, (c + r) & 1 ? 0x5a4038 : 0xe8d8c0);
		for (q = 0; q < n; q++)
			f |= m[q].a == i && (chain < 0 || chain == i);
		if (f)
			ring(x + 2, y + 2, GS - 4, GS - 4, 6, 0xffd34d,
			     i == sel ? 3 : 1);
		x += GS / 2, y += GS / 2;
		if (p.b[i]) {
			u32 k = p.b[i] > 0 ? 0xd8453a : 0x26262c;

			disc(x, y + 2, GS * 2 / 5, 0x1a1210);
			disc(x, y, GS * 2 / 5, k);
			disc(x, y, GS * 3 / 10, mix(k, 0xffffff, 40));
			disc(x, y, GS / 4, k);
			if (absi(p.b[i]) == 2)
				tri(x - GS / 6, y + GS / 9, x, y - GS / 6,
				    x + GS / 6, y + GS / 9, 0xffd34d);
		}
	}
	for (i = 0; i < n; i++)
		if (m[i].a == sel)
			disc(CX(m[i].b & 7) + GS / 2, CY(m[i].b >> 3) + GS / 2,
			     GS / 8, 0xffd34d);
	if (over)
		ended(over == 1 ? "You won" : "Orvix won",
		      "The other side cannot move any more.");
}

APP("Checkers", 440, 490, 320, 370, 50, .start = start, .draw = draw,
    .act = act, .every = every);
