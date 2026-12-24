/* Orvix OS - the wallpaper
 *
 * Folds of cloth, lit from above, in the accent colour. Nothing is
 * loaded: the picture is worked out from the seven curves below, once,
 * at whatever size the display turned out to be.
 *
 * It is kept as one byte a pixel, saying how brightly lit that pixel is,
 * and coloured through a 256-entry table on the way to the screen. That
 * is a quarter of the memory a finished picture would take, and it means
 * changing the theme or the accent only has to remake the table.
 *
 * No floating point: the kernel is built without it.
 */
#include "gui.h"

#define FOLDS 7

/* Heights in thousandths of the screen's, along the left edge and then
 * how far the crest climbs by the right one; two waves on top of that,
 * each a size, a frequency and a phase in 65536ths of a turn; and the
 * light: what the cloth has everywhere, and what its crest catches. */
struct fold {
	short y, rise, a1, a2;
	u16   f1, p1, f2, p2;
	u8    base, rim;
	u16   glow;
};

static const struct fold folds[FOLDS] = {
	{  420, 560, 70, 24, 34000,  6000, 24464, 20000, 10,  60, 22000 },
	{  600, 600, 84, 26, 36000, 12000, 14464,  4000, 14, 104, 30000 },
	{  735, 560, 90, 22, 38000, 17000, 20464, 30000, 12, 150, 36000 },
	{  850, 500, 88, 26, 40000, 23000, 10464, 12000, 16, 232, 40000 },
	{  950, 430, 84, 20, 42000, 29000, 24464, 44000, 10, 128, 46000 },
	{ 1040, 350, 76, 22, 44000, 36000, 18464, 26000, 12,  84, 52000 },
	{ 1120, 260, 66, 18, 46000, 43000, 26464, 10000,  7,  50, 58000 },
};

static u8 *light;			/* one byte a pixel; NULL if not made */
static u32 *ready;			/* and coloured, if there is room */
static int failed;			/* no memory: do not keep asking */

/* Sine of a/65536 of a turn, as -4096..4096: a parabola, corrected. */
static int wave(u32 a)
{
	int x = (int)(a & 0xffff), s = 1, y;

	if (x >= 32768) {
		x -= 32768;
		s = -1;
	}
	y = ((x >> 3) * ((32768 - x) >> 3)) >> 10;
	y = (y * 794 + ((y * y) >> 12) * 230) >> 10;
	return s * y;
}

static int make(void)
{
	/* An ordered dither. The dark end of the table has very few
	 * colours in it, and without this the folds come out in steps. */
	static const u8 bayer[4][4] = {
		{ 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 }
	};
	int w = fb_phys_width(), h = fb_phys_height();
	int *crest;			/* in 1/256 of a pixel */
	u8  *rim, *p;
	u8   fall[1024];
	u32  depth;
	int  x, y, k, i;

	crest = kmalloc((u32)(w * FOLDS) * sizeof(*crest));
	rim   = kmalloc((u32)(w * FOLDS));
	light = palloc_contig(((u32)w * (u32)h + PAGE_SIZE - 1) / PAGE_SIZE);
	if (!crest || !rim || !light) {
		kfree(crest);
		kfree(rim);
		failed = 1;
		return 0;
	}

	for (k = 0; k < FOLDS; k++) {
		const struct fold *f = &folds[k];

		for (x = 0; x < w; x++) {
			u32 t = (u32)x * 65535 / (u32)w;
			int v = f->y * 1024 - f->rise * (int)(t >> 6)
			      + f->a1 * wave((t * f->f1 >> 16) + f->p1) / 4
			      + f->a2 * wave((t * f->f2 >> 16) + f->p2) / 4;
			int l = 560 + 116 * wave((t * 53760u >> 16) + f->glow)
				      / 1024;

			crest[k * w + x] = v / 125 * h / 32;
			rim[k * w + x] = (u8)(f->rim * l / 1024);
		}
	}

	/* How the light dies away below a crest. */
	for (i = 0; i < 1024; i++) {
		int n = 1024 - i;

		fall[i] = (u8)(((n * n) >> 10) * n / 1024 * 255 / 1024);
	}
	depth = 1024u * 65536u / (u32)(h * 87);	/* over a third of the height */

	for (p = light, y = 0; y < h; y++) {
		int py = y * 256;
		int sky = 6 * 16 + (h - y) * 160 / h;

		for (x = 0; x < w; x++) {
			int v[2], n, cov = 256;

			for (k = FOLDS - 1; k >= 0; k--)
				if (py + 256 > crest[k * w + x])
					break;
			if (k >= 0 && py < crest[k * w + x])
				cov = py + 256 - crest[k * w + x];

			/* This fold, and at its edge the one behind it. */
			for (n = 0; n < (cov < 256 ? 2 : 1); n++) {
				int d;

				if (k - n < 0) {
					v[n] = sky;
					continue;
				}
				d = py - crest[(k - n) * w + x];
				d = d < 0 ? 0 : (int)(((u32)d * depth) >> 16);
				v[n] = folds[k - n].base * 16;
				if (d < 1024)
					v[n] += rim[(k - n) * w + x] * fall[d]
						>> 4;
			}
			i = cov < 256 ? (v[0] * cov + v[1] * (256 - cov)) >> 8
				      : v[0];
			i = (i + bayer[y & 3][x & 3]) >> 4;
			*p++ = (u8)(i > 255 ? 255 : i);
		}
	}

	kfree(crest);
	kfree(rim);
	return 1;
}

/* The same cloth by day, for the new look: what is in the shade, the cloth
 * itself and where the sun is on it, for each accent. */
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
		c[i] = dark ? rgb_mix(d[i], 0x08080c, 30 + i * 12, 100) : d[i];
	return 84;
}

/* Paint whatever part of the desktop needs it. Returns 0 if there is no
 * picture to paint, which leaves the caller to fill it in some other way. */
int wall_paint(void)
{
	static u32 lut[256], was[3];
	static int asked;
	u32 c[3];
	int i, n, mid;

	if (failed || (!light && !make()))
		return 0;

	mid = colours(c);
	if (memcmp(c, was, sizeof(c))) {
		memcpy(was, c, sizeof(c));
		for (i = 0; i < 256; i++)
			lut[i] = i < mid ? rgb_mix(c[0], c[1], i, mid)
					 : rgb_mix(c[1], c[2], i - mid,
						   255 - mid);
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
