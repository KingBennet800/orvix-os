/* Conway's Game of Life. The board wraps round at the edges. */
#include "orvix.h"

#define W    64
#define H    40
#define BAR  50
#define PAD  14

static const struct ox_api *ox;
static ox_u8 cell[H][W], next[H][W];
static int running, gen, brush;

static void put(int x, int y, const char *shape)
{
	int cx = x;

	for (; *shape; shape++) {
		if (*shape == '/') {
			y++;
			cx = x;
			continue;
		}
		cell[(y + H) % H][(cx++ + W) % W] = *shape == '#';
	}
}

static void clear(void)
{
	memset(cell, 0, sizeof(cell));
	gen = 0;
}

static void start(void)
{
	clear();
	put(4, 4, "........................#/......................#.#/"
		  "............##......##............##/"
		  "...........#...#....##............##/"
		  "##........#.....#...##/##........#...#.##....#.#/"
		  "..........#.....#.......#/...........#...#/"
		  "............##");
}

static void scatter(void)
{
	int x, y;

	clear();
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++)
			cell[y][x] = ox->random() % 4 == 0;
}

static int live(void)
{
	int x, y, n = 0;

	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++)
			n += cell[y][x];
	return n;
}

static void step(void)
{
	int x, y;

	for (y = 0; y < H; y++) {
		const ox_u8 *u = cell[(y + H - 1) % H], *m = cell[y];
		const ox_u8 *d = cell[(y + 1) % H];

		for (x = 0; x < W; x++) {
			int l = (x + W - 1) % W, r = (x + 1) % W;
			int n = u[l] + u[x] + u[r] + m[l] + m[r] + d[l] +
				d[x] + d[r];

			next[y][x] = n == 3 || (n == 2 && m[x]);
		}
	}
	memcpy(cell, next, sizeof(cell));
	gen++;
}

/* The board: as big as fits, in whole pixels per cell. */
static int board(int *bx, int *by)
{
	int w, h, s;

	ox->size(&w, &h);
	s = (w - PAD * 2) / W;
	if (s > (h - BAR - PAD * 2) / H)
		s = (h - BAR - PAD * 2) / H;
	if (s < 2)
		s = 2;
	*bx = (w - s * W) / 2;
	*by = PAD + (h - BAR - PAD * 2 - s * H) / 2;
	return s;
}

static const char *const label[4] = { "Run", "Step", "Scatter", "Clear" };

static void draw(void)
{
	int bx, by, s = board(&bx, &by), x, y, w, h, i;
	ox_u32 on = ox->color(OX_ACCENT);
	char b[48];

	ox->size(&w, &h);
	ox->round(bx - 4, by - 4, s * W + 8, s * H + 8, 6,
		  ox->color(OX_FIELD), 255);
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++)
			if (cell[y][x])
				ox->fill(bx + x * s, by + y * s,
					 s > 3 ? s - 1 : s,
					 s > 3 ? s - 1 : s, on);
	for (i = 0; i < 4; i++)
		ox->button(PAD + i * 84, h - BAR + 6, 78, 30,
			   !i && running ? "Pause" : label[i],
			   i ? OX_BTN_NORMAL : OX_BTN_PRIMARY, 1);
	ox->format(b, sizeof(b), "Step %d, %d alive", gen, live());
	x = w - PAD - 16 - ox->text_w(b, OX_FONT);
	if (x > PAD + 4 * 84)
		ox->text(x, h - BAR + 12, b, OX_FONT, ox->color(OX_TEXT_2));
}

static void press(int i)
{
	switch (i) {
	case 0: running = !running; break;
	case 1: running = 0; step(); break;
	case 2: scatter(); break;
	case 3: running = 0; clear(); break;
	}
	ox->tick_every(running ? 80 : 0);
	ox->redraw();
}

static void click(int x, int y, int down, int twice)
{
	int bx, by, s = board(&bx, &by), w, h;

	(void)twice;
	if (!down)
		return;
	ox->size(&w, &h);
	if (y >= h - BAR) {
		if (x >= PAD && (x - PAD) % 84 < 78 && (x - PAD) / 84 < 4)
			press((x - PAD) / 84);
		return;
	}
	if (x < bx || y < by || x >= bx + s * W || y >= by + s * H)
		return;
	brush = !cell[(y - by) / s][(x - bx) / s];
	cell[(y - by) / s][(x - bx) / s] = (ox_u8)brush;
	ox->redraw();
}

static void drag(int x, int y)
{
	int bx, by, s = board(&bx, &by);

	if (x < bx || y < by || x >= bx + s * W || y >= by + s * H)
		return;
	cell[(y - by) / s][(x - bx) / s] = (ox_u8)brush;
	ox->redraw();
}

static void key(int k)
{
	if (k == ' ')
		press(0);
	else if (k == 's' || k == OX_RIGHT)
		press(1);
	else if (k == 'r')
		press(2);
	else if (k == 'c')
		press(3);
}

static void tick(void)
{
	step();
	ox->redraw();
}

void ox_main(const struct ox_api *api)
{
	static const struct ox_app app = {
		.title = "Life", .w = 620, .h = 480, .min_w = 380,
		.min_h = 260, .draw = draw, .key = key, .click = click,
		.drag = drag, .tick = tick,
	};

	ox = api;
	start();
	ox->open(&app);
}
