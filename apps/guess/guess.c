/* A word of five letters. */
#include "kit.h"
#include "../words.h"

#define WORDS ((int)(sizeof(five) / 5))
static char word[6], tried[6][6];
static u8 told[6][5], key[26];
static int row, n, over;
static struct { int won, run, longest; } s;

static void start(void)
{
	memcpy(word, five + rnd(WORDS) * 5, 5);
	memset(tried, 0, sizeof(tried));
	memset(key, 0, sizeof(key));
	row = n = over = 0;
}

static void begin(void)
{
	load("score", &s, sizeof(s));
	start();
}

static void ask(void)
{
	int i, k, left[26] = { 0 };
	const char *t = tried[row];

	for (i = 0; i < 5; i++) {
		told[row][i] = t[i] == word[i] ? 3 : 1;
		if (t[i] != word[i])
			left[word[i] - 'a']++;
	}
	for (i = 0; i < 5; i++) {
		k = t[i] - 'a';
		if (told[row][i] == 1 && left[k]) {
			left[k]--;
			told[row][i] = 2;
		}
		key[k] = MAX(key[k], told[row][i]);
	}
	row++;
	n = 0;
	if (!memcmp(t, word, 5)) {
		over = 1;
		s.won++;
		s.longest = MAX(s.longest, ++s.run);
	} else if (row == 6) {
		over = 2;
		s.run = 0;
	}
	if (over)
		save("score", &s, sizeof(s));
}

static void act(int k)
{
	redraw();
	if (over) {
		if (k == '\n' || k == 'n')
			start();
		return;
	}
	if (k >= 'A' && k <= 'Z')
		k += 32;
	if (k >= 'a' && k <= 'z' && n < 5)
		tried[row][n++] = (char)k;
	else if (k == '\b' && n)
		tried[row][--n] = 0;
	else if (k == '\n' && n == 5)
		ask();
}

static u32 shade(int t)
{
	return t == 3 ? 0x3fa35a : t == 2 ? 0xd9a520 : t == 1 ? 0x6a6a74 :
	       C_CHIP;
}

static void draw(void)
{
	static const char *const rows[3] = { "qwertyuiop", "asdfghjkl",
					     "zxcvbnm" };
	int i, r, kw = (W - 40) / 10, y;

	mid(W / 2, 14, F_BOLD, C_TEXT2, "Found %d   In a row %d   Longest %d",
	    s.won, s.run, s.longest);
	grid(0, 5, 6, 44, H - 150);
	for (r = 0; r < 6; r++)
		for (i = 0; i < 5; i++) {
			int t = r < row ? told[r][i] : 0;

			rbox(CX(i) + 3, CY(r) + 3, GS - 6, GS - 6, 8, t ?
			     shade(t) : C_FIELD);
			if (!t)
				ring(CX(i) + 3, CY(r) + 3, GS - 6, GS - 6, 8,
				     tried[r][i] ? C_TEXT3 : C_LINE, 2);
			if (tried[r][i])
				mid(CX(i) + GS / 2, CY(r) + GS / 2 - 13,
				    F_TITLE, t ? 0xffffff : C_TEXT, "%c",
				    tried[r][i] - 32);
		}
	for (r = 0; r < 3; r++) {
		int m = (int)strlen(rows[r]), x = W / 2 - m * kw / 2;

		y = H - 136 + r * 43;
		for (i = 0; i < m; i++) {
			int c = rows[r][i];

			rbox(x + i * kw + 2, y, kw - 4, 38, 7,
			     shade(key[c - 'a']));
			mid(x + i * kw + kw / 2, y + 9, F_BOLD, key[c - 'a'] ?
			    0xffffff : C_TEXT, "%c", c - 32);
			zone(c, x + i * kw, y, kw, 43);
		}
		if (r == 2) {
			btn('\n', 16, y, x - 20, 38, "Enter", 1);
			btn('\b', x + m * kw + 4, y, x - 20, 38, "Back", 0);
		}
	}
	if (over) {
		ox->format(kb, sizeof(kb), over == 1 ? "%d of six guesses." :
			   "It was: %s", over == 1 ? row : (int)word);
		ended(over == 1 ? "Found" : "Not this time", kb);
	}
}

APP("Five Letters", 440, 560, 360, 470, .start = begin, .draw = draw,
    .act = act);
