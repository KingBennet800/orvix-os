/* Sums. */
#include "kit.h"

static int kind = 4, hard = 1, a, b, op, want, right, on, left, most[15], over;
static char text[8];
static const char *const kn[5] = { "+", "-", "x", ":", "All" };

static void ask(void)
{
	static const int top[3][2] = { { 10, 5 }, { 50, 10 }, { 400, 25 } };
	int m = top[hard][0], n = top[hard][1];

	op = kind == 4 ? rnd(4) : kind;
	if (op < 2) {
		a = 2 + rnd(m), b = 2 + rnd(m);
		if (op == 1 && a < b) a ^= b, b ^= a, a ^= b;
		want = op ? a - b : a + b;
	} else {
		a = 2 + rnd(n), b = 2 + rnd(n > 10 ? n : 9);
		want = a * b;
		if (op == 3) {
			int t = a * b;

			want = a, a = t;
		}
	}
	text[0] = 0;
	redraw();
}

static void start(void) { load("best", most, sizeof(most)); ask(); }

static void begin(void)
{
	on = 1, left = 1200, right = over = 0;
	ask();
}

static void act(int k)
{
	int i, v = 0;

	redraw();
	if (k == 'n' || k == ' ' || (k == '\n' && !on)) { begin(); return; }
	if (k >= ID && k < ID + 5) { kind = k - ID, on = over = 0; ask(); return; }
	if (k >= ID + 5 && k < ID + 8) {
		hard = k - ID - 5, on = over = 0;
		ask();
		return;
	}
	if (over || (k != '\b' && (k < '0' || k > '9')))
		return;
	if (!on)
		begin();
	edit(text, 6, k);
	for (i = 0; text[i]; i++)
		v = v * 10 + text[i] - '0';
	if (*text && v == want) {
		right++;
		ox->beep(500 + right * 15, 30);
		ask();
	}
}

static void every(void)
{
	int *m = &most[kind * 3 + hard];

	if (!on)
		return;
	if (--left <= 0) {
		on = 0, over = 1;
		if (right > *m) {
			*m = right;
			save("best", most, sizeof(most));
		}
		ox->beep(300, 300);
		redraw();
	} else if (left % 5 == 0) {
		redraw();
	}
}

static void draw(void)
{
	static const char *const hn[3] = { "Easy", "Medium", "Hard" };
	int i, x = 14;

	for (i = 0; i < 5; i++)
		x = chip(ID + i, x, 11, kn[i], kind == i);
	x += 14;
	for (i = 0; i < 3; i++)
		x = chip(ID + 5 + i, x, 11, hn[i], hard == i);
	rbox(16, 54, W - 32, 10, 5, C_CHIP);
	if (on)
		rbox(16, 54, MAX((W - 32) * left / 1200, 10), 10, 5, left < 200 ?
		     0xe0402f : C_FILL);
	say(18, 74, F_BOLD, C_TEXT, "%d right", right);
	rsay(W - 18, 74, F_TEXT, C_TEXT2, "Best %d", most[kind * 3 + hard]);
	mid(W / 2, H / 2 - 40, F_TITLE, C_TEXT, "%d  %s  %d  =", a, kn[op], b);
	rbox(W / 2 - 80, H / 2, 160, 60, 14, C_FIELD);
	ring(W / 2 - 80, H / 2, 160, 60, 14, C_ACC, 2);
	mid(W / 2, H / 2 + 2, F_DIGITS, C_TEXT, "%s", text);
	if (!on && !over)
		mid(W / 2, H - 50, F_TEXT, C_TEXT2, "The clock starts with your "
		    "first answer.");
	if (over) {
		ox->format(kb, sizeof(kb), "%d right. The best is %d.", right,
			   most[kind * 3 + hard]);
		ended("Time is up", kb);
	}
}

APP("Sums", 470, 380, 440, 320, 50, .start = start, .draw = draw, .act = act,
    .every = every);
