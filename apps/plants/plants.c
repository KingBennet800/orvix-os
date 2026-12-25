/* Plants by L-system. */
#include "kit.h"

#define MOST 60000
static const struct { const char *name, *axiom, *f, *x; int turn, times, leaf; }
kind[8] = {
	{ "Bush", "F", "FF-[-F+F+F]+[+F-F-F]", "", 64, 4, 0x5ac06a },
	{ "Fern", "X", "FF", "F+[[X]-X]-F[-FX]+X", 71, 6, 0x4fae5a },
	{ "Weed", "F", "F[+F]F[-F]F", "", 73, 5, 0x9ac84a },
	{ "Tree", "X", "FF", "F[+X][-X]FX", 73, 7, 0xf08aa8 },
	{ "Grass", "X", "FF", "F[+X]F[-X]+X", 57, 7, 0xc8c04a },
	{ "Willow", "X", "FF", "F-[[X]+X]+F[+FX]-X", 60, 6, 0x7ac88a },
	{ "Twig", "F", "F[+F]F[-F][F]", "", 57, 5, 0xe8a03a },
	{ "Coral", "F", "FF+[+F-F]-[-F+F]", "", 68, 4, 0xf0705a },
};
static char *s, *t;
static int len, k_, seed, shown, hue;

static void grow(void)
{
	int i, n;
	char *q;

	strlcpy(s, kind[k_].axiom, MOST);
	for (n = 0; n < kind[k_].times; n++) {
		int o = 0;

		for (i = 0; s[i] && o < MOST - 40; i++) {
			const char *r = s[i] == 'F' ? kind[k_].f : s[i] == 'X' ?
				kind[k_].x : 0;

			if (r)
				while (*r)
					t[o++] = *r++;
			else
				t[o++] = s[i];
		}
		if (o >= MOST - 40)
			break;			/* as far as it fits */
		t[o] = 0;
		q = s, s = t, t = q;
	}
	len = (int)strlen(s);
	seed = rnd(1 << 20);
	shown = 0;
	hue = rnd(30) - 15;
	redraw();
}

static void start(void)
{
	s = ox->alloc(MOST), t = ox->alloc(MOST);
	grow();
}

static void act(int k)
{
	if (k == 'n')
		grow();
	if (k == 'k') {
		k_ = (k_ + 1) % 8;
		grow();
	}
}

static void every(void)
{
	if (shown < len) {
		shown += len / 60 + 1;
		redraw();
	}
}

/* Once to see how large it gets, and once to draw it. */
static void walk(int draw_, int ox0, int oy0, int sc, int *lim)
{
	static struct { int x, y, a, d; } st[80];
	int i, x = 0, y = 0, a = -256, d = 0, n = 0;
	u32 r = (u32)seed;

	for (i = 0; i < (draw_ ? MIN(shown, len) : len); i++) {
		int turn = kind[k_].turn;

		r = r * 1103515245 + 12345;
		turn += (int)(r >> 16) % 19 - 9;
		switch (s[i]) {
		case 'F': {
			int nx = x + cs(a) / 32, ny = y + sn(a) / 32;

			if (draw_) {
				int w = d < 1 ? 5 : d < 2 ? 3 : d < 4 ? 2 : 1;

				line(ox0 + (int)((i64)x * sc >> 20), oy0 +
				     (int)((i64)y * sc >> 20), ox0 + (int)((i64)
				     nx * sc >> 20), oy0 + (int)((i64)ny * sc >>
				     20), w, mix(0x8a6238, kind[k_].leaf,
				     MIN(d * 60, 256)));
			} else {
				lim[0] = MIN(lim[0], nx);
				lim[1] = MAX(lim[1], nx);
				lim[2] = MIN(lim[2], ny);
				lim[3] = MAX(lim[3], ny);
			}
			x = nx, y = ny;
			break; }
		case '+': a += turn; break;
		case '-': a -= turn; break;
		case '[':
			if (n < 80) {
				st[n].x = x, st[n].y = y, st[n].a = a;
				st[n].d = d;
			}
			n++;
			d++;
			break;
		case ']':
			n--;
			if (draw_ && d > 3 && kind[k_].leaf != 0x4fae5a)
				box(ox0 + (int)((i64)x * sc >> 20) - 1, oy0 +
				    (int)((i64)y * sc >> 20) - 1, 3, 3,
				    mix(kind[k_].leaf, 0xffffff, 60));
			if (n >= 0 && n < 80)
				x = st[n].x, y = st[n].y, a = st[n].a,
				d = st[n].d;
			break;
		}
	}
}

static void draw(void)
{
	int lim[4] = { 0, 1, 0, 1 }, i, sc, sx;

	for (i = 0; i < 12; i++)
		box(0, i * H / 12, W, H / 12 + 1, mix(0xf4f0dc, 0xc8e4d8, i *
						      21));
	rbox(W / 2 - W * 2 / 5, H - 44, W * 4 / 5, 90, 45, 0x9ab88a);
	walk(0, 0, 0, 0, lim);
	sc = (int)MIN(((i64)(W - 40) << 20) / (lim[1] - lim[0]), ((i64)(H - 90)
		      << 20) / (lim[3] - lim[2]));
	sx = W / 2 - (int)((i64)(lim[0] + lim[1]) / 2 * sc >> 20);
	walk(1, sx, H - 38 - (int)((i64)lim[3] * sc >> 20), sc, lim);
	chip('k', chip('n', 14, 11, "Another", 0), 11, kind[k_].name, 0);
	(void)hue;
}

APP("Plants", 560, 560, 320, 320, 40, .start = start, .draw = draw,
    .act = act, .every = every);
