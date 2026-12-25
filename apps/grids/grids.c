/* A layout grid. */
#include "kit.h"

static struct { int v[4]; } d = { { 1280, 12, 24, 48 } };
static int hot = 4;
static const char *const name[4] = { "Page", "Columns", "Gutter", "Margin" };
static const int lo[4] = { 320, 1, 0, 0 }, hi[4] = { 2560, 16, 80, 240 },
		 by[4] = { 20, 1, 2, 4 };
static const ox_u16 size[5] = { 390, 768, 1024, 1280, 1440 };

static void start(void) { load("grid", &d, sizeof(d)); }

static int col100(void)			/* hundredths of a pixel */
{
	return (d.v[0] - 2 * d.v[3] - (d.v[1] - 1) * d.v[2]) * 100 / d.v[1];
}

static void set(int i, int to)
{
	int was = d.v[i];

	d.v[i] = clamp(to, lo[i], hi[i]);
	if (col100() < 100)
		d.v[i] = was;
	save("grid", &d, sizeof(d));
	redraw();
}

static void act(int k)
{
	int i;

	redraw();
	if (k >= ID && k < ID + 8)
		set((k - ID) / 2, d.v[(k - ID) / 2] + ((k & 1) ? by[(k - ID) / 2]
		    : -by[(k - ID) / 2]));
	if (k >= '1' && k <= '5') {
		d.v[0] = size[k - '1'];
		d.v[1] = k == '1' ? 4 : k == '2' ? 8 : 12;
		d.v[2] = k == '1' ? 16 : 24;
		d.v[3] = k == '1' ? 16 : k == '2' ? 32 : 48;
		set(0, d.v[0]);
	}
	if (k == OX_LEFT) hot = MAX(hot - 1, 1);
	if (k == OX_RIGHT) hot = MIN(hot + 1, d.v[1]);
	if (k == 'f') {			/* the margin that makes it whole */
		for (i = 0; i < 60; i++)
			if (col100() % 100 && d.v[3] < 240)
				d.v[3]++;
		set(3, d.v[3]);
	}
	if (k == 's') {
		char t[300];

		ox->format(t, sizeof(t), ".grid {\n  display: grid;\n  "
			   "grid-template-columns: repeat(%d, minmax(0, 1fr));\n"
			   "  gap: %dpx;\n  max-width: %dpx;\n  margin-inline: "
			   "auto;\n  padding-inline: %dpx;\n}\n", d.v[1], d.v[2],
			   d.v[0], d.v[3]);
		ox->notice(ox->write("grid.css", t, (int)strlen(t)) > 0 ?
			   "It is in Files, Apps, Grids: grid.css" :
			   "There is no room for it.");
	}
}

static void draw(void)
{
	int i, c = col100(), w = W - 32, w2 = (W - 32) / 4, x = 16, y;
	char t[8] = "";

	hot = MIN(hot, d.v[1]);
	for (i = 0; i < 5; i++) {
		ox->format(t, sizeof(t), "%d", size[i]);
		x = chip('1' + i, x, 11, t, d.v[0] == size[i]);
	}
	chip('s', W - 70, 11, "Save", 0);
	for (i = 0; i < 4; i++) {
		x = 16 + i * w2;
		say(x, 54, F_TEXT, C_TEXT2, "%s", name[i]);
		btn(ID + i * 2, x, 78, 28, 30, "-", 0);
		mid(x + 56, 83, F_BOLD, C_TEXT, "%d", d.v[i]);
		btn(ID + i * 2 + 1, x + 84, 78, 28, 30, "+", 0);
	}
	say(16, 122, F_TITLE, c % 100 ? 0xd9822b : C_TEXT, c % 100 ?
	    "A column is %d.%02d px" : "A column is %d px", c / 100, c % 100);
	if (c % 100)
		btn('f', W - 176, 120, 160, 32, "Make it whole", 0);
	y = 164;
	rbox(16, y, w, H - y - 74, 8, C_FIELD);
	for (i = 0; i < d.v[1]; i++) {
		int a = d.v[3] * 100 + i * (c + d.v[2] * 100), px = 16 + (int)((
			i64)a * w / (d.v[0] * 100)), pw = (int)((i64)(a + c) * w
			/ (d.v[0] * 100)) + 16 - px;

		box(px, y, MAX(pw, 1), H - y - 74, i < hot ? mix(C_FIELD, C_ACC,
		    130) : mix(C_FIELD, C_ACC, 50));
		if (pw > 16)
			mid(px + pw / 2, y + 8, F_TEXT, C_TEXT2, "%d", i + 1);
	}
	i = c * hot + d.v[2] * 100 * (hot - 1);
	say(16, H - 62, F_BOLD, C_TEXT, "%d of %d columns: %d.%02d px, %d.%d%%",
	    hot, d.v[1], i / 100, i % 100, i / d.v[0], i * 10 / d.v[0] % 10);
	say(16, H - 36, F_TEXT, C_TEXT2, "Left and Right change how many are "
	    "taken together");
}

static void down(int x, int y)
{
	if (y > 170 && y < H - 74) {
		hot = clamp((x - 16) * d.v[1] / MAX(W - 32, 1) + 1, 1, d.v[1]);
		redraw();
	}
}

APP("Grids", 560, 480, 490, 360, .start = start, .draw = draw, .act = act,
    .down = down);
