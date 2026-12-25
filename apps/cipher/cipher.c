/* Old ciphers. */
#include "kit.h"

static char text[200] = "Meet me at the bridge at nine", key[20] = "lemon";
static int kind, shift = 3, back, on;
static const char *const kn[4] = { "Caesar", "Mirror", "Keyword", "Fence" };

static int turn(int c, int by)
{
	if (c >= 'a' && c <= 'z') return 'a' + (c - 'a' + by + 52) % 26;
	if (c >= 'A' && c <= 'Z') return 'A' + (c - 'A' + by + 52) % 26;
	return c;
}

static const char *out(void)
{
	static char o[200];
	int i, n = (int)strlen(text), k = 0, kl = (int)strlen(key), r;

	memset(o, 0, sizeof(o));
	if (kind == 3) {			/* down and up again */
		int rails = clamp(shift, 2, 8), p = 0;

		for (r = 0; r < rails; r++)
			for (i = 0; i < n; i++) {
				int q = i % (2 * rails - 2);

				if ((q < rails ? q : 2 * rails - 2 - q) != r)
					continue;
				if (back)
					o[i] = text[p++];
				else
					o[p++] = text[i];
			}
		return o;
	}
	for (i = 0; i < n; i++) {
		int c = text[i], l = turn(c, 1) != c;

		if (kind == 0)
			c = turn(c, back ? -shift : shift);
		if (kind == 1 && l)
			c = c >= 'a' ? 'a' + 'z' - c : 'A' + 'Z' - c;
		if (kind == 2 && l && kl) {
			r = (key[k++ % kl] | 32) - 'a';
			r = clamp(r, 0, 25);
			c = turn(c, back ? -r : r);
		}
		o[i] = (char)c;
	}
	return o;
}

/* How much it looks like English, moved back by s. */
static int fits(int s)
{
	static const u8 often[26] = { 82, 15, 28, 43, 127, 22, 20, 61, 70, 2, 8,
		40, 24, 67, 75, 19, 1, 60, 63, 91, 28, 10, 24, 2, 20, 1 };
	int i, sum = 0;

	for (i = 0; text[i]; i++) {
		int c = turn(text[i], -s) | 32;

		if (c >= 'a' && c <= 'z')
			sum += often[c - 'a'];
	}
	return sum;
}

static void act(int k)
{
	int i, b = 0;

	redraw();
	if (k >= ID && k < ID + 4) kind = k - ID;
	else if (k == ID + 5) back = !back;
	else if (k == ID + 6) {
		strlcpy(text, out(), sizeof(text));
		back = !back;
	} else if (k == ID + 7) {
		for (i = 1; i < 26; i++)
			if (fits(i) > fits(b))
				b = i;
		kind = 0, shift = b, back = 1;
	} else if (k == ID + 8) on = 0;
	else if (k == ID + 9) on = 1;
	else if (k == '\t') on = !on;
	else if (k == OX_RIGHT || k == OX_UP) shift = (shift + 1) % 26;
	else if (k == OX_LEFT || k == OX_DOWN) shift = (shift + 25) % 26;
	else if (on && kind == 2) edit(key, 16, k);
	else edit(text, sizeof(text) - 1, k);
}

static void draw(void)
{
	int i, x = 14, h = (H - 200) / 2, cx = W - 92;

	for (i = 0; i < 4; i++)
		x = chip(ID + i, x, 11, kn[i], i == kind);
	chip(ID + 5, W - 96, 11, back ? "Reading" : "Writing", back);
	if (kind == 0 || kind == 3) {
		x = chip(OX_LEFT, 14, 56, "<", 0);
		say(x + 4, 62, F_BOLD, C_TEXT, kind ? "%d rails" : "Moved by %d",
		    kind ? clamp(shift, 2, 8) : shift);
		x = chip(OX_RIGHT, x + 96, 56, ">", 0);
		if (!kind)
			chip(ID + 7, x + 6, 56, "Break it", 0);
	} else if (kind == 2) {
		field(ID + 9, 14, 54, 200, key, "A word", on);
	} else {
		say(18, 62, F_TEXT, C_TEXT2, "A is Z, B is Y, and back again");
	}
	if (!kind) {				/* the two wheels */
		for (i = 0; i < 26; i++) {
			int w = (W - 36) / 26;

			mid(18 + i * w + w / 2, 94, F_TEXT, C_TEXT3, "%c", 'A' +
			    i);
			mid(18 + i * w + w / 2, 112, F_BOLD, C_ACCT, "%c",
			    turn('A' + i, back ? -shift : shift));
		}
	}
	(void)cx;
	rbox(14, 144, W - 28, h, 12, C_FIELD);
	ring(14, 144, W - 28, h, 12, on && kind == 2 ? C_LINE : C_ACC, 1);
	zone(ID + 8, 14, 144, W - 28, h);
	para(28, 156, W - 56, text, F_TEXT, C_TEXT);
	rbox(14, 158 + h, W - 28, h, 12, C_CHIP);
	para(28, 170 + h, W - 56, out(), F_BOLD, C_TEXT);
	btn(ID + 6, 14, H - 36, 200, 30, "Take it as the message", 0);
}

APP("Cipher", 560, 440, 460, 340, .draw = draw, .act = act);
