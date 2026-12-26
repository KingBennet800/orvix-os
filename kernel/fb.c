/* Orvix OS - linear framebuffer
 *
 * Everything is drawn into a 32-bit xRGB back buffer and flushed to the
 * hardware scanout in one go, so the desktop never shows a half-drawn frame.
 * The back buffer is always xRGB8888 regardless of the mode the BIOS gave
 * us; fb_flush() repacks on the way out, and takes a memcpy fast path when
 * the hardware layout already matches.
 *
 * Callers never see the display's own pixels. They draw in layout
 * pixels, and everything in this file converts at the door: at 100% the
 * two are the same, at 200% each layout pixel is a two by two block. The
 * conversion happens before rasterising rather than after, so curves,
 * lines and text come out at the display's full sharpness instead of
 * being a small picture blown up. P() is that conversion, and the rule
 * is that a rectangle covers from P(x) up to P(x + w): two rectangles
 * that touch in the layout touch on the glass, at any scale.
 */
#include "include/orvix.h"
#include "picture.h"
#include "glass.h"

static u32 *back;
static u8  *lfb;
static int  width, height;	/* physical */
static int  sc2 = 2;		/* scale in halves: 2, 3 or 4 */
static u32  pitch;		/* hardware bytes per scanline */
static int  bpp;
static int  rpos, gpos, bpos, rsz, gsz, bsz;
static int  direct;		/* hardware layout == back buffer layout */
static int  direct24;		/* the same, without the empty byte */

/* What the compositor has actually pushed, for `bench` and the Monitor,
 * and whether the mapping it pushes through is write-combining. */
static u32  flush_count;
static u64  flush_pixels;
static int  wc_enabled;
static const u8 *font;
static int  ready;

static struct rect clip;

/* Two nested limits, not one.
 *
 * `clip` is what the caller drawing right now is confined to -- a window
 * clipping its own content to its content area. `bounds` is what the
 * whole frame is confined to: the damage rectangle the compositor is
 * repainting. The compositor sets bounds once, then recomposites
 * everything exactly as it would for a full frame, and the pixels
 * outside the damaged region are simply never written.
 *
 * Keeping them separate is what makes that work: a window resetting its
 * own clip must not widen the frame's bounds, so fb_clip_reset() goes
 * back to the bounds rather than to the whole screen, and every
 * fb_clip_set() is intersected with them. */
static struct rect bounds;

int fb_ready(void)       { return ready; }
int fb_width(void)       { return (width * 2 + sc2 - 1) / sc2; }
int fb_height(void)      { return (height * 2 + sc2 - 1) / sc2; }
int fb_phys_width(void)  { return width; }
int fb_phys_height(void) { return height; }
int fb_scale(void)       { return sc2 * 50; }

/* Layout to physical, rounding down -- for negatives too, which is why
 * it is a shift and not a division. */
static inline int P(int v) { return (v * sc2) >> 1; }

/* A size measured from x: whatever keeps the far edge on the grid. */
static inline int PS(int x, int w) { return P(x + w) - P(x); }

/* The thickness of a rule. At 150% a one-pixel line converted by its
 * edges is one pixel wide or two depending on where it falls, and a
 * table ruled like that looks broken. Lines are all the same. */
static inline int PT(int t) { int p = t * sc2 / 2; return p < 1 ? 1 : p; }

/* The shell needs this much room before the rail and Settings stop
 * fitting, so a scale that would leave less is not offered. */
#define MIN_LAYOUT_W 1024
#define MIN_LAYOUT_H 720

/* From this many lines up, text is half as large again. A web page shows
 * the limited version smaller than it is, so there it is sooner. */
#ifdef LIMITED
#define AUTO_150 1200
#else
#define AUTO_150 1440
#endif

/* The letters for a scale, unpacked the first time. */
static int letters(int s)
{
	const struct font_pack *k = &font_packs[s];
	u32 len = 0;
	u8 *p;
	int i;

	if (fonts[s][0].bits)
		return 1;
	p = big_alloc(k->size);
	if (!p)
		return 0;
	if (gunzip(k->z, k->n, p, k->size, &len) != 1 || len != k->size) {
		big_free(p, k->size);
		return 0;
	}
	for (i = 0; i < FONT_COUNT; i++) {
		fonts[s][i].bits = p;
		p += fonts[s][i].nbits;
	}
	return 1;
}

int fb_set_scale(int percent)
{
	int want = percent / 50;

	/* Nothing here knows how big the glass is, only how many pixels
	 * are on it. From 1440 lines up, 15-pixel text is too small on
	 * most things that have that many. */
	if (percent <= 0)
		want = height >= AUTO_150 ? 3 : 2;
	if (want > 4)
		want = 4;
	while (want > 2 && (width * 2 / want < MIN_LAYOUT_W ||
			    height * 2 / want < MIN_LAYOUT_H))
		want--;
	if (want < 2)
		want = 2;
	if (!letters(want - 2))
		want = 2;
	if (want == sc2)
		return 0;
	sc2 = want;
	return 1;
}

static void rect_clamp(struct rect *r, int x, int y, int w, int h)
{
	if (x < 0)           { w += x; x = 0; }
	if (y < 0)           { h += y; y = 0; }
	if (x + w > width)   w = width - x;
	if (y + h > height)  h = height - y;
	if (w < 0) w = 0;
	if (h < 0) h = 0;
	r->x = x; r->y = y; r->w = w; r->h = h;
}

/* bounds and clip are physical; what sets them is not. */
void fb_bounds_set(int x, int y, int w, int h)
{
	rect_clamp(&bounds, P(x), P(y), PS(x, w), PS(y, h));
	clip = bounds;
}

void fb_bounds_reset(void)
{
	rect_clamp(&bounds, 0, 0, width, height);
	clip = bounds;
}

void fb_clip_set(int x, int y, int w, int h)
{
	int x2 = P(x + w), y2 = P(y + h);

	x = P(x);
	y = P(y);

	/* Intersect with the frame's bounds. */
	if (x < bounds.x) x = bounds.x;
	if (y < bounds.y) y = bounds.y;
	if (x2 > bounds.x + bounds.w) x2 = bounds.x + bounds.w;
	if (y2 > bounds.y + bounds.h) y2 = bounds.y + bounds.h;
	rect_clamp(&clip, x, y, x2 - x, y2 - y);
}

void fb_clip_reset(void) { clip = bounds; }

/* ------------------------------------------------------------------ *
 * Primitives
 * ------------------------------------------------------------------ */
static void fill_phys(int x, int y, int w, int h, u32 c)
{
	int yy;

	if (!ready)
		return;
	if (x < clip.x)          { w -= clip.x - x; x = clip.x; }
	if (y < clip.y)          { h -= clip.y - y; y = clip.y; }
	if (x + w > clip.x + clip.w) w = clip.x + clip.w - x;
	if (y + h > clip.y + clip.h) h = clip.y + clip.h - y;
	if (w <= 0 || h <= 0)
		return;

	for (yy = y; yy < y + h; yy++)
		fill32(back + yy * width + x, c, (u32)w);
}

/* One layout pixel, whole, so that art drawn a pixel at a time has no
 * gaps in it. */
void fb_pixel(int x, int y, u32 c)
{
	fill_phys(P(x), P(y), PS(x, 1), PS(y, 1), c);
}

/* Something one pixel thick is a rule rather than an area. */
void fb_fill(int x, int y, int w, int h, u32 c)
{
	fill_phys(P(x), P(y), w == 1 ? PT(1) : PS(x, w),
		  h == 1 ? PT(1) : PS(y, h), c);
}

/* Between four pixels of a picture, in 256ths. */
static u32 between(const u32 *a, const u32 *b, u32 fx, u32 fy, int dx)
{
	u32 out = 0;
	int k;

	for (k = 0; k < 32; k += 8) {
		u32 t = (a[0] >> k & 255) * (256 - fx) +
			(a[dx] >> k & 255) * fx;
		u32 u = (b[0] >> k & 255) * (256 - fx) +
			(b[dx] >> k & 255) * fx;

		out |= ((t * (256 - fy) + u * fy + 32768) >> 16) << k;
	}
	return out;
}

/* Where along the source, in 65536ths, the middle of pixel i falls. */
static int along(int i, u32 step, int n)
{
	int v = (int)((u32)i * step + step / 2) - 32768;

	return v < 0 ? 0 : v > (n - 1) << 16 ? (n - 1) << 16 : v;
}

void fb_image(int x, int y, int w, int h, const u32 *src, int sw, int sh)
{
	int px = P(x), py = P(y), pw = PS(x, w), ph = PS(y, h), xx, yy;
	int x1 = px + pw, y1 = py + ph;
	int x0 = px > clip.x ? px : clip.x, y0 = py > clip.y ? py : clip.y;
	u32 stepx, stepy;

	/* Beyond this the 65536ths would not fit. */
	if (!ready || pw <= 0 || ph <= 0 || sw <= 0 || sh <= 0 ||
	    sw > 16384 || sh > 16384 || pw > 16384 || ph > 16384)
		return;
	if (x1 > clip.x + clip.w) x1 = clip.x + clip.w;
	if (y1 > clip.y + clip.h) y1 = clip.y + clip.h;
	stepx = ((u32)sw << 16) / (u32)pw;
	stepy = ((u32)sh << 16) / (u32)ph;
	for (yy = y0; yy < y1; yy++) {
		u32 *d = back + (u32)yy * width;
		int v = sh == ph ? (yy - py) << 16 : along(yy - py, stepy, sh);
		const u32 *a = src + (u32)(v >> 16) * (u32)sw;
		const u32 *b = (v >> 16) + 1 < sh ? a + sw : a;

		for (xx = x0; xx < x1; xx++) {
			u32 s, na, t;

			if (sw == pw && sh == ph) {
				s = a[xx - px];
			} else {
				int u = along(xx - px, stepx, sw);

				s = between(a + (u >> 16), b + (u >> 16),
					    (u32)u >> 8 & 255,
					    (u32)v >> 8 & 255,
					    (u >> 16) + 1 < sw);
			}
			na = 256 - (s >> 24) - (s >> 31);
			if (!na) {
				d[xx] = s & 0xffffff;
				continue;
			}
			t = d[xx];
			d[xx] = (s & 0xffffff) +
				((((t & 0xff00ff) * na) >> 8) & 0xff00ff) +
				((((t & 0x00ff00) * na) >> 8) & 0x00ff00);
		}
	}
}

/* For games. Whichever pixel is nearest, and rows that come out the same
 * are copied. */
void fb_blit_screen(int x, int y, int w, int h, const u8 *src, const u32 *pal,
		    int sw, int sh)
{
	int px = P(x), py = P(y), pw = PS(x, w), ph = PS(y, h);
	int x0, x1, y0, y1, xx, yy, last = -1;
	u32 step;

	if (!ready || pw <= 0 || ph <= 0 || pw > 8192 || ph > 8192)
		return;
	x0 = px > clip.x ? px : clip.x;
	y0 = py > clip.y ? py : clip.y;
	x1 = px + pw < clip.x + clip.w ? px + pw : clip.x + clip.w;
	y1 = py + ph < clip.y + clip.h ? py + ph : clip.y + clip.h;
	if (x1 <= x0)
		return;
	step = ((u32)sw << 16) / (u32)pw;
	for (yy = y0; yy < y1; yy++) {
		int sy = (yy - py) * sh / ph;
		u32 *dst = back + (u32)yy * width;
		const u8 *row = src + (u32)sy * (u32)sw;
		u32 at = (u32)(x0 - px) * step;

		if (sy == last) {
			memcpy(dst + x0, dst + x0 - width,
			       (size_t)(x1 - x0) * 4);
			continue;
		}
		last = sy;
		for (xx = x0; xx < x1; xx++, at += step)
			dst[xx] = pal[row[at >> 16]];
	}
}

/* A picture in exactly the layout the back buffer uses. It is magnified by
 * whole physical pixels only: there is no filtering here, and a fractional
 * scale would drop or double whole rows and look considerably worse than a
 * smaller picture. */
void fb_blit_fit(int x, int y, int w, int h, const u32 *src, int sw, int sh,
		 u32 border)
{
	int px = P(x), py = P(y), pw = PS(x, w), ph = PS(y, h);
	int k, ox, oy, x0, x1, y0, y1, xx, yy;

	if (!ready || !src || sw <= 0 || sh <= 0)
		return;
	k = pw / sw < ph / sh ? pw / sw : ph / sh;
	if (k < 1)
		k = 1;
	ox = px + (pw - sw * k) / 2;
	oy = py + (ph - sh * k) / 2;

	/* The letterbox, so a resized window does not keep the previous
	 * frame's edges around the picture. */
	if (sw * k < pw || sh * k < ph)
		fill_phys(px, py, pw, ph, border);

	x0 = ox > clip.x ? ox : clip.x;
	y0 = oy > clip.y ? oy : clip.y;
	x1 = ox + sw * k < clip.x + clip.w ? ox + sw * k : clip.x + clip.w;
	y1 = oy + sh * k < clip.y + clip.h ? oy + sh * k : clip.y + clip.h;
	if (x1 <= x0)
		return;

	for (yy = y0; yy < y1; yy++) {
		u32 *dst = back + (u32)yy * width;
		const u32 *row = src + (u32)((yy - oy) / k) * sw;

		if (k == 1) {
			memcpy(dst + x0, row + (x0 - ox), (size_t)(x1 - x0) * 4);
		} else if (yy > y0 && (yy - oy) % k) {
			/* The same source row as the line above. */
			memcpy(dst + x0, dst + x0 - width,
			       (size_t)(x1 - x0) * 4);
		} else {
			int sx = (x0 - ox) / k, left = k - (x0 - ox) % k;

			for (xx = x0; xx < x1; xx++) {
				dst[xx] = row[sx];
				if (--left == 0) {
					sx++;
					left = k;
				}
			}
		}
	}
}

/* What is on the screen, or is about to be. */
void fb_read(int x, int y, int w, int h, u32 *dst)
{
	if (x < 0 || y < 0 || x + w > (int)width || y + h > (int)height)
		return;
	for (; h > 0; h--, y++, dst += w)
		memcpy(dst, back + (u32)y * width + x, (size_t)w * 4);
}

void fb_hline(int x, int y, int w, u32 c) { fb_fill(x, y, w, 1, c); }
void fb_vline(int x, int y, int h, u32 c) { fb_fill(x, y, 1, h, c); }

void fb_frame(int x, int y, int w, int h, u32 c)
{
	if (w <= 0 || h <= 0)
		return;
	fb_hline(x, y, w, c);
	fb_hline(x, y + h - 1, w, c);
	fb_vline(x, y, h, c);
	fb_vline(x + w - 1, y, h, c);
}

/* bg < 0 leaves the background untouched. */
void fb_char(int x, int y, char ch, u32 fg, long bg, int bold)
{
	const u8 *g;
	int row, col;

	if (!ready || !font)
		return;
	g = font + (u32)(u8)ch * GLYPH_H;

	for (row = 0; row < GLYPH_H; row++) {
		u8 bits = g[row];
		int py = y + row;

		for (col = 0; col < GLYPH_W; col++) {
			int set = bits & (0x80 >> col);
			int px = x + col;

			if (set)
				fb_pixel(px, py, fg);
			else if (bg >= 0)
				fb_pixel(px, py, (u32)bg);
			/* bold: smear one pixel right, the way Chicago reads */
			if (bold && set)
				fb_pixel(px + 1, py, fg);
		}
	}
}

void fb_text(int x, int y, const char *s, u32 fg, long bg, int bold)
{
	for (; *s; s++) {
		fb_char(x, y, *s, fg, bg, bold);
		x += GLYPH_W + (bold ? 1 : 0);
	}
}

int fb_text_w(const char *s, int bold)
{
	return (int)strlen(s) * (GLYPH_W + (bold ? 1 : 0));
}

/* Bit by bit rather than counting up to the answer: fb_line() takes one
 * per pixel, in units of 1/256, and at 200% the answers are four figures. */
static int isqrt(int v)
{
	u32 n = (u32)v, r = 0, b = 1u << 30;

	while (b > n)
		b >>= 2;
	while (b) {
		if (n >= r + b) {
			n -= r + b;
			r = (r >> 1) + b;
		} else {
			r >>= 1;
		}
		b >>= 2;
	}
	return (int)r;
}

/* Raw rectangle copy in and out of the back buffer, used to stash the
 * pixels under the mouse pointer. Ignores the clip rectangle. */
void fb_save_rect(int x, int y, int w, int h, u32 *buf)
{
	int row, col, pw = PS(x, w), ph = PS(y, h);

	if (!ready)
		return;
	for (row = 0; row < ph; row++) {
		for (col = 0; col < pw; col++) {
			int px = P(x) + col, py = P(y) + row;

			*buf++ = (px >= 0 && py >= 0 && px < width && py < height)
				 ? back[(u32)py * width + px] : 0;
		}
	}
}

void fb_restore_rect(int x, int y, int w, int h, const u32 *buf)
{
	int row, col, pw = PS(x, w), ph = PS(y, h);

	if (!ready)
		return;
	for (row = 0; row < ph; row++) {
		for (col = 0; col < pw; col++, buf++) {
			int px = P(x) + col, py = P(y) + row;

			if (px >= 0 && py >= 0 && px < width && py < height)
				back[(u32)py * width + px] = *buf;
		}
	}
}

/* Shift the whole back buffer up by dy pixels and fill the exposed band.
 * Ignores the clip rectangle on purpose: this moves the entire surface. */
void fb_scroll(int dy, u32 fill)
{
	u32 y, x;

	dy = P(dy);
	if (!ready || dy <= 0)
		return;
	if (dy >= height) {
		for (y = 0; y < (u32)height * width; y++)
			back[y] = fill;
		return;
	}
	memmove(back, back + (u32)dy * width,
		(u32)(height - dy) * (u32)width * 4);
	for (y = (u32)(height - dy); y < (u32)height; y++)
		for (x = 0; x < (u32)width; x++)
			back[y * width + x] = fill;
}

/* ------------------------------------------------------------------ *
 * Scanout
 * ------------------------------------------------------------------ */
static inline u32 pack(u32 c)
{
	u32 r = (c >> 16) & 0xff, g = (c >> 8) & 0xff, b = c & 0xff;

	r >>= (8 - rsz); g >>= (8 - gsz); b >>= (8 - bsz);
	return (r << rpos) | (g << gpos) | (b << bpos);
}

static void flush_phys(int x, int y, int w, int h)
{
	int yy, xx;

	if (!ready)
		return;
	if (x < 0)           { w += x; x = 0; }
	if (y < 0)           { h += y; y = 0; }
	if (x + w > width)   w = width - x;
	if (y + h > height)  h = height - y;
	if (w <= 0 || h <= 0)
		return;

	flush_count++;
	flush_pixels += (u64)w * (u64)h;

	for (yy = y; yy < y + h; yy++) {
		const u32 *src = back + (u32)yy * width + x;
		u8 *dst = lfb + (u32)yy * pitch;

		if (direct) {
			memcpy(dst + (u32)x * 4, src, (u32)w * 4);
		} else if (bpp == 32) {
			u32 *d = (u32 *)(dst + (u32)x * 4);

			for (xx = 0; xx < w; xx++)
				d[xx] = pack(src[xx]);
		} else if (direct24) {		/* four pixels in three words */
			u32 *d;
			u8 *o = dst + (u32)x * 3;

			for (xx = 0; xx < w && ((u32)o & 3); xx++, o += 3) {
				o[0] = (u8)src[xx];
				o[1] = (u8)(src[xx] >> 8);
				o[2] = (u8)(src[xx] >> 16);
			}
			for (d = (u32 *)o; xx + 4 <= w; xx += 4, d += 3) {
				u32 b = src[xx + 1], c = src[xx + 2];

				d[0] = (src[xx] & 0xffffff) | b << 24;
				d[1] = (b >> 8 & 0xffff) | c << 16;
				d[2] = (c >> 16 & 0xff) | src[xx + 3] << 8;
			}
			for (o = (u8 *)d; xx < w; xx++, o += 3) {
				o[0] = (u8)src[xx];
				o[1] = (u8)(src[xx] >> 8);
				o[2] = (u8)(src[xx] >> 16);
			}
		} else {			/* 24 bits per pixel */
			u8 *d = dst + (u32)x * 3;

			for (xx = 0; xx < w; xx++) {
				u32 v = pack(src[xx]);

				*d++ = (u8)(v & 0xff);
				*d++ = (u8)((v >> 8) & 0xff);
				*d++ = (u8)((v >> 16) & 0xff);
			}
		}
	}
}

void fb_flush_rect(int x, int y, int w, int h)
{
	flush_phys(P(x), P(y), PS(x, w), PS(y, h));
}

int fb_wc(void)           { return wc_enabled; }
u32 fb_flush_count(void)  { return flush_count; }
u64 fb_flush_pixels(void) { return flush_pixels; }

void fb_flush(void)
{
	/* One copy rather than a thousand: when the hardware layout
	 * matches the back buffer and there is no padding at the end of
	 * each line, the whole surface is contiguous in both. */
	if (ready && direct && pitch == (u32)width * 4) {
		flush_count++;
		flush_pixels += (u64)width * (u64)height;
		memcpy(lfb, back, (u32)width * (u32)height * 4);
	}
	else
		flush_phys(0, 0, width, height);
}

/* ------------------------------------------------------------------ *
 * Setup
 * ------------------------------------------------------------------ */
int fb_init(struct boot_info *bi)
{
	u32 bytes, frames;

	if (!bi->fb_addr || !bi->fb_width || !bi->fb_height)
		return 0;
	if (bi->fb_bpp != 32 && bi->fb_bpp != 24)
		return 0;

	width  = bi->fb_width;
	height = bi->fb_height;
	pitch  = bi->fb_pitch;
	bpp    = bi->fb_bpp;
	rpos = bi->fb_rpos; rsz = bi->fb_rsz ? bi->fb_rsz : 8;
	gpos = bi->fb_gpos; gsz = bi->fb_gsz ? bi->fb_gsz : 8;
	bpos = bi->fb_bpos; bsz = bi->fb_bsz ? bi->fb_bsz : 8;
	lfb  = (u8 *)bi->fb_addr;
	/* The BIOS path hands us the VGA ROM font; UEFI firmware has no
	 * such thing, so fall back to the one baked into the kernel. */
	font = bi->font_addr ? (const u8 *)bi->font_addr : rom8x16;

	direct = rpos == 16 && gpos == 8 && bpos == 0 &&
		 rsz == 8 && gsz == 8 && bsz == 8;
	direct24 = direct && bpp == 24;
	direct = direct && bpp == 32;

	/* Ask for write-combining before the first pixel is drawn. */
	wc_enabled = paging_write_combine(bi->fb_addr,
					  bi->fb_pitch * (u32)bi->fb_height);

	bytes  = (u32)width * (u32)height * 4;
	frames = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;
	back   = palloc_contig(frames);
	if (!back)
		return 0;

	ready = 1;
	fb_set_scale(0);
	fb_bounds_reset();
	fill_phys(0, 0, width, height, rgb(0, 0, 0));
	fb_flush();
	return 1;
}

/* ================================================================== *
 * Compositing
 *
 * Everything below works on the 32-bit xRGB back buffer, so blending is
 * a plain source-over lerp per channel. This is what the modern-looking
 * chrome is built out of: translucent panels, soft shadows and
 * anti-aliased edges are all just coverage values fed through here.
 * ================================================================== */

/* Two channels to a multiplication. `a` is 0 to 256. */
static inline u32 over(u32 dst, u32 color, u32 a)
{
	u32 k = 256 - a;

	return (((dst & 0xff00ff) * k + (color & 0xff00ff) * a + 0x800080)
		>> 8 & 0xff00ff) |
	       (((dst & 0x00ff00) * k + (color & 0x00ff00) * a + 0x008000)
		>> 8 & 0x00ff00);
}

/* 0 to 255 made 0 to 256, so that all of it is all of it. */
static inline u32 full(u32 alpha) { return alpha + (alpha >> 7); }

static void blend(int x, int y, u32 color, u8 alpha)
{
	u32 *p;

	if (!ready || !alpha)
		return;
	if (x < clip.x || y < clip.y || x >= clip.x + clip.w ||
	    y >= clip.y + clip.h)
		return;

	p = &back[(u32)y * width + x];
	*p = alpha == 255 ? color : over(*p, color, full(alpha));
}

/* The part of a shape worth visiting: a window is a few million pixels
 * and a keystroke damages a few thousand of them. */
static void visible(int x, int y, int w, int h,
		    int *x0, int *y0, int *x1, int *y1)
{
	*x0 = x > clip.x ? x : clip.x;
	*y0 = y > clip.y ? y : clip.y;
	*x1 = x + w < clip.x + clip.w ? x + w : clip.x + clip.w;
	*y1 = y + h < clip.y + clip.h ? y + h : clip.y + clip.h;
}

static void fill_alpha_phys(int x, int y, int w, int h, u32 color, u8 alpha)
{
	int yy, xx, x0, y0, x1, y1;

	if (alpha == 255) {
		fill_phys(x, y, w, h, color);
		return;
	}
	visible(x, y, w, h, &x0, &y0, &x1, &y1);
	if (!ready || !alpha)
		return;
	for (yy = y0; yy < y1; yy++) {
		u32 *d = back + yy * width;

		for (xx = x0; xx < x1; xx++)
			d[xx] = over(d[xx], color, full(alpha));
	}
}

void fb_fill_alpha(int x, int y, int w, int h, u32 color, u8 alpha)
{
	fill_alpha_phys(P(x), P(y), w == 1 ? PT(1) : PS(x, w),
			h == 1 ? PT(1) : PS(y, h), color, alpha);
}

u32 rgb_mix(u32 a, u32 b, int num, int den)
{
	u32 ar = (a >> 16) & 0xff, ag = (a >> 8) & 0xff, ab = a & 0xff;
	u32 br = (b >> 16) & 0xff, bg = (b >> 8) & 0xff, bb = b & 0xff;

	if (den <= 0)
		den = 1;
	return (((ar + (s32)(br - ar) * num / den) & 0xff) << 16) |
	       (((ag + (s32)(bg - ag) * num / den) & 0xff) << 8) |
	        ((ab + (s32)(bb - ab) * num / den) & 0xff);
}

void fb_gradient_v(int x, int y, int w, int h, u32 top, u32 bottom)
{
	int row, px = P(x), py = P(y), pw = PS(x, w), ph = PS(y, h);

	for (row = 0; row < ph; row++)
		fill_phys(px, py + row, pw, 1,
			  rgb_mix(top, bottom, row, ph - 1));
}

/* Coverage of a rounded rectangle at one pixel, 0..255.
 * Distance is computed to the nearest corner centre; everywhere else the
 * pixel is either fully inside or fully outside. */
static int rr_cover(int px, int py, int x, int y, int w, int h, int r)
{
	int dx = 0, dy = 0, d2, edge;

	if (px < x || py < y || px >= x + w || py >= y + h)
		return 0;
	if (px < x + r)          dx = x + r - px;
	else if (px >= x + w - r) dx = px - (x + w - r) + 1;
	if (py < y + r)          dy = y + r - py;
	else if (py >= y + h - r) dy = py - (y + h - r) + 1;

	if (!dx || !dy)
		return 255;		/* straight edge or flat interior */

	d2 = dx * dx + dy * dy;
	if (d2 <= (r - 1) * (r - 1))
		return 255;
	if (d2 >= (r + 1) * (r + 1))
		return 0;

	/* one-pixel-wide linear ramp across the boundary */
	edge = (r + 1) * (r + 1) - d2;
	return edge * 255 / (((r + 1) * (r + 1)) - ((r - 1) * (r - 1)));
}

static void round_rect_phys(int x, int y, int w, int h, int r, u32 color,
			    u8 alpha)
{
	int yy, xx, x0, y0, x1, y1;

	if (w <= 0 || h <= 0)
		return;
	if (r * 2 > w) r = w / 2;
	if (r * 2 > h) r = h / 2;
	if (r < 1) {
		fill_alpha_phys(x, y, w, h, color, alpha);
		return;
	}

	/* Only the corners have anything to work out. The rest is a plain
	 * rectangle, and most of the screen is the inside of one of these. */
	fill_alpha_phys(x, y + r, w, h - r * 2, color, alpha);
	fill_alpha_phys(x + r, y, w - r * 2, r, color, alpha);
	fill_alpha_phys(x + r, y + h - r, w - r * 2, r, color, alpha);

	visible(x, y, w, h, &x0, &y0, &x1, &y1);
	for (yy = y0; yy < y1; yy++) {
		if (yy >= y + r && yy < y + h - r) {
			yy = y + h - r - 1;
			continue;
		}
		for (xx = x0; xx < x1; xx++) {
			int c;

			if (xx >= x + r && xx < x + w - r) {
				xx = x + w - r - 1;
				continue;
			}
			c = rr_cover(xx, yy, x, y, w, h, r);

			if (c)
				blend(xx, yy, color, (u8)(c * alpha / 255));
		}
	}
}

void fb_round_rect_aa(int x, int y, int w, int h, int r, u32 color, u8 alpha)
{
	round_rect_phys(P(x), P(y), PS(x, w), PS(y, h), P(r), color, alpha);
}

void fb_round_gradient(int lx, int ly, int lw, int lh, int lr, u32 top,
		       u32 bottom)
{
	int x = P(lx), y = P(ly), w = PS(lx, lw), h = PS(ly, lh), r = P(lr);
	int yy, xx, x0, y0, x1, y1;

	visible(x, y, w, h, &x0, &y0, &x1, &y1);
	for (yy = y0; yy < y1; yy++) {
		u32 c = rgb_mix(top, bottom, yy - y, h - 1);

		for (xx = x0; xx < x1; xx++)
			blend(xx, yy, c, (u8)rr_cover(xx, yy, x, y, w, h, r));
	}
}

/* ------------------------------------------------------------------ *
 * Frosted glass
 *
 * What is behind the panel, blurred, with a tint over it. The blurring is
 * done on a picture a quarter of the size, which is both faster and
 * softer; `line` is one row of that, stretched back out.
 * ------------------------------------------------------------------ */
#define FROST 4

/* n numbers, `step` apart, each the average of the 2r + 1 around it. */
static void smear(u32 *p, int n, int step, int r, u32 *line)
{
	int rs = 0, gs = 0, bs = 0, i, d = r * 2 + 1;

	for (i = 0; i < n; i++)
		line[i] = p[i * step];
	for (i = -r; i <= r; i++) {
		u32 c = line[i < 0 ? 0 : i >= n ? n - 1 : i];

		rs += (int)(c >> 16 & 0xff);
		gs += (int)(c >> 8 & 0xff);
		bs += (int)(c & 0xff);
	}
	for (i = 0; i < n; i++) {
		u32 in = line[i + r + 1 >= n ? n - 1 : i + r + 1];
		u32 out = line[i - r < 0 ? 0 : i - r];

		p[i * step] = RGB(rs / d, gs / d, bs / d);
		rs += (int)(in >> 16 & 0xff) - (int)(out >> 16 & 0xff);
		gs += (int)(in >> 8 & 0xff) - (int)(out >> 8 & 0xff);
		bs += (int)(in & 0xff) - (int)(out & 0xff);
	}
}

static u32 part(u32 a, u32 b, u32 n)	/* n eighths of the way to b */
{
	return (((a & 0xff00ff) * (8 - n) + (b & 0xff00ff) * n) >> 3
		& 0xff00ff) |
	       (((a & 0x00ff00) * (8 - n) + (b & 0x00ff00) * n) >> 3
		& 0x00ff00);
}

void fb_frost(int lx, int ly, int lw, int lh, int lr, u32 tint, u8 alpha)
{
	int x = P(lx), y = P(ly), w = PS(lx, lw), h = PS(ly, lh), r = P(lr);
	int sw = (w + FROST - 1) / FROST, sh = (h + FROST - 1) / FROST;
	int n = sw > sh ? sw : sh, reach = P(3);
	int xx, yy, i, k, x0, y0, x1, y1;
	u32 *s, *line;

	visible(x, y, w, h, &x0, &y0, &x1, &y1);
	if (!ready || x0 >= x1 || y0 >= y1)
		return;
	s = cpu_light() ? NULL : kmalloc((u32)(sw * sh + n) * 4);
	if (!s) {			/* plain, and hardly to be seen through */
		round_rect_phys(x, y, w, h, r, tint, 240);
		return;
	}
	line = s + sw * sh;

	for (yy = 0; yy < sh; yy++) {
		for (xx = 0; xx < sw; xx++) {
			u32 rb = 0, g = 0;

			for (i = 0; i < 4; i++) {	/* four of the 16 */
				int px = x + xx * FROST + 1 + (i & 1) * 2;
				int py = y + yy * FROST + 1 + (i >> 1) * 2;
				u32 c;

				px = px < 0 ? 0 : px >= width ? width - 1 : px;
				py = py < 0 ? 0 : py >= height ? height - 1
							       : py;
				c = back[(u32)py * width + px];
				rb += c >> 2 & 0x3f003f;
				g += c >> 2 & 0x003f00;
			}
			s[yy * sw + xx] = (rb & 0xff00ff) | (g & 0xff00);
		}
	}
	for (k = 0; k < 3; k++) {
		for (yy = 0; yy < sh; yy++)
			smear(s + yy * sw, sw, 1, reach, line);
		for (xx = 0; xx < sw; xx++)
			smear(s + xx, sh, sw, reach, line);
	}

	for (yy = y0; yy < y1; yy++) {
		int v = (yy - y) * 2 - (FROST - 1), sy = v < 0 ? 0 : v >> 3;
		u32 fy = v < 0 ? 0 : (u32)(v & 7);
		const u32 *a = s + sy * sw;
		const u32 *b = sy + 1 < sh ? a + sw : a;
		int round = yy < y + r || yy >= y + h - r;

		for (xx = 0; xx < sw; xx++)
			line[xx] = over(part(a[xx], b[xx], fy), tint,
					full(alpha));
		for (xx = x0; xx < x1; xx++) {
			int u = (xx - x) * 2 - (FROST - 1);
			int sx = u < 0 ? 0 : u >> 3;
			u32 c = part(line[sx], line[sx + 1 < sw ? sx + 1 : sx],
				     u < 0 ? 0 : (u32)(u & 7));

			if (round && (xx < x + r || xx >= x + w - r))
				blend(xx, yy, c, (u8)rr_cover(xx, yy, x, y, w,
							      h, r));
			else
				back[(u32)yy * width + xx] = c;
		}
	}
	kfree(s);
}

static inline int luma(u32 c)
{
	return (int)(((c >> 16 & 255) * 77 + (c >> 8 & 255) * 150 +
		      (c & 255) * 29) >> 8);
}

/* The other sort of glass: glass.c does all of it. */
int fb_glass(int lx, int ly, int lw, int lh, int lr, const struct glass *g)
{
	if (!ready || cpu_light())
		return 0;
	glass_paint(back, width, &clip, P(lx), P(ly), PS(lx, lw), PS(ly, lh),
		    P(lr), g);
	return 1;
}

/* How bright what is painted there is, 0 to 255, and how much that varies:
 * for choosing what to write on it with. */
int fb_bright(int lx, int ly, int lw, int lh, int *busy)
{
	int x = P(lx), y = P(ly), x1 = x + PS(lx, lw), y1 = y + PS(ly, lh);
	int xx, yy, mean;
	u32 n = 0, sum = 0, off = 0;

	*busy = 0;
	if (x < 0) x = 0;
	if (y < 0) y = 0;
	if (x1 > width) x1 = width;
	if (y1 > height) y1 = height;
	if (!ready || x >= x1 || y >= y1)
		return 0;
	for (yy = y; yy < y1; yy += 2)
		for (xx = x; xx < x1; xx += 2, n++)
			sum += luma(back[yy * width + xx]);
	mean = (int)(sum / n);
	for (yy = y; yy < y1; yy += 2)
		for (xx = x; xx < x1; xx += 2) {
			int d = luma(back[yy * width + xx]) - mean;

			off += (u32)(d < 0 ? -d : d);
		}
	*busy = (int)(off / n);
	return mean;
}

void fb_round_frame_aa(int lx, int ly, int lw, int lh, int lr, u32 color,
		       u8 alpha, int lt)
{
	int x = P(lx), y = P(ly), w = PS(lx, lw), h = PS(ly, lh);
	int r = P(lr), t = PT(lt);
	int yy, xx, x0, y0, x1, y1;

	if (lw <= 0 || lh <= 0 || lt <= 0)
		return;
	visible(x, y, w, h, &x0, &y0, &x1, &y1);
	for (yy = y0; yy < y1; yy++) {
		/* How far in from the sides this row can have any line. */
		int in = yy < y + t || yy >= y + h - t ? w
		       : yy < y + r || yy >= y + h - r ? (r > t ? r : t) : t;

		for (xx = x0; xx < x1; xx++) {
			int outer, inner, c;

			if (xx >= x + in && xx < x + w - in) {
				xx = x + w - in - 1;
				continue;
			}
			outer = rr_cover(xx, yy, x, y, w, h, r);
			inner = rr_cover(xx, yy, x + t, y + t,
					 w - t * 2, h - t * 2,
					 r > t ? r - t : 0);
			c = outer - inner;

			if (c > 0)
				blend(xx, yy, color, (u8)(c * alpha / 255));
		}
	}
}

/* ------------------------------------------------------------------ *
 * Bottom corners
 *
 * A window's body is a rounded shape, but the application then fills
 * footers and sidebars right into its corners and squares them off. So
 * the pixels behind the two bottom corners are kept before the window is
 * drawn and blended back afterwards, by however much of each the rounded
 * shape does not cover.
 * ------------------------------------------------------------------ */
#define CORNER_MAX (20 * 2)		/* largest radius, largest scale */

static u32 corner_px[2][CORNER_MAX][CORNER_MAX];

static void corners(int lx, int ly, int lw, int lh, int lr, int restore)
{
	int x = P(lx), y = P(ly), w = PS(lx, lw), h = PS(ly, lh), r = P(lr);
	int side, row, col;

	if (r > CORNER_MAX)
		r = CORNER_MAX;
	if (!ready || w < r * 2 || h < r * 2)
		return;
	for (side = 0; side < 2; side++) {
		for (row = 0; row < r; row++) {
			for (col = 0; col < r; col++) {
				int px = side ? x + w - r + col : x + col;
				int py = y + h - r + row;
				u32 *keep = &corner_px[side][row][col];

				if (px < 0 || py < 0 || px >= width ||
				    py >= height)
					continue;
				if (!restore)
					*keep = back[(u32)py * width + px];
				else
					blend(px, py, *keep, (u8)(255 -
					      rr_cover(px, py, x, y, w, h, r)));
			}
		}
	}
}

void fb_corners_save(int x, int y, int w, int h, int r)
{
	corners(x, y, w, h, r, 0);
}

void fb_corners_restore(int x, int y, int w, int h, int r)
{
	corners(x, y, w, h, r, 1);
}

/* The soft shadow under a panel, falling away with the square of the
 * distance from it.
 *
 * Only the ring that will show is painted. The panel is about to cover
 * the middle, all but its corners, so there is nothing to gain by
 * darkening a million pixels underneath it. */
void fb_shadow(int lx, int ly, int lw, int lh, int lr, int lspread, int dy)
{
	int x = P(lx), y = P(ly), w = PS(lx, lw), h = PS(ly, lh);
	int r = P(lr), s = P(lspread), off = P(dy);
	int peak = 56 + lspread * 2;
	int xx, yy, x0, y0, x1, y1;
	static u16 left[256];		/* of what is there, by distance */

	if (s < 1 || s > 255 || !ready)
		return;
	if (r * 2 > w) r = w / 2;
	if (r * 2 > h) r = h / 2;
	for (xx = 0; xx <= s; xx++)
		left[xx] = (u16)(256 - full((u32)(peak * (s - xx) / s *
						  (s - xx) / s)));

	visible(x - s, y - s + off, w + s * 2, h + s * 2, &x0, &y0, &x1, &y1);
	for (yy = y0; yy < y1; yy++) {
		int hide0 = 0, hide1 = 0, ey = 0;
		u32 *row = back + yy * width;

		if (yy >= y + r && yy < y + h - r) {
			hide0 = x;
			hide1 = x + w;
		} else if (yy >= y && yy < y + h) {
			hide0 = x + r;
			hide1 = x + w - r;
		}
		if (yy < y + off + r)
			ey = y + off + r - yy;
		else if (yy >= y + off + h - r)
			ey = yy - (y + off + h - r) + 1;

		for (xx = x0; xx < x1; xx++) {
			int ex = 0, d;

			if (xx >= hide0 && xx < hide1) {
				xx = hide1 - 1;
				continue;
			}
			if (xx < x + r)
				ex = x + r - xx;
			else if (xx >= x + w - r)
				ex = xx - (x + w - r) + 1;

			/* Nor in the round of the corners: glass would
			 * show it. */
			if (ex && yy >= y && yy < y + h) {
				d = yy < y + r ? y + r - yy
					       : yy - (y + h - r) + 1;
				if (ex * ex + d * d <= (r - 1) * (r - 1))
					continue;
			}

			d = (ex && ey ? isqrt(ex * ex + ey * ey) : ex + ey) - r;
			if (d >= s)
				continue;
			d = left[d < 0 ? 0 : d];
			row[xx] = ((row[xx] & 0xff00ff) * (u32)d >> 8
				   & 0xff00ff) |
				  ((row[xx] & 0x00ff00) * (u32)d >> 8
				   & 0x00ff00);
		}
	}
}

/* A picture the size of the display, ready to use. */
void fb_backdrop(const u32 *src)
{
	int yy;

	for (yy = clip.y; yy < clip.y + clip.h; yy++)
		copy32(back + yy * width + clip.x,
		       src + yy * width + clip.x, (u32)clip.w);
}

/* A picture the size of the display, a byte a pixel, coloured by `lut`. */
void fb_indexed(const u8 *src, const u32 *lut)
{
	int xx, yy;

	for (yy = clip.y; yy < clip.y + clip.h; yy++) {
		const u8 *s = src + (u32)yy * width;
		u32 *d = back + (u32)yy * width;

		for (xx = clip.x; xx < clip.x + clip.w; xx++)
			d[xx] = lut[s[xx]];
	}
}

/* Anti-aliased thick line, with round ends. Coverage comes from the
 * distance to the segment, so diagonals and clock hands come out smooth
 * rather than stair-stepped.
 *
 * Everything is in 1/256 of a physical pixel, endpoints and thickness
 * included: a layout coordinate means the middle of that layout pixel,
 * which at 150% is not the middle of any physical one, and rounding it to
 * one is what makes a thin line look like a string of beads. */
static int hypot256(int x, int y)
{
	/* Only ever asked about points near the line, so this fits. */
	return isqrt(x * x + y * y);
}

void fb_line(int lx0, int ly0, int lx1, int ly1, int lthick, u32 color,
	     u8 alpha)
{
	int x0 = (2 * lx0 + 1) * sc2 * 64 - 128;
	int y0 = (2 * ly0 + 1) * sc2 * 64 - 128;
	int x1 = (2 * lx1 + 1) * sc2 * 64 - 128;
	int y1 = (2 * ly1 + 1) * sc2 * 64 - 128;
	int half = (lthick < 1 ? 1 : lthick) * sc2 * 64;
	int reach = half + 256;			/* past this, no coverage */
	int dx = x1 - x0, dy = y1 - y0;
	int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
	int len, ux = 0, uy = 0;		/* direction, in 1/2048 */
	int px, py, vx0, vy0, vx1, vy1;
	int minx = ((x0 < x1 ? x0 : x1) - reach) >> 8;
	int miny = ((y0 < y1 ? y0 : y1) - reach) >> 8;
	int maxx = ((x0 > x1 ? x0 : x1) + reach) >> 8;
	int maxy = ((y0 > y1 ? y0 : y1) + reach) >> 8;

	/* The squares of a long line do not fit at full precision, and a
	 * long line does not need it. */
	if (adx < 32768 && ady < 32768)
		len = hypot256(dx, dy);
	else
		len = hypot256(dx / 16, dy / 16) * 16;
	if (len) {
		ux = len < 65536 ? dx * 2048 / len : dx / 16 * 2048 / (len / 16);
		uy = len < 65536 ? dy * 2048 / len : dy / 16 * 2048 / (len / 16);
	}

	visible(minx, miny, maxx - minx + 1, maxy - miny + 1,
		&vx0, &vy0, &vx1, &vy1);
	for (py = vy0; py < vy1; py++) {
		for (px = vx0; px < vx1; px++) {
			int rx = px * 256 - x0, ry = py * 256 - y0;
			int perp = (rx * uy - ry * ux) / 2048;
			int along, cov;

			if (perp < 0)
				perp = -perp;
			if (len && perp > reach)
				continue;
			along = (rx * ux + ry * uy) / 2048;
			if (along < -reach || along > len + reach)
				continue;
			if (!len || along < 0) {
				if (rx > reach * 2 || rx < -reach * 2 ||
				    ry > reach * 2 || ry < -reach * 2)
					continue;
				perp = hypot256(rx, ry);
			} else if (along > len) {
				perp = hypot256(px * 256 - x1, py * 256 - y1);
			}

			cov = half + 128 - perp;
			if (cov <= 0)
				continue;
			if (cov > 256)
				cov = 256;
			blend(px, py, color, (u8)(cov * alpha / 256));
		}
	}
}

void fb_circle(int cx, int cy, int r, u32 color, u8 alpha)
{
	fb_round_rect_aa(cx - r, cy - r, r * 2, r * 2, r, color, alpha);
}

/* ================================================================== *
 * Anti-aliased text
 * ================================================================== */
/* Everything that measures uses the 100% metrics, whatever the scale, so
 * a line of text takes the same share of a window at any of them. Only
 * fb_text_fa() ever looks at the larger atlases, for the ink. */
#define LAYOUT fonts[0]

int fb_font_line(int f)   { return LAYOUT[f].line; }
int fb_font_ascent(int f) { return LAYOUT[f].ascent; }

static const struct glyph *glyph_of(const struct font *fn, char c)
{
	int idx = (u8)c - 32;

	if (idx < 0 || idx > (126 - 32))
		idx = '?' - 32;
	return &fn->glyphs[idx];
}

int fb_char_wf(char c, int f)
{
	return glyph_of(&LAYOUT[f], c)->advance;
}

int fb_text_wf(const char *s, int f)
{
	const struct font *fn = &LAYOUT[f];
	int w = 0;

	for (; *s; s++)
		w += glyph_of(fn, *s)->advance;
	return w;
}

void fb_text_fa(int x, int y, const char *s, int f, u32 color, u8 alpha)
{
	const struct font *fn = &fonts[sc2 - 2][f];
	int py = P(y), x0 = P(x), pen = 0;
	int want = 0, have = 0;
	const char *c;

	if (!ready || py >= clip.y + clip.h || P(y + LAYOUT[f].line + 4) <= clip.y)
		return;

	/* The line has to be as wide as the layout thinks it is, but the
	 * 100% advances are whole pixels and carrying their rounding up to
	 * a larger size closes up the word spaces. So letters are spaced
	 * by the larger atlas's own advances, and the few pixels of
	 * difference are spread along the line. */
	for (c = s; *c; c++) {
		want += glyph_of(&LAYOUT[f], *c)->advance;
		have += glyph_of(fn, *c)->advance;
	}
	want = want * sc2 / 2;
	if (!have)
		return;

	for (; *s; s++) {
		const struct glyph *g = glyph_of(fn, *s);
		const u8 *src = fn->bits + g->off;
		int px = x0 + pen * want / have + g->left;
		int gy = py + g->top, row, col, x0c, y0c, x1c, y1c;

		visible(px, gy, g->w, g->h, &x0c, &y0c, &x1c, &y1c);
		for (row = y0c; row < y1c; row++) {
			const u8 *in = src + (row - gy) * g->w - px;
			u32 *d = back + row * width;

			for (col = x0c; col < x1c; col++) {
				u32 cov = in[col];

				if (!cov)
					continue;
				if (alpha != 255)
					cov = cov * alpha / 255;
				d[col] = cov == 255 ? color :
					 over(d[col], color, full(cov));
			}
		}
		pen += g->advance;
	}
}

/* The same `by` times as big. Between the pixels of a letter the edge is
 * where half of one is covered, so it comes out sharp, not blurred. */
void fb_text_big(int x, int y, const char *s, int f, int by, u32 color)
{
	const struct font *fn = &fonts[sc2 - 2][f];
	int px = P(x), py = P(y);

	for (; ready && *s; s++) {
		const struct glyph *g = glyph_of(fn, *s);
		const u8 *in = fn->bits + g->off;
		int gx = px + (g->left - 1) * by, gy = py + (g->top - 1) * by;
		int row, col, x0, y0, x1, y1;

		visible(gx, gy, (g->w + 2) * by, (g->h + 2) * by, &x0, &y0,
			&x1, &y1);
		for (row = y0; row < y1; row++)
			for (col = x0; col < x1; col++) {
				/* in halves of a new pixel, from its middle */
				int u = (col - gx) * 2 + 1 - by;
				int v = (row - gy) * 2 + 1 - by;
				int d = by * 2, a = u < 0 ? -1 : u / d;
				int b = v < 0 ? -1 : v / d, i, sum = 0;
				u32 *to = back + row * width + col;

				u -= a * d;
				v -= b * d;
				for (i = 0; i < 4; i++) {
					int c = a + (i & 1) - 1;
					int e = b + (i >> 1) - 1;

					if (c < 0 || e < 0 || c >= g->w ||
					    e >= g->h)
						continue;
					sum += in[e * g->w + c] *
					       (i & 1 ? u : d - u) *
					       (i >> 1 ? v : d - v);
				}
				sum = (sum / (d * d) - 128) * by + 128;
				if (sum > 0)
					*to = over(*to, color, full((u32)
						   (sum > 255 ? 255 : sum)));
			}
		px += g->advance * by;
	}
}

void fb_text_f(int x, int y, const char *s, int f, u32 color)
{
	fb_text_fa(x, y, s, f, color, 255);
}
