/* Colors that belong together. */
#include "kit.h"

static struct { int h, s, v, how, dark; } d = { 14, 190, 235, 1, 0 };
static int grab;
static const char *const how[6] = { "Opposite", "Neighbors", "Three", "Four",
				    "Split", "One color" };

static void start(void) { load("palette", &d, sizeof(d)); }

static u32 col(int i)
{
	static const short off[6][5] = { { 0, 0, 180, 180, 0 }, { 0, 30, 330, 60,
		300 }, { 0, 120, 240, 0, 120 }, { 0, 90, 180, 270, 0 }, { 0, 150,
		210, 0, 180 }, { 0, 0, 0, 0, 0 } };
	int h = (d.h + off[d.how][i]) % 360, s = d.s, v = d.v;

	if (d.how == 5)
		s = clamp(d.s - 80 + i * 35, 20, 255), v = clamp(255 - i * 45, 40,
								 255);
	else if ((d.how == 0 && (i == 1 || i == 3)) || (d.how == 2 && i > 2) ||
		 (d.how == 3 && i > 3) || (d.how == 4 && i > 2))
		s = s / 2, v = MIN(v + 25, 255);
	return hsv(h, s, v);
}

static void act(int k)
{
	redraw();
	if (k >= '1' && k <= '6') d.how = k - '1';
	if (k == 'd') d.dark = !d.dark;
	if (k == OX_LEFT) d.h = (d.h + 355) % 360;
	if (k == OX_RIGHT) d.h = (d.h + 5) % 360;
	if (k == OX_UP) d.s = MIN(d.s + 10, 255);
	if (k == OX_DOWN) d.s = MAX(d.s - 10, 0);
	if (k == 'n') d.h = rnd(360), d.s = 90 + rnd(150), d.v = 170 + rnd(80),
		      d.how = rnd(6);
	if (k == 's') {
		char t[240];

		ox->format(t, sizeof(t), ":root {\n  --color-1: #%06x;\n  "
			   "--color-2: #%06x;\n  --color-3: #%06x;\n  "
			   "--color-4: #%06x;\n  --color-5: #%06x;\n}\n", col(0),
			   col(1), col(2), col(3), col(4));
		ox->notice(ox->write("palette.css", t, (int)strlen(t)) > 0 ?
			   "It is in Files, Apps, Harmony: palette.css" :
			   "There is no room for it.");
	}
	save("palette", &d, sizeof(d));
}

static void move(int x, int y)
{
	int ex = x - 130, ey = y - 176, r;

	if (!grab)
		return;
	r = (int)root((u32)(ex * ex + ey * ey));
	d.h = angle(ey, ex) * 360 / 1024;
	d.s = clamp(r * 255 / 104, 0, 255);
	redraw();
}

static void down(int x, int y)
{
	int ex = x - 130, ey = y - 176;

	grab = ex * ex + ey * ey < 116 * 116;
	move(x, y);
}

static void up(int x, int y)
{
	(void)x; (void)y;
	grab = 0;
	save("palette", &d, sizeof(d));
}

static void draw(void)
{
	static u32 px[104 * 104];
	int i, k, x = 14, y, w;
	u32 back = d.dark ? 0x16161e : 0xfcfcfa, ink = d.dark ? 0xf0f0f4 :
		   0x20202a, dim = mix(ink, back, 110);

	for (i = 0; i < 6; i++)
		x = chip('1' + i, x, 11, how[i], i == d.how);
	for (i = 0; i < 104; i++)
		for (k = 0; k < 104; k++) {
			int ex = k * 2 - 103, ey = i * 2 - 103,
			    r = (int)root((u32)(ex * ex + ey * ey));

			px[i * 104 + k] = r > 104 ? C_BACK : hsv(angle(ey, ex) *
				360 / 1024, r * 255 / 104, d.v);
		}
	ox->image(26, 72, 208, 208, px, 104, 104);
	for (i = 4; i >= 0; i--) {
		static const short off[6][5] = { { 0, 0, 180, 180, 0 }, { 0, 30,
			330, 60, 300 }, { 0, 120, 240, 0, 120 }, { 0, 90, 180,
			270, 0 }, { 0, 150, 210, 0, 180 }, { 0, 0, 0, 0, 0 } };
		int a = (d.h + off[d.how][i]) * 1024 / 360, r = d.s * 104 / 255,
		    qx = 130 + r * cs(a) / 16384, qy = 176 + r * sn(a) / 16384;

		if (d.how != 5 || !i) {
			line(130, 176, qx, qy, 1, 0xffffff);
			disc(qx, qy, i ? 7 : 11, 0xffffff);
			disc(qx, qy, i ? 5 : 8, col(i));
		}
	}
	w = (W - 266) / 5;
	for (i = 0; i < 5; i++) {
		rbox(254 + i * w, 72, w - 6, 90, 12, col(i));
		mid(254 + i * w + w / 2 - 3, 168, F_TEXT, C_TEXT2, "%06x",
		    col(i));
	}
	btn('n', 254, 204, 100, 34, "Surprise", 0);
	btn('d', 362, 204, 80, 34, d.dark ? "Light" : "Dark", 0);
	btn('s', 450, 204, 80, 34, "Save", 1);
	y = 296;
	rbox(16, y, W - 32, H - y - 14, 14, back);
	ring(16, y, W - 32, H - y - 14, 14, C_LINE, 1);
	rbox(16, y, W - 32, 34, 14, col(0));
	disc(36, y + 17, 7, col(2));
	say(52, y + 7, F_BOLD, ink_on(col(0)), "A page of yours");
	say(36, y + 48, F_TITLE, ink, "It could look like this");
	say(36, y + 80, F_TEXT, dim, "With a button, a link, and three cards.");
	rbox(36, y + 108, 96, 32, 16, col(0));
	mid(84, y + 115, F_BOLD, ink_on(col(0)), "Begin");
	say(148, y + 115, F_BOLD, mix(col(2), ink, 60), "Read more");
	w = (W - 330) / 3;
	for (i = 0; i < 3; i++) {
		rbox(300 + i * w, y + 48, w - 8, H - y - 76, 10, mix(back, col(i +
		     1), 60));
		rbox(300 + i * w, y + 48, w - 8, 34, 10, col(i + 1));
		box(308 + i * w, y + 94, w * 2 / 3, 4, dim);
		box(308 + i * w, y + 104, w / 2, 4, dim);
	}
}

APP("Harmony", 640, 480, 560, 450, .start = start, .draw = draw, .act = act,
    .down = down, .move = move, .up = up);
