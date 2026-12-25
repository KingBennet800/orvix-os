/* Primes. */
#include "kit.h"

static u32 v = 60, f[32];
static int n;

static u32 divisor(u32 x)
{
	u32 i;

	if (x < 4) return x;
	if (!(x & 1)) return 2;
	for (i = 3; i <= x / i; i += 2)
		if (x % i == 0)
			return i;
	return x;
}

static void split(void)
{
	u32 x = v;

	for (n = 0; x > 1; n++) {
		f[n] = divisor(x);
		x /= f[n];
	}
	redraw();
}

static void act(int k)
{
	u32 was = v;

	if (k >= '0' && k <= '9') {
		if (v < 429496729u)
			v = v * 10 + (u32)(k - '0');
	} else if (k == '\b') v /= 10;
	else if (k == OX_DELETE || k == ID + 4) v = 0;
	else if (k == OX_UP || k == ID) v++;
	else if (k == OX_DOWN || k == ID + 1) v -= v > 0;
	else if (k == ID + 2) {
		do v++; while (v < 2 || divisor(v) != v);
	} else if (k == ID + 3) v = ox->random() % 10000;
	if (v != was)
		split();
}

/* Dots in rings of rings, the largest prime innermost. */
static void dots(int x, int y, int r, int lvl)
{
	int i, m;
	u32 p;

	if (lvl < 0) {
		disc(x, y, MAX(r * 3 / 4, 1), hsv((x * 360 / MAX(W, 1) + y) % 360,
		     190, 235));
		return;
	}
	p = f[lvl];
	if (p == 2) {
		int v_ = (n - lvl) & 1;

		dots(x - (v_ ? 0 : r / 2), y - (v_ ? r / 2 : 0), r / 2, lvl - 1);
		dots(x + (v_ ? 0 : r / 2), y + (v_ ? r / 2 : 0), r / 2, lvl - 1);
		return;
	}
	m = MAX((int)(r * 3 / ((int)p + 3)), 1);
	for (i = 0; i < (int)p; i++) {
		int a = i * 1024 / (int)p - 256;

		dots(x + (r - m) * cs(a) / 16384, y + (r - m) * sn(a) / 16384, m,
		     lvl - 1);
	}
}

static void draw(void)
{
	int i, k, x, y, c = 1, cx = W / 4;
	u32 r = v;
	u64 s = 1;
	char t[12];

	ox->format(t, sizeof(t), "%u", v);
	field(0, 16, 14, 180, v ? t : "", "A number", 1);
	x = chip(ID + 1, 206, 16, "-", 0);
	x = chip(ID, x, 16, "+", 0);
	x = chip(ID + 2, x, 16, "Next prime", 0);
	x = chip(ID + 3, x, 16, "Any", 0);
	chip(ID + 4, x, 16, "Clear", 0);
	if (v < 2) {
		mid(W / 2, H / 2, F_TEXT, C_TEXT2, "Primes begin at 2.");
		return;
	}
	/* The tree. */
	y = 84;
	for (i = 0; i < n; i++) {
		int gap = MIN((H - 170) / MAX(n, 1), 62), w;

		w = 24 + 9 * (int)strlen(t);
		if (i < n - 1) {
			line(cx, y, cx - 44, y + gap, 2, C_TEXT3);
			line(cx, y, cx + 26, y + gap, 2, C_TEXT3);
		}
		ox->format(t, sizeof(t), "%u", r);
		w = 22 + ox->text_w(t, F_BOLD);
		rbox(cx - w / 2, y - 13, w, 26, 13, i == n - 1 ? 0xe0508a :
		     C_CHIP);
		mid(cx, y - 10, F_BOLD, i == n - 1 ? 0xffffff : C_TEXT, "%u", r);
		if (i < n - 1) {
			ox->format(t, sizeof(t), "%u", f[i]);
			w = 22 + ox->text_w(t, F_BOLD);
			rbox(cx - 44 - w / 2, y + gap - 13, w, 26, 13, 0xe0508a);
			mid(cx - 44, y + gap - 10, F_BOLD, 0xffffff, "%u", f[i]);
		}
		r /= f[i];
		cx += 26, y += gap;
	}
	/* The dots. */
	k = MIN(W / 2 - 60, H - 190) / 2;
	if (v <= 1500)
		dots(W * 3 / 4 - 16, 74 + k, k, n - 1);
	else
		mid(W * 3 / 4, 70 + k, F_TEXT, C_TEXT3, "Too many dots to draw");
	/* The line. */
	for (i = 0; i < n; i += k) {
		u64 q = f[i], sum = 1;

		for (k = 0; i + k < n && f[i + k] == f[i]; k++)
			sum += q, q *= f[i];
		c *= k + 1;
		s *= sum;
	}
	kb[0] = 0;
	if (n == 1) {
		mid(W / 2, H - 82, F_TITLE, 0xe0508a, "%u is a prime", v);
	} else {
		static char all[160];

		all[0] = 0;
		for (i = 0; i < n; i += k) {
			for (k = 0; i + k < n && f[i + k] == f[i]; k++)
				;
			ox->format(t, sizeof(t), "%u", f[i]);
			if (i) strlcat(all, " x ", sizeof(all));
			strlcat(all, t, sizeof(all));
			if (k > 1) {
				ox->format(t, sizeof(t), "^%d", k);
				strlcat(all, t, sizeof(all));
			}
		}
		mid(W / 2, H - 82, F_TITLE, C_TEXT, "%s", all);
	}
	mid(W / 2, H - 44, F_TEXT, C_TEXT2, "%d divisors, which add up to %s", c,
	    fstr((i64)MIN(s, 400000000000ull) << 24, 0));
}

APP("Factors", 600, 460, 500, 340, .start = split, .draw = draw,
    .act = act);
