/* The code. */
#include "kit.h"

static u8 code[4], tried[10][4], told[10][2];
static int row, n, over;
static const u32 col[6] = { 0xe84d5b, 0xf2962e, 0xf2d43a, 0x3fb56b, 0x3a83ee,
			    0x9a5cf0 };

static void start(void)
{
	int i;

	for (i = 0; i < 4; i++)
		code[i] = (u8)rnd(6);
	memset(tried, 255, sizeof(tried));
	row = n = over = 0;
}

static void ask(void)
{
	int a[6] = { 0 }, b[6] = { 0 }, i, black = 0, both = 0;

	for (i = 0; i < 4; i++) {
		black += tried[row][i] == code[i];
		a[code[i]]++;
		b[tried[row][i]]++;
	}
	for (i = 0; i < 6; i++)
		both += MIN(a[i], b[i]);
	told[row][0] = (u8)black;
	told[row][1] = (u8)(both - black);
	row++;
	n = 0;
	over = black == 4 ? 1 : row == 10 ? 2 : 0;
}

static void act(int k)
{
	redraw();
	if (k == 'n')
		start();
	if (over)
		return;
	if (k >= '1' && k <= '6' && n < 4)
		tried[row][n++] = (u8)(k - '1');
	else if (k == '\b' && n)
		tried[row][--n] = 255;
	else if (k == '\n' && n == 4)
		ask();
}

static void draw(void)
{
	int r, i, h = (H - 130) / 10, x = W / 2 - 120, d = MIN(h / 2 - 3, 15);

	chip('n', 16, 12, "New", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "Guess %d of 10", MIN(row + 1, 10));
	for (r = 0; r < 10; r++) {
		int y = 54 + (9 - r) * h + h / 2;

		if (r == row && !over)
			rbox(x - 34, y - h / 2 + 1, 308, h - 2, 10, C_FIELD);
		say(x - 22, y - 10, F_TEXT, C_TEXT3, "%d", r + 1);
		for (i = 0; i < 4; i++) {
			if (tried[r][i] < 6)
				disc(x + 28 + i * 40, y, d, col[tried[r][i]]);
			else
				ring(x + 28 + i * 40 - d / 2, y - d / 2,
				     d / 2 * 2, d / 2 * 2, d / 2, C_LINE, 2);
		}
		for (i = 0; r < row && i < 4; i++) {
			int cx = x + 200 + i * 18;

			if (i < told[r][0])
				disc(cx, y, 6, C_TEXT);
			else if (i < told[r][0] + told[r][1])
				ring(cx - 6, y - 6, 12, 12, 6, C_TEXT, 2);
			else
				disc(cx, y, 2, C_TEXT3);
		}
	}
	for (i = 0; i < 6; i++) {
		disc(W / 2 - 160 + i * 40, H - 42, 15, col[i]);
		zone('1' + i, W / 2 - 180 + i * 40, H - 62, 40, 40);
	}
	btn(n == 4 ? '\n' : 0, W / 2 + 84, H - 60, 92, 36, "Guess", 1);
	if (over) {
		ended(over == 1 ? "You broke it" : "Not this time",
		      over == 1 ? "That is the code." : "It was this:");
		for (i = 0; over == 2 && i < 4; i++)
			disc(W / 2 + 56 + i * 16, H / 2 - 6, 7, col[code[i]]);
	}
}

APP("Codebreaker", 440, 540, 380, 440, .start = start, .draw = draw,
    .act = act);
