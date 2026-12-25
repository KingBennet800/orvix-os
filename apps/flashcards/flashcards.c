/* Cards, and when they are due. */
#include "kit.h"

static struct { int n; struct { char q[40], a[40]; int due; u8 box; } c[150]; } d;
static int now, at = -1, shown, page, on, top;
static char q[40], a[40];
static const u8 wait[7] = { 0, 1, 3, 7, 14, 30, 90 };

static int due(void)
{
	int i, n = 0;

	for (i = 0; i < d.n; i++)
		n += d.c[i].due <= now;
	return n;
}

static void next(void)
{
	int i, n = due(), k, was = at;

	shown = 0;
	at = -1;
	if (!n)
		return;
	do {
		k = rnd(n);
		for (i = 0; i < d.n; i++)
			if (d.c[i].due <= now && !k--)
				at = i;
	} while (at == was && n > 1);
}

static void start(void)
{
	static const char *const w[7][2] = { { "la ventana", "the window" },
		{ "el puente", "the bridge" }, { "la llave", "the key" }, {
		"el invierno", "the winter" }, { "the bread", "el pan" }, {
		"the book", "el libro" }, { "to learn",
		"aprender" } };
	int i;

	now = today();
	if (!load("cards", &d, sizeof(d))) {
		for (i = 0; i < 7; i++) {
			strlcpy(d.c[d.n].q, w[i][0], 40);
			strlcpy(d.c[d.n++].a, w[i][1], 40);
		}
	}
	next();
}

static void act(int k)
{
	redraw();
	if (k == ID) { page = 0; next(); return; }
	if (k == ID + 1) { page = 1; return; }
	if (!page) {
		if (at < 0)
			return;
		if (!shown) {
			if (k == ' ' || k == '\n' || k == ID + 2)
				shown = 1;
			return;
		}
		if (k == '1' || k == OX_LEFT)
			d.c[at].box = 0;
		else if (k == '2' || k == OX_RIGHT || k == ' ')
			d.c[at].box = (u8)MIN(d.c[at].box + 1, 6);
		else
			return;
		d.c[at].due = now + wait[d.c[at].box];
		save("cards", &d, sizeof(d));
		next();
		return;
	}
	if (k == '\t' || (k == '\n' && !on)) { on = !on; return; }
	if (k == ID + 5) { on = 0; return; }
	if (k == ID + 6) { on = 1; return; }
	if (k == OX_DOWN) { top++; return; }
	if (k == OX_UP) { top = MAX(top - 1, 0); return; }
	if ((k == '\n' || k == ID + 7) && *q && *a && d.n < 150) {
		memset(&d.c[d.n], 0, sizeof(d.c[0]));
		strlcpy(d.c[d.n].q, q, 40);
		strlcpy(d.c[d.n++].a, a, 40);
		q[0] = a[0] = 0;
		on = top = 0;
	} else if (k >= ID + 100) {
		k -= ID + 100;
		memmove(d.c + k, d.c + k + 1, sizeof(d.c[0]) * (unsigned)(d.n - k
			- 1));
		d.n--;
	} else {
		edit(on ? a : q, 40, k);
		return;
	}
	save("cards", &d, sizeof(d));
}

static void wheel(int n) { top = MAX(top - n, 0); redraw(); }

static void draw(void)
{
	int i, x, y, w = MIN(W - 60, 440), h = H - 170;

	x = chip(ID, 14, 11, "Learn", !page);
	chip(ID + 1, x, 11, "All cards", page);
	rsay(W - 18, 17, F_TEXT, C_TEXT2, "%d cards, %d due", d.n, due());
	if (page) {
		field(ID + 5, 16, 52, W / 2 - 60, q, "Question", !on);
		field(ID + 6, W / 2 - 36, 52, W / 2 - 60, a, "Answer", on);
		btn(ID + 7, W - 88, 52, 74, 34, "Add", 1);
		top = clamp(top, 0, MAX(d.n - 1, 0));
		for (i = d.n - 1 - top, y = 100; i >= 0 && y < H - 20; i--, y +=
		     27) {
			say(20, y, F_BOLD, C_TEXT, "%s", d.c[i].q);
			say(W / 2 - 32, y, F_TEXT, C_TEXT, "%s", d.c[i].a);
			for (x = 0; x < 6; x++)
				rbox(W - 96 + x * 9, y + 6, 7, 7, 3, x <
				     d.c[i].box ? 0x3fb56b : C_CHIP);
			say(W - 30, y, F_TEXT, C_TEXT3, "x");
			zone(ID + 100 + i, W - 38, y - 4, 26, 26);
		}
		return;
	}
	x = (W - w) / 2;
	if (at < 0) {
		mid(W / 2, H / 2 - 30, F_TITLE, C_TEXT, "Nothing more for today");
		mid(W / 2, H / 2 + 8, F_TEXT, C_TEXT2, "They come back when it is "
		    "time.");
		return;
	}
	rbox(x + 8, 74, w - 16, h, 18, C_LINE);
	rbox(x, 64, w, h, 18, C_FIELD);
	ring(x, 64, w, h, 18, C_LINE, 1);
	mid(W / 2, 64 + h / 2 - (shown ? 50 : 16), F_TITLE, C_TEXT, "%s",
	    d.c[at].q);
	if (shown) {
		box(W / 2 - 40, 64 + h / 2, 80, 2, C_LINE);
		mid(W / 2, 64 + h / 2 + 20, F_TITLE, C_ACCT, "%s", d.c[at].a);
		btn('1', W / 2 - 180, H - 74, 170, 42, "Not yet", 0);
		i = wait[MIN(d.c[at].box + 1, 6)];
		ox->format(kb, sizeof(kb), i == 1 ? "Knew it, tomorrow" :
			   "Knew it, in %d days", i);
		btn('2', W / 2 + 10, H - 74, 170, 42, kb, 1);
	} else {
		zone(ID + 2, x, 64, w, h);
		btn(ID + 2, W / 2 - 85, H - 74, 170, 42, "Turn it over", 1);
	}
}

APP("Flashcards", 560, 420, 440, 300, .start = start, .draw = draw,
    .act = act, .wheel = wheel);
