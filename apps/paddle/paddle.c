/* Two bats and a ball, on 600 by 400. */
#include "kit.h"

#define SW 600
#define SH 400
static int y1 = 200, y2 = 200, bx, by, dx, dy, p1, p2, two, over, wait, tail[8][2];

static void serve(int to)
{
	bx = SW / 2 << 8;
	by = SH / 2 << 8;
	dx = to * 1300;
	dy = rnd(1200) - 600;
	wait = 45;
}

static void start(void)
{
	p1 = p2 = over = 0;
	y1 = y2 = 200;
	serve(rnd(2) ? 1 : -1);
}

static void act(int k)
{
	if (k == 't')
		two = !two;
	if (k == 't' || k == 'n' || (over && k == ' '))
		start();
}

static void bat(int side, int y)
{
	int x = side ? SW - 30 : 30, off = (by >> 8) - y;

	if ((side ? dx > 0 : dx < 0) && absi((bx >> 8) - x) < 13 &&
	    absi(off) < 42) {
		dx = -dx * 21 / 20;
		dx = clamp(dx, -3400, 3400);
		dy = off * 48;
		ox->beep(480, 20);
	}
}

static void every(void)
{
	int i, best_ = 3 + p1 / 2, aim;

	if (over)
		return;
	redraw();
	if (held('w') || (!two && held(OX_UP))) y1 -= 7;
	if (held('s') || (!two && held(OX_DOWN))) y1 += 7;
	if (two) {
		if (held(OX_UP)) y2 -= 7;
		if (held(OX_DOWN)) y2 += 7;
	} else {
		aim = dx > 0 ? by >> 8 : SH / 2;
		if (absi(aim - y2) > 10)
			y2 += clamp(aim - y2, -best_, best_);
	}
	y1 = clamp(y1, 36, SH - 36);
	y2 = clamp(y2, 36, SH - 36);
	if (wait) {
		wait--;
		return;
	}
	for (i = 7; i; i--)
		tail[i][0] = tail[i - 1][0], tail[i][1] = tail[i - 1][1];
	tail[0][0] = bx >> 8, tail[0][1] = by >> 8;
	for (i = 0; i < 2; i++) {
		bx += dx / 2;
		by += dy / 2;
		if (by < 8 << 8 || by > (SH - 8) << 8) {
			dy = by < 8 << 8 ? absi(dy) : -absi(dy);
			ox->beep(240, 15);
		}
		bat(0, y1);
		bat(1, y2);
	}
	if (bx < 0 || bx > SW << 8) {
		if (bx < 0)
			p2++;
		else
			p1++;
		ox->beep(140, 150);
		over = p1 == 11 ? 1 : p2 == 11 ? 2 : 0;
		serve(bx < 0 ? 1 : -1);
	}
}

static void move(int x, int y)
{
	(void)x;
	y1 = UY(y);
}

static void draw(void)
{
	int i;

	stage(SW, SH, 0x101016);
	for (i = 0; i < 20; i++)
		box(W / 2 - 1, PY(i * 20 + 5), 3, PS(10), 0x3a3a46);
	mid(PX(SW / 2 - 60), PY(16), F_DIGITS, 0x9a9aa8, "%d", p1);
	mid(PX(SW / 2 + 60), PY(16), F_DIGITS, 0x9a9aa8, "%d", p2);
	for (i = 7; i >= 0 && !wait; i--)
		disc(PX(tail[i][0]), PY(tail[i][1]), PS(7 - i / 2),
		     mix(0x101016, 0xffd34d, 90 - i * 11));
	disc(PX(bx >> 8), PY(by >> 8), PS(8), 0xffd34d);
	rbox(PX(24), PY(y1 - 36), PS(12), PS(72), PS(6), 0xffffff);
	rbox(PX(SW - 36), PY(y2 - 36), PS(12), PS(72), PS(6), 0xffffff);
	mid(W / 2, PY(SH - 26), F_TEXT, 0x70707e, two ?
	    "Two players. T for Orvix" : "T for two players");
	if (over)
		ended(over == 1 ? two ? "Left wins" : "You won" : two ?
		      "Right wins" : "Orvix won", "Eleven points.");
}

APP("Paddle", 660, 460, 380, 280, 16, .hold = 1, .start = start, .draw = draw,
    .act = act, .every = every, .move = move, .down = move);
