/* How fast? */
#include "kit.h"

static int state, wait, times[5], n, most;		/* 0 ready 1 wait 2 go
							 * 3 told 4 early */
static u32 since;

static void begin(void)
{
	load("best", &most, sizeof(most));
}

static void act(int k)
{
	int i, s;

	if (k != ' ' && k != '\n')
		return;
	redraw();
	if (state == 1) {
		state = 4;
		ox->beep(150, 150);
	} else if (state == 2) {
		times[n++] = (int)(ox->ms() - since);
		state = 3;
		if (n == 5) {
			for (s = i = 0; i < 5; i++)
				s += times[i];
			if (!most || s / 5 < most) {
				most = s / 5;
				save("best", &most, sizeof(most));
			}
		}
	} else {
		if (n == 5)
			n = 0;
		state = 1;
		wait = 100 + rnd(300);
	}
}

static void down(int x, int y)
{
	(void)x; (void)y;
	act(' ');
}

static void every(void)
{
	if (state == 1 && !--wait) {
		state = 2;
		redraw();
		since = ox->ms();
	}
}

static void draw(void)
{
	static const u32 back[5] = { 0x2f6fe0, 0xc8362f, 0x2fae5a, 0x2f6fe0,
				     0xd9822b };
	int i, sum = 0;

	box(0, 0, W, H, back[state]);
	for (i = 0; i < n; i++)
		sum += times[i];
	if (state == 0)
		mid(W / 2, H / 3, F_TITLE, 0xffffff, "Click to begin");
	if (state == 1)
		mid(W / 2, H / 3, F_TITLE, 0xffffff, "Wait for green...");
	if (state == 2)
		mid(W / 2, H / 3, F_TITLE, 0xffffff, "Now!");
	if (state == 4)
		mid(W / 2, H / 3, F_TITLE, 0xffffff, "Too early. Click again");
	if (state == 3) {
		mid(W / 2, H / 3 - 30, F_DIGITS, 0xffffff, "%d", n == 5 ?
		    sum / 5 : times[n - 1]);
		mid(W / 2, H / 3 + 44, F_TEXT, 0xffffff, n == 5 ?
		    "thousandths of a second, on average. Click to go again" :
		    "thousandths of a second. Click for the next");
	}
	for (i = 0; i < 5; i++) {
		int h = i < n ? clamp(times[i] / 4, 6, H / 3) : 4;

		rbox(W / 2 - 110 + i * 46, H - 50 - h, 36, h, 4, i < n ?
		     0xffffff : mix(back[state], 0xffffff, 90));
		if (i < n)
			mid(W / 2 - 92 + i * 46, H - 44, F_TEXT, 0xffffff, "%d",
			    times[i]);
	}
	if (most)
		mid(W / 2, 14, F_BOLD, 0xffffff, "Best average %d ms", most);
}

APP("Reflex", 480, 400, 320, 300, 10, .start = begin, .draw = draw,
    .act = act, .every = every, .down = down);
