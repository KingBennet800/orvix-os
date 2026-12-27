/* Orvix OS - kernel-wide declarations */
#ifndef _ORVIX_H
#define _ORVIX_H

typedef unsigned char      u8;
typedef signed char        s8;
typedef unsigned short     u16;
typedef signed short       s16;
typedef unsigned int       u32;
typedef signed int         s32;
typedef unsigned long long u64;
typedef signed long long   s64;
typedef u32                size_t;

#define NULL ((void *)0)
#define ORVIX_VERSION "2.6.0"
#define ORVIX_CODENAME "Flint"
/* What the Updates window of the version before says about this one: 95
 * letters at most. */
#define ORVIX_NEWS "It keeps files on a USB stick, plays MP3, locks, and has four desktops, notices and a battery"

/* ------------------------------------------------------------------ *
 * Boot handoff
 * ------------------------------------------------------------------ */
#define BOOTINFO_MAGIC 0x5856524f	/* "ORVX" */

/* Filled in by stage2; offsets are mirrored by the BI_* defines there. */
struct boot_info {
	u32 magic;		/*  0 */
	u32 mmap_count;		/*  4 */
	u32 mmap_addr;		/*  8 */
	u32 kernel_sectors;	/* 12 */
	u32 boot_drive;		/* 16 */
	u32 fb_addr;		/* 20  0 => no framebuffer, use text mode */
	u32 fb_pitch;		/* 24  bytes per scanline */
	u16 fb_width;		/* 28 */
	u16 fb_height;		/* 30 */
	u8  fb_bpp;		/* 32 */
	u8  fb_rpos, fb_rsz;	/* 33 */
	u8  fb_gpos, fb_gsz;	/* 35 */
	u8  fb_bpos, fb_bsz;	/* 37 */
	u8  pad;		/* 39 */
	u32 font_addr;		/* 40  8x16 VGA ROM font, 4096 bytes */
	u32 loader;		/* 44  BOOT_BIOS or BOOT_UEFI */
	u32 acpi;		/* 48  where UEFI has its tables, or 0 */
	u32 unused;		/* 52 */
	/* Where on the disk the kernel was, or 0 if that was in a file, and
	 * whether this start is a trial (update.c). */
	u32 slot_lba;		/* 56 */
	u32 trial;		/* 60 */
	/* Which disk that was: how long it is, if the BIOS said, or which
	 * kind, if UEFI did. */
	u32 disk_sectors;	/* 64 */
	u32 disk_kind;		/* 68 */
} __attribute__((packed));

enum { DISK_UNKNOWN, DISK_USB, DISK_OTHER };

enum { BOOT_BIOS = 0, BOOT_UEFI = 1 };

struct e820_entry {
	u64 base;
	u64 length;
	u32 type;
	u32 attr;
} __attribute__((packed));

#define E820_USABLE 1

/* ------------------------------------------------------------------ *
 * Port I/O
 * ------------------------------------------------------------------ */
static inline void outb(u16 port, u8 v)
{
	__asm__ volatile("outb %0, %1" :: "a"(v), "Nd"(port));
}
static inline u8 inb(u16 port)
{
	u8 v;
	__asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port));
	return v;
}
static inline void outw(u16 port, u16 v)
{
	__asm__ volatile("outw %0, %1" :: "a"(v), "Nd"(port));
}
static inline u16 inw(u16 port)
{
	u16 v;
	__asm__ volatile("inw %1, %0" : "=a"(v) : "Nd"(port));
	return v;
}
static inline void outl(u16 port, u32 v)
{
	__asm__ volatile("outl %0, %1" :: "a"(v), "Nd"(port));
}
static inline u32 inl(u16 port)
{
	u32 v;
	__asm__ volatile("inl %1, %0" : "=a"(v) : "Nd"(port));
	return v;
}
static inline u64 rdmsr(u32 msr)
{
	u32 lo, hi;

	__asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
	return ((u64)hi << 32) | lo;
}
static inline void wrmsr(u32 msr, u64 v)
{
	__asm__ volatile("wrmsr" :: "c"(msr), "a"((u32)v),
			 "d"((u32)(v >> 32)));
}
static inline void io_wait(void) { outb(0x80, 0); }
static inline void cli(void) { __asm__ volatile("cli"); }
static inline void sti(void) { __asm__ volatile("sti"); }
static inline void hlt(void) { __asm__ volatile("hlt"); }

/* ------------------------------------------------------------------ *
 * string.c
 * ------------------------------------------------------------------ */
void  *memset(void *d, int c, size_t n);
void  *memcpy(void *d, const void *s, size_t n);
void  *memmove(void *d, const void *s, size_t n);
void   fill32(u32 *d, u32 v, u32 n);
void   copy32(u32 *d, const u32 *s, u32 n);	/* must not overlap */
int    memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int    strcmp(const char *a, const char *b);
int    strncmp(const char *a, const char *b, size_t n);
int    strcasecmp(const char *a, const char *b);
char  *strcpy(char *d, const char *s);
char  *strncpy(char *d, const char *s, size_t n);	/* the C one */
char  *strzcpy(char *d, const char *s, size_t n);	/* always terminates */
char  *strchr(const char *s, int c);
const char *strstr_ci(const char *hay, const char *needle);
int    atoi(const char *s);
u32    strtoul16(const char *s);

/* ------------------------------------------------------------------ *
 * vga.c - 80x25 text console
 * ------------------------------------------------------------------ */
enum {
	VGA_BLACK = 0, VGA_BLUE, VGA_GREEN, VGA_CYAN, VGA_RED, VGA_MAGENTA,
	VGA_BROWN, VGA_LGREY, VGA_DGREY, VGA_LBLUE, VGA_LGREEN, VGA_LCYAN,
	VGA_LRED, VGA_LMAGENTA, VGA_YELLOW, VGA_WHITE
};

void vga_init(void);
void vga_clear(void);
void vga_putc(char c);
void vga_puts(const char *s);
void vga_set_color(u8 fg, u8 bg);
u8   vga_get_color(void);
void vga_restore_color(u8 c);
void vga_move(int row, int col);
int  vga_row(void);
int  vga_col(void);
void vga_backspace(void);
void vga_fill_row(int row, u8 color);
void vga_mirror(int on);	/* mute/unmute the COM1 echo */

/* ------------------------------------------------------------------ *
 * serial.c - COM1 debug channel
 * ------------------------------------------------------------------ */
void serial_init(void);
void serial_putc(char c);
void serial_puts(const char *s);

/* ------------------------------------------------------------------ *
 * printf.c
 * ------------------------------------------------------------------ */
int  vsnprintf(char *buf, size_t size, const char *fmt, __builtin_va_list ap);
int  snprintf(char *buf, size_t size, const char *fmt, ...);
void kprintf(const char *fmt, ...);
void kputs(const char *s);
__attribute__((noreturn)) void panic(const char *fmt, ...);

/* ------------------------------------------------------------------ *
 * gdt.c / idt.c
 * ------------------------------------------------------------------ */
void gdt_init(void);
void gdt_stack(u32 top);	/* where to be when ring 3 is interrupted */
#define SEL_CODE   0x08
#define SEL_DATA   0x10
#define SEL_UCODE  0x1b
#define SEL_UDATA  0x23
#define SEL_DOUBLE 0x30
void gdt_double_fault(void);
__attribute__((noreturn)) void double_fault_report(u32 eip, u32 esp);
void guard_init(void);		/* guard.c */
void idt_init(void);

struct regs {
	u32 ds;
	u32 edi, esi, ebp, esp_unused, ebx, edx, ecx, eax;
	u32 int_no, err_code;
	u32 eip, cs, eflags, useresp, ss;
};

typedef void (*irq_handler_t)(struct regs *);
void irq_install(int irq, irq_handler_t h);
void irq_uninstall(int irq);

/* ------------------------------------------------------------------ *
 * timer.c
 * ------------------------------------------------------------------ */
#define TIMER_HZ 100
void timer_init(void);
u64  timer_ticks(void);
u32  timer_ms(void);
void sleep_ms(u32 ms);

/* ------------------------------------------------------------------ *
 * keyboard.c
 * ------------------------------------------------------------------ */
#define KEY_UP     0x100
#define KEY_DOWN   0x101
#define KEY_LEFT   0x102
#define KEY_RIGHT  0x103
#define KEY_HOME   0x104
#define KEY_END    0x105
#define KEY_DELETE 0x106
#define KEY_PGUP   0x107
#define KEY_PGDN   0x108
#define KEY_CAD    0x109		/* Ctrl-Alt-Del */
/* Only from kbd_press(): the same numbers as in sdk/orvix.h. */
#define KEY_INSERT  0x109
#define KEY_P_SHIFT 0x110
#define KEY_P_CTRL  0x111
#define KEY_P_ALT   0x112
#define KEY_F1      0x121		/* and so on to KEY_F1 + 11 */

/* A flag, not a key: ORed onto an ordinary character when Alt was held.
 * Alt-anything belongs to the desktop, so the shell can claim it before
 * the focused window sees a keystroke, and no application can swallow
 * the key that closes it. Above every KEY_* above so the two never
 * collide. */
#define KEY_ALT    0x200
#define KEY_CTRL   0x800	/* with KEY_ALT; see kbd_ctrled() */
#define KEY_SHIFT  0x400	/* on the cursor keys; see kbd_shifted() */

void keyboard_init(void);
void sys_restart(void);		/* save, then restart; may ask instead */
void sys_shutdown(void);	/* the same, then stop */
int  kbd_getkey(void);		/* blocking, returns ASCII or KEY_* */
void kbd_raw_inject(u8 scancode);	/* set-1 code, 0x80 bit = release */
int  kbd_press(int *down);		/* a key, going down or up */
int  kbd_alt_held(void);	/* for Alt as a mouse modifier */
int  kbd_shift_held(void);	/* and Shift, to select as far as here */
int  kbd_ctrl_held(void);	/* and Ctrl, for one more */
int  kbd_poll(void);		/* non-blocking, 0 if nothing ready */
int  kbd_shifted(void);	/* Shift was down for the last kbd_poll() key */
int  kbd_ctrled(void);	/* and Ctrl, for one with Alt */
int  kbd_caps(void);		/* caps lock currently engaged */
void kbd_logo(int down);	/* the Windows or Command key */
void kbd_logo_off(void);	/* another key came with it */
void kbd_inject(int key);	/* a key from a non-PS/2 keyboard */

/* ------------------------------------------------------------------ *
 * mouse.c - PS/2 mouse on IRQ12
 * ------------------------------------------------------------------ */
#define MOUSE_LEFT   0x01
#define MOUSE_RIGHT  0x02
#define MOUSE_MIDDLE 0x04

void mouse_init(int screen_w, int screen_h);
int  mouse_present(void);
int  mouse_has_wheel(void);
int  mouse_x(void);
int  mouse_y(void);
u8   mouse_buttons(void);
u32  mouse_seq(void);
int  mouse_poll(int *x, int *y, u8 *btn);
int  mouse_take_wheel(void);
void mouse_warp(int x, int y);
void mouse_bounds(int w, int h);	/* the screen changed size */
void mouse_inject(int dx, int dy, u8 buttons, int wheel);
/* The same from something that knows where it is: 0 to 65535 each way. */
void mouse_place(int x, int y, u8 buttons, int wheel);

/* ------------------------------------------------------------------ *
 * xhci.c - USB on every machine built since about 2012
 * ------------------------------------------------------------------ */
int         xhci_init(void);
int         xhci_present(void);
int         xhci_ports(void);
int         xhci_device_count(void);
const char *xhci_status(void);
void        xhci_poll(void);		/* drain the event ring */
int         xhci_enumerate(void);	/* find and set up devices */
const char *xhci_device_name(int i);
u32         xhci_device_reports(int i);
u32         xhci_device_errors(int i);
int         xhci_keyboards(void);
int         xhci_ports_connected(void);
int         xhci_mice(void);
const char *xhci_port_report(int port);		/* NULL if nothing there */
int         xhci_controller_id(u16 *vendor, u16 *device, int *routed);

/* ------------------------------------------------------------------ *
 * mem.c
 * ------------------------------------------------------------------ */
#define PAGE_SIZE 4096

void   mem_init(struct boot_info *bi);
void  *palloc(void);			/* one 4 KiB physical page */
void   pfree(void *p);
void  *kmalloc(size_t n);
void  *kcalloc(size_t n, size_t sz);
void   kfree(void *p);
u32    mem_total_kb(void);
u32    mem_used_kb(void);
u32    mem_free_kb(void);
u32    mem_limit(void);		/* one past the highest usable byte */
u32    heap_used(void);
u32    heap_total(void);
void   mem_dump_map(void);
int    mem_is_ours(u64 at, u32 n);	/* RAM that is not the firmware's */
void   pfree_contig(void *p, u32 frames);
void  *palloc_contig(u32 frames);	/* contiguous physical run */
void  *big_alloc(u32 bytes);	/* the same, for whoever counts in bytes */
void   big_free(void *p, u32 bytes);	/* as many as were asked for */

/* ------------------------------------------------------------------ *
 * cpu.c
 * ------------------------------------------------------------------ */
void        cpu_detect(void);
const char *cpu_vendor(void);
const char *cpu_brand(void);
void        cpu_print_features(void);
int         cpu_has_pse(void);
int         cpu_has_pat(void);
int         cpu_has_msr(void);
int         cpu_has_tsc(void);
int         cpu_has_rdrand(void);
int         cpu_has_nx(void);		/* and PAE, which it needs */
int         cpu_has_smep(void);
int         cpu_has_umip(void);
int         cpu_is_qemu(void);		/* UTM is QEMU too */
void        cpu_measure(void);		/* interrupts on; takes 30 ms */
u32         cpu_speed(void);		/* million instructions a second */
int         cpu_light(void);		/* slow: spare it the trimmings */
__attribute__((noreturn)) void cpu_reboot(void);
__attribute__((noreturn)) void cpu_halt(void);

/* ------------------------------------------------------------------ *
 * paging.c
 * ------------------------------------------------------------------ */
void paging_init(struct boot_info *bi);
int  paging_map_mmio(u32 phys, u32 size);	/* after CR0.PG, for BARs */
int  paging_write_combine(u32 phys, u32 size);	/* WC for the framebuffer */
u32  paging_mapped(void);
int  paging_pse(void);
int  paging_nx(void);				/* data cannot be run */
u32  paging_page_mb(void);			/* 0: 4 KiB */
/* What may be done with the pages from `from` up to `to`. 0: no memory. */
enum { PG_KERNEL, PG_CODE, PG_CONST, PG_NONE,
       PG_APP_CODE, PG_APP_CONST, PG_APP_DATA };
int  paging_set(u32 from, u32 to, int kind);
int  paging_is_mapped(u32 addr);

/* ------------------------------------------------------------------ *
 * rtc.c
 * ------------------------------------------------------------------ */
struct rtc_time {
	u8 sec, min, hour, day, month;
	u16 year;
};
void rtc_read(struct rtc_time *t);
int  rtc_second(void);		/* raw; -1 if it is changing */

/* ------------------------------------------------------------------ *
 * ramfs.c - the files, in memory
 *
 * A name is a whole path, "Pictures/cat.png", with no slash in front.
 * ------------------------------------------------------------------ */
#define FS_MAX_FILES 2048		/* folders count */
#define FS_NAME_MAX  112		/* with the 0 at the end */
#define FS_PATH_MAX  98			/* what a new one may be */
#define FS_TRASH     "Trash"

struct fs_file {
	char  name[FS_NAME_MAX];
	char  from[FS_NAME_MAX];	/* where it was, for what is in Trash */
	char *data;
	u32   size;
	u32   cap;
	int   used;
	u32   id;			/* no two ever have the same */
	int   dir;			/* a folder; there is no data */
	u32   stamp;			/* saved when: vol_unpack(), or 0 */
	/* vol.c: is what is on the disk still right, and where is it */
	int   saved;
	u16   start, next_start;
};

void             ramfs_init(void);
struct fs_file  *fs_find(const char *path);	/* never a folder */
struct fs_file  *fs_create(const char *path);	/* and the folders it is in */
int              fs_write(const char *path, const char *data, u32 len);
int              fs_append(const char *path, const char *data, u32 len);
int              fs_delete(const char *path);	/* for good */
int              fs_rename(const char *from, const char *to);
int              fs_full(void);		/* no room on the list for another */
int              fs_count(void);		/* files and folders */
struct fs_file  *fs_at(int i);
void             fs_clear(void);
int              fs_mkdir(const char *path);
int              fs_is_dir(const char *path);
int              fs_exists(const char *path);
int              fs_in(const char *path, const char *dir);
int              fs_under(const char *path, const char *dir);
int              fs_in_trash(const char *path);
int              fs_is_system(const char *path);
const char      *fs_base(const char *path);
char            *fs_parent(const char *path, char *out);
int              fs_path(const char *dir, const char *path, char *out);
void             fs_free_name(char *path);	/* in FS_NAME_MAX bytes */
int              fs_trash(const char *path);
int              fs_restore(const char *path, char *to);
void             fs_empty_trash(void);
int              fs_trash_count(void);
void             fs_from(const char *path, const char *from);
int              fs_follow(char *path, const char *from, const char *to);
extern void    (*fs_moved)(const char *from, const char *to);
void             fs_home(void);
int              fs_before(const struct fs_file *a, const struct fs_file *b);

/* ------------------------------------------------------------------ *
 * console.c - routes kprintf output to whichever console is live
 * ------------------------------------------------------------------ */
struct console_ops {
	void (*putc)(char c);
	void (*clear)(void);
	void (*set_color)(u8 fg, u8 bg);
	u8   (*get_color)(void);
};

void console_set(const struct console_ops *o);
const struct console_ops *console_get(void);
void console_putc(char c);
void console_puts(const char *s);
void console_clear(void);
void console_set_color(u8 fg, u8 bg);
u8   console_get_color(void);
void console_restore_color(u8 attr);
void console_panic_mode(void);

extern const struct console_ops console_vga;
extern const struct console_ops console_fb;

/* ------------------------------------------------------------------ *
 * fb.c - linear framebuffer
 * ------------------------------------------------------------------ */
#define GLYPH_W 8
#define GLYPH_H 16

/* Colours are 0x00RRGGBB throughout, which is also the back buffer's
 * own layout, so a fill is a store and nothing has to be packed. */
#define RGB(r, g, b) (((u32)(r) << 16) | ((u32)(g) << 8) | (u32)(b))

struct rect { int x, y, w, h; };

int  fb_init(struct boot_info *bi);
int  fb_ready(void);
int  fb_wc(void);		/* framebuffer is write-combining */
u32  fb_flush_count(void);	/* regions pushed to the display */
u64  fb_flush_pixels(void);
int  fb_width(void);		/* in layout pixels: see fb_set_scale() */
int  fb_height(void);
int  fb_phys_width(void);	/* what the display really has */
int  fb_phys_height(void);
int  fb_set_scale(int percent);	/* 0 picks one; 1 if it changed */
int  fb_scale(void);		/* the percentage in effect */

static inline u32 rgb(u8 r, u8 g, u8 b)
{
	return ((u32)r << 16) | ((u32)g << 8) | b;
}

/* ---- Generated font atlases (kernel/fonts.c) ----
 *
 * Glyphs are 8-bit coverage maps rendered at build time, so text is drawn
 * by alpha blending rather than by setting bits. `left` and `top` are the
 * glyph's offset from the pen position, where the pen sits at the top-left
 * of the line box.
 */
struct glyph {
	u32 off;
	u16 w, h;
	s16 left, top;
	u16 advance;
};

struct font {
	const u8 *bits;
	const struct glyph *glyphs;
	u16 line;			/* line height    */
	u16 ascent;
	u16 size;
	u32 nbits;
};

/* The larger scales are kept squeezed until one of them is wanted. */
struct font_pack {
	const u8 *z;
	u32 n, size;
};

enum { FONT_UI, FONT_UI_BOLD, FONT_TITLE, FONT_MONO,
       FONT_DISPLAY,			/* digits and : . - only */
       FONT_CLOCK,			/* and these without . and - */
       FONT_COUNT };
enum { FONT_SCALES = 3 };		/* 100%, 150%, 200% */
extern struct font fonts[FONT_SCALES][FONT_COUNT];
extern const struct font_pack font_packs[FONT_SCALES];

/* 1-bit 8x16 cells in VGA ROM font layout, for when the firmware
 * provides no ROM font of its own (which is always, under UEFI). */
extern const u8 rom8x16[4096];

/* Anti-aliased text. y is the top of the line box. */
void fb_text_f(int x, int y, const char *s, int font, u32 color);
void fb_text_big(int x, int y, const char *s, int f, int by, u32 color);
void fb_text_fa(int x, int y, const char *s, int font, u32 color, u8 alpha);
int  fb_text_wf(const char *s, int font);
int  fb_font_line(int font);
int  fb_font_ascent(int font);
int  fb_char_wf(char c, int font);

/* Compositing helpers */
void fb_fill_alpha(int x, int y, int w, int h, u32 color, u8 alpha);
void fb_gradient_v(int x, int y, int w, int h, u32 top, u32 bottom);
void fb_round_rect_aa(int x, int y, int w, int h, int r, u32 color, u8 alpha);
void fb_round_frame_aa(int x, int y, int w, int h, int r, u32 color,
		       u8 alpha, int thickness);
void fb_shadow(int x, int y, int w, int h, int r, int spread, int dy);
void fb_backdrop(const u32 *src);			/* likewise, in colour */
void fb_indexed(const u8 *src, const u32 *lut);	/* the whole display */
void fb_circle(int cx, int cy, int r, u32 color, u8 alpha);
void fb_line(int x0, int y0, int x1, int y1, int thick, u32 color, u8 alpha);

void fb_bounds_set(int x, int y, int w, int h);	/* repaint region */
void fb_bounds_reset(void);
void fb_clip_set(int x, int y, int w, int h);
void fb_clip_reset(void);

void fb_pixel(int x, int y, u32 c);
void fb_fill(int x, int y, int w, int h, u32 c);
/* Centre an image in a box at the largest whole-number size that fits. */
/* sw x sh numbers of colours in `pal`, stretched to w x h exactly. */
void fb_blit_screen(int x, int y, int w, int h, const u8 *src, const u32 *pal,
		    int sw, int sh);
void fb_blit_fit(int x, int y, int w, int h, const u32 *src, int sw, int sh,
		 u32 border);
/* alpha << 24 | rgb with the alpha multiplied in; any size to any size */
void fb_image(int x, int y, int w, int h, const u32 *src, int sw, int sh);
void fb_read(int x, int y, int w, int h, u32 *dst);	/* physical pixels */
void fb_frame(int x, int y, int w, int h, u32 c);	/* 1px outline */
void fb_hline(int x, int y, int w, u32 c);
void fb_vline(int x, int y, int h, u32 c);
void fb_char(int x, int y, char ch, u32 fg, long bg, int bold);
void fb_text(int x, int y, const char *s, u32 fg, long bg, int bold);
int  fb_text_w(const char *s, int bold);
/* Round off the bottom corners of something already drawn, by putting
 * back what was behind them: save before drawing, restore after. */
void fb_corners_save(int x, int y, int w, int h, int r);
void fb_corners_restore(int x, int y, int w, int h, int r);
/* The buffer needs room for the largest scale: FB_SCALED(w) by (h). */
#define FB_SCALED(n) ((n) * 2)
void fb_save_rect(int x, int y, int w, int h, u32 *buf);
void fb_restore_rect(int x, int y, int w, int h, const u32 *buf);
void fb_scroll(int dy, u32 fill);
u32  rgb_mix(u32 a, u32 b, int n, int d);	/* n/d of the way to b */
void fb_round_gradient(int x, int y, int w, int h, int r, u32 top, u32 bottom);
void fb_frost(int x, int y, int w, int h, int r, u32 tint, u8 alpha);
struct glass;
int  fb_glass(int x, int y, int w, int h, int r, const struct glass *g);
int  fb_bright(int x, int y, int w, int h, int *busy);
					/* glass.h; 0: too slow for it */
void fb_flush(void);
void fb_flush_rect(int x, int y, int w, int h);

/* ------------------------------------------------------------------ *
 * fbcon.c - a plain text console drawn on the framebuffer
 * ------------------------------------------------------------------ */
void fbcon_init(void);
void fbcon_putc(char c);
void fbcon_clear(void);
void fbcon_set_color(u8 fg, u8 bg);
u8   fbcon_get_color(void);

/* ------------------------------------------------------------------ *
 * settings.c - live configuration
 *
 * Every knob is a typed entry in one table: id, key, label, range and
 * default. Nothing is cached anywhere, so a change takes effect on the
 * next repaint without any reload step.
 * ------------------------------------------------------------------ */
enum {					/* setting ids */
	S_NEW_LOOK, S_GLASS, S_THEME, S_ACCENT, S_WALL, S_SCALE, S_RADIUS, S_GAP, S_RAIL_SIDE, S_RAIL_W,
	S_DENSITY, S_SHADOWS, S_FOCUS_RULE, S_RULERS,
	S_CLOCK24, S_SECONDS, S_CAPS,
	S_DEF_WIDTH, S_FOCUS_FOLLOW, S_DBLCLICK, S_WHEEL, S_PTR_SPEED,
	S_SOLO, S_OPEN_SIDE, S_SERIAL, S_SPEED, S_UPDATE,
	S_VOLUME, S_SOUNDS, S_LOCK, S_QUIET,
	S_COUNT
};

enum { ST_BOOL, ST_INT, ST_ENUM };		/* setting types     */
enum { SC_LOOK, SC_LAYOUT, SC_BEHAVIOUR, SC_SYSTEM, SC_SAFE, SC_COUNT };

void        settings_init(void);
void        settings_theme_defaults(void);	/* palette, before any file */
int         cfg(int id);
void        cfg_set(int id, int v);
void        cfg_theme_sample(int theme, u32 out[4]);
void        cfg_bump(int id, int dir);		/* step a value */
int         cfg_find(const char *key);
const char *cfg_key(int id);
const char *cfg_label(int id);
const char *cfg_help(int id);
int         cfg_type(int id);
int         cfg_cat(int id);
int         cfg_min(int id);
int         cfg_max(int id);
int         cfg_default(int id);
int         cfg_nchoices(int id);
const char *cfg_choice(int id, int i);
const char *cfg_value_text(int id, char *buf, int n);
const char *cfg_cat_name(int c);
u32         cfg_accent(int i);		/* what an accent looks like */
void        cfg_reset_all(void);
int         cfg_write_file(void);

/* ------------------------------------------------------------------ *
 * App registry - packages switch applications on and off
 * ------------------------------------------------------------------ */
enum {
	APP_NONE = 0,
	APP_NOTEPAD,
	APP_PUZZLE,
	APP_CLOCK,
	APP_PAINT,
	APP_MONITOR,
	APP_CALENDAR,
	APP_SHEET,
	APP_SNAKE,
	APP_TONES,
	APP_COUNT
};

void        apps_register(int app);
void        apps_unregister(int app);
int         apps_available(int app);
const char *apps_title(int app);
void        apps_launch(int app);

/* ------------------------------------------------------------------ *
 * pkg.c - local package manager
 * ------------------------------------------------------------------ */
enum {
	PKG_OK = 0,
	PKG_ALREADY,
	PKG_NOTINST,
	PKG_ENOENT,
	PKG_EDEP,
	PKG_EDEPTH,
	PKG_ENOSPC,
	PKG_EREQUIRED,
	PKG_ESSENTIAL,
	PKG_EBAD
};

void        pkg_init(void);
int         pkg_count(void);
int         pkg_find(const char *name);
int         pkg_is_installed(int i);
const char *pkg_name(int i);
const char *pkg_version(int i);
const char *pkg_summary(int i);
const char *pkg_category(int i);
u32         pkg_size(int i);
int         pkg_app(int i);
void        pkg_deps_of(int i, const char **out, int *n);
void        pkg_files_of(int i, const char **out, int *n);
u32         pkg_installed_bytes(void);
int         pkg_installed_count(void);
int         pkg_install(const char *name, void (*say)(const char *, ...));
int         pkg_remove(const char *name, const char **blocker);
int         pkg_write_state(void);
int         pkg_restored(void);
const char *pkg_strerror(int code);

/* ------------------------------------------------------------------ *
 * pci.c - configuration space, mechanism 1
 * ------------------------------------------------------------------ */
struct pci_dev {
	u8  bus, dev, fn;
	u16 vendor, device;
	u8  class, subclass, prog_if, revision;
	u8  header, irq;
	u32 bar[6];
	u32 bar_size[6];
	u8  bar_is_io[6];
	u8  bar_is_64[6];
};

u32             pci_read32(u8 bus, u8 dev, u8 fn, u8 off);
u16             pci_read16(u8 bus, u8 dev, u8 fn, u8 off);
u8              pci_read8(u8 bus, u8 dev, u8 fn, u8 off);
void            pci_write32(u8 bus, u8 dev, u8 fn, u8 off, u32 v);
void            pci_write16(u8 bus, u8 dev, u8 fn, u8 off, u16 v);
void            pci_init(void);
int             pci_count(void);
struct pci_dev *pci_at(int i);
struct pci_dev *pci_find_class(u8 class, u8 subclass, int prog_if, int from);
void            pci_enable(struct pci_dev *d);
u32             pci_alloc_mmio(u32 size);
u32             pci_rebase_bar(struct pci_dev *d, int bar, u32 size);
const char     *pci_class_name(u8 class, u8 subclass, u8 prog_if);
const char     *pci_vendor_name(u16 vendor);

/* ------------------------------------------------------------------ *
 * ata.c - polled PIO disk driver
 * ------------------------------------------------------------------ */
int         ata_init(void);
int         ata_present(void);
u32         ata_sectors(void);
const char *ata_model(void);
u32         ata_reads(void);
u32         ata_writes(void);
u32         ata_errors(void);
int         ata_read(u32 lba, u32 count, void *buf);
int         ata_write(u32 lba, u32 count, const void *buf);

/* ------------------------------------------------------------------ *
 * usbdisk.c - USB sticks, by way of whichever controller has them
 * ------------------------------------------------------------------ */
#define USB_HALTED (-2)			/* it said no; see unhalt */

struct usb_host {
	int  (*control)(void *dev, u8 type, u8 req, u16 value, u16 index,
			void *data, int len);		/* below 0: no */
	/* As many bytes as went, USB_HALTED, or -1. */
	int  (*bulk)(void *dev, int in, void *buf, u32 len, u32 ms);
	/* After the device was told: both count from the start again. */
	void (*unhalt)(void *dev, int in);
	int  (*gone)(void *dev);	/* no longer plugged in */
};

struct usb_bulk {			/* the two pipes of a stick */
	u8  iface, in, out;
	u8  in_burst, out_burst;
	u16 in_max, out_max;
};

int         usbdisk_find(const u8 *config, int len, struct usb_bulk *b);
int         usbdisk_attach(const struct usb_host *h, void *dev,
			   const struct usb_bulk *b);
void        usbdisk_detach(void *dev);
int         usbdisk_count(void);
int         usbdisk_pick(u32 sectors);
int         usbdisk_here(void);
int         usbdisk_locked(void);	/* it cannot be written */
u32         usbdisk_sectors(void);
u32         usbdisk_reads(void);
u32         usbdisk_writes(void);
u32         usbdisk_errors(void);
const char *usbdisk_model(void);
int         usbdisk_read(u32 lba, u32 count, void *buf);
int         usbdisk_write(u32 lba, u32 count, const void *buf);
int         usbdisk_flush(void);

/* ------------------------------------------------------------------ *
 * disk.c - the disk Orvix was started from, whichever that is
 * ------------------------------------------------------------------ */
int         disk_init(void);
int         disk_has_mark(const u8 *sector0);
int         disk_usb(void);
int         disk_present(void);
int         disk_lost(void);		/* pulled out */
int         disk_again(void);		/* 1 if it is back */
u32         disk_sectors(void);
const char *disk_model(void);
u32         disk_reads(void);
u32         disk_writes(void);
u32         disk_errors(void);
int         disk_read(u32 lba, u32 count, void *buf);
int         disk_write(u32 lba, u32 count, const void *buf);
int         disk_flush(void);		/* wait until it is all there */

/* ------------------------------------------------------------------ *
 * vol.c - the persistent Orvix Volume on the boot disk
 * ------------------------------------------------------------------ */
extern int   first_run;			/* that was the first time here */
int         vol_mount(void);		/* 0 restored, 1 formatted, -1 no */
int         vol_format(const char *label);
int         vol_load(void);		/* disk -> memory, returns files */
int         vol_sync(void);		/* memory -> disk, returns files */
int         vol_flush(void);		/* now, if anything is unsaved */
int         vol_tick(void);		/* flush after a lull; 1 if wrote */
void        vol_touch(void);		/* something changed */
int         vol_dirty(void);
u32         vol_changes(void);		/* goes up with every change */
int         vol_mounted(void);
int         vol_away(void);		/* the stick it is on is out */
int         vol_disk_is_ours(void);
u32         vol_blocks(void);
u32         vol_blocks_used(void);
u32         vol_block_size(void);
u32         vol_base_lba(void);
u32         vol_total_kb(void);
u32         vol_used_kb(void);
u32         vol_syncs(void);
u32         vol_mounts(void);
u32         vol_stamp(void);
int         vol_max_files(void);
int         vol_version(void);		/* of the layout on the disk */
void        vol_hold(int on);		/* an update is on trial */
int         vol_waits(void);		/* unsaved because of that */
const char *vol_label(void);
const char *vol_status(void);
void        vol_unpack(u32 stamp, int *y, int *mo, int *d, int *h, int *mi);

/* ------------------------------------------------------------------ *
 * speaker.c - the PC speaker, through PIT channel 2
 * ------------------------------------------------------------------ */
void beep_on(u32 hz);
void beep_off(void);
void beep(u32 hz, u32 ms);
int  beep_sounding(void);

/* ------------------------------------------------------------------ *
 * ehci.c - USB 2.0, for machines built before xHCI
 * ------------------------------------------------------------------ */
int         ehci_init(void);
int         ehci_present(void);
int         ehci_ports(void);
int         ehci_enumerate(void);
void        ehci_poll(void);
int         ehci_device_count(void);
const char *ehci_device_name(int i);
u32         ehci_device_reports(int i);
const char *ehci_status(void);
const char *ehci_port_report(int port);
int         ehci_keyboards(void);
int         ehci_mice(void);
int         ehci_ports_connected(void);
int         ehci_controller_id(u16 *vendor, u16 *device);
void        ehci_dump(void);

/* ------------------------------------------------------------------ *
 * usbhid.c - the HID boot protocol, shared by every controller driver
 * ------------------------------------------------------------------ */
int         usbhid_report(int slot, int proto, const u8 *buf, int len);
/* For a device with no boot protocol: its report descriptor. What it is,
 * as usbhid_report() would say, or 0 for nothing Orvix has a use for. */
#define HID_TABLET 3
int         usbhid_describe(int slot, const u8 *desc, int len);
void        usbhid_forget(int slot);	/* it has been pulled out */

/* uhci.c - USB 1.1 */
int         uhci_init(void);			/* and find the devices */
int         uhci_present(void);
void        uhci_poll(void);
int         uhci_device_count(void);
int         uhci_unusable(void);		/* there, but no use */
const char *uhci_status(void);
const char *uhci_device_name(int i);
u32         uhci_device_reports(int i);
int         uhci_keyboards(void);
int         uhci_mice(void);
void        usb_poll(void);	/* drain whichever controller is here */

/* ------------------------------------------------------------------ *
 * shell.c
 * ------------------------------------------------------------------ */
void gui_run(void);
void gui_invalidate(void);	/* request a full repaint (also in gui.h) */
/* ------------------------------------------------------------------ *
 * splash.c - the loading screen
 * ------------------------------------------------------------------ */
void splash_begin(void);
void splash_step(const char *what);
void splash_done(void);
void splash_abandon(void);
int  splash_active(void);

void shell_run(void);
void shell_execute(char *line);
void shell_remember(const char *line);		/* run one command line */
void shell_list_commands(void);

/* Line editing shared by the text console and the desktop terminal, so
 * Tab, the history keys and the kill keys behave the same in both. */
enum { SH_COMP_NONE = 0, SH_COMP_DONE, SH_COMP_LIST };

int         shell_complete(char *buf, int cap, int *len, int *pos);
int         shell_candidate_count(void);
const char *shell_candidate(int i);
int         shell_history_count(void);
const char *shell_history(int i);
int         shell_word_back(const char *buf, int pos);
const char *shell_cwd(void);		/* the folder it is in */
void        shell_set_cwd(const char *path);
void draw_banner(void);

extern struct boot_info *g_boot;

#endif /* _ORVIX_H */
