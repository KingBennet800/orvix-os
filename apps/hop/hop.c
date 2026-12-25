/* A frog, a road and a river. 13 columns and 13 rows. */
#include "kit.h"

#define N 13
static struct { signed char v; u8 len, gap, kind; } lane[N] = {
	{ 0, 0, 0, 0 }, { 5, 4, 3, 2 }, { -4, 3, 3, 3 }, { 7, 5, 4, 2 },
	{ -5, 3, 2, 3 }, { 4, 3, 3, 2 }, { 0, 0, 0, 0 }, { -6, 2, 4, 1 },
	{ 9, 1, 5, 1 }, { -4, 1, 3, 1 }, { 5, 1, 4, 1 }, { -3, 2, 5, 1 },
	{ 0, 0, 0, 0 } };
static int x, y, t, lives, score, over, level, most, far, clock_, dead;
static u8 home[5];

static void hatch(void)
{
	x = 6 * 64, y = 12;
	far = 12;
	clock_ = 1500;
}

static void start(void)
{
	lives = 4;
	score = over = level = dead = 0;
	memset(home, 0, 5);
	most = best(0);
	hatch();
}

static int shift(int r)			/* 64ths of a square */
{
	int p = (lane[r].len + lane[r].gap) * 64, v = lane[r].v;

	return ((t * v * (4 + level) / 16) % p + p) % p;
}

static int on(int r, int at)
{
	int p = (lane[r].len + lane[r].gap) * 64;

	return ((at - shift(r)) % p + p) % p < lane[r].len * 64;
}

static void die_(void)
{
	ox->beep(130, 250);
	dead = 25;
	if (!--lives)
		over = 1, most = best(score);
}

static void act(int k)
{
	if (over) {
		if (k == 'n' || k == ' ')
			start();
		return;
	}
	if (dead)
		return;
	if (k == OX_LEFT) x -= 64;
	else if (k == OX_RIGHT) x += 64;
	else if (k == OX_DOWN && y < 12) y++;
	else if (k == OX_UP) y--;
	else return;
	x = clamp(x, 0, 12 * 64);
	ox->beep(520, 20);
	if (y < far)
		far = y, score += 10;
	if (y == 0) {
		int i = (x + 32) / 64, h = i / 3;

		if (i % 3 == 0 && h < 5 && !home[h]) {
			home[h] = 1;
			score += 50 + clock_ / 30;
			ox->beep(880, 120);
			if (home[0] + home[1] + home[2] + home[3] + home[4] == 5) {
				memset(home, 0, 5);
				level++;
				score += 200;
			}
			hatch();
		} else {
			die_();
		}
	}
	redraw();
}

static void every(void)
{
	int was;

	redraw();
	if (over)
		return;
	if (dead) {
		if (!--dead)
			hatch();
		return;
	}
	was = lane[y].len ? shift(y) : 0;
	t++;
	if (!--clock_)
		die_();
	if (y > 6 && y < 12 && (on(y, x + 14) || on(y, x + 50)))
		die_();
	if (y > 0 && y < 6) {
		if (!on(y, x + 32)) {
			die_();
			return;
		}
		was = shift(y) - was;
		if (absi(was) < 64)
			x += was;
		if (x < -32 || x > 12 * 64 + 32)
			die_();
	}
}

static void draw(void)
{
	int r, c, i, u, cx, cy;

	say(18, 12, F_BOLD, C_TEXT, "%d", score);
	mid(W / 2, 12, F_TEXT, C_TEXT2, "Best %d", most);
	rsay(W - 18, 12, F_BOLD, C_TEXT, "%d frogs", lives);
	grid(0, N, N, 40, H - 30);
	u = GS;
	for (r = 0; r < N; r++)
		box(GX, CY(r), u * N, u, r == 0 ? 0x2f7a3a : r < 6 ? 0x2a62c0 :
		    r == 6 || r == 12 ? 0x6a5a9a : 0x34343c);
	for (r = 8; r < 12; r++)
		for (c = 0; c < N; c += 2)
			box(CX(c) + u / 4, CY(r) - 1, u / 2, 2, 0x8a8a92);
	for (i = 0; i < 5; i++) {
		rbox(CX(i * 3) + 1, CY(0) + 2, u - 2, u - 2, 5, 0x1a3f8a);
		if (home[i])
			disc(CX(i * 3) + u / 2, CY(0) + u / 2, u / 3, 0x8fe060);
	}
	for (r = 1; r < 12; r++) {
		int p = (lane[r].len + lane[r].gap) * u, at;

		if (!lane[r].len)
			continue;
		for (at = shift(r) * u / 64 - p; at < N * u; at += p) {
			int a = MAX(at, 0), z = MIN(at + lane[r].len * u, N * u);

			if (z <= a)
				continue;
			cy = CY(r);
			if (lane[r].kind == 1) {
				u32 k = hsv(r * 53, 170, 235);

				rbox(GX + a + 1, cy + 5, z - a - 2, u - 10, 6,
				     k);
				if (z - a > u / 2)
					rbox(GX + a + (z - a) / 3, cy + 8,
					     (z - a) / 4, u - 16, 3, 0x20242c);
			} else if (lane[r].kind == 2) {
				rbox(GX + a, cy + 5, z - a, u - 10, u / 3,
				     0x9a6232);
				box(GX + a + 6, cy + u / 2, MAX(z - a - 12, 1),
				    2, 0x7a4a22);
			} else {
				for (i = 0; i < lane[r].len; i++) {
					cx = at + i * u + u / 2;
					if (cx > u / 3 && cx < N * u - u / 3) {
						disc(GX + cx, cy + u / 2,
						     u * 2 / 5, 0x2f8a5a);
						disc(GX + cx, cy + u / 2,
						     u / 4, 0x6ac07a);
					}
				}
			}
		}
	}
	cx = GX + x * u / 64 + u / 2, cy = CY(y) + u / 2;
	if (!dead) {
		disc(cx, cy + 2, u / 3, 0x8fe060);
		disc(cx - u / 5, cy - u / 5, u / 8 + 1, 0xd8ffb0);
		disc(cx + u / 5, cy - u / 5, u / 8 + 1, 0xd8ffb0);
	} else {
		line(cx - 8, cy - 8, cx + 8, cy + 8, 4, 0xff5a4a);
		line(cx + 8, cy - 8, cx - 8, cy + 8, 4, 0xff5a4a);
	}
	rbox(GX, H - 20, u * N, 8, 4, C_CHIP);
	rbox(GX, H - 20, MAX(u * N * clock_ / 1500, 8), 8, 4, clock_ < 400 ?
	     0xe0402f : C_FILL);
	if (over) {
		ox->format(kb, sizeof(kb), "%d points. The best is %d.", score,
			   most);
		ended("No more frogs", kb);
	}
}

APP("Hop", 480, 540, 330, 380, 20, .start = start, .draw = draw, .act = act,
    .every = every);
