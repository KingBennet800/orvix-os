/* Work and rest. */
#include "kit.h"

static struct { int work, rest, n, hint; } d = { 40, 20, 8, 1 };
static int on, ms, round_, resting, last, over, order[12], ready;
static const char *const ex[12] = { "Jumping jacks", "Squats", "Push-ups",
	"Plank", "Lunges", "Sit-ups", "High knees", "Wall sit", "Calf raises",
	"Bridge", "Side plank", "Stretch" };

static void begin(void)
{
	u8 o[12];
	int i;

	for (i = 0; i < 12; i++) o[i] = (u8)i;
	shuffle(o, 12);
	for (i = 0; i < 12; i++) order[i] = o[i];
	round_ = over = 0;
	resting = 1, ready = 1;
	ms = 5000;
	last = 6;
	on = 1;
	redraw();
}

static void start(void) { load("rounds", &d, sizeof(d)); }

static void act(int k)
{
	int *v = 0, by = 0, lo = 5, hi = 600;

	redraw();
	if (k == ' ' || k == '\n' || k == 'n' || k == ID) {
		if (over || (!on && !ms)) begin();
		else on = !on;
		return;
	}
	if (k == ID + 1 || k == '\b') { on = ms = over = 0; return; }
	if (k == 'h') d.hint = !d.hint;
	if (k >= ID + 10 && k < ID + 16) {
		by = (k & 1) ? 5 : -5;
		v = k < ID + 12 ? &d.work : k < ID + 14 ? &d.rest : &d.n;
		if (v == &d.n) by = sgn(by), lo = 1, hi = 40;
		if (v == &d.rest) lo = 0;
		*v = clamp(*v + by, lo, hi);
	}
	save("rounds", &d, sizeof(d));
}

static void every(void)
{
	static u32 was;
	u32 now = ox->ms();
	int dt = (int)(now - was), s;

	was = now;
	if (!on || dt > 1000)
		return;
	ms -= dt;
	s = (ms + 999) / 1000;
	if (s != last) {
		last = s;
		if (s > 0 && s <= 3) ox->beep(600, 80);
		redraw();
	}
	if (ms > 0)
		return;
	if (resting) {
		resting = ready = 0;
		ms += d.work * 1000;
		ox->beep(1100, 300);
	} else if (++round_ >= d.n) {
		on = 0, over = 1, ms = 0;
		ox->beep(1300, 700);
	} else {
		resting = d.rest > 0;
		ms += (resting ? d.rest : d.work) * 1000;
		ox->beep(500, 300);
	}
	last = -1;
	redraw();
}

static void draw(void)
{
	int i, x, w, s = (ms + 999) / 1000, all = d.n * d.work + (d.n - 1) *
		d.rest;

	if (!on && !ms && !over) {
		static const char *const nm[3] = { "Work", "Rest", "Rounds" };
		int v[3] = { d.work, d.rest, d.n };

		for (i = 0; i < 3; i++) {
			w = (W - 24) / 3, x = 12 + i * w;
			rbox(x + 4, 20, w - 8, 150, 16, C_CHIP);
			mid(x + w / 2, 32, F_BOLD, C_TEXT2, "%s", nm[i]);
			mid(x + w / 2, 58, F_DIGITS, C_TEXT, "%d", v[i]);
			btn(ID + 10 + i * 2, x + 16, 126, w / 2 - 20, 32, "-", 0);
			btn(ID + 11 + i * 2, x + w / 2 + 4, 126, w / 2 - 20, 32,
			    "+", 0);
		}
		mid(W / 2, 186, F_TEXT, C_TEXT2, "%d:%02d in all", all / 60, all %
		    60);
		btn('h', W / 2 - 110, 220, 220, 34, d.hint ?
		    "It says what to do" : "Only the clock", d.hint);
		btn(ID, W / 2 - 90, H - 70, 180, 48, "Go", 1);
		return;
	}
	box(0, 0, W, H, over ? 0x2a6ad0 : ready ? 0xc08a1a : resting ? 0x2f8a5a :
	    0xd03a2a);
	if (over) {
		mid(W / 2, H / 2 - 50, F_TITLE, 0xffffff, "Well done");
		mid(W / 2, H / 2 - 12, F_TEXT, 0xffffff, "%d rounds, %d minutes "
		    "and %d seconds", d.n, all / 60, all % 60);
		btn('n', W / 2 - 130, H / 2 + 30, 120, 40, "Once more", 0);
		btn(ID + 1, W / 2 + 10, H / 2 + 30, 120, 40, "Enough", 0);
		return;
	}
	mid(W / 2, 40, F_TITLE, 0xffffff, "%s", ready ? "Get ready" : resting ?
	    "Rest" : "Work");
	/* as large as the window lets it be */
	{
		static const char *const seg[10] = { "1110111", "0010010",
			"1011101", "1011011", "0111010", "1101011", "1101111",
			"1010010", "1111111", "1111011" };
		char t[8];
		int k, n, dw = MIN(W / 5, (H - 210) / 2), th = MAX(dw / 6, 4);

		ox->format(t, sizeof(t), "%d", s);
		n = (int)strlen(t);
		x = W / 2 - (n * dw + (n - 1) * th * 2) / 2;
		for (k = 0; k < n; k++, x += dw + th * 2) {
			const char *g = seg[t[k] - '0'];
			int y = 86, h = dw;

			if (g[0] == '1') rbox(x, y, dw, th, th / 2, 0xffffff);
			if (g[1] == '1') rbox(x, y, th, h + th, th / 2, 0xffffff);
			if (g[2] == '1') rbox(x + dw - th, y, th, h + th, th / 2,
					      0xffffff);
			if (g[3] == '1') rbox(x, y + h, dw, th, th / 2, 0xffffff);
			if (g[4] == '1') rbox(x, y + h, th, h + th, th / 2,
					      0xffffff);
			if (g[5] == '1') rbox(x + dw - th, y + h, th, h + th, th /
					      2, 0xffffff);
			if (g[6] == '1') rbox(x, y + 2 * h, dw, th, th / 2,
					      0xffffff);
		}
	}
	if (d.hint)
		mid(W / 2, H - 112, F_TITLE, 0xffffff, resting ? "Next: %s" :
		    "%s", ex[order[round_ % 12]]);
	w = (W - 40) / d.n;
	for (i = 0; i < d.n; i++)
		rbox(20 + i * w, H - 76, w - 4, 8, 4, i < round_ || (i == round_
		     && !resting) ? 0xffffff : 0xffffff & 0x8a8a8a);
	btn(ID, W / 2 - 120, H - 54, 110, 38, on ? "Pause" : "Go on", 0);
	btn(ID + 1, W / 2 + 10, H - 54, 110, 38, "Stop", 0);
}

APP("Rounds", 460, 480, 380, 420, 40, .start = start, .draw = draw,
    .act = act, .every = every);
