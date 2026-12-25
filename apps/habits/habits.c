/* Habits. */
#include "kit.h"

#define DAYS 14
static struct { struct { char name[24]; int from; u32 bits[12]; } h[8]; } d;
static int now, sel = -1;

/* A year of days, counted from `from`. */
static int done(int i, int day)
{
	int n = day - d.h[i].from;

	return n >= 0 && n < 384 && d.h[i].bits[n / 32] >> n % 32 & 1;
}

static void flip(int i, int day)
{
	int n = day - d.h[i].from;

	while (n >= 384) {			/* the oldest month goes */
		memmove(d.h[i].bits, d.h[i].bits + 1, 44);
		d.h[i].bits[11] = 0;
		d.h[i].from += 32;
		n -= 32;
	}
	if (n >= 0)
		d.h[i].bits[n / 32] ^= 1u << n % 32;
	save("habits", &d, sizeof(d));
}

static void start(void)
{
	static const char *const first[3] = { "Drink water", "Go outside",
					      "Read ten pages" };
	int i;

	now = today();
	if (load("habits", &d, sizeof(d)))
		return;
	for (i = 0; i < 3; i++) {
		strlcpy(d.h[i].name, first[i], 24);
		d.h[i].from = now - 40;
	}
}

static int row(int i)				/* days in a row */
{
	int n = 0, day = done(i, now) ? now : now - 1;

	while (done(i, day - n))
		n++;
	return n;
}

static void act(int k)
{
	int i;

	redraw();
	if (k >= ID && k < ID + 8 * DAYS) {
		i = (k - ID) / DAYS;
		flip(i, now - DAYS + 1 + (k - ID) % DAYS);
		if (done(i, now) && (k - ID) % DAYS == DAYS - 1)
			ox->beep(780, 60);
		sel = -1;
		return;
	}
	if (k >= ID + 200 && k < ID + 208) {
		sel = sel == k - ID - 200 ? -1 : k - ID - 200;
		if (sel >= 0 && !d.h[sel].from)
			d.h[sel].from = now - 40;
		return;
	}
	if (sel < 0)
		return;
	if (k == '\n')
		sel = -1;
	else
		edit(d.h[sel].name, 24, k);
	save("habits", &d, sizeof(d));
}

static void every(void)
{
	if (today() != now)
		now = today(), redraw();
}

static void draw(void)
{
	int i, k, s = MIN((W - 260) / DAYS, 40), x0 = 190, y, n = 0, all = 0;

	say(18, 14, F_TITLE, C_TEXT, "Today");
	for (k = 0; k < DAYS; k++) {
		int y_, m, dd;

		day_of(now - DAYS + 1 + k, &y_, &m, &dd);
		mid(x0 + k * s + s / 2, 36, F_TEXT, k == DAYS - 1 ? C_ACCT :
		    C_TEXT3, "%d", dd);
		mid(x0 + k * s + s / 2, 16, F_TEXT, k == DAYS - 1 ? C_ACCT :
		    C_TEXT3, "%c", day_name[weekday(now - DAYS + 1 + k)][0]);
	}
	for (i = 0; i < 8; i++) {
		y = 64 + i * (s + 8);
		if (!d.h[i].name[0] && sel != i) {
			if (i && !d.h[i - 1].name[0])
				break;
			btn(ID + 200 + i, 14, y, 120, 32, "+ Another", 0);
			break;
		}
		if (sel == i)
			field(ID + 200 + i, 12, y - 2, 172, d.h[i].name,
			      "What?", 1);
		else {
			say(18, y + s / 2 - 10, F_BOLD, C_TEXT, "%s",
			    d.h[i].name);
			zone(ID + 200 + i, 10, y, 174, s);
		}
		for (k = 0; k < DAYS; k++) {
			int on = done(i, now - DAYS + 1 + k);

			rbox(x0 + k * s + 2, y + 2, s - 4, s - 4, 7, on ?
			     k == DAYS - 1 ? C_FILL : mix(C_BACK, C_FILL, 170) :
			     C_CHIP);
			if (k == DAYS - 1)
				ring(x0 + k * s, y, s, s, 9, C_ACC, 2);
			zone(ID + i * DAYS + k, x0 + k * s, y, s, s);
		}
		mid(x0 + DAYS * s + 34, y + s / 2 - 13, F_TITLE, row(i) > 6 ?
		    C_ACCT : C_TEXT, "%d", row(i));
		all++, n += done(i, now);
	}
	mid(W / 2, H - 30, F_TEXT, C_TEXT2, n == all && all ?
	    "All done for today" : "%d of %d today", n, all);
}

APP("Habits", 640, 440, 520, 320, 5000, .start = start, .draw = draw,
    .act = act, .every = every);
