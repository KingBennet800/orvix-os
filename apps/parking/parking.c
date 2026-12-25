/* A crowded parking lot. The levels are made at random and solved, breadth
 * first, and the ones that take long are kept. */
#include "kit.h"

struct car { u8 r, c, len, up; };
static struct car car[14], first[14];
static int cars, sel = -1, moves, least, level = 1, won, grabx, graby, moved;
static int making;

#define SEEN 16384
static u64 *seen;
static struct q { u8 at[14]; short d; } *queue;

static void paint(const u8 *at, u8 *g)
{
	int i, k;

	memset(g, 0, 36);
	for (i = 0; i < cars; i++)
		for (k = 0; k < car[i].len; k++)
			g[car[i].up ? (at[i] + k) * 6 + car[i].c :
			  car[i].r * 6 + at[i] + k] = (u8)(i + 1);
}

static int known(const u8 *at)
{
	u64 v = 1;
	u32 h;
	int i;

	for (i = 0; i < cars; i++)
		v = v * 5 + at[i];
	h = (u32)(v ^ v >> 29) * 2654435761u >> 18;
	while (seen[h]) {
		if (seen[h] == v)
			return 1;
		h = (h + 1) & (SEEN - 1);
	}
	seen[h] = v;
	return 0;
}

static int solve(void)			/* moves, or 0: there is no way */
{
	int a = 0, z = 1, i, k;
	u8 g[36];

	memset(seen, 0, SEEN * 8);
	memset(&queue[0], 0, sizeof(queue[0]));
	for (i = 0; i < cars; i++)
		queue[0].at[i] = car[i].up ? car[i].r : car[i].c;
	known(queue[0].at);
	for (; a < z; a++) {
		struct q *q = &queue[a];

		if (q->at[0] == 4)
			return q->d;
		paint(q->at, g);
		for (i = 0; i < cars; i++)
			for (k = -1; k < 2; k += 2) {
				int p = q->at[i];

				for (;;) {
					int e = k < 0 ? p - 1 : p + car[i].len;
					struct q *n = &queue[z];

					if (e < 0 || e > 5 || g[car[i].up ?
					    e * 6 + car[i].c : car[i].r * 6 + e])
						break;
					p += k;
					*n = *q;
					n->at[i] = (u8)p;
					n->d = (short)(q->d + 1);
					if (!known(n->at) && ++z > SEEN * 3 / 4)
						return 0;
				}
			}
	}
	return 0;
}

static int scatter(void)
{
	int i, k, want = 8 + rnd(4), tries;
	u8 g[36];

	memset(g, 0, 36);
	car[0] = (struct car){ 2, (u8)rnd(2), 2, 0 };
	g[12 + car[0].c] = g[13 + car[0].c] = 1;
	for (cars = 1, tries = 0; cars < want && tries < 200; tries++) {
		struct car c = { (u8)rnd(6), (u8)rnd(6),
				 (u8)(rnd(3) ? 2 : 3), (u8)rnd(2) };

		if ((!c.up && c.r == 2) || (c.up ? c.r : c.c) + c.len > 6)
			continue;
		for (k = 0; k < c.len && !g[c.up ? (c.r + k) * 6 + c.c :
					    c.r * 6 + c.c + k]; k++)
			;
		if (k < c.len)
			continue;
		for (i = 0; i < c.len; i++)
			g[c.up ? (c.r + i) * 6 + c.c : c.r * 6 + c.c + i] = 1;
		car[cars++] = c;
	}
	return solve();
}

static void every(void)			/* a few at a time, until one is good */
{
	int i, v, want = MIN(5 + level, 16);
	static struct car good[14];
	static int ngood, tries;

	if (!making)
		return;
	if (making == 1)
		least = tries = 0;
	making = 2;
	for (i = 0; i < 6; i++) {
		v = scatter();
		if (v > least && v <= want + 4) {
			least = v;
			ngood = cars;
			memcpy(good, car, sizeof(car));
		}
		tries++;
		if (least >= want || (tries > 90 && least)) {
			cars = ngood;
			memcpy(car, good, sizeof(car));
			memcpy(first, car, sizeof(car));
			making = moves = won = 0;
			sel = -1;
			redraw();
			return;
		}
	}
}

static void begin(void)
{
	seen = ox->alloc(SEEN * 8);
	queue = ox->alloc((SEEN * 3 / 4 + 40) * (int)sizeof(*queue));
	load("level", &level, sizeof(level));
	making = 1;
}

static int slide(int i, int by)
{
	u8 at[14], g[36];
	int k, p, e, did = 0;

	for (k = 0; k < cars; k++)
		at[k] = car[k].up ? car[k].r : car[k].c;
	paint(at, g);
	p = at[i];
	while (by) {
		k = by < 0 ? -1 : 1;
		e = k < 0 ? p - 1 : p + car[i].len;
		if (e < 0 || e > 5 || g[car[i].up ? e * 6 + car[i].c :
					car[i].r * 6 + e])
			break;
		p += k;
		by -= k;
		did = 1;
	}
	*(car[i].up ? &car[i].r : &car[i].c) = (u8)p;
	if (!i && p == 4 && did)
		won = 1;
	return did;
}

static void act(int k)
{
	int d = 0;

	redraw();
	if (making)
		return;
	if (k == 'n' || (won && k == ' ')) {
		level += won;
		save("level", &level, sizeof(level));
		making = 1;
		return;
	}
	if (k == 'r') {
		memcpy(car, first, sizeof(car));
		moves = won = 0;
	}
	if (k >= ID && k < ID + cars && !won) {
		sel = k - ID;
		grabx = mx, graby = my;
		moved = 0;
	}
	if (sel < 0 || won)
		return;
	if (k == (car[sel].up ? OX_UP : OX_LEFT))
		d = -1;
	if (k == (car[sel].up ? OX_DOWN : OX_RIGHT))
		d = 1;
	if (d && slide(sel, d))
		moves++;
}

static void move(int x, int y)
{
	int d;

	if (sel < 0 || won || making)
		return;
	d = car[sel].up ? y - graby : x - grabx;
	d = (d + sgn(d) * GS / 2) / GS;
	if (!d || !slide(sel, d))
		return;
	if (car[sel].up)
		graby += d * GS;
	else
		grabx += d * GS;
	moves += !moved;
	moved = 1;
	redraw();
}

static void draw(void)
{
	int i, x = chip('r', 16, 12, "Again", 0);

	chip('n', x, 12, "Another", 0);
	if (making) {
		mid(W / 2, H / 2 - 10, F_TEXT, C_TEXT2, "Parking the cars...");
		return;
	}
	rsay(W - 18, 18, F_BOLD, C_TEXT, "Level %d   %d of %d", level, moves,
	     least);
	grid(0, 6, 6, 60, H - 20);
	rbox(GX - 8, GY - 8, GS * 6 + 16, GS * 6 + 16, 12, 0x4a505c);
	box(GX + GS * 6, CY(2), 10, GS, C_BACK);
	for (i = 0; i < 36; i++)
		rbox(CX(i % 6) + 2, CY(i / 6) + 2, GS - 4, GS - 4, 5, 0x5a616f);
	for (i = 0; i < cars; i++) {
		struct car *c = &car[i];
		int cx = CX(c->c) + 4, cy = CY(c->r) + 4,
		    w = (c->up ? 1 : c->len) * GS - 8,
		    h = (c->up ? c->len : 1) * GS - 8;
		u32 k = i ? hsv(35 + i * 67 % 290, 110, 225) : 0xe83a3a;

		rbox(cx, cy + 2, w, h, GS / 5, 0x2c3038);
		rbox(cx, cy, w, h, GS / 5, k);
		if (c->up) {
			rbox(cx + 7, cy + h / 4, w - 14, h / 6, 4, 0x2f3a4a);
			rbox(cx + 7, cy + h * 3 / 4, w - 14, h / 10, 3,
			     0x2f3a4a);
		} else {
			rbox(cx + w * 7 / 12, cy + 7, w / 6, h - 14, 4,
			     0x2f3a4a);
			rbox(cx + w / 7, cy + 7, w / 10, h - 14, 3, 0x2f3a4a);
		}
		if (i == sel)
			ring(cx - 1, cy - 1, w + 2, h + 2, GS / 5, 0xffffff, 2);
		zone(ID + i, cx, cy, w, h);
	}
	if (won)
		ended("Out it goes", moves <= least ? "In no more moves than "
		      "it takes." : "The next one is waiting.");
}

APP("Parking", 440, 500, 340, 390, 30, .start = begin, .draw = draw,
    .act = act, .move = move, .every = every);
