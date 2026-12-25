/* Passwords. Nothing here is written down. */
#include "kit.h"
#include "../words.h"

static int kind = 1, len[2] = { 16, 5 }, big = 1, num = 1, sign = 1, plain = 1;
static char out[120];
static int bits100;

/* Even over n, from the machine's own chance. */
static int pick(int n)
{
	u32 v, most = 0xffffffffu - 0xffffffffu % (u32)n;

	do
		v = ox->random();
	while (v >= most);
	return (int)(v % (u32)n);
}

static int log2_100(int n)
{
	return (int)(fdiv(fln(FX(n)), fln(FX(2))) * 100 >> 24);
}

static void make(void)
{
	char set[100];
	int i, k, n = 0;

	(void)longer;
	if (kind) {
		out[0] = 0;
		for (i = 0; i < len[1]; i++) {
			char w[6];

			memcpy(w, five + pick((int)sizeof(five) / 5) * 5, 5);
			w[5] = 0;
			if (big)
				w[0] -= 32;
			if (i)
				strlcat(out, "-", sizeof(out));
			strlcat(out, w, sizeof(out));
		}
		bits100 = len[1] * log2_100((int)sizeof(five) / 5);
		if (num) {
			n = (int)strlen(out);
			ox->format(out + n, 8, "-%d", 10 + pick(90));
			bits100 += log2_100(90);
		}
	} else {
		for (i = 33; i < 127; i++) {
			int up = i >= 'A' && i <= 'Z', lo = i >= 'a' && i <= 'z',
			    d = i >= '0' && i <= '9';

			if (plain && (i == 'l' || i == 'I' || i == '1' || i ==
				      'O' || i == '0' || i == '|' || i == '`' ||
				      i == '\'' || i == '"'))
				continue;
			if (lo || (up && big) || (d && num) || (!up && !d && sign))
				set[n++] = (char)i;
		}
		for (k = 0; k < len[0]; k++)
			out[k] = set[pick(n)];
		out[k] = 0;
		bits100 = len[0] * log2_100(n);
	}
	redraw();
}

static void act(int k)
{
	if (k == 'k') kind = !kind;
	else if (k == 'b') big = !big;
	else if (k == 'd') num = !num;
	else if (k == 's') sign = !sign;
	else if (k == 'p') plain = !plain;
	else if (k == OX_LEFT || k == '-') len[kind] = MAX(len[kind] - 1, kind ?
							   3 : 6);
	else if (k == OX_RIGHT || k == '+') len[kind] = MIN(len[kind] + 1, kind ?
							    9 : 40);
	else if (k != 'n' && k != ' ')
		return;
	make();
}

static void draw(void)
{
	static const struct { int bits; const char *t; } long_[8] = {
		{ 38, "a moment" }, { 45, "an hour" }, { 52, "a week" },
		{ 58, "a year" }, { 65, "a hundred years" }, { 75,
		"a hundred thousand years" }, { 90, "longer than there were people" },
		{ 9999, "longer than there was an Earth" } };
	int i, x, b = bits100 / 100, h;
	u32 c = b < 45 ? 0xe0402f : b < 62 ? 0xe0982f : 0x3fae5a;

	x = chip('k', 16, 14, "Words", kind);
	chip('k', x, 14, "Signs", !kind);
	rbox(16, 60, W - 32, 92, 14, C_FIELD);
	h = ox->text_w(out, F_TITLE) < W - 64;
	if (h)
		mid(W / 2, 92, F_TITLE, C_TEXT, "%s", out);
	else
		para(30, 80, W - 60, out, F_MONO, C_TEXT);
	rbox(16, 164, W - 32, 8, 4, C_CHIP);
	rbox(16, 164, clamp((W - 32) * b / 110, 8, W - 32), 8, 4, c);
	for (i = 0; b > long_[i].bits; i++)
		;
	say(18, 182, F_TEXT, C_TEXT2, "%d bits: with a trillion guesses a "
	    "second,", b);
	say(18, 204, F_BOLD, C_TEXT, "%s", long_[i].t);
	x = chip('-', 16, 242, "-", 0);
	say(x + 2, 248, F_BOLD, C_TEXT, kind ? "%d words" : "%d signs", len[kind]);
	x = chip('+', x + 74, 242, "+", 0);
	x = chip('b', x, 242, "A-Z", big);
	x = chip('d', x, 242, "0-9", num);
	if (!kind) {
		x = chip('s', x, 242, "#%&", sign);
		chip('p', x, 242, "Clear", plain);
	}
	btn('n', W / 2 - 80, H - 52, 160, 38, "Another", 1);
}

APP("Passwords", 480, 350, 430, 345, .start = make, .draw = draw, .act = act);
