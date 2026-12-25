/* Crates. A room is made backwards, from its end: the crates begin on their
 * marks and are pulled away, so there is always a way. */
#include "kit.h"

#define GW 9
#define GH 8
#define WALL 1
#define MARK 2
#define CRATE 4

static u8 b[GW * GH], first[GW * GH], undo[400][5];
static int me, first_me, n, steps, room = 1, won, face = 1;
static u32 seed;
static const signed char dir[4] = { -1, 1, -GW, GW };

static int r(int k)
{
	seed = seed * 1103515245 + 12345;
	return (int)((seed >> 16 & 0x7fff) % (u32)k);
}

static void reach(int from, u8 *to)
{
	u8 q[GW * GH];
	int a = 0, z = 0, i;

	memset(to, 0, GW * GH);
	q[z++] = (u8)from;
	to[from] = 1;
	while (a < z) {
		int s = q[a++];

		for (i = 0; i < 4; i++) {
			int t = s + dir[i];

			if (!to[t] && !(b[t] & (WALL | CRATE)))
				to[t] = 1, q[z++] = (u8)t;
		}
	}
}

/* How far the crates are from the marks, or 0 if it is no good. */
static int make(int crates)
{
	int i, k, far = 0, s = GW * (GH / 2) + GW / 2, at[6];
	u8 can[GW * GH];

	for (i = 0; i < GW * GH; i++)
		b[i] = WALL;
	for (i = 0; i < 60; i++) {		/* a cave */
		int t = s + dir[r(4)];

		if (t % GW == 0 || t % GW == GW - 1 || t < GW ||
		    t >= GW * (GH - 1))
			continue;
		s = t;
		b[s] = 0;
		if (!r(3)) {
			t = s + dir[r(4)];
			if (t % GW && t % GW < GW - 1 && t >= GW &&
			    t < GW * (GH - 1))
				b[t] = 0;
		}
	}
	for (i = 0; i < crates; i++) {
		for (k = 0; k < 200; k++) {
			s = r(GW * GH);
			if (!b[s])
				break;
		}
		if (k == 200)
			return 0;
		b[s] = MARK | CRATE;
		at[i] = s;
	}
	for (k = 0; k < 200 && b[s = r(GW * GH)]; k++)
		;
	if (b[s])
		return 0;
	me = s;
	for (k = 0; k < 500; k++) {
		int c = r(crates), d = dir[r(4)], p = at[c] + d, pull = 1 + r(4);

		reach(me, can);
		if (p < 0 || p >= GW * GH || !can[p])
			continue;
		while (pull-- && !(b[p + d] & (WALL | CRATE))) {
			b[at[c]] &= (u8)~CRATE;
			at[c] = p;
			b[p] |= CRATE;
			p += d;
			me = p;
		}
	}
	for (i = 0; i < crates; i++) {
		int near = 99, t;

		if (b[at[i]] & MARK)
			return 0;
		for (t = 0; t < GW * GH; t++)
			if (b[t] & MARK)
				near = MIN(near, absi(t % GW - at[i] % GW) +
					   absi(t / GW - at[i] / GW));
		far += near;
	}
	return far;
}

static void start(void)
{
	int i, top = 0, v, crates = room < 3 ? 2 : room < 12 ? 3 : 4;
	u8 keep[GW * GH];
	int km = 0;

	seed = (u32)room * 7919 + 77;
	for (i = 0; i < 60 || !top; i++) {
		v = make(crates);
		if (v > top) {
			top = v;
			memcpy(keep, b, sizeof(b));
			km = me;
		}
	}
	memcpy(b, keep, sizeof(b));
	me = km;
	memcpy(first, b, sizeof(b));
	first_me = me;
	n = steps = won = 0;
}

static void begin(void)
{
	load("room", &room, sizeof(room));
	start();
}

static void act(int k)
{
	int d = k == OX_LEFT ? 0 : k == OX_RIGHT ? 1 : k == OX_UP ? 2 :
		k == OX_DOWN ? 3 : -1, t, i;

	redraw();
	if (k == 'r') {
		memcpy(b, first, sizeof(b));
		me = first_me;
		n = steps = won = 0;
	} else if (k == 'n' || (won && k == ' ')) {
		room++;
		save("room", &room, sizeof(room));
		start();
		return;
	} else if (k == 'b' && room > 1) {
		room--;
		start();
	} else if (k == 'u' && n) {
		u8 *q = undo[--n];

		me = q[0];
		if (q[1]) {
			b[q[2]] &= (u8)~CRATE;
			b[q[1]] |= CRATE;
		}
		steps--;
		won = 0;
	}
	if (k >= ID && k < ID + GW * GH) {	/* beside it, in a line */
		i = k - ID;
		d = i / GW == me / GW ? i < me ? 0 : 1 : i % GW == me % GW ?
		    i < me ? 2 : 3 : -1;
	}
	if (d < 0 || won)
		return;
	if (d < 2)
		face = d;
	t = me + dir[d];
	if (b[t] & WALL)
		return;
	if (n == LEN(undo))
		memmove(undo, undo + 1, sizeof(undo[0]) * (unsigned)--n);
	memset(undo[n], 0, 5);
	undo[n][0] = (u8)me;
	if (b[t] & CRATE) {
		int z = t + dir[d];

		if (b[z] & (WALL | CRATE))
			return;
		b[t] &= (u8)~CRATE;
		b[z] |= CRATE;
		undo[n][1] = (u8)t;
		undo[n][2] = (u8)z;
		if (b[z] & MARK)
			ox->beep(620, 50);
	}
	n++;
	steps++;
	me = t;
	for (won = 1, i = 0; i < GW * GH; i++)
		if ((b[i] & (MARK | CRATE)) == MARK)
			won = 0;
}

static void draw(void)
{
	int i, x = 16, u;

	x = chip('r', x, 12, "Again", 0);
	x = chip('u', x, 12, "Undo", 0);
	x = chip('b', x, 12, "<", 0);
	chip('n', x, 12, ">", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "Room %d   %d steps", room, steps);
	grid(ID, GW, GH, 54, H - 14);
	u = GS;
	for (i = 0; i < GW * GH; i++) {
		int cx = CX(i % GW), cy = CY(i / GW), k, in = 0;

		for (k = 0; k < 9; k++) {	/* a wall that is seen */
			int y = i / GW + k / 3 - 1, z = i % GW + k % 3 - 1;

			in |= y >= 0 && z >= 0 && y < GH && z < GW &&
			      !(b[y * GW + z] & WALL);
		}
		if (b[i] & WALL) {
			if (in) {
				rbox(cx, cy, u, u, u / 8, 0x5a6478);
				rbox(cx + 1, cy + 1, u - 2, u - u / 6, u / 9,
				     0x78849c);
			}
			continue;
		}
		box(cx, cy, u, u, mix(C_FIELD, C_CHIP, (i / GW + i) % 2 * 120));
		if (b[i] & MARK)
			ring(cx + u / 4, cy + u / 4, u / 2, u / 2, u / 4,
			     0xf0603d, 3);
		if (b[i] & CRATE) {
			u32 c = b[i] & MARK ? 0x5fb56a : 0xd9a05a;

			rbox(cx + 3, cy + 3, u - 6, u - 6, 5, mix(c, 0, 90));
			rbox(cx + 6, cy + 6, u - 12, u - 12, 3, c);
			line(cx + 8, cy + 8, cx + u - 9, cy + u - 9, 3,
			     mix(c, 0, 60));
			line(cx + u - 9, cy + 8, cx + 8, cy + u - 9, 3,
			     mix(c, 0, 60));
		}
		if (i == me) {
			int e = face ? u / 12 : -u / 12;

			rbox(cx + u / 4, cy + u / 2, u / 2, u * 2 / 5, u / 8,
			     0x2f6fe0);
			disc(cx + u / 2, cy + u / 3, u / 5, 0xffd2a8);
			disc(cx + u / 2 + e - u / 12, cy + u / 3, 2, 0x26262e);
			disc(cx + u / 2 + e + u / 12, cy + u / 3, 2, 0x26262e);
		}
	}
	if (won) {
		char t[40];

		ox->format(t, sizeof(t), "%d steps. On to the next?", steps);
		ended("Everything in its place", t);
	}
}

APP("Crates", 520, 520, 400, 400, .start = begin, .draw = draw, .act = act);
