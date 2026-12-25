/* Clusters: the game where the same ones go. */
#include "kit.h"

#define GW 12
#define GH 10
static u8 b[GW * GH], back[GW * GH], in[GW * GH];
static int score, was, over, most;
static const u32 col[6] = { 0, 0xe84d5b, 0x3a83ee, 0xf2b52e, 0x3fb56b,
			    0x9a5cf0 };

static int group(int s)
{
	u8 q[GW * GH];
	int a = 0, z = 1, i;
	static const signed char d[4] = { 1, -1, GW, -GW };

	memset(in, 0, sizeof(in));
	if (!b[s])
		return 0;
	q[0] = (u8)s;
	in[s] = 1;
	while (a < z)
		for (s = q[a++], i = 0; i < 4; i++) {
			int t = s + d[i];

			if (t < 0 || t >= GW * GH || in[t] || b[t] != b[s] ||
			    (i < 2 && t / GW != s / GW))
				continue;
			in[t] = 1;
			q[z++] = (u8)t;
		}
	return z;
}

static void start(void)
{
	int i;

	for (i = 0; i < GW * GH; i++)
		b[i] = (u8)(1 + rnd(4));
	score = over = was = 0;
	memcpy(back, b, sizeof(b));
	most = best(0);
}

static void act(int k)
{
	int n, c, r, w, i;

	redraw();
	if (k == 'n')
		start();
	if (k == 'u') {
		memcpy(b, back, sizeof(b));
		score = was;
		over = 0;
	}
	k -= ID;
	if (k < 0 || k >= GW * GH || over)
		return;
	n = group(k);
	if (n < 2)
		return;
	memcpy(back, b, sizeof(b));
	was = score;
	score += (n - 1) * (n - 1);
	ox->beep(300 + n * 30, 50);
	for (i = 0; i < GW * GH; i++)
		if (in[i])
			b[i] = 0;
	for (c = 0; c < GW; c++) {
		for (r = w = GH - 1; r >= 0; r--)
			if (b[r * GW + c])
				b[w-- * GW + c] = b[r * GW + c];
		for (; w >= 0; w--)
			b[w * GW + c] = 0;
	}
	for (c = w = 0; c < GW; c++) {
		if (!b[(GH - 1) * GW + c])
			continue;
		for (r = 0; w != c && r < GH; r++) {
			b[r * GW + w] = b[r * GW + c];
			b[r * GW + c] = 0;
		}
		w++;
	}
	for (over = 1, i = 0; i < GW * GH && over; i++)
		if (group(i) > 1)
			over = 0;
	if (!b[(GH - 1) * GW])
		score += 500, over = 2;
	if (over)
		most = best(score);
}

static void draw(void)
{
	int i, x = chip('n', 16, 12, "New", 0);

	chip('u', x, 12, "Undo", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "%d   Best %d", score, most);
	grid(ID, GW, GH, 54, H - 14);
	for (i = 0; i < GW * GH; i++) {
		int cx = CX(i % GW), cy = CY(i / GW), k = b[i];

		if (!k)
			continue;
		rbox(cx + 1, cy + 1, GS - 2, GS - 2, GS / 3, col[k]);
		/* They run together where they touch. */
		if (i % GW < GW - 1 && b[i + 1] == k)
			box(cx + GS / 2, cy + 1, GS, GS - 2, col[k]);
		if (i / GW < GH - 1 && b[i + GW] == k)
			box(cx + 1, cy + GS / 2, GS - 2, GS, col[k]);
	}
	for (i = 0; i < GW * GH; i++)
		if (b[i])
			disc(CX(i % GW) + GS / 2, CY(i / GW) + GS / 2, GS / 7,
			     mix(col[b[i]], 0xffffff, 110));
	if (over) {
		ox->format(kb, sizeof(kb), "%d points", score);
		ended(over == 2 ? "The board is clear" : "No more groups", kb);
	}
}

APP("Clusters", 520, 500, 400, 390, .start = start, .draw = draw, .act = act);
