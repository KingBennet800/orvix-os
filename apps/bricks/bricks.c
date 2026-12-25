/* Bricks. The stage is 480 by 400, and places are in 256ths. */
#include "kit.h"

#define SW 480
#define SH 400
static u8 b[8][12];
static struct { int x, y, dx, dy, on; } ball[4];
static struct { int x, y, what; } drop;
static int bat, wide, lives, score, level, stuck, over, most, left, slow;

static void wall(void)
{
	int r, c;

	memset(b, 0, sizeof(b));
	for (left = r = 0; r < 8; r++)
		for (c = 0; c < 12; c++) {
			int on = level % 4 == 0 ? r < 5 : level % 4 == 1 ?
				 (r + c) % 2 : level % 4 == 2 ? r <= c && r <=
				 11 - c : c % 4 != 3;

			if (on)
				b[r][c] = (u8)(r < 2 && level > 1 ? 2 : 1),
				left++;
		}
}

static void serve(void)
{
	memset(ball, 0, sizeof(ball));
	ball[0].on = stuck = 1;
	wide = 72;
	slow = drop.what = 0;
}

static void start(void)
{
	lives = 3;
	score = level = over = 0;
	bat = SW / 2;
	most = best(0);
	wall();
	serve();
}

static void act(int k)
{
	if (over) {
		if (k == 'n' || k == ' ')
			start();
		return;
	}
	if ((k == ' ' || k == OX_UP) && stuck) {
		stuck = 0;
		ball[0].dx = 300 - rnd(600);
		ball[0].dy = -900 - level * 60;
	}
}

static void down(int x, int y)
{
	(void)x; (void)y;
	act(' ');
}

static void hit(int r, int c)
{
	if (--b[r][c]) {
		ox->beep(300, 20);
		return;
	}
	left--;
	score += 10 * (8 - r);
	ox->beep(500 + (8 - r) * 40, 25);
	if (!drop.what && !rnd(7)) {
		drop.what = 1 + rnd(3);
		drop.x = c * 40 + 20;
		drop.y = 50 + r * 18;
	}
}

static void fly(int i)
{
	int x, y, r, c, v = slow ? 3 : 4, s;

	for (s = 0; s < 3; s++) {
		ball[i].x += ball[i].dx * v / 12;
		x = ball[i].x >> 8, y = ball[i].y >> 8;
		if (x < 6 || x > SW - 6) {
			ball[i].dx = x < 6 ? absi(ball[i].dx) : -absi(ball[i].dx);
			ox->beep(240, 10);
		}
		r = (y - 40) / 18, c = x / 40;
		if (y >= 40 && r < 8 && x >= 0 && c < 12 && b[r][c]) {
			hit(r, c);
			ball[i].dx = -ball[i].dx;
			ball[i].x += ball[i].dx * v / 6;
		}
		ball[i].y += ball[i].dy * v / 12;
		x = ball[i].x >> 8, y = ball[i].y >> 8;
		if (y < 6)
			ball[i].dy = absi(ball[i].dy);
		r = (y - 40) / 18, c = clamp(x / 40, 0, 11);
		if (y >= 40 && r < 8 && b[r][c]) {
			hit(r, c);
			ball[i].dy = -ball[i].dy;
			ball[i].y += ball[i].dy * v / 6;
		}
		if (ball[i].dy > 0 && y > SH - 34 && y < SH - 18 &&
		    absi(x - bat) < wide / 2 + 6) {
			ball[i].dy = -absi(ball[i].dy) - 6;
			ball[i].dx = (x - bat) * 1500 / wide;
			ox->beep(360, 20);
		}
		if (y > SH + 10)
			ball[i].on = 0;
	}
}

static void every(void)
{
	int i, n = 0;

	if (over)
		return;
	if (held(OX_LEFT) || held('a')) bat -= 9;
	if (held(OX_RIGHT) || held('d')) bat += 9;
	bat = clamp(bat, wide / 2, SW - wide / 2);
	if (stuck) {
		ball[0].x = bat << 8;
		ball[0].y = (SH - 34) << 8;
	} else {
		for (i = 0; i < 4; i++)
			if (ball[i].on)
				fly(i), n += ball[i].on;
		if (!n) {
			ox->beep(150, 200);
			if (!--lives)
				over = 1, most = best(score);
			else
				serve();
		}
	}
	if (drop.what) {
		drop.y += 3;
		if (drop.y > SH)
			drop.what = 0;
		else if (drop.y > SH - 34 && absi(drop.x - bat) < wide / 2 + 8) {
			score += 50;
			ox->beep(880, 60);
			if (drop.what == 1)
				wide = 120;
			else if (drop.what == 2)
				slow = 1;
			else
				for (i = 1; i < 3; i++) {
					ball[i] = ball[0];
					ball[i].x = bat << 8;
					ball[i].y = (SH - 40) << 8;
					ball[i].dx = i == 1 ? 500 : -500;
					ball[i].dy = -900;
					ball[i].on = 1;
				}
			drop.what = 0;
		}
	}
	if (!left) {
		level++;
		wall();
		serve();
	}
	redraw();
}

static void move(int x, int y)
{
	(void)y;
	bat = clamp(UX(x), wide / 2, SW - wide / 2);
}

static void draw(void)
{
	int r, c, i;

	stage(SW, SH, 0x14141c);
	for (r = 0; r < 8; r++)
		for (c = 0; c < 12; c++)
			if (b[r][c]) {
				u32 k = hsv(r * 26, 190, 240);

				rbox(PX(c * 40 + 1), PY(40 + r * 18), PS(38),
				     PS(16), 3, b[r][c] > 1 ? 0xc8ccd8 : k);
				box(PX(c * 40 + 3), PY(41 + r * 18), PS(34), 1,
				    mix(k, 0xffffff, 120));
			}
	rbox(PX(bat - wide / 2), PY(SH - 28), PS(wide), PS(10), PS(5), 0xffffff);
	for (i = 0; i < 4; i++)
		if (ball[i].on)
			disc(KX + (ball[i].x >> 4) * KS / 4096, KY +
			     (ball[i].y >> 4) * KS / 4096, PS(6), 0xffd34d);
	if (drop.what) {
		rbox(PX(drop.x - 14), PY(drop.y - 7), PS(28), PS(14), PS(7),
		     drop.what == 1 ? 0x3fb56b : drop.what == 2 ? 0x3a83ee :
		     0xf06a9a);
	}
	say(PX(10), PY(8), F_BOLD, 0xffffff, "%d", score);
	mid(W / 2, PY(8), F_TEXT, 0xa0a0b0, "Level %d", level + 1);
	for (i = 0; i < lives; i++)
		disc(PX(SW - 14 - i * 18), PY(18), PS(5), 0xffd34d);
	if (stuck && !over)
		mid(W / 2, PY(280), F_TEXT, 0xc8c8d4, "Space or a click lets "
		    "it go");
	if (over) {
		ox->format(kb, sizeof(kb), "%d points. The best is %d.", score,
			   most);
		ended("No balls left", kb);
	}
}

APP("Bricks", 600, 500, 360, 300, 16, .hold = 1, .start = start, .draw = draw,
    .act = act, .every = every, .down = down, .move = move);
