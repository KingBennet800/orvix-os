/* Shadows in layers. */
#include "kit.h"

static struct { int v[5]; } d = { { 24, 50, 12, 4, 20 } };
static int grab = -1;
static char css[400];
static const char *const name[5] = { "Height", "Softness", "Darkness", "Layers",
				     "Corners" };
static const int lo[5] = { 0, 0, 2, 1, 0 }, hi[5] = { 80, 100, 40, 6, 60 };

static void start(void) { load("shadow", &d, sizeof(d)); }

static void layer(int i, int *y, int *blur, int *al)	/* al in thousandths */
{
	int p = 1 << (d.v[3] - 1 - i);

	*y = MAX(d.v[0] / p, d.v[0] ? 1 : 0);
	*blur = *y * (50 + d.v[1] * 2) / 100 + 1;
	*al = d.v[2] * 10 / d.v[3] + 5;
}

static void words(void)
{
	int i, y, b, a, n;

	strlcpy(css, "box-shadow:", sizeof(css));
	for (i = 0; i < d.v[3]; i++) {
		layer(i, &y, &b, &a);
		n = (int)strlen(css);
		ox->format(css + n, (int)sizeof(css) - n, "%s 0 %dpx %dpx "
			   "rgb(0 0 0 / %d.%d%%)", i ? "," : "", y, b, a / 10, a %
			   10);
	}
	n = (int)strlen(css);
	ox->format(css + n, (int)sizeof(css) - n, "; border-radius: %dpx;",
		   d.v[4]);
}

static void move(int x, int y)
{
	(void)y;
	if (grab < 0)
		return;
	d.v[grab] = lo[grab] + (clamp(x - 110, 0, W - 180) * (hi[grab] - lo[grab]
		    ) + (W - 180) / 2) / MAX(W - 180, 1);
	redraw();
}

static void down(int x, int y)
{
	int i = (y - (H - 266)) / 32;

	grab = y > H - 266 && i < 5 ? i : -1;
	move(x, y);
}

static void up(int x, int y)
{
	(void)x; (void)y;
	grab = -1;
	save("shadow", &d, sizeof(d));
}

static void act(int k)
{
	redraw();
	if (k == 'n') {
		d.v[0] = 4 + rnd(60), d.v[1] = 20 + rnd(80), d.v[2] = 6 + rnd(24);
		d.v[3] = 1 + rnd(6), d.v[4] = rnd(50);
	}
	if (k == 's') {
		words();
		strlcat(css, "\n", sizeof(css));
		ox->notice(ox->write("shadow.css", css, (int)strlen(css)) > 0 ?
			   "It is in Files, Apps, Shadows: shadow.css" :
			   "There is no room for it.");
	}
}

static void draw(void)
{
	int i, k, y, b, a, top = H - 276, bw = MIN(W / 2, 260), bh = top / 2,
	    bx = (W - bw) / 2, by = (top - bh) / 2 - 6;

	box(0, 0, W, top, 0xeef0f6);
	for (i = 0; i < d.v[3]; i++) {
		int n;

		layer(i, &y, &b, &a);
		n = clamp(b, 1, 14);		/* rings, one in another */
		for (k = 0; k < n; k++) {
			int g = b - (2 * k + 1) * b / n;

			abox(bx - g, by + y - g, bw + 2 * g, bh + 2 * g,
			     MAX(d.v[4] + g, 2), 0, MAX(a * 255 / 1000 / n, 1));
		}
	}
	rbox(bx, by, bw, bh, d.v[4], 0xffffff);
	mid(W / 2, by + bh / 2 - 12, F_TITLE, 0x2a2a38, "A box");
	btn('n', 12, 12, 96, 32, "Surprise", 0);
	btn('s', W - 76, 12, 64, 32, "Save", 1);
	for (i = 0; i < 5; i++) {
		int w = W - 180, at = (d.v[i] - lo[i]) * w / (hi[i] - lo[i]);

		y = H - 266 + i * 32;
		say(18, y + 6, F_TEXT, C_TEXT, "%s", name[i]);
		rbox(110, y + 13, w, 6, 3, C_CHIP);
		if (at > 4)
			rbox(110, y + 13, at, 6, 3, C_FILL);
		disc(110 + at, y + 16, 9, C_FILL);
		rsay(W - 18, y + 6, F_BOLD, C_TEXT, i == 1 || i == 2 ? "%d%%" :
		     "%d", d.v[i]);
	}
	words();
	rbox(12, H - 102, W - 24, 90, 10, C_FIELD);
	para(24, H - 96, W - 48, css, F_TEXT, C_TEXT2);
}

APP("Shadows", 520, 600, 400, 480, .start = start, .draw = draw, .act = act,
    .down = down, .move = move, .up = up);
