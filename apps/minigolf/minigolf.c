/* Mini golf, 640 by 400. */
#include "kit.h"

#define SW 640
#define SH 400
struct hole { short bx, by, hx, hy, par; short w[6][4], sand[4], water[4]; };
static const struct hole hole[9] = {
 { 80, 200, 560, 200, 2, { {0} }, {0}, {0} },
 { 80, 320, 560, 90, 3, { {300,130,24,270} }, {0}, {0} },
 { 80, 200, 560, 200, 3, { {310,120,24,160} }, {400,140,110,120}, {0} },
 { 80, 330, 560, 330, 3, { {200,150,24,250}, {420,150,24,250} }, {0}, {0} },
 { 80, 200, 560, 200, 3, { {0} }, {0}, {270,90,100,220} },
 { 90, 80, 550, 330, 4, { {0,170,420,24}, {240,280,400,24} }, {500,30,110,90},
   {0} },
 { 80, 200, 320, 200, 4, { {220,110,200,24}, {220,270,200,24},
   {400,110,24,184} }, {470,60,90,280}, {0} },
 { 80, 340, 560, 60, 4, { {180,120,24,280}, {330,0,24,260}, {470,120,24,280} },
   {0}, {360,300,100,70} },
 { 70, 200, 570, 200, 4, { {180,0,24,160}, {180,240,24,160}, {320,90,24,220},
   {460,0,24,160}, {460,240,24,160} }, {210,20,90,70}, {350,310,100,70} },
};
static int no, x, y, dx, dy, strokes, sum, card_[9], aim, over, sx, sy, in, t;

static void tee(void)
{
	x = sx = hole[no].bx << 8, y = sy = hole[no].by << 8;
	dx = dy = strokes = aim = in = 0;
}

static void start(void)
{
	no = sum = over = 0;
	tee();
}

static void act(int k)
{
	redraw();
	if (k == 'r' || (over && (k == 'n' || k == ' ')))
		start();
}

static int inside(const short *r, int px, int py)
{
	return r[2] && px > r[0] && py > r[1] && px < r[0] + r[2] &&
	       py < r[1] + r[3];
}

static int wall(int px, int py)
{
	int i;
	short r[4];

	if (px < 27 || py < 27 || px > SW - 27 || py > SH - 27)
		return 1;
	for (i = 0; i < 6; i++) {
		memcpy(r, hole[no].w[i], sizeof(r));
		r[0] -= 7, r[1] -= 7;
		if (r[2])
			r[2] += 14, r[3] += 14;
		if (inside(r, px, py))
			return 1;
	}
	return 0;
}

static void every(void)
{
	int i, ex, ey, v;

	if (in && --in == 0) {
		card_[no] = strokes;
		sum += strokes;
		if (++no == 9) {
			no = 8;
			over = 1;
			best(200 - sum);
		} else {
			tee();
		}
		redraw();
	}
	if ((!dx && !dy) || in)
		return;
	redraw();
	for (i = 0; i < 4; i++) {
		x += dx / 4;
		if (wall(x >> 8, y >> 8))
			x -= dx / 4, dx = -dx * 7 / 8, ox->beep(300, 12);
		y += dy / 4;
		if (wall(x >> 8, y >> 8))
			y -= dy / 4, dy = -dy * 7 / 8, ox->beep(300, 12);
		ex = (x >> 8) - hole[no].hx, ey = (y >> 8) - hole[no].hy;
		v = absi(dx) + absi(dy);
		if (ex * ex + ey * ey < 100 && v < 1900) {
			in = 50;
			dx = dy = 0;
			x = hole[no].hx << 8, y = hole[no].hy << 8;
			ox->beep(880, 150);
			return;
		}
	}
	if (inside(hole[no].water, x >> 8, y >> 8)) {
		strokes++;
		x = sx, y = sy;
		dx = dy = 0;
		ox->beep(140, 250);
		return;
	}
	v = inside(hole[no].sand, x >> 8, y >> 8) ? 12 : 56;
	dx -= dx / v + sgn(dx) * 3, dy -= dy / v + sgn(dy) * 3;
	if (absi(dx) < 24 && absi(dy) < 24)
		dx = dy = 0;
}

static void down(int a, int b)
{
	int ex = UX(a) - (x >> 8), ey = UY(b) - (y >> 8);

	aim = !dx && !dy && !in && !over && ex * ex + ey * ey < 60 * 60;
	redraw();
}

static void move(int a, int b)
{
	(void)a; (void)b;
	if (aim)
		redraw();
}

static void up(int a, int b)
{
	int ex = (x >> 8) - UX(a), ey = (y >> 8) - UY(b), l;

	if (!aim)
		return;
	aim = 0;
	l = (int)root((u32)(ex * ex + ey * ey));
	redraw();
	if (l < 8)
		return;
	if (l > 150)
		ex = ex * 150 / l, ey = ey * 150 / l;
	sx = x, sy = y;
	dx = ex * 22, dy = ey * 22;
	strokes++;
	ox->beep(520, 30);
}

static void draw(void)
{
	const struct hole *h = &hole[no];
	int i, bx = x >> 8, by = y >> 8;

	stage(SW, SH, 0x2f7a48);
	rbox(PX(10), PY(10), PS(SW - 20), PS(SH - 20), PS(14), 0x8a5a30);
	rbox(PX(20), PY(20), PS(SW - 40), PS(SH - 40), PS(8), 0x5cc070);
	for (i = 0; i < 6; i++)
		box(PX(20 + i * 100), PY(20), PS(50), PS(SH - 40), 0x64c878);
	if (h->sand[2])
		rbox(PX(h->sand[0]), PY(h->sand[1]), PS(h->sand[2]),
		     PS(h->sand[3]), PS(24), 0xecd49a);
	if (h->water[2])
		rbox(PX(h->water[0]), PY(h->water[1]), PS(h->water[2]),
		     PS(h->water[3]), PS(24), 0x3a9ae0);
	for (i = 0; i < 6; i++)
		if (h->w[i][2]) {
			rbox(PX(h->w[i][0]), PY(h->w[i][1] + 3), PS(h->w[i][2]),
			     PS(h->w[i][3]), 4, 0x5a3a1c);
			rbox(PX(h->w[i][0]), PY(h->w[i][1]), PS(h->w[i][2]),
			     PS(h->w[i][3]), 4, 0xa87040);
		}
	disc(PX(h->hx), PY(h->hy), PS(11), 0x16381f);
	line(PX(h->hx), PY(h->hy), PX(h->hx), PY(h->hy - 54), 3, 0xf4f4f4);
	tri(PX(h->hx), PY(h->hy - 54), PX(h->hx + 28), PY(h->hy - 44), PX(h->hx),
	    PY(h->hy - 34), 0xf0503a);
	if (aim) {
		int ex = bx - UX(mx), ey = by - UY(my),
		    l = (int)root((u32)(ex * ex + ey * ey));

		if (l > 150)
			ex = ex * 150 / l, ey = ey * 150 / l, l = 150;
		for (i = 1; l > 8 && i < 9; i++)
			disc(PX(bx + ex * i / 5), PY(by + ey * i / 5), PS(3),
			     hsv(120 - l * 4 / 5, 200, 255));
	}
	if (!in)
		disc(PX(bx + 1), PY(by + 2), PS(7), 0x3a8a4e);
	disc(PX(bx), PY(by), PS(in ? 5 : 7), 0xffffff);
	say(PX(30), PY(26), F_BOLD, 0x103a1c, "Hole %d", no + 1);
	mid(W / 2, PY(26), F_BOLD, 0x103a1c, "Stroke %d, par %d", strokes,
	    h->par);
	rsay(PX(SW - 30), PY(26), F_BOLD, 0x103a1c, "Round %d", sum);
	if (!strokes && !no && !aim)
		mid(W / 2, PY(SH - 60), F_TEXT, 0x103a1c,
		    "Drag back from the ball, and let go");
	if (over) {
		ox->format(kb, sizeof(kb), "%d strokes, and par is 30.", sum);
		ended("The round is done", kb);
	}
	(void)t;
}

APP("Mini Golf", 700, 440, 420, 270, 20, .start = start, .draw = draw,
    .act = act, .every = every, .down = down, .move = move, .up = up);
