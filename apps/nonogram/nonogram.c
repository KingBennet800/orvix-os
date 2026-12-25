/* Nonograms, ten by ten. */
#include "kit.h"

#define N 10
static const ox_u16 pic[12][N] = {
	{ 0x186, 0x3cf, 0x3ff, 0x3ff, 0x3ff, 0x1fe, 0x0fc, 0x078, 0x030, 0x000 },
	{ 0x030, 0x078, 0x0fc, 0x1fe, 0x3ff, 0x1fe, 0x1ce, 0x1ce, 0x1fe, 0x1fe },
	{ 0x201, 0x303, 0x3ff, 0x333, 0x3ff, 0x3cf, 0x1fe, 0x0fc, 0x1fe, 0x1fe },
	{ 0x078, 0x1fe, 0x3ff, 0x3b7, 0x3ff, 0x0cc, 0x048, 0x048, 0x078, 0x030 },
	{ 0x030, 0x030, 0x078, 0x3ff, 0x1fe, 0x0fc, 0x1fe, 0x1ce, 0x387, 0x303 },
	{ 0x060, 0x070, 0x05c, 0x04e, 0x046, 0x040, 0x1c0, 0x3c0, 0x3c0, 0x180 },
	{ 0x000, 0x010, 0x030, 0x070, 0x0f0, 0x010, 0x3ff, 0x1fe, 0x0fc, 0x000 },
	{ 0x030, 0x078, 0x078, 0x0fc, 0x0fc, 0x1fe, 0x3ff, 0x0b4, 0x030, 0x030 },
	{ 0x1ce, 0x3ff, 0x3ff, 0x1fe, 0x078, 0x030, 0x030, 0x032, 0x03c, 0x030 },
	{ 0x0fc, 0x186, 0x37b, 0x2fd, 0x2cd, 0x2cd, 0x2fd, 0x37b, 0x186, 0x0fc },
	{ 0x3fe, 0x202, 0x203, 0x203, 0x202, 0x3fe, 0x1fc, 0x070, 0x0f8, 0x000 },
	{ 0x102, 0x084, 0x1fe, 0x3b7, 0x3ff, 0x3ff, 0x2fd, 0x285, 0x0cc, 0x000 },
};
static const char *const name[12] = { "A heart", "A house", "A cat",
	"A mushroom", "A star", "A note", "A boat", "A fir", "A flower",
	"A record", "A mug", "An invader" };
static ox_u16 want[N];
static u8 b[N * N];
static int level, won, brush;

static void make(void)
{
	int r, c;

	memset(b, 0, sizeof(b));
	won = 0;
	if (level < 12) {
		memcpy(want, pic[level], sizeof(want));
		return;
	}
	for (r = 0; r < N; r++)			/* the same on both sides */
		for (want[r] = 0, c = 0; c < 5; c++)
			if (rnd(100) < 62)
				want[r] |= (ox_u16)(1 << c | 1 << (9 - c));
}

static int clues(int across, int l, int mine, u8 *out)
{
	int i, n = 0, run = 0;

	for (i = 0; i <= N; i++) {
		int r = across ? l : i, c = across ? i : l;
		int on = i < N && (mine ? b[r * N + c] == 1 :
				   want[r] >> (9 - c) & 1);

		if (on)
			run++;
		else if (run)
			out[n++] = (u8)run, run = 0;
	}
	return n;
}

static int right(int across, int l)
{
	u8 a[8], m[8];
	int n = clues(across, l, 0, a);

	return n == clues(across, l, 1, m) && !memcmp(a, m, (unsigned)n);
}

static void start(void)
{
	load("level", &level, sizeof(level));
	make();
}

static void check(void)
{
	int i;

	for (won = 1, i = 0; i < N; i++)
		won &= right(0, i) && right(1, i);
	redraw();
}

static void act(int k)
{
	redraw();
	if (k == 'r')
		make();
	else if (k == 'b' && level) {
		level--;
		make();
	} else if (k == 'n' || (won && k == ' ')) {
		level++;
		save("level", &level, sizeof(level));
		make();
		return;
	}
	k -= ID;
	if (k < 0 || k >= N * N || won)
		return;
	brush = (b[k] + 1) % 3;
	b[k] = (u8)brush;
	check();
}

static void move(int x, int y)
{
	int c = (x - GX) / GS, r = (y - GY) / GS;

	if (x < GX || y < GY || c >= N || r >= N || won ||
	    b[r * N + c] == brush)
		return;
	b[r * N + c] = (u8)brush;
	check();
}

static void draw(void)
{
	int i, k, n, x = 16, w = W;
	u8 a[8];

	x = chip('r', x, 12, "Clear", 0);
	x = chip('b', x, 12, "<", 0);
	chip('n', x, 12, ">", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "Number %d", level + 1);
	W -= 80;			/* the numbers are to the left of it */
	grid(0, N, N, 146, H - 16);
	W = w;
	GX += 80;
	for (i = 0; i < N; i++) {
		u32 c = right(0, i) ? C_TEXT3 : C_TEXT;

		n = clues(0, i, 0, a);
		for (k = 0; k < n; k++)
			mid(CX(i) + GS / 2, GY - 22 - (n - 1 - k) * 18, F_BOLD,
			    c, "%d", a[k]);
		c = right(1, i) ? C_TEXT3 : C_TEXT;
		n = clues(1, i, 0, a);
		for (k = 0; k < n; k++)
			rsay(GX - 10 - (n - 1 - k) * 18, CY(i) + GS / 2 - 10,
			     F_BOLD, c, "%d", a[k]);
	}
	for (i = 0; i < N * N; i++) {
		int cx = CX(i % N), cy = CY(i / N);

		zone(ID + i, cx, cy, GS, GS);
		rbox(cx + 1, cy + 1, GS - 2, GS - 2, 4, b[i] == 1 ? C_FILL :
		     C_CHIP);
		if (b[i] == 2) {
			line(cx + GS / 3, cy + GS / 3, cx + GS * 2 / 3,
			     cy + GS * 2 / 3, 2, C_TEXT3);
			line(cx + GS * 2 / 3, cy + GS / 3, cx + GS / 3,
			     cy + GS * 2 / 3, 2, C_TEXT3);
		}
	}
	box(CX(5) - 1, GY, 2, GS * N, C_TEXT3);
	box(GX, CY(5) - 1, GS * N, 2, C_TEXT3);
	if (won)
		ended(level < 12 ? name[level] : "A pattern", "Everything fits.");
}

APP("Nonogram", 480, 560, 380, 460, .start = start, .draw = draw, .act = act,
    .move = move);
