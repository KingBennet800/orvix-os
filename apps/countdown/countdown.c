/* What one waits for. */
#include "kit.h"

static struct { int n; struct { char t[28]; int day, yearly; } e[8]; } d;
static char text[28];
static int day, yearly, top;
static struct ox_time now;

static void start(void)
{
	int y, m, dd;

	ox->clock(&now);
	day_of(today(), &y, &m, &dd);
	day = today() + 7;
	if (load("days", &d, sizeof(d)))
		return;
	strlcpy(d.e[0].t, "New Year", 28);
	d.e[0].day = day_no(y + 1, 1, 1);
	d.e[0].yearly = 1;
	strlcpy(d.e[1].t, "Summer", 28);
	d.e[1].day = day_no(y, 6, 21);
	d.e[1].yearly = 1;
	d.n = 2;
}

static int when(int i)				/* the day it is next */
{
	int y, m, dd, y2, m2, d2, v = d.e[i].day;

	if (!d.e[i].yearly || v >= today())
		return v;
	day_of(v, &y, &m, &dd);
	day_of(today(), &y2, &m2, &d2);
	v = day_no(y2, m, MIN(dd, month_len(y2, m)));
	return v >= today() ? v : day_no(y2 + 1, m, MIN(dd, month_len(y2 + 1,
								      m)));
}

static void act(int k)
{
	int i;

	redraw();
	if ((k == '\n' || k == ID) && *text && d.n < 8) {
		strlcpy(d.e[d.n].t, text, 28);
		d.e[d.n].day = day;
		d.e[d.n++].yearly = yearly;
		text[0] = 0;
	} else if (k == OX_UP || k == ID + 1) day++;
	else if (k == OX_DOWN || k == ID + 2) day--;
	else if (k == OX_RIGHT || k == ID + 3) day += 30;
	else if (k == OX_LEFT || k == ID + 4) day -= 30;
	else if (k == ID + 5) yearly = !yearly;
	else if (k >= ID + 10 && k < ID + 18) {
		i = k - ID - 10;
		memmove(d.e + i, d.e + i + 1, sizeof(d.e[0]) * (unsigned)(d.n - i
			- 1));
		d.n--;
	} else {
		edit(text, 26, k);
		return;
	}
	save("days", &d, sizeof(d));
}

static void every(void)
{
	int s = now.sec;

	ox->clock(&now);
	if (now.sec != s)
		redraw();
}

static void draw(void)
{
	int i, k, o[8], x, y, m, dd, cols = W > 520 ? 2 : 1, w, h, rows;

	(void)top;
	for (i = 0; i < d.n; i++) {		/* the next one first */
		for (k = i; k > 0 && when(o[k - 1]) > when(i); k--)
			o[k] = o[k - 1];
		o[k] = i;
	}
	rows = MAX((d.n + cols - 1) / cols, 1);
	w = (W - 24) / cols;
	h = MIN((H - 118) / rows, 130);
	for (k = 0; k < d.n; k++) {
		int left, sec, x0 = 12 + k % cols * w, y0 = 10 + k / cols * h;
		u32 c;

		i = o[k];
		c = hsv(260 + i * 47, 150, 190);
		left = when(i) - today();
		sec = 86400 - (now.hour * 60 + now.min) * 60 - now.sec;
		rbox(x0 + 4, y0 + 4, w - 8, h - 8, 16, c);
		say(x0 + 20, y0 + 12, F_BOLD, 0xffffff, "%s", d.e[i].t);
		day_of(when(i), &y, &m, &dd);
		rsay(x0 + w - 40, y0 + 12, F_TEXT, mix(c, 0xffffff, 200),
		     "%c%c%c %d, %d", month_name[m][0], month_name[m][1],
		     month_name[m][2], dd, y);
		say(x0 + w - 26, y0 + 12, F_TEXT, mix(c, 0xffffff, 160), "x");
		zone(ID + 10 + i, x0 + w - 34, y0 + 6, 26, 28);
		if (left > 0) {
			say(x0 + 20, y0 + h / 2 - 8, F_TITLE, 0xffffff, left - 1
			    == 1 ? "%d day" : "%d days", left - 1);
			rsay(x0 + w - 24, y0 + h / 2 - 4, F_BOLD, mix(c, 0xffffff,
			     220), "%02d:%02d:%02d", sec / 3600, sec / 60 % 60,
			     sec % 60);
		} else {
			say(x0 + 20, y0 + h / 2 - 8, F_TITLE, 0xffffff, left ?
			    left == -1 ? "Yesterday" : "%d days ago" :
			    "Today", -left);
		}
	}
	field(0, 14, H - 92, W - 28, text, "What are you waiting for?", 1);
	day_of(day, &y, &m, &dd);
	x = chip(ID + 4, 12, H - 44, "<<", 0);
	x = chip(ID + 2, x, H - 44, "<", 0);
	mid(x + 80, H - 38, F_BOLD, C_TEXT, "%c%c%c, %s %d, %d",
	    day_name[weekday(day)][0], day_name[weekday(day)][1],
	    day_name[weekday(day)][2], month_name[m], dd, y);
	x = chip(ID + 1, x + 174, H - 44, ">", 0);
	x = chip(ID + 3, x, H - 44, ">>", 0);
	x = chip(ID + 5, x, H - 44, "Yearly", yearly);
	btn(d.n < 8 ? ID : 0, W - 76, H - 46, 62, 32, "Add", 1);
}

APP("Countdown", 600, 430, 460, 340, 200, .start = start, .draw = draw,
    .act = act, .every = every);
