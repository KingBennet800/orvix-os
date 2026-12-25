/* Rocks, on 640 by 480 that joins at the edges. */
#include "kit.h"

#define SW 640
#define SH 480
static struct { int x, y, dx, dy, r, turn, spin; } rock[40];
static struct { int x, y, dx, dy, left; } shot[6], bit[40];
static int x, y, dx, dy, a, safe, lives, score, level, over, most, gun, fire;

static int wrap(int v, int m) { return v < 0 ? v + (m << 8) : v >= m << 8 ? v - (m << 8) : v; }

static void add(int px, int py, int r)
{
	int i, d = rnd(TURN), v = 200 + rnd(200) + level * 25 + (40 - r) * 8;

	for (i = 0; i < LEN(rock); i++)
		if (!rock[i].r) {
			rock[i] = (typeof(rock[0])){ px, py, cs(d) * v / 16384,
				sn(d) * v / 16384, r, rnd(TURN), rnd(17) - 8 };
			return;
		}
}

static void wave(void)
{
	int i;

	memset(rock, 0, sizeof(rock));
	for (i = 0; i < 3 + level; i++)
		add(rnd(2) ? 0 : rnd(SW) << 8, rnd(SH) << 8, 40);
}

static void ship(void)
{
	x = SW << 7, y = SH << 7;
	dx = dy = 0;
	a = 768;
	safe = 120;
}

static void start(void)
{
	lives = 3;
	score = level = over = 0;
	most = best(0);
	memset(shot, 0, sizeof(shot));
	memset(bit, 0, sizeof(bit));
	wave();
	ship();
}

static void burst(int px, int py, int n)
{
	int i;

	for (i = 0; i < LEN(bit) && n; i++)
		if (!bit[i].left) {
			int d = rnd(TURN), v = 200 + rnd(700);

			bit[i] = (typeof(bit[0])){ px, py, cs(d) * v / 16384,
				sn(d) * v / 16384, 15 + rnd(25) };
			n--;
		}
}

static void act(int k)
{
	if (over && (k == 'n' || k == ' '))
		start();
	else if (k == OX_SHIFT) {
		x = rnd(SW) << 8, y = rnd(SH) << 8;
		dx = dy = 0;
		safe = 30;
	}
}

static void every(void)
{
	int i, k, n = 0;

	redraw();
	for (i = 0; i < LEN(rock); i++) {
		if (!rock[i].r)
			continue;
		n++;
		rock[i].x = wrap(rock[i].x + rock[i].dx, SW);
		rock[i].y = wrap(rock[i].y + rock[i].dy, SH);
		rock[i].turn += rock[i].spin;
	}
	for (i = 0; i < LEN(bit); i++)
		if (bit[i].left)
			bit[i].left--, bit[i].x += bit[i].dx,
			bit[i].y += bit[i].dy;
	if (over)
		return;
	if (held(OX_LEFT) || held('a')) a -= 14;
	if (held(OX_RIGHT) || held('d')) a += 14;
	fire = held(OX_UP) || held('w');
	if (fire) {
		dx += cs(a) * 28 / 16384;
		dy += sn(a) * 28 / 16384;
	}
	dx -= dx / 128, dy -= dy / 128;
	x = wrap(x + dx, SW), y = wrap(y + dy, SH);
	gun = MAX(gun - 1, 0);
	if (held(' ') && !gun)
		for (i = 0; i < LEN(shot); i++)
			if (!shot[i].left) {
				shot[i] = (typeof(shot[0])){ x, y, dx + cs(a) *
					1900 / 16384, dy + sn(a) * 1900 / 16384,
					45 };
				gun = 9;
				ox->beep(760, 20);
				break;
			}
	for (i = 0; i < LEN(shot); i++) {
		if (!shot[i].left)
			continue;
		shot[i].left--;
		shot[i].x = wrap(shot[i].x + shot[i].dx, SW);
		shot[i].y = wrap(shot[i].y + shot[i].dy, SH);
		for (k = 0; k < LEN(rock); k++) {
			int ex = (rock[k].x - shot[i].x) >> 8,
			    ey = (rock[k].y - shot[i].y) >> 8, r = rock[k].r;

			if (!r || ex * ex + ey * ey > r * r)
				continue;
			shot[i].left = rock[k].r = 0;
			score += r > 30 ? 20 : r > 15 ? 50 : 100;
			burst(rock[k].x, rock[k].y, 7);
			ox->beep(r > 30 ? 120 : r > 15 ? 170 : 230, 60);
			if (r > 12)
				add(rock[k].x, rock[k].y, r > 30 ? 22 : 11),
				add(rock[k].x, rock[k].y, r > 30 ? 22 : 11);
			break;
		}
	}
	if (safe)
		safe--;
	for (k = 0; k < LEN(rock) && !safe; k++) {
		int ex = (rock[k].x - x) >> 8, ey = (rock[k].y - y) >> 8,
		    r = rock[k].r;

		if (r && ex * ex + ey * ey < (r + 7) * (r + 7)) {
			burst(x, y, 24);
			ox->beep(90, 300);
			if (!--lives)
				over = 1, most = best(score);
			ship();
		}
	}
	if (!n) {
		level++;
		wave();
		safe = MAX(safe, 60);
	}
}

static void draw(void)
{
	int i, k, px, py;

	stage(SW, SH, 0x0a0a16);
	for (i = 0; i < 50; i++)
		box(PX(i * 7919 % SW), PY(i * 104729 % SH), 1 + i % 2,
		    1 + i % 2, 0x5a5a78);
	for (i = 0; i < LEN(rock); i++) {
		int lx = 0, ly = 0;

		if (!rock[i].r)
			continue;
		px = rock[i].x >> 8, py = rock[i].y >> 8;
		for (k = 0; k <= 9; k++) {
			int d = rock[i].turn + k % 9 * 114, r = rock[i].r *
				(8 + (i * 5 + k % 9 * 7) % 5) / 11,
			    qx = PX(px + r * cs(d) / 16384),
			    qy = PY(py + r * sn(d) / 16384);

			if (k)
				line(lx, ly, qx, qy, 2, 0xc8c8dc);
			lx = qx, ly = qy;
		}
	}
	for (i = 0; i < LEN(shot); i++)
		if (shot[i].left)
			disc(PX(shot[i].x >> 8), PY(shot[i].y >> 8), 2,
			     0xffd34d);
	for (i = 0; i < LEN(bit); i++)
		if (bit[i].left)
			box(PX(bit[i].x >> 8), PY(bit[i].y >> 8), 2, 2,
			    mix(0x0a0a16, 0xffa050, bit[i].left * 6));
	if (!over && !(safe / 6 % 2)) {
		int q[8];
		static const short sh[4][2] = { {0,14},{400,11},{512,5},{624,11} };

		px = x >> 8, py = y >> 8;
		for (i = 0; i < 4; i++) {
			q[i * 2] = PX(px + sh[i][1] * cs(a + sh[i][0]) / 16384);
			q[i * 2 + 1] = PY(py + sh[i][1] * sn(a + sh[i][0]) /
					  16384);
		}
		for (i = 0; i < 4; i++)
			line(q[i * 2], q[i * 2 + 1], q[(i + 1) % 4 * 2],
			     q[(i + 1) % 4 * 2 + 1], 2, 0xffffff);
		if (fire && rnd(3))
			line(q[4], q[5], PX(px - 16 * cs(a) / 16384),
			     PY(py - 16 * sn(a) / 16384), 3, 0xffa040);
	}
	say(PX(12), PY(10), F_BOLD, 0xffffff, "%d", score);
	mid(W / 2, PY(10), F_TEXT, 0x8a8aa8, "Wave %d", level + 1);
	rsay(PX(SW - 12), PY(10), F_BOLD, 0xffffff, "%d ships", lives);
	if (over) {
		ox->format(kb, sizeof(kb), "%d points. The best is %d.", score,
			   most);
		ended("The stones have won", kb);
	}
}

APP("Rocks", 680, 510, 380, 290, 20, .hold = 1, .start = start, .draw = draw,
    .act = act, .every = every);
