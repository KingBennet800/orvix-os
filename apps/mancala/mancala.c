/* Mancala, as Kalah: 0-5 ours, 6 our store, 7-12 theirs, 13 theirs. */
#include "kit.h"

struct bd { u8 h[14]; };
static struct bd b;
static int side, wait, over, last = -1;

static int sow(struct bd *q, int s, int who)	/* 1: goes again */
{
	int n = q->h[s], mine = who ? 13 : 6, i, a = 0, z = 0;

	q->h[s] = 0;
	while (n) {
		s = (s + 1) % 14;
		if (s == 19 - mine)
			continue;
		q->h[s]++;
		n--;
	}
	if (s != mine && s / 7 == who && q->h[s] == 1 && q->h[12 - s]) {
		q->h[mine] = (u8)(q->h[mine] + 1 + q->h[12 - s]);
		q->h[s] = q->h[12 - s] = 0;
	}
	for (i = 0; i < 6; i++)
		a += q->h[i], z += q->h[7 + i];
	if (!a || !z) {
		for (i = 0; i < 6; i++)
			q->h[i] = q->h[7 + i] = 0;
		q->h[6] = (u8)(q->h[6] + a);
		q->h[13] = (u8)(q->h[13] + z);
		return -1;
	}
	return s == mine;
}

static int search(const struct bd *q, int who, int depth, int a, int z,
		  int *at)
{
	int i, v, top = -999, r;

	if (!depth)
		return (q->h[6] - q->h[13]) * (who ? -1 : 1);
	for (i = 5; i >= 0; i--) {
		struct bd t = *q;

		if (!q->h[who * 7 + i])
			continue;
		r = sow(&t, who * 7 + i, who);
		v = r < 0 ? (t.h[6] - t.h[13]) * (who ? -3 : 3) :
		    r ? search(&t, who, depth - 1, a, z, 0) :
		    -search(&t, !who, depth - 1, -z, -a, 0);
		if (v > top) {
			top = v;
			if (at)
				*at = who * 7 + i;
		}
		a = MAX(a, v);
		if (a >= z)
			break;
	}
	return top;
}

static void start(void)
{
	memset(b.h, 4, 14);
	b.h[6] = b.h[13] = 0;
	side = wait = over = 0;
	last = -1;
}

static void take(int s)
{
	int r = sow(&b, s, side);

	last = s;
	ox->beep(side ? 300 : 440, 50);
	if (r < 0)
		over = 1;
	else if (!r)
		side = !side;
	wait = side && !over ? 14 : 0;
}

static void every(void)
{
	int s = 7;

	if (!wait || --wait)
		return;
	search(&b, 1, 8, -999, 999, &s);
	take(s);
	redraw();
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		start();
	k -= k >= ID ? ID : '1';
	if (k >= 0 && k < 6 && !side && !over && b.h[k])
		take(k);
}

static void seeds(int x, int y, int r, int n, int id)
{
	int i, m = MIN(n, 20);

	for (i = 0; i < m; i++) {
		int a = i * 389 + id * 77, d = r * (i % 7 * 3 + 2) / 30;

		disc(x + d * cs(a) / 16384, y + d * sn(a) / 16384, 6,
		     hsv(28 + i * 53 % 24, 120 + i * 37 % 90, 250 - i % 4 * 18));
	}
}

static void draw(void)
{
	int i, u = (W - 48) / 8, y0 = 76, h = H - y0 - 40, r, x, y;

	chip('n', 16, 12, "New", 0);
	rsay(W - 18, 18, F_TEXT, C_TEXT2, side ? "Orvix sows" :
	     "Your turn: the lower row");
	rbox(16, y0, W - 32, h, 34, 0x9c6233);
	ring(16, y0, W - 32, h, 34, 0x6d4220, 3);
	r = MIN(u, h / 2) / 2 - 7;
	for (i = 0; i < 14; i++) {
		if (i % 7 == 6) {
			x = i == 6 ? W - 24 - u / 2 : 24 + u / 2;
			rbox(x - r, y0 + 34, 2 * r, h - 68, r, 0x55300f);
			seeds(x, y0 + h / 2, r, b.h[i], i);
			mid(x, y0 + 10, F_BOLD, 0xffffff, "%d", b.h[i]);
			continue;
		}
		x = 24 + u + u / 2 + (i < 6 ? i : 12 - i) * u;
		y = y0 + (i < 6 ? h * 3 / 4 - 6 : h / 4 + 6);
		disc(x, y, r, i == last ? 0x7a4a1c : 0x55300f);
		seeds(x, y, r, b.h[i], i);
		mid(x, i < 6 ? y0 + h - 24 : y0 + 4, F_BOLD, 0xffe6c4, "%d",
		    b.h[i]);
		if (i < 6 && !side)
			zone(ID + i, x - r, y - r, 2 * r, 2 * r);
	}
	mid(W / 2, H - 30, F_TEXT, C_TEXT3,
	    "Your store is on the right, and Orvix's on the left");
	if (over) {
		char t[40];

		ox->format(t, sizeof(t), "%d to %d", b.h[6], b.h[13]);
		ended(b.h[6] > b.h[13] ? "You won" : b.h[6] < b.h[13] ?
		      "Orvix won" : "A draw", t);
	}
}

APP("Mancala", 640, 340, 480, 300, 50, .start = start, .draw = draw,
    .act = act, .every = every);
