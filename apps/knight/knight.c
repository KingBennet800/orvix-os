/* The knight's tour. */
#include "kit.h"

static u8 at[64], when[64];
static int n, side = 6, over;

static int on(int s, int i)
{
	static const signed char d[8][2] = { {1,2},{2,1},{2,-1},{1,-2},{-1,-2},
					     {-2,-1},{-2,1},{-1,2} };
	int y = s / side + d[i][0], x = s % side + d[i][1];

	return y < 0 || x < 0 || y >= side || x >= side ||
	       when[y * side + x] ? -1 : y * side + x;
}

static int ways(int s)
{
	int i, k = 0;

	for (i = 0; i < 8; i++)
		k += on(s, i) >= 0;
	return k;
}

static void start(void)
{
	memset(when, 0, sizeof(when));
	n = over = 0;
}

static void act(int k)
{
	int i;

	redraw();
	if (k == 's')
		side = side == 8 ? 5 : side + 1;
	if (k == 's' || k == 'n')
		start();
	if (k == 'u' && n) {
		when[at[--n]] = 0;
		over = 0;
	}
	k -= ID;
	if (k < 0 || k >= side * side || over)
		return;
	for (i = 0; n && i < 8 && on(at[n - 1], i) != k; i++)
		;
	if (i == 8)
		return;
	at[n++] = (u8)k;
	when[k] = (u8)n;
	ox->beep(260 + n * 9, 40);
	if (n == side * side)
		over = 1;
	else if (!ways(k))
		over = 2;
}

static void draw(void)
{
	int i, x = chip('n', 16, 12, "New", 0);

	ox->format(kb, sizeof(kb), "%d by %d", side, side);
	x = chip('s', x, 12, kb, 0);
	chip('u', x, 12, "Undo", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "%d of %d", n, side * side);
	grid(ID, side, side, 54, H - 14);
	for (i = 0; i < side * side; i++) {
		int c = i % side, r = i / side;

		box(CX(c), CY(r), GS, GS, when[i] ? mix(0x8a7260, C_ACC, 90) :
		    (c + r) & 1 ? 0xb89a7c : 0xeadcc8);
		if (when[i])
			mid(CX(c) + GS / 2, CY(r) + GS / 2 - 10, F_BOLD,
			    0xffffff, "%d", when[i]);
	}
	for (i = 1; i < n; i++)
		line(CX(at[i - 1] % side) + GS / 2, CY(at[i - 1] / side) +
		     GS / 2, CX(at[i] % side) + GS / 2, CY(at[i] / side) +
		     GS / 2, 1, 0xffe6c8);
	for (i = 0; n && i < 8; i++) {
		int t = on(at[n - 1], i);

		if (t < 0)
			continue;
		disc(CX(t % side) + GS / 2, CY(t / side) + GS / 2, GS / 4,
		     0x3fae6b);
		mid(CX(t % side) + GS / 2, CY(t / side) + GS / 2 - 10, F_BOLD,
		    0xffffff, "%d", ways(t));
	}
	if (n)
		ring(CX(at[n - 1] % side) + 1, CY(at[n - 1] / side) + 1, GS - 2,
		     GS - 2, 4, 0xffd34d, 4);
	else
		mid(W / 2, GY + GS * side / 2 - 10, F_BOLD, 0x4a3828,
		    "Click where to begin");
	if (over)
		ended(over == 1 ? "Every square" : "Nowhere to go", over == 1 ?
		      "A complete tour." : "U takes the last move back.");
}

APP("Knight", 460, 510, 340, 390, .draw = draw, .act = act);
