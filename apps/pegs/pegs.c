/* Peg solitaire, on three boards. */
#include "kit.h"

static const char *const plan[3] = {
	"  ***    ***  *******" "***o***" "*******  ***    ***  ",
	"  ***   ***** *******" "***o***" "******* *****   ***  ",
	"   *     ***   ***** " "***o***" " *****   ***     *   " };
static const char *const name[3] = { "English", "French", "Diamond" };
static char b[50];
static struct { u8 a, c; } done[40];
static int set, n, sel = -1, over;

static void start(void)
{
	memcpy(b, plan[set], 49);
	n = over = 0;
	sel = -1;
}

static int can(int a, int c)
{
	int d = absi(a - c);

	return a >= 0 && c >= 0 && a < 49 && c < 49 && b[a] == '*' &&
	       b[c] == 'o' && b[(a + c) / 2] == '*' &&
	       (d == 14 || (d == 2 && a / 7 == c / 7));
}

static int left(void)
{
	int i, k = 0;

	for (i = 0; i < 49; i++)
		k += b[i] == '*';
	return k;
}

static void act(int k)
{
	int i, j, any = 0;

	redraw();
	if (k == 's')
		set = (set + 1) % 3;
	if (k == 's' || k == 'n')
		start();
	if (k == 'u' && n) {
		i = done[--n].a, j = done[n].c;
		b[i] = b[(i + j) / 2] = '*';
		b[j] = 'o';
		over = 0;
	}
	k -= ID;
	if (k < 0 || k > 48 || over)
		return;
	if (can(sel, k)) {
		b[sel] = b[(sel + k) / 2] = 'o';
		b[k] = '*';
		done[n].a = (u8)sel;
		done[n++].c = (u8)k;
		sel = -1;
		ox->beep(360 + n * 12, 40);
		for (i = 0; i < 49; i++)
			any |= can(i, i + 2) | can(i, i - 2) | can(i, i + 14) |
			       can(i, i - 14);
		over = !any;
	} else {
		sel = b[k] == '*' && sel != k ? k : -1;
	}
}

static void draw(void)
{
	int i, x = chip('n', 16, 12, "New", 0), r;

	x = chip('s', x, 12, name[set], 0);
	chip('u', x, 12, "Undo", 0);
	rsay(W - 18, 18, F_BOLD, C_TEXT, "%d left", left());
	grid(ID, 7, 7, 60, H - 22);
	disc(GX + GS * 7 / 2, GY + GS * 7 / 2 + 3, GS * 7 / 2 + 8, 0x4a2a0e);
	disc(GX + GS * 7 / 2, GY + GS * 7 / 2, GS * 7 / 2 + 8, 0x9c6233);
	r = GS / 3;
	for (i = 0; i < 49; i++) {
		int cx = CX(i % 7) + GS / 2, cy = CY(i / 7) + GS / 2;

		if (b[i] == ' ')
			continue;
		disc(cx, cy, r / 2 + 2, 0x4a2a0e);
		if (can(sel, i))
			disc(cx, cy, r / 3, 0xffd34d);
		if (b[i] != '*')
			continue;
		disc(cx + 1, cy + 3, r, 0x5a3514);
		disc(cx, cy, r, i == sel ? 0xffd34d : 0xe8503a);
		disc(cx - r / 3, cy - r / 3, r / 4, 0xffe6dc);
	}
	if (over) {
		int k = left();

		ox->format(kb, sizeof(kb), "%d are left.", k);
		ended(k == 1 ? b[24] == '*' ? "Perfect" : "One left" :
		      "No more jumps", k == 1 ? "Few people manage that." : kb);
	}
}

APP("Pegs", 440, 490, 330, 380, .start = start, .draw = draw, .act = act);
