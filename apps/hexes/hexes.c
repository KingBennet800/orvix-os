/* Read the hex. */
#include "kit.h"

static u32 c[9];
static int n, right, score, lives, most, over, told = -1, wait;

static void ask(void)
{
	int i, k, far = MAX(140 - score * 6, 22), base[3];

	n = score < 4 ? 3 : score < 10 ? 6 : 9;
	for (k = 0; k < 3; k++)
		base[k] = 30 + rnd(196);
	for (i = 0; i < n; i++) {
		int v[3];

		for (k = 0; k < 3; k++)
			v[k] = clamp(base[k] + (i ? rnd(2 * far + 1) - far : 0),
				     0, 255);
		if (i)				/* not too much alike */
			k = rnd(3), v[k] = base[k] > 128 ? base[k] - far :
				base[k] + far;
		c[i] = RGB(v[0], v[1], v[2]);
		for (k = 0; k < i; k++)
			if (c[k] == c[i]) {
				i--;
				break;
			}
	}
	right = rnd(n);
	told = -1;
	redraw();
}

static void start(void)
{
	score = over = 0;
	lives = 3;
	most = best(0);
	ask();
}

static void act(int k)
{
	if (over) {
		if (k == 'n' || k == ' ')
			start();
		return;
	}
	if (k >= '1' && k <= '9') k = ID + k - '1';
	k -= ID;
	if (k < 0 || k >= n || told >= 0)
		return;
	told = k;
	if (k == right) {
		score++;
		wait = 25;
		ox->beep(700, 60);
	} else {
		lives--;
		wait = 90;
		ox->beep(170, 150);
	}
	redraw();
}

static void every(void)
{
	if (told < 0 || over || --wait)
		return;
	if (!lives) {
		over = 1;
		most = best(score);
		redraw();
	} else {
		ask();
	}
}

static void draw(void)
{
	int i, cols = 3, rows = n / 3, w, h;

	say(18, 14, F_BOLD, C_TEXT, "%d right", score);
	rsay(W - 18, 14, F_BOLD, C_TEXT2, "%d left   Best %d", lives, most);
	mid(W / 2, 44, F_TITLE, C_TEXT, "#%06x", c[right]);
	w = (W - 24) / cols, h = (H - 96) / rows;
	for (i = 0; i < n; i++) {
		int x = 12 + i % cols * w, y = 84 + i / cols * h;

		rbox(x + 5, y + 5, w - 10, h - 10, 18, c[i]);
		zone(ID + i, x, y, w, h);
		if (told >= 0) {
			mid(x + w / 2, y + h / 2 - 10, F_BOLD, ink_on(c[i]),
			    "%06x", c[i]);
			if (i == right)
				ring(x + 1, y + 1, w - 2, h - 2, 21, 0x3fb56b, 4);
			else if (i == told)
				ring(x + 1, y + 1, w - 2, h - 2, 21, 0xe0402f, 4);
		}
	}
	if (over) {
		ox->format(kb, sizeof(kb), "%d right. The best is %d.", score,
			   most);
		ended("That was the third", kb);
	}
}

APP("Hexes", 500, 480, 320, 340, 20, .start = start, .draw = draw,
    .act = act, .every = every);
