/* Between two days. */
#include "kit.h"

static struct { int a, b, plus; } d;
static int which, part;

static void start(void)
{
	if (!load("dates", &d, sizeof(d))) {
		d.a = today();
		d.b = d.a + 100;
		d.plus = 90;
	}
}

static void change(int i, int p, int by)
{
	int *v = i ? &d.b : &d.a, y, m, dd;

	day_of(*v, &y, &m, &dd);
	if (p == 0) *v += by;
	else {
		if (p == 1) m += by;
		else y += by;
		if (m < 1) m = 12, y--;
		if (m > 12) m = 1, y++;
		y = clamp(y, 1600, 2999);
		*v = day_no(y, m, MIN(dd, month_len(y, m)));
	}
}

static void act(int k)
{
	redraw();
	if (k >= ID && k < ID + 12) {
		which = (k - ID) / 6, part = (k - ID) % 6 / 2;
		change(which, part, (k - ID) & 1 ? -1 : 1);
	}
	if (k == '\t') { if (++part > 2) part = 0, which ^= 1; }
	if (k == OX_UP) change(which, part, 1);
	if (k == OX_DOWN) change(which, part, -1);
	if (k == OX_LEFT) part = MIN(part + 1, 2);
	if (k == OX_RIGHT) part = MAX(part - 1, 0);
	if (k == 't') *(which ? &d.b : &d.a) = today();
	if (k == ID + 20) d.a = today();
	if (k == ID + 21) d.b = today();
	if (k == '+') d.plus++;
	if (k == '-') d.plus--;
	if (k == ID + 22) d.plus += 10;
	if (k == ID + 23) d.plus -= 10;
	save("dates", &d, sizeof(d));
}

static void wheel(int n) { change(which, part, n); redraw(); }

static void draw(void)
{
	int i, p, w = (W - 44) / 2, lo = MIN(d.a, d.b), hi = MAX(d.a, d.b), n =
		hi - lo, work = 0, y, m, dd, y2, m2, d2, x;

	for (i = 0; i < 2; i++) {
		int x0 = 16 + i * (w + 12), v = i ? d.b : d.a;

		rbox(x0, 14, w, 160, 16, C_FIELD);
		say(x0 + 14, 22, F_TEXT, C_TEXT2, i ? "To" : "From");
		btn(ID + 20 + i, x0 + w - 74, 18, 66, 28, "Today", 0);
		day_of(v, &y, &m, &dd);
		for (p = 0; p < 3; p++) {	/* year, month, day */
			int cx = x0 + (p == 2 ? w / 6 : p == 1 ? w / 2 : w * 5 /
				 6), hot = i == which && p == part;

			tri(cx, 58, cx - 9, 70, cx + 9, 70, hot ? C_ACC :
			    C_TEXT3);
			tri(cx, 130, cx - 9, 118, cx + 9, 118, hot ? C_ACC :
			    C_TEXT3);
			if (p == 1)
				mid(cx, 82, F_BOLD, C_TEXT, "%c%c%c",
				    month_name[m][0], month_name[m][1],
				    month_name[m][2]);
			else
				mid(cx, 80, F_TITLE, C_TEXT, "%d", p ? y : dd);
			zone(ID + i * 6 + p * 2, cx - w / 6, 48, w / 3, 46);
			zone(ID + i * 6 + p * 2 + 1, cx - w / 6, 94, w / 3, 44);
		}
		mid(x0 + w / 2, 144, F_TEXT, C_ACCT, "%s", day_name[weekday(v)]);
	}
	for (i = lo; i < hi && n < 40000; i++)
		work += weekday(i) < 5;
	mid(W / 2, 186, F_DIGITS, C_TEXT, "%d", n);
	mid(W / 2, 246, F_BOLD, C_TEXT2, n == 1 ? "day" : "days");
	day_of(lo, &y, &m, &dd);
	day_of(hi, &y2, &m2, &d2);
	i = (y2 - y) * 12 + m2 - m - (d2 < dd);
	d2 -= dd;
	if (d2 < 0)
		d2 += month_len(m2 == 1 ? y2 - 1 : y2, m2 == 1 ? 12 : m2 - 1);
	mid(W / 2, 276, F_TEXT, C_TEXT, "%d week%s and %d day%s", n / 7,
	    n / 7 == 1 ? "" : "s", n % 7, n % 7 == 1 ? "" : "s");
	mid(W / 2, 298, F_TEXT, C_TEXT, "%d year%s, %d month%s and %d day%s",
	    i / 12, i / 12 == 1 ? "" : "s", i % 12, i % 12 == 1 ? "" : "s", d2,
	    d2 == 1 ? "" : "s");
	if (n < 40000)
		mid(W / 2, 320, F_TEXT, C_TEXT, "%d days from Monday to Friday",
		    work);
	box(16, 352, W - 32, 1, C_LINE);
	day_of(d.a + d.plus, &y, &m, &dd);
	x = chip(ID + 23, 16, 364, "-10", 0);
	x = chip('-', x, 364, "-", 0);
	say(x + 4, 370, F_BOLD, C_TEXT, "%d days later", d.plus);
	x = chip('+', x + 14 + ox->text_w(kb, F_BOLD), 364, "+", 0);
	chip(ID + 22, x, 364, "+10", 0);
	mid(W / 2, 404, F_TITLE, C_TEXT, "%s, %s %d, %d", day_name[weekday(d.a +
	    d.plus)], month_name[m], dd, y);
}

APP("Dates", 480, 450, 400, 445, .start = start, .draw = draw, .act = act,
    .wheel = wheel);
