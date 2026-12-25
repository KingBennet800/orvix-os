/* Higher or lower. */
#include "kit.h"

static u8 d[52];
static int at, run, over, most;

static void start(void)
{
	deck(d, 52);
	at = run = over = 0;
	most = best(0);
}

static void act(int k)
{
	int a, b;

	redraw();
	if (k == 'n')
		start();
	if (over || (k != OX_UP && k != OX_DOWN))
		return;
	a = d[at] % 13;
	b = d[++at] % 13;
	if (a != b && (b > a) != (k == OX_UP)) {
		over = 1;
		ox->beep(180, 200);
	} else {
		run++;
		ox->beep(440 + run * 20, 60);
		most = best(run);
		if (at == 51)
			over = 2;
	}
}

static void draw(void)
{
	int i, n, x = W / 2, y = 60, ch = H - 230, cw = ch * 5 / 7, left[13];

	chip('n', 16, 12, "New", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "%d in a row   Best %d", run, most);
	for (i = MIN(at, 4); i; i--) {
		card(x - cw / 2 - 24 - i * 34, y + 20, cw - 20, ch - 28,
		     d[at - i]);
		abox(x - cw / 2 - 24 - i * 34, y + 20, cw - 20, ch - 28, 7,
		     C_BACK, 60 + i * 40);
	}
	card(x - cw / 2, y, cw, ch, d[at]);
	btn(OX_UP, x + cw / 2 + 24, y + ch / 2 - 46, 100, 40, "Higher", 1);
	btn(OX_DOWN, x + cw / 2 + 24, y + ch / 2 + 6, 100, 40, "Lower", 1);
	memset(left, 0, sizeof(left));
	for (i = at + 1; i < 52; i++)
		left[d[i] % 13]++;
	n = (W - 48) / 13;
	for (i = 0; i < 13; i++) {
		static const char *const r[13] = { "A", "2", "3", "4", "5",
			"6", "7", "8", "9", "10", "J", "Q", "K" };
		int cx = 24 + i * n + n / 2, k;

		for (k = 0; k < 4; k++)
			rbox(cx - n / 2 + 4, H - 62 - k * 20, n - 8, 16, 4,
			     k < left[i] ? i == d[at] % 13 ? C_ACC : C_TEXT3 :
			     C_CHIP);
		mid(cx, H - 36, F_BOLD, C_TEXT2, "%s", r[i]);
	}
	if (over) {
		char t[48];

		ox->format(t, sizeof(t), "%d in a row. The best is %d.", run,
			   most);
		ended(over == 2 ? "The whole deck!" : "It was not", t);
	}
}

APP("Higher", 520, 460, 430, 400, .start = start, .draw = draw, .act = act);
