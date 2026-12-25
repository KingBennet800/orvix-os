/* One-dimensional worlds. */
#include "kit.h"

#define PW 320
#define PH 200
static u8 pix[PW * PH];
static u32 pal[256];
static int rule = 30, row, chance;

static void again(void)
{
	int i;

	memset(pix, 0, sizeof(pix));
	for (i = 0; i < PW; i++)
		pix[i] = (u8)(chance ? rnd(2) : i == PW / 2);
	row = 1;
	redraw();
}

static void act(int k)
{
	static const u8 fine[12] = { 30, 90, 110, 150, 45, 73, 105, 18, 22, 60,
				     126, 184 };
	static int at;

	if (k == OX_LEFT || k == '-') rule = (rule + 255) % 256;
	else if (k == OX_RIGHT || k == '+') rule = (rule + 1) % 256;
	else if (k == 'n') rule = fine[++at % 12];
	else if (k == 'r') chance = !chance;
	else if (k >= ID && k < ID + 8) rule ^= 1 << (k - ID);
	else return;
	again();
}

static void every(void)
{
	int n, i;

	for (n = 0; n < 3; n++) {
		u8 *p, *q;

		if (row == PH) {		/* it goes on, and moves up */
			memmove(pix, pix + PW, PW * (PH - 1));
			row = PH - 1;
		}
		p = pix + (row - 1) * PW, q = pix + row * PW;
		for (i = 0; i < PW; i++)
			q[i] = (u8)(rule >> (p[(i + PW - 1) % PW] * 4 + p[i] * 2
					     + p[(i + 1) % PW]) & 1);
		row++;
	}
	redraw();
}

static void draw(void)
{
	int i, k, x = 14, s = 13;

	x = chip('n', x, 12, "Another", 0);
	x = chip('-', x, 12, "<", 0);
	ox->format(kb, sizeof(kb), "Rule %d", rule);
	x = chip(0, x, 12, kb, 1);
	x = chip('+', x, 12, ">", 0);
	chip('r', x, 12, "From chance", chance);
	for (i = 7; i >= 0; i--) {
		int bx = W / 2 + (3 - i) * 58 + 10;

		for (k = 0; k < 3; k++)
			rbox(bx + k * (s + 1), 58, s, s, 3, i >> (2 - k) & 1 ?
			     C_TEXT : C_CHIP);
		rbox(bx + s + 1, 74, s, s, 3, rule >> i & 1 ? C_FILL : C_CHIP);
		zone(ID + i, bx - 8, 52, 58, 40);
	}
	pal[0] = C_FIELD, pal[1] = C_TEXT;
	ox->screen(0, 100, W, H - 100, pix, pal, PW, PH);
}

APP("Rules", 660, 520, 500, 320, 40, .start = again, .draw = draw, .act = act,
    .every = every);
