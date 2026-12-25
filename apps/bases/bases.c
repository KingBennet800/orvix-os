/* One number, many ways. */
#include "kit.h"

static u32 v = 42;
static int on, bits = 32;
static const int base[4] = { 10, 16, 2, 8 };
static const char *const name[4] = { "Decimal", "Hex", "Binary", "Octal" };

static char *digits(u32 x, int b)
{
	static char t[4][36];
	static int n;
	char *p = t[n++ & 3] + 35;

	*p = 0;
	do
		*--p = "0123456789abcdef"[x % (u32)b];
	while (x /= (u32)b);
	return p;
}

static u32 mask(void) { return bits == 32 ? 0xffffffffu : (1u << bits) - 1; }

static void act(int k)
{
	int n = -1;

	redraw();
	if (k >= ID && k < ID + 32) v ^= 1u << (k - ID);
	if (k >= ID + 40 && k < ID + 44) on = k - ID - 40;
	if (k == '\t' || k == OX_DOWN) on = (on + 1) % 4;
	if (k == OX_UP) on = (on + 3) % 4;
	if (k == '\b') v /= (u32)base[on];
	if (k == OX_DELETE || k == ID + 50) v = 0;
	if (k == '<') v <<= 1;
	if (k == '>') v >>= 1;
	if (k == '~') v = ~v;
	if (k == '-') v = -v;
	if (k == '+') v++;
	if (k == 'r') v = v << 1 | v >> (bits - 1);
	if (k == ID + 51) bits = bits == 32 ? 8 : bits * 2;
	if (k >= '0' && k <= '9') n = k - '0';
	if (k >= 'a' && k <= 'f' && on == 1) n = k - 'a' + 10;
	if (n >= 0 && n < base[on]) v = v * (u32)base[on] + (u32)n;
	v &= mask();
}

static void draw(void)
{
	static const struct { int v; const char *s; } rom[13] = { { 1000, "M" },
		{ 900, "CM" }, { 500, "D" }, { 400, "CD" }, { 100, "C" }, { 90,
		"XC" }, { 50, "L" }, { 40, "XL" }, { 10, "X" }, { 9, "IX" }, { 5,
		"V" }, { 4, "IV" }, { 1, "I" } };
	int i, x, y = 16, s = (W - 32) / 16, signed_ = (int)(v << (32 - bits)) >>
							(32 - bits);
	char t[40] = "";
	u32 r = v;

	for (i = 0; i < 4; i++) {
		say(20, y + 8, F_TEXT, C_TEXT2, "%s", name[i]);
		field(ID + 40 + i, 100, y, W - 116, digits(v, base[i]), "", on ==
		      i);
		y += 42;
	}
	y += 4;
	for (i = 31; i >= 0; i--) {
		int c = (31 - i) % 16, q = y + (31 - i) / 16 * (s + 18),
		    set = v >> i & 1;

		x = 16 + c * s;
		if (i >= bits) {
			rbox(x + 1, q, s - 3, s - 3, 6, C_FIELD);
			continue;
		}
		rbox(x + 1, q, s - 3, s - 3, 6, set ? C_FILL : C_CHIP);
		mid(x + s / 2, q + s / 2 - 11, F_BOLD, set ? 0xffffff : C_TEXT3,
		    "%d", set);
		if (i % 4 == 0)
			mid(x + s / 2, q + s - 3, F_TEXT, C_TEXT3, "%d", i);
		zone(ID + i, x, q, s, s);
	}
	y += 2 * (s + 18) + 6;
	x = chip('<', 14, y, "<<", 0);
	x = chip('>', x, y, ">>", 0);
	x = chip('r', x, y, "Turn", 0);
	x = chip('~', x, y, "Not", 0);
	x = chip('-', x, y, "Minus", 0);
	x = chip('+', x, y, "+1", 0);
	x = chip(ID + 50, x, y, "Zero", 0);
	ox->format(kb, sizeof(kb), "%d bits", bits);
	chip(ID + 51, x, y, kb, 0);
	y += 44;
	say(20, y, F_TEXT, C_TEXT, "With a sign: %d", signed_);
	if (v >= 32 && v < 127)
		say(230, y, F_TEXT, C_TEXT, "As a letter: %c", (int)v);
	else
		say(230, y, F_TEXT, C_TEXT3, "Not a letter");
	for (i = 0; v < 4000 && i < 13; i++)
		while (r >= (u32)rom[i].v)
			strlcat(t, rom[i].s, sizeof(t)), r -= (u32)rom[i].v;
	say(20, y + 26, F_TEXT, *t ? C_TEXT : C_TEXT3, *t ? "In Rome: %s" :
	    "Not in Rome", t);
	say(230, y + 26, F_TEXT, C_TEXT, "As a color:");
	rbox(320, y + 24, 60, 22, 6, v & 0xffffff);
}

APP("Bases", 500, 420, 480, 400, .draw = draw, .act = act);
