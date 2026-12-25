/* Ants. */
#include "kit.h"

#define PW 240
#define PH 160
static u8 pix[PW * PH];
static u32 pal[256];
static struct { int x, y, d; } ant[20];
static int n, fast = 2, r_, steps;
static const char *const rules[6] = { "RL", "RLR", "LLRR", "RRLLLRLLLRRR",
				      "LRRRRRLLR", "RRLLR" };

static void again(void)
{
	memset(pix, 0, sizeof(pix));
	ant[0].x = PW / 2, ant[0].y = PH / 2, ant[0].d = 0;
	n = 1;
	steps = 0;
	redraw();
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		again();
	if (k == 'f')
		fast = (fast + 1) % 5;
	if (k == 'r') {
		r_ = (r_ + 1) % 6;
		again();
	}
}

static void down(int x, int y)
{
	if (y < 52 || n == 20)
		return;
	ant[n].x = x * PW / W, ant[n].y = (y - 52) * PH / (H - 52);
	ant[n].d = rnd(4);
	n++;
}

static void every(void)
{
	static const int speed[5] = { 1, 10, 100, 1000, 6000 };
	int i, k, l = (int)strlen(rules[r_]);

	for (k = 0; k < speed[fast]; k++)
		for (i = 0; i < n; i++) {
			u8 *p = &pix[ant[i].y * PW + ant[i].x];

			ant[i].d = (ant[i].d + (rules[r_][*p] == 'R' ? 1 : 3)) %
				   4;
			*p = (u8)((*p + 1) % l);
			ant[i].x = (ant[i].x + (ant[i].d == 1) - (ant[i].d == 3)
				    + PW) % PW;
			ant[i].y = (ant[i].y + (ant[i].d == 2) - (ant[i].d == 0)
				    + PH) % PH;
		}
	steps += speed[fast];
	redraw();
}

static void draw(void)
{
	static const char *const f[5] = { "One by one", "Slow", "Walking",
					  "Fast", "Very fast" };
	int i, x = 14, l = (int)strlen(rules[r_]);

	x = chip('n', x, 11, "Again", 0);
	x = chip('f', x, 11, f[fast], 0);
	chip('r', x, 11, rules[r_], 0);
	rsay(W - 16, 17, F_BOLD, C_TEXT, "%d steps", steps);
	pal[0] = C_FIELD;
	for (i = 1; i < l; i++)
		pal[i] = l == 2 ? 0xd8602a : hsv(10 + i * 300 / l, 190, 230);
	ox->screen(0, 52, W, H - 52, pix, pal, PW, PH);
	for (i = 0; i < n; i++)
		disc(ant[i].x * W / PW + 1, 52 + ant[i].y * (H - 52) / PH + 1, 4,
		     C_TEXT);
}

APP("Ant", 620, 470, 400, 300, 30, .start = again, .draw = draw, .act = act,
    .every = every, .down = down);
