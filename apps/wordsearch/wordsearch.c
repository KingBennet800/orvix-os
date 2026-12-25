/* Word search. */
#include "kit.h"
#include "../words.h"

#define N 13
#define K 10
static char b[N * N];
static const char *w[K];
static struct { u8 a, z, got; } at[K];
static int sel = -1, over_, cur = -1, found, secs;
static u32 since;
static const signed char d[8][2] = { {0,1},{1,0},{1,1},{-1,1},{0,-1},{-1,0},
				     {-1,-1},{1,-1} };

static void start(void)
{
	int i, k, t, tries;

	(void)five;
	memset(b, 0, sizeof(b));
	for (i = 0; i < K; i++) {
		for (tries = 0; ; tries++) {
			int l, y, x, q;

			w[i] = longer[rnd(LEN(longer))];
			for (k = 0; k < i && w[k] != w[i]; k++)
				;
			l = (int)strlen(w[i]);
			if (k < i || l > 9)
				continue;
			t = rnd(8);
			y = rnd(N), x = rnd(N);
			if (y + d[t][0] * (l - 1) < 0 ||
			    y + d[t][0] * (l - 1) >= N ||
			    x + d[t][1] * (l - 1) < 0 ||
			    x + d[t][1] * (l - 1) >= N)
				continue;
			for (q = 0; q < l; q++) {
				int c = b[(y + d[t][0] * q) * N + x +
					  d[t][1] * q];

				if (c && c != w[i][q])
					break;
			}
			if (q < l)
				continue;
			for (q = 0; q < l; q++)
				b[(y + d[t][0] * q) * N + x + d[t][1] * q] =
					w[i][q];
			at[i].a = (u8)(y * N + x);
			at[i].z = (u8)((y + d[t][0] * (l - 1)) * N + x +
				       d[t][1] * (l - 1));
			at[i].got = 0;
			break;
		}
	}
	for (i = 0; i < N * N; i++)
		if (!b[i])
			b[i] = (char)('a' + rnd(26));
	sel = cur = -1;
	over_ = found = secs = 0;
	since = ox->ms();
}

static int try(int a, int z)
{
	int i;

	for (i = 0; i < K; i++)
		if (!at[i].got && ((at[i].a == a && at[i].z == z) ||
				   (at[i].a == z && at[i].z == a))) {
			at[i].got = 1;
			found++;
			over_ = found == K;
			ox->beep(600 + found * 30, 80);
			return 1;
		}
	return 0;
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		start();
	k -= ID;
	if (k < 0 || k >= N * N || over_)
		return;
	if (sel >= 0 && k != sel) {
		try(sel, k);
		sel = cur = -1;
	} else {
		sel = cur = k;
	}
}

static int under(int x, int y)
{
	int c = (x - GX) / GS, r = (y - GY) / GS;

	return x < GX || y < GY || c >= N || r >= N ? -1 : r * N + c;
}

static void move(int x, int y)
{
	int t = under(x, y);

	if (sel >= 0 && t >= 0 && t != cur) {
		cur = t;
		redraw();
	}
}

static void up(int x, int y)
{
	int t = under(x, y);

	if (sel >= 0 && t >= 0 && t != sel) {
		try(sel, t);
		sel = cur = -1;
		redraw();
	}
}

static void every(void)
{
	if (over_ || ox->ms() - since < 1000)
		return;
	since += 1000;
	secs++;
	redraw();
}

static void band(int a, int z, u32 c)
{
	line(CX(a % N) + GS / 2, CY(a / N) + GS / 2, CX(z % N) + GS / 2,
	     CY(z / N) + GS / 2, GS * 3 / 4, c);
	disc(CX(a % N) + GS / 2, CY(a / N) + GS / 2, GS * 3 / 8, c);
	disc(CX(z % N) + GS / 2, CY(z / N) + GS / 2, GS * 3 / 8, c);
}

static void draw(void)
{
	int i, full = W;

	chip('n', 16, 12, "New", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "%d of %d   %d:%02d", found, K,
	     secs / 60, secs % 60);
	W -= 140;
	grid(ID, N, N, 54, H - 14);
	W = full;
	for (i = 0; i < K; i++)
		if (at[i].got)
			band(at[i].a, at[i].z, mix(C_BACK, hsv(i * 36, 200, 235),
						  120));
	if (sel >= 0)
		band(sel, cur, mix(C_BACK, C_ACC, 130));
	for (i = 0; i < N * N; i++)
		mid(CX(i % N) + GS / 2, CY(i / N) + GS / 2 - 10, F_BOLD, C_TEXT,
		    "%c", b[i] - 32);
	for (i = 0; i < K; i++) {
		int y = 66 + i * 30;

		say(W - 130, y, F_TEXT, at[i].got ? C_TEXT3 : C_TEXT, "%s",
		    w[i]);
		if (at[i].got)
			box(W - 132, y + 10, ox->text_w(w[i], F_TEXT) + 4, 2,
			    C_ACC);
	}
	if (over_) {
		ox->format(kb, sizeof(kb), "In %d:%02d.", secs / 60, secs % 60);
		ended("All ten", kb);
	}
}

APP("Word Search", 620, 520, 500, 420, 250, .start = start, .draw = draw,
    .act = act, .move = move, .up = up, .every = every);
