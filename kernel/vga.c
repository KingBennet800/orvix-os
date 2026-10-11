/* Orvix OS - VGA text-mode console, 80x25, with hardware cursor */
#include "include/orvix.h"

#define VGA_MEM   ((volatile u16 *)0xB8000)
#define COLS      80
#define ROWS      25
#define CRTC_IDX  0x3d4
#define CRTC_DATA 0x3d5

static int row, col;
static u8  color = (VGA_BLACK << 4) | VGA_LGREY;
static int mirror = 1;		/* echo everything to COM1 as well */

/* The line editor repaints the whole input line on every keystroke, which
 * would spray partial lines at a serial console. It mutes the mirror while
 * repainting and echoes typed characters itself. */
void vga_mirror(int on) { mirror = on; }

static u16 cell(char c, u8 attr)
{
	return (u16)((u16)attr << 8 | (u8)c);
}

static void cursor_update(void)
{
	u16 pos = (u16)(row * COLS + col);

	outb(CRTC_IDX, 0x0f);
	outb(CRTC_DATA, (u8)(pos & 0xff));
	outb(CRTC_IDX, 0x0e);
	outb(CRTC_DATA, (u8)((pos >> 8) & 0xff));
}

void vga_set_color(u8 fg, u8 bg)
{
	color = (u8)((bg & 0x0f) << 4 | (fg & 0x0f));
}

u8 vga_get_color(void) { return color; }
void vga_restore_color(u8 c) { color = c; }
int vga_row(void) { return row; }
int vga_col(void) { return col; }

void vga_clear(void)
{
	int i;

	for (i = 0; i < COLS * ROWS; i++)
		VGA_MEM[i] = cell(' ', color);
	row = col = 0;
	cursor_update();
}

void vga_fill_row(int r, u8 attr)
{
	int i;

	if (r < 0 || r >= ROWS)
		return;
	for (i = 0; i < COLS; i++)
		VGA_MEM[r * COLS + i] = cell(' ', attr);
}

void vga_move(int r, int c)
{
	if (r < 0) r = 0;
	if (r >= ROWS) r = ROWS - 1;
	if (c < 0) c = 0;
	if (c >= COLS) c = COLS - 1;
	row = r;
	col = c;
	cursor_update();
}

static void scroll(void)
{
	int i;

	if (row < ROWS)
		return;
	for (i = 0; i < (ROWS - 1) * COLS; i++)
		VGA_MEM[i] = VGA_MEM[i + COLS];
	for (i = (ROWS - 1) * COLS; i < ROWS * COLS; i++)
		VGA_MEM[i] = cell(' ', color);
	row = ROWS - 1;
}

void vga_backspace(void)
{
	if (col > 0) {
		col--;
	} else if (row > 0) {
		row--;
		col = COLS - 1;
	} else {
		return;
	}
	VGA_MEM[row * COLS + col] = cell(' ', color);
	cursor_update();
}

void vga_putc(char c)
{
	if (mirror)
		serial_putc(c);

	switch (c) {
	case '\n':
		col = 0;
		row++;
		break;
	case '\r':
		col = 0;
		break;
	case '\b':
		vga_backspace();
		return;
	case '\t':
		col = (col + 8) & ~7;
		if (col >= COLS) { col = 0; row++; }
		break;
	default:
		if ((u8)c < 0x20 && c != 0)
			return;
		VGA_MEM[row * COLS + col] = cell(c, color);
		if (++col >= COLS) { col = 0; row++; }
		break;
	}
	scroll();
	cursor_update();
}

void vga_puts(const char *s)
{
	while (*s)
		vga_putc(*s++);
}

void vga_init(void)
{
	/* Enable the cursor and give it a normal block shape. */
	outb(CRTC_IDX, 0x0a);
	outb(CRTC_DATA, 0x0e);
	outb(CRTC_IDX, 0x0b);
	outb(CRTC_DATA, 0x0f);
	vga_set_color(VGA_LGREY, VGA_BLACK);
	vga_clear();
}
