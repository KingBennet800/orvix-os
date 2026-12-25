/* Bounce, 360 by 520; heights grow upwards. */
#include "kit.h"

#define SW 360
#define SH 520
static struct { int x, y, kind; } s[14];
static int x, y, dx, dy, cam, over, most, top, look;

static void place(int i, int at)
{
	s[i].x = rnd(SW - 60);
	s[i].y = at;
	s[i].kind = at < 900 ? 0 : !rnd(12) ? 3 : !rnd(MAX(7 - at / 4000, 2)) ?
		    1 : !rnd(7) ? 2 : 0;
}

static void start(void)
{
	int i;

	for (i = 0; i < LEN(s); i++)
		place(i, 30 + i * 48);
	s[0].x = SW / 2 - 30;
	top = 30 + 13 * 48;
	x = SW << 7, y = 60 << 8;
	dx = 0, dy = 2500;
	cam = over = 0;
	most = best(0);
}

static void act(int k)
{
	if (over && (k == 'n' || k == ' '))
		start();
}

static void move(int mx_, int my_)
{
	(void)my_;
	dx = clamp((UX(mx_) - (x >> 8)) * 40, -1700, 1700);
}

static void every(void)
{
	int i, was = y >> 8, now, px;

	if (over)
		return;
	redraw();
	if (held(OX_LEFT) || held('a')) dx -= 190, look = -1;
	if (held(OX_RIGHT) || held('d')) dx += 190, look = 1;
	dx = clamp(dx - dx / 10, -1700, 1700);
	dy = MAX(dy - 88, -3300);
	x += dx, y += dy;
	if (x < -(15 << 8)) x = (SW + 14) << 8;
	if (x > (SW + 15) << 8) x = -(14 << 8);
	now = y >> 8, px = x >> 8;
	for (i = 0; i < LEN(s); i++) {
		if (s[i].kind == 1) {
			int t = (int)(ox->ms() / 8 + (u32)i * 90) % 600;

			s[i].x = t < 300 ? t : 600 - t;
		}
		if (dy < 0 && was - 16 >= s[i].y && now - 16 < s[i].y &&
		    px > s[i].x - 10 && px < s[i].x + 70 && s[i].kind != 9) {
			dy = s[i].kind == 3 ? 4600 : 2500;
			y = (s[i].y + 16) << 8;
			ox->beep(s[i].kind == 3 ? 900 : 420, 30);
			if (s[i].kind == 2)
				s[i].kind = 9;
			break;
		}
	}
	if (now - cam > 280)
		cam = now - 280;
	for (i = 0; i < LEN(s); i++)
		if (s[i].y < cam - 10) {
			top += 44 + rnd(MIN(20 + top / 300, 58));
			place(i, top);
		}
	if (now < cam - 20) {
		over = 1;
		most = best(cam / 10);
		ox->beep(110, 300);
	}
}

static void draw(void)
{
	static const u32 col[4] = { 0x4fb85a, 0x4a90e8, 0xa8703a, 0xf2b52e };
	int i, px = x >> 8, py;

	stage(SW, SH, 0xe8f6e4);
	for (i = 0; i < 28; i++)
		box(0, (i * 24 + cam / 2 % 24) * KS / 256, W, 1, 0xd4ead0);
	for (i = 0; i < LEN(s); i++) {
		py = SH - (s[i].y - cam);
		if (s[i].kind == 9 || py < -10)
			continue;
		rbox(PX(s[i].x), PY(py), PS(60), PS(12), PS(6), col[s[i].kind]);
		rbox(PX(s[i].x + 5), PY(py + 2), PS(50), PS(3), 1,
		     mix(col[s[i].kind], 0xffffff, 100));
	}
	py = SH - ((y >> 8) - cam);
	disc(PX(px), PY(py), PS(16), 0xffc83a);
	disc(PX(px - 5 + look * 4), PY(py - 4), PS(3), 0x222222);
	disc(PX(px + 5 + look * 4), PY(py - 4), PS(3), 0x222222);
	rbox(PX(px - 10), PY(py + 13), PS(7), PS(4), 2, 0xa8703a);
	rbox(PX(px + 3), PY(py + 13), PS(7), PS(4), 2, 0xa8703a);
	say(PX(12), PY(10), F_BOLD, 0x204028, "%d m", cam / 10);
	rsay(PX(SW - 12), PY(10), F_TEXT, 0x4a6a50, "Best %d", most);
	if (over) {
		ox->format(kb, sizeof(kb), "%d m up. The best is %d.", cam / 10,
			   most);
		ended("Nothing to land on", kb);
	}
}

APP("Bounce", 400, 560, 270, 380, 20, .hold = 1, .start = start, .draw = draw,
    .act = act, .every = every, .move = move, .down = move);
