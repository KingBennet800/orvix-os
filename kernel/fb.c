/* Orvix OS - linear framebuffer
 *
 * Everything is drawn into a 32-bit xRGB back buffer and flushed to the
 * hardware scanout in one go, so the desktop never shows a half-drawn frame.
 * The back buffer is always xRGB8888 regardless of the mode the BIOS gave
 * us; fb_flush() repacks on the way out, and takes a memcpy fast path when
 * the hardware layout already matches.
 */
#include "include/orvix.h"

static u32 *back;
static u8  *lfb;
static int  width, height;
static u32  pitch;		/* hardware bytes per scanline */
static int  bpp;
static int  rpos, gpos, bpos, rsz, gsz, bsz;
static int  direct;

/* What the compositor has actually pushed, for `bench` and the Monitor,
 * and whether the mapping it pushes through is write-combining. */
static u32  flush_count;
static u64  flush_pixels;
static int  wc_enabled;		/* hardware layout == back buffer layout */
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

int fb_ready(void)  { return ready; }
int fb_width(void)  { return width; }
int fb_height(void) { return height; }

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

void fb_bounds_set(int x, int y, int w, int h)
{
	rect_clamp(&bounds, x, y, w, h);
	clip = bounds;
}

void fb_bounds_reset(void)
{
	rect_clamp(&bounds, 0, 0, width, height);
	clip = bounds;
}

void fb_clip_set(int x, int y, int w, int h)
{
	int x2 = x + w, y2 = y + h;

	/* Intersect with the frame's bounds. */
	if (x < bounds.x) x = bounds.x;
	if (y < bounds.y) y = bounds.y;
	if (x2 > bounds.x + bounds.w) x2 = bounds.x + bounds.w;
	if (y2 > bounds.y + bounds.h) y2 = bounds.y + bounds.h;
	rect_clamp(&clip, x, y, x2 - x, y2 - y);
}

void fb_clip_reset(void) { clip = bounds; }
void fb_clip_get(struct rect *r) { *r = clip; }

/* ------------------------------------------------------------------ *
 * Primitives
 * ------------------------------------------------------------------ */
void fb_pixel(int x, int y, u32 c)
{
	if (!ready)
		return;
	if (x < clip.x || y < clip.y || x >= clip.x + clip.w ||
	    y >= clip.y + clip.h)
		return;
	back[(u32)y * width + x] = c;
}

/* Drop a ready-made 32-bit image on the screen.
 *
 * Doom hands over a whole 640x400 frame in exactly the layout the back
 * buffer uses, so the inner loop is a row copy rather than anything
 * cleverer. `stride` is the source's pitch in pixels, which lets a
 * clipped blit start part-way into a row. */
void fb_blit32(int x, int y, int w, int h, const u32 *src, int stride)
{
	int sx = 0, sy = 0, yy;

	if (!ready || !src)
		return;
	if (x < clip.x)          { sx = clip.x - x; w -= sx; x = clip.x; }
	if (y < clip.y)          { sy = clip.y - y; h -= sy; y = clip.y; }
	if (x + w > clip.x + clip.w) w = clip.x + clip.w - x;
	if (y + h > clip.y + clip.h) h = clip.y + clip.h - y;
	if (w <= 0 || h <= 0)
		return;

	for (yy = 0; yy < h; yy++)
		memcpy(back + (u32)(y + yy) * width + x,
		       src + (u32)(sy + yy) * stride + sx,
		       (size_t)w * 4);
}

void fb_fill(int x, int y, int w, int h, u32 c)
{
	int yy, xx;

	if (!ready)
		return;
	if (x < clip.x)          { w -= clip.x - x; x = clip.x; }
	if (y < clip.y)          { h -= clip.y - y; y = clip.y; }
	if (x + w > clip.x + clip.w) w = clip.x + clip.w - x;
	if (y + h > clip.y + clip.h) h = clip.y + clip.h - y;
	if (w <= 0 || h <= 0)
		return;

	for (yy = y; yy < y + h; yy++) {
		u32 *row = back + (u32)yy * width;

		for (xx = x; xx < x + w; xx++)
			row[xx] = c;
	}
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

/* The classic 50% checkerboard, used for the desktop and for dimmed UI. */
void fb_dither(int x, int y, int w, int h, u32 a, u32 b)
{
	int yy, xx;

	if (!ready)
		return;
	if (x < clip.x)          { w -= clip.x - x; x = clip.x; }
	if (y < clip.y)          { h -= clip.y - y; y = clip.y; }
	if (x + w > clip.x + clip.w) w = clip.x + clip.w - x;
	if (y + h > clip.y + clip.h) h = clip.y + clip.h - y;
	if (w <= 0 || h <= 0)
		return;

	for (yy = y; yy < y + h; yy++) {
		u32 *row = back + (u32)yy * width;

		for (xx = x; xx < x + w; xx++)
			row[xx] = ((xx ^ yy) & 1) ? b : a;
	}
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

static int isqrt(int v)
{
	int r = 0;

	while ((r + 1) * (r + 1) <= v)
		r++;
	return r;
}

/* Rounded rectangle, the shape classic Mac buttons and dialogs use.
 * Pass outline < 0 for a fill with no border. */
void fb_round_rect(int x, int y, int w, int h, int r, u32 fill, long outline)
{
	int row;

	if (w <= 0 || h <= 0)
		return;
	if (r * 2 > w) r = w / 2;
	if (r * 2 > h) r = h / 2;

	for (row = 0; row < h; row++) {
		int dy = 0, inset = 0;

		if (row < r)
			dy = r - 1 - row;
		else if (row >= h - r)
			dy = row - (h - r);
		if (dy)
			inset = r - isqrt(r * r - dy * dy);
		fb_fill(x + inset, y + row, w - inset * 2, 1,
			outline >= 0 ? (u32)outline : fill);
	}
	if (outline < 0)
		return;

	/* paint the interior one pixel in, leaving a hairline border */
	for (row = 1; row < h - 1; row++) {
		int dy = 0, inset = 0;
		int rr = r - 1;

		if (rr < 0) rr = 0;
		if (row - 1 < rr)
			dy = rr - 1 - (row - 1);
		else if (row - 1 >= (h - 2) - rr)
			dy = (row - 1) - ((h - 2) - rr);
		if (dy && rr)
			inset = rr - isqrt(rr * rr - dy * dy);
		fb_fill(x + 1 + inset, y + row, w - 2 - inset * 2, 1, fill);
	}
}

/* 1-bit image with a 1-bit mask, both packed MSB-first per row. */
void fb_mask(int x, int y, int w, int h, const u8 *bits,
	     const u8 *mask, u32 fg, u32 bg)
{
	int row, col;
	int stride = (w + 7) / 8;

	for (row = 0; row < h; row++) {
		for (col = 0; col < w; col++) {
			int byte = row * stride + col / 8;
			int bit  = 0x80 >> (col & 7);

			if (mask && !(mask[byte] & bit))
				continue;
			fb_pixel(x + col, y + row,
				 (bits[byte] & bit) ? fg : bg);
		}
	}
}

/* Raw rectangle copy in and out of the back buffer, used to stash the
 * pixels under the mouse pointer. Ignores the clip rectangle. */
void fb_save_rect(int x, int y, int w, int h, u32 *buf)
{
	int row, col;

	if (!ready)
		return;
	for (row = 0; row < h; row++) {
		for (col = 0; col < w; col++) {
			int px = x + col, py = y + row;

			buf[row * w + col] =
				(px >= 0 && py >= 0 && px < width && py < height)
				? back[(u32)py * width + px] : 0;
		}
	}
}

void fb_restore_rect(int x, int y, int w, int h, const u32 *buf)
{
	int row, col;

	if (!ready)
		return;
	for (row = 0; row < h; row++) {
		for (col = 0; col < w; col++) {
			int px = x + col, py = y + row;

			if (px >= 0 && py >= 0 && px < width && py < height)
				back[(u32)py * width + px] = buf[row * w + col];
		}
	}
}

/* Shift the whole back buffer up by dy pixels and fill the exposed band.
 * Ignores the clip rectangle on purpose: this moves the entire surface. */
void fb_scroll(int dy, u32 fill)
{
	u32 y, x;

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

void fb_flush_rect(int x, int y, int w, int h)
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
		fb_flush_rect(0, 0, width, height);
}

/* Snapshot and restore the whole surface. The desktop renders its
 * wallpaper once with the normal primitives, keeps a copy, and blits it
 * back at the start of every recompose -- far cheaper than regenerating
 * a gradient with radial highlights 60 times a second. */
void fb_capture_full(u32 *dst)
{
	if (ready)
		memcpy(dst, back, (u32)width * (u32)height * 4);
}

void fb_blit_full(const u32 *src)
{
	if (ready)
		memcpy(back, src, (u32)width * (u32)height * 4);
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

	direct = (bpp == 32 && rpos == 16 && gpos == 8 && bpos == 0 &&
		  rsz == 8 && gsz == 8 && bsz == 8);

	/* Ask for write-combining before the first pixel is drawn. */
	wc_enabled = paging_write_combine(bi->fb_addr,
					  bi->fb_pitch * (u32)bi->fb_height);

	bytes  = (u32)width * (u32)height * 4;
	frames = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;
	back   = palloc_contig(frames);
	if (!back)
		return 0;

	ready = 1;
	fb_bounds_reset();
	fb_fill(0, 0, width, height, rgb(0, 0, 0));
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
void fb_blend(int x, int y, u32 color, u8 alpha)
{
	u32 *p, dst;
	u32 sr, sg, sb, dr, dg, db, ia;

	if (!ready || !alpha)
		return;
	if (x < clip.x || y < clip.y || x >= clip.x + clip.w ||
	    y >= clip.y + clip.h)
		return;

	p = &back[(u32)y * width + x];
	if (alpha == 255) {
		*p = color;
		return;
	}
	dst = *p;
	ia = 255u - alpha;

	sr = (color >> 16) & 0xff; sg = (color >> 8) & 0xff; sb = color & 0xff;
	dr = (dst >> 16) & 0xff;   dg = (dst >> 8) & 0xff;   db = dst & 0xff;

	dr = (sr * alpha + dr * ia) / 255;
	dg = (sg * alpha + dg * ia) / 255;
	db = (sb * alpha + db * ia) / 255;

	*p = (dr << 16) | (dg << 8) | db;
}

void fb_fill_alpha(int x, int y, int w, int h, u32 color, u8 alpha)
{
	int yy, xx;

	if (alpha == 255) {
		fb_fill(x, y, w, h, color);
		return;
	}
	for (yy = y; yy < y + h; yy++)
		for (xx = x; xx < x + w; xx++)
			fb_blend(xx, yy, color, alpha);
}

static u32 lerp_rgb(u32 a, u32 b, int num, int den)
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
	int row;

	for (row = 0; row < h; row++)
		fb_fill(x, y + row, w, 1, lerp_rgb(top, bottom, row, h - 1));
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

void fb_round_rect_aa(int x, int y, int w, int h, int r, u32 color, u8 alpha)
{
	int yy, xx;

	if (w <= 0 || h <= 0)
		return;
	if (r * 2 > w) r = w / 2;
	if (r * 2 > h) r = h / 2;
	if (r < 1) {
		fb_fill_alpha(x, y, w, h, color, alpha);
		return;
	}

	for (yy = y; yy < y + h; yy++) {
		for (xx = x; xx < x + w; xx++) {
			int c = rr_cover(xx, yy, x, y, w, h, r);

			if (c)
				fb_blend(xx, yy, color,
					 (u8)(c * alpha / 255));
		}
	}
}

void fb_round_frame_aa(int x, int y, int w, int h, int r, u32 color,
		       u8 alpha, int t)
{
	int yy, xx;

	if (w <= 0 || h <= 0 || t <= 0)
		return;
	for (yy = y; yy < y + h; yy++) {
		for (xx = x; xx < x + w; xx++) {
			int outer = rr_cover(xx, yy, x, y, w, h, r);
			int inner = rr_cover(xx, yy, x + t, y + t,
					     w - t * 2, h - t * 2,
					     r > t ? r - t : 0);
			int c = outer - inner;

			if (c > 0)
				fb_blend(xx, yy, color, (u8)(c * alpha / 255));
		}
	}
}

/* A soft drop shadow, approximated by stacking translucent rounded rects
 * of increasing size. Cheaper than a real blur and visually close enough
 * at these radii. */
void fb_shadow(int x, int y, int w, int h, int r, int spread, int dy)
{
	int i;

	for (i = spread; i >= 1; i--)
		fb_round_rect_aa(x - i, y - i + dy, w + i * 2, h + i * 2,
				 r + i, 0x000000, (u8)(10 + (spread - i)));
}

/* Anti-aliased thick line. Coverage comes from the distance to the
 * segment, so diagonals and clock hands come out smooth rather than
 * stair-stepped. Distances are kept in 1/256 pixel units. */
void fb_line(int x0, int y0, int x1, int y1, int thick, u32 color, u8 alpha)
{
	int dx = x1 - x0, dy = y1 - y0;
	int len2 = dx * dx + dy * dy;
	int pad = thick + 2;
	int minx = (x0 < x1 ? x0 : x1) - pad;
	int maxx = (x0 > x1 ? x0 : x1) + pad;
	int miny = (y0 < y1 ? y0 : y1) - pad;
	int maxy = (y0 > y1 ? y0 : y1) + pad;
	int half = thick * 128;			/* half width, 1/256 px */
	int px, py;

	if (thick < 1)
		thick = 1;

	for (py = miny; py <= maxy; py++) {
		for (px = minx; px <= maxx; px++) {
			int t, cx, cy, ex, ey, d2, dist, cov;

			if (len2) {
				t = ((px - x0) * dx + (py - y0) * dy) * 256 /
				    len2;
				if (t < 0) t = 0;
				if (t > 256) t = 256;
			} else {
				t = 0;
			}
			cx = x0 + dx * t / 256;
			cy = y0 + dy * t / 256;
			ex = px - cx;
			ey = py - cy;
			d2 = ex * ex + ey * ey;
			if (d2 > (pad + 1) * (pad + 1))
				continue;

			dist = isqrt(d2 * 65536);	/* 1/256 px */
			cov = half + 128 - dist;
			if (cov <= 0)
				continue;
			if (cov > 256)
				cov = 256;
			fb_blend(px, py, color,
				 (u8)(cov * alpha / 256));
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
int fb_font_line(int f)   { return fonts[f].line; }
int fb_font_ascent(int f) { return fonts[f].ascent; }

static const struct glyph *glyph_of(const struct font *fn, char c)
{
	int idx = (u8)c - 32;

	if (idx < 0 || idx > (126 - 32))
		idx = '?' - 32;
	return &fn->glyphs[idx];
}

int fb_char_wf(char c, int f)
{
	return glyph_of(&fonts[f], c)->advance;
}

int fb_text_wf(const char *s, int f)
{
	const struct font *fn = &fonts[f];
	int w = 0;

	for (; *s; s++)
		w += glyph_of(fn, *s)->advance;
	return w;
}

void fb_text_fa(int x, int y, const char *s, int f, u32 color, u8 alpha)
{
	const struct font *fn = &fonts[f];

	for (; *s; s++) {
		const struct glyph *g = glyph_of(fn, *s);
		const u8 *src = fn->bits + g->off;
		int row, col;

		for (row = 0; row < g->h; row++) {
			for (col = 0; col < g->w; col++) {
				u8 cov = src[row * g->w + col];

				if (cov)
					fb_blend(x + g->left + col,
						 y + g->top + row, color,
						 (u8)(cov * alpha / 255));
			}
		}
		x += g->advance;
	}
}

void fb_text_f(int x, int y, const char *s, int f, u32 color)
{
	fb_text_fa(x, y, s, f, color, 255);
}
