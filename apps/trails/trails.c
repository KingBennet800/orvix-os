/* Two riders on 80 by 60. */
#include "kit.h"

#define GW 80
#define GH 60
static u8 b[GW * GH];
static int p[2], d[2], win[2], two, over, wait, round_;
static const signed char step[4] = { -GW, 1, GW, -1 };
static u32 pal[256];

static void begin(void)
{
	int i;

	for (i = 0; i < GW * GH; i++)
		b[i] = (u8)(i < GW || i >= GW * (GH - 1) || i % GW == 0 ||
			    i % GW == GW - 1 ? 3 : 0);
	p[0] = GW * (GH / 2) + 15, d[0] = 1;
	p[1] = GW * (GH / 2) + GW - 16, d[1] = 3;
	b[p[0]] = 1, b[p[1]] = 2;
	wait = 40;
}

static void start(void)
{
	pal[1] = 0x4af0ff, pal[2] = 0xff9a3d, pal[3] = 0x3a5080;
	pal[4] = 0xffffff;
	win[0] = win[1] = over = round_ = 0;
	begin();
}

static void turn(int i, int to)
{
	if (to != (d[i] + 2) % 4)
		d[i] = to;
}

static void act(int k)
{
	static const int a[4] = { OX_UP, OX_RIGHT, OX_DOWN, OX_LEFT },
			 w[4] = { 'w', 'd', 's', 'a' };
	int i;

	if (k == 't')
		two = !two;
	if (k == 't' || k == 'n' || (over && k == ' '))
		start();
	for (i = 0; i < 4; i++) {
		if (k == a[i])
			turn(two, i);
		if (k == w[i])
			turn(0, i);
	}
}

static int room(int from)		/* how much can be reached */
{
	static u8 in[GW * GH];
	static ox_u16 q[700];
	int a = 0, z = 1, i;

	if (b[from])
		return 0;
	memset(in, 0, sizeof(in));
	q[0] = (ox_u16)from;
	in[from] = 1;
	while (a < z && z < 690)
		for (from = q[a++], i = 0; i < 4; i++) {
			int t = from + step[i];

			if (!b[t] && !in[t])
				in[t] = 1, q[z++] = (ox_u16)t;
		}
	return z;
}

static void think(void)
{
	int i, best_ = -1, pick = d[1], v, dx = p[0] % GW - p[1] % GW,
	    dy = p[0] / GW - p[1] / GW;

	for (i = 0; i < 4; i++) {
		if (i == (d[1] + 2) % 4)
			continue;
		v = room(p[1] + step[i]) * 10;
		if (!v)
			continue;
		v += i == d[1] ? 14 : rnd(8);
		if (i == 1) v += clamp(dx, -9, 9);
		if (i == 3) v -= clamp(dx, -9, 9);
		if (i == 2) v += clamp(dy, -9, 9);
		if (i == 0) v -= clamp(dy, -9, 9);
		if (v > best_)
			best_ = v, pick = i;
	}
	d[1] = pick;
}

static void every(void)
{
	int i, hit[2];

	if (over)
		return;
	redraw();
	if (wait) {
		wait--;
		return;
	}
	if (!two)
		think();
	for (i = 0; i < 2; i++)
		p[i] += step[d[i]];
	for (i = 0; i < 2; i++)
		hit[i] = b[p[i]] || p[0] == p[1];
	for (i = 0; i < 2; i++)
		b[p[i]] = (u8)(hit[i] ? 4 : i + 1);
	if (!hit[0] && !hit[1])
		return;
	ox->beep(120, 250);
	win[0] += hit[1] && !hit[0];
	win[1] += hit[0] && !hit[1];
	round_++;
	if (win[0] == 5 || win[1] == 5)
		over = win[0] == 5 ? 1 : 2;
	else
		begin();
}

static void draw(void)
{
	int s, i;

	box(0, 0, W, H, 0x0a1020);
	say(20, 12, F_TITLE, pal[1], "%d", win[0]);
	rsay(W - 20, 12, F_TITLE, pal[2], "%d", win[1]);
	mid(W / 2, 16, F_TEXT, 0x8090b0, wait ? "Ready" : two ? "Two players"
	    : "T for two players");
	pal[0] = 0x0e1830;
	s = MIN((W - 24) / GW, (H - 60) / GH);
	if (s < 2)
		s = 2;
	ox->screen((W - s * GW) / 2, 48, s * GW, s * GH, b, pal, GW, GH);
	for (i = 0; i < 2; i++)
		disc((W - s * GW) / 2 + p[i] % GW * s + s / 2, 48 + p[i] / GW *
		     s + s / 2, s, 0xffffff);
	if (over)
		ended(over == 1 ? two ? "Blue wins" : "You won" : two ?
		      "Orange wins" : "Orvix won", "Five rounds.");
}

APP("Trails", 600, 500, 300, 260, 45, .start = start, .draw = draw,
    .act = act, .every = every);
