/* The tower. 400 by 500. */
#include "kit.h"

#define SW 400
#define SH 500
static short x[400], w[400];
static int n, px, pw, v, over, most, same, cam, cx, cw, cy, cdy;

static void begin(void)
{
	x[0] = 110, w[0] = 180;
	n = 1;
	pw = 180;
	px = -100;
	v = 4;
	over = same = cam = cw = 0;
	most = best(0);
}

static void act(int k)
{
	int l, r;

	redraw();
	if (over) {
		if (k == 'n' || k == ' ')
			begin();
		return;
	}
	if (k != ' ' && k != '\n' && k != OX_DOWN)
		return;
	if (absi(px - x[n - 1]) < 5) {
		px = x[n - 1];
		if (++same >= 3)
			pw = MIN(pw + 12, 180);
		ox->beep(500 + same * 60, 80);
	} else {
		same = 0;
		l = MAX(px, x[n - 1]);
		r = MIN(px + pw, x[n - 1] + w[n - 1]);
		cy = n * 24, cdy = 0;
		if (r <= l) {
			cx = px, cw = pw;
			over = 1;
			most = best(n - 1);
			ox->beep(120, 300);
			return;
		}
		cx = px < l ? px : r;
		cw = pw - (r - l);
		px = l;
		pw = r - l;
		ox->beep(300, 40);
	}
	x[n] = (short)px;
	w[n++] = (short)pw;
	if (n == 399)
		over = 1;
	v = 4 + n / 6;
	px = n & 1 ? -pw : SW;
	if (px == SW)
		v = -v;
}

static void down(int a, int b)
{
	(void)a; (void)b;
	act(' ');
}

static void every(void)
{
	int to = MAX(n * 24 - 220, 0);

	redraw();
	cam += (to - cam + 7) / 8;
	if (cw) {
		cy -= cdy++ / 2;
		if (cy < cam - 100)
			cw = 0;
	}
	if (over)
		return;
	px += v;
	if (px > SW - 10 && v > 0)
		v = -v;
	if (px < 10 - pw && v < 0)
		v = -v;
}

static void block(int bx, int by, int bw, int i)
{
	u32 c = hsv(i * 11, 150, 235);

	rbox(PX(bx), PY(SH - 60 - by + cam), PS(bw), PS(23), 3, mix(c, 0, 50));
	rbox(PX(bx), PY(SH - 60 - by + cam), PS(bw), PS(17), 3, c);
}

static void draw(void)
{
	int i;

	stage(SW, SH, hsv(n * 4 + 220, 90, 60));
	for (i = MAX(cam / 24 - 2, 0); i < n; i++)
		block(x[i], i * 24, w[i], i);
	if (!over)
		block(px, n * 24, pw, n);
	if (cw)
		block(cx, cy, cw, n);
	mid(W / 2, PY(24), F_DIGITS, 0xffffff, "%d", n - 1);
	mid(W / 2, PY(90), F_TEXT, 0xd0d0e0, "Best %d", most);
	if (over) {
		ox->format(kb, sizeof(kb), "%d blocks. The best is %d.", n - 1,
			   most);
		ended("Past the edge", kb);
	}
}

APP("Stack", 420, 525, 280, 350, 20, .start = begin, .draw = draw, .act = act,
    .every = every, .down = down);
