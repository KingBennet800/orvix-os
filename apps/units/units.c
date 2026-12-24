/* So many of these are how many of those? */
#include "orvix.h"

typedef long long ox_i64;
#define PAD 20
#define ROW 30

static const struct ox_api *ox;
/* How many of the smallest thing each is, so that whole numbers will do. */
static const struct unit { const char *name; ox_i64 is; } unit[5][8] = {
	{ { "millimetres", 10000 }, { "centimetres", 100000 },
	  { "metres", 10000000 }, { "kilometres", 10000000000LL },
	  { "inches", 254000 }, { "feet", 3048000 }, { "yards", 9144000 },
	  { "miles", 16093440000LL } },
	{ { "grams", 100000 }, { "kilograms", 100000000 },
	  { "tonnes", 100000000000LL }, { "ounces", 2834952 },
	  { "pounds", 45359237 }, { "stone", 635029318 } },
	{ { "bytes", 1 }, { "KB", 1000 }, { "MB", 1000000 },
	  { "GB", 1000000000 }, { "KiB", 1024 }, { "MiB", 1048576 },
	  { "GiB", 1073741824 } },
	{ { "pixels", 12 }, { "points", 16 }, { "picas", 192 },
	  { "rem", 192 }, { "inches", 1152 } },
	{ { "Celsius", 0 }, { "Fahrenheit", 1 }, { "Kelvin", 2 } },
};
static const char *const kind[5] = { "Length", "Weight", "Data", "Type",
				     "Heat" };
static int k, from;
static char typed[16] = "1";

static int units(void)
{
	int n = 0;

	while (n < 8 && unit[k][n].name)
		n++;
	return n;
}

/* Dividing 64 bits by 64, a bit at a time: there is no libgcc here. */
static ox_i64 divide(ox_i64 a, ox_i64 b, ox_i64 *rest)
{
	unsigned long long q = 0, r = 0, x = a < 0 ? -(unsigned long long)a
						    : (unsigned long long)a;
	int i;

	for (i = 63; i >= 0; i--) {
		r = r << 1 | (x >> i & 1);
		if (r >= (unsigned long long)b) {
			r -= (unsigned long long)b;
			q |= 1ull << i;
		}
	}
	if (rest)
		*rest = (ox_i64)r;
	return a < 0 ? -(ox_i64)q : (ox_i64)q;
}

/* What was typed, in thousandths. */
static ox_i64 value(void)
{
	ox_i64 v = 0;
	int i, places = -1, minus = typed[0] == '-';

	for (i = minus; typed[i]; i++) {
		if (typed[i] == '.')
			places = 0;
		else if (places < 3) {
			v = v * 10 + typed[i] - '0';
			places += places >= 0;
		}
	}
	for (places = places < 0 ? 0 : places; places < 3; places++)
		v *= 10;
	return minus ? -v : v;
}

static void show(char *b, int size, ox_i64 whole, ox_i64 millionths)
{
	char d[24], f[8];
	int n = 0, m = 0, i, w = 0;
	ox_i64 r;

	do {
		whole = divide(whole, 10, &r);
		d[n++] = (char)('0' + (int)r);
		if (whole && n % 4 == 3)
			d[n++] = ',';
	} while (whole && n < 22);
	while (n && w < size - 9)
		b[w++] = d[--n];
	for (i = 5; i >= 0; i--) {
		millionths = divide(millionths, 10, &r);
		f[i] = (char)('0' + (int)r);
	}
	for (m = 6; m && f[m - 1] == '0'; m--)
		;
	if (m)
		b[w++] = '.';
	for (i = 0; i < m; i++)
		b[w++] = f[i];
	b[w] = 0;
}

static void answer(int to, char *b, int size)
{
	ox_i64 v = value(), whole, rest, part, div;
	int minus = v < 0;

	if (k == 4) {
		/* hundredths of a thousandth, by way of Celsius */
		ox_i64 c = v * 100;

		if (from == 1)
			c = divide((c - 3200000) * 5, 9, 0);
		else if (from == 2)
			c -= 27315000;
		if (to == 1)
			c = divide(c * 9, 5, 0) + 3200000;
		else if (to == 2)
			c += 27315000;
		minus = c < 0;
		whole = divide(minus ? -c : c, 100000, &rest);
		part = divide(rest + 500, 1000, 0) * 10000;	/* two places */
		if (part >= 1000000) {
			part = 0;
			whole++;
		}
	} else {
		if (minus)
			v = -v;
		/* v * from / to, without going over 64 bits. */
		div = unit[k][to].is;
		whole = divide(v, 1000, &rest);
		if (whole && unit[k][from].is >
		    divide(9000000000000000000LL, whole, 0)) {
			ox->format(b, size, "a great many");
			return;
		}
		part = divide(rest * unit[k][from].is, 1000, 0);
		whole = divide(whole * unit[k][from].is + part, div, &rest);
		while (div > 1000000000000LL) {
			div >>= 1;
			rest >>= 1;
		}
		part = divide(rest * 1000000, div, 0);
	}
	if (minus && (whole || part)) {
		*b++ = '-';
		size--;
	}
	show(b, size, whole, part);
}

static void draw(void)
{
	int w, h, i, n = units(), x;
	char b[40];

	ox->size(&w, &h);
	x = (w - PAD * 2 + 6) / 5;
	for (i = 0; i < 5; i++)
		ox->button(PAD + i * x, 18, x - 6, 30, kind[i], i == k ?
			   OX_BTN_PRIMARY : OX_BTN_NORMAL, 1);
	ox->round(PAD, 62, w - PAD * 2, 54, 12, ox->color(OX_FIELD), 255);
	ox->frame(PAD, 62, w - PAD * 2, 54, 12, ox->color(OX_ACCENT), 1);
	ox->text(PAD + 16, 76, typed, OX_FONT_TITLE, ox->color(OX_TEXT));
	i = PAD + 18 + ox->text_w(typed, OX_FONT_TITLE);
	ox->fill(i, 77, 2, 25, ox->color(OX_ACCENT));
	ox->text(w - PAD - 16 - ox->text_w(unit[k][from].name, OX_FONT), 80,
		 unit[k][from].name, OX_FONT, ox->color(OX_TEXT_2));
	for (i = 0; i < n; i++) {
		int y = 128 + i * ROW;

		if (i == from)
			ox->round(PAD - 6, y, w - PAD * 2 + 12, ROW - 2, 8,
				  ox->color(OX_CHIP), 255);
		ox->text(PAD + 6, y + 5, unit[k][i].name, i == from ?
			 OX_FONT_BOLD : OX_FONT, ox->color(i == from ? OX_TEXT :
							   OX_TEXT_2));
		answer(i, b, sizeof(b));
		ox->text(w - PAD - 6 - ox->text_w(b, OX_FONT_BOLD), y + 5, b,
			 OX_FONT_BOLD, ox->color(OX_TEXT));
	}
}

static void turn_to(int what)
{
	k = what;
	from = 0;
	ox->redraw();
}

static void key(int c)
{
	int n = (int)strlen(typed), i, dot = 0;

	for (i = 0; i < n; i++)
		dot |= typed[i] == '.';
	if (c >= '0' && c <= '9' && n < 10) {
		if (n == 1 && typed[0] == '0')
			n = 0;
		typed[n] = (char)c;
		typed[n + 1] = 0;
	} else if (c == '.' && !dot && n < 9) {
		typed[n] = '.';
		typed[n + 1] = 0;
	} else if (c == '-' && k == 4) {
		if (typed[0] == '-') {
			for (i = 0; i < n; i++)
				typed[i] = typed[i + 1];
		} else if (n < 10) {
			for (i = n; i >= 0; i--)
				typed[i + 1] = typed[i];
			typed[0] = '-';
		}
	} else if (c == '\b') {
		typed[n > 1 ? n - 1 : 0] = n > 1 ? 0 : '0';
		if (typed[0] == '-' && !typed[1])
			typed[0] = '0';
	} else if (c == 27) {
		typed[0] = '0';
		typed[1] = 0;
	} else if (c == OX_UP || c == OX_DOWN) {
		i = units();
		from = (from + (c == OX_UP ? i - 1 : 1)) % i;
	} else if (c == '\t' || c == OX_RIGHT) {
		turn_to((k + 1) % 5);
	} else if (c == OX_LEFT) {
		turn_to((k + 4) % 5);
	} else {
		return;
	}
	if (k != 4 && typed[0] == '-')
		typed[0] = '0';
	ox->redraw();
}

static void click(int x, int y, int down, int twice)
{
	int w, h, i;

	(void)twice;
	if (!down)
		return;
	ox->size(&w, &h);
	if (y >= 18 && y < 48) {
		i = (x - PAD) / ((w - PAD * 2 + 6) / 5);
		if (x >= PAD && i < 5)
			turn_to(i);
	} else if (y >= 128 && (y - 128) / ROW < units()) {
		from = (y - 128) / ROW;
		ox->redraw();
	}
}

void ox_main(const struct ox_api *api)
{
	static const struct ox_app app = {
		.title = "Units", .w = 440, .h = 390, .min_w = 380,
		.min_h = 380, .draw = draw, .key = key, .click = click,
	};

	ox = api;
	ox->open(&app);
}
