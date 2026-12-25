/* A piano. */
#include "kit.h"

static const char keys[] = "awsedftgyhujkolp;'";
static int base = 60, kind, lit[30], rec, back_, n, at, under_ = -1;
static u32 t0;
static struct { u32 t; int note; } tape[600];
static const char *const name[5] = { "Piano", "Flute", "Organ", "Synth", "Bell" };
static const int voice[5] = { PLUCK, SINE, SQUARE, SAW, TRIANGLE };

static void note(int k)
{
	static const int loud[5] = { 190, 170, 80, 90, 170 },
			 len[5] = { 1100, 500, 450, 450, 1500 };

	if (k < 0 || k > 24)
		return;
	play(base + k, voice[kind], loud[kind], len[kind]);
	if (kind == 4)
		play(base + k + 19, SINE, 60, 700);
	if (kind == 0)
		play(base + k + 12, SINE, 30, 500);
	lit[k] = 12;
	if (rec && n < LEN(tape)) {
		tape[n].t = ox->ms() - t0;
		tape[n++].note = k;
	}
	redraw();
}

static void act(int k)
{
	int i;

	redraw();
	for (i = 0; keys[i]; i++)
		if (k == keys[i])
			note(i);
	if (k == OX_LEFT) base = MAX(base - 12, 36);
	if (k == OX_RIGHT) base = MIN(base + 12, 84);
	if (k == ID) kind = (kind + 1) % 5;
	if (k == ID + 1) {
		rec = !rec, back_ = 0;
		if (rec)
			n = 0, t0 = ox->ms();
	}
	if (k == ID + 2 && n) {
		rec = 0;
		back_ = !back_;
		at = 0;
		t0 = ox->ms() - tape[0].t;
	}
}

static void every(void)
{
	int i;

	for (i = 0; i < 25; i++)
		if (lit[i] && !--lit[i])
			redraw();
	while (back_ && ox->ms() - t0 >= tape[at].t) {
		note(tape[at].note);
		if (++at == n) {
			back_ = 0;
			redraw();
			break;
		}
	}
	sing();
}

static int key_at(int x, int y)
{
	static const u8 white[7] = { 0, 2, 4, 5, 7, 9, 11 };
	int w = (W - 24) / 15, i, k;

	if (y < 60 || y > H - 14 || x < 12)
		return -1;
	i = (x - 12) / w;
	if (i > 14)
		return -1;
	k = i / 7 * 12 + white[i % 7];
	if (y < 60 + (H - 74) * 3 / 5) {	/* a black one? */
		int off = (x - 12) % w, m = k % 12;

		if (off > w * 2 / 3 && m != 4 && m != 11 && k < 24)
			return k + 1;
		if (off < w / 3 && m != 0 && m != 5)
			return k - 1;
	}
	return k;
}

static void move(int x, int y)
{
	int k = key_at(x, y);

	if (k != under_ && k >= 0)
		note(k);
	under_ = k;
}

static void down(int x, int y) { under_ = -1; move(x, y); }

static void draw(void)
{
	static const u8 white[7] = { 0, 2, 4, 5, 7, 9, 11 },
			black[5] = { 1, 3, 6, 8, 10 }, bx[5] = { 1, 2, 4, 5, 6 };
	int i, k, w = (W - 24) / 15, h = H - 74, x;

	x = chip(ID, 14, 12, name[kind], 0);
	x = chip(OX_LEFT, x, 12, "Lower", 0);
	x = chip(OX_RIGHT, x, 12, "Higher", 0);
	x = chip(ID + 1, x, 12, rec ? "Stop" : "Record", rec);
	if (n)
		chip(ID + 2, x, 12, back_ ? "Stop" : "Play", back_);
	rsay(W - 16, 18, F_TEXT, C_TEXT2, "%d notes", n);
	rbox(8, 54, w * 15 + 6, h + 10, 10, 0x24262f);
	for (i = 0; i < 15; i++) {
		k = i / 7 * 12 + white[i % 7];
		rbox(12 + i * w, 60, w - 2, h, 7, 0xa8acb8);
		rbox(12 + i * w, 60, w - 2, h - 4, 7, lit[k] ? 0xffc89a :
		     0xfafafc);
		if (k % 12 == 0)
			mid(12 + i * w + w / 2, 60 + h - 28, F_TEXT, 0x9a9aa8,
			    "C%d", (base + k) / 12 - 1);
	}
	for (i = 0; i < 10; i++) {
		k = i / 5 * 12 + black[i % 5];
		x = 12 + (i / 5 * 7 + bx[i % 5]) * w - w / 3 - 1;
		rbox(x, 58, w * 2 / 3, h * 3 / 5, 5, 0x0c0c12);
		rbox(x + 2, 58, w * 2 / 3 - 4, h * 3 / 5 - 7, 4, lit[k] ?
		     0xe0683a : 0x2c2e38);
	}
	for (i = 0; i < 18; i++) {		/* which key plays it */
		int m = i % 12, b = 0;

		for (k = 0; k < 5; k++)
			if (black[k] == m)
				b = 1, x = 12 + (i / 12 * 7 + bx[k]) * w;
		for (k = 0; k < 7; k++)
			if (white[k] == m)
				x = 12 + (i / 12 * 7 + k) * w + w / 2;
		mid(x, b ? 60 + h * 3 / 5 - 38 : 60 + h - 50, F_TEXT, b ?
		    0xb0b0c0 : 0x60606c, "%c", keys[i] >= 'a' ? keys[i] - 32 :
		    keys[i]);
	}
}

APP("Piano", 760, 330, 480, 220, 15, .draw = draw, .act = act,
    .every = every, .down = down, .move = move);
