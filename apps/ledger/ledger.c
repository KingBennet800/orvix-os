/* A household book. */
#include "kit.h"

struct entry { int day, cents; char what[24]; };
static struct { int n; struct entry e[300]; } d;
static char text[48];
static int top, month, year;

static void start(void)
{
	int dd;

	load("book", &d, sizeof(d));
	day_of(today(), &year, &month, &dd);
}

static int in_month(int i)
{
	int y, m, dd;

	day_of(d.e[i].day, &y, &m, &dd);
	return y == year && m == month;
}

static void add(void)
{
	struct entry e = { today(), 0, "" };
	const char *p = text;
	int n = 0, seen = 0, plus = 0;

	while (*p) {				/* a number, and the rest */
		if (!seen && ((*p >= '0' && *p <= '9') || ((*p == '+' || *p ==
		    '-' || *p == '.' || *p == '$') && p[1] >= '0' && p[1] <=
		    '9'))) {
			plus = *p == '+';
			if (*p == '+' || *p == '-' || *p == '$')
				p++;
			e.cents = (int)((fread(p, &p) * 100 + FX(1) / 2) >> 24);
			seen = 1;
			continue;
		}
		if (n < 23 && (n || *p != ' '))
			e.what[n++] = *p;
		p++;
	}
	while (n && e.what[n - 1] == ' ')
		n--;
	e.what[n] = 0;
	if (!seen || !e.cents) {
		ox->notice("It needs a number, as in: lunch 12.50");
		return;
	}
	if (!plus)
		e.cents = -e.cents;
	if (!n)
		strlcpy(e.what, plus ? "Income" : "Something", 24);
	if (d.n == 300)
		memmove(d.e, d.e + 1, sizeof(d.e[0]) * (unsigned)--d.n);
	d.e[d.n++] = e;
	text[0] = 0;
	top = 0;
	save("book", &d, sizeof(d));
}

static void table(void)
{
	static char t[300 * 48];
	int i, n = 0, y, m, dd;

	strlcpy(t, "date,what,amount\n", sizeof(t));
	n = (int)strlen(t);
	for (i = 0; i < d.n; i++) {
		int c = absi(d.e[i].cents);

		day_of(d.e[i].day, &y, &m, &dd);
		ox->format(t + n, 60, "%d-%02d-%02d,\"%s\",%s%d.%02d\n", y, m, dd,
			   d.e[i].what, d.e[i].cents < 0 ? "-" : "", c / 100, c %
			   100);
		n += (int)strlen(t + n);
	}
	ox->notice(ox->write("ledger.csv", t, n) == n ?
		   "It is in Files, Apps, Ledger: ledger.csv" :
		   "There is no room for it.");
}

static void act(int k)
{
	int i;

	redraw();
	if (k == '\n' || k == ID)
		add();
	else if (k == ID + 1) {
		if (--month < 1) month = 12, year--;
	} else if (k == ID + 2) {
		if (++month > 12) month = 1, year++;
	} else if (k == ID + 3)
		table();
	else if (k == OX_DOWN)
		top++;
	else if (k == OX_UP)
		top = MAX(top - 1, 0);
	else if (k >= ID + 400) {
		i = k - ID - 400;
		if (i < d.n) {
			memmove(d.e + i, d.e + i + 1, sizeof(d.e[0]) *
				(unsigned)(d.n - i - 1));
			d.n--;
			save("book", &d, sizeof(d));
		}
	} else
		edit(text, sizeof(text), k);
}

static void wheel(int n) { top = MAX(top - n, 0); redraw(); }

static void draw(void)
{
	i64 in = 0, out = 0, all = 0;
	int i, k, y, n = 0, skip = top, w = W * 3 / 5, x;
	struct { const char *what; int c; } big[7];

	memset(big, 0, sizeof(big));
	for (i = 0; i < d.n; i++) {
		int c = d.e[i].cents;

		all += c;
		if (!in_month(i))
			continue;
		if (c > 0) {
			in += c;
			continue;
		}
		out -= c;
		for (k = 0; k < 7 && big[k].what && strcmp(big[k].what,
		     d.e[i].what); k++)
			;
		if (k < 7)
			big[k].what = d.e[i].what, big[k].c -= c;
	}
	x = chip(ID + 1, 14, 11, "<", 0);
	say(x + 4, 15, F_BOLD, C_TEXT, "%s %d", month_name[month], year);
	x = chip(ID + 2, x + 14 + ox->text_w(kb, F_BOLD), 11, ">", 0);
	chip(ID + 3, W - 128, 11, "Save as table", 0);
	field(0, 14, 52, w - 100, text, "lunch 12.50, or +2000 salary", 1);
	btn(ID, w - 78, 52, 64, 34, "Add", 1);
	for (i = d.n - 1, y = 100; i >= 0 && y < H - 20; i--) {
		int yy, m, dd, c = d.e[i].cents;

		if (!in_month(i))
			continue;
		n++;
		if (skip-- > 0)
			continue;
		day_of(d.e[i].day, &yy, &m, &dd);
		say(18, y, F_TEXT, C_TEXT3, "%d", dd);
		say(50, y, F_TEXT, C_TEXT, "%s", d.e[i].what);
		rsay(w - 50, y, F_BOLD, c > 0 ? 0x2f9a4a : C_TEXT, "%s%s",
		     c > 0 ? "+" : "", money(c));
		say(w - 34, y, F_TEXT, C_TEXT3, "x");
		zone(ID + 400 + i, w - 42, y - 4, 24, 26);
		y += 27;
	}
	if (top >= n)
		top = MAX(n - 1, 0);
	if (!n)
		say(18, 104, F_TEXT, C_TEXT3, "Nothing in this month yet.");
	x = w + 10;
	box(w, 52, 1, H - 70, C_LINE);
	say(x + 6, 56, F_TEXT, C_TEXT2, "In");
	rsay(W - 18, 56, F_BOLD, 0x2f9a4a, "%s", money(in));
	say(x + 6, 80, F_TEXT, C_TEXT2, "Out");
	rsay(W - 18, 80, F_BOLD, C_TEXT, "%s", money(out));
	say(x + 6, 104, F_TEXT, C_TEXT2, "Left, of all time");
	rsay(W - 18, 104, F_BOLD, all < 0 ? 0xe0402f : C_TEXT, "%s", money(all));
	for (k = 0, y = 144; k < 7 && y < H - 34; k++, y += 40) {
		int top_ = 0, q;

		for (q = 1; q < 7; q++)
			if (big[q].c > big[top_].c)
				top_ = q;
		if (!big[top_].c)
			break;
		say(x + 6, y, F_TEXT, C_TEXT, "%s", big[top_].what);
		rsay(W - 18, y, F_TEXT, C_TEXT2, "%s", money(big[top_].c));
		rbox(x + 6, y + 21, W - x - 24, 6, 3, C_CHIP);
		rbox(x + 6, y + 21, MAX((int)((W - x - 24) * (i64)big[top_].c /
		     MAX(out, 1)), 6), 6, 3, hsv(20 + k * 45, 170, 220));
		big[top_].c = 0;
	}
}

APP("Ledger", 700, 460, 560, 320, .start = start, .draw = draw, .act = act,
    .wheel = wheel);
