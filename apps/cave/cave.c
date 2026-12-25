/* A cave that goes on. 600 by 340. */
#include "kit.h"

#define SW 600
#define SH 340
#define N 62
static short mid_[N], gap[N], gem[N];
static int off, y, dy, dist, over, on, most, got, way, press, t, trail[20];

static void next(int i)
{
	int last = mid_[(i + N - 1) % N];

	if (!rnd(9))
		way = rnd(13) - 6;
	gap[i] = (short)MAX(112 - dist / 160, 52);
	mid_[i] = (short)clamp(last + way, gap[i] + 14, SH - gap[i] - 14);
	if (mid_[i] == gap[i] + 14 || mid_[i] == SH - gap[i] - 14)
		way = -way;
	gem[i] = (short)(dist && !rnd(22) ? mid_[i] + rnd(gap[i]) - gap[i] / 2 :
			 0);
}

static void start(void)
{
	int i;

	dist = over = got = way = off = on = 0;
	mid_[N - 1] = SH / 2;
	for (i = 0; i < N; i++)
		next(i);
	y = SH / 2 << 8;
	dy = 0;
	most = best(0);
	for (i = 0; i < 20; i++)
		trail[i] = SH / 2;
}

static void act(int k)
{
	if (over) {
		if (k == 'n' || (k == ' ' && t > 20))
			start();
	} else {
		on = 1;
	}
}

static void down(int a, int b) { (void)a; (void)b; press = 1; act('.'); }
static void up(int a, int b) { (void)a; (void)b; press = 0; }

static void every(void)
{
	int i, k, py;

	t++;
	if (over || !on)
		return;
	redraw();
	dy += held(' ') || held(OX_UP) || press ? -52 : 46;
	dy = clamp(dy, -1500, 1500);
	y += dy;
	dist += 5;
	off += 5;
	if (off >= 10) {
		off -= 10;
		memmove(mid_, mid_ + 1, sizeof(mid_) - 2);
		memmove(gap, gap + 1, sizeof(gap) - 2);
		memmove(gem, gem + 1, sizeof(gem) - 2);
		next(N - 1);
	}
	py = y >> 8;
	memmove(trail + 1, trail, sizeof(trail) - 4);
	trail[0] = py;
	for (i = 10; i < 14; i++) {
		k = absi(py - mid_[i]) + 7;
		if (gem[i] && absi(gem[i] - py) < 18) {
			gem[i] = 0;
			got++;
			ox->beep(1000, 60);
		}
		if (k > gap[i]) {
			over = 1;
			t = 0;
			most = best(dist / 20 + got * 25);
			ox->beep(100, 350);
			return;
		}
	}
}

static void draw(void)
{
	int i, py = y >> 8;

	stage(SW, SH, 0x140c24);
	for (i = 0; i < N - 1; i++) {
		int x0 = PX(i * 10 - off), w = PX(i * 10 + 10 - off) - x0,
		    a = mid_[i] - gap[i], b = mid_[i] + gap[i];

		box(x0, 0, w, PY(a), 0x5a3a8a);
		box(x0, PY(b), w, H, 0x5a3a8a);
		box(x0, PY(a) - 5, w, 5, 0x9a70d8);
		box(x0, PY(b), w, 5, 0x9a70d8);
		if (gem[i]) {
			int gx = PX(i * 10 - off), gy = PY(gem[i]), r = PS(8);

			tri(gx, gy - r, gx - r, gy, gx + r, gy, 0x7df0ff);
			tri(gx, gy + r, gx - r, gy, gx + r, gy, 0x3ab0e0);
		}
	}
	for (i = 1; i < 20; i++)
		disc(PX(112 - i * 5), PY(trail[i]), PS(4 - i / 6),
		     mix(0x140c24, 0xffa030, 200 - i * 9));
	tri(PX(110), PY(py - 9), PX(110), PY(py + 9), PX(134), PY(py + dy /
	    400), 0xffd34d);
	say(PX(12), PY(8), F_BOLD, 0xffffff, "%d", dist / 20 + got * 25);
	rsay(PX(SW - 12), PY(8), F_TEXT, 0xe0d0ff, "Best %d", most);
	if (!on)
		mid(W / 2, PY(SH / 2 - 40), F_BOLD, 0xffffff,
		    "Hold Space or the button to rise");
	if (over) {
		ox->format(kb, sizeof(kb), "%d far, %d crystals. Best %d.",
			   dist / 20, got, most);
		ended("The cave has won", kb);
	}
}

APP("Cave", 680, 390, 380, 220, 20, .hold = 1, .start = start, .draw = draw,
    .act = act, .every = every, .down = down, .up = up);
