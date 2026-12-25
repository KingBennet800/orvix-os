/* The time in other places. */
#include "kit.h"

static const struct { const char *s; short off; u8 rule; } c[30] = {
	{ "Honolulu", -600, 0 }, { "Anchorage", -540, 2 }, { "Los Angeles", -480,
	2 }, { "Denver", -420, 2 }, { "Phoenix", -420, 0 }, { "Chicago", -360, 2 },
	{ "Mexico City", -360, 0 }, { "New York", -300, 2 }, { "Toronto", -300,
	2 }, { "Bogota", -300, 0 }, { "Halifax", -240, 2 }, { "Sao Paulo", -180,
	0 }, { "Buenos Aires", -180, 0 }, { "Reykjavik", 0, 0 }, { "London", 0,
	1 }, { "Lisbon", 0, 1 }, { "Lagos", 60, 0 }, { "Berlin", 60, 1 }, {
	"Paris", 60, 1 }, { "Johannesburg", 120, 0 }, { "Athens", 120, 1 }, {
	"Istanbul", 180, 0 }, { "Dubai", 240, 0 }, { "Mumbai", 330, 0 }, {
	"Bangkok", 420, 0 }, { "Singapore", 480, 0 }, { "Shanghai", 480, 0 }, {
	"Tokyo", 540, 0 }, { "Sydney", 600, 3 }, { "Auckland", 720, 4 } };
static struct { int home; u8 on[30]; } d;
static int shift, page, drag;
static struct ox_time now;

/* The nth Sunday of a month; the last one with n = 0. */
static int sunday(int y, int m, int n)
{
	int v;

	if (!n) {
		v = day_no(y, m, month_len(y, m));
		return v - (weekday(v) + 1) % 7;
	}
	v = day_no(y, m, 1);
	return v + (6 - weekday(v)) + (n - 1) * 7;
}

/* Minutes ahead of Greenwich, at a minute there (counted from day 0). */
static int ahead(int i, i64 utc)
{
	int y, m, dd, day = (int)(utc / 1440), o = c[i].off;
	i64 a, b;

	day_of(day, &y, &m, &dd);
	switch (c[i].rule) {
	case 1:
		a = (i64)sunday(y, 3, 0) * 1440 + 60;
		b = (i64)sunday(y, 10, 0) * 1440 + 60;
		return o + (utc >= a && utc < b ? 60 : 0);
	case 2:
		a = (i64)sunday(y, 3, 2) * 1440 + 120 - o;
		b = (i64)sunday(y, 11, 1) * 1440 + 60 - o;
		return o + (utc >= a && utc < b ? 60 : 0);
	case 3:
		a = (i64)sunday(y, 4, 1) * 1440 + 120 - o;
		b = (i64)sunday(y, 10, 1) * 1440 + 120 - o;
		return o + (utc < a || utc >= b ? 60 : 0);
	case 4:
		a = (i64)sunday(y, 4, 1) * 1440 + 120 - o;
		b = (i64)sunday(y, 9, 0) * 1440 + 120 - o;
		return o + (utc < a || utc >= b ? 60 : 0);
	}
	return o;
}

static void start(void)
{
	ox->clock(&now);
	if (load("cities", &d, sizeof(d)))
		return;
	d.home = 7;
	d.on[2] = d.on[14] = d.on[17] = d.on[23] = d.on[27] = d.on[28] = 1;
}

static void act(int k)
{
	redraw();
	if (k == 'c') page = page == 1 ? 0 : 1;
	if (k == 'h') page = page == 2 ? 0 : 2;
	if (k == OX_LEFT) shift -= 30;
	if (k == OX_RIGHT) shift += 30;
	if (k == '0') shift = 0;
	if (k >= ID && k < ID + 30) {
		if (page == 2) d.home = k - ID, page = 0;
		else d.on[k - ID] ^= 1;
		save("cities", &d, sizeof(d));
	}
}

static int barx(void) { return 200; }

static void move(int x, int y)
{
	int n = now.hour * 60 + now.min, at;

	(void)y;
	if (!drag)
		return;
	at = (x - barx()) * 1440 / MAX(W - barx() - 20, 1);
	shift = (clamp(at, 0, 1439) - n) / 15 * 15;
	redraw();
}

static void down(int x, int y)
{
	drag = !page && x > barx() && y > 52;
	move(x, y);
}

static void up(int x, int y) { (void)x; (void)y; drag = 0; }

static void every(void)
{
	int m = now.min;

	ox->clock(&now);
	if (now.min != m)
		redraw();
}

static void draw(void)
{
	int i, x, y = 56, n = 0, h, w = W - barx() - 20, day = today(), mine;
	i64 utc, here;

	x = chip('c', 14, 11, page == 1 ? "Done" : "Cities", page == 1);
	ox->format(kb, sizeof(kb), "I am in %s", c[d.home].s);
	x = chip('h', x, 11, kb, page == 2);
	if (shift) {
		ox->format(kb, sizeof(kb), "%s%d:%02d from now, back", shift < 0 ?
			   "-" : "+", absi(shift) / 60, absi(shift) % 60);
		chip('0', x, 11, kb, 1);
	}
	if (page) {
		if (page == 2)
			say(18, 52, F_TEXT, C_TEXT2, "Which is on your time?");
		for (i = 0; i < 30; i++) {
			int on = page == 2 ? i == d.home : d.on[i];

			w = (W - 28) / 4, h = MIN((H - 90) / 8, 40);
			btn(ID + i, 14 + i % 4 * w, 78 + i / 4 * h, w - 8, h - 8,
			    c[i].s, on);
		}
		return;
	}
	here = (i64)day * 1440 + now.hour * 60 + now.min;
	utc = here - c[d.home].off;
	utc = here - ahead(d.home, utc);
	utc += shift;
	for (i = 0; i < 30; i++)
		n += d.on[i] || i == d.home;
	h = clamp((H - 72) / MAX(n, 1), 34, 62);
	for (n = -1; n < 30; n++) {
		i64 t;
		int m, k, dd;

		i = n < 0 ? d.home : n;
		if (n >= 0 && (n == d.home || !d.on[n]))
			continue;
		t = utc + ahead(i, utc);
		m = (int)(t % 1440);
		dd = (int)(t / 1440) - (int)((here + shift) / 1440);
		say(18, y + h / 2 - 18, F_BOLD, n < 0 ? C_ACCT : C_TEXT, "%s",
		    c[i].s);
		say(18, y + h / 2 + 1, F_TEXT, C_TEXT2, "%s%s",
		    day_name[weekday((int)(t / 1440))], dd > 0 ? ", +1" : dd < 0
		    ? ", -1" : "");
		mid(162, y + h / 2 - 13, F_TITLE, C_TEXT, "%02d:%02d", m / 60, m
		    % 60);
		/* 24 hours of my day, in the light they have there */
		for (k = 0; k < 24; k++) {
			int th, l;
			u32 q;

			mine = (int)((here + shift) % 1440);
			th = ((m - mine + k * 60 + 30 + 2880) % 1440) / 60;
			l = th < 5 || th > 21 ? 0 : th < 8 ? (th - 4) * 64 : th >
			    17 ? (22 - th) * 52 : 256;
			q = mix(0x1d2a55, 0xffd98a, clamp(l, 0, 256));
			box(barx() + k * w / 24, y + 6, w / 24 + 1, h - 12, q);
			if (w > 420 || !(k & 1))
				mid(barx() + k * w / 24 + w / 48, y + h / 2 - 10,
				    F_TEXT, l > 120 ? 0x4a3a10 : 0xa8b4e0, "%d",
				    th);
		}
		y += h;
	}
	mine = (int)((here + shift) % 1440);
	box(barx() + mine * w / 1440 - 1, 54, 3, y - 54, C_ACC);
	disc(barx() + mine * w / 1440, 54, 6, C_ACC);
	mine = now.hour * 60 + now.min;
}

APP("World Clock", 720, 470, 540, 340, 1000, .start = start, .draw = draw,
    .act = act, .every = every, .down = down, .move = move, .up = up);
