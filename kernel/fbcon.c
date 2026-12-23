/* Orvix OS - text console drawn on the framebuffer
 *
 * Used for the boot log and for kernel panics once we are in a graphics
 * mode, where the 0xB8000 text buffer is no longer on screen.
 */
#include "include/orvix.h"

/* The sixteen VGA text colours, as RGB. */
static const u32 pal[16] = {
	0x000000, 0x0000aa, 0x00aa00, 0x00aaaa,
	0xaa0000, 0xaa00aa, 0xaa5500, 0xaaaaaa,
	0x555555, 0x5555ff, 0x55ff55, 0x55ffff,
	0xff5555, 0xff55ff, 0xffff55, 0xffffff
};

static int cols, rows, row, col;
static u32 fg = 0xaaaaaa, bg = 0x000000;
static u8  attr = (VGA_BLACK << 4) | VGA_LGREY;

void fbcon_set_color(u8 f, u8 b)
{
	attr = (u8)(((b & 15) << 4) | (f & 15));
	fg = pal[f & 15];
	bg = pal[b & 15];
}

u8 fbcon_get_color(void) { return attr; }

void fbcon_clear(void)
{
	/* Measured again every time, because the display scale may have
	 * changed since the last. A panic comes through here, so it also
	 * takes the frame's limits off: the fault may have been half way
	 * through repainting one small corner of the desktop. */
	fbcon_init();
}

void fbcon_init(void)
{
	cols = fb_width() / GLYPH_W;
	rows = fb_height() / GLYPH_H;
	row = col = 0;
	fb_bounds_reset();
	fb_fill(0, 0, fb_width(), fb_height(), bg);
	fb_flush();
}

static void scroll(void)
{
	if (row < rows)
		return;
	fb_scroll(GLYPH_H, bg);
	row = rows - 1;
	fb_flush();
}

void fbcon_putc(char c)
{
	serial_putc(c);

	if (!fb_ready())
		return;

	switch (c) {
	case '\n':
		col = 0;
		row++;
		break;
	case '\r':
		col = 0;
		break;
	case '\b':
		if (col > 0) {
			col--;
			fb_fill(col * GLYPH_W, row * GLYPH_H,
				GLYPH_W, GLYPH_H, bg);
			fb_flush_rect(col * GLYPH_W, row * GLYPH_H,
				      GLYPH_W, GLYPH_H);
		}
		return;
	case '\t':
		col = (col + 8) & ~7;
		if (col >= cols) { col = 0; row++; }
		break;
	default:
		if ((u8)c < 0x20)
			return;
		fb_char(col * GLYPH_W, row * GLYPH_H, c, fg, (long)bg, 0);
		fb_flush_rect(col * GLYPH_W, row * GLYPH_H, GLYPH_W, GLYPH_H);
		if (++col >= cols) { col = 0; row++; }
		break;
	}
	scroll();
}
