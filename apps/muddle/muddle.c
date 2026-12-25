/* Muddled words. */
#include "kit.h"
#include "../words.h"

static const char *word;
static u8 order[12], used[12], put[12];
static int n, len, score, left, over, most, flash;
static const char *was = "";

static void next(void)
{
	int i, same;

	(void)five;
	word = longer[rnd(LEN(longer))];
	len = (int)strlen(word);
	do {
		deck(order, len);
		for (same = 1, i = 0; i < len; i++)
			same &= word[order[i]] == word[i];
	} while (same);
	memset(used, 0, sizeof(used));
	n = 0;
}

static void start(void)
{
	score = over = 0;
	left = 90000;
	most = best(0);
	was = "";
	next();
}

static void every(void)
{
	static u32 last;
	u32 now = ox->ms();
	int d = (int)(now - last);

	last = now;
	if (d > 1000 || over)
		return;
	left -= d;
	flash = MAX(flash - d, 0);
	if (left <= 0) {
		over = 1;
		most = best(score);
		ox->beep(200, 300);
	}
	redraw();
}

static void add(int i)
{
	int k;

	used[i] = 1;
	put[n++] = (u8)i;
	if (n < len)
		return;
	for (k = 0; k < len && word[order[put[k]]] == word[k]; k++)
		;
	if (k == len) {
		score += len;
		left += 4000;
		flash = 500;
		ox->beep(700, 90);
		was = word;
		next();
	} else {
		ox->beep(180, 80);
	}
}

static void act(int k)
{
	int i;

	if (over) {
		if (k == 'n')
			start();
		return;
	}
	if (k == '\b' && n)
		used[put[--n]] = 0;
	else if (k == ' ') {
		n = 0;
		memset(used, 0, sizeof(used));
		shuffle(order, len);
	} else if (k == '\n') {
		left -= 6000;
		was = word;
		next();
	} else if (k >= ID && k < ID + len && !used[k - ID])
		add(k - ID);
	else if (k >= 'a' && k <= 'z')
		for (i = 0; i < len; i++)
			if (!used[i] && word[order[i]] == k) {
				add(i);
				break;
			}
}

static void tile(int x, int y, int s, int c, u32 back, u32 ink)
{
	rbox(x + 3, y, s - 6, s - 6, 9, back);
	mid(x + s / 2, y + s / 2 - 16, F_TITLE, ink, "%c", c - 32);
}

static void draw(void)
{
	int i, s = MIN((W - 40) / len, 60), x = W / 2 - s * len / 2;

	say(18, 16, F_BOLD, C_TEXT, "%d points", score);
	rsay(W - 18, 16, F_BOLD, C_TEXT2, "Best %d", most);
	rbox(18, 48, W - 36, 8, 4, C_CHIP);
	rbox(18, 48, MAX((W - 36) * MIN(left, 90000) / 90000, 8), 8, 4, left <
	     15000 ? 0xe0402f : C_FILL);
	for (i = 0; i < len; i++) {
		int y = H / 2 - 70;

		if (i < n)
			tile(x + i * s, y, s, word[order[put[i]]], C_FILL,
			     0xffffff);
		else
			ring(x + i * s + 3, y, s - 6, s - 6, 9, flash ?
			     0x3fa35a : C_LINE, 2);
		if (!used[i]) {
			tile(x + i * s, y + 84, s, word[order[i]], C_CHIP,
			     C_TEXT);
			zone(ID + i, x + i * s, y + 84, s, s);
		}
	}
	if (*was)
		mid(W / 2, H - 92, F_TEXT, C_TEXT2, "The last one: %s", was);
	btn(' ', W / 2 - 160, H - 52, 100, 34, "Muddle", 0);
	btn('\b', W / 2 - 50, H - 52, 100, 34, "Back", 0);
	btn('\n', W / 2 + 60, H - 52, 100, 34, "Give up", 0);
	if (over) {
		ox->format(kb, sizeof(kb), "%d points. The best is %d.", score,
			   most);
		ended("Time", kb);
	}
}

APP("Muddle", 520, 360, 420, 320, 50, .start = start, .draw = draw,
    .act = act, .every = every);
