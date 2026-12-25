/* Chords. */
#include "kit.h"

static int root_ = 0, kind, broken, wait, next_, notes[5], nn;
static const char *const name[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G",
				      "Ab", "A", "Bb", "B" };
static const struct { const char *name; signed char n[5]; } ch[9] = {
	{ "major", { 0, 4, 7, -1 } }, { "minor", { 0, 3, 7, -1 } },
	{ "7", { 0, 4, 7, 10, -1 } }, { "maj 7", { 0, 4, 7, 11, -1 } },
	{ "min 7", { 0, 3, 7, 10, -1 } }, { "sus 4", { 0, 5, 7, -1 } },
	{ "add 9", { 0, 4, 7, 14, -1 } }, { "dim", { 0, 3, 6, -1 } },
	{ "aug", { 0, 4, 8, -1 } } };

static void go(void)
{
	int i;

	for (nn = 0; ch[kind].n[nn] >= 0 && nn < 5; nn++)
		notes[nn] = 60 + root_ + ch[kind].n[nn];
	hush();
	play(48 + root_ - (root_ > 7 ? 12 : 0), PLUCK, 130, 1400);
	next_ = nn;
	if (broken)
		next_ = 0, wait = 1;
	else
		for (i = 0; i < nn; i++)
			play(notes[i], PLUCK, 120, 1500);
	redraw();
}

static void act(int k)
{
	static const u8 deg[6] = { 0, 2, 4, 5, 7, 9 }, min[6] = { 0, 1, 1, 0, 0, 1 };
	static int home;

	if (k == ' ') go();
	if (k == 's') broken = !broken, go();
	if (k == OX_LEFT) root_ = home = (root_ + 11) % 12, go();
	if (k == OX_RIGHT) root_ = home = (root_ + 1) % 12, go();
	if (k >= ID && k < ID + 12) root_ = home = k - ID, go();
	if (k >= ID + 20 && k < ID + 29) kind = k - ID - 20, go();
	if (k >= '1' && k <= '6') {
		root_ = (home + deg[k - '1']) % 12;
		kind = min[k - '1'];
		go();
	}
}

static void every(void)
{
	if (next_ < nn && !--wait) {
		play(notes[next_++], PLUCK, 150, 1200);
		wait = 12;
	}
	sing();
}

static int in(int note)
{
	int i;

	for (i = 0; i < 5 && ch[kind].n[i] >= 0; i++)
		if ((root_ + ch[kind].n[i]) % 12 == note % 12)
			return i + 1;
	return 0;
}

static void draw(void)
{
	static const u8 white[7] = { 0, 2, 4, 5, 7, 9, 11 }, black[5] = { 1, 3, 6,
		8, 10 }, bx[5] = { 1, 2, 4, 5, 6 }, tune[6] = { 40, 45, 50, 55,
								 59, 64 };
	int i, k, w = (W - 32) / 12, x = 16, kw = (W - 32) / 14, y;

	for (i = 0; i < 12; i++)
		btn(ID + i, 16 + i * w, 14, w - 4, 32, name[i], i == root_);
	for (i = 0; i < 9; i++)
		x = chip(ID + 20 + i, x, 56, ch[i].name, i == kind);
	say(18, 100, F_TITLE, C_TEXT, "%s %s", name[root_], ch[kind].name);
	x = 200;
	for (i = 0; i < 5 && ch[kind].n[i] >= 0; i++) {
		say(x, 106, F_BOLD, C_ACCT, "%s", name[(root_ + ch[kind].n[i]) %
						       12]);
		x += 36;
	}
	y = 140;
	for (i = 0; i < 14; i++) {
		k = white[i % 7];
		rbox(16 + i * kw, y, kw - 2, 96, 5, 0xfafafc);
		ring(16 + i * kw, y, kw - 2, 96, 5, 0xb0b4c0, 1);
		if (in(k))
			disc(16 + i * kw + kw / 2 - 1, y + 80, 9, C_FILL);
	}
	for (i = 0; i < 10; i++) {
		x = 16 + (i / 5 * 7 + bx[i % 5]) * kw - kw / 3 - 1;
		rbox(x, y, kw * 2 / 3, 58, 4, 0x22242e);
		if (in(black[i % 5]))
			disc(x + kw / 3, y + 44, 8, 0xffa060);
	}
	y = 256;				/* the neck, twelve frets */
	w = (W - 60) / 12;
	for (i = 0; i <= 12; i++)
		box(40 + i * w, y, i ? 2 : 5, 5 * 20, C_TEXT3);
	for (i = 0; i < 6; i++) {
		box(40, y + (5 - i) * 20, 12 * w, 1, C_TEXT2);
		for (k = 0; k <= 12; k++)
			if (in(tune[i] + k)) {
				int cx = k ? 40 + k * w - w / 2 : 27,
				    cy = y + (5 - i) * 20;
				u32 c = in(tune[i] + k) == 1 ? C_FILL :
					hsv(210, 150, 210);

				disc(cx, cy, 9, c);
			}
	}
	say(18, H - 72, F_TEXT, C_TEXT2, "In the same key");
	x = chip('1', 16, H - 48, "I", 0);
	x = chip('2', x, H - 48, "ii", 0);
	x = chip('3', x, H - 48, "iii", 0);
	x = chip('4', x, H - 48, "IV", 0);
	x = chip('5', x, H - 48, "V", 0);
	x = chip('6', x, H - 48, "vi", 0);
	x = chip(' ', x + 14, H - 48, "Play", 0);
	chip('s', x, H - 48, "Broken", broken);
}

APP("Chords", 610, 450, 540, 440, 15, .draw = draw, .act = act,
    .every = every);
