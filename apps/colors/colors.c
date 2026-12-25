/* Two colors, how they look together, and whether they can be read. */
#include "orvix.h"

#define PAD   20
#define SLIDE 208			/* how long a slider is */
#define KEPT  8

static const struct ox_api *ox;

static struct color { int h, s, l; } pair[2] = { { 14, 78, 42 },
						 { 48, 40, 97 } };
static int which, held = -1, nkept, said_at;
static struct { ox_u32 ink, ground; } kept[KEPT];
static char typed[8];

/* 255 parts of light for each value a screen can show: 4096ths. */
static int light(int c)
{
	/* ((c/255 + .055) / 1.055) ^ 2.4, every fifteenth, and a straight
	 * line in between. */
	static const short at[18] = { 0, 20, 53, 107, 184, 286, 415, 573,
		761, 981, 1234, 1521, 1843, 2202, 2598, 3034, 3510, 4096 };
	int i = c / 15, r = c % 15;

	return i >= 17 ? 4096 : at[i] + (at[i + 1] - at[i]) * r / 15;
}

static int bright(ox_u32 c)
{
	return (light(c >> 16 & 255) * 2126 + light(c >> 8 & 255) * 7152 +
		light(c & 255) * 722) / 10000;
}

/* Hundredths: 2100 is black on white. */
static int contrast(ox_u32 a, ox_u32 b)
{
	int x = bright(a), y = bright(b), t;

	if (x < y) {
		t = x;
		x = y;
		y = t;
	}
	return (x + 205) * 100 / (y + 205);
}

static int part(int p, int q, int t)
{
	if (t < 0)
		t += 360;
	if (t >= 360)
		t -= 360;
	if (t < 60)
		return p + (q - p) * t / 60;
	if (t < 180)
		return q;
	if (t < 240)
		return p + (q - p) * (240 - t) / 60;
	return p;
}

static ox_u32 rgb(const struct color *c)
{
	int l = c->l * 100, s = c->s;			/* 10000ths */
	int q = l < 5000 ? l * (100 + s) / 100 : l + s * 100 - l * s / 100;
	int p = 2 * l - q;
	int r = (part(p, q, c->h + 120) * 255 + 5000) / 10000;
	int g = (part(p, q, c->h) * 255 + 5000) / 10000;
	int b = (part(p, q, c->h - 120) * 255 + 5000) / 10000;

	return (ox_u32)(r << 16 | g << 8 | b);
}

static void from_rgb(ox_u32 v, struct color *c)
{
	int r = v >> 16 & 255, g = v >> 8 & 255, b = v & 255;
	int hi = r > g ? r : g, lo = r < g ? r : g, d, sum;

	hi = b > hi ? b : hi;
	lo = b < lo ? b : lo;
	d = hi - lo;
	sum = hi + lo;
	c->l = (sum * 100 + 255) / 510;
	if (!d) {
		c->s = 0;
		return;
	}
	c->s = d * 100 / (sum > 255 ? 510 - sum : sum);
	c->h = hi == r ? (g - b) * 60 / d : hi == g ? 120 + (b - r) * 60 / d
						    : 240 + (r - g) * 60 / d;
	if (c->h < 0)
		c->h += 360;
}

static void save(void)
{
	char b[256];
	int i, n = 0;

	for (i = 0; i < nkept; i++)
		n += ox->format(b + n, (int)sizeof(b) - n, "#%06x on #%06x\n",
				kept[i].ink, kept[i].ground);
	ox->write("colors.txt", b, n);
}

static int digit(int c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ?
	       c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static ox_u32 hex(const char *s)
{
	ox_u32 v = 0;
	int i;

	for (i = 0; i < 6 && digit(s[i]) >= 0; i++)
		v = v << 4 | (ox_u32)digit(s[i]);
	return v;
}

static void load(void)
{
	char b[257];
	int n = ox->read("colors.txt", b, 256), i;

	b[n < 0 ? 0 : n] = 0;
	for (i = 0; i + 18 <= n && nkept < KEPT; i++)
		if (b[i] == '#' && b[i + 7] == ' ') {
			kept[nkept].ink = hex(b + i + 1);
			kept[nkept++].ground = hex(b + i + 12);
			i += 18;
		}
}

/* ---- where things are ---- */
static int left(void)
{
	int w, h;

	ox->size(&w, &h);
	return w - PAD - SLIDE - 34;
}

#define TAB_Y 20
#define ROW_Y(i) (132 + (i) * 44)

static int *value(int i)
{
	struct color *c = &pair[which];

	return i == 0 ? &c->h : i == 1 ? &c->s : &c->l;
}

static int most(int i) { return i ? 100 : 359; }

static void verdict(int x, int y, const char *what, int good)
{
	ox->round(x, y, 14, 14, 7, good ? 0x2e9e5b : 0xc83c3c, 255);
	if (good) {
		ox->line(x + 4, y + 7, x + 6, y + 9, 2, 0xffffff);
		ox->line(x + 6, y + 9, x + 10, y + 4, 2, 0xffffff);
	} else {
		ox->line(x + 4, y + 7, x + 10, y + 7, 2, 0xffffff);
	}
	ox->text(x + 21, y - 3, what, OX_FONT, ox->color(OX_TEXT_2));
}

static void draw(void)
{
	static const char *const tab[2] = { "Words", "Behind" };
	static const char *const name[3] = { "Hue", "Saturation", "Lightness" };
	int w, h, x = left(), i, k, c, cw = x - PAD * 2;
	ox_u32 ink = rgb(&pair[0]), ground = rgb(&pair[1]), me;
	char b[64];

	ox->size(&w, &h);
	c = contrast(ink, ground);

	/* the two together */
	ox->round(PAD, PAD, cw, h - PAD * 2 - 78, 14, ground, 255);
	ox->frame(PAD, PAD, cw, h - PAD * 2 - 78, 14, ox->color(OX_LINE), 1);
	ox->text(PAD + 22, PAD + 18, "The quick brown fox", OX_FONT_TITLE, ink);
	ox->text(PAD + 22, PAD + 54, "jumps over the lazy dog, and", OX_FONT,
		 ink);
	ox->text(PAD + 22, PAD + 73, "everyone can read about it.", OX_FONT,
		 ink);
	ox->round(PAD + 22, PAD + 108, 92, 30, 15, ink, 255);
	ox->text(PAD + 22 + (92 - ox->text_w("Button", OX_FONT)) / 2,
		 PAD + 113, "Button", OX_FONT, ground);
	ox->frame(PAD + 124, PAD + 108, 92, 30, 15, ink, 2);
	ox->text(PAD + 124 + (92 - ox->text_w("Outline", OX_FONT)) / 2,
		 PAD + 113, "Outline", OX_FONT, ink);

	ox->format(b, sizeof(b), "%d.%02d : 1", c / 100, c % 100);
	ox->text(PAD + 22, h - PAD - 78 - 104, b, OX_FONT_TITLE, ink);
	ox->text(PAD + 22, h - PAD - 78 - 74, c >= 700 ? "Easy to read" :
		 c >= 450 ? "Good for anything" : c >= 300 ?
		 "Only for large words" : "Too close together", OX_FONT, ink);

	verdict(PAD + 2, h - 84, "AA", c >= 450);
	verdict(PAD + 72, h - 84, "AA large", c >= 300);
	verdict(PAD + 180, h - 84, "AAA", c >= 700);

	/* kept pairs */
	for (i = 0; i < KEPT; i++) {
		int kx = PAD + i * 34;

		if (i < nkept) {
			ox->round(kx, h - 50, 28, 28, 9, kept[i].ground, 255);
			ox->frame(kx, h - 50, 28, 28, 9, ox->color(OX_LINE), 1);
			ox->circle(kx + 14, h - 36, 7, kept[i].ink);
		} else {
			ox->frame(kx, h - 50, 28, 28, 9, ox->color(OX_CHIP), 1);
		}
	}

	/* which of them, and how it is made up */
	ox->round(x, TAB_Y, SLIDE + 34, 30, 9, ox->color(OX_CHIP), 255);
	for (i = 0; i < 2; i++) {
		int tx = x + i * (SLIDE + 34) / 2, tw = (SLIDE + 34) / 2;

		if (i == which)
			ox->round(tx + 2, TAB_Y + 2, tw - 4, 26, 7,
				  ox->color(OX_WINDOW), 255);
		ox->text(tx + (tw - ox->text_w(tab[i], OX_FONT)) / 2,
			 TAB_Y + 5, tab[i], i == which ? OX_FONT_BOLD : OX_FONT,
			 ox->color(i == which ? OX_TEXT : OX_TEXT_2));
	}
	me = rgb(&pair[which]);
	ox->round(x, 66, 40, 40, 11, me, 255);
	ox->frame(x, 66, 40, 40, 11, ox->color(OX_LINE), 1);
	if (typed[0])
		ox->format(b, sizeof(b), "#%s_", typed);
	else
		ox->format(b, sizeof(b), "#%06x", me);
	ox->text(x + 52, 66, b, OX_FONT_MONO, ox->color(OX_TEXT));
	ox->format(b, sizeof(b), "rgb %d %d %d", me >> 16, me >> 8 & 255,
		   me & 255);
	ox->text(x + 52, 86, b, OX_FONT, ox->color(OX_TEXT_2));

	for (i = 0; i < 3; i++) {
		int y = ROW_Y(i), v = *value(i);
		struct color t = pair[which];

		ox->text(x, y - 6, name[i], OX_FONT, ox->color(OX_TEXT_2));
		ox->format(b, sizeof(b), i ? "%d%%" : "%d", v);
		ox->text(x + SLIDE + 34 - ox->text_w(b, OX_FONT), y - 6, b,
			 OX_FONT, ox->color(OX_TEXT));
		for (k = 0; k < 60; k++) {
			*(i == 0 ? &t.h : i == 1 ? &t.s : &t.l) =
				most(i) * k / 59;
			ox->fill(x + (SLIDE + 34) * k / 60, y + 18,
				 (SLIDE + 34) * (k + 1) / 60 -
				 (SLIDE + 34) * k / 60, 8, rgb(&t));
		}
		k = x + (SLIDE + 34) * v / most(i);
		ox->circle(k, y + 22, 9, 0xffffff);
		ox->circle(k, y + 22, 6, me);
	}

	ox->button(x, h - 52, 74, 32, "Swap", OX_BTN_NORMAL, 1);
	ox->button(x + 82, h - 52, 74, 32, "Fix", OX_BTN_NORMAL, c < 450);
	ox->button(x + 164, h - 52, 78, 32, said_at ? "Kept" : "Keep",
		   OX_BTN_PRIMARY, 1);
}

static void slide(int x)
{
	int v = (x - left()) * most(held) / (SLIDE + 34);

	*value(held) = v < 0 ? 0 : v > most(held) ? most(held) : v;
	typed[0] = 0;
	ox->redraw();
}

static void swap(void)
{
	struct color t = pair[0];

	pair[0] = pair[1];
	pair[1] = t;
}

/* The words darker or lighter, whichever the other one is further from,
 * until they can be read. */
static void fix(void)
{
	int dark = bright(rgb(&pair[1])) > 730, i;

	for (i = 0; i < 100 && contrast(rgb(&pair[0]), rgb(&pair[1])) < 450;
	     i++)
		pair[0].l += dark ? pair[0].l > 0 ? -1 : 0
				  : pair[0].l < 100 ? 1 : 0;
}

static void keep(void)
{
	int i;

	for (i = KEPT - 1; i > 0; i--)
		kept[i] = kept[i - 1];
	kept[0].ink = rgb(&pair[0]);
	kept[0].ground = rgb(&pair[1]);
	if (nkept < KEPT)
		nkept++;
	save();
	said_at = 1;
	ox->tick_every(900);
}

static void tick(void)
{
	said_at = 0;
	ox->tick_every(0);
	ox->redraw();
}

static void click(int x, int y, int down, int twice)
{
	int l = left(), w, h, i;

	(void)twice;
	held = -1;
	if (!down)
		return;
	ox->size(&w, &h);
	ox->redraw();
	if (y >= h - 52 && y < h - 20) {
		if (x >= l && x < l + 74)
			swap();
		else if (x >= l + 82 && x < l + 156)
			fix();
		else if (x >= l + 164 && x < l + 242)
			keep();
		else if (x >= PAD && (x - PAD) / 34 < nkept) {
			i = (x - PAD) / 34;
			from_rgb(kept[i].ink, &pair[0]);
			from_rgb(kept[i].ground, &pair[1]);
		}
		return;
	}
	if (x < l - 8)
		return;
	if (y >= TAB_Y && y < TAB_Y + 30)
		which = x >= l + (SLIDE + 34) / 2;
	for (i = 0; i < 3; i++)
		if (y >= ROW_Y(i) + 8 && y < ROW_Y(i) + 36) {
			held = i;
			slide(x);
		}
}

static void drag(int x, int y)
{
	(void)y;
	if (held >= 0)
		slide(x);
}

/* A color can be typed, as it is written on the web. */
static void key(int k)
{
	unsigned n = strlen(typed);

	if (k == '\t') {
		which = !which;
	} else if (k == '\b' && n) {
		typed[n - 1] = 0;
	} else if (k == 'x') {
		swap();
	} else if (k == 'k') {
		keep();
	} else if (k > ' ' && k < 127 && digit(k) >= 0 && n < 6) {
		typed[n] = (char)k;
		typed[n + 1] = 0;
		if (n == 5) {
			from_rgb(hex(typed), &pair[which]);
			typed[0] = 0;
		}
	} else if (k == 27) {
		typed[0] = 0;
	} else {
		return;
	}
	ox->redraw();
}

void ox_main(const struct ox_api *api)
{
	static const struct ox_app app = {
		.title = "Colors", .w = 600, .h = 380, .min_w = 560,
		.min_h = 350, .draw = draw, .key = key, .click = click,
		.drag = drag, .tick = tick,
	};

	ox = api;
	load();
	ox->open(&app);
}
