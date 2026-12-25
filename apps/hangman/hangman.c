/* Hangman. */
#include "kit.h"
#include "../words.h"

static const char *word;
static u8 used[26];
static int bad, over, won, lost;

static void start(void)
{
	(void)five;
	word = longer[rnd(LEN(longer))];
	memset(used, 0, sizeof(used));
	bad = over = 0;
}

static void act(int k)
{
	int i, hit = 0, left = 0;

	redraw();
	if (over) {
		if (k == '\n' || k == 'n')
			start();
		return;
	}
	if (k >= 'A' && k <= 'Z')
		k += 32;
	if (k < 'a' || k > 'z' || used[k - 'a'])
		return;
	for (i = 0; word[i]; i++)
		hit |= word[i] == k;
	used[k - 'a'] = hit ? 1 : 2;
	ox->beep(hit ? 600 : 200, 60);
	bad += !hit;
	for (i = 0; word[i]; i++)
		left += !used[word[i] - 'a'];
	if (!left)
		over = 1, won++;
	else if (bad == 10)
		over = 2, lost++;
}

static void draw(void)
{
	int i, n = (int)strlen(word), x = W / 2 - 110, y = H - 210, kw, cx,
	    cy;
	u32 c = C_TEXT;

	mid(W / 2, 14, F_BOLD, C_TEXT2, "Saved %d   Lost %d", won, lost);
	if (bad > 0) line(x, y, x + 120, y, 5, c);
	if (bad > 1) line(x + 30, y, x + 30, 50, 5, c);
	if (bad > 2) line(x + 30, 50, x + 150, 50, 5, c);
	if (bad > 3) line(x + 150, 50, x + 150, 72, 3, c);
	cx = x + 150, cy = 72;
	if (bad > 4) ring(cx - 16, cy, 32, 32, 16, C_ACC, 4);
	if (bad > 5) line(cx, cy + 32, cx, cy + 84, 4, C_ACC);
	if (bad > 6) line(cx, cy + 46, cx - 22, cy + 64, 4, C_ACC);
	if (bad > 7) line(cx, cy + 46, cx + 22, cy + 64, 4, C_ACC);
	if (bad > 8) line(cx, cy + 84, cx - 18, cy + 112, 4, C_ACC);
	if (bad > 9) line(cx, cy + 84, cx + 18, cy + 112, 4, C_ACC);
	kw = MIN((W - 40) / n, 44);
	x = W / 2 - n * kw / 2;
	y = H - 188;
	for (i = 0; i < n; i++) {
		int on = used[word[i] - 'a'];

		rbox(x + i * kw + 4, y + 32, kw - 8, 4, 2, C_TEXT3);
		if (on || over)
			mid(x + i * kw + kw / 2, y, F_TITLE, on ? C_TEXT :
			    0xe0402f, "%c", word[i] - 32);
	}
	kw = (W - 32) / 13;
	for (i = 0; i < 26; i++) {
		x = 16 + i % 13 * kw;
		y = H - 118 + i / 13 * 46;
		rbox(x + 2, y, kw - 4, 40, 8, used[i] == 1 ? 0x3fa35a :
		     used[i] ? C_FIELD : C_CHIP);
		mid(x + kw / 2, y + 10, F_BOLD, used[i] == 1 ? 0xffffff :
		    used[i] ? C_TEXT3 : C_TEXT, "%c", 'A' + i);
		zone('a' + i, x, y, kw, 46);
	}
	if (over)
		btn('n', W - 150, 60, 130, 34, "Next word", 1);
}

APP("Hangman", 520, 470, 430, 400, .start = start, .draw = draw, .act = act);
