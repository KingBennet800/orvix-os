/* FreeCell. Piles: 0-3 free, 4-7 up, 8-15 the rows. */
#include "kit.h"

struct pile { u8 n, c[27]; };
static struct pile p[16], undo[80][16];
static int nundo, sp = -1, many, moves, won;
static u8 dealt[52];

#define RED(c)  ((c) / 13 & 1)
#define RANK(c) ((c) % 13)
#define TOP(i)  (p[i].n ? p[i].c[p[i].n - 1] : -1)

static void lay(void)
{
	int i;

	memset(p, 0, sizeof(p));
	for (i = 0; i < 52; i++) {
		struct pile *q = &p[8 + i % 8];

		q->c[q->n++] = dealt[i];
	}
	nundo = moves = won = 0;
	sp = -1;
}

static void start(void)
{
	deck(dealt, 52);
	lay();
}

static int fits(int c, int to)
{
	int t = TOP(to);

	if (to < 4)
		return t < 0;
	if (to < 8)
		return t < 0 ? !RANK(c) : c == t + 1 && c / 13 == t / 13;
	return t < 0 || (RED(c) != RED(t) && RANK(c) == RANK(t) - 1);
}

static int move(int a, int n, int to)
{
	int i, room = 1;

	if (a == to || p[a].n < n || !fits(p[a].c[p[a].n - n], to))
		return 0;
	for (i = 0; i < 4; i++)
		room += !p[i].n;
	for (i = 8; i < 16; i++)
		if (!p[i].n && i != to)
			room *= 2;
	if (n > (to < 8 ? 1 : room))
		return 0;
	if (nundo == LEN(undo))
		memmove(undo, undo + 1, sizeof(undo[0]) * (unsigned)--nundo);
	memcpy(undo[nundo++], p, sizeof(p));
	for (i = 0; i < n; i++)
		p[to].c[p[to].n++] = p[a].c[p[a].n - n + i];
	p[a].n = (u8)(p[a].n - n);
	moves++;
	won = p[4].n + p[5].n + p[6].n + p[7].n == 52;
	return 1;
}

static int send(int a)
{
	int t;

	for (t = 4; p[a].n && t < 8; t++)
		if (move(a, 1, t))
			return 1;
	return 0;
}

static int run(int i)			/* how many go together */
{
	int k = p[i].n - 1, n = 1;

	while (k > 0 && RED(p[i].c[k]) != RED(p[i].c[k - 1]) &&
	       RANK(p[i].c[k]) == RANK(p[i].c[k - 1]) - 1)
		k--, n++;
	return n;
}

static void act(int k)
{
	int i, n, was;

	redraw();
	if (k == 'n')
		start();
	else if (k == 'r')
		lay();
	else if (k == 'u' && nundo) {
		memcpy(p, undo[--nundo], sizeof(p));
		won = 0;
	} else if (k == 'a') {
		for (i = 0; i < 16; i++)
			if ((i < 4 || i > 7) && send(i))
				i = -1;
	}
	was = sp;
	sp = -1;
	if (k < ID)
		return;
	i = (k - ID) / 32;
	n = (k - ID) % 32;
	if (was >= 0) {
		if (was == i) {
			if (many == 1 && !send(i))
				for (n = 0; i > 7 && n < 4; n++)
					if (move(i, 1, n))
						break;
			return;
		}
		if (move(was, many, i))
			return;
		/* A row onto a row: as much of it as would fit. */
		for (n = run(was); was > 7 && i > 7 && p[i].n && n; n--)
			if (move(was, n, i))
				return;
		n = (k - ID) % 32;
	}
	if (n && p[i].n && (i < 8 ? i < 4 : n <= run(i)))
		sp = i, many = n;
}

static void draw(void)
{
	int i, k, x, y, cw, ch, gap = 8;

	x = chip('n', 16, 10, "New", 0);
	x = chip('r', x, 10, "Again", 0);
	x = chip('u', x, 10, "Undo", 0);
	chip('a', x, 10, "Send up", 0);
	rsay(W - 18, 16, F_TEXT, C_TEXT2, "%d moves", moves);
	cw = MIN((W - 32 - 7 * gap) / 8, (H - 60) / 5 * 5 / 7);
	ch = cw * 7 / 5;
	x = (W - cw * 8 - gap * 7) / 2;
	for (i = 0; i < 8; i++) {
		int cx = x + i * (cw + gap);

		card(cx, 52, cw, ch, p[i].n ? TOP(i) : -2);
		if (i > 3 && !p[i].n)
			mid(cx + cw / 2, 52 + ch / 2 - 10, F_BOLD, C_TEXT3,
			    "A");
		if (sp == i)
			ring(cx, 52, cw, ch, 7, 0xffb02e, 3);
		zone(ID + i * 32 + !!p[i].n, cx, 52, cw, ch);
	}
	for (i = 8; i < 16; i++) {
		int cx = x + (i - 8) * (cw + gap), open = 26;

		y = 52 + ch + 16;
		k = H - 12 - y - ch;
		if (p[i].n > 1 && open * (p[i].n - 1) > k)
			open = MAX(k / (p[i].n - 1), 14);
		if (!p[i].n)
			card(cx, y, cw, ch, -2);
		zone(ID + i * 32, cx, y, cw, H - y);
		for (k = 0; k < p[i].n; k++, y += open) {
			card(cx, y, cw, ch, p[i].c[k]);
			zone(ID + i * 32 + p[i].n - k, cx, y, cw, ch);
			if (sp == i && p[i].n - k <= many)
				ring(cx, y, cw, ch, 7, 0xffb02e, 3);
		}
	}
	if (won)
		ended("Done", "Every card is where it belongs.");
}

APP("Freecell", 680, 560, 500, 440, .start = start, .draw = draw, .act = act);
