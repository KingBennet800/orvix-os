/* Pool, 640 by 340: ten balls and six pockets, in 64ths. */
#include "kit.h"

#define SW 640
#define SH 340
#define R 11
static struct { int x, y, dx, dy, in; } b[10];
static int shots, aim, over, left, most;
static const u32 col[10] = { 0xffffff, 0xf2c12e, 0x2f62d0, 0xe04040, 0x6a3fa8,
			     0xf0843a, 0x2f9a5a, 0x8a2a3a, 0x222228, 0xf2c12e };
static const short pocket[6][2] = { {28,28},{320,22},{612,28},{28,312},
				    {320,318},{612,312} };

static void start(void)
{
	static const u8 row[9] = { 0, 1, 1, 2, 2, 2, 3, 3, 4 }, up[9] = { 0, 0, 2,
					0, 2, 4, 1, 3, 2 };
	int i;
	u8 d[9];

	deck(d, 9);
	b[0] = (typeof(b[0])){ 170 * 64, 170 * 64, 0, 0, 0 };
	for (i = 0; i < 9; i++) {
		int k = d[i], r = row[i], mid_ = r < 3 ? r : 4 - r;

		b[k + 1] = (typeof(b[0])){ (430 + r * 20) * 64, (170 + (up[i] -
				(r < 3 ? mid_ : r == 3 ? 2 : 2)) * 12) * 64, 0,
				0, 0 };
	}
	shots = over = aim = 0;
	left = 9;
	load("best", &most, sizeof(most));
}

static void act(int k)
{
	redraw();
	if (k == 'n' || (over && k == ' '))
		start();
}

static int moving(void)
{
	int i;

	for (i = 0; i < 10; i++)
		if (!b[i].in && (b[i].dx || b[i].dy))
			return 1;
	return 0;
}

static void step(void)
{
	int i, k;

	for (i = 0; i < 10; i++) {
		int x, y;

		if (b[i].in)
			continue;
		b[i].x += b[i].dx / 4, b[i].y += b[i].dy / 4;
		x = b[i].x / 64, y = b[i].y / 64;
		for (k = 0; k < 6; k++) {
			int ex = x - pocket[k][0], ey = y - pocket[k][1];

			if (ex * ex + ey * ey > 18 * 18)
				continue;
			ox->beep(200, 80);
			b[i].dx = b[i].dy = 0;
			if (i) {
				b[i].in = 1;
				left--;
			} else {
				shots++;
				b[0].x = 170 * 64, b[0].y = 170 * 64;
			}
			break;
		}
		if (k < 6)
			continue;
		if (x < 24 + R) b[i].dx = absi(b[i].dx) * 7 / 8;
		if (x > SW - 24 - R) b[i].dx = -absi(b[i].dx) * 7 / 8;
		if (y < 24 + R) b[i].dy = absi(b[i].dy) * 7 / 8;
		if (y > SH - 24 - R) b[i].dy = -absi(b[i].dy) * 7 / 8;
	}
	for (i = 0; i < 10; i++)
		for (k = i + 1; k < 10; k++) {
			int ex = b[k].x - b[i].x, ey = b[k].y - b[i].y, d, p,
			    push;

			if (b[i].in || b[k].in || absi(ex) > 2 * R * 64 ||
			    absi(ey) > 2 * R * 64)
				continue;
			d = (int)root((u32)(ex * ex + ey * ey));
			if (d >= 2 * R * 64 || !d)
				continue;
			ex = ex * 256 / d, ey = ey * 256 / d;
			p = ((b[i].dx - b[k].dx) * ex + (b[i].dy - b[k].dy) *
			     ey) / 256;
			push = (2 * R * 64 - d) / 2 + 1;
			b[i].x -= ex * push / 256, b[i].y -= ey * push / 256;
			b[k].x += ex * push / 256, b[k].y += ey * push / 256;
			if (p <= 0)
				continue;
			p = p * 31 / 32;
			b[i].dx -= p * ex / 256, b[i].dy -= p * ey / 256;
			b[k].dx += p * ex / 256, b[k].dy += p * ey / 256;
			if (p > 60)
				ox->beep(700, 8);
		}
}

static void every(void)
{
	int i;

	if (!moving())
		return;
	redraw();
	for (i = 0; i < 4; i++)
		step();
	for (i = 0; i < 10; i++) {
		b[i].dx -= b[i].dx / 70 + sgn(b[i].dx);
		b[i].dy -= b[i].dy / 70 + sgn(b[i].dy);
		if (absi(b[i].dx) < 6 && absi(b[i].dy) < 6)
			b[i].dx = b[i].dy = 0;
	}
	if (!left && !moving()) {
		over = 1;
		if (!most || shots < most) {
			most = shots;
			save("best", &most, sizeof(most));
		}
	}
}

static void down(int x, int y)
{
	(void)x; (void)y;
	aim = !moving() && !over;
	redraw();
}

static void move(int x, int y)
{
	(void)x; (void)y;
	if (aim)
		redraw();
}

static void up(int x, int y)
{
	int ex = b[0].x / 64 - UX(x), ey = b[0].y / 64 - UY(y), l;

	if (!aim)
		return;
	aim = 0;
	redraw();
	l = (int)root((u32)(ex * ex + ey * ey));
	if (l < 8)
		return;
	if (l > 170)
		ex = ex * 170 / l, ey = ey * 170 / l;
	b[0].dx = ex * 8, b[0].dy = ey * 8;
	shots++;
	ox->beep(500, 20);
}

static void draw(void)
{
	int i, x, y;

	stage(SW, SH, 0x24343a);
	rbox(PX(2), PY(2), PS(SW - 4), PS(SH - 4), PS(18), 0x7a4a26);
	rbox(PX(22), PY(22), PS(SW - 44), PS(SH - 44), PS(6), 0x1f8f5c);
	for (i = 0; i < 6; i++)
		disc(PX(pocket[i][0]), PY(pocket[i][1]), PS(17), 0x101416);
	if (aim) {
		int ex = b[0].x / 64 - UX(mx), ey = b[0].y / 64 - UY(my),
		    l = (int)root((u32)(ex * ex + ey * ey)), k, t = 0, hit = -1;

		x = b[0].x / 64, y = b[0].y / 64;
		if (l > 8) {
			ex = ex * 256 / l, ey = ey * 256 / l;
			for (t = 12; t < 700 && hit < 0; t += 3) {
				int qx = x + ex * t / 256, qy = y + ey * t / 256;

				if (qx < 35 || qy < 35 || qx > SW - 35 || qy >
				    SH - 35)
					break;
				for (k = 1; k < 10; k++) {
					int ux = b[k].x / 64 - qx, uy = b[k].y /
						64 - qy;

					if (!b[k].in && ux * ux + uy * uy < 4 *
					    R * R)
						hit = k;
				}
			}
			line(PX(x), PY(y), PX(x + ex * t / 256), PY(y + ey * t /
			     256), 1, 0xd0f0e0);
			ring(PX(x + ex * t / 256 - R), PY(y + ey * t / 256 - R),
			     PS(2 * R), PS(2 * R), PS(R), 0xd0f0e0, 1);
			l = MIN(l, 170);
			line(PX(x - ex * (l / 2 + 16) / 256), PY(y - ey * (l / 2
			     + 16) / 256), PX(x - ex * (l / 2 + 190) / 256),
			     PY(y - ey * (l / 2 + 190) / 256), PS(6), 0xd8a860);
		}
	}
	for (i = 9; i >= 0; i--) {
		if (b[i].in)
			continue;
		x = b[i].x / 64, y = b[i].y / 64;
		disc(PX(x + 2), PY(y + 3), PS(R), 0x16704a);
		disc(PX(x), PY(y), PS(R), i == 9 ? 0xf4f4f4 : col[i]);
		if (i == 9)
			box(PX(x - R + 2), PY(y - 5), PS(2 * R - 4), PS(10),
			    col[9]);
		if (i) {
			disc(PX(x), PY(y), PS(6), 0xffffff);
			mid(PX(x), PY(y) - 10, F_TEXT, 0x222222, "%d", i);
		} else {
			disc(PX(x - 3), PY(y - 3), PS(3), 0xffffff);
		}
	}
	say(PX(60), PY(SH - 22) - 2, F_BOLD, 0xf0dcc0, "%d shots   %d left   "
	    "Best %d", shots, left, most);
	if (!shots && !aim)
		mid(W / 2, PY(60), F_TEXT, 0xd0f0e0,
		    "Drag back from the white ball, and let go");
	if (over) {
		ox->format(kb, sizeof(kb), "%d shots. The best is %d.", shots,
			   most);
		ended("The table is clear", kb);
	}
}

APP("Pool", 740, 395, 440, 240, 20, .start = start, .draw = draw, .act = act,
    .every = every, .down = down, .move = move, .up = up);
