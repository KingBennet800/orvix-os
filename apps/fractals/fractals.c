/* Fractals, with 28 bits behind the point and no FPU. */
#include "kit.h"

#define PW 320
#define PH 220
static u8 pix[PW * PH];
static u32 pal[256];
static i64 cx, cy, step, jx, jy;
static int julia, row, pass, colors, deep;

static void colors_(void)
{
	int i;

	for (i = 0; i < 255; i++)
		pal[i] = colors == 0 ? hsv((230 + i * 5) % 360, 200 - i / 3,
					   60 + sn(i * 24) / 100 + 30) :
			 colors == 1 ? RGB(128 + sn(i * 16) / 130, 128 + sn(i *
					   16 + 200) / 130, 128 + sn(i * 16 +
					   420) / 130) :
			 colors == 2 ? mix(0x0a0510, 0xffc060, absi(i * 9 % 512
					   - 256)) :
			 mix(0x101820, 0xe8f4ff, absi(i * 13 % 512 - 256));
	pal[255] = 0x05050c;
}

static void again(void)
{
	row = pass = 0;
	redraw();
}

static void home(void)
{
	cx = julia ? 0 : -((i64)3 << 26);
	cy = 0;
	step = ((i64)7 << 27) / PW;
	deep = 0;
	again();
}

static void start(void)
{
	colors_();
	home();
}

static int count(i64 x, i64 y, int most)
{
	i64 a = x, b = y, ka = julia ? jx : x, kb_ = julia ? jy : y, a2, b2;
	int i;

	for (i = 0; i < most; i++) {
		a2 = a * a >> 28, b2 = b * b >> 28;
		if (a2 + b2 > (i64)4 << 28)
			return i % 255;
		b = (a * b >> 27) + kb_;
		a = a2 - b2 + ka;
	}
	return 255;
}

static void every(void)
{
	int n = 0, x, s = pass == 0 ? 4 : 1, most = 90 + deep * 26, k, r;
	u32 t = ox->ms();

	if (pass > 1)
		return;
	while (row < PH && ox->ms() - t < 24 && n++ < PH) {
		i64 y = cy + (row - PH / 2) * step;

		for (x = 0; x < PW; x += s) {
			int c = count(cx + (x - PW / 2) * step, y, most);

			for (r = 0; r < s; r++)
				for (k = 0; k < s; k++)
					if (row + r < PH)
						pix[(row + r) * PW + x + k] =
							(u8)c;
		}
		row += s;
	}
	if (row >= PH)
		row = 0, pass++;
	redraw();
}

static void down(int x, int y)
{
	if (deep > 19)
		return;
	cx += (x * PW / W - PW / 2) * step;
	cy += (y * PH / H - PH / 2) * step;
	step = step * 10 / 23;
	deep++;
	again();
}

static void act(int k)
{
	i64 m = step * 40;

	if (k == OX_LEFT) cx -= m;
	else if (k == OX_RIGHT) cx += m;
	else if (k == OX_UP) cy -= m;
	else if (k == OX_DOWN) cy += m;
	else if (k == '+') { down(W / 2, H / 2); return; }
	else if ((k == '\b' || k == '-') && deep) step = step * 23 / 10, deep--;
	else if (k == 'h') { home(); return; }
	else if (k == 'c') {
		colors = (colors + 1) % 4;
		colors_();
		redraw();
		return;
	} else if (k == 'j') {
		jx = cx, jy = cy;
		julia = !julia;
		home();
		return;
	} else
		return;
	again();
}

static void wheel(int n)
{
	act(n > 0 ? '+' : '-');
}

static void draw(void)
{
	int x = 12;

	ox->screen(0, 0, W, H, pix, pal, PW, PH);
	x = chip('h', x, H - 42, "All of it", 0);
	x = chip('\b', x, H - 42, "Back out", 0);
	x = chip('j', x, H - 42, "Julia", julia);
	chip('c', x, H - 42, "Colors", 0);
	abox(8, 8, 150, 28, 8, 0, 120);
	say(18, 12, F_TEXT, 0xffffff, pass > 1 ? "Step %d" : "Step %d ...",
	    deep);
}

APP("Fractals", 660, 460, 360, 260, 30, .start = start, .draw = draw,
    .act = act, .every = every, .down = down, .wheel = wheel);
