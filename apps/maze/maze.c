/* A maze: every place can be reached, in just one way. */
#include "kit.h"

#define MOST 40
static u8 open[MOST * MOST], seen[MOST * MOST];	/* 1 right, 2 down */
static ox_u16 from[MOST * MOST];
static int gw, gh, me, level = 1, won, hint, steps;

static int can(int s, int d)		/* 0 up, right, down, left */
{
	return d == 0 ? s >= gw && open[s - gw] & 2 : d == 1 ? open[s] & 1 :
	       d == 2 ? open[s] & 2 : s % gw && open[s - 1] & 1;
}

static int go(int s, int d)
{
	return d == 0 ? s - gw : d == 1 ? s + 1 : d == 2 ? s + gw : s - 1;
}

static void start(void)
{
	static ox_u16 st[MOST * MOST];
	int n = 1, s, i, t, d, a, z;

	gw = MIN(8 + level * 2, MOST);
	gh = gw * 3 / 4;
	memset(open, 0, sizeof(open));
	memset(seen, 0, sizeof(seen));
	st[0] = 0;
	seen[0] = 1;
	while (n) {
		int way[4], k = 0;

		s = st[n - 1];
		if (s >= gw && !seen[s - gw]) way[k++] = 0;
		if (s % gw < gw - 1 && !seen[s + 1]) way[k++] = 1;
		if (s / gw < gh - 1 && !seen[s + gw]) way[k++] = 2;
		if (s % gw && !seen[s - 1]) way[k++] = 3;
		if (!k) {
			n--;
			continue;
		}
		d = way[rnd(k)];
		t = go(s, d);
		if (d == 1 || d == 2)
			open[s] |= (u8)d;
		else
			open[t] |= (u8)(d == 0 ? 2 : 1);
		seen[t] = 1;
		st[n++] = (ox_u16)t;
	}
	/* The way back from the end, for each place. */
	memset(seen, 0, sizeof(seen));
	st[0] = (ox_u16)(gw * gh - 1);
	seen[st[0]] = 1;
	for (a = 0, z = 1; a < z; a++)
		for (i = 0; i < 4; i++)
			if (can(st[a], i) && !seen[t = go(st[a], i)]) {
				seen[t] = 1;
				from[t] = st[a];
				st[z++] = (ox_u16)t;
			}
	memset(seen, 0, sizeof(seen));
	seen[0] = 1;
	me = won = hint = steps = 0;
}

static void begin(void)
{
	load("level", &level, sizeof(level));
	start();
}

static void walk(int d)
{
	int i, k;

	while (can(me, d)) {
		me = go(me, d);
		seen[me] = 1;
		steps++;
		if (me == gw * gh - 1) {
			won = 1;
			return;
		}
		for (k = i = 0; i < 4; i++)
			k += can(me, i);
		if (k > 2)
			return;
	}
}

static void act(int k)
{
	redraw();
	if (k == 'n' || (won && k == ' ')) {
		level += won;
		save("level", &level, sizeof(level));
		start();
		return;
	}
	if (k == 'r') {
		level = 1;
		start();
	}
	if (k == 'h')
		hint = 60;
	if (!won && (k == OX_UP || k == OX_RIGHT || k == OX_DOWN ||
		     k == OX_LEFT))
		walk(k == OX_UP ? 0 : k == OX_RIGHT ? 1 : k == OX_DOWN ? 2 : 3);
}

static void move(int x, int y)
{
	int i, c = (x - GX) / GS, r = (y - GY) / GS;

	for (i = 0; !won && x >= GX && y >= GY && i < 4; i++)
		if (can(me, i) && go(me, i) == r * gw + c && c < gw) {
			me = go(me, i);
			seen[me] = 1;
			steps++;
			won = me == gw * gh - 1;
			redraw();
			return;
		}
}

static void every(void)
{
	if (hint && !--hint)
		redraw();
}

static void draw(void)
{
	int i, x = chip('n', 16, 12, "Another", 0), s;
	u32 ink = C_TEXT;

	x = chip('r', x, 12, "Smallest", 0);
	chip('h', x, 12, "Help", hint > 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "Level %d   %d steps", level, steps);
	grid(0, gw, gh, 54, H - 16);
	for (i = 0; i < gw * gh; i++) {
		if (seen[i])
			box(CX(i % gw), CY(i / gw), GS, GS, mix(C_BACK, C_ACC,
			    40));
	}
	rbox(CX(gw - 1) + 3, CY(gh - 1) + 3, GS - 6, GS - 6, 4, 0x3fb56b);
	for (s = me; hint && s != gw * gh - 1; s = from[s])
		line(CX(s % gw) + GS / 2, CY(s / gw) + GS / 2,
		     CX(from[s] % gw) + GS / 2, CY(from[s] / gw) + GS / 2, 3,
		     0x3fb56b);
	ring(GX - 1, GY - 1, GS * gw + 3, GS * gh + 3, 2, ink, 2);
	for (i = 0; i < gw * gh; i++) {
		if (!(open[i] & 1) && i % gw < gw - 1)
			box(CX(i % gw + 1), CY(i / gw), 2, GS + 2, ink);
		if (!(open[i] & 2) && i / gw < gh - 1)
			box(CX(i % gw), CY(i / gw + 1), GS + 2, 2, ink);
	}
	disc(CX(me % gw) + GS / 2 + 1, CY(me / gw) + GS / 2 + 1, MAX(GS / 3, 3),
	     C_ACC);
	if (won)
		ended("Out", "The next one is a little larger.");
}

APP("Maze", 580, 500, 420, 380, 50, .start = begin, .draw = draw, .act = act,
    .every = every, .move = move);
