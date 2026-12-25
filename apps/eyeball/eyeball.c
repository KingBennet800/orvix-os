/* By eye. */
#include "kit.h"

#define T 10
static int no, x, y, tx, ty, told, off, sum, over, most, a, b, moving;
static const char *const what[T] = { "Put the dot in the middle of the box",
	"Make it a square", "Cut the line in two", "Cut the line at one third",
	"Center the word on the button", "Make it a right angle",
	"Put the dot in the middle of the triangle", "Make both lines as long",
	"Make both grays the same", "Put the third dot at the same distance" };

static void ask(void)
{
	a = 90 + rnd(70), b = 70 + rnd(50);
	x = W / 2 + 60 + rnd(60), y = H / 2 + 50 + rnd(30);
	tx = W / 2, ty = H / 2 + 10;
	told = 0;
	redraw();
}

static void start(void)
{
	no = sum = over = 0;
	most = 0;
	load("best", &most, sizeof(most));
	ask();
}

static int miss(void)
{
	int ex, ey;

	switch (no) {
	case 0: ex = x - tx, ey = y - ty; break;
	case 1: ex = (x - (tx - a)) - (2 * b), ey = 0; break;
	case 2: ex = x - tx, ey = 0; break;
	case 3: ex = x - (tx - 150 + 100), ey = 0; break;
	case 4: ex = x - tx, ey = y - ty; break;
	case 5: ex = (x - (tx - 100)) / 2, ey = 0; break;
	case 6: ex = x - tx, ey = y - (ty + 100 - 200 / 3); break;
	case 7: ex = (x - (tx - 130)) - 2 * a, ey = 0; break;
	case 8: ex = clamp((x - 60) * 255 / MAX(W - 120, 1), 0, 255) - (60 + a),
		ey = 0; break;
	default: ex = x - (tx - 160 + a + a), ey = 0;
	}
	return (int)root((u32)(ex * ex + ey * ey));
}

static void act(int k)
{
	if (over) {
		if (k == 'n')
			start();
		return;
	}
	redraw();
	if (k == ' ' || k == '\n' || k == 'k') {
		if (!told) {
			told = 1;
			off = miss();
			sum += off;
			ox->beep(off < 3 ? 900 : off < 9 ? 600 : 250, 90);
		} else if (++no == T) {
			no = T - 1;
			over = 1;
			if (!most || sum < most) {
				most = sum;
				save("best", &most, sizeof(most));
			}
		} else {
			ask();
		}
	}
	if (told)
		return;
	if (k == OX_LEFT) x--;
	if (k == OX_RIGHT) x++;
	if (k == OX_UP) y--;
	if (k == OX_DOWN) y++;
}

static void move(int mx_, int my_)
{
	if (told || over || !moving)
		return;
	x = mx_, y = my_;
	redraw();
}

static void down(int mx_, int my_)
{
	moving = my_ > 84 && my_ < H - 56;
	move(mx_, my_);
}

static void draw(void)
{
	u32 ink = C_TEXT, hot = C_ACC, ok = 0x3fb56b;
	int gray;

	mid(W / 2, 14, F_TITLE, ink, "%s", what[no]);
	mid(W / 2, 46, F_TEXT, C_TEXT2, "%d of %d   Off by %d so far", no + 1, T,
	    sum);
	switch (no) {
	case 0:
		ring(tx - a, ty - b, 2 * a, 2 * b, 6, ink, 2);
		disc(x, y, 6, hot);
		if (told) disc(tx, ty, 3, ok);
		break;
	case 1:
		ring(tx - a, ty - b, MAX(x - (tx - a), 8), 2 * b, 2, ink, 2);
		box(x - 4, ty - 14, 8, 28, hot);
		if (told) box(tx - a + 2 * b, ty - b, 2, 2 * b, ok);
		break;
	case 2: case 3:
		box(tx - 150, ty - 2, 300, 4, ink);
		box(x - 1, ty - 24, 3, 48, hot);
		if (told) box(no == 2 ? tx : tx - 50, ty - 32, 2, 64, ok);
		break;
	case 4:
		rbox(tx - a, ty - 36, 2 * a, 72, 18, C_FILL);
		say(x - ox->text_w("Go", F_TITLE) / 2, y - 16, F_TITLE, 0xffffff,
		    "Go");
		if (told) disc(tx, ty, 4, ok);
		break;
	case 5:
		line(tx - 100, ty + 70, tx + 100, ty + 70, 4, ink);
		line(tx - 100, ty + 70, x, ty - 60, 4, hot);
		if (told) line(tx - 100, ty + 70, tx - 100, ty - 60, 2, ok);
		break;
	case 6: {
		const int p[6] = { tx, ty - 100, tx - 120, ty + 100, tx + 120, ty
				   + 100 };

		poly(p, 3, C_CHIP);
		disc(x, y, 6, hot);
		if (told) disc(tx, ty + 100 - 200 / 3, 4, ok);
		break; }
	case 7:
		box(tx - 130, ty - 40, 2 * a, 5, ink);
		box(tx - 130, ty + 40, MAX(x - (tx - 130), 4), 5, hot);
		if (told) box(tx - 130 + 2 * a, ty - 60, 2, 120, ok);
		break;
	case 8:
		gray = clamp((x - 60) * 255 / MAX(W - 120, 1), 0, 255);
		rbox(tx - 140, ty - 70, 120, 120, 12, (u32)(60 + a) * 0x10101);
		rbox(tx + 20, ty - 70, 120, 120, 12, (u32)gray * 0x10101);
		rbox(60, ty + 76, W - 120, 6, 3, C_CHIP);
		disc(clamp(x, 60, W - 60), ty + 79, 10, hot);
		if (told) disc(60 + (60 + a) * (W - 120) / 255, ty + 79, 5, ok);
		break;
	default:
		disc(tx - 160, ty, 6, ink);
		disc(tx - 160 + a, ty, 6, ink);
		disc(x, ty, 6, hot);
		if (told) disc(tx - 160 + 2 * a, ty, 3, ok);
	}
	if (told)
		mid(W / 2 - 90, H - 40, F_BOLD, off < 3 ? ok : ink, off ?
		    "Off by %d" : "Exactly right", off);
	else
		mid(W / 2 - 90, H - 40, F_TEXT, C_TEXT2, "Drag, or the arrow keys");
	btn('k', W / 2 + 40, H - 48, 120, 36, told ? "Next" : "That is it", 1);
	if (over) {
		ox->format(kb, sizeof(kb), "Off by %d in all. The best is %d.",
			   sum, most);
		ended(sum < 30 ? "A very good eye" : sum < 80 ? "A good eye" :
		      "Use the ruler", kb);
	}
}

APP("Eyeball", 560, 440, 460, 380, .start = start, .draw = draw, .act = act,
    .down = down, .move = move);
