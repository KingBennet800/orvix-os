/* A small Logo. */
#include "kit.h"

static const char *const sample[5] = {
	"repeat 36 [repeat 6 [fd 58 rt 60 hue 2] rt 10]",
	"repeat 72 [fd 150 rt 175 hue 5]",
	"to leaf [repeat 2 [repeat 9 [fd 11 rt 10] rt 90]] "
	"repeat 12 [color 330 leaf rt 30 color 40 fd 4]",
	"repeat 120 [fd i rt 91 hue 3]",
	"to twig [fd 40 lt 25 fd 24 bk 24 rt 50 fd 24 bk 24 lt 25] "
	"repeat 8 [color 130 repeat 3 [twig] bk 120 rt 45]" };
static char text[600];
static struct { char name[12]; int at; } word[12];
static struct { short x, y, x1, y1, hue; } seg[4000];
static int words, n, x, y, a, pen, hue, wrong, shown, which, depth, steps, i_;

static int number(const char **p)		/* 256ths; i is the round */
{
	int v = 0, neg = 0;

	while (**p == ' ')
		(*p)++;
	if (**p == 'i' && ((*p)[1] == ' ' || (*p)[1] == ']' || !(*p)[1])) {
		(*p)++;
		return i_;
	}
	if (**p == '-')
		neg = 1, (*p)++;
	if (**p < '0' || **p > '9')
		wrong = 1;
	while (**p >= '0' && **p <= '9' && v < 100000)
		v = v * 10 + *(*p)++ - '0';
	return neg ? -v : v;
}

static const char *past(const char *p)		/* the bracket's end */
{
	int d = 1;

	while (*p && d) {
		d += (*p == '[') - (*p == ']');
		p++;
	}
	return p;
}

static void go(int d)
{
	int x1 = x + sn(a * 1024 / 360) / 64 * d,
	    y1 = y - cs(a * 1024 / 360) / 64 * d;

	if (pen && n < LEN(seg))
		seg[n++] = (typeof(seg[0])){ (short)(x >> 8), (short)(y >> 8),
			(short)(x1 >> 8), (short)(y1 >> 8), (short)hue };
	x = x1, y = y1;
}

static const char *run(const char *p)
{
	char w[12];
	int k, v;

	if (++depth > 30)
		wrong = 1;
	while (*p && *p != ']' && !wrong) {
		if (*p == ' ') {
			p++;
			continue;
		}
		if (++steps > 60000)
			break;
		for (k = 0; *p && *p != ' ' && *p != '[' && *p != ']'; p++)
			if (k < 11)
				w[k++] = *p;
		w[k] = 0;
		if (!strcmp(w, "fd")) go(number(&p));
		else if (!strcmp(w, "bk")) go(-number(&p));
		else if (!strcmp(w, "rt")) a = (a + number(&p)) % 360;
		else if (!strcmp(w, "lt")) a = (a + 360000 - number(&p)) % 360;
		else if (!strcmp(w, "pu")) pen = 0;
		else if (!strcmp(w, "pd")) pen = 1;
		else if (!strcmp(w, "home")) x = y = a = 0;
		else if (!strcmp(w, "color")) hue = absi(number(&p)) % 361;
		else if (!strcmp(w, "hue")) hue = (hue + 3600 + number(&p)) %
						  360;
		else if (!strcmp(w, "repeat")) {
			const char *from;
			int was = i_;

			v = number(&p);
			while (*p == ' ')
				p++;
			if (*p != '[') {
				wrong = 1;
				break;
			}
			from = p + 1;
			for (i_ = 1; i_ <= v && !wrong && steps < 60000; i_++)
				run(from);
			i_ = was;
			p = past(from);
		} else if (!strcmp(w, "to")) {
			while (*p == ' ')
				p++;
			for (k = 0; *p && *p != ' ' && *p != '['; p++)
				if (k < 11 && words < 12)
					word[words].name[k++] = *p;
			while (*p == ' ')
				p++;
			if (*p != '[' || words == 12) {
				wrong = 1;
				break;
			}
			word[words].name[k] = 0;
			word[words++].at = (int)(p + 1 - text);
			p = past(p + 1);
		} else {
			for (k = 0; k < words && strcmp(word[k].name, w); k++)
				;
			if (k == words) {
				wrong = 1;
				break;
			}
			run(text + word[k].at);
		}
	}
	depth--;
	return p;
}

static void again(void)
{
	words = n = x = y = a = wrong = shown = depth = steps = i_ = hue = 0;
	pen = 1;
	hue = 150;
	run(text);
	redraw();
}

static void start(void)
{
	strlcpy(text, sample[0], sizeof(text));
	load("words", text, sizeof(text));
	text[sizeof(text) - 1] = 0;
	again();
}

static void act(int k)
{
	if (k == ID) {
		which = (which + 1) % 5;
		strlcpy(text, sample[which], sizeof(text));
	} else if (k == ID + 1)
		text[0] = 0;
	else if (k != '\n' && !edit(text, sizeof(text), k))
		return;
	again();
	save("words", text, sizeof(text));
}

static void every(void)
{
	if (shown < n) {
		shown = MIN(shown + n / 80 + 1, n);
		redraw();
	}
}

static void draw(void)
{
	int i, cx = W / 2, cy = (H - 130) / 2, m = 100, sc;

	for (i = 0; i < n; i++)
		m = MAX(m, MAX(absi(seg[i].x1), absi(seg[i].y1)));
	sc = MIN(cx, cy) * 230 / m;
	box(0, 0, W, H - 130, 0x12201c);
	for (i = 0; i < shown; i++)
		line(cx + seg[i].x * sc / 256, cy + seg[i].y * sc / 256, cx +
		     seg[i].x1 * sc / 256, cy + seg[i].y1 * sc / 256, 2,
		     seg[i].hue == 360 ? 0xffffff : hsv(seg[i].hue, 150, 255));
	if (shown) {
		i = shown - 1;
		disc(cx + seg[i].x1 * sc / 256, cy + seg[i].y1 * sc / 256, 5,
		     0x7df08a);
	}
	rbox(12, H - 122, W - 24, 74, 10, C_FIELD);
	ring(12, H - 122, W - 24, 74, 10, wrong ? 0xe0402f : C_LINE, 1);
	{
		char t[610];

		ox->format(t, sizeof(t), "%s_", text);
		para(22, H - 116, W - 44, t, F_TEXT, C_TEXT);
	}
	chip(ID + 1, chip(ID, 12, H - 40, "Another example", 0), H - 40, "Clear",
	     0);
	rsay(W - 16, H - 34, F_TEXT, wrong ? 0xe0402f : C_TEXT2, wrong ?
	     "Not a word it knows, yet" : "%d lines", n);
}

APP("Turtle", 560, 620, 400, 400, 25, .start = start, .draw = draw,
    .act = act, .every = every);
