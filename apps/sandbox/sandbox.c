/* Things that fall, flow, burn and grow. */
#include "kit.h"

#define PW 200
#define PH 130
enum { AIR, SAND, WATER, STONE, WOOD, OIL, PLANT, FIRE, ACID, STEAM };
static u8 b[PW * PH], moved[PW * PH], pix[PW * PH];
static u32 pal[256];
static int what = SAND, size = 4, on, odd;
static const char *const name[10] = { "Eraser", "Sand", "Water", "Stone",
	"Wood", "Oil", "Plant", "Fire", "Acid", "Steam" };
static const u32 col[10] = { 0x12121a, 0xe8c070, 0x3a86e8, 0x7a7e8a, 0x8a5a30,
	0x4a3a5a, 0x3fae4a, 0xff7a2a, 0xa8f03a, 0xb8c4d0 };

static void start(void)
{
	int i, k;

	for (i = 0; i < 10; i++)
		for (k = 0; k < 4; k++)
			pal[i * 4 + k] = i ? mix(col[i], i == FIRE ? 0xffe060 :
						 0, k * (i == FIRE ? 60 : 18)) :
				  col[0];
	for (i = 0; i < PW; i++) {
		int h = 14 + sn(i * 9) / 2400;

		for (k = 0; k < h; k++)
			b[(PH - 1 - k) * PW + i] = SAND;
	}
	for (i = 60; i < 140; i++)
		b[70 * PW + i] = b[71 * PW + i] = STONE;
	for (i = 0; i < 30; i++)
		b[(40 + i) * PW + 100] = b[(40 + i) * PW + 101] = WOOD;
}

static void paint(int x, int y)
{
	int r, c, px = x * PW / W, py = (y - 48) * PH / MAX(H - 48, 1);

	if (y < 48)
		return;
	for (r = -size; r <= size; r++)
		for (c = -size; c <= size; c++) {
			int q = (py + r) * PW + px + c;

			if (r * r + c * c > size * size || px + c < 0 || px + c
			    >= PW || py + r < 0 || py + r >= PH)
				continue;
			if (what && what != STONE && what != WOOD && rnd(3))
				continue;
			b[q] = (u8)what;
		}
}

static void down(int x, int y) { on = y > 48; paint(x, y); }
static void move(int x, int y) { if (on) paint(x, y); }
static void up(int x, int y) { (void)x; (void)y; on = 0; }

static void wheel(int n)
{
	size = clamp(size + n, 1, 14);
	redraw();
}

static void act(int k)
{
	redraw();
	if (k >= '0' && k <= '8')
		what = k - '0';
	if (k == 'n')
		memset(b, 0, sizeof(b));
	if (k == '+')
		wheel(1);
	if (k == '-')
		wheel(-1);
}

static void put(int from, int to)
{
	u8 t = b[to];

	b[to] = b[from], b[from] = t;
	moved[to] = 1;
}

static int near(int s, int kind)
{
	static const signed char d[8] = { 0, -1, 0, 1, -1, 0, 1, 0 };
	int k = rnd(4), x = s % PW + d[k * 2 + 1], y = s / PW + d[k * 2];

	return x >= 0 && y >= 0 && x < PW && y < PH && b[y * PW + x] == kind ?
	       y * PW + x : -1;
}

static void fall(int s, int x, int kind)
{
	int dir = rnd(2) ? 1 : -1, i, to;

	/* into what is lighter */
#define LIGHT(t) (b[t] == AIR || b[t] == STEAM || (b[t] == OIL && kind != OIL) \
		  || (kind == SAND && b[t] == WATER))
	if (s < PW * (PH - 1)) {
		if (LIGHT(s + PW)) {
			put(s, s + PW);
			return;
		}
		for (i = 0; i < 2; i++, dir = -dir)
			if (x + dir >= 0 && x + dir < PW &&
			    LIGHT(s + PW + dir) && b[s + dir] != STONE) {
				put(s, s + PW + dir);
				return;
			}
	}
	if (kind == SAND)
		return;
	for (to = s, i = 1; i < (kind == OIL ? 3 : 6); i++) {
		if (x + dir * i < 0 || x + dir * i >= PW ||
		    b[s + dir * i] != AIR)
			break;
		to = s + dir * i;
	}
	if (to != s)
		put(s, to);
}

static void every(void)
{
	int r, c, s, t;

	if (on)
		paint(mx, my);
	memset(moved, 0, sizeof(moved));
	odd ^= 1;
	for (r = PH - 1; r >= 0; r--)
		for (c = 0; c < PW; c++) {
			int x = odd ? c : PW - 1 - c;

			s = r * PW + x;
			if (!b[s] || moved[s])
				continue;
			switch (b[s]) {
			case SAND: case WATER: case OIL:
				fall(s, x, b[s]);
				break;
			case PLANT:
				if ((t = near(s, WATER)) >= 0 && !rnd(6))
					b[t] = PLANT;
				break;
			case FIRE:
				if ((t = near(s, WATER)) >= 0) {
					b[t] = STEAM, b[s] = AIR;
					break;
				}
				if ((t = near(s, WOOD)) >= 0 && !rnd(7))
					b[t] = FIRE;
				if ((t = near(s, PLANT)) >= 0 && !rnd(3))
					b[t] = FIRE;
				if ((t = near(s, OIL)) >= 0)
					b[t] = FIRE;
				if (!rnd(9))
					b[s] = AIR;
				else if (r && b[s - PW] == AIR && rnd(2))
					put(s, s - PW);
				break;
			case ACID:
				if (s + PW < PW * PH && b[s + PW] != ACID &&
				    b[s + PW] != AIR && b[s + PW] != WATER &&
				    !rnd(6)) {
					b[s + PW] = AIR;
					if (!rnd(3))
						b[s] = AIR;
				} else {
					fall(s, x, ACID);
				}
				break;
			case STEAM:
				if (!rnd(160))
					b[s] = r < 20 ? WATER : AIR;
				else if (r && b[s - PW] == AIR)
					put(s, s - PW);
				else if (x && x < PW - 1 && b[s + (t = rnd(2) ?
					 1 : -1)] == AIR)
					put(s, s + t);
				break;
			}
		}
	redraw();
}

static void draw(void)
{
	int i, w = (W - 16) / 10;
	static const u8 hash[4] = { 0, 1, 2, 1 };

	for (i = 0; i < PW * PH; i++)
		pix[i] = (u8)(b[i] * 4 + (b[i] == FIRE ? rnd(4) : hash[(i * 7 +
			      i / PW * 3) & 3]));
	ox->screen(0, 48, W, H - 48, pix, pal, PW, PH);
	for (i = 0; i < 9; i++) {
		int x = 8 + i * w;

		rbox(x + 2, 8, w - 4, 32, 9, i == what ? C_FILL : C_CHIP);
		if (w > 56) {
			disc(x + 13, 24, 5, i ? col[i] : 0xffffff);
			say(x + 22, 14, F_TEXT, i == what ? 0xffffff : C_TEXT,
			    "%s", name[i]);
		} else {
			disc(x + w / 2, 24, 8, i ? col[i] : 0xffffff);
		}
		zone('0' + i, x, 0, w, 48);
	}
	btn('n', 8 + 9 * w + 2, 8, w - 4, 32, "New", 0);
}

APP("Sandbox", 740, 500, 420, 300, 30, .start = start, .draw = draw,
    .act = act, .every = every, .down = down, .move = move, .up = up,
    .wheel = wheel);
