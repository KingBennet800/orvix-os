/* Falling pieces. A full row goes. */
#include "orvix.h"

#define W 10
#define H 20
#define PAD 18

static const struct ox_api *ox;
/* Each piece in a box of four by four, a bit for each place, four ways. */
static const ox_u16 shape[7][4] = {
	{ 0x0f00, 0x2222, 0x00f0, 0x4444 },	/* I */
	{ 0x8e00, 0x6440, 0x0e20, 0x44c0 },	/* J */
	{ 0x2e00, 0x4460, 0x0e80, 0xc440 },	/* L */
	{ 0x6600, 0x6600, 0x6600, 0x6600 },	/* O */
	{ 0x6c00, 0x4620, 0x06c0, 0x8c40 },	/* S */
	{ 0x4e00, 0x4640, 0x0e40, 0x4c40 },	/* T */
	{ 0xc600, 0x2640, 0x0c60, 0x4c80 },	/* Z */
};
static const ox_u32 hue[8] = { 0, 0x35b6d8, 0x4a6fe3, 0xf0923a, 0xe9c23f,
	0x4fb96a, 0x9a62d6, 0xe05252 };
static ox_u8 well[H][W], bag[7];
static int nbag, piece, next, turn, px, py, over, paused, score, rows, best;

static int filled(int p, int t, int x, int y)
{
	return shape[p][t] >> (15 - (y * 4 + x)) & 1;
}

static int fits(int t, int x, int y)
{
	int i, j;

	for (j = 0; j < 4; j++)
		for (i = 0; i < 4; i++)
			if (filled(piece, t, i, j) &&
			    (x + i < 0 || x + i >= W || y + j >= H ||
			     (y + j >= 0 && well[y + j][x + i])))
				return 0;
	return 1;
}

/* All seven, in some order, before any of them comes again. */
static int draw_one(void)
{
	int i, p;

	if (!nbag)
		for (; nbag < 7; nbag++)
			bag[nbag] = (ox_u8)nbag;
	i = (int)(ox->random() % (ox_u32)nbag);
	p = bag[i];
	bag[i] = bag[--nbag];
	return p;
}

static int level(void) { return rows / 10; }

static void pace(void)
{
	int ms = 620 - level() * 55;

	ox->tick_every(over || paused ? 0 : (ox_u32)(ms < 90 ? 90 : ms));
}

static void enter(void)
{
	piece = next;
	next = draw_one();
	turn = 0;
	px = 3;
	py = -1;
	if (!fits(turn, px, py)) {
		over = 1;
		ox->beep(110, 300);
		if (score > best) {
			best = score;
			ox->write("best", &best, sizeof(best));
		}
		pace();
	}
}

static void again(void)
{
	memset(well, 0, sizeof(well));
	nbag = over = paused = score = rows = 0;
	next = draw_one();
	enter();
	pace();
	ox->redraw();
}

static void settle(void)
{
	static const int worth[5] = { 0, 100, 300, 500, 800 };
	int i, j, x, n = 0;

	for (j = 0; j < 4; j++)
		for (i = 0; i < 4; i++)
			if (filled(piece, turn, i, j) && py + j >= 0)
				well[py + j][px + i] = (ox_u8)(piece + 1);
	for (j = H - 1; j >= 0; j--) {
		for (x = 0; x < W && well[j][x]; x++)
			;
		if (x == W) {
			n++;
			continue;
		}
		if (n)
			memcpy(well[j + n], well[j], W);
	}
	for (j = 0; j < n; j++)
		memset(well[j], 0, W);
	score += worth[n] * (level() + 1);
	rows += n;
	if (n)
		ox->beep(440 + 110 * (ox_u32)n, 60);
	enter();
	pace();
}

static void down(void)
{
	if (fits(turn, px, py + 1))
		py++;
	else
		settle();
}

static void tick(void)
{
	down();
	ox->redraw();
}

static void key(int k)
{
	static const int kick[5] = { 0, -1, 1, -2, 2 };
	int i, t;

	if (k == 'n' || (over && (k == '\n' || k == ' '))) {
		again();
		return;
	}
	if (over)
		return;
	if (k == 'p' || paused) {
		paused = !paused;
		pace();
		ox->redraw();
		return;
	}
	switch (k) {
	case OX_LEFT:  if (fits(turn, px - 1, py)) px--; break;
	case OX_RIGHT: if (fits(turn, px + 1, py)) px++; break;
	case OX_DOWN:  down(); score++; break;
	case OX_UP:
		t = (turn + 1) % 4;
		for (i = 0; i < 5; i++)
			if (fits(t, px + kick[i], py)) {
				px += kick[i];
				turn = t;
				break;
			}
		break;
	case ' ':
		while (fits(turn, px, py + 1)) {
			py++;
			score += 2;
		}
		settle();
		break;
	default:
		return;
	}
	ox->redraw();
}

static void cell(int x, int y, int s, ox_u32 c, int alpha)
{
	ox->round(x + 1, y + 1, s - 2, s - 2, s / 5, c, alpha);
	if (alpha == 255)
		ox->round(x + 3, y + 2, s - 6, 2, 1, 0xffffff, 90);
}

static void fact(int x, int y, const char *what, int v)
{
	char b[16];

	ox->text(x, y, what, OX_FONT, ox->color(OX_TEXT_2));
	ox->format(b, sizeof(b), "%d", v);
	ox->text(x, y + 17, b, OX_FONT_TITLE, ox->color(OX_TEXT));
}

static void draw(void)
{
	int w, h, s, bx, by, x, y, i, j, low;
	const char *t = over ? "Game over" : paused ? "Paused" : 0;

	ox->size(&w, &h);
	s = (h - PAD * 2) / H;
	if (s > (w - PAD * 3 - 110) / W)
		s = (w - PAD * 3 - 110) / W;
	bx = PAD;
	by = (h - s * H) / 2;
	ox->round(bx - 4, by - 4, s * W + 8, s * H + 8, 10,
		  ox->color(OX_FIELD), 255);
	ox->frame(bx - 4, by - 4, s * W + 8, s * H + 8, 10,
		  ox->color(OX_LINE), 1);
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++)
			if (well[y][x])
				cell(bx + x * s, by + y * s, s,
				     hue[well[y][x]], 255);
	if (!over) {
		for (low = py; fits(turn, px, low + 1); low++)
			;
		for (j = 0; j < 4; j++)
			for (i = 0; i < 4; i++) {
				if (!filled(piece, turn, i, j))
					continue;
				if (low + j >= 0 && low != py)
					cell(bx + (px + i) * s, by + (low + j) *
					     s, s, hue[piece + 1], 60);
				if (py + j >= 0)
					cell(bx + (px + i) * s, by + (py + j) *
					     s, s, hue[piece + 1], 255);
			}
	}
	x = bx + s * W + PAD + 8;
	ox->text(x, by, "Next", OX_FONT, ox->color(OX_TEXT_2));
	for (j = 0; j < 4; j++)
		for (i = 0; i < 4; i++)
			if (filled(next, 0, i, j))
				cell(x + i * 18, by + 24 + j * 18, 18,
				     hue[next + 1], 255);
	fact(x, by + 84, "Score", score);
	fact(x, by + 138, "Rows", rows);
	fact(x, by + 192, "Best", best);
	ox->button(x, by + s * H - 32, 104, 32, "New game", OX_BTN_NORMAL, 1);
	if (t) {
		int tw = ox->text_w(t, OX_FONT_BOLD) + 36;

		ox->round(bx + (s * W - tw) / 2, by + s * H / 2 - 18, tw, 36,
			  18, ox->color(OX_FILL), 255);
		ox->text(bx + (s * W - tw) / 2 + 18, by + s * H / 2 - 9, t,
			 OX_FONT_BOLD, 0xffffff);
	}
}

static void click(int x, int y, int pressed, int twice)
{
	int w, h;

	(void)twice;
	ox->size(&w, &h);
	if (!pressed)
		return;
	if (over || (y > h - PAD - 50 && x > w - PAD - 120))
		again();
	else
		key('p');
}

void ox_main(const struct ox_api *api)
{
	static const struct ox_app app = {
		.title = "Blocks", .w = 400, .h = 520, .min_w = 320,
		.min_h = 380, .draw = draw, .key = key, .click = click,
		.tick = tick,
	};

	ox = api;
	ox->read("best", &best, sizeof(best));
	ox->open(&app);
	again();
}
