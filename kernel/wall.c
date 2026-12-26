/* Orvix OS - the wallpaper, in its colours
 *
 * Nothing is loaded: wallart.c works the picture out, once, at whatever size
 * the display turned out to be.
 *
 * It is kept as one byte a pixel, saying how brightly lit that pixel is,
 * and coloured through a 256-entry table on the way to the screen. That
 * is a quarter of the memory a finished picture would take, and it means
 * changing the theme or the accent only has to remake the table.
 */
#include "gui.h"

static u8  *light;			/* a byte a pixel */
static u32 *ready;			/* the same, coloured, if there is room */
static int  is = -1;			/* which of them it holds */

/* One for the whole of the display. Where every instruction counts it is made
 * at half the size, and what is between its pixels is made up. */
static int make(int which)
{
	int w = fb_phys_width(), h = fb_phys_height(), x, y;
	int hw = (w + 1) / 2, hh = (h + 1) / 2;
	u8 *half;

	if (!light)
		light = palloc_contig(((u32)(w * h) + PAGE_SIZE - 1) /
				      PAGE_SIZE);
	if (!light)
		return 0;
	is = which;
	half = cpu_light() && h > 1000 ? kmalloc((u32)(hw * hh)) : NULL;
	if (!half || !wall_make(which, half, hw, hh)) {
		kfree(half);
		return wall_make(which, light, w, h);
	}
	for (y = 0; y < h; y++) {
		const u8 *a = half + y / 2 * hw;
		const u8 *b = (y & 1) && y / 2 + 1 < hh ? a + hw : a;
		u8 *d = light + (u32)(y * w);

		for (x = 0; x < w; x++) {
			int i = x / 2, j = (x & 1) && i + 1 < hw ? i + 1 : i;

			d[x] = (u8)((a[i] + a[j] + b[i] + b[j] +
				     ((x ^ y) & 1) * 2) >> 2);
		}
	}
	kfree(half);
	return 1;
}

/* By day, for the new look: what is in the shade, the thing itself and where
 * the sun is on it, for each accent. */
static const u32 day[6][3] = {
	{ 0x6e1a3c, 0xe8603a, 0xffdcb4 },	/* vermilion */
	{ 0x1c1f70, 0x5b70f2, 0xcfe8ff },	/* indigo    */
	{ 0x0f4848, 0x3fa060, 0xe6f7ac },	/* moss      */
	{ 0x86360f, 0xeda424, 0xfff2bf },	/* amber     */
	{ 0x391a70, 0x9d59d0, 0xffcdea },	/* plum      */
	{ 0x0c385e, 0x22a3a3, 0xc8f7e2 },	/* teal      */
};

/* The three colours it runs through, darkest first. Returns where along the
 * 256 the middle one is. */
static int colours(u32 *c)
{
	const u32 *d = day[cfg(S_ACCENT)];
	int i, dark = C_WIN < 0x808080;		/* near enough */

	if (!NEW_LOOK) {
		c[0] = C_TRACK;
		c[1] = rgb_mix(C_TRACK, C_ACCENT, 38, 100);
		c[2] = rgb_mix(C_ACCENT, 0xffffff, 10, 100);
		return 110;
	}
	for (i = 0; i < 3; i++)
		c[i] = d[i];
	if (dark) {			/* by night, what is lit is less so */
		c[0] = rgb_mix(d[0], 0x08080c, 42, 100);
		c[1] = rgb_mix(d[1], 0x08080c, 42, 100);
		c[2] = rgb_mix(rgb_mix(d[2], d[1], 45, 100), 0x08080c, 24, 100);
	}
	return 84;
}

static void table(u32 *lut, const u32 *c, int mid)
{
	int i;

	for (i = 0; i < 256; i++)
		lut[i] = i < mid ? rgb_mix(c[0], c[1], i, mid)
				 : rgb_mix(c[1], c[2], i - mid, 255 - mid);
}

/* Paint whatever part of the desktop needs it. Returns 0 if there is no
 * picture to paint, which leaves the caller to fill it in some other way. */
int wall_paint(void)
{
	static u32 lut[256], was[3];
	static int asked, failed;
	u32 c[3];
	int i, n, mid, new = is != cfg(S_WALL);

	if (failed || cfg(S_WALL) >= WALL_PLAIN)
		return 0;
	if (new && !make(cfg(S_WALL))) {
		failed = 1;		/* no room for one: nor for another */
		return 0;
	}

	mid = colours(c);
	if (new || memcmp(c, was, sizeof(c))) {
		memcpy(was, c, sizeof(c));
		table(lut, c, mid);
		n = fb_phys_width() * fb_phys_height();
		/* Four times the memory, but painting it is then a copy. */
		if (!ready && !asked && mem_free_kb() / 16 > (u32)n / 256)
			ready = palloc_contig(((u32)n * 4 + PAGE_SIZE - 1) /
					      PAGE_SIZE);
		asked = 1;
		for (i = 0; ready && i < n; i++)
			ready[i] = lut[light[i]];
	}
	if (ready)
		fb_backdrop(ready);
	else
		fb_indexed(light, lut);
	return 1;
}

/* How much of a pixel is inside the round of a corner, 0 to 16. x and y are
 * how far it is in from the two sides. */
static int inside(int x, int y, int r)
{
	int i, n = 0;

	if (x >= r || y >= r)
		return 16;
	for (i = 0; i < 16; i++) {
		int dx = (r - x) * 8 - (i & 3) * 2 - 1;
		int dy = (r - y) * 8 - (i >> 2) * 2 - 1;

		n += dx * dx + dy * dy <= r * r * 64;
	}
	return n;
}

/* A small one, for choosing it by. They are kept: a row of them is drawn
 * again whenever the pointer moves over it. */
void wall_sample(int which, int x, int y, int w, int h, int r)
{
	/* Two sizes: the ones in Settings, and the little screens */
	static struct { u8 *kept; int kw, kh, have; } two[2];
	static int last;
	int s = fb_scale(), pw = w * s / 100, ph = h * s / 100, xx, yy;
	u32 lut[256], c[3], *px;
	const u8 *a;

	if (pw != two[last].kw || ph != two[last].kh || !two[last].kept) {
		last ^= 1;
		if (pw != two[last].kw || ph != two[last].kh ||
		    !two[last].kept) {
			kfree(two[last].kept);
			two[last].kept = kmalloc((u32)(pw * ph * WALL_PLAIN));
			two[last].kw = pw;
			two[last].kh = ph;
			two[last].have = 0;
		}
	}
	px = kmalloc((u32)(pw * ph) * 4);
	if (!two[last].kept || !px) {
		kfree(px);
		fb_round_rect_aa(x, y, w, h, r, C_TRACK, 255);
		return;
	}
	a = two[last].kept + pw * ph * which;
	if (which < WALL_PLAIN && !(two[last].have & 1 << which)) {
		u8 *d = two[last].kept + pw * ph * which;
		u8 *b = (u8 *)px;	/* there is room: twice the size */

		wall_make(which, b, pw * 2, ph * 2);
		for (yy = 0; yy < ph; yy++, b += pw * 2)
			for (xx = 0; xx < pw; xx++, b += 2)
				*d++ = (u8)((b[0] + b[1] + b[pw * 2] +
					     b[pw * 2 + 1] + 2) >> 2);
		two[last].have |= 1 << which;
	}
	table(lut, c, colours(c));
	r = r * s / 100;
	for (yy = 0; yy < ph; yy++)
		for (xx = 0; xx < pw; xx++) {
			u32 k = which < WALL_PLAIN ? lut[*a++] :
				rgb_mix(C_TRACK_TOP, C_TRACK, yy, ph);
			int in = inside(xx < pw - 1 - xx ? xx : pw - 1 - xx,
					yy < ph - 1 - yy ? yy : ph - 1 - yy, r);

			px[yy * pw + xx] = in == 16 ? 0xff000000 | k :
				(u32)(in * 16) << 24 | rgb_mix(0, k, in, 16);
		}
	fb_image(x, y, w, h, px, pw, ph);
	kfree(px);
}
