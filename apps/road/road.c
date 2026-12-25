/* A road in lines, each one further than the last. */
#include "kit.h"

#define RW 256
#define RH 160
#define FAR 78					/* where the road begins */
static u8 pix[RW * RH];
static u32 pal[256];
static struct { int z, x, k; } car[6];
static int pos, v, x, left, over, most, hit, next_, curve, bend, on, slide;

static int turn_at(int z)			/* how it bends there */
{
	int k = z / 6000;

	return ((k * 7919 + 13) % 7 - 3) * (k ? 1 : 0);
}

static void start(void)
{
	int i;

	pos = v = x = over = hit = curve = on = slide = 0;
	left = 40 * 40;
	next_ = 30000;
	for (i = 0; i < 6; i++)
		car[i] = (typeof(car[0])){ 1500 + i * 1100, rnd(3) * 160 - 160,
					   i };
	most = best(0);
}

static void begin(void)
{
	int i;

	for (i = 0; i < 16; i++) {
		pal[i] = mix(0x7ab8f0, 0xffe0c0, i * 17);
		pal[16 + i] = mix(0x88b8a0, 0x4aa84a, i * 17);
		pal[32 + i] = mix(0x88b8a0, 0x56b856, i * 17);
		pal[48 + i] = mix(0x9098a0, 0x50525c, i * 17);
		pal[64 + i] = mix(0x9098a0, 0x5a5c68, i * 17);
	}
	pal[80] = 0xffffff, pal[81] = 0xe84d4d, pal[82] = 0x6a90b0;
	pal[83] = 0x86a8c0;
	start();
}

static void act(int k)
{
	if (over && (k == 'n' || k == ' '))
		start();
}

static void every(void)
{
	int i, off;

	if (over)
		return;
	redraw();
	if (v)
		on = 1;
	if (on && !--left) {
		over = 1;
		most = best(pos / 1000);
		return;
	}
	bend = turn_at(pos + 1200);
	curve += sgn(bend * 100 - curve) * 4;
	off = absi(x) > 270;
	if (hit)
		hit--;
	if (held(OX_UP) && !hit)
		v += off ? 1 : v < 160 ? 3 : 1;
	else
		v -= 2;
	if (held(OX_DOWN)) v -= 6;
	if (off && v > 90) v -= 6;
	v = clamp(v, 0, 260);
	if (held(OX_LEFT)) slide = MAX(slide - 2, -11);
	else if (held(OX_RIGHT)) slide = MIN(slide + 2, 11);
	else slide -= sgn(slide);
	x += slide * v / 200 - curve * v / 14000;
	x = clamp(x, -480, 480);
	pos += v;
	if (pos > next_) {
		next_ += 30000;
		left += 22 * 40;
		ox->beep(900, 200);
	}
	for (i = 0; i < 6; i++) {
		car[i].z += 110 + i * 7;
		if (car[i].z < pos - 300 || car[i].z > pos + 9000) {
			car[i].z = pos + 6000 + rnd(2000);
			car[i].x = rnd(3) * 160 - 160;
		}
		if (absi(car[i].z - pos - 150) < 130 && absi(car[i].x - x) < 80 &&
		    v > 110 + i * 7) {
			v = 40;
			hit = 20;
			car[i].z += 400;
			ox->beep(100, 200);
		}
	}
	if (v > 20 && pos / 900 != (pos - v) / 900)
		ox->beep(60 + v / 4, 20);
}

/* Where on the screen a place z ahead is, and how large: 256 is the front. */
static int line_of(int z, int *size, int *mid)
{
	int s = 256 * 150 / MAX(z + 150, 1), row = FAR + (RH - FAR) * s / 256,
	    d = 256 - s;

	*size = s;
	*mid = RW / 2 - x * s / 512 + curve * d / 256 * d / 640;
	return row;
}

static void view(void)
{
	int r, c;

	for (r = 0; r < RH; r++) {
		u8 *p = pix + r * RW;
		int s, m, z, w, band, f;

		if (r < FAR) {
			memset(p, r * 15 / FAR, RW);
			for (c = 0; c < RW; c++) {
				int q = c + curve / 3 + pos / 9000,
				    hh = 10 + (sn(q * 7) + sn(q * 17) / 2) /
				    2200, h2 = 6 + (sn(q * 11 + 300) + sn(q *
				    23) / 2) / 3000;

				if (FAR - r < h2)
					p[c] = 82;
				else if (FAR - r < hh)
					p[c] = 83;
			}
			continue;
		}
		s = MAX((r - FAR) * 256 / (RH - FAR), 2);
		z = 256 * 150 / s - 150;
		m = 256 - s;
		m = RW / 2 - x * s / 512 + curve * m / 256 * m / 640;
		w = s * 150 / 256;
		band = (pos + z) / 400 & 1;
		f = MIN(s / 6 + 3, 15);
		for (c = 0; c < RW; c++) {
			int d = absi(c - m);

			p[c] = (u8)(d < w ? (band ? 48 : 64) + f : d < w + s /
				    16 + 1 ? (band ? 80 : 81) : (band ? 16 :
				    32) + f);
			if (band && d < w && absi(d - w / 3) < s / 100 + 1)
				p[c] = 80;
		}
	}
}

static void auto_(int cx, int by, int w, u32 c)
{
	int h = w / 2;

	if (w < 3)
		return;
	rbox(cx - w * 3 / 8, by - h * 11 / 8, w * 3 / 4, h, w / 8, mix(c, 0,
	     60));
	rbox(cx - w * 5 / 16, by - h * 5 / 4, w * 5 / 8, h / 2, w / 12,
	     0x9ad0f0);
	rbox(cx - w / 2, by - h * 13 / 16, w, h * 5 / 8, w / 10, c);
	box(cx - w * 7 / 16, by - h / 4, w / 6, h / 4, 0x18181c);
	box(cx + w * 7 / 16 - w / 6, by - h / 4, w / 6, h / 4, 0x18181c);
	box(cx - w * 7 / 16, by - h * 5 / 8, w / 8, h / 6 + 1, 0xffd34d);
	box(cx + w * 7 / 16 - w / 8, by - h * 5 / 8, w / 8, h / 6 + 1,
	    0xffd34d);
}

static void draw(void)
{
	int i, k, z, s, m, r;

	view();
	ox->screen(0, 0, W, H, pix, pal, RW, RH);
	for (k = 16; k; k--) {			/* trees */
		z = k * 600 - pos % 600;
		r = line_of(z, &s, &m);
		i = (pos / 600 + k) & 1;
		if (z < 10 || s < 6)
			continue;
		m += (i ? 1 : -1) * s * (200 + (pos / 600 + k) * 37 % 90) / 256;
		r = r * H / RH, m = m * W / RW, s = s * W / 640;
		box(m - s / 24, r - s / 3, s / 12 + 1, s / 3, 0x6a4a2a);
		disc(m, r - s / 2, s / 5 + 1, 0x2f8a4a);
		disc(m - s / 9, r - s * 2 / 5, s / 7 + 1, 0x3a9a55);
	}
	for (k = 0; k < 6; k++) {		/* the furthest first */
		int top = -1, q;
		static u8 done[6];

		if (!k)
			memset(done, 0, 6);
		for (q = 0; q < 6; q++)
			if (!done[q] && (top < 0 || car[q].z > car[top].z))
				top = q;
		done[top] = 1;
		z = car[top].z - pos;
		if (z < 60)
			continue;
		r = line_of(z, &s, &m);
		m += car[top].x * s / 512;
		auto_(m * W / RW, r * H / RH, 44 * s / 256 * W / RW,
		      hsv(car[top].k * 60 + 40, 190, 220));
	}
	auto_(W / 2 + slide * 2, H - 14 + (hit ? rnd(5) : 0), W / 6, 0xe83a3a);
	say(14, 10, F_BOLD, 0xffffff, "%d km/h", v * 9 / 10);
	mid(W / 2, 6, F_TITLE, left < 400 ? 0xff6a4a : 0xffffff, "%d", left /
	    40);
	rsay(W - 14, 10, F_BOLD, 0xffffff, "%d.%d km", pos / 10000, pos / 1000 %
	     10);
	if (!on)
		mid(W / 2, H / 3, F_BOLD, 0xffffff, "Up drives");
	if (over) {
		ox->format(kb, sizeof(kb), "%d.%d km. The best is %d.%d.", pos /
			   10000, pos / 1000 % 10, most / 10, most % 10);
		ended("Out of time", kb);
	}
}

APP("Road", 640, 430, 360, 240, 25, .hold = 1, .start = begin, .draw = draw,
    .act = act, .every = every);
