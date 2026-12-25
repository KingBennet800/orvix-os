/* Chess: alpha and beta over what is on the board, with exchanges followed
 * to their end. */
#include "kit.h"

struct pos { signed char b[64]; u8 cast, ep; signed char side; };
struct mv { u8 a, b, kind; };			/* kind: 1 castle, 2 ep, 3 queen */

static struct pos p, back[200];
static struct mv last, can[256];
static int plies, sel = -1, ncan, level = 1, thinking, over;
static u32 looked;
static const short worth[7] = { 0, 100, 320, 330, 500, 900, 20000 };

static int hit(const struct pos *q, int s, int by)
{
	static const signed char n[8][2] = { {1,2},{2,1},{2,-1},{1,-2},{-1,-2},
					     {-2,-1},{-2,1},{-1,2} };
	int r = s >> 3, c = s & 7, i, d, y, x, v;

	for (i = 0; i < 8; i++) {
		y = r + n[i][0], x = c + n[i][1];
		if (!((y | x) & ~7) && q->b[y * 8 + x] == 2 * by)
			return 1;
	}
	for (y = -1; y <= 1; y++)
		for (x = -1; x <= 1; x++) {
			if (!y && !x)
				continue;
			for (d = 1; d < 8; d++) {
				int yy = r + y * d, xx = c + x * d;

				if ((yy | xx) & ~7)
					break;
				v = q->b[yy * 8 + xx] * by;
				if (!v)
					continue;
				if (v == 5 || v == (y && x ? 3 : 4) ||
				    (d == 1 && (v == 6 ||
				     (v == 1 && x && y == by))))
					return 1;
				break;
			}
		}
	return 0;
}

static int king(const struct pos *q, int side)
{
	int i;

	for (i = 0; i < 63 && q->b[i] != 6 * side; i++)
		;
	return i;
}

static void go(struct pos *q, struct mv m)
{
	int v = q->b[m.a], t;

	q->ep = 64;
	if (absi(v) == 1 && absi(m.a - m.b) == 16)
		q->ep = (u8)((m.a + m.b) / 2);
	q->b[m.a] = 0;
	q->b[m.b] = (signed char)(m.kind == 3 ? 5 * q->side : v);
	if (m.kind == 2)
		q->b[(m.a & 56) | (m.b & 7)] = 0;
	if (m.kind == 1) {
		t = m.b > m.a;
		q->b[(m.a & 56) + (t ? 7 : 0)] = 0;
		q->b[t ? m.b - 1 : m.b + 1] = (signed char)(4 * q->side);
	}
	for (t = 0; t < 2; t++) {
		int s = t ? m.b : m.a;

		if (s == 0 || s == 4) q->cast &= (u8)~8;
		if (s == 7 || s == 4) q->cast &= (u8)~4;
		if (s == 56 || s == 60) q->cast &= (u8)~2;
		if (s == 63 || s == 60) q->cast &= (u8)~1;
	}
	q->side = -q->side;
}

/* Every move that does not leave the king to be taken. */
static int moves(const struct pos *q, struct mv *o, int takes)
{
	static const signed char dir[8][2] = { {1,0},{-1,0},{0,1},{0,-1},
					       {1,1},{1,-1},{-1,1},{-1,-1} };
	static const signed char n[8][2] = { {1,2},{2,1},{2,-1},{1,-2},{-1,-2},
					     {-2,-1},{-2,1},{-1,2} };
	int s, i, k = 0, side = q->side, w = 0;
	struct pos t;

	for (s = 0; s < 64; s++) {
		int v = q->b[s] * side, r = s >> 3, c = s & 7, to;

		if (v <= 0)
			continue;
		if (v == 1) {
			int f = -side * 8, end = side > 0 ? 0 : 7;

			for (i = -1; i <= 1; i += 2) {
				to = s + f + i;
				if (c + i < 0 || c + i > 7)
					continue;
				if (q->b[to] * side < 0)
					o[k++] = (struct mv){ s, to, to >> 3 ==
							      end ? 3 : 0 };
				else if (to == q->ep)
					o[k++] = (struct mv){ s, to, 2 };
			}
			to = s + f;
			if (q->b[to] || (takes && to >> 3 != end))
				continue;
			o[k++] = (struct mv){ s, to, to >> 3 == end ? 3 : 0 };
			if (!takes && r == (side > 0 ? 6 : 1) && !q->b[to + f])
				o[k++] = (struct mv){ s, to + f, 0 };
			continue;
		}
		for (i = v == 3 ? 4 : 0; i < (v == 4 ? 4 : 8); i++) {
			int y = r, x = c;

			do {
				y += v == 2 ? n[i][0] : dir[i][0];
				x += v == 2 ? n[i][1] : dir[i][1];
				if ((y | x) & ~7)
					break;
				to = y * 8 + x;
				if (q->b[to] * side > 0)
					break;
				if (q->b[to] || !takes)
					o[k++] = (struct mv){ s, to, 0 };
			} while (!q->b[to] && v != 2 && v != 6);
		}
		if (v == 6 && !takes && !hit(q, s, -side)) {
			int m = side > 0 ? q->cast & 3 : q->cast >> 2;

			if (m & 1 && !q->b[s + 1] && !q->b[s + 2] &&
			    !hit(q, s + 1, -side))
				o[k++] = (struct mv){ s, s + 2, 1 };
			if (m & 2 && !q->b[s - 1] && !q->b[s - 2] &&
			    !q->b[s - 3] && !hit(q, s - 1, -side))
				o[k++] = (struct mv){ s, s - 2, 1 };
		}
	}
	for (i = 0; i < k; i++) {
		t = *q;
		go(&t, o[i]);
		if (!hit(&t, king(&t, side), -side))
			o[w++] = o[i];
	}
	return w;
}

static int value(const struct pos *q)
{
	int s, v = 0;

	for (s = 0; s < 64; s++) {
		int k = q->b[s], a = absi(k), r = s >> 3, c = s & 7, e;

		if (!k)
			continue;
		e = worth[a];
		c = 7 - absi(2 * c - 7);		/* 0 to 6: the middle */
		if (k < 0)
			r = 7 - r;
		if (a == 1)
			e += (6 - r) * (6 - r) * 2 + (c >= 4 ? (6 - r) * 4 : 0);
		else if (a < 5)
			e += (c + 7 - absi(2 * r - 7)) * (a == 4 ? 1 : 3) -
			     (r == 7 && a < 4 ? 12 : 0);
		else if (a == 6)
			e += r == 7 ? 20 - c * 5 : -20 * (7 - r);
		v += k > 0 ? e : -e;
	}
	return v * q->side;
}

static int search(const struct pos *q, int depth, int a, int b, int ply,
		  struct mv *choice)
{
	struct mv m[220];
	int n, i, j, v, top = -30000, quiet = depth <= 0;
	struct pos t;

	looked++;
	if (quiet) {
		top = value(q);
		if (top >= b || depth < -5)
			return top;
		a = MAX(a, top);
	}
	n = moves(q, m, quiet);
	if (!n && !quiet)
		return hit(q, king(q, q->side), -q->side) ? -20000 + ply : 0;
	for (i = 0; i < n; i++) {		/* the best to take, first */
		int w = -1, k = i;

		for (j = i; j < n; j++) {
			v = worth[absi(q->b[m[j].b])] * 10 -
			    (q->b[m[j].b] ? absi(q->b[m[j].a]) : 0) +
			    (m[j].kind == 3 ? 9000 : 0);
			if (v > w)
				w = v, k = j;
		}
		struct mv x = m[k];

		m[k] = m[i];
		m[i] = x;
		t = *q;
		go(&t, x);
		v = -search(&t, depth - 1, -b, -a, ply + 1, 0);
		if (choice)
			v += rnd(9);
		if (v > top) {
			top = v;
			if (choice)
				*choice = x;
		}
		a = MAX(a, v);
		if (a >= b)
			break;
	}
	return top;
}

static void look(void)
{
	struct mv m[220];

	over = 0;
	if (!moves(&p, m, 0))
		over = hit(&p, king(&p, p.side), -p.side) ?
		       p.side > 0 ? 2 : 1 : 3;
}

static void start(void)
{
	static const signed char row[8] = { 4, 2, 3, 5, 6, 3, 2, 4 };
	int i;

	memset(&p, 0, sizeof(p));
	for (i = 0; i < 8; i++) {
		p.b[i] = -row[i];
		p.b[8 + i] = -1;
		p.b[48 + i] = 1;
		p.b[56 + i] = row[i];
	}
	p.cast = 15;
	p.ep = 64;
	p.side = 1;
	plies = thinking = over = 0;
	sel = -1;
	last.a = last.b = 64;
	load("level", &level, sizeof(level));
}

static void every(void)
{
	struct mv m = { 0, 0, 0 };

	if (!thinking || thinking++ < 3)
		return;
	thinking = 0;
	search(&p, level + 1, -30000, 30000, 0, &m);
	go(&p, m);
	last = m;
	look();
	redraw();
}

static void pick(int s)
{
	int i, k = 0;
	struct mv m[220];

	sel = -1;
	if (p.b[s] <= 0)
		return;
	ncan = moves(&p, m, 0);
	for (i = 0; i < ncan; i++)
		if (m[i].a == s)
			can[k++] = m[i];
	ncan = k;
	sel = s;
}

static void act(int k)
{
	int i, s = k - ID;

	redraw();
	if (k == 'n')
		start();
	else if (k == 'l') {
		level = level % 3 + 1;
		save("level", &level, sizeof(level));
	} else if (k == 'u' && plies && !thinking) {
		p = back[--plies];
		sel = -1;
		over = 0;
		last.a = last.b = 64;
	}
	if (s < 0 || s > 63 || thinking || over)
		return;
	for (i = 0; sel >= 0 && i < ncan; i++)
		if (can[i].b == s) {
			if (plies == LEN(back))
				memmove(back, back + 1, sizeof(back[0]) *
					(unsigned)--plies);
			back[plies++] = p;
			go(&p, can[i]);
			last = can[i];
			sel = -1;
			look();
			thinking = !over;
			return;
		}
	pick(s);
}

static void piece(int x, int y, int z, int v)
{
	u32 c = v > 0 ? 0xffffff : 0x202026, e = v > 0 ? 0x44444e : 0xd8d8de;
	int k, a = absi(v), u = z / 8, b = y + z / 2 - u;

#define BASE(w, h) do { rbox(x - (w) - 1, b - (h) - 1, 2 * (w) + 2, (h) + 2, 3, e); \
	rbox(x - (w), b - (h), 2 * (w), (h), 2, c); } while (0)
#define BALL(dx, dy, r) do { disc(x + (dx), b - (dy), (r) + 1, e); \
	disc(x + (dx), b - (dy), r, c); } while (0)
#define CONE(w, h, t) do { const int q_[] = { x - (w), b, x - (t), b - (h), \
	x + (t), b - (h), x + (w), b }; int i_; poly(q_, 4, c); \
	for (i_ = 0; i_ < 4; i_ += 2) line(q_[i_ * 2], q_[i_ * 2 + 1], \
	q_[i_ * 2 + 2], q_[i_ * 2 + 3], 1, e); } while (0)
	switch (a) {
	case 1:
		CONE(u, u * 3, u / 3);
		BALL(0, u * 3, u);
		BASE(u + u / 2, u + 1);
		break;
	case 2: {
		const int q[] = { x - u, b - u, x + 2 * u, b - u, x + u * 3 / 2,
			b - u * 4, x, b - u * 6, x - u * 2, b - u * 4,
			x - u * 2, b - u * 3, x, b - u * 7 / 2 };

		poly(q, 7, c);
		for (k = 0; k < 7; k++)
			line(q[k * 2], q[k * 2 + 1], q[(k + 1) % 7 * 2],
			     q[(k + 1) % 7 * 2 + 1], 1, e);
		BASE(2 * u, u);
		break;
	}
	case 3:
		CONE(u + u / 2, u * 7 / 2, u / 2);
		BALL(0, u * 6, u / 2);
		BALL(0, u * 7 / 2, u + u / 2);
		line(x, b - u * 4, x + u / 2, b - u * 5, 1, e);
		BASE(2 * u, u);
		break;
	case 4:
		rbox(x - u - 1, b - u * 4, 2 * u + 2, u * 4, 1, e);
		box(x - u, b - u * 4, 2 * u, u * 4, c);
		for (k = -1; k <= 1; k++) {
			box(x + k * u - u / 2 + k * 2 - 1, b - u * 5 - 1, u + 2,
			    u + 3, e);
			box(x + k * u - u / 2 + k * 2, b - u * 5, u, u + 2, c);
		}
		BASE(2 * u, u);
		break;
	case 5:
		for (k = -2; k <= 2; k++) {
			line(x, b, x + k * u, b - u * 5, u / 2 + 2, e);
			line(x, b, x + k * u, b - u * 5, u / 2, c);
			BALL(k * u, u * 5 + (k ? 0 : u / 2), u / 3);
		}
		BASE(2 * u, u + 1);
		break;
	default:
		CONE(u + u / 2, u * 4, u);
		BALL(-u, u * 3, u);
		BALL(u, u * 3, u);
		box(x - u, b - u * 3, 2 * u, u, c);
		box(x - 2, b - u * 7 + 1, 4, u * 4, e);
		box(x - u, b - u * 6 + 1, 2 * u, 4, e);
		box(x - 1, b - u * 7 + 2, 2, u * 4, c);
		box(x - u + 1, b - u * 6 + 2, 2 * u - 2, 2, c);
		BASE(2 * u, u + 1);
	}
}

static void draw(void)
{
	static const char *const how[4] = { "", "Easy", "Medium", "Hard" };
	int i, x = 16;

	x = chip('n', x, 12, "New", 0);
	x = chip('u', x, 12, "Undo", 0);
	chip('l', x, 12, how[level], 0);
	rsay(W - 18, 18, F_TEXT, C_TEXT2, "%s", thinking ? "Thinking..." :
	     over ? "" : hit(&p, king(&p, 1), -1) ? "Check!" : "Your move");
	grid(ID, 8, 8, 52, H - 12);
	for (i = 0; i < 64; i++) {
		int c = i & 7, r = i >> 3;
		u32 k = (c + r) & 1 ? 0x7d8fa6 : 0xdfe5ec;

		if (i == sel || i == last.a || i == last.b)
			k = mix(k, C_ACC, i == sel ? 150 : 80);
		box(CX(c), CY(r), GS, GS, k);
		if (p.b[i])
			piece(CX(c) + GS / 2, CY(r) + GS / 2, GS, p.b[i]);
	}
	for (i = 0; sel >= 0 && i < ncan; i++)
		disc(CX(can[i].b & 7) + GS / 2, CY(can[i].b >> 3) + GS / 2,
		     GS / 8, C_ACC);
	if (over)
		ended(over == 1 ? "Checkmate" : over == 2 ? "Checkmate" :
		      "Stalemate", over == 1 ? "You won." : over == 2 ?
		      "Orvix won this one." : "Nobody can move. A draw.");
}

APP("Chess", 460, 510, 330, 380, 50, .start = start, .draw = draw,
    .act = act, .every = every);
