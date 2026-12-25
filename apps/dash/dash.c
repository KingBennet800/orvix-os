/* Running. 640 by 280. */
#include "kit.h"

#define SW 640
#define SH 280
#define FLOOR 226
static struct { int x, kind; } th[3];		/* 1-3 cactus, 4 5 bird */
static int y, dy, dist, v, over, most, on, low, t;

static void start(void)
{
	int i;

	for (i = 0; i < 3; i++)
		th[i].x = 700 + i * 340, th[i].kind = 1 + rnd(3);
	y = dy = dist = over = low = 0;
	v = 1500;
	most = best(0);
}

static void act(int k)
{
	if (over) {
		if (k == 'n' || (k == ' ' && t > 20))
			start(), on = 1;
		return;
	}
	if (k == ' ' || k == OX_UP) {
		on = 1;
		if (!y) {
			dy = 2650;
			ox->beep(480, 30);
		}
	}
}

static void down(int a, int b)
{
	(void)a; (void)b;
	act(' ');
}

static void every(void)
{
	int i, far = 0, top;

	t++;
	redraw();
	if (over || !on)
		return;
	v += 1;
	dist += v / 256;
	low = held(OX_DOWN);
	if (y > 0 || dy > 0) {
		dy -= (held(' ') || held(OX_UP)) && dy > 0 ? 105 : low ? 330 :
		      190;
		y += dy;
		if (y <= 0)
			y = dy = 0;
	}
	top = low && !y ? 26 : 46;
	for (i = 0; i < 3; i++)
		far = MAX(far, th[i].x);
	for (i = 0; i < 3; i++) {
		int w = th[i].kind == 3 ? 38 : th[i].kind > 3 ? 32 : 18,
		    h = th[i].kind == 1 ? 34 : 46, lo = 0;

		if (th[i].kind == 4) lo = 32, h = 54;
		if (th[i].kind == 5) lo = 4, h = 26;
		th[i].x -= v / 256;
		if (th[i].x < -50) {
			th[i].x = MAX(far, 560) + 230 + v / 16 + rnd(280);
			th[i].kind = 1 + rnd(dist > 3000 ? 5 : 3);
		}
		if (th[i].x < 92 && th[i].x + w > 68 && (y >> 8) < h - 4 &&
		    (y >> 8) + top > lo + 4) {
			over = 1;
			t = 0;
			most = best(dist / 60);
			ox->beep(130, 300);
		}
	}
	if (dist / 60 % 100 == 0 && dist / 60 && dist / 60 != (dist - v / 256) /
	    60)
		ox->beep(900, 80);
}

static void draw(void)
{
	int i, night = dist / 60 / 100 % 2, step = t / 4 % 2 && !y && on &&
		!over, gy = FLOOR - (y >> 8);
	u32 sky = night ? 0x1c2038 : 0xfde9c8, ink = night ? 0xe8e8f4 :
		  0x4a3828;

	stage(SW, SH, sky);
	disc(PX(540), PY(50), PS(20), night ? 0xf4f0d8 : 0xf6b53a);
	if (night)
		disc(PX(548), PY(46), PS(17), sky);
	for (i = 0; i < 4; i++) {
		int hx = ((i * 240 - dist / 4) % 960 + 960) % 960 - 200;

		tri(PX(hx), PY(FLOOR), PX(hx + 110), PY(FLOOR - 60 - i * 9),
		    PX(hx + 230), PY(FLOOR), mix(sky, 0xc88a5a, night ? 50 :
						 110));
	}
	box(0, PY(FLOOR), W, H, night ? 0x3a3248 : 0xe0b070);
	box(0, PY(FLOOR), W, 2, ink);
	for (i = 0; i < 16; i++)
		box(PX(((i * 47 - dist) % 700 + 700) % 700 - 20), PY(FLOOR + 10 +
		    i * 7 % 30), PS(8), 2, mix(ink, sky, 120));
	for (i = 0; i < 3; i++) {
		int tx = th[i].x, k, n = th[i].kind == 3 ? 2 : 1,
		    h = th[i].kind == 1 ? 34 : 46;
		u32 c = night ? 0x5ac080 : 0x3a8a4a;

		for (k = 0; th[i].kind < 4 && k < n; k++, tx += 20) {
			rbox(PX(tx + 5), PY(FLOOR - h), PS(9), PS(h), PS(4), c);
			rbox(PX(tx - 1), PY(FLOOR - h * 2 / 3), PS(5), PS(14),
			     PS(2), c);
			box(PX(tx + 1), PY(FLOOR - h * 2 / 3 + 10), PS(6),
			    PS(4), c);
			rbox(PX(tx + 15), PY(FLOOR - h * 3 / 4), PS(5), PS(14),
			     PS(2), c);
			box(PX(tx + 12), PY(FLOOR - h * 3 / 4 + 10), PS(6),
			    PS(4), c);
		}
		if (th[i].kind > 3) {
			int by = FLOOR - (th[i].kind == 4 ? 42 : 15),
			    f = t / 6 % 2 ? -14 : 12;

			rbox(PX(tx), PY(by - 4), PS(30), PS(8), PS(4), ink);
			tri(PX(tx + 10), PY(by), PX(tx + 22), PY(by),
			    PX(tx + 18), PY(by + f), ink);
			tri(PX(tx), PY(by - 3), PX(tx), PY(by + 3), PX(tx - 9),
			    PY(by), 0xf0803d);
		}
	}
	{
		int hy = low && !y ? gy - 18 : gy - 38, sx = low && !y ? 88 : 80;

		disc(PX(sx), PY(hy), PS(8), 0xe8a070);
		rbox(PX(sx - 8), PY(hy - 9), PS(17), PS(6), 2, 0xc8362f);
		line(PX(sx), PY(hy + 8), PX(78), PY(gy - 14), PS(5), 0x2f6fe0);
		line(PX(sx - 1), PY(hy + 12), PX(sx + (step ? 10 : -9)),
		     PY(hy + 18), PS(3), 0xe8a070);
		line(PX(78), PY(gy - 14), PX(78 + (step ? 9 : -8)), PY(gy), PS(4),
		     ink);
		line(PX(78), PY(gy - 14), PX(78 + (step ? -9 : 6)), PY(gy -
		     (step ? 5 : 0)), PS(4), ink);
	}
	rsay(PX(SW - 14), PY(10), F_BOLD, ink, "%d   Best %d", dist / 60, most);
	if (!on)
		mid(W / 2, PY(90), F_BOLD, ink, "Space jumps. Hold it to go "
		    "further");
	if (over) {
		ox->format(kb, sizeof(kb), "%d steps. The best is %d.", dist /
			   60, most);
		ended("Ouch", kb);
	}
}

APP("Dash", 700, 330, 420, 200, 20, .hold = 1, .start = start, .draw = draw,
    .act = act, .every = every, .down = down);
