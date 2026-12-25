/* A loan. */
#include "kit.h"

static struct { char t[3][12]; } d = { { "250000", "4.5", "25" } };
static int on, year;
static const char *const name[3] = { "Loan", "Interest, %", "Years" };

static void start(void) { load("loan", &d, sizeof(d)); }

static void act(int k)
{
	redraw();
	if (k >= ID && k < ID + 3) on = k - ID;
	else if (k == '\t' || k == '\n') on = (on + 1) % 3;
	else if (k == OX_LEFT) year = MAX(year - 1, 0);
	else if (k == OX_RIGHT) year++;
	else if ((k >= '0' && k <= '9') || k == '.' || k == '\b')
		edit(d.t[on], on ? 6 : 10, k);
	save("loan", &d, sizeof(d));
}

static int gx0, gw, years;

static void move(int x, int y)
{
	if (y > 190 && years)
		year = clamp((x - gx0) * years / MAX(gw, 1), 0, years - 1),
		redraw();
}

static void draw(void)
{
	i64 sum = (fread(d.t[0], 0) * 100) >> 24, pay, left, paid = 0, cost = 0;
	fx rate = fread(d.t[1], 0) / 1200, up;
	int i, m, n, w = (W - 48) / 3, top = 206, h = H - top - 60, x;
	i64 yi = 0, yp = 0, yl = 0;

	years = clamp((int)(fread(d.t[2], 0) >> 24), 1, 50);
	n = years * 12;
	year = clamp(year, 0, years - 1);
	for (i = 0; i < 3; i++) {
		say(18 + i * (w + 6), 12, F_TEXT, C_TEXT2, "%s", name[i]);
		field(ID + i, 16 + i * (w + 6), 34, w, d.t[i], "0", on == i);
	}
	/* p = s * r / (1 - (1 + r) ^ -n) */
	if (rate > 0) {
		for (up = FX(1), i = 0; i < n; i++)
			up = fdiv(up, FX(1) + rate);
		pay = fmul(sum, fdiv(rate, MAX(FX(1) - up, 1)));
	} else {
		pay = sum / n;
	}
	rbox(16, 82, W - 32, 72, 14, C_FILL);
	mid(W / 2, 88, F_TEXT, 0xffffff, "Every month");
	mid(W / 2, 112, F_TITLE, 0xffffff, "%s", money(pay));
	gx0 = 18, gw = W - 36;
	left = sum;
	for (i = 0; i < years; i++) {
		i64 a = 0, b = 0;
		int x0 = gx0 + i * gw / years, x1 = gx0 + (i + 1) * gw / years,
		    ha, hb;

		for (m = 0; m < 12; m++) {
			i64 z = fmul(left, rate), t = MIN(pay - z, left);

			a += z, b += t, left -= t;
		}
		cost += a, paid += b;
		ha = pay ? (int)(a * h / (pay * 12)) : 0;
		hb = pay ? (int)(b * h / (pay * 12)) : 0;
		box(x0, top + h - ha, MAX(x1 - x0 - 1, 1), ha, i == year ?
		    0xf08a3a : 0xf0b88a);
		box(x0, top + h - ha - hb, MAX(x1 - x0 - 1, 1), hb, i == year ?
		    0x3a7ae0 : 0x9ab8ea);
		if (i == year)
			yi = a, yp = b, yl = left;
	}
	say(18, 164, F_TEXT, C_TEXT, "In the end: %s", money(sum + cost));
	rsay(W - 18, 164, F_TEXT, 0xd9702a, "%s of it is interest", money(cost));
	x = H - 50;
	say(18, x, F_BOLD, C_TEXT, "Year %d", year + 1);
	say(100, x, F_TEXT, 0xd9702a, "Interest %s", money(yi));
	rsay(W - 18, x, F_TEXT, 0x3a7ae0, "Paid off %s", money(yp));
	say(18, x + 22, F_TEXT, C_TEXT2, "Still to pay: %s", money(yl));
	(void)paid;
}

APP("Loan", 520, 480, 400, 400, .start = start, .draw = draw, .act = act,
    .down = move, .move = move);
