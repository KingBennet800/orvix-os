/* A year of days. */
#include "kit.h"

static struct { int year; u8 m[366]; } d;
static char note[80];
static int now, sel, year;
static const u32 col[6] = { 0, 0xd8484a, 0xe8923a, 0xe8cf4a, 0x8ac85a, 0x3aa87a };
static const char *const word[6] = { "", "Bad", "Not good", "All right", "Good",
				     "Great" };

static char *name(int day)
{
	static char t[24];

	ox->format(t, sizeof(t), "day-%d", day);
	return t;
}

static void file(void)
{
	char t[12];

	ox->format(t, sizeof(t), "mood-%d", year);
	save(t, &d, sizeof(d));
}

static void open_year(int y)
{
	char t[12];

	year = y;
	memset(&d, 0, sizeof(d));
	ox->format(t, sizeof(t), "mood-%d", y);
	load(t, &d, sizeof(d));
	d.year = y;
}

static void pick(int day)
{
	int y, m, dd;

	sel = day;
	day_of(day, &y, &m, &dd);
	if (y != year)
		open_year(y);
	memset(note, 0, sizeof(note));
	load(name(day), note, sizeof(note));
	note[79] = 0;
	redraw();
}

static void start(void) { now = today(); pick(now); }

static int *nth(void)
{
	static int n;

	n = sel - day_no(year, 1, 1);
	return &n;
}

static void act(int k)
{
	redraw();
	if (k >= ID + 400 && k < ID + 405) {
		d.m[*nth()] = (u8)(d.m[*nth()] == k - ID - 399 ? 0 : k - ID -
				   399);
		file();
	} else if (k >= ID && k < ID + 366) {
		if (day_no(year, 1, 1) + k - ID <= now)
			pick(day_no(year, 1, 1) + k - ID);
	} else if (k == OX_LEFT) pick(sel - 1);
	else if (k == OX_RIGHT) { if (sel < now) pick(sel + 1); }
	else if (k == OX_UP) pick(sel - 7);
	else if (k == OX_DOWN) { if (sel + 7 <= now) pick(sel + 7); }
	else if (k == ID + 410) pick(day_no(year - 1, 12, 31));
	else if (k == ID + 411) {
		if (day_no(year + 1, 1, 1) <= now) pick(day_no(year + 1, 1, 1));
	} else if (edit(note, 78, k)) {
		if (*note) save(name(sel), note, sizeof(note));
		else ox->remove(name(sel));
	}
}

static void face(int x, int y, int r, int m, int on)
{
	int i, lx = 0, ly = 0, bend = (m - 3) * r / 7;

	disc(x, y, r, on ? col[m] : mix(col[m], C_BACK, 130));
	disc(x - r / 3, y - r / 5, MAX(r / 9, 2), 0x2a2030);
	disc(x + r / 3, y - r / 5, MAX(r / 9, 2), 0x2a2030);
	for (i = -5; i <= 5; i++) {
		int px = x + i * r / 12, py = y + r * 2 / 5 + bend / 2 - bend * i
			* i / 25;

		if (i > -5)
			line(lx, ly, px, py, 3, 0x2a2030);
		lx = px, ly = py;
	}
}

static void draw(void)
{
	int i, first = day_no(year, 1, 1), n = day_no(year + 1, 1, 1) - first,
	    s = (W - 40) / 54, x0 = 20, y0 = 74, y, m, dd, w = W / 6, cnt[6] = {
		    0 }, all = 0, x;

	x = chip(ID + 410, 14, 11, "<", 0);
	say(x + 4, 14, F_TITLE, C_TEXT, "%d", year);
	chip(ID + 411, x + 62, 11, ">", 0);
	for (i = 0; i < n; i++) {
		int at = i + weekday(first), px = x0 + at / 7 * s, py = y0 + at %
			7 * s, v = d.m[i];

		cnt[v]++, all += v > 0;
		rbox(px, py, s - 2, s - 2, 3, v ? col[v] : first + i > now ?
		     mix(C_BACK, C_CHIP, 120) : C_CHIP);
		if (first + i == sel)
			ring(px - 2, py - 2, s + 2, s + 2, 4, C_TEXT, 2);
		zone(ID + i, px, py, s, s);
		day_of(first + i, &y, &m, &dd);
		if (dd == 1)
			say(px, y0 - 20, F_TEXT, C_TEXT3, "%c%c%c",
			    month_name[m][0], month_name[m][1],
			    month_name[m][2]);
	}
	y = y0 + 7 * s + 8;
	for (i = 5, x = x0; i > 0; i--) {	/* how it was, in all */
		if (!cnt[i])
			continue;
		box(x, y, (W - 40) * cnt[i] / all, 6, col[i]);
		x += (W - 40) * cnt[i] / all;
	}
	day_of(sel, &y, &m, &dd);
	mid(W / 2, y0 + 7 * s + 26, F_TITLE, C_TEXT, sel == now ? "How is today?"
	    : "%s, %s %d", day_name[weekday(sel)], month_name[m], dd);
	i = d.m[*nth()];
	for (m = 1; m < 6; m++) {
		x = W / 2 + (m - 3) * w;
		y = H - 118;
		face(x, y, m == i ? 32 : 26, m, m == i || !i);
		if (m == i)
			ring(x - 38, y - 38, 76, 76, 38, C_TEXT, 2);
		mid(x, y + 38, F_TEXT, C_TEXT2, "%s", word[m]);
		zone(ID + 399 + m, x - w / 2, y - 36, w, 92);
	}
	field(0, 20, H - 46, W - 40, note, "A few words about it", 1);
}

APP("Mood", 720, 440, 560, 400, .start = start, .draw = draw, .act = act);
