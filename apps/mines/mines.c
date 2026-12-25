/* Find the mines without stepping on one. */
#include "orvix.h"

#define MAX_W 24
#define MAX_H 16
#define BAR   56
#define PAD   14

static const struct ox_api *ox;
static const struct { const char *name; int w, h, n; } level[3] = {
	{ "Small", 9, 9, 10 }, { "Medium", 16, 12, 30 }, { "Large", 24, 16, 70 },
};
static ox_u8 mine[MAX_H][MAX_W], seen[MAX_H][MAX_W], flag[MAX_H][MAX_W];
static int at, W, H, N, begun, over, won, flags, marking, cx, cy, keys;
static ox_u32 since, took;
static int best[3];

static int around(int x, int y, ox_u8 (*m)[MAX_W])
{
	int i, j, n = 0;

	for (j = y - 1; j <= y + 1; j++)
		for (i = x - 1; i <= x + 1; i++)
			if (i >= 0 && j >= 0 && i < W && j < H)
				n += m[j][i];
	return n;
}

static void again(int l)
{
	at = l;
	W = level[l].w;
	H = level[l].h;
	N = level[l].n;
	memset(mine, 0, sizeof(mine));
	memset(seen, 0, sizeof(seen));
	memset(flag, 0, sizeof(flag));
	begun = over = won = flags = 0;
	took = 0;
	cx = W / 2;
	cy = H / 2;
	ox->tick_every(0);
	ox->redraw();
}

/* Not until the first step, so that one never hits anything. */
static void lay(int x, int y)
{
	int n = N;

	while (n) {
		int i = (int)(ox->random() % (ox_u32)W);
		int j = (int)(ox->random() % (ox_u32)H);

		if (mine[j][i] || (i >= x - 1 && i <= x + 1 && j >= y - 1 &&
				   j <= y + 1))
			continue;
		mine[j][i] = 1;
		n--;
	}
	begun = 1;
	since = ox->ms();
	ox->tick_every(500);
}

static void show(int x, int y)
{
	static short todo[MAX_W * MAX_H];
	int n = 0, i, j;

	if (seen[y][x] || flag[y][x])
		return;
	seen[y][x] = 1;
	todo[n++] = (short)(y * MAX_W + x);
	while (n) {
		int k = todo[--n];

		x = k % MAX_W;
		y = k / MAX_W;
		if (mine[y][x] || around(x, y, mine))
			continue;
		for (j = y - 1; j <= y + 1; j++)
			for (i = x - 1; i <= x + 1; i++)
				if (i >= 0 && j >= 0 && i < W && j < H &&
				    !seen[j][i] && !flag[j][i]) {
					seen[j][i] = 1;
					todo[n++] = (short)(j * MAX_W + i);
				}
	}
}

static void check(void)
{
	int x, y, left = 0, hit = 0;

	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++) {
			left += !seen[y][x] && !mine[y][x];
			hit |= seen[y][x] && mine[y][x];
		}
	if (!hit && left)
		return;
	over = 1;
	won = !hit;
	took = ox->ms() - since;
	ox->tick_every(0);
	ox->beep(won ? 880 : 110, won ? 120 : 300);
	if (won && (!best[at] || (int)(took / 1000) < best[at])) {
		best[at] = (int)(took / 1000);
		ox->write("best", best, sizeof(best));
	}
}

static void step(int x, int y)
{
	int i, j;

	if (over || x < 0 || y < 0 || x >= W || y >= H || flag[y][x])
		return;
	if (!begun)
		lay(x, y);
	/* On a number with all its flags: the rest around it. */
	if (seen[y][x]) {
		if (around(x, y, mine) == around(x, y, flag))
			for (j = y - 1; j <= y + 1; j++)
				for (i = x - 1; i <= x + 1; i++)
					if (i >= 0 && j >= 0 && i < W && j < H)
						show(i, j);
	} else {
		show(x, y);
	}
	check();
	ox->redraw();
}

static void put_flag(int x, int y)
{
	if (over || x < 0 || y < 0 || x >= W || y >= H || seen[y][x])
		return;
	flag[y][x] = !flag[y][x];
	flags += flag[y][x] ? 1 : -1;
	ox->redraw();
}

static int board(int *bx, int *by)
{
	int w, h, s;

	ox->size(&w, &h);
	s = (w - PAD * 2) / W;
	if (s > (h - BAR - PAD) / H)
		s = (h - BAR - PAD) / H;
	*bx = (w - s * W) / 2;
	*by = BAR + (h - BAR - PAD - s * H) / 2;
	return s;
}

static void draw(void)
{
	static const ox_u32 ink[9] = { 0, 0x3a6fd8, 0x2e9e5b, 0xd04545,
		0x6a4bc4, 0xb0662a, 0x2a9aa8, 0x808080, 0x808080 };
	int bx, by, s = board(&bx, &by), x, y, w, h, i, t;
	char b[48];

	ox->size(&w, &h);
	for (i = 0; i < 3; i++)
		ox->button(PAD + i * 76, 13, 70, 30, level[i].name,
			   i == at ? OX_BTN_PRIMARY : OX_BTN_NORMAL, 1);
	ox->button(PAD + 238, 13, 70, 30, "Flag", marking ? OX_BTN_PRIMARY :
		   OX_BTN_NORMAL, 1);
	t = (int)((over ? took : begun ? ox->ms() - since : 0) / 1000);
	if (over)
		ox->format(b, sizeof(b), won ? best[at] == t ?
			   "Done in %d s, your best" : "Done in %d s" :
			   "That was one", t);
	else
		ox->format(b, sizeof(b), "%d left   %d s", N - flags, t);
	x = w - PAD - ox->text_w(b, OX_FONT_BOLD);
	ox->text(x, 18, b, OX_FONT_BOLD, ox->color(over && !won ?
		 OX_ACCENT_TEXT : OX_TEXT));

	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++) {
			int px = bx + x * s, py = by + y * s, n;

			if (seen[y][x]) {
				ox->round(px + 1, py + 1, s - 2, s - 2, 4,
					  mine[y][x] ? 0xd04545 :
					  ox->color(OX_FIELD), 255);
				n = mine[y][x] ? 0 : around(x, y, mine);
				if (n) {
					b[0] = (char)('0' + n);
					b[1] = 0;
					ox->text(px + (s - ox->text_w(b,
						 OX_FONT_BOLD)) / 2, py + (s -
						 ox->text_h(OX_FONT_BOLD)) / 2,
						 b, OX_FONT_BOLD, ink[n]);
				}
			} else {
				ox->round(px + 1, py + 1, s - 2, s - 2, 4,
					  ox->color(OX_CHIP), 255);
			}
			if (over && mine[y][x])
				ox->circle(px + s / 2, py + s / 2, s / 5,
					   seen[y][x] ? 0xffffff :
					   ox->color(OX_TEXT));
			else if (flag[y][x]) {
				ox->line(px + s / 2 - 3, py + s / 4,
					 px + s / 2 - 3, py + s * 3 / 4, 2,
					 ox->color(OX_TEXT));
				ox->fill(px + s / 2 - 2, py + s / 4, s / 3,
					 s / 4, ox->color(OX_ACCENT));
			}
			if (keys && x == cx && y == cy)
				ox->frame(px + 1, py + 1, s - 2, s - 2, 4,
					  ox->color(OX_ACCENT), 2);
		}
}

static void click(int x, int y, int down, int twice)
{
	int bx, by, s = board(&bx, &by), i;

	(void)twice;
	if (!down)
		return;
	keys = 0;
	if (y < BAR) {
		if (y < 13 || y >= 43)
			return;
		for (i = 0; i < 3; i++)
			if (x >= PAD + i * 76 && x < PAD + i * 76 + 70)
				again(i);
		if (x >= PAD + 238 && x < PAD + 308)
			marking = !marking;
		ox->redraw();
		return;
	}
	if (over) {
		again(at);
		return;
	}
	if (x < bx || y < by)
		return;
	if (marking)
		put_flag((x - bx) / s, (y - by) / s);
	else
		step((x - bx) / s, (y - by) / s);
}

static void key(int k)
{
	keys = 1;
	switch (k) {
	case OX_LEFT:  cx = cx ? cx - 1 : W - 1; break;
	case OX_RIGHT: cx = (cx + 1) % W; break;
	case OX_UP:    cy = cy ? cy - 1 : H - 1; break;
	case OX_DOWN:  cy = (cy + 1) % H; break;
	case ' ':
	case '\n':     if (over) again(at); else step(cx, cy); break;
	case 'f':      put_flag(cx, cy); break;
	case 'n':      again(at); break;
	default:       return;
	}
	ox->redraw();
}

static void tick(void) { ox->redraw(); }

void ox_main(const struct ox_api *api)
{
	static const struct ox_app app = {
		.title = "Mines", .w = 560, .h = 520, .min_w = 520,
		.min_h = 360, .draw = draw, .key = key, .click = click,
		.tick = tick,
	};

	ox = api;
	ox->read("best", best, sizeof(best));
	again(0);
	ox->open(&app);
}
