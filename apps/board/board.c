/* A board with cards. */
#include "kit.h"

static struct { int n; struct { char t[64]; u8 col, hue; } c[60]; } d;
static char text[64];
static int grab = -1, gx, gy, moved, h_[60], top_[60];
static const char *const name[3] = { "To do", "Doing", "Done" };

static void start(void)
{
	static const char *const first[4] = { "Click here and type a new card",
		"Drag me to Doing", "Drop me on Bin", "Open the App Store" };
	int i;

	if (load("cards", &d, sizeof(d)))
		return;
	for (i = 0; i < 4; i++) {
		strlcpy(d.c[i].t, first[i], 64);
		d.c[i].col = (u8)(i == 3 ? 2 : 0);
		d.c[i].hue = (u8)i;
	}
	d.n = 4;
}

static void act(int k)
{
	redraw();
	if (k == '\n' && *text && d.n < 60) {
		strlcpy(d.c[d.n].t, text, 64);
		d.c[d.n].col = 0;
		d.c[d.n].hue = (u8)rnd(6);
		d.n++;
		text[0] = 0;
	} else if (k == ID + 1) {		/* what is done goes */
		int i, w = 0;

		for (i = 0; i < d.n; i++)
			if (d.c[i].col != 2)
				d.c[w++] = d.c[i];
		d.n = w;
	} else
		edit(text, sizeof(text), k);
	save("cards", &d, sizeof(d));
}

static int cw(void) { return (W - 32) / 3; }

static void down(int x, int y)
{
	int i;

	grab = -1;
	for (i = 0; i < d.n; i++) {
		int cx = 16 + d.c[i].col * cw();

		if (x > cx && x < cx + cw() - 8 && y > top_[i] && y < top_[i] +
		    h_[i]) {
			if (x < cx + 26 && y < top_[i] + 30) {
				d.c[i].hue = (u8)((d.c[i].hue + 1) % 6);
				redraw();
				return;
			}
			grab = i;
			gx = x - cx, gy = y - top_[i];
			moved = 0;
		}
	}
}

static void move(int x, int y)
{
	(void)x; (void)y;
	if (grab >= 0)
		moved = 1, redraw();
}

static void up(int x, int y)
{
	int i, to, at = 0;
	typeof(d.c[0]) c;

	if (grab < 0)
		return;
	i = grab;
	grab = -1;
	redraw();
	if (!moved)
		return;
	c = d.c[i];
	memmove(d.c + i, d.c + i + 1, sizeof(c) * (unsigned)(d.n - i - 1));
	memmove(top_ + i, top_ + i + 1, 4 * (unsigned)(d.n - i - 1));
	d.n--;
	if (y > H - 50 && x > W - 120)		/* the bin */
		goto out;
	to = clamp((x - 16) / cw(), 0, 2);
	for (at = 0; at < d.n; at++)		/* before the one below it */
		if (d.c[at].col == to && top_[at] > y - gy)
			break;
	memmove(d.c + at + 1, d.c + at, sizeof(c) * (unsigned)(d.n - at));
	c.col = (u8)to;
	d.c[at] = c;
	d.n++;
out:
	save("cards", &d, sizeof(d));
}

static int one(int i, int x, int y, int w, int lift)
{
	int h;
	u32 back = lift ? mix(C_BACK, C_ACC, 40) : C_BACK;

	/* first where it is not seen, to know how high it is */
	h = para(x + 30, -4000, w - 40, d.c[i].t, F_TEXT, C_TEXT) + 20;
	if (y < H - 60 || lift) {
		rbox(x, y + 2, w, h, 10, C_LINE);
		rbox(x, y, w, h, 10, back);
		disc(x + 15, y + 19, 6, hsv(d.c[i].hue * 58 + 8, 170, 235));
		para(x + 30, y + 10, w - 40, d.c[i].t, F_TEXT, C_TEXT);
	}
	return h;
}

static void draw(void)
{
	int i, k, w = cw(), y;

	for (k = 0; k < 3; k++) {
		int x = 16 + k * w, n = 0;

		rbox(x, 14, w - 8, H - 72, 14, C_CHIP);
		for (i = 0; i < d.n; i++)
			n += d.c[i].col == k;
		say(x + 14, 24, F_BOLD, C_TEXT, "%s", name[k]);
		rsay(x + w - 22, 24, F_TEXT, C_TEXT2, "%d", n);
		y = 54;
		for (i = 0; i < d.n; i++) {
			if (d.c[i].col != k)
				continue;
			top_[i] = y;
			if (i == grab && moved) {
				h_[i] = para(x + 38, -4000, w - 64, d.c[i].t,
					     F_TEXT, C_TEXT) + 20;
				ring(x + 8, y, w - 24, h_[i], 10, C_TEXT3, 1);
			} else {
				h_[i] = one(i, x + 8, y, w - 24, 0);
			}
			y += h_[i] + 8;
		}
	}
	field(0, 16, H - 46, W - 250, text, "A new card, and Enter", 1);
	btn(ID + 1, W - 222, H - 46, 100, 34, "Clear Done", 0);
	btn(0, W - 112, H - 46, 96, 34, "Bin", 0);
	if (grab >= 0 && moved)
		one(grab, mx - gx + 8, my - gy, w - 24, 1);
}

APP("Board", 700, 480, 480, 320, .start = start, .draw = draw, .act = act,
    .down = down, .move = move, .up = up);
