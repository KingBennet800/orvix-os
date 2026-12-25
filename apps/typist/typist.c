/* Typing. */
#include "kit.h"
#include "../words.h"

static struct { int best[3]; ox_u16 bad[26], all[26]; } d;
static char words[1200], typed[1200];
static int span, on, left, over, good, wpm, start_at;
static u32 since;
static const int secs[3] = { 30, 60, 120 };

static int worst(void)
{
	int i, b = -1, most = 25;		/* in thousandths */

	for (i = 0; i < 26; i++)
		if (d.all[i] > 12 && d.bad[i] * 1000 / d.all[i] > most)
			most = d.bad[i] * 1000 / d.all[i], b = i;
	return b;
}

static void make(void)
{
	static const char *const small[24] = { "the", "and", "for", "you", "with",
		"that", "have", "this", "from", "they", "say", "she", "will",
		"one", "all", "would", "there", "what", "about", "who", "get",
		"which", "when", "make" };
	int i, n = 0, k, w = worst();

	words[0] = 0;
	while (n < 1150) {
		char t[7];

		if (rnd(3)) {
			strlcat(words, small[rnd(24)], sizeof(words));
		} else {
			for (i = 0; i < 12; i++) {
				k = rnd((int)sizeof(five) / 5) * 5;
				memcpy(t, five + k, 5), t[5] = 0;
				if (w < 0 || t[0] == 'a' + w || t[1] == 'a' + w ||
				    t[2] == 'a' + w || t[3] == 'a' + w)
					break;
			}
			strlcat(words, t, sizeof(words));
		}
		strlcat(words, " ", sizeof(words));
		n = (int)strlen(words);
	}
	typed[0] = 0;
	on = over = good = start_at = 0;
	left = secs[span];
	(void)longer;
	redraw();
}

static void start(void) { load("typing", &d, sizeof(d)); make(); }

static void act(int k)
{
	int n = (int)strlen(typed), c;

	redraw();
	if (k >= ID && k < ID + 3) { span = k - ID; make(); return; }
	if (k == '\t' || k == ID + 4 || (over && k == 'n')) { make(); return; }
	if (over)
		return;
	if (k == '\b') {
		if (n) typed[n - 1] = 0;
		return;
	}
	if (k < ' ' || k > 126 || n > 1140)
		return;
	if (!on)
		on = 1, since = ox->ms();
	typed[n] = (char)k, typed[n + 1] = 0;
	c = words[n] - 'a';
	if (c >= 0 && c < 26) {
		if (d.all[c] > 2000)
			d.all[c] /= 2, d.bad[c] /= 2;
		d.all[c]++;
		d.bad[c] += words[n] != k;
	}
}

static void every(void)
{
	int i, n, ms;

	if (!on || over)
		return;
	ms = (int)(ox->ms() - since);
	n = secs[span] - ms / 1000;
	for (good = i = 0; typed[i]; i++)
		good += typed[i] == words[i];
	wpm = ms > 1500 ? good * 12000 / ms : 0;
	if (n != left)
		left = n, redraw();
	if (left <= 0) {
		over = 1, on = 0;
		d.best[span] = MAX(d.best[span], wpm);
		save("typing", &d, sizeof(d));
		ox->beep(520, 250);
	}
}

static void draw(void)
{
	int cw = ox->text_w("a", F_MONO), cols = (W - 68) / cw, x = 14, i, ln = 0,
	    at = 0, n = (int)strlen(typed), mine = 0, begin[90], w = worst();

	for (i = 0; i < 3; i++) {
		ox->format(kb, sizeof(kb), "%d s", secs[i]);
		x = chip(ID + i, x, 11, kb, span == i);
	}
	chip(ID + 4, x, 11, "Other words", 0);
	rsay(W - 18, 15, F_BOLD, left < 6 && on ? 0xe0402f : C_TEXT, "%d", left);
	while (words[at] && ln < 89) {		/* where lines begin */
		int e = MIN(at + cols, (int)strlen(words));

		while (e > at && words[e - 1] != ' ')
			e--;
		if (e == at)
			break;
		if (n >= at)
			mine = ln;
		begin[ln++] = at;
		at = e;
	}
	begin[ln] = at;
	rbox(16, 56, W - 32, H - 156, 14, C_FIELD);
	for (i = MAX(mine - 1, 0), x = 0; i < ln && 72 + x * 32 < H - 124; i++,
	     x++) {
		int k;

		for (k = begin[i]; k < begin[i + 1]; k++) {
			char s[2] = { words[k], 0 };
			int px = 34 + (k - begin[i]) * cw, py = 72 + x * 32,
			    no = k < n && typed[k] != words[k];

			if (no && words[k] == ' ')
				box(px, py + 18, cw, 2, 0xe0402f);
			if (k == n)
				box(px - 1, py - 2, 2, 24, C_ACC);
			ox->text(px, py, s, F_MONO, no ? 0xe0402f : k < n ?
				 C_TEXT : C_TEXT3);
		}
	}
	mid(W / 5, H - 84, F_TITLE, C_ACCT, "%d", wpm);
	mid(W / 5, H - 50, F_TEXT, C_TEXT2, "words a minute");
	mid(W / 2, H - 84, F_TITLE, C_TEXT, "%d%%", n ? good * 100 / n : 100);
	mid(W / 2, H - 50, F_TEXT, C_TEXT2, "right");
	mid(W * 4 / 5, H - 84, F_TITLE, C_TEXT, w < 0 ? "-" : "%c", 'A' + w);
	mid(W * 4 / 5, H - 50, F_TEXT, C_TEXT2, "the hardest letter");
	if (over) {
		ox->format(kb, sizeof(kb), "%d%% of it right. The best is %d.", n
			   ? good * 100 / n : 0, d.best[span]);
		{
			char t[40];

			ox->format(t, sizeof(t), "%d words a minute", wpm);
			ended(t, kb);
		}
	}
}

APP("Typist", 640, 400, 460, 320, 50, .start = start, .draw = draw,
    .act = act, .every = every);
