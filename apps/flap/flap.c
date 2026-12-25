/* One key. The stage is 360 by 480. */
#include "kit.h"

#define SW 360
#define SH 480
static int y, dy, gap[4], px[4], score, over, on, most, t;

static void start(void)
{
	int i;

	y = 200 << 8;
	dy = score = over = on = 0;
	most = best(0);
	for (i = 0; i < 4; i++) {
		px[i] = 420 + i * 150;
		gap[i] = 90 + rnd(220);
	}
}

static void act(int k)
{
	if (over) {
		if (k == 'n' || (k == ' ' && t > 25))
			start();
		return;
	}
	(void)k;
	on = 1;
	dy = -1500;
	ox->beep(500, 25);
}

static void down(int a, int b)
{
	(void)a; (void)b;
	act(' ');
}

static void every(void)
{
	int i, by;

	t++;
	redraw();
	if (over || !on)
		return;
	dy += 88;
	y += dy;
	by = y >> 8;
	for (i = 0; i < 4; i++) {
		px[i] -= 3;
		if (px[i] < -60) {
			px[i] += 600;
			gap[i] = 90 + rnd(220);
		}
		if (px[i] == 60 || px[i] == 59 || px[i] == 58) {
			score++;
			ox->beep(800, 40);
		}
		if (px[i] < 114 && px[i] > 36 && (by - 12 < gap[i] - 62 ||
						  by + 12 > gap[i] + 62))
			over = 1;
	}
	if (by > SH - 52)
		over = 1;
	if (y < 0)
		y = 0;
	if (over) {
		ox->beep(140, 250);
		most = best(score);
		t = 0;
	}
}

static void draw(void)
{
	int i, by = y >> 8, wing = on && !over ? t / 4 % 2 * 6 : 3;

	stage(SW, SH, 0x79cdf0);
	for (i = 0; i < 5; i++) {
		int cx = ((i * 97 - t / 4) % 460 + 460) % 460 - 50;

		disc(PX(cx), PY(330 + i % 3 * 24), PS(46), 0x9adcf5);
	}
	for (i = 0; i < 4; i++) {
		int a = gap[i] - 62, b = gap[i] + 62;

		box(PX(px[i]), PY(0), PS(54), PS(a), 0x4fb85a);
		box(PX(px[i] + 6), PY(0), PS(8), PS(a), 0x8fe08a);
		rbox(PX(px[i] - 4), PY(a - 20), PS(62), PS(20), 4, 0x3a9a48);
		box(PX(px[i]), PY(b), PS(54), PS(SH - 40 - b), 0x4fb85a);
		box(PX(px[i] + 6), PY(b), PS(8), PS(SH - 40 - b), 0x8fe08a);
		rbox(PX(px[i] - 4), PY(b), PS(62), PS(20), 4, 0x3a9a48);
	}
	box(0, PY(SH - 40), W, H, 0xd9b86a);
	box(0, PY(SH - 40), W, PS(8), 0x7ccf5a);
	disc(PX(80), PY(by), PS(14), 0xffd34d);
	disc(PX(86), PY(by - 4), PS(5), 0xffffff);
	disc(PX(88), PY(by - 4), PS(2), 0x222222);
	tri(PX(92), PY(by - 1), PX(102), PY(by + 3), PX(92), PY(by + 7),
	    0xf0803d);
	rbox(PX(66), PY(by - 2 + wing - 3), PS(14), PS(8), PS(4), 0xf0b02e);
	mid(W / 2, PY(30), F_DIGITS, 0xffffff, "%d", score);
	if (!on)
		mid(W / 2, PY(280), F_BOLD, 0xffffff, "Space or a click");
	if (over) {
		ox->format(kb, sizeof(kb), "%d. The best is %d.", score, most);
		ended("Ouch", kb);
	}
}

APP("Flap", 400, 530, 280, 370, 20, .start = start, .draw = draw, .act = act,
    .every = every, .down = down);
