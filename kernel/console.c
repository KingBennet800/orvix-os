/* Orvix OS - console output routing
 *
 * kprintf() does not care where characters end up. Early on they go to the
 * VGA text console or the framebuffer console; once the desktop is running,
 * the terminal window installs itself as the console while a command runs.
 */
#include "include/orvix.h"

static const struct console_ops *ops;

void console_set(const struct console_ops *o) { ops = o; }
const struct console_ops *console_get(void)   { return ops; }

void console_putc(char c)
{
	if (ops && ops->putc)
		ops->putc(c);
	else
		serial_putc(c);		/* before any console exists */
}

void console_puts(const char *s)
{
	while (*s)
		console_putc(*s++);
}

void console_clear(void)
{
	if (ops && ops->clear)
		ops->clear();
}

void console_set_color(u8 fg, u8 bg)
{
	if (ops && ops->set_color)
		ops->set_color(fg, bg);
}

u8 console_get_color(void)
{
	return (ops && ops->get_color) ? ops->get_color() : 0x07;
}

void console_restore_color(u8 attr)
{
	console_set_color((u8)(attr & 0x0f), (u8)((attr >> 4) & 0x0f));
}

/* A fault or panic has to reach the screen even when the desktop owns it
 * and the terminal window is the current console: fall back to drawing
 * straight on the framebuffer, which needs no event loop to show up. */
void console_panic_mode(void)
{
	static int entered;

	/* A fault reports itself and then calls panic(), and both come
	 * through here. The second time must not clear the screen, or it
	 * wipes the registers that were just printed. */
	if (entered)
		return;
	entered = 1;
	if (fb_ready()) {
		console_set(&console_fb);
		fbcon_set_color(VGA_WHITE, VGA_RED);
		fbcon_clear();
	} else {
		console_set(&console_vga);
	}
}

/* The two consoles that exist before the desktop starts. */
const struct console_ops console_vga = {
	vga_putc, vga_clear, vga_set_color, vga_get_color
};

const struct console_ops console_fb = {
	fbcon_putc, fbcon_clear, fbcon_set_color, fbcon_get_color
};
