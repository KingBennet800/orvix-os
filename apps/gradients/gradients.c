/* Gradients. */
#include "kit.h"

static struct { int n, round, deg; struct { int at, h, s, v; } st[5]; } d;
static int sel, grab = -1;
static char css[200];
static const ox_u16 ready[8][9] = { {345,150,255, 30,170,255, 50,130,255},
	{220,190,230, 270,160,240, 320,140,255}, {150,150,210, 190,170,230, 230,
	180,200}, {15,200,240, 340,190,200, 280,190,110}, {50,120,255, 20,150,
	250, 350,170,220}, {200,60,255, 260,80,250, 320,60,255}, {90,150,220, 160,
	180,180, 200,200,120}, {240,60,60, 260,100,90, 300,140,170} };

static void take(int i)
{
	int k;

	d.n = 3;
	for (k = 0; k < 3; k++) {
		d.st[k].at = k * 50;
		d.st[k].h = ready[i][k * 3];
		d.st[k].s = ready[i][k * 3 + 1];
		d.st[k].v = ready[i][k * 3 + 2];
	}
	sel = 0;
}

static void start(void)
{
	if (!load("gradient", &d, sizeof(d)) || d.n < 2 || d.n > 5) {
		d.deg = 135;
		take(0);
	}
}

static u32 col(int i) { return hsv(d.st[i].h, d.st[i].s, d.st[i].v); }

static u32 at_(int p)				/* p in 1024 */
{
	int i, lo = -1, hi = -1;

	for (i = 0; i < d.n; i++) {
		int q = d.st[i].at * 1024 / 100;

		if (q <= p && (lo < 0 || d.st[i].at >= d.st[lo].at)) lo = i;
		if (q >= p && (hi < 0 || d.st[i].at < d.st[hi].at)) hi = i;
	}
	if (lo < 0) return col(hi);
	if (hi < 0 || lo == hi || d.st[lo].at == d.st[hi].at) return col(lo);
	return mix(col(lo), col(hi), (p - d.st[lo].at * 1024 / 100) * 256 /
		   ((d.st[hi].at - d.st[lo].at) * 1024 / 100));
}

static void words(void)
{
	int i, k, n = 0;
	u8 done[5] = { 0 };

	if (d.round)
		n = ox->format(css, sizeof(css), "radial-gradient(circle");
	else
		n = ox->format(css, sizeof(css), "linear-gradient(%ddeg", d.deg);
	n = (int)strlen(css);
	for (i = 0; i < d.n; i++) {
		int f = -1;

		for (k = 0; k < d.n; k++)
			if (!done[k] && (f < 0 || d.st[k].at < d.st[f].at))
				f = k;
		done[f] = 1;
		ox->format(css + n, (int)sizeof(css) - n, ", #%06x %d%%", col(f),
			   d.st[f].at);
		n = (int)strlen(css);
	}
	strlcat(css, ")", sizeof(css));
}

static void act(int k)
{
	int i;

	redraw();
	if (k == 'n') {
		int h = rnd(360);

		d.n = 2 + rnd(3);
		for (i = 0; i < d.n; i++) {
			d.st[i].at = i * 100 / (d.n - 1);
			d.st[i].h = (h + i * (20 + rnd(50))) % 360;
			d.st[i].s = 90 + rnd(130);
			d.st[i].v = 170 + rnd(86);
		}
		d.deg = rnd(24) * 15;
		sel = 0;
	}
	if (k == 'r') d.round = !d.round;
	if (k == OX_LEFT) d.deg = (d.deg + 345) % 360;
	if (k == OX_RIGHT) d.deg = (d.deg + 15) % 360;
	if (k == '+' && d.n < 5) {
		d.st[d.n] = d.st[sel];
		d.st[d.n].at = clamp(d.st[sel].at + 20, 0, 100);
		d.st[d.n].h = (d.st[sel].h + 30) % 360;
		sel = d.n++;
	}
	if ((k == '-' || k == OX_DELETE) && d.n > 2) {
		for (i = sel; i < d.n - 1; i++)
			d.st[i] = d.st[i + 1];
		d.n--;
		sel = 0;
	}
	if (k >= ID && k < ID + 8) take(k - ID);
	if (k == 's') {
		char t[240];

		words();
		ox->format(t, sizeof(t), "background: %s;\n", css);
		ox->notice(ox->write("gradient.css", t, (int)strlen(t)) > 0 ?
			   "It is in Files, Apps, Gradients: gradient.css" :
			   "There is no room for it.");
	}
	save("gradient", &d, sizeof(d));
}

static void move(int x, int y)
{
	int v;

	(void)y;
	if (grab < 0)
		return;
	if (grab < 5)
		d.st[grab].at = clamp((x - 24) * 100 / MAX(W - 48, 1), 0, 100);
	else {
		v = clamp((x - 90) * 1024 / MAX(W - 114, 1), 0, 1023);
		if (grab == 5) d.st[sel].h = v * 360 / 1024;
		if (grab == 6) d.st[sel].s = v / 4;
		if (grab == 7) d.st[sel].v = v / 4;
	}
	redraw();
}

static void down(int x, int y)
{
	int i;

	grab = -1;
	for (i = 0; i < d.n; i++)
		if (y > H - 262 && y < H - 224 && absi(x - 24 - d.st[i].at * (W -
		    48) / 100) < 12)
			grab = sel = i;
	for (i = 0; i < 3; i++)
		if (y > H - 214 + i * 28 && y < H - 188 + i * 28)
			grab = 5 + i;
	move(x, y);
	redraw();
}

static void up(int x, int y)
{
	(void)x; (void)y;
	grab = -1;
	save("gradient", &d, sizeof(d));
}

static void draw(void)
{
	static const char *const n3[3] = { "Hue", "Strength", "Light" };
	static u8 px[240 * 120];
	static u32 pal[256];
	int i, k, x, y, a = d.deg * 1024 / 360, dx = sn(a), dy = -cs(a),
	    pw = W - 32, ph = H - 326, l;

	/* as CSS does it: the corners are exactly 0 and 100 */
	l = (int)((absi(dx) * (i64)pw + absi(dy) * (i64)ph) / 16384) + 1;
	for (i = 0; i < 256; i++)
		pal[i] = at_(i * 1024 / 255);
	for (y = 0; y < 120; y++)
		for (x = 0; x < 240; x++) {
			int ex = (x * 2 - 239) * pw / 480, ey = (y * 2 - 119) * ph
				/ 240, p;

			if (d.round)
				p = (int)root((u32)(ex * ex + ey * ey)) * 1024 /
				    ((int)root((u32)(pw * pw + ph * ph)) / 2 + 1);
			else
				p = (int)(((i64)ex * dx + (i64)ey * dy) / 16) / l
				    + 512;
			px[y * 240 + x] = (u8)clamp(p / 4, 0, 255);
		}
	x = chip('n', 14, 11, "Surprise", 0);
	x = chip('r', x, 11, d.round ? "Round" : "Linear", d.round);
	if (!d.round) {
		x = chip(OX_LEFT, x, 11, "<", 0);
		say(x + 2, 17, F_TEXT, C_TEXT, "%d deg", d.deg);
		x = chip(OX_RIGHT, x + 58, 11, ">", 0);
	}
	x = chip('+', x, 11, "+ Color", 0);
	x = chip('-', x, 11, "- Color", 0);
	chip('s', x, 11, "Save", 0);
	ox->screen(16, 52, pw, ph, px, pal, 240, 120);
	for (i = 0; i < 64; i++)
		box(24 + i * (W - 48) / 64, H - 262, (W - 48) / 64 + 1, 12,
		    at_(i * 16));
	for (i = 0; i < d.n; i++) {
		x = 24 + d.st[i].at * (W - 48) / 100;
		tri(x, H - 252, x - 8, H - 240, x + 8, H - 240, i == sel ?
		    C_ACC : C_TEXT3);
		rbox(x - 9, H - 242, 18, 16, 5, i == sel ? C_ACC : C_TEXT3);
		rbox(x - 7, H - 240, 14, 12, 4, col(i));
	}
	for (i = 0; i < 3; i++) {
		int v = i == 0 ? d.st[sel].h * 1024 / 360 : i == 1 ?
			d.st[sel].s * 4 : d.st[sel].v * 4;

		y = H - 208 + i * 28;
		say(18, y - 4, F_TEXT, C_TEXT2, "%s", n3[i]);
		for (k = 0; k < 40; k++)
			box(90 + k * (W - 114) / 40, y, (W - 114) / 40 + 1, 12,
			    i == 0 ? hsv(k * 9, 200, 240) : i == 1 ?
			    hsv(d.st[sel].h, k * 6 + 10, d.st[sel].v) :
			    hsv(d.st[sel].h, d.st[sel].s, k * 6 + 10));
		x = 90 + v * (W - 114) / 1024;
		disc(x, y + 6, 10, 0xffffff);
		ring(x - 10, y - 4, 20, 20, 10, 0x50505c, 2);
	}
	for (i = 0; i < 8; i++) {
		int w = (W - 32) / 8;

		for (k = 0; k < 16; k++)
			box(16 + i * w + k * (w - 6) / 16, H - 122, (w - 6) / 16
			    + 1, 30, mix(hsv(ready[i][k / 8 * 3], ready[i][k / 8
			    * 3 + 1], ready[i][k / 8 * 3 + 2]), hsv(ready[i][k /
			    8 * 3 + 3], ready[i][k / 8 * 3 + 4], ready[i][k / 8 *
			    3 + 5]), k % 8 * 32));
		zone(ID + i, 16 + i * w, H - 122, w, 32);
	}
	words();
	rbox(16, H - 80, W - 32, 66, 10, C_FIELD);
	para(28, H - 72, W - 56, css, F_TEXT, C_TEXT);
}

APP("Gradients", 580, 620, 500, 480, .start = start, .draw = draw,
    .act = act, .down = down, .move = move, .up = up);
