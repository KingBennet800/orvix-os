/* A row of colors. */
#include "kit.h"

#define MOST 14
static u8 o[MOST];
static u32 c[MOST];
static int n, level = 1, sel = -1, moves, done, rows;

static void make(void)
{
	int h = rnd(360), by = 26 + rnd(70 / (1 + level / 5) + 10), s = 90 +
		rnd(100), i, ok, h2 = rnd(2) ? 1 : -1, v = 170 + rnd(70);

	n = MIN(5 + level / 2, MOST);
	for (i = 0; i < n; i++) {
		o[i] = (u8)i;
		c[i] = mix(hsv(h, s, v), hsv((h + 360 + h2 * by * (level < 4 ? 2 :
			   1)) % 360, clamp(s + 40 - level * 3, 60, 240), v), i *
			   256 / (n - 1));
	}
	do {
		shuffle(o + 1, n - 2);
		for (ok = 0, i = 0; i < n; i++)
			ok += o[i] != i;
	} while (ok < MIN(n - 2, 3));
	sel = -1;
	moves = done = 0;
	redraw();
}

static void start(void)
{
	load("level", &level, sizeof(level));
	make();
}

static void swap(int a, int b)
{
	int i;
	u8 t = o[a];

	if (a == b || !a || !b || a == n - 1 || b == n - 1)
		return;
	o[a] = o[b], o[b] = t;
	moves++;
	ox->beep(400 + b * 30, 25);
	for (done = 1, i = 0; i < n; i++)
		done &= o[i] == i;
	if (done)
		ox->beep(800, 200);
}

static void act(int k)
{
	redraw();
	if (k == 'n') {
		if (done) {
			level++;
			save("level", &level, sizeof(level));
		}
		make();
		return;
	}
	k -= ID;
	if (k <= 0 || k >= n - 1 || done)
		return;
	if (sel < 0)
		sel = k;
	else
		swap(sel, k), sel = -1;
}

static void up(int x, int y)
{
	int i = (x - 14) * n / MAX(W - 28, 1);

	if (sel >= 0 && y > 60 && y < H - 60 && i != sel && i > 0 && i < n - 1) {
		swap(sel, i);
		sel = -1;
		redraw();
	}
}

static void move(int x, int y) { (void)x; (void)y; if (sel >= 0) redraw(); }

static void draw(void)
{
	int i, w = W - 28;

	chip('n', 14, 11, "Another", 0);
	rsay(W - 18, 17, F_BOLD, C_TEXT, "Level %d   %d moves", level, moves);
	(void)rows;
	for (i = 0; i < n; i++) {
		int x = 14 + i * w / n, x2 = 14 + (i + 1) * w / n,
		    up_ = i == sel ? 12 : 0;

		box(x, 60 - up_, x2 - x, H - 120, c[o[i]]);
		zone(ID + i, x, 60, x2 - x, H - 120);
		if (!i || i == n - 1)
			disc((x + x2) / 2, H - 44, 4, C_TEXT3);
	}
	if (sel >= 0) {
		int x = 14 + sel * w / n;

		ring(x - 2, 46, w / n + 4, H - 116, 4, C_TEXT, 3);
	}
	mid(W / 2, H - 34, F_TEXT, C_TEXT2, "The two with a dot stay where they "
	    "are");
	if (done)
		ended("In order", "The next ones are more alike.");
}

APP("Hue Row", 620, 360, 380, 240, .start = start, .draw = draw, .act = act,
    .up = up, .move = move);
