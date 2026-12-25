/* Islands out of noise. */
#include "kit.h"

#define PW 300
#define PH 210
static u8 pix[PW * PH];
static u8 high[PW * PH];
static u32 pal[256];
static int no = 1, sea = 100, light, kept;
static char name[16];

static int hash(int x, int y)
{
	u32 h = (u32)x * 374761393u + (u32)y * 668265263u + (u32)no * 1274126177u;

	h = (h ^ h >> 13) * 1274126177u;
	return (int)((h ^ h >> 16) & 255);
}

static int noise(int x, int y, int s)		/* one hill per s places */
{
	int gx = x / s, gy = y / s, u = x % s * 256 / s, v = y % s * 256 / s,
	    a, b;

	u = u * u / 256 * (768 - 2 * u) / 256;
	v = v * v / 256 * (768 - 2 * v) / 256;
	a = hash(gx, gy) * (256 - u) + hash(gx + 1, gy) * u;
	b = hash(gx, gy + 1) * (256 - u) + hash(gx + 1, gy + 1) * u;
	return (a / 256 * (256 - v) + b / 256 * v) / 256;
}

static void paint(void)
{
	int x, y;

	for (y = 0; y < PH; y++)
		for (x = 0; x < PW; x++) {
			int h = high[y * PW + x], s = 0, k;

			if (x && y)
				s = light ? high[y * PW + x - 1] - h : h -
				    high[(y - 1) * PW + x - 1];
			if (h < sea) {
				pix[y * PW + x] = (u8)clamp(31 - (sea - h) * 31 /
							    70, 0, 31);
				continue;
			}
			h = (h - sea) * 255 / (256 - sea);
			k = h < 9 ? 0 : h < 60 ? 1 : h < 105 ? 2 : h < 150 ? 3 :
			    4;
			pix[y * PW + x] = (u8)(32 + k * 16 + clamp(8 + s * 2, 0,
								   15));
		}
	redraw();
}

static void make(void)
{
	static const char *const a[12] = { "Mar", "Tol", "Ves", "Kir", "Ora",
		"Sen", "Bal", "Nur", "Ilo", "Fen", "Cas", "Ruv" }, *const b[12] =
		{ "ona", "eth", "ika", "mere", "ossa", "und", "arra", "il",
		  "enna", "oro", "ay", "isk" };
	int x, y;

	for (y = 0; y < PH; y++)
		for (x = 0; x < PW; x++) {
			int h = noise(x, y, 64) * 8 + noise(x + 500, y, 30) * 4 +
				noise(x, y + 500, 14) * 2 + noise(x + 900, y +
				900, 7), ex = (x - PW / 2) * 100 / (PW / 2),
			    ey = (y - PH / 2) * 100 / (PH / 2);

			h = h / 15 + 48 - (ex * ex + ey * ey) / 90;
			high[y * PW + x] = (u8)clamp(h, 0, 255);
		}
	ox->format(name, sizeof(name), "%s%s", a[hash(1, 2) % 12], b[hash(3, 4)
								% 12]);
	paint();
}

static void start(void)
{
	static const u32 col[5] = { 0xe8d8a0, 0x7ab85a, 0x4a8a48, 0x8a7a6a,
				    0xf4f4f8 };
	int i, k;

	for (i = 0; i < 32; i++)
		pal[i] = mix(0x123a6a, 0x58b8d8, i * 8);
	for (i = 0; i < 5; i++)
		for (k = 0; k < 16; k++)
			pal[32 + i * 16 + k] = k < 8 ? mix(col[i], 0x1a2030, (8 -
				k) * 14) : mix(col[i], 0xffffff, (k - 8) * 12);
	no = 1 + rnd(9999);
	load("kept", &kept, sizeof(kept));
	make();
}

static void act(int k)
{
	if (k == 'n' || k == OX_RIGHT) no = no % 9999 + 1, make();
	if (k == OX_LEFT) no = no > 1 ? no - 1 : 9999, make();
	if (k == OX_DOWN && sea > 60) sea -= 8, paint();
	if (k == OX_UP && sea < 170) sea += 8, paint();
	if (k == 'l') light = !light, paint();
	if (k == 's') kept = no, save("kept", &kept, sizeof(kept)), redraw();
	if (k == 'b' && kept) no = kept, make();
}

static void draw(void)
{
	int x = 14;

	ox->screen(0, 0, W, H, pix, pal, PW, PH);
	mid(W / 2, 14, F_TITLE, 0xffffff, "%s", name);
	mid(W / 2, 46, F_TEXT, 0xe0f0ff, "Number %d", no);
	x = chip('n', x, H - 42, "Another", 0);
	x = chip(OX_UP, x, H - 42, "Sea +", 0);
	x = chip(OX_DOWN, x, H - 42, "Sea -", 0);
	x = chip('l', x, H - 42, "Light", 0);
	x = chip('s', x, H - 42, kept == no ? "Kept" : "Keep", kept == no);
	if (kept && kept != no)
		chip('b', x, H - 42, "Back to it", 0);
}

APP("Islands", 660, 470, 500, 280, .start = start, .draw = draw, .act = act);
