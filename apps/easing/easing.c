/* Easing curves. */
#include "kit.h"

static struct { int p[4]; int ms; } d = { { 250, 100, 250, 1000 }, 900 };
static int grab = -1, t;
static u32 since;
static const struct { const char *name; short p[4]; } ready[9] = {
	{ "ease", { 250, 100, 250, 1000 } }, { "in", { 420, 0, 1000, 1000 } },
	{ "out", { 0, 0, 580, 1000 } }, { "in-out", { 420, 0, 580, 1000 } },
	{ "quint", { 220, 1000, 360, 1000 } }, { "expo", { 160, 1000, 300, 1000 } },
	{ "back", { 340, 1560, 640, 1000 } }, { "swing", { 680, -600, 320, 1600 } },
	{ "sharp", { 400, 0, 200, 1000 } } };

static void start(void)
{
	load("curve", &d, sizeof(d));
	since = ox->ms();
}

static int at(int a, int b, int s)	/* s of 1024 along; in thousandths */
{
	int r = 1024 - s;

	return (int)(((i64)3 * r * r * s * a + (i64)3 * r * s * s * b + (i64)s * s
		      * s * 1000) >> 30);
}

static int ease(int x)			/* 0 to 1000, both of them */
{
	int lo = 0, hi = 1024, m = 0, i;

	for (i = 0; i < 11; i++) {
		m = (lo + hi) / 2;
		if (at(d.p[0], d.p[2], m) < x)
			lo = m;
		else
			hi = m;
	}
	return x >= 1000 ? 1000 : at(d.p[1], d.p[3], m);
}

static char *num(int v)				/* 0.25, -0.6 */
{
	static char b[4][10];
	static int n;
	char *s = b[n++ & 3];
	int a = absi(v) / 10;

	ox->format(s, 10, "%s%d.%02d", v < 0 ? "-" : "", a / 100, a % 100);
	return s;
}

static void css(char *t, int room)
{
	ox->format(t, room, "transition: all %dms cubic-bezier(%s, %s, %s, %s);",
		   d.ms, num(d.p[0]), num(d.p[1]), num(d.p[2]), num(d.p[3]));
}

static void act(int k)
{
	int i;

	redraw();
	if (k >= '1' && k <= '9')
		for (i = 0; i < 4; i++)
			d.p[i] = ready[k - '1'].p[i];
	if (k == OX_LEFT || k == '-') d.ms = MAX(d.ms - 50, 100);
	if (k == OX_RIGHT || k == '+') d.ms = MIN(d.ms + 50, 3000);
	if (k == 's') {
		char s[120];

		css(s, sizeof(s));
		strlcat(s, "\n", sizeof(s));
		ox->notice(ox->write("easing.css", s, (int)strlen(s)) > 0 ?
			   "It is in Files, Apps, Easing: easing.css" :
			   "There is no room for it.");
	}
	since = ox->ms();
	save("curve", &d, sizeof(d));
}

static int S_;				/* the graph: 1000 is this many */
#define X0 40
#define Y0 (56 + S_ * 8 / 5)

static void move(int x, int y)
{
	if (grab < 0)
		return;
	d.p[grab * 2] = clamp((x - X0) * 1000 / S_, 0, 1000);
	d.p[grab * 2 + 1] = clamp((Y0 - y) * 1000 / S_, -1000, 2000);
	redraw();
}

static void down(int x, int y)
{
	int i;

	grab = -1;
	for (i = 0; i < 2; i++)
		if (absi(X0 + d.p[i * 2] * S_ / 1000 - x) < 16 &&
		    absi(Y0 - d.p[i * 2 + 1] * S_ / 1000 - y) < 16)
			grab = i;
}

static void up(int x, int y)
{
	(void)x; (void)y;
	if (grab >= 0)
		act(0);
	grab = -1;
}

static void every(void)
{
	int all = d.ms + 700;

	t = (int)((ox->ms() - since) % (u32)all) * 1000 / d.ms;
	redraw();
}

static void draw(void)
{
	int i, x = 14, lx = 0, ly = 0, n = MIN(t, 1000), e = ease(n), bx, bw;
	char s[120];

	S_ = MIN(W / 2 - 60, (H - 180) / 2);
	for (i = 0; i < 9; i++)
		x = chip('1' + i, x, 11, ready[i].name, !memcmp((int[4]){
			 ready[i].p[0], ready[i].p[1], ready[i].p[2],
			 ready[i].p[3] }, d.p, 16));
	rbox(X0, Y0 - S_, S_, S_, 4, C_FIELD);
	for (i = 1; i < 4; i++) {
		box(X0 + i * S_ / 4, Y0 - S_, 1, S_, C_LINE);
		box(X0, Y0 - i * S_ / 4, S_, 1, C_LINE);
	}
	line(X0, Y0, X0 + S_, Y0 - S_, 1, C_TEXT3);
	for (i = 0; i <= 40; i++) {
		int px = X0 + at(d.p[0], d.p[2], i * 1024 / 40) * S_ / 1000,
		    py = Y0 - at(d.p[1], d.p[3], i * 1024 / 40) * S_ / 1000;

		if (i)
			line(lx, ly, px, py, 4, C_TEXT);
		lx = px, ly = py;
	}
	for (i = 0; i < 2; i++) {
		int px = X0 + d.p[i * 2] * S_ / 1000, py = Y0 - d.p[i * 2 + 1] *
			 S_ / 1000;

		line(i ? X0 + S_ : X0, i ? Y0 - S_ : Y0, px, py, 2, C_ACC);
		disc(px, py, 9, C_ACC);
		disc(px, py, 4, 0xffffff);
	}
	disc(X0 + n * S_ / 1000, Y0 - e * S_ / 1000, 6, 0x3fb56b);
	bx = W / 2 + 30, bw = W / 2 - 80;
	say(bx, 70, F_TEXT, C_TEXT2, "Even");
	disc(bx + 10 + n * bw / 1000, 104, 10, C_TEXT3);
	say(bx, 126, F_TEXT, C_TEXT2, "Yours");
	disc(bx + 10 + e * bw / 1000, 160, 10, C_FILL);
	i = 30 + e * 50 / 1000;
	if (i > 4)
		rbox(bx + bw / 4 - i / 2, 236 - i / 2, i, i, 12, C_FILL);
	rbox(bx + bw * 3 / 4 - 34, 202, 68, 68, 12, mix(C_BACK, C_FILL,
	     clamp(e * 256 / 1000, 0, 256)));
	x = chip('-', bx, 290, "-", 0);
	say(x + 2, 296, F_BOLD, C_TEXT, "%d ms", d.ms);
	x = chip('+', x + 72, 290, "+", 0);
	chip('s', x, 290, "Save", 0);
	css(s, sizeof(s));
	rbox(12, H - 60, W - 24, 48, 10, C_FIELD);
	para(24, H - 46, W - 48, s, F_TEXT, C_TEXT);
}

APP("Easing", 660, 550, 600, 480, 25, .start = start, .draw = draw,
    .act = act, .every = every, .down = down, .move = move, .up = up);
