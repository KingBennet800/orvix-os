/* A maze of dots, and four that do not like that. */
#include "kit.h"

#define GW 19
#define GH 21
static const char plan[] =
	"###################" "#........#........#" "#o##.###.#.###.##o#"
	"#.................#" "#.##.#.#####.#.##.#" "#....#...#...#....#"
	"####.### # ###.####" "   #.#       #.#   " "####.# ##-## #.####"
	"    .  #   #  .    " "####.# ##### #.####" "   #.#       #.#   "
	"####.# ##### #.####" "#........#........#" "#.##.###.#.###.##.#"
	"#o.#.....@.....#.o#" "##.#.#.#####.#.#.##" "#....#...#...#....#"
	"#.######.#.######.#" "#.................#" "###################";
static char b[GW * GH + 1];
struct one { int x, y, d, out; };		/* 16ths of a square */
static struct one me, them[4];
static int want, fear, left, lives, score, over, level, most, eaten, t, wait;
static const signed char dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
static const u32 col[4] = { 0xff4a4a, 0xff9ad0, 0x4ad8ff, 0xffb04a };

static void places(void)
{
	int i;

	me = (struct one){ 9 * 16, 15 * 16, 3, 0 };
	want = 3;
	for (i = 0; i < 4; i++)
		them[i] = (struct one){ (i ? 7 + i : 9) * 16, (i ? 9 : 7) * 16,
					i & 1 ? 1 : 3, i ? i * 90 : 0 };
	fear = 0;
	wait = 50;
}

static void fill(void)
{
	int i;

	memcpy(b, plan, sizeof(b));
	for (left = i = 0; i < GW * GH; i++)
		left += b[i] == '.' || b[i] == 'o';
	places();
}

static void start(void)
{
	lives = 3;
	score = over = level = 0;
	most = best(0);
	fill();
}

static int wall(int x, int y, int d, int them_)
{
	int c;

	x = (x / 16 + dx[d] + GW) % GW, y = y / 16 + dy[d];
	c = b[y * GW + x];
	return c == '#' || (c == '-' && !them_);
}

static void act(int k)
{
	if (over && (k == 'n' || k == ' '))
		start();
	if (k == OX_UP || k == 'w') want = 0;
	if (k == OX_RIGHT || k == 'd') want = 1;
	if (k == OX_DOWN || k == 's') want = 2;
	if (k == OX_LEFT || k == 'a') want = 3;
}

static void step(struct one *o)
{
	o->x = (o->x + dx[o->d] * 2 + GW * 16) % (GW * 16);
	o->y += dy[o->d] * 2;
}

static void hunt(int i)
{
	struct one *g = &them[i];
	int tx = me.x / 16, ty = me.y / 16, d, top = 1 << 30, pick = g->d;

	if (g->out) {
		g->out--;
		return;
	}
	if (g->x % 16 || g->y % 16) {
		step(g);
		return;
	}
	if (b[g->y / 16 * GW + g->x / 16] == ' ' && g->y / 16 == 9 &&
	    g->x / 16 > 7 && g->x / 16 < 11)
		tx = 9, ty = 7;			/* the way out */
	else if (i == 1)
		tx += dx[me.d] * 4, ty += dy[me.d] * 4;
	else if (i == 2 && (t / 300) & 1)
		tx = t / 600 % 2 * 18, ty = t / 900 % 2 * 20;
	for (d = 0; d < 4; d++) {
		int ex, ey, v;

		if (d == (g->d + 2) % 4 || wall(g->x, g->y, d, 1))
			continue;
		ex = g->x / 16 + dx[d] - tx, ey = g->y / 16 + dy[d] - ty;
		v = ex * ex + ey * ey;
		if (fear || (i == 3 && t % 5))
			v = rnd(1000);
		if (v < top)
			top = v, pick = d;
	}
	if (wall(g->x, g->y, pick, 1))
		pick = (pick + 2) % 4;
	g->d = pick;
	step(g);
}

static void every(void)
{
	int i, c;

	t++;
	redraw();
	if (over || (wait && wait--))
		return;
	if (me.x % 16 == 0 && me.y % 16 == 0) {
		int s = me.y / 16 * GW + me.x / 16;

		if (b[s] == '.' || b[s] == 'o') {
			score += b[s] == 'o' ? 50 : 10;
			if (b[s] == 'o')
				fear = MAX(330 - level * 40, 120), eaten = 0;
			else if (t & 1)
				ox->beep(440, 10);
			b[s] = ' ';
			if (!--left) {
				level++;
				fill();
				return;
			}
		}
		if (!wall(me.x, me.y, want, 0))
			me.d = want;
		if (!wall(me.x, me.y, me.d, 0))
			step(&me);
	} else {
		if (want == (me.d + 2) % 4)
			me.d = want;
		step(&me);
	}
	if (fear)
		fear--;
	for (i = 0; i < 4; i++) {
		if (!(fear && t & 1) && (t % 10 || level > 2))
			hunt(i);
		c = absi(them[i].x - me.x) + absi(them[i].y - me.y);
		if (c > 11 || them[i].out)
			continue;
		if (fear) {
			score += 200 << MIN(eaten++, 3);
			ox->beep(900, 90);
			them[i] = (struct one){ 9 * 16, 9 * 16, 0, 60 };
			continue;
		}
		ox->beep(120, 350);
		if (!--lives)
			over = 1, most = best(score);
		else
			places();
		return;
	}
}

static void draw(void)
{
	int i, r, c, u, x, y;

	box(0, 0, W, H, 0x08081a);
	say(18, 12, F_BOLD, 0xffffff, "%d", score);
	mid(W / 2, 12, F_TEXT, 0x8a8ab0, "Best %d", most);
	for (i = 0; i < lives; i++)
		disc(W - 24 - i * 22, 22, 7, 0xffd34d);
	grid(0, GW, GH, 40, H - 10);
	u = GS;
	for (i = 0; i < GW * GH; i++) {
		r = i / GW, c = i % GW;
		x = CX(c), y = CY(r);
		if (b[i] == '#') {
			int a = u / 4;

			rbox(x + a, y + a, u - 2 * a, u - 2 * a, a / 2,
			     0x3a50f0);
			if (c < GW - 1 && b[i + 1] == '#')
				box(x + u / 2, y + a, u, u - 2 * a, 0x3a50f0);
			if (r < GH - 1 && b[i + GW] == '#')
				box(x + a, y + u / 2, u - 2 * a, u, 0x3a50f0);
		} else if (b[i] == '.')
			disc(x + u / 2, y + u / 2, MAX(u / 9, 2), 0xffdcb0);
		else if (b[i] == 'o' && t / 10 % 2)
			disc(x + u / 2, y + u / 2, u / 3, 0xffdcb0);
		else if (b[i] == '-')
			box(x, y + u / 2 - 1, u, 3, 0xff9ad0);
	}
	x = GX + me.x * u / 16 + u / 2, y = GY + me.y * u / 16 + u / 2;
	r = u * 9 / 20;
	disc(x, y, r, 0xffd34d);
	if (t / 5 % 3) {
		int a = me.d * 256 - 256, o = t / 5 % 3 * 60, q = r + 3;

		tri(x, y, x + q * cs(a - o) / 16384, y + q * sn(a - o) / 16384,
		    x + q * cs(a + o) / 16384, y + q * sn(a + o) / 16384,
		    0x08081a);
	}
	for (i = 0; i < 4; i++) {
		u32 k = fear ? fear < 80 && t / 8 % 2 ? 0xe8e8ff : 0x2a40e0 :
			col[i];

		x = GX + them[i].x * u / 16 + u / 2;
		y = GY + them[i].y * u / 16 + u / 2;
		disc(x, y - 1, r, k);
		box(x - r, y - 1, 2 * r, r - r / 4, k);
		for (c = -1; c < 2; c++)
			disc(x + c * r * 2 / 3, y + r - r / 3, r / 3, k);
		disc(x - r / 2 + dx[them[i].d] * 2, y - r / 4, r / 3, 0xffffff);
		disc(x + r / 2 + dx[them[i].d] * 2, y - r / 4, r / 3, 0xffffff);
		disc(x - r / 2 + dx[them[i].d] * 3, y - r / 4 +
		     dy[them[i].d] * 2, r / 6, 0x101030);
		disc(x + r / 2 + dx[them[i].d] * 3, y - r / 4 +
		     dy[them[i].d] * 2, r / 6, 0x101030);
	}
	if (over) {
		ox->format(kb, sizeof(kb), "%d points. The best is %d.", score,
			   most);
		ended("They got you", kb);
	}
}

APP("Chase", 480, 560, 320, 380, 20, .start = start, .draw = draw, .act = act,
    .every = every);
