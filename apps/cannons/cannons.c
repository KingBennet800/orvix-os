/* Cannons, 640 by 400. */
#include "kit.h"

#define SW 640
#define SH 400
static short land[SW];
static int at[2], an[2], hard[2], hp[2], turn, bx, by, dx, dy, fly, wind, two,
	   over, boom, ex, ey, wait, win[2], sky, last_[2], n[2];

static void ground(int i)
{
	int k;

	for (k = at[i] - 14; k <= at[i] + 14; k++)
		land[k] = land[at[i]];
}

static void begin(void)
{
	int i, a = rnd(TURN), b = rnd(TURN), c = 40 + rnd(60);

	for (i = 0; i < SW; i++)
		land[i] = (short)(250 + sn(i * 2 + a) * c / 16384 + sn(i * 5 +
				  b) * 22 / 16384);
	at[0] = 50 + rnd(70), at[1] = SW - 50 - rnd(70);
	ground(0), ground(1);
	an[0] = 45, an[1] = 135;
	hard[0] = hard[1] = 60;
	hp[0] = hp[1] = 100;
	wind = rnd(41) - 20;
	fly = over = boom = 0;
	n[0] = n[1] = 0;
	turn = rnd(2);
	wait = 50;
	sky = rnd(2);
}

static void fire(void)
{
	int a = an[turn], c = cs(a * 1024 / 360), s = sn(a * 1024 / 360);

	bx = (at[turn] << 8) + c * 22 / 64;
	by = ((land[at[turn]] - 10) << 8) - s * 22 / 64;
	dx = c * hard[turn] / 900;
	dy = -s * hard[turn] / 900;
	fly = 1;
	ox->beep(90, 120);
}

static void act(int k)
{
	redraw();
	if (k == 't') {
		two = !two;
		win[0] = win[1] = 0;
		begin();
	}
	if (over && (k == 'n' || k == ' ')) {
		begin();
		return;
	}
	if (fly || over || boom || wait || (turn && !two))
		return;
	if (k == OX_LEFT) an[turn] = MIN(an[turn] + 1, 180);
	if (k == OX_RIGHT) an[turn] = MAX(an[turn] - 1, 0);
	if (k == OX_UP) hard[turn] = MIN(hard[turn] + 1, 100);
	if (k == OX_DOWN) hard[turn] = MAX(hard[turn] - 1, 10);
	if (k == ' ' || k == '\n')
		fire();
}

static void move(int x, int y)
{
	int ax = UX(x) - at[turn], ay = land[at[turn]] - 10 - UY(y);

	if (fly || over || boom || (turn && !two) || ay < 0)
		return;
	an[turn] = clamp(angle(ay, ax) * 360 / 1024, 0, 180);
	hard[turn] = clamp((int)root((u32)(ax * ax + ay * ay)) / 3, 10, 100);
	redraw();
}

static void think(void)
{
	int far = at[0] - at[1];

	/* The first one is a guess, and then it corrects itself. */
	if (!n[1]) {
		an[1] = 120 + rnd(20);
		hard[1] = 50 + absi(far) / 14 + rnd(9) - 4;
	} else {
		hard[1] += clamp((last_[1] - at[0]) / 12, -14, 14) + rnd(5) - 2;
		if (absi(last_[1] - at[1]) < 60)
			an[1] = 105 + rnd(15);
	}
	hard[1] = clamp(hard[1], 15, 100);
}

static void every(void)
{
	int i, k, px, py;

	if (wait) {
		if (!--wait && turn && !two && !over && !fly)
			think(), fire();
		return;
	}
	if (boom) {
		redraw();
		if (++boom < 28)
			return;
		boom = 0;
		if (hp[0] <= 0 || hp[1] <= 0) {
			over = hp[1] <= 0 ? 1 : 2;
			win[over - 1]++;
			return;
		}
		turn ^= 1;
		wind = rnd(41) - 20;
		wait = 25;
		return;
	}
	if (!fly)
		return;
	redraw();
	for (i = 0; i < 3; i++) {
		dy += 11;
		dx += wind / 10;
		bx += dx, by += dy;
		px = bx >> 8, py = by >> 8;
		if (px < 0 || px >= SW) {
			fly = 0;
			last_[turn] = px;
			n[turn]++;
			turn ^= 1;
			wind = rnd(41) - 20;
			wait = 25;
			return;
		}
		if (py < 0)
			continue;
		if (py >= land[px] || (fly > 9 && (absi(px - at[0]) < 13 ||
		    absi(px - at[1]) < 13) && absi(py - land[px] + 8) < 10)) {
			ex = px, ey = py;
			fly = 0, boom = 1;
			last_[turn] = px;
			n[turn]++;
			ox->beep(60, 250);
			for (k = MAX(px - 26, 0); k < MIN(px + 27, SW); k++) {
				int q = (int)root((u32)(26 * 26 - (k - px) *
							(k - px)));

				if (land[k] < py + q)
					land[k] = (short)MIN(MAX(land[k], py +
							q * 3 / 4), SH - 14);
			}
			for (k = 0; k < 2; k++) {
				int d = absi(at[k] - px) + absi(land[at[k]] -
								py) / 3;

				if (d < 40)
					hp[k] -= MAX(70 - d * 2, 8);
				ground(k);
			}
			return;
		}
		fly++;
	}
}

static void draw(void)
{
	int i;
	static const u32 col[2] = { 0x2f6fe0, 0xe0503a };

	stage(SW, SH, sky ? 0xf4b888 : 0x9ad4f4);
	disc(PX(520), PY(70), PS(28), sky ? 0xff7a4a : 0xfff0a0);
	for (i = 0; i < SW; i += 4) {
		int a = PX(i), b = PX(i + 4);

		box(a, PY(land[i]), b - a, H, 0x6a9a48);
		box(a, PY(land[i]), b - a, PS(5), 0x8ac85a);
	}
	for (i = 0; i < 2; i++) {
		int gx = at[i], gy = land[at[i]], a = an[i] * 1024 / 360;

		line(PX(gx), PY(gy - 10), PX(gx + cs(a) * 22 / 16384), PY(gy -
		     10 - sn(a) * 22 / 16384), PS(7), 0x33363e);
		disc(PX(gx), PY(gy - 8), PS(10), col[i]);
		rbox(PX(gx - 15), PY(gy - 7), PS(30), PS(9), PS(4), 0x33363e);
		rbox(PX(gx - 20), PY(gy + 14), PS(40), PS(5), 2, 0x2a3a20);
		if (hp[i] > 0)
			rbox(PX(gx - 20), PY(gy + 14), MAX(PS(hp[i] * 2 / 5), 3),
			     PS(5), 2, 0x7df08a);
	}
	if (fly)
		disc(PX(bx >> 8), PY(by >> 8), PS(4), 0x202020);
	if (boom) {
		disc(PX(ex), PY(ey), PS(MIN(boom * 2, 28)), 0xff9a3a);
		disc(PX(ex), PY(ey), PS(MIN(boom, 17)), 0xfff0a0);
	}
	say(PX(14), PY(10), F_BOLD, col[0], "%d", win[0]);
	rsay(PX(SW - 14), PY(10), F_BOLD, col[1], "%d", win[1]);
	mid(W / 2, PY(8), F_BOLD, 0x2a2a30, "Wind %s %d", wind < 0 ? "<" : ">",
	    absi(wind));
	if (!over && !(turn && !two))
		mid(W / 2, PY(30), F_TEXT, 0x3a3a44, "%s %d degrees, %d hard",
		    turn ? "Red:" : two ? "Blue:" : "You:", an[turn],
		    hard[turn]);
	if (over)
		ended(over == 1 ? two ? "Blue wins" : "You won" : two ?
		      "Red wins" : "Orvix won", "Another hill?");
}

APP("Cannons", 700, 440, 420, 270, 20, .start = begin, .draw = draw,
    .act = act, .every = every, .down = move, .move = move);
