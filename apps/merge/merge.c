/* Slide the tiles; two the same become one. Get to 2048. */
#include "orvix.h"

#define N 4
#define TOP 84
#define PAD 20

static const struct ox_api *ox;
static struct { int cell[N][N], score, best, over, won; } g;
static int from_x, from_y, held, fresh = -1;

static void add(void)
{
	int free = 0, i, k;

	for (i = 0; i < N * N; i++)
		free += !g.cell[i / N][i % N];
	if (!free)
		return;
	k = (int)(ox->random() % (ox_u32)free);
	for (i = 0; i < N * N; i++)
		if (!g.cell[i / N][i % N] && !k--) {
			g.cell[i / N][i % N] = ox->random() % 10 ? 2 : 4;
			fresh = i;
			return;
		}
}

static void again(void)
{
	memset(g.cell, 0, sizeof(g.cell));
	g.score = g.over = g.won = 0;
	add();
	add();
	ox->redraw();
}

static int *at(int dir, int line, int i)
{
	switch (dir) {
	case 0:  return &g.cell[line][i];		/* left */
	case 1:  return &g.cell[line][N - 1 - i];
	case 2:  return &g.cell[i][line];		/* up */
	default: return &g.cell[N - 1 - i][line];
	}
}

static int slide(int dir, int really)
{
	int line, i, moved = 0;

	for (line = 0; line < N; line++) {
		int out[N] = { 0 }, n = 0, last = 0;

		for (i = 0; i < N; i++) {
			int v = *at(dir, line, i);

			if (!v)
				continue;
			if (n && last == v) {
				out[n - 1] = v * 2;
				last = 0;
				if (really) {
					g.score += v * 2;
					if (v * 2 == 2048)
						g.won = 1;
				}
			} else {
				out[n++] = last = v;
			}
		}
		for (i = 0; i < N; i++)
			if (*at(dir, line, i) != out[i]) {
				moved = 1;
				if (really)
					*at(dir, line, i) = out[i];
			}
	}
	return moved;
}

static void go(int dir)
{
	int i;

	if (g.over || !slide(dir, 1))
		return;
	add();
	if (g.score > g.best)
		g.best = g.score;
	for (i = 0; i < 4 && !slide(i, 0); i++)
		;
	g.over = i == 4;
	ox->write("game", &g, sizeof(g));
	ox->redraw();
}

static void box(int x, const char *what, int v)
{
	char b[16];

	ox->round(x, 16, 92, 48, 12, ox->color(OX_CHIP), 255);
	ox->text(x + (92 - ox->text_w(what, OX_FONT)) / 2, 20, what, OX_FONT,
		 ox->color(OX_TEXT_2));
	ox->format(b, sizeof(b), "%d", v);
	ox->text(x + (92 - ox->text_w(b, OX_FONT_BOLD)) / 2, 39, b,
		 OX_FONT_BOLD, ox->color(OX_TEXT));
}

static void draw(void)
{
	static const ox_u32 hue[12] = { 0, 0xeee4da, 0xebd8b6, 0xf2b179,
		0xf59563, 0xf67c5f, 0xe95937, 0xe9c94f, 0xe3b934, 0xdca51c,
		0xc98a06, 0xb3420f };
	int w, h, s, x, y, bx, by;
	char b[16];

	ox->size(&w, &h);
	ox->button(PAD, 24, 96, 32, "New game", OX_BTN_PRIMARY, 1);
	box(w - PAD - 92 * 2 - 10, "Score", g.score);
	box(w - PAD - 92, "Best", g.best);

	s = w - PAD * 2 < h - TOP - PAD ? w - PAD * 2 : h - TOP - PAD;
	s = (s - 10) / N;
	bx = (w - s * N - 10) / 2;
	by = TOP + (h - TOP - PAD - s * N - 10) / 2;
	ox->round(bx, by, s * N + 10, s * N + 10, 16, ox->color(OX_CHIP), 255);
	for (y = 0; y < N; y++)
		for (x = 0; x < N; x++) {
			int v = g.cell[y][x], n = 0, f, px, py;

			px = bx + 5 + x * s;
			py = by + 5 + y * s;
			while (1 << n < v)
				n++;
			ox->round(px + 5, py + 5, s - 10, s - 10, 11, v ?
				  hue[n < 12 ? n : 11] : ox->color(OX_WINDOW),
				  v ? 255 : 120);
			if (!v)
				continue;
			if (fresh == y * N + x)
				ox->frame(px + 5, py + 5, s - 10, s - 10, 11,
					  ox->color(OX_ACCENT), 2);
			ox->format(b, sizeof(b), "%d", v);
			f = s > 56 ? OX_FONT_TITLE : OX_FONT_BOLD;
			ox->text(px + (s - ox->text_w(b, f)) / 2,
				 py + (s - ox->text_h(f)) / 2, b, f,
				 v < 16 ? 0x5a4a38 : 0xffffff);
		}
	if (g.over || g.won) {
		const char *t = g.over ? "No more moves" : "2048! Go on?";
		int tw = ox->text_w(t, OX_FONT_BOLD) + 40;

		ox->round((w - tw) / 2, by + s * 2 - 14, tw, 38, 19,
			  ox->color(OX_FILL), 255);
		ox->text((w - tw) / 2 + 20, by + s * 2 - 5, t, OX_FONT_BOLD,
			 0xffffff);
	}
}

static void key(int k)
{
	if (g.won && !g.over)
		g.won = 0;
	switch (k) {
	case OX_LEFT:  go(0); break;
	case OX_RIGHT: go(1); break;
	case OX_UP:    go(2); break;
	case OX_DOWN:  go(3); break;
	case 'n':      again(); break;
	}
}

static void click(int x, int y, int down, int twice)
{
	int dx = x - from_x, dy = y - from_y;
	int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;

	(void)twice;
	if (down) {
		if (x >= PAD && x < PAD + 96 && y >= 24 && y < 56) {
			again();
			return;
		}
		from_x = x;
		from_y = y;
		held = 1;
		return;
	}
	if (held && (ax > 24 || ay > 24))
		key(ax > ay ? dx < 0 ? OX_LEFT : OX_RIGHT :
		    dy < 0 ? OX_UP : OX_DOWN);
	held = 0;
}

void ox_main(const struct ox_api *api)
{
	static const struct ox_app app = {
		.title = "Merge", .w = 420, .h = 500, .min_w = 340,
		.min_h = 360, .draw = draw, .key = key, .click = click,
	};
	int i, ok;

	ox = api;
	ok = ox->read("game", &g, sizeof(g)) == (int)sizeof(g);
	for (i = 0; i < N * N && ok; i++) {
		int v = g.cell[i / N][i % N];

		ok = !v || (v >= 2 && v <= 1 << 17 && !(v & (v - 1)));
	}
	if (!ok) {
		memset(&g, 0, sizeof(g));
		again();
	}
	ox->open(&app);
}
