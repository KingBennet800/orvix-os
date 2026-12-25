/* Sudoku: made here, and with only one answer. */
#include "kit.h"

static struct { u8 v[81], given[81], full[81]; ox_u16 note[81];
		int level, helped, secs; } g;
static int at = 40, notes, won;
static ox_u16 row[9], col[9], sq[9];
static u32 since;

#define BOX(i) ((i) / 27 * 3 + (i) % 9 / 3)

static void mark(int i, int v, int on)
{
	ox_u16 b = (ox_u16)(1 << v);

	if (on)
		row[i / 9] |= b, col[i % 9] |= b, sq[BOX(i)] |= b;
	else
		row[i / 9] &= (ox_u16)~b, col[i % 9] &= (ox_u16)~b,
		sq[BOX(i)] &= (ox_u16)~b;
}

/* How many answers, up to `most`. The square with the fewest choices first. */
static int solve(u8 *v, int most, int mixed)
{
	int i, k, n, least = 10, s = -1, sum = 0;
	u8 try[9];

	for (i = 0; i < 81; i++) {
		int f;

		if (v[i])
			continue;
		f = ~(row[i / 9] | col[i % 9] | sq[BOX(i)]) & 0x3fe;
		for (n = 0; f; f &= f - 1)
			n++;
		if (n < least)
			least = n, s = i;
	}
	if (s < 0)
		return 1;
	for (i = 0; i < 9; i++)
		try[i] = (u8)(i + 1);
	if (mixed)
		shuffle(try, 9);
	for (i = 0; i < 9; i++) {
		k = try[i];
		if ((row[s / 9] | col[s % 9] | sq[BOX(s)]) >> k & 1)
			continue;
		v[s] = (u8)k;
		mark(s, k, 1);
		n = solve(v, most - sum, mixed);
		mark(s, k, 0);
		if (n && mixed)
			return 1;
		v[s] = 0;
		sum += n;
		if (sum >= most)
			break;
	}
	return sum;
}

static void again(const u8 *v)
{
	int i;

	memset(row, 0, sizeof(row));
	memset(col, 0, sizeof(col));
	memset(sq, 0, sizeof(sq));
	for (i = 0; i < 81; i++)
		if (v[i])
			mark(i, v[i], 1);
}

static void make(void)
{
	u8 order[81], t[81];
	int i, left = 81, want = g.level == 0 ? 42 : g.level == 1 ? 33 : 26;

	memset(g.v, 0, 81);
	again(g.v);
	solve(g.v, 1, 1);
	memcpy(g.full, g.v, 81);
	deck(order, 81);
	for (i = 0; i < 81 && left > want; i++) {
		int s = order[i], was = g.v[s];

		g.v[s] = 0;
		memcpy(t, g.v, 81);
		again(t);
		if (solve(t, 2, 0) > 1)
			g.v[s] = (u8)was;
		else
			left--;
	}
	memcpy(g.given, g.v, 81);
	memset(g.note, 0, sizeof(g.note));
	g.helped = g.secs = won = 0;
	save("game", &g, sizeof(g));
}

static void start(void)
{
	if (!load("game", &g, sizeof(g)) || !memcmp(g.v, g.full, 81))
		make();
	since = ox->ms();
}

static void put(int v)
{
	if (g.given[at] || won)
		return;
	if (notes && v) {
		g.v[at] = 0;
		g.note[at] ^= (ox_u16)(1 << v);
	} else {
		g.v[at] = (u8)(g.v[at] == v ? 0 : v);
		g.note[at] = 0;
	}
	won = !memcmp(g.v, g.full, 81);
	save("game", &g, sizeof(g));
}

static void act(int k)
{
	redraw();
	if (k >= ID && k < ID + 81)
		at = k - ID;
	else if (k >= '1' && k <= '9')
		put(k - '0');
	else if (k == '0' || k == '\b' || k == OX_DELETE)
		put(0);
	else if (k == OX_LEFT)
		at = at % 9 ? at - 1 : at + 8;
	else if (k == OX_RIGHT)
		at = at % 9 < 8 ? at + 1 : at - 8;
	else if (k == OX_UP)
		at = (at + 72) % 81;
	else if (k == OX_DOWN)
		at = (at + 9) % 81;
	else if (k == 'n')
		make();
	else if (k == 'l') {
		g.level = (g.level + 1) % 3;
		make();
	} else if (k == 'p')
		notes = !notes;
	else if (k == 'h' && !won) {
		int i, s = -1;

		if (g.v[at] != g.full[at])
			s = at;
		for (i = 0; i < 81 && s < 0; i++)
			if (g.v[i] != g.full[i])
				s = i;
		if (s >= 0) {
			at = s;
			g.v[s] = 0;
			i = notes;
			notes = 0;
			put(g.full[s]);
			notes = i;
			g.helped++;
		}
	}
}

static int clash(int i)
{
	int k;

	for (k = 0; k < 81; k++)
		if (k != i && g.v[k] == g.v[i] && (k / 9 == i / 9 ||
		    k % 9 == i % 9 || BOX(k) == BOX(i)))
			return 1;
	return 0;
}

static void every(void)
{
	if (ox->ms() - since < 1000 || won)
		return;
	since += 1000;
	g.secs++;
	redraw();
}

static void draw(void)
{
	static const char *const lv[3] = { "Gentle", "Middling", "Hard" };
	int i, k, x = 16, s;

	x = chip('n', x, 12, "New", 0);
	x = chip('l', x, 12, lv[g.level], 0);
	x = chip('p', x, 12, "Notes", notes);
	chip('h', x, 12, "Help", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT2, "%d:%02d", g.secs / 60, g.secs % 60);
	grid(ID, 9, 9, 54, H - 62);
	rbox(GX - 3, GY - 3, GS * 9 + 6, GS * 9 + 6, 6, C_TEXT2);
	for (i = 0; i < 81; i++) {
		int cx = CX(i % 9) + (i % 9 % 3 == 0), cy = CY(i / 9) +
			(i / 9 % 3 == 0), same = g.v[i] && g.v[i] == g.v[at];

		box(cx, cy, GS - 1 - (i % 9 % 3 == 0), GS - 1 -
		    (i / 9 % 3 == 0), i == at ? mix(C_BACK, C_ACC, 110) :
		    same ? mix(C_BACK, C_ACC, 60) : i / 9 == at / 9 ||
		    i % 9 == at % 9 || BOX(i) == BOX(at) ? C_FIELD : C_BACK);
		if (g.v[i])
			mid(CX(i % 9) + GS / 2, CY(i / 9) + GS / 2 - 13,
			    F_TITLE, clash(i) ? 0xe0402f : g.given[i] ? C_TEXT :
			    C_ACCT, "%d", g.v[i]);
		else
			for (k = 1; k < 10; k++)
				if (g.note[i] >> k & 1)
					disc(CX(i % 9) + GS * ((k - 1) % 3 * 2 +
					     1) / 6, CY(i / 9) + GS * ((k - 1) /
					     3 * 2 + 1) / 6, 3, C_TEXT3);
	}
	s = (W - 32) / 9;
	for (i = 0; i < 9; i++) {
		char t[2] = { (char)('1' + i), 0 };

		btn('1' + i, 16 + i * s, H - 48, s - 5, 36, t, 0);
	}
	if (won) {
		char t[48];

		ox->format(t, sizeof(t), g.helped ? "%d:%02d, with help %d "
			   "times" : "%d:%02d, all by yourself", g.secs / 60,
			   g.secs % 60, g.helped);
		ended("Solved", t);
	}
}

APP("Sudoku", 460, 560, 380, 460, 250, .start = start, .draw = draw,
    .act = act, .every = every);
