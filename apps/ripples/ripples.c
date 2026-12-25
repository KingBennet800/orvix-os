/* Waves: every place wants to be where its neighbors are. */
#include "kit.h"

#define PW 240
#define PH 160
static short a[PW * PH], b[PW * PH], *now = a, *was = b;
static u8 pix[PW * PH];
static u32 pal[256];
static int rain, wall, t;

static void start(void)
{
	int i;

	for (i = 0; i < 256; i++)
		pal[i] = i < 128 ? mix(0x06204a, 0x2a86c8, i * 2) : mix(0x2a86c8,
			 0xf0fcff, (i - 128) * 2);
}

static void drop(int x, int y, int r, int v)
{
	int i, k;

	for (i = -r; i <= r; i++)
		for (k = -r; k <= r; k++)
			if (i * i + k * k <= r * r && x + k > 0 && y + i > 0 &&
			    x + k < PW - 1 && y + i < PH - 1)
				now[(y + i) * PW + x + k] = (short)v;
}

static void touch(int x, int y)
{
	if (y < H - 50)
		drop(x * PW / W, y * PH / H, 3, -2400);
}

static int solid(int x, int y)
{
	return wall && x > PW / 2 - 3 && x < PW / 2 + 2 && absi(absi(y - PH / 2)
	       - 16) > 5;
}

static void every(void)
{
	int s, x, y;
	short *q;

	t++;
	if (rain && !rnd(4))
		drop(rnd(PW), rnd(PH), 2, -1500);
	if (wall)
		for (y = 1; y < PH - 1; y++)
			now[y * PW + 8] = (short)(sn(t * 52) / 26);
	for (s = 0; s < 2; s++) {
		for (y = 1; y < PH - 1; y++) {
			short *p = now + y * PW, *o = was + y * PW;

			for (x = 1; x < PW - 1; x++) {
				int v = (p[x - 1] + p[x + 1] + p[x - PW] +
					 p[x + PW]) / 2 - o[x];

				o[x] = (short)(v - v / 90);
			}
		}
		for (y = 1; wall && y < PH - 1; y++)
			for (x = PW / 2 - 3; x < PW / 2 + 3; x++)
				if (solid(x, y))
					was[y * PW + x] = 0;
		q = now, now = was, was = q;
	}
	redraw();
}

static void act(int k)
{
	if (k == 'r') rain = !rain;
	if (k == 'w') wall = !wall;
	if (k == 'n' || k == 'w') {
		memset(a, 0, sizeof(a));
		memset(b, 0, sizeof(b));
	}
	redraw();
}

static void draw(void)
{
	int x, y;

	for (y = 1; y < PH - 1; y++)
		for (x = 1; x < PW - 1; x++) {
			int i = y * PW + x, v = 100 + (now[i - 1] - now[i + 1] +
				now[i - PW] - now[i + PW]) / 9 + now[i] / 40;

			pix[i] = (u8)(solid(x, y) ? 255 : clamp(v, 0, 254));
		}
	for (x = 0; x < PW; x++)
		pix[x] = pix[x + PW], pix[(PH - 1) * PW + x] = pix[(PH - 2) * PW
								   + x];
	for (y = 0; y < PH; y++)
		pix[y * PW] = pix[y * PW + 1], pix[y * PW + PW - 1] = pix[y * PW
								+ PW - 2];
	pal[255] = 0x2a2a34;
	ox->screen(0, 0, W, H, pix, pal, PW, PH);
	x = chip('r', 14, H - 42, "Rain", rain);
	x = chip('w', x, H - 42, "Two gaps", wall);
	chip('n', x, H - 42, "Still", 0);
}

APP("Ripples", 660, 460, 340, 240, 30, .start = start, .draw = draw,
    .act = act, .every = every, .down = touch, .move = touch);
