/* Morse. */
#include "kit.h"

static const char *const code[36] = { ".-", "-...", "-.-.", "-..", ".", "..-.",
	"--.", "....", "..", ".---", "-.-", ".-..", "--", "-.", "---", ".--.",
	"--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--..",
	"-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...",
	"---..", "----." };
static char text[60] = "hello world", tapped[60], cur[8];
static int page, playing, pos, sub, left, on, unit = 90, tap_, quiz, right,
	   since, told;
static u32 when;

static int idx(int c)
{
	if (c >= 'A' && c <= 'Z') return c - 'A';
	if (c >= 'a' && c <= 'z') return c - 'a';
	return c >= '0' && c <= '9' ? c - '0' + 26 : -1;
}

static int letter(int i) { return i < 26 ? 'A' + i : '0' + i - 26; }

static void act(int k)
{
	int i;

	redraw();
	if (k >= ID && k < ID + 3) {
		page = k - ID;
		playing = 0;
		if (page == 2 && !quiz) {
			quiz = 1 + rnd(26);
			playing = 2, pos = sub = left = 0;
		}
		return;
	}
	if (k == ID + 10) { unit = unit > 200 ? 50 : unit + 20; return; }
	if (page == 0) {
		if (k == '\n' || k == ID + 4) {
			playing = !playing;
			pos = sub = left = 0;
		} else {
			edit(text, 40, k);
		}
	} else if (page == 1) {
		if (k == '\b' || k == ID + 5) {
			i = (int)strlen(tapped);
			if (k == ID + 5) tapped[0] = 0;
			else if (i) tapped[i - 1] = 0;
			cur[0] = 0;
		} else if (k == ' ' || k == ID + 6) {
			if (!tap_)
				when = ox->ms();
			tap_ = 3;
			on = 1;
		}
	} else {
		if (k == ' ' || k == ID + 7) {
			playing = 2, pos = sub = left = 0;
		} else if ((i = idx(k)) >= 0 && i < 26 && !told) {
			if (i == quiz - 1) {
				right++, told = 1, since = 0;
				ox->beep(900, 50);
			} else {
				told = 2, since = 0;
				right = 0;
			}
		}
	}
}

static void down(int x, int y)
{
	if (page == 1 && y > 180 && y < H - 60) {
		(void)x;
		tap_ = 100000, on = 1, when = ox->ms();
		redraw();
	}
}

static void up(int x, int y)
{
	(void)x; (void)y;
	if (tap_ > 50000)
		tap_ = 1;
}

static void every(void)
{
	int step = 20, i;

	if (playing) {
		const char *c = 0;
		char one[2] = { 0, 0 };
		const char *t = text;

		if (playing == 2)
			one[0] = (char)letter(quiz - 1), t = one;
		left -= step;
		if (left > 0) {
			sing();
			return;
		}
		redraw();
		if (!t[pos]) {
			playing = 0;
			return;
		}
		i = idx(t[pos]);
		if (i < 0) {
			pos++, left = unit * 4;
			on = 0;
			sing();
			return;
		}
		c = code[i];
		if (!c[sub]) {
			sub = 0, pos++, left = unit * 2, on = 0;
		} else {
			int ms = c[sub] == '.' ? unit : unit * 3;

			play_hz(640, SINE, 170, ms);
			on = 1;
			left = ms + unit;
			sub++;
		}
	}
	if (page == 1) {
		if (tap_ && !--tap_) {		/* let go */
			int ms = (int)(ox->ms() - when);

			i = (int)strlen(cur);
			if (i < 6)
				cur[i] = ms > 220 ? '-' : '.', cur[i + 1] = 0;
			on = 0;
			when = ox->ms();
			redraw();
		} else if (tap_) {
			play_hz(640, SINE, 170, 40);
		} else if (cur[0] && ox->ms() - when > 600) {
			char c[2] = { '?', 0 };

			for (i = 0; i < 36; i++)
				if (!strcmp(code[i], cur))
					c[0] = (char)letter(i);
			if (strlen(tapped) > 40)
				tapped[0] = 0;
			strlcat(tapped, c, sizeof(tapped));
			cur[0] = 0;
			redraw();
		}
	}
	if (page == 2 && told && (since += step) > 900) {
		if (told == 1)
			quiz = 1 + rnd(26);
		told = 0;
		playing = 2, pos = sub = left = 0;
		redraw();
	}
	sing();
}

static int marks(int x, int y, const char *c, u32 col, int s)
{
	for (; *c; c++) {
		int w = *c == '.' ? s : 3 * s;

		rbox(x, y, w, s, s / 2, col);
		x += w + s;
	}
	return x;
}

static void draw(void)
{
	static const char *const pn[3] = { "Write", "Tap", "Practice" };
	int i, x = 14, y;

	for (i = 0; i < 3; i++)
		x = chip(ID + i, x, 11, pn[i], page == i);
	ox->format(kb, sizeof(kb), "Speed: %d", 1200 / unit);
	chip(ID + 10, W - 100, 11, kb, 0);
	if (page == 0) {
		field(0, 16, 54, W - 120, text, "Some words", 1);
		btn(ID + 4, W - 96, 54, 82, 34, playing ? "Stop" : "Play", 1);
		x = 20, y = 108;
		for (i = 0; text[i]; i++) {
			int k = idx(text[i]), w = 0, now = playing && i == pos;
			const char *c;

			if (k < 0) {
				x += 24;
				continue;
			}
			for (c = code[k]; *c; c++)
				w += *c == '.' ? 16 : 32;
			w = MAX(w, 20);
			if (x + w > W - 10)
				x = 20, y += 52;
			if (y > H - 50)
				break;
			say(x, y, F_BOLD, now ? C_ACCT : C_TEXT, "%c", letter(k));
			marks(x, y + 24, code[k], now ? C_ACC : C_TEXT2, 8);
			x += w + 10;
		}
		return;
	}
	if (page == 1) {
		mid(W / 2, 56, F_TITLE, C_TEXT, "%s_", tapped);
		marks(W / 2 - 60, 100, cur, C_ACC, 14);
		disc(W / 2, H / 2 + 60, 74, C_LINE);
		disc(W / 2, H / 2 + (on ? 60 : 52), 70, on ? C_ACC : C_FILL);
		mid(W / 2, H / 2 + (on ? 50 : 42), F_BOLD, 0xffffff, "Hold");
		x = chip(ID + 5, 14, H - 44, "Clear", 0);
		say(x + 6, H - 38, F_TEXT, C_TEXT2, "Short is a dot, long is a "
		    "dash. The space bar works too.");
		return;
	}
	mid(W / 2, 64, F_TEXT, C_TEXT2, "Which letter is it? Type it.");
	btn(ID + 7, W / 2 - 70, 96, 140, 40, "Hear it again", 1);
	if (told) {
		mid(W / 2, 156, F_TITLE, told == 1 ? 0x3fae5a : 0xe0402f, told ==
		    1 ? "%c, yes" : "Not that one", letter(quiz - 1));
		if (told == 1)
			marks(W / 2 - 40, 196, code[quiz - 1], C_ACC, 10);
	}
	mid(W / 2, H - 70, F_BOLD, C_TEXT, "%d in a row", right);
	mid(W / 2, H - 40, F_TEXT, C_TEXT3, "E T   I A N M   S U R W D K G O");
}

APP("Morse", 520, 400, 440, 340, 20, .draw = draw, .act = act,
    .every = every, .down = down, .up = up);
