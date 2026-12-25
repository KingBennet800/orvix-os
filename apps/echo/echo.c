/* Echo. */
#include "kit.h"

static u8 seq[100];
static int n, at, lit, t, showing, over, most, on;
static const int note[4] = { 64, 69, 60, 57 };
static const u32 col[4] = { 0x3fc56b, 0xff5d4d, 0xffd34d, 0x4a9aff };

static void sound(int k)
{
	play(note[k], TRIANGLE, 200, 260);
	lit = k + 1;
}

static void more(void)
{
	seq[n++] = (u8)rnd(4);
	at = 0;
	showing = 1;
	t = -35;
	lit = 0;
}

static void start(void)
{
	n = over = 0;
	on = 1;
	more();
}

static void begin(void)
{
	most = best(0);
}

static void act(int k)
{
	redraw();
	if (k == 'n' || (!on && k == ' ') || (over && k == ' ')) {
		start();
		return;
	}
	k -= '1';
	if (k < 0 || k > 3 || showing || over || !on)
		return;
	sound(k);
	t = 0;
	if (k != seq[at]) {
		over = 1;
		play(38, SAW, 160, 700);
		most = best(n - 1);
	} else if (++at == n) {
		if (n == 99)
			over = 1;
		else
			more();
		lit = k + 1;
	}
}

static void every(void)
{
	int beat = MAX(26 - n, 12);

	sing();
	t++;
	if (!showing) {
		if (lit && t > 14)
			lit = 0, redraw();
		return;
	}
	if (t == -18)
		lit = 0, redraw();
	if (t < 0)
		return;
	if (t % beat == 0) {
		if (t / beat == n) {
			showing = 0;
			lit = 0;
		} else {
			sound(seq[t / beat]);
		}
		redraw();
	} else if (t % beat == beat * 2 / 3) {
		lit = 0;
		redraw();
	}
}

static void draw(void)
{
	int i, r = MIN(W, H - 60) / 2 - 16, cx = W / 2, cy = 46 + (H - 56) / 2;

	chip('n', 16, 12, on ? "Again" : "Begin", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "%d   Best %d", MAX(n - 1, 0), most);
	for (i = 0; i < 4; i++) {
		int a = i & 1 ? cx + 6 : cx - r, b = i > 1 ? cy + 6 : cy - r,
		    s = r - 6;
		u32 c = lit == i + 1 ? mix(col[i], 0xffffff, 110) :
			mix(col[i], 0, 80);

		rbox(a, b, s, s, r / 3, c);
		zone('1' + i, a, b, s, s);
		mid(a + (i & 1 ? s - 24 : 24), b + (i > 1 ? s - 34 : 14),
		    F_BOLD, mix(c, 0, 90), "%d", i + 1);
	}
	disc(cx, cy, r * 2 / 5, C_BACK);
	disc(cx, cy, r * 2 / 5 - 6, 0x24242e);
	mid(cx, cy - 13, F_TITLE, 0xffffff, "%s", over ? "Oh" : !on ? "Go" :
	    showing ? "Listen" : "You");
	if (over) {
		ox->format(kb, sizeof(kb), "%d notes. The best is %d.", n - 1,
			   most);
		ended("That was another one", kb);
	}
}

APP("Echo", 440, 500, 300, 360, 20, .start = begin, .draw = draw, .act = act,
    .every = every);
