/* Curves. */
#include "kit.h"

static struct { char f[3][48]; fx x, y, s; } d = { { "sin(x)*2", "x^2/4-3", "" },
	0, 0, FX(1) / 40 };
static int on, hold_, hx, hy;
static const u32 col[3] = { 0xe8482f, 0x2a7ae0, 0x2fa65a };
static const char *p;
static fx X;
static int bad;

static fx sum(void);

static fx value(void)
{
	static const char *const fn[8] = { "sin", "cos", "tan", "sqrt", "abs",
					   "exp", "ln", "atan" };
	fx v;
	int i, n;

	while (*p == ' ') p++;
	if ((*p >= '0' && *p <= '9') || *p == '.')
		return fread(p, &p);
	if (*p == '(') {
		p++;
		v = sum();
		if (*p == ')') p++;
		else bad = 1;
		return v;
	}
	if (*p == '-') { p++; return -value(); }
	for (i = 0; i < 8; i++) {
		n = (int)strlen(fn[i]);
		if (memcmp(p, fn[i], (unsigned)n))
			continue;
		p += n;
		v = value();
		switch (i) {
		case 0: return fsin(v);
		case 1: return fcos(v);
		case 2: n = 0; v = fdiv(fsin(v), fcos(v)); return v;
		case 3: return v < 0 ? FX_BAD : froot(v);
		case 4: return v < 0 ? -v : v;
		case 5: return fexp(v);
		case 6: return v <= 0 ? FX_BAD : fln(v);
		default: return fatan(v);
		}
	}
	if (*p == 'x') { p++; return X; }
	if (p[0] == 'p' && p[1] == 'i') { p += 2; return FX_PI; }
	if (*p == 'e') { p++; return FX_E; }
	bad = 1;
	return 0;
}

static fx power(void)
{
	fx v = value(), w;

	while (*p == ' ') p++;
	if (*p != '^')
		return v;
	p++;
	w = *p == '-' ? value() : power();
	if (v == FX_BAD || w == FX_BAD)
		return FX_BAD;
	if (!(w & (FX(1) - 1)) && w >= 0 && w <= FX(12)) {
		fx r = FX(1);
		int n = (int)(w >> 24);

		while (n--) r = fmul(r, v);
		return r;
	}
	return v < 0 ? FX_BAD : fpow(v, w);
}

static fx product(void)
{
	fx v = power(), w;

	for (;;) {
		while (*p == ' ') p++;
		if (*p == '*') {
			p++;
			w = power();
			v = v == FX_BAD || w == FX_BAD ? FX_BAD : fmul(v, w);
		} else if (*p == '/') {
			p++;
			w = power();
			v = v == FX_BAD || w == FX_BAD || !w ? FX_BAD : fdiv(v,
									   w);
		} else if (*p == 'x' || *p == '(' || (*p >= 'a' && *p <= 'z')) {
			w = power();		/* 2x */
			v = v == FX_BAD || w == FX_BAD ? FX_BAD : fmul(v, w);
			if (bad) return 0;
		} else {
			return v;
		}
	}
}

static fx sum(void)
{
	fx v = product(), w;

	while (*p == ' ') p++;
	while (*p == '+' || *p == '-') {
		int m = *p++ == '-';

		w = product();
		v = v == FX_BAD || w == FX_BAD ? FX_BAD : m ? v - w : v + w;
		while (*p == ' ') p++;
	}
	return v;
}

static fx of(int i, fx x)
{
	fx v;

	X = x;
	p = d.f[i];
	bad = 0;
	v = sum();
	if (*p)
		bad = 1;
	return bad ? FX_BAD : v;
}

static void start(void) { load("plot", &d, sizeof(d)); }
static void closed(void) { save("plot", &d, sizeof(d)); }

static void act(int k)
{
	redraw();
	if (k >= ID && k < ID + 3) on = k - ID;
	else if (k == '\t' || k == '\n') on = (on + 1) % 3;
	else if (k == OX_LEFT) d.x -= d.s * 40;
	else if (k == OX_RIGHT) d.x += d.s * 40;
	else if (k == OX_UP) d.y += d.s * 40;
	else if (k == OX_DOWN) d.y -= d.s * 40;
	else if (k == ID + 5) d.x = d.y = 0, d.s = FX(1) / 40;
	else if (k == ID + 6) d.s = MAX(d.s * 2 / 3, 64);
	else if (k == ID + 7) d.s = MIN(d.s * 3 / 2, FX(20));
	else if (edit(d.f[on], 48, k)) closed();
}

static void wheel(int n) { act(n > 0 ? ID + 6 : ID + 7); }

static void down(int x, int y)
{
	hold_ = y > 56 && y < H - 40;
	hx = x, hy = y;
}

static void move(int x, int y)
{
	redraw();
	if (!hold_)
		return;
	d.x -= (x - hx) * d.s, d.y += (y - hy) * d.s;
	hx = x, hy = y;
}

static void up(int x, int y) { (void)x; (void)y; hold_ = 0; }

static void draw(void)
{
	int i, x, top = 56, gh = H - top - 38, cy = top + gh / 2, w = (W - 36) /
		3;
	fx step = FX(1), v;

	while (step / d.s < 36) step *= step == FX(2) || step == FX(20) ||
		step == FX(200) ? 5 : 5, step = step > FX(100000) ? FX(100000) :
		step;
	while (step / d.s > 200) step /= 5;
	box(0, top, W, gh, C_FIELD);
	v = (d.x - d.s * (W / 2)) / step * step - step;
	for (; v < d.x + d.s * (W / 2); v += step) {
		x = W / 2 + (int)((v - d.x) / d.s);
		box(x, top, v ? 1 : 2, gh, v ? C_LINE : C_TEXT3);
		if (v)
			say(x + 4, clamp(cy + (int)(d.y / d.s) + 2, top, H - 58),
			    F_TEXT, C_TEXT3, "%s", fstr(v, 3));
	}
	v = (d.y - d.s * (gh / 2)) / step * step - step;
	for (; v < d.y + d.s * (gh / 2); v += step) {
		int y = cy - (int)((v - d.y) / d.s);

		if (y < top || y > top + gh)
			continue;
		box(0, y, W, v ? 1 : 2, v ? C_LINE : C_TEXT3);
		if (v && y < H - 60)
			say(clamp(W / 2 - (int)(d.x / d.s) + 5, 4, W - 50), y,
			    F_TEXT, C_TEXT3, "%s", fstr(v, 3));
	}
	for (i = 0; i < 3; i++) {
		int was = 0, ly = 0;

		if (!d.f[i][0])
			continue;
		for (x = 0; x <= W; x += 2) {
			int y = 0, ok;

			v = of(i, d.x + (x - W / 2) * d.s);
			ok = v != FX_BAD;
			if (ok) {
				v = (v - d.y) / d.s;
				y = cy - (int)(v > 9000 ? 9000 : v < -9000 ?
					       -9000 : v);
			}
			if (ok && was && !((y < top && ly < top) || (y > top + gh
			    && ly > top + gh)) && absi(y - ly) < 2 * gh)
				line(x - 2, clamp(ly, top - 4, top + gh + 4), x,
				     clamp(y, top - 4, top + gh + 4), 3, col[i]);
			was = ok, ly = y;
		}
	}
	box(0, 0, W, top, C_BACK);
	box(0, H - 38, W, 38, C_BACK);
	for (i = 0; i < 3; i++) {
		of(i, FX(1));
		field(ID + i, 14 + i * (w + 4), 11, w, d.f[i], "Another one",
		      on == i);
		box(20 + i * (w + 4), 46, w - 12, 3, bad && d.f[i][0] ? C_LINE :
		    col[i]);
	}
	x = chip(ID + 6, 12, H - 33, "+", 0);
	x = chip(ID + 7, x, H - 33, "-", 0);
	x = chip(ID + 5, x, H - 33, "Middle", 0);
	if (my > top && my < H - 38) {
		v = d.x + (mx - W / 2) * d.s;
		i = d.f[on][0] ? on : 0;
		say(x + 10, H - 28, F_TEXT, C_TEXT, "x = %s", fstr(v, 3));
		v = of(i, v);
		if (v != FX_BAD) {
			say(x + 130, H - 28, F_BOLD, col[i], "y = %s", fstr(v,
			    3));
			v = (v - d.y) / d.s;
			if (v < gh / 2 && v > -gh / 2)
				disc(mx, cy - (int)v, 5, col[i]);
		}
	}
}

APP("Plot", 640, 500, 440, 320, .start = start, .draw = draw, .act = act,
    .down = down, .move = move, .up = up, .wheel = wheel, .closed = closed);
