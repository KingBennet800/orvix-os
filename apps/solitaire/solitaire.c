/* Klondike. Piles: 0 the stock, 1 what was turned, 2-5 up, 6-12 the rows. */
#include "kit.h"

struct pile { u8 n, up, c[32]; };		/* up: how many are face up */
static struct pile p[13], undo[60][13];
static int nundo, sp = -1, sn_, three, moves, won, cw, ch, gap;

#define RED(c)  ((c) / 13 & 1)
#define RANK(c) ((c) % 13)

static void keep(void)
{
	if (nundo == LEN(undo))
		memmove(undo, undo + 1, sizeof(undo[0]) * (unsigned)--nundo);
	memcpy(undo[nundo++], p, sizeof(p));
}

static void start(void)
{
	u8 d[52];
	int i, k = 0, j;

	load("three", &three, sizeof(three));
	deck(d, 52);
	memset(p, 0, sizeof(p));
	for (i = 0; i < 7; i++) {
		for (j = 0; j <= i; j++)
			p[6 + i].c[p[6 + i].n++] = d[k++];
		p[6 + i].up = 1;
	}
	while (k < 52)
		p[0].c[p[0].n++] = d[k++];
	nundo = moves = won = 0;
	sp = -1;
}

static int fits(int c, int to, int n)
{
	int t = p[to].n ? p[to].c[p[to].n - 1] : -1;

	if (to >= 6)
		return t < 0 ? RANK(c) == 12 : RED(c) != RED(t) &&
					       RANK(c) == RANK(t) - 1;
	if (to >= 2 && n == 1)
		return t < 0 ? !RANK(c) : c == t + 1 && c / 13 == t / 13;
	return 0;
}

static int move(int a, int n, int to)
{
	int i, c = p[a].c[p[a].n - n];

	if (a == to || !fits(c, to, n))
		return 0;
	keep();
	for (i = 0; i < n; i++)
		p[to].c[p[to].n++] = p[a].c[p[a].n - n + i];
	p[a].n = (u8)(p[a].n - n);
	p[to].up = (u8)(p[to].up + n);
	p[a].up = (u8)(p[a].up - MIN(p[a].up, n));
	if (a >= 6 && p[a].n && !p[a].up)
		p[a].up = 1;
	moves++;
	won = p[2].n + p[3].n + p[4].n + p[5].n == 52;
	return 1;
}

static int send(int a)				/* up, if it will go */
{
	int t;

	for (t = 2; p[a].n && t < 6; t++)
		if (move(a, 1, t))
			return 1;
	return 0;
}

static void draw_card(void)
{
	int i;

	keep();
	if (!p[0].n) {
		while (p[1].n)
			p[0].c[p[0].n++] = p[1].c[--p[1].n];
	} else {
		for (i = three ? 3 : 1; i-- && p[0].n; )
			p[1].c[p[1].n++] = p[0].c[--p[0].n];
	}
	moves++;
}

static void act(int k)
{
	int i, n;

	redraw();
	if (k == 'n')
		start();
	else if (k == 't') {
		three = !three;
		save("three", &three, sizeof(three));
	} else if (k == 'u' && nundo) {
		memcpy(p, undo[--nundo], sizeof(p));
		won = 0;
	} else if (k == 'a') {
		for (i = 1; i < 13; i++)
			if ((i == 1 || i > 5) && send(i))
				i = 0;
	}
	if (k == 'd' || k == ID) {
		draw_card();
		sp = -1;
		return;
	}
	if (k < ID) {
		sp = -1;
		return;
	}
	i = (k - ID) / 32;
	n = (k - ID) % 32;
	if (i > 12)
		return;
	if (sp >= 0) {
		int from = sp;

		sp = -1;
		if (from == i) {
			if (sn_ == 1)
				send(i);
			return;
		}
		if (move(from, sn_, i))
			return;
	}
	if (n && p[i].n >= n)
		sp = i, sn_ = n;
}

static void draw(void)
{
	int i, k, x, y;

	x = chip('n', 16, 10, "New", 0);
	x = chip('u', x, 10, "Undo", 0);
	x = chip('a', x, 10, "Send up", 0);
	chip('t', x, 10, three ? "Draw three" : "Draw one", 0);
	rsay(W - 18, 16, F_TEXT, C_TEXT2, "%d moves", moves);
	gap = 10;
	cw = MIN((W - 32 - 6 * gap) / 7, (H - 60) / 5 * 5 / 7);
	ch = cw * 7 / 5;
	x = (W - cw * 7 - gap * 6) / 2;
#define COL(i) (x + (i) * (cw + gap))
	card(COL(0), 52, cw, ch, p[0].n ? -1 : -2);
	zone(ID, COL(0), 52, cw, ch);
	if (!p[1].n)
		card(COL(1), 52, cw, ch, -2);
	for (i = MIN(p[1].n, three ? 3 : 1); i > 0; i--)
		card(COL(1) + (three ? (MIN(p[1].n, 3) - i) * 18 : 0), 52, cw,
		     ch, p[1].c[p[1].n - i]);
	k = three ? (MIN(p[1].n, 3) - 1) * 18 : 0;
	if (p[1].n) {
		zone(ID + 32 + 1, COL(1) + MAX(k, 0), 52, cw, ch);
		if (sp == 1)
			ring(COL(1) + k, 52, cw, ch, 7, 0xffb02e, 3);
	}
	for (i = 2; i < 6; i++) {
		card(COL(i + 1), 52, cw, ch, p[i].n ? p[i].c[p[i].n - 1] : -2);
		if (!p[i].n)
			mid(COL(i + 1) + cw / 2, 52 + ch / 2 - 10, F_BOLD,
			    C_TEXT3, "A");
		zone(ID + i * 32 + (p[i].n ? 1 : 0), COL(i + 1), 52, cw, ch);
		if (sp == i)
			ring(COL(i + 1), 52, cw, ch, 7, 0xffb02e, 3);
	}
	for (i = 6; i < 13; i++) {
		int down = p[i].n - p[i].up, open = 26, room;

		y = 52 + ch + 16;
		room = H - 12 - y - ch - down * 7;
		if (p[i].up > 1 && open * (p[i].up - 1) > room)
			open = MAX(room / (p[i].up - 1), 14);
		if (!p[i].n) {
			card(COL(i - 6), y, cw, ch, -2);
			zone(ID + i * 32, COL(i - 6), y, cw, H - y);
		}
		for (k = 0; k < p[i].n; k++) {
			card(COL(i - 6), y, cw, ch, k < down ? -1 : p[i].c[k]);
			if (k >= down) {
				zone(ID + i * 32 + p[i].n - k, COL(i - 6), y,
				     cw, ch);
				if (sp == i && p[i].n - k <= sn_)
					ring(COL(i - 6), y, cw, ch, 7,
					     0xffb02e, 3);
			}
			y += k < down ? 7 : open;
		}
	}
	if (won)
		ended("All four, up to the king", "That is not so common.");
}

APP("Solitaire", 660, 540, 480, 420, .start = start, .draw = draw, .act = act);
