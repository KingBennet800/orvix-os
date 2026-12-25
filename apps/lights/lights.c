/* Lights out. A level is made by pressing, so what was pressed solves it. */
#include "kit.h"

#define N 5
static u8 on[N * N], need[N * N];
static int level = 1, presses, least, won, hint = -1;

static void press(int s)
{
	static const signed char dy[5] = { 0, 0, 0, 1, -1 },
				 dx[5] = { 0, 1, -1, 0, 0 };
	int i;

	for (i = 0; i < 5; i++) {
		int y = s / N + dy[i], x = s % N + dx[i];

		if (y >= 0 && x >= 0 && y < N && x < N)
			on[y * N + x] ^= 1;
	}
	need[s] ^= 1;
}

/* Two patterns change nothing, so there are four ways: the shortest. */
static void shorten(void)
{
	static const char quiet[3][26] = { "1010110101000001010110101",
		"1101100000110110000011011", "0111010101110111010101110" };
	int i, k, n, top = -1;

	for (least = i = 0; i < N * N; i++)
		least += need[i];
	for (k = 0; k < 3; k++) {
		for (n = i = 0; i < N * N; i++)
			n += need[i] ^ (quiet[k][i] - '0');
		if (n < least)
			least = n, top = k;
	}
	for (i = 0; top >= 0 && i < N * N; i++)
		need[i] ^= (u8)(quiet[top][i] - '0');
}

static void make(void)
{
	u8 d[N * N];
	int i;

	do {
		memset(on, 0, sizeof(on));
		memset(need, 0, sizeof(need));
		deck(d, N * N);
		for (i = 0; i < MIN(level + 2, 15); i++)
			press(d[i]);
		shorten();
	} while (!least);
	presses = won = 0;
	hint = -1;
}

static void start(void)
{
	load("level", &level, sizeof(level));
	make();
}

static void act(int k)
{
	int i;

	redraw();
	if (k == 'n' || (won && k == ' ')) {
		if (won) {
			level++;
			save("level", &level, sizeof(level));
		}
		make();
		return;
	}
	if (k == 'h') {
		shorten();
		i = least;
		for (hint = 0; hint < N * N && !need[hint]; hint++)
			;
		least = i;
	}
	k -= ID;
	if (k < 0 || k >= N * N || won)
		return;
	press(k);
	hint = -1;
	presses++;
	ox->beep(on[k] ? 520 : 340, 40);
	for (won = 1, i = 0; i < N * N; i++)
		if (on[i])
			won = 0;
}

static void draw(void)
{
	int i, x = chip('n', 16, 12, "Another", 0), p;
	static int must;

	if (!presses)
		must = least;
	chip('h', x, 12, "Help", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "Level %d   %d of %d", level, presses,
	     must);
	grid(ID, N, N, 54, H - 14);
	p = GS / 14 + 1;
	for (i = 0; i < N * N; i++) {
		int cx = CX(i % N) + p, cy = CY(i / N) + p, s = GS - 2 * p;

		if (on[i])
			abox(cx - 3, cy - 3, s + 6, s + 6, s / 5 + 3, 0xffb52e,
			     70);
		rbox(cx, cy, s, s, s / 5, on[i] ? 0xffc64a : 0x34343e);
		abox(cx + s / 8, cy + s / 10, s * 3 / 4, s / 4, s / 8, 0xffffff,
		     on[i] ? 110 : 18);
		if (i == hint)
			ring(cx, cy, s, s, s / 5, 0x3d8df0, 4);
	}
	if (won)
		ended("All dark", presses <= must ? "And in no more than it takes."
		      : "On to the next.");
}

APP("Lights Out", 420, 470, 320, 360, .start = start, .draw = draw, .act = act);
