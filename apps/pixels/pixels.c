/* A pixel editor. */
#include "kit.h"

#define MOST 32
static struct { int n; u8 px[MOST * MOST]; } d;
static u8 undo[20][MOST * MOST];
static int undos, tool, ink = 3, mirror, last = -1;
static const u32 col[17] = { 0, 0x1a1c2c, 0xffffff, 0xe8453c, 0xf58a3c, 0xffcd45,
	0x9ad84a, 0x38b764, 0x257179, 0x29366f, 0x3b5dc9, 0x41a6f6, 0x73eff7,
	0x8a4fd0, 0xf06ab0, 0x8a5a3a, 0x94a3b8 };

static void start(void)
{
	static const char heart[] = "01100110111111111111111111111111"
				    "011111100011110000011000";
	int i;

	if (load("picture", &d, sizeof(d)) && (d.n == 16 || d.n == 32))
		return;
	memset(&d, 0, sizeof(d));
	d.n = 16;
	for (i = 0; i < 56; i++)
		if (heart[i] == '1')
			d.px[(4 + i / 8) * MOST + 4 + i % 8] = 3;
}

static void keep(void)
{
	if (undos == 20) {
		memmove(undo, undo + 1, sizeof(undo[0]) * 19);
		undos--;
	}
	memcpy(undo[undos++], d.px, sizeof(d.px));
}

static void fill_(int s, int from, int to)
{
	static ox_u16 q[MOST * MOST];
	int a = 0, z = 1, i;
	static const signed char dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };

	if (from == to)
		return;
	q[0] = (ox_u16)s;
	d.px[s] = (u8)to;
	while (a < z)
		for (s = q[a++], i = 0; i < 4; i++) {
			int x = s % MOST + dx[i], y = s / MOST + dy[i];

			if (x < 0 || y < 0 || x >= d.n || y >= d.n ||
			    d.px[y * MOST + x] != from)
				continue;
			d.px[y * MOST + x] = (u8)to;
			q[z++] = (ox_u16)(y * MOST + x);
		}
}

static void put(int x, int y)
{
	int s;

	if (x < GX || y < GY)
		return;
	x = (x - GX) / GS, y = (y - GY) / GS;
	s = y * MOST + x;
	if (x >= d.n || y >= d.n || s == last)
		return;
	if (last < 0)
		keep();
	last = s;
	if (tool == 1)
		fill_(s, d.px[s], ink);
	else if (tool == 3)
		ink = d.px[s] ? d.px[s] : ink, tool = 0;
	else {
		d.px[s] = (u8)(tool == 2 ? 0 : ink);
		if (mirror)
			d.px[y * MOST + d.n - 1 - x] = d.px[s];
	}
	redraw();
}

static void down(int x, int y) { last = -1; put(x, y); }
static void move(int x, int y) { if (last >= 0 && tool != 1) put(x, y); }

static void up(int x, int y)
{
	(void)x; (void)y;
	last = -1;
	save("picture", &d, sizeof(d));
}

static void export_(void)
{
	static u8 f[54 + 32 * 32 * 3];
	int x, y, all = 54 + d.n * d.n * 3;
	u8 *p = f + 54;

	memset(f, 0, sizeof(f));
	f[0] = 'B', f[1] = 'M';
	f[2] = (u8)all, f[3] = (u8)(all >> 8);
	f[10] = 54, f[14] = 40;
	f[18] = f[22] = (u8)d.n;
	f[26] = 1, f[28] = 24;
	for (y = d.n - 1; y >= 0; y--)
		for (x = 0; x < d.n; x++) {
			int k = d.px[y * MOST + x];
			u32 c = k ? col[k] : 0xffffff;

			*p++ = (u8)c, *p++ = (u8)(c >> 8), *p++ = (u8)(c >> 16);
		}
	ox->notice(ox->write("pixels.bmp", f, all) == all ?
		   "It is in Files, Apps, Pixels: pixels.bmp" :
		   "There is no room for it.");
}

static void act(int k)
{
	redraw();
	if (k == 'p') tool = 0;
	if (k == 'b') tool = 1;
	if (k == 'e') tool = 2;
	if (k == 'i') tool = 3;
	if (k == 'm') mirror = !mirror;
	if (k == 'x') export_();
	if (k == 'u' && undos) memcpy(d.px, undo[--undos], sizeof(d.px));
	if (k == 'n') keep(), memset(d.px, 0, sizeof(d.px));
	if (k == 's') d.n = 48 - d.n;
	if (k > ID && k <= ID + 16) {
		ink = k - ID;
		if (tool == 2)
			tool = 0;
	}
	if (k == 'u' || k == 'n' || k == 's') save("picture", &d, sizeof(d));
}

static void draw(void)
{
	int i, x, w = W;

	x = chip('p', 14, 10, "Pen", tool == 0);
	x = chip('b', x, 10, "Bucket", tool == 1);
	x = chip('e', x, 10, "Eraser", tool == 2);
	x = chip('i', x, 10, "Pick", tool == 3);
	x = chip('m', x, 10, "Mirror", mirror);
	x = chip('u', x, 10, "Undo", 0);
	W -= 116;
	grid(0, d.n, d.n, 50, H - 14);
	W = w;
	ring(GX - 2, GY - 2, GS * d.n + 4, GS * d.n + 4, 3, C_LINE, 2);
	for (i = 0; i < d.n * d.n; i++) {
		int c = i % d.n, r = i / d.n, k = d.px[r * MOST + c];

		box(CX(c), CY(r), GS, GS, k ? col[k] : (c + r) & 1 ? 0xe8e8ee :
		    0xf8f8fc);
	}
	if (mirror)
		box(CX(d.n / 2) - 1, GY, 2, GS * d.n, C_ACC);
	for (i = 1; i <= 16; i++) {
		x = W - 106 + (i - 1) % 3 * 32;
		rbox(x, 52 + (i - 1) / 3 * 32, 28, 28, 8, col[i]);
		ring(x, 52 + (i - 1) / 3 * 32, 28, 28, 8, i == ink ? C_ACC :
		     C_LINE, i == ink ? 3 : 1);
		zone(ID + i, x, 52 + (i - 1) / 3 * 32, 31, 31);
	}
	for (i = 0; i < d.n * d.n; i++)
		if ((x = d.px[i / d.n * MOST + i % d.n]))
			box(W - 106 + i % d.n * 2, 256 + i / d.n * 2, 2, 2,
			    col[x]);
	btn('s', W - 106, H - 126, 94, 32, d.n == 16 ? "32 x 32" : "16 x 16",
	    0);
	btn('n', W - 106, H - 88, 94, 32, "Clear", 0);
	btn('x', W - 106, H - 50, 94, 34, "Export", 1);
}

APP("Pixels", 600, 520, 520, 470, .start = start, .draw = draw, .act = act,
    .down = down, .move = move, .up = up);
