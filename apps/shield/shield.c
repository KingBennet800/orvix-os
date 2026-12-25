/* Defending six towns, on 640 by 440. */
#include "kit.h"

#define SW 640
#define SH 440
static struct { int x0, x, y, dx, dy, on; } fall[24];
static struct { int x, y, tx, ty, r, on; } shot[14];
static u8 town[6];
static int shots, coming, wave, score, over, most, wait, t;

static int town_x(int i) { return 70 + i * 85 + (i > 2) * 75; }

static void begin(void)
{
	coming = 8 + wave * 3;
	shots = coming + 8;
	memset(fall, 0, sizeof(fall));
	memset(shot, 0, sizeof(shot));
	wait = 60;
}

static void start(void)
{
	memset(town, 1, 6);
	wave = score = over = 0;
	most = best(0);
	begin();
}

static void act(int k)
{
	if (over && (k == 'n' || k == ' '))
		start();
}

static void down(int x, int y)
{
	int i, ux = UX(x), uy = UY(y);

	if (over || wait || !shots || uy > SH - 60)
		return;
	for (i = 0; i < LEN(shot); i++)
		if (!shot[i].on) {
			shot[i] = (typeof(shot[0])){ SW / 2 << 8, (SH - 40) << 8,
						     ux, uy, 0, 1 };
			shots--;
			ox->beep(600, 40);
			return;
		}
}

static void every(void)
{
	int i, k, live = 0, towns = 0;

	if (over)
		return;
	t++;
	redraw();
	if (wait) {
		wait--;
		return;
	}
	if (coming && !rnd(MAX(38 - wave * 3, 12)))
		for (i = 0; i < LEN(fall); i++)
			if (!fall[i].on) {
				int x = rnd(SW), to = town_x(rnd(6)),
				    v = 220 + wave * 35 + rnd(120);

				fall[i] = (typeof(fall[0])){ x, x << 8, 0,
					(to - x) * v / (SH - 30), v, 1 };
				coming--;
				break;
			}
	for (i = 0; i < LEN(shot); i++) {
		int dx, dy, d;

		if (!shot[i].on)
			continue;
		if (shot[i].on == 1) {
			dx = (shot[i].tx << 8) - shot[i].x;
			dy = (shot[i].ty << 8) - shot[i].y;
			d = (int)root((u32)((dx >> 8) * (dx >> 8) + (dy >> 8) *
					    (dy >> 8)));
			if (d < 12)
				shot[i].on = 2;
			else
				shot[i].x += dx / d * 11, shot[i].y += dy / d *
									11;
			continue;
		}
		shot[i].on++;
		shot[i].r = shot[i].on < 26 ? shot[i].on * 3 / 2 :
			    (64 - shot[i].on);
		if (shot[i].on > 62)
			shot[i].on = 0;
		for (k = 0; k < LEN(fall); k++) {
			dx = (fall[k].x >> 8) - shot[i].tx;
			dy = (fall[k].y >> 8) - shot[i].ty;
			if (fall[k].on && dx * dx + dy * dy < shot[i].r *
			    shot[i].r) {
				fall[k].on = 0;
				score += 25;
				ox->beep(300, 40);
			}
		}
	}
	for (i = 0; i < LEN(fall); i++) {
		if (!fall[i].on)
			continue;
		live++;
		fall[i].x += fall[i].dx, fall[i].y += fall[i].dy;
		if (fall[i].y >> 8 < SH - 30)
			continue;
		fall[i].on = 0;
		ox->beep(90, 200);
		for (k = 0; k < 6; k++)
			if (absi((fall[i].x >> 8) - town_x(k)) < 26)
				town[k] = 0;
	}
	for (k = 0; k < 6; k++)
		towns += town[k];
	if (!towns) {
		over = 1;
		most = best(score);
	} else if (!live && !coming) {
		score += towns * 100 + shots * 5;
		wave++;
		begin();
	}
}

static void draw(void)
{
	int i, k;

	stage(SW, SH, 0x160c26);
	for (i = 0; i < 50; i++)
		box(PX(i * 7919 % SW), PY(i * 5417 % 330), 1, 1, 0x7a6a98);
	box(0, PY(SH - 24), W, H, 0x4a2a5a);
	for (i = 0; i < 6; i++)
		for (k = 0; k < 5; k++) {
			int h = town[i] ? 12 + (i * 7 + k * 11) % 5 * 5 : 4;

			box(PX(town_x(i) - 25 + k * 10), PY(SH - 24 - h), PS(9),
			    PS(h), town[i] ? 0x7db4ff : 0x5a4a5a);
			if (town[i] && h > 14)
				box(PX(town_x(i) - 22 + k * 10), PY(SH - 20 -
				    h), PS(3), PS(3), 0xffe08a);
		}
	tri(PX(SW / 2 - 22), PY(SH - 24), PX(SW / 2), PY(SH - 48),
	    PX(SW / 2 + 22), PY(SH - 24), 0xc8c8dc);
	for (i = 0; i < LEN(fall); i++)
		if (fall[i].on) {
			line(PX(fall[i].x0), PY(0), PX(fall[i].x >> 8),
			     PY(fall[i].y >> 8), 1, 0x8a3a4a);
			disc(PX(fall[i].x >> 8), PY(fall[i].y >> 8), 3,
			     0xffb06a);
		}
	for (i = 0; i < LEN(shot); i++) {
		if (shot[i].on == 1) {
			disc(PX(shot[i].x >> 8), PY(shot[i].y >> 8), 2,
			     0x8af0ff);
			line(PX(shot[i].tx) - 4, PY(shot[i].ty) - 4,
			     PX(shot[i].tx) + 4, PY(shot[i].ty) + 4, 1,
			     0x8af0ff);
			line(PX(shot[i].tx) + 4, PY(shot[i].ty) - 4,
			     PX(shot[i].tx) - 4, PY(shot[i].ty) + 4, 1,
			     0x8af0ff);
		} else if (shot[i].on) {
			disc(PX(shot[i].tx), PY(shot[i].ty), PS(shot[i].r),
			     t / 3 % 2 ? 0xffd34d : 0xffe89a);
			disc(PX(shot[i].tx), PY(shot[i].ty), PS(shot[i].r * 2 /
			     3), 0xffffff);
		}
	}
	say(PX(12), PY(8), F_BOLD, 0xffffff, "%d", score);
	mid(W / 2, PY(8), F_TEXT, 0xb0a0c8, "Wave %d", wave + 1);
	rsay(PX(SW - 12), PY(8), F_BOLD, shots < 5 ? 0xff7a5a : 0xffffff,
	     "%d shots", shots);
	if (wait && !over)
		mid(W / 2, PY(180), F_TITLE, 0xffffff, "Wave %d", wave + 1);
	if (over) {
		ox->format(kb, sizeof(kb), "%d points. The best is %d.", score,
			   most);
		ended("No town is left", kb);
	}
}

APP("Shield", 700, 482, 400, 280, 20, .start = start, .draw = draw,
    .act = act, .every = every, .down = down);
