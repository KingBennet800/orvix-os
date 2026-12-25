/* The double pendulum, in numbers with a point and no FPU. */
#include "kit.h"

static struct { fx a, b, va, vb; } p[5];
static short tx[5][160], ty[5][160];
static int many, n, hold_;
static fx a0 = 0, b0 = 0;

static void begin(void)
{
	int i;

	for (i = 0; i < 5; i++) {
		p[i].a = a0;
		p[i].b = b0 + FX(i) / 2000;
		p[i].va = p[i].vb = 0;
	}
	n = 0;
	redraw();
}

static void start(void)
{
	a0 = FX(2) + rnd(1 << 23), b0 = FX(2) + rnd(1 << 24);
	begin();
}

static void act(int k)
{
	if (k == 'n')
		start();
	if (k == 'm')
		many = !many, begin();
}

/* Both arms are as long and as heavy, with g / l = 12. */
static void speed(fx a, fx b, fx va, fx vb, fx *aa, fx *ab)
{
	fx d = a - b, s = fsin(d), c = fcos(d), den = FX(3) - fcos(2 * d);

	*aa = fdiv(-36 * fsin(a) - 12 * fsin(a - 2 * b) - fmul(2 * s,
		   fmul(vb, vb) + fmul(fmul(va, va), c)), den);
	*ab = fdiv(fmul(2 * s, 2 * fmul(va, va) + 24 * fcos(a) + fmul(fmul(vb,
		   vb), c)), den);
}

static void every(void)
{
	int i, k, all = many ? 5 : 1;
	fx h = FX(1) / 200, a1, b1, a2, b2;

	if (hold_)
		return;
	for (i = 0; i < all; i++) {
		for (k = 0; k < 5; k++) {	/* the middle of each step */
			speed(p[i].a, p[i].b, p[i].va, p[i].vb, &a1, &b1);
			speed(p[i].a + fmul(p[i].va, h / 2), p[i].b +
			      fmul(p[i].vb, h / 2), p[i].va + fmul(a1, h / 2),
			      p[i].vb + fmul(b1, h / 2), &a2, &b2);
			p[i].a += fmul(p[i].va + fmul(a1, h / 2), h);
			p[i].b += fmul(p[i].vb + fmul(b1, h / 2), h);
			p[i].va += fmul(a2, h);
			p[i].vb += fmul(b2, h);
		}
	}
	redraw();
}

static void where(int i, int *x1, int *y1, int *x2, int *y2)
{
	int l = MIN(W, H - 40) * 23 / 100;

	*x1 = W / 2 + (int)(fsin(p[i].a) * l >> 24);
	*y1 = H / 2 - 10 + (int)(fcos(p[i].a) * l >> 24);
	*x2 = *x1 + (int)(fsin(p[i].b) * l >> 24);
	*y2 = *y1 + (int)(fcos(p[i].b) * l >> 24);
}

static void move(int x, int y)
{
	int a = angle(x - W / 2, y - (H / 2 - 10));

	if (!hold_)
		return;
	b0 = (fx)(a > 512 ? a - 1024 : a) * (2 * FX_PI) / 1024;
	a0 = b0 + FX(1) / 5;
	begin();
}

static void down(int x, int y) { if (y > 48) hold_ = 1, move(x, y); }
static void up(int x, int y) { (void)x; (void)y; hold_ = 0; }

static void draw(void)
{
	int i, k, x1, y1, x2, y2, all = many ? 5 : 1;

	box(0, 0, W, H, 0x10121e);
	for (i = 0; i < all; i++) {
		u32 c = hsv(345 + i * 50, 150, 255);

		where(i, &x1, &y1, &x2, &y2);
		tx[i][n % 160] = (short)x2, ty[i][n % 160] = (short)y2;
		for (k = 1; k < MIN(n, 159); k++) {
			int q = (n - k + 160000) % 160, r = (q + 1) % 160;

			line(tx[i][q], ty[i][q], tx[i][r], ty[i][r], 2,
			     mix(0x10121e, c, 220 - k * 220 / 160));
		}
	}
	n++;
	for (i = all - 1; i >= 0; i--) {
		where(i, &x1, &y1, &x2, &y2);
		line(W / 2, H / 2 - 10, x1, y1, 3, 0xc8ccd8);
		line(x1, y1, x2, y2, 3, 0xc8ccd8);
		disc(x1, y1, 8, 0xffd34d);
		disc(x2, y2, 11, hsv(345 + i * 50, 150, 255));
	}
	disc(W / 2, H / 2 - 10, 5, 0xffffff);
	chip('m', chip('n', 14, 11, "Another", 0), 11, "Five almost alike",
	     many);
}

APP("Pendulum", 560, 560, 340, 320, 25, .start = start, .draw = draw,
    .act = act, .every = every, .down = down, .move = move, .up = up);
