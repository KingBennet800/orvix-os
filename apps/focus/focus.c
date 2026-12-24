/* Work for a while, rest for a while, and count how often. */
#include "orvix.h"

static const struct ox_api *ox;
static struct { int minutes[3], done, day; } keep = { { 25, 5, 15 }, 0, 0 };
static int mode, running, left_ms, rung;
static ox_u32 last;
static const char *const name[3] = { "Focus", "Break", "Long break" };

/* sin of 0..90 degrees in 1024ths, every six. */
static const short sine[16] = { 0, 107, 213, 316, 416, 512, 602, 685, 761,
	828, 887, 935, 974, 1002, 1018, 1024 };

static int sn(int d)				/* in sixtieths of a turn */
{
	d %= 60;
	return d < 15 ? sine[d] : d < 30 ? sine[30 - d] :
	       d < 45 ? -sine[d - 30] : -sine[60 - d];
}

static void save(void) { ox->write("timer", &keep, sizeof(keep)); }

static void choose(int m)
{
	mode = m;
	left_ms = keep.minutes[m] * 60000;
	running = 0;
	ox->tick_every(0);
	ox->redraw();
}

static void press(void)
{
	running = !running;
	rung = 0;
	last = ox->ms();
	ox->tick_every(running ? 200 : 0);
	ox->redraw();
}

static void tick(void)
{
	ox_u32 now = ox->ms();
	int was = left_ms / 1000;

	left_ms -= (int)(now - last);
	last = now;
	if (left_ms <= 0) {
		if (!mode) {
			keep.done++;
			save();
		}
		choose(mode ? 0 : keep.done % 4 ? 1 : 2);
		ox->beep(880, 400);
		ox->notice(mode ? "That is enough for now. Have a break." :
			   "The break is over.");
		rung = 1;
	} else if (left_ms / 1000 != was) {
		ox->redraw();
	}
}

static void draw(void)
{
	int w, h, i, cx, cy, r, all = keep.minutes[mode] * 60000, on;
	char b[48];

	ox->size(&w, &h);
	for (i = 0; i < 3; i++)
		ox->button(w / 2 - 156 + i * 106, 18, 100, 30, name[i],
			   i == mode ? OX_BTN_PRIMARY : OX_BTN_NORMAL, 1);
	cx = w / 2;
	cy = 60 + (h - 60 - 92) / 2;
	r = (h - 60 - 92) / 2 - 8;
	if (r > w / 2 - 24)
		r = w / 2 - 24;
	on = all ? (int)((ox_u32)(left_ms / 1000) * 60 /
			 (ox_u32)(all / 1000)) : 0;
	for (i = 0; i < 60; i++)
		ox->line(cx + sn(i) * (r - 12) / 1024,
			 cy - sn(i + 15) * (r - 12) / 1024,
			 cx + sn(i) * r / 1024, cy - sn(i + 15) * r / 1024, 3,
			 ox->color(i < on || (!i && left_ms) ? OX_ACCENT :
				   OX_CHIP));
	i = (left_ms + 999) / 1000;
	ox->format(b, sizeof(b), "%d:%02d", i / 60, i % 60);
	ox->text(cx - ox->text_w(b, OX_FONT_TITLE) / 2, cy - 24, b,
		 OX_FONT_TITLE, ox->color(OX_TEXT));
	ox->format(b, sizeof(b), rung ? "Time for: %s" : "%s", name[mode]);
	ox->text(cx - ox->text_w(b, OX_FONT) / 2, cy + 8, b, OX_FONT,
		 ox->color(rung ? OX_ACCENT_TEXT : OX_TEXT_2));

	ox->button(cx - 152, h - 78, 44, 34, "-", OX_BTN_NORMAL, !running);
	ox->button(cx - 60, h - 78, 120, 34, running ? "Pause" : "Start",
		   OX_BTN_PRIMARY, 1);
	ox->button(cx + 108, h - 78, 44, 34, "+", OX_BTN_NORMAL, !running);
	ox->format(b, sizeof(b), keep.done == 1 ? "%d session today" :
		   "%d sessions today", keep.done);
	ox->text(cx - ox->text_w(b, OX_FONT) / 2, h - 32, b, OX_FONT,
		 ox->color(OX_TEXT_3));
}

static void change(int by)
{
	int m = keep.minutes[mode] + by;

	if (running || m < 1 || m > 120)
		return;
	keep.minutes[mode] = m;
	save();
	choose(mode);
}

static void click(int x, int y, int down, int twice)
{
	int w, h, i;

	(void)twice;
	ox->size(&w, &h);
	if (!down)
		return;
	x -= w / 2;
	if (y >= 18 && y < 48)
		for (i = 0; i < 3; i++)
			if (x >= -156 + i * 106 && x < -56 + i * 106)
				choose(i);
	if (y < h - 78 || y >= h - 44)
		return;
	if (x >= -152 && x < -108)
		change(-1);
	else if (x >= -60 && x < 60)
		press();
	else if (x >= 108 && x < 152)
		change(1);
}

static void key(int k)
{
	switch (k) {
	case ' ':
	case '\n':     press(); break;
	case '+':
	case '=':
	case OX_UP:    change(1); break;
	case '-':
	case OX_DOWN:  change(-1); break;
	case OX_LEFT:  choose((mode + 2) % 3); break;
	case OX_RIGHT: choose((mode + 1) % 3); break;
	case 'r':      choose(mode); break;
	}
}

void ox_main(const struct ox_api *api)
{
	static const struct ox_app app = {
		.title = "Focus", .w = 400, .h = 440, .min_w = 340,
		.min_h = 340, .draw = draw, .key = key, .click = click,
		.tick = tick,
	};
	struct ox_time t;
	int i, day;

	ox = api;
	ox->read("timer", &keep, sizeof(keep));
	for (i = 0; i < 3; i++)
		if (keep.minutes[i] < 1 || keep.minutes[i] > 120)
			keep.minutes[i] = i ? i * 10 - 5 : 25;
	ox->clock(&t);
	day = t.year * 400 + t.month * 32 + t.day;
	if (keep.day != day || keep.done < 0) {
		keep.day = day;
		keep.done = 0;
	}
	choose(0);
	ox->open(&app);
}
