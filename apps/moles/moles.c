/* Moles. */
#include "kit.h"

static struct { int up, stay, kind; } m[9];
static int score, left, over = 1, most, hit[9], first = 1;

static void start(void)
{
	memset(m, 0, sizeof(m));
	memset(hit, 0, sizeof(hit));
	score = over = first = 0;
	left = 45 * 50;
}

static void begin(void)
{
	most = best(0);
}

static void whack(int i)
{
	if (over)
		return;
	if (m[i].up < 5 || !m[i].stay) {
		ox->beep(160, 30);
		return;
	}
	if (m[i].kind) {
		score = MAX(score - 30, 0);
		ox->beep(120, 200);
	} else {
		score += 10;
		ox->beep(700, 40);
	}
	m[i].stay = 0;
	hit[i] = 12;
}

static void act(int k)
{
	static const u8 pad[9] = { 6, 7, 8, 3, 4, 5, 0, 1, 2 };

	redraw();
	if (over && (k == 'n' || k == ' '))
		start();
	else if (k >= '1' && k <= '9')
		whack(pad[k - '1']);
	else if (k >= ID && k < ID + 9)
		whack(k - ID);
}

static void every(void)
{
	int i, gone = 45 * 50 - left;

	if (over)
		return;
	redraw();
	if (!--left) {
		over = 1;
		most = best(score);
		return;
	}
	for (i = 0; i < 9; i++) {
		hit[i] = MAX(hit[i] - 1, 0);
		if (m[i].stay)
			m[i].stay--, m[i].up = MIN(m[i].up + 2, 14);
		else
			m[i].up = MAX(m[i].up - 2, 0);
	}
	if (!rnd(MAX(32 - gone / 100, 12))) {
		i = rnd(9);
		if (!m[i].up) {
			m[i].stay = MAX(62 - gone / 60, 26);
			m[i].kind = !rnd(6);
		}
	}
}

static void draw(void)
{
	int i, k;

	box(0, 0, W, H, 0x7cc05a);
	say(18, 14, F_BOLD, 0x1f3a10, "%d", score);
	mid(W / 2, 14, F_BOLD, 0x1f3a10, "%d", (left + 49) / 50);
	rsay(W - 18, 14, F_BOLD, 0x1f3a10, "Best %d", most);
	grid(ID, 3, 3, 44, H - 12);
	for (i = 0; i < 9; i++) {
		int cx = CX(i % 3) + GS / 2, by = CY(i / 3) + GS * 3 / 4,
		    r = GS / 4, y = by - r * 2 * m[i].up / 14;

		rbox(cx - GS * 3 / 8, by - GS / 9, GS * 3 / 4, GS * 2 / 9,
		     GS / 9, 0x4a3018);
		if (m[i].up) {
			u32 c = m[i].kind ? 0xd9a878 : 0x8a6238;

			disc(cx, y + r / 2, r, c);
			if (by > y + r / 2)
				box(cx - r, y + r / 2, 2 * r + 1, by - y - r / 2,
				    c);
			if (hit[i]) {
				say(cx - r / 2 - 4, y - 2, F_BOLD, 0x201408, "x");
				say(cx + r / 4, y - 2, F_BOLD, 0x201408, "x");
			} else {
				disc(cx - r / 3, y + r / 4, r / 8 + 1,
				     0x201408);
				disc(cx + r / 3, y + r / 4, r / 8 + 1,
				     0x201408);
			}
			disc(cx, y + r * 5 / 8, r / 5, 0xff9aa8);
			for (k = 0; m[i].kind && k < 5; k++)
				disc(cx + r * 2 / 3 + r / 4 * cs(k * 205) /
				     16384, y - r / 3 + r / 4 * sn(k * 205) /
				     16384, r / 5, 0xff6ab0);
			if (m[i].kind)
				disc(cx + r * 2 / 3, y - r / 3, r / 6,
				     0xffe04a);
		}
		/* the front edge of the hole, over the mole */
		rbox(cx - GS * 3 / 8, by, GS * 3 / 4, GS / 9, GS / 18,
		     0x68a848);
		box(cx - r - 2, by + GS / 9, 2 * r + 5, GS / 8, 0x7cc05a);
	}
	if (over) {
		ox->format(kb, sizeof(kb), "%d points. The best is %d.", score,
			   most);
		ended(first ? "Ready?" : "Time", first ? "Not the one with the "
		      "flower." : kb);
	}
}

APP("Moles", 460, 510, 320, 370, 20, .start = begin, .draw = draw, .act = act,
    .every = every);
