/* Orvix OS - desktop applications
 *
 * Each window owns a small state struct and three callbacks: draw, click
 * and key. The window manager handles chrome, focus, dragging and closing.
 */
#include "gui.h"
#include "picture.h"
#include "pdf.h"
#include "dec.h"

#define T_PAD 14

/* ================================================================== *
 * Terminal
 *
 * The same shell the text console runs, hosted in a window. While a
 * command executes the terminal installs itself as the kernel console, so
 * kprintf() output lands in the cell grid instead of on the framebuffer.
 *
 * Line editing, history and completion are the shell's, not this
 * window's: shell.c exports the parts of its line editor that are not
 * about moving a VGA cursor, so Tab and Up mean the same thing here as
 * they do on the text console.
 * ================================================================== */
#define T_COLS  110			/* widest line kept */
#define T_LINES 240			/* scrollback depth */
#define T_ROWS  22			/* rows a default-size window shows */

struct term {
	char cell[T_LINES][T_COLS];
	int  rows;			/* lines written so far */
	int  cx, cy;			/* the cursor, cy indexes cell[] */
	int  view;			/* lines scrolled back; 0 == live */
	char input[T_COLS];
	int  ilen, ipos;
	int  hidx;			/* position in the shell's history */
	int  busy;
};

static struct term *active_term;	/* the one currently taking output */

/* How much of the grid this window can actually show. Computed rather
 * than fixed, so making the window bigger shows more of the output
 * instead of the same amount with more margin around it. */
static int term_vis_rows(struct window *w)
{
	int n = (w->h - T_PAD) / term_ch();

	if (n < 2) n = 2;
	if (n > T_LINES) n = T_LINES;
	return n;
}

static int term_vis_cols(struct window *w)
{
	int n = (w->w - T_PAD * 2) / term_cw();

	if (n < 8) n = 8;
	if (n > T_COLS) n = T_COLS;
	return n;
}

static void term_newline(struct term *t)
{
	t->cx = 0;
	if (++t->cy >= T_LINES) {
		/* The buffer is full: drop the oldest line. A ring would
		 * save the copy, but at a few hundred lines a second the
		 * copy is free and the indexing stays readable. */
		memmove(&t->cell[0][0], &t->cell[1][0],
			(size_t)(T_LINES - 1) * T_COLS);
		memset(&t->cell[T_LINES - 1][0], ' ', T_COLS);
		t->cy = T_LINES - 1;
	}
	if (t->cy >= t->rows)
		t->rows = t->cy + 1;
	t->view = 0;			/* new output jumps back to live */
}

static void term_emit(struct term *t, char c)
{
	switch (c) {
	case '\n':
		term_newline(t);
		return;
	case '\r':
		t->cx = 0;
		return;
	case '\b':
		if (t->cx > 0)
			t->cell[t->cy][--t->cx] = ' ';
		return;
	case '\t':
		do {
			term_emit(t, ' ');
		} while (t->cx & 7);
		return;
	}
	if ((u8)c < 0x20)
		return;
	if (t->cx >= T_COLS)
		term_newline(t);
	t->cell[t->cy][t->cx++] = c;
}

/* --- console_ops hooks, used only while a command is running --- */
static void term_console_putc(char c)
{
	serial_putc(c);
	if (active_term)
		term_emit(active_term, c);
}

static void term_console_clear(void)
{
	if (!active_term)
		return;
	memset(&active_term->cell[0][0], ' ',
	       (size_t)T_LINES * T_COLS);
	active_term->cx = active_term->cy = 0;
	active_term->rows = 1;
	active_term->view = 0;
}

static void term_console_set_color(u8 fg, u8 bg) { (void)fg; (void)bg; }
static u8   term_console_get_color(void) { return 0x07; }

static const struct console_ops term_ops = {
	term_console_putc, term_console_clear,
	term_console_set_color, term_console_get_color
};

static void term_prompt(struct term *t)
{
	const char *p = "orvix> ";

	while (*p)
		term_emit(t, *p++);
}

int term_cw(void) { return fb_char_wf('M', FONT_MONO); }
int term_ch(void) { return fb_font_line(FONT_MONO); }

static void term_draw(struct window *w)
{
	struct term *t = w->data;
	int cw = term_cw(), chh = term_ch();
	int vis = term_vis_rows(w), cols = term_vis_cols(w);
	int x0 = w->x + T_PAD, y0 = w->y + T_PAD / 2;
	u32 ink = C_DTEXT;
	char one[2] = { 0, 0 };
	int first, r, c, caret_row, prompt;

	/* The window shows a window onto the grid: the last `vis` lines,
	 * less however far the reader has scrolled back. */
	first = t->cy + 1 - vis - t->view;
	if (first < 0)
		first = 0;
	caret_row = t->cy - first;

	for (r = 0; r < vis; r++) {
		int line = first + r;

		if (line < 0 || line >= T_LINES)
			continue;
		/* The prompt in the accent, so that scrolling back through
		 * a screenful it is plain where each command began. */
		prompt = strncmp(t->cell[line], "orvix> ", 7) == 0 ? 6 : 0;
		for (c = 0; c < cols; c++) {
			char ch = t->cell[line][c];

			if (!ch || ch == ' ')
				continue;
			one[0] = ch;
			fb_text_f(x0 + c * cw, y0 + r * chh, one, FONT_MONO,
				  c < prompt ? C_ACCENT_D : ink);
		}
	}

	/* The line being typed and the caret belong to the live view. */
	if (caret_row < 0 || caret_row >= vis)
		goto scrollbar;

	for (c = 0; c < t->ilen; c++) {
		one[0] = t->input[c];
		fb_text_f(x0 + (t->cx + c) * cw, y0 + caret_row * chh, one,
			  FONT_MONO, ink);
	}
	fb_round_rect_aa(x0 + (t->cx + t->ipos) * cw, y0 + caret_row * chh,
			 cw, chh - 2, 1, C_ACCENT, 230);
	if (t->ipos < t->ilen) {
		one[0] = t->input[t->ipos];
		fb_text_f(x0 + (t->cx + t->ipos) * cw, y0 + caret_row * chh,
			  one, FONT_MONO, C_DWIN);
	}

scrollbar:
	/* Only while scrolled back: a bar that is always there on a
	 * terminal that is always at the bottom says nothing. */
	if (t->view > 0) {
		int track = w->h - T_PAD;
		int span  = t->rows > vis ? t->rows : vis;
		int bar   = track * vis / span;
		int pos   = track - bar - track * t->view / span;

		if (bar < 20) bar = 20;
		if (pos < 0)  pos = 0;
		fb_round_rect_aa(w->x + w->w - 7, w->y + T_PAD / 2 + pos,
				 4, bar, 2, C_DTEXT_2, 170);
	}
}

static void term_run(struct window *w)
{
	struct term *t = w->data;
	const struct console_ops *saved = console_get();
	char line[T_COLS + 1];
	int i;

	for (i = 0; i < t->ilen; i++)
		term_emit(t, t->input[i]);
	term_newline(t);

	memcpy(line, t->input, (size_t)t->ilen);
	line[t->ilen] = '\0';
	t->ilen = t->ipos = 0;

	serial_puts("orvix> ");
	serial_puts(line);
	serial_putc('\n');

	if (line[0]) {
		active_term = t;
		console_set(&term_ops);
		t->busy = 1;
		shell_remember(line);
		shell_execute(line);
		t->busy = 0;
		console_set(saved);
		active_term = NULL;
	}
	t->hidx = shell_history_count();
	term_prompt(t);
}

/* Replace the line being edited with a remembered one. */
static void term_recall(struct term *t, const char *s)
{
	strzcpy(t->input, s, sizeof(t->input));
	t->ilen = t->ipos = (int)strlen(t->input);
	if (t->ilen > T_COLS - 10) {
		t->ilen = t->ipos = T_COLS - 10;
		t->input[t->ilen] = '\0';
	}
}

static void term_key(struct window *w, int key)
{
	struct term *t = w->data;
	int cy = t->cy, cx = t->cx, view = t->view, rows = t->rows;

	switch (key) {
	case '\n':
		term_run(w);
		break;
	case '\b':
		if (t->ipos > 0) {
			memmove(t->input + t->ipos - 1, t->input + t->ipos,
				(size_t)(t->ilen - t->ipos));
			t->ipos--;
			t->ilen--;
		}
		break;
	case KEY_DELETE:
		if (t->ipos < t->ilen) {
			memmove(t->input + t->ipos, t->input + t->ipos + 1,
				(size_t)(t->ilen - t->ipos - 1));
			t->ilen--;
		}
		break;
	case 22: {				/* Ctrl-V: one line of it */
		char buf[T_COLS];
		int n = clip_line(buf, T_COLS - 10 - t->ilen);

		if (n <= 0)
			break;
		memmove(t->input + t->ipos + n, t->input + t->ipos,
			(size_t)(t->ilen - t->ipos));
		memcpy(t->input + t->ipos, buf, (size_t)n);
		t->ilen += n;
		t->ipos += n;
		break;
	}
	case KEY_LEFT:
	case 2:					/* Ctrl-B */
		if (t->ipos > 0)
			t->ipos--;
		break;
	case KEY_RIGHT:
	case 6:					/* Ctrl-F */
		if (t->ipos < t->ilen)
			t->ipos++;
		break;
	case KEY_HOME:
	case 1:					/* Ctrl-A */
		t->ipos = 0;
		break;
	case KEY_END:
	case 5:					/* Ctrl-E */
		t->ipos = t->ilen;
		break;

	case KEY_UP:
		if (t->hidx > 0) {
			t->hidx--;
			term_recall(t, shell_history(t->hidx));
		}
		break;
	case KEY_DOWN:
		if (t->hidx < shell_history_count()) {
			t->hidx++;
			if (t->hidx == shell_history_count()) {
				t->input[0] = '\0';
				t->ilen = t->ipos = 0;
			} else {
				term_recall(t, shell_history(t->hidx));
			}
		}
		break;

	case KEY_PGUP:
		t->view += term_vis_rows(w) - 1;
		if (t->view > t->cy)
			t->view = t->cy;
		break;
	case KEY_PGDN:
		t->view -= term_vis_rows(w) - 1;
		if (t->view < 0)
			t->view = 0;
		break;

	case '\t': {
		/* The shell decides what completes; this window only has
		 * to show the alternatives when there is more than one. */
		int n;

		t->input[t->ilen] = '\0';
		n = shell_complete(t->input, (int)sizeof(t->input),
				   &t->ilen, &t->ipos);
		if (n > 1) {
			int i;

			for (i = 0; i < t->ilen; i++)
				term_emit(t, t->input[i]);
			term_newline(t);
			for (i = 0; i < n; i++) {
				const char *c = shell_candidate(i);

				term_emit(t, ' ');
				term_emit(t, ' ');
				while (*c)
					term_emit(t, *c++);
			}
			term_newline(t);
			term_prompt(t);
		}
		break;
	}

	case 23: {				/* Ctrl-W: kill a word */
		int to;

		t->input[t->ilen] = '\0';
		to = shell_word_back(t->input, t->ipos);
		memmove(t->input + to, t->input + t->ipos,
			(size_t)(t->ilen - t->ipos));
		t->ilen -= t->ipos - to;
		t->ipos = to;
		break;
	}
	case 11:				/* Ctrl-K: kill to end */
		t->ilen = t->ipos;
		break;
	case 21:				/* Ctrl-U: kill the line */
		t->ilen = t->ipos = 0;
		break;
	case 3:					/* Ctrl-C: abandon it */
		for (int i = 0; i < t->ilen; i++)
			term_emit(t, t->input[i]);
		term_emit(t, '^');
		term_emit(t, 'C');
		term_newline(t);
		t->ilen = t->ipos = 0;
		term_prompt(t);
		break;
	case 12:				/* Ctrl-L */
		memset(&t->cell[0][0], ' ', (size_t)T_LINES * T_COLS);
		t->cx = t->cy = 0;
		t->rows = 1;
		t->view = 0;
		term_prompt(t);
		break;

	default:
		if (key >= 0x20 && key < 0x7f &&
		    t->ilen < T_COLS - 10 && t->cx + t->ilen < T_COLS - 1) {
			memmove(t->input + t->ipos + 1, t->input + t->ipos,
				(size_t)(t->ilen - t->ipos));
			t->input[t->ipos++] = (char)key;
			t->ilen++;
			t->view = 0;
		}
		break;
	}
	t->input[t->ilen] = '\0';
	/* Typing changes one line of it. */
	if (key != '\n' && key != 12 && cy == t->cy && cx == t->cx &&
	    rows == t->rows && !view && !t->view) {
		int vis = term_vis_rows(w);
		int at = cy + 1 > vis ? vis - 1 : cy;

		gui_damage(w->x, w->y + T_PAD / 2 + at * term_ch(), w->w,
			   term_ch());
	} else {
		gui_damage_body(w);
	}
}

static void term_wheel(struct window *w, int notches)
{
	struct term *t = w->data;

	t->view += notches * cfg(S_WHEEL);
	if (t->view > t->cy)
		t->view = t->cy;
	if (t->view < 0)
		t->view = 0;
	gui_damage_body(w);
}

/* Shared by app_terminal() and app_terminal_command(). */
static struct window *term_new(void)
{
	struct window *w;
	struct term *t;
	static int offset;

	w = win_open("Terminal", 60 + offset, 46 + offset,
		     80 * term_cw() + T_PAD * 2,
		     T_ROWS * term_ch() + T_PAD);
	if (!w)
		return NULL;
	offset = (offset + 22) % 88;

	t = kcalloc(1, sizeof(struct term));
	if (!t) {
		win_close(w);
		return NULL;
	}
	memset(&t->cell[0][0], ' ', (size_t)T_LINES * T_COLS);
	t->rows = 1;
	t->hidx = shell_history_count();
	w->data = t;
	w->dark = 1;
	w->min_w = 40 * term_cw() + T_PAD * 2;
	w->min_h = 8 * term_ch() + T_PAD;
	w->draw = term_draw;
	w->key = term_key;
	w->wheel = term_wheel;
	return w;
}

void app_terminal(void)
{
	struct window *w = term_new();
	struct term *t;
	const char *greet = "Orvix OS " ORVIX_VERSION
			    " - type 'help' for commands";

	if (!w)
		return;
	t = w->data;

	while (*greet)
		term_emit(t, *greet++);
	term_newline(t);
	term_newline(t);
	term_prompt(t);
	win_focus(w);
}

/* Open a terminal and run something in it, unprompted.
 *
 * This exists for the one diagnostic that cannot ask to be run: when USB
 * input is not working, the command that would say why is a command you
 * would have to type on the keyboard that is not working. So the desktop
 * runs it, says in one line why it did, and leaves the output on screen.
 *
 * The window is painted before the command runs, because the command may
 * take a while -- `usb` resets a controller and waits on ports -- and an
 * empty rectangle sitting there looks like a hang. */
void app_terminal_command(const char *why, const char *line)
{
	struct window *w = term_new();
	struct term *t;
	const struct console_ops *saved;
	char buf[T_COLS];

	if (!w)
		return;
	t = w->data;
	win_focus(w);

	if (why) {
		const char *p = why;

		while (*p)
			term_emit(t, *p++);
		term_newline(t);
		term_newline(t);
	}
	{
		const char *p = "orvix> ";

		while (*p)
			term_emit(t, *p++);
		p = line;
		while (*p)
			term_emit(t, *p++);
		term_newline(t);
	}

	gui_invalidate();
	gui_pump();			/* show it before the wait */

	strzcpy(buf, line, sizeof(buf));
	saved = console_get();
	active_term = t;
	console_set(&term_ops);
	t->busy = 1;
	shell_execute(buf);
	t->busy = 0;
	console_set(saved);
	active_term = NULL;

	t->hidx = shell_history_count();
	term_prompt(t);
	gui_invalidate();
}

/* ================================================================== *
 * About This Computer
 *
 * What the machine is, in the order someone actually wants it: the name
 * of the system, then how much memory there is and how much of it is
 * gone, then the hardware underneath.
 * ================================================================== */
static void about_meter(int x, int y, int w, const char *label,
			u32 used, u32 total)
{
	int fill = total ? (int)((u64)used * (u32)(w - 2) / total) : 0;
	char buf[32];

	if (fill > w - 2)
		fill = w - 2;

	fb_text_f(x, y, label, FONT_UI, C_TEXT_2);
	snprintf(buf, sizeof(buf), "%u KiB", used);
	fb_text_f(x + w - fb_text_wf(buf, FONT_UI), y, buf, FONT_UI, C_TEXT_3);

	y += UI_LINE + 2;
	fb_round_rect_aa(x, y, w, 8, 4, C_FIELD, 255);
	if (used) {
		if (fill < 5)
			fill = 5;
		fb_round_rect_aa(x + 1, y + 1, fill, 6, 3,
				 used * 10 > total * 9 ? C_WARN : C_ACCENT,
				 255);
	}
	fb_round_frame_aa(x, y, w, 8, 4, C_SEP, 255, 1);
}

/* The mark, three strokes, the same shape the rail and the loading
 * screen draw. */
static void about_mark(int cx, int cy)
{
	fb_round_rect_aa(cx - 21, cy - 13, 42, 5, 2, C_ACCENT, 255);
	fb_round_rect_aa(cx - 12, cy - 2,  24, 5, 2, C_TEXT_3, 255);
	fb_round_rect_aa(cx - 21, cy + 9,  42, 5, 2, C_TEXT_3, 255);
}

static void about_draw(struct window *w)
{
	char buf[96];
	int x = w->x + 24;
	int cw = w->w - 48;
	int y = w->y + 22;
	u32 total = mem_total_kb();

	about_mark(x + 30, y + 22);

	fb_text_f(x + 76, y, "Orvix OS", FONT_TITLE, C_TEXT);
	snprintf(buf, sizeof(buf), "Version %s \"%s\"",
		 ORVIX_VERSION, ORVIX_CODENAME);
	fb_text_f(x + 76, y + 30, buf, FONT_UI, C_TEXT_3);
	snprintf(buf, sizeof(buf), "%u MB", total / 1024);
	fb_text_f(x + cw - fb_text_wf(buf, FONT_TITLE), y, buf, FONT_TITLE,
		  C_TEXT_3);
	y += 64;

	ui_hairline(x, y, cw);
	y += 14;

	about_meter(x, y, cw, "Memory in use", mem_used_kb(), total);
	y += UI_LINE + 18;
	about_meter(x, y, cw, "Kernel heap", heap_used() / 1024,
		    heap_total() / 1024);
	y += UI_LINE + 16;

	fb_text_f(x, y, "Packages installed", FONT_UI, C_TEXT_2);
	snprintf(buf, sizeof(buf), "%d of %d", pkg_installed_count(),
		 pkg_count());
	fb_text_f(x + cw - fb_text_wf(buf, FONT_UI), y, buf, FONT_UI,
		  C_TEXT_3);
	y += UI_LINE + 20;

	ui_eyebrow(x, y, "hardware", C_TEXT_3);
	y += UI_LINE + 4;

	/* One fact per line, label and value in two columns, so the
	 * values line up and the block reads down rather than across. */
	{
		static const int col = 104;
		struct { const char *k; char v[72]; } rows[5];
		int n = 0, i;

		rows[n].k = "Processor";
		snprintf(rows[n].v, sizeof(rows[n].v), "%s%s", cpu_brand(),
			 !cpu_is_qemu() ? "" : cpu_light() ?
			 " (emulated, light effects)" : " (emulated)");
		n++;

		rows[n].k = "Memory";
		snprintf(rows[n].v, sizeof(rows[n].v), "%u MB, %u MB free",
			 total / 1024, mem_free_kb() / 1024);
		n++;

		rows[n].k = "Display";
		snprintf(rows[n].v, sizeof(rows[n].v), "%d x %d at %d%%",
			 fb_phys_width(), fb_phys_height(), fb_scale());
		n++;

		rows[n].k = "Graphics";
		snprintf(rows[n].v, sizeof(rows[n].v), "%u MB mapped, %s",
			 paging_mapped() / (1024 * 1024),
			 fb_wc() ? "write-combining"
				 : "write-back (uncombined)");
		n++;

		rows[n].k = "Pointer";
		if (xhci_keyboards() || ehci_keyboards() || uhci_keyboards())
			snprintf(rows[n].v, sizeof(rows[n].v),
				 "USB, and a USB keyboard");
		else
			snprintf(rows[n].v, sizeof(rows[n].v), "%s",
				 uhci_mice() || xhci_mice() || ehci_mice()
				 ? "USB" : mouse_present()
				 ? (mouse_has_wheel()
				    ? "PS/2 mouse with wheel" : "PS/2 mouse")
				 : "none detected");
		n++;

		for (i = 0; i < n; i++) {
			fb_text_f(x, y, rows[i].k, FONT_UI, C_TEXT_3);
			fb_text_f(x + col, y, rows[i].v, FONT_UI, C_TEXT);
			y += UI_LINE + 2;
		}
	}
}

void app_about(void)
{
	struct window *w = win_open("About This Computer", 0, 0, 520, 420);

	if (!w)
		return;
	w->draw = about_draw;
	win_focus(w);
}

/* ================================================================== *
 * "Save your changes?"
 * ================================================================== */
#define ASK_H 44
#define ASKS  3

static const struct { const char *label; int w; } ask_btn[ASKS] = {
	{ "Save", 64 }, { "Don't save", 96 }, { "Cancel", 72 },
};

/* Right-aligned, so x for a button is the window's width less the rest. */
static int ask_x(struct window *w, int b)
{
	int x = w->w - GRIP;

	for (; b < ASKS; b++)
		x -= ask_btn[b].w + (b < ASKS - 1 ? 8 : 0);
	return x;
}

void ui_ask_draw(struct window *w, const char *question)
{
	int y = w->y + w->h - ASK_H, b;

	fb_fill(w->x, y, w->w, ASK_H, C_HEAD);
	fb_fill(w->x, y, w->w, 2, C_ACCENT);
	ui_text_fit(w->x + 14, y + (ASK_H - UI_LINE) / 2,
		    ask_x(w, 0) - 26, question, FONT_UI_BOLD, C_TEXT);
	for (b = 0; b < ASKS; b++)
		ui_button(w->x + ask_x(w, b), y + 8, ask_btn[b].w, 28,
			  ask_btn[b].label, 0, 1,
			  b == ASK_SAVE ? BTN_PRIMARY : BTN_NORMAL);
}

int ui_ask_hit(struct window *w, int x, int y)
{
	int b;

	for (b = 0; b < ASKS; b++)
		if (ui_hit(x, y, ask_x(w, b), w->h - ASK_H + 8, ask_btn[b].w,
			   28))
			return b;
	return -1;
}

int ui_ask_key(int key)
{
	switch (key) {
	case '\n': case 's': case 'S': return ASK_SAVE;
	case 'd':  case 'D':           return ASK_DISCARD;
	case 27:                       return ASK_CANCEL;
	default:                       return -1;
	}
}

/* ================================================================== *
 * Files
 *
 * The volume's whole contents, with the sizes, and what can be done to
 * the one that is selected. Double-click opens it; there are no
 * directories, so there is nothing to navigate and no path to show.
 * ================================================================== */
#define FL_HEAD 44
#define FL_FOOT 50
#define FL_ROW  26

enum { FB_NEW, FB_OPEN, FB_EDIT, FB_RENAME, FB_DELETE, FL_BTNS };
static const struct { const char *label; int w; } fl_btn[FL_BTNS] = {
	{ "New", 52 }, { "Open", 58 }, { "Edit", 52 }, { "Rename", 76 },
	{ "Delete", 68 },
};

struct files_state {
	int  sel;
	int  top;
	int  pressed;			/* a button held down, or -1 */
	int  mode;			/* 0 the buttons, or one of FB_ */
	char name[FS_NAME_MAX];		/* the one being renamed or deleted */
	char edit[FS_NAME_MAX];
	const char *why;		/* a new name was no good */
};

static int fl_btn_x(struct window *w, int b)
{
	int x = w->w - 16;

	for (; b < FL_BTNS; b++)
		x -= fl_btn[b].w + (b < FL_BTNS - 1 ? 6 : 0);
	return x;
}

static int fl_rows(struct window *w)
{
	int n = (w->h - FL_HEAD - FL_FOOT) / FL_ROW;

	return n < 1 ? 1 : n;
}

static void fl_clamp(struct window *w, struct files_state *st)
{
	int rows = fl_rows(w), n = fs_count();

	if (st->top > n - rows)
		st->top = n - rows;
	if (st->top < 0)
		st->top = 0;
}

/* A page with a folded corner. Flat line art, like the rail's marks. */
static void fl_icon(int x, int y, u32 ink)
{
	fb_round_frame_aa(x, y, 13, 16, 2, ink, 255, 1);
	fb_line(x + 8, y + 1, x + 12, y + 5, 1, ink, 255);
	fb_fill(x + 3, y + 6, 7, 1, ink);
	fb_fill(x + 3, y + 9, 7, 1, ink);
	fb_fill(x + 3, y + 12, 4, 1, ink);
}

static void fl_foot(struct window *w, struct files_state *st, int n)
{
	int x = w->x + 16, y = w->y + w->h - FL_FOOT, b, room;
	char buf[80];

	ui_hairline(x, y + 4, w->w - 32);
	if (st->mode) {
		int yes = w->w - 16 - 72 - 8 - 76;

		room = yes - 16 - 12;
		if (st->mode == FB_RENAME) {
			int cw = fb_char_wf('0', FONT_MONO);
			int l = (int)strlen(st->edit), fit = (room - 18) / cw;
			const char *s = st->edit + (l > fit ? l - fit : 0);

			ui_sunken(x, y + 11, room, 30);
			fb_text_f(x + 8, y + 17, s, FONT_MONO, C_TEXT);
			fb_fill(x + 8 + (int)strlen(s) * cw, y + 16, 2,
				UI_LINE, C_ACCENT);
			if (st->why) {
				int tw = fb_text_wf(st->why, FONT_UI_BOLD);

				fb_round_rect_aa(x, y - 28, tw + 20, 28, 7,
						 C_WARN, 255);
				fb_text_f(x + 10, y - 23, st->why,
					  FONT_UI_BOLD, C_WHITE);
			}
		} else {
			snprintf(buf, sizeof(buf), "Delete %s?", st->name);
			ui_text_fit(x, y + 17, room, buf, FONT_UI_BOLD,
				    C_TEXT);
		}
		ui_button(w->x + yes, y + 11, 76, 30, fl_btn[st->mode].label,
			  0, 1, BTN_PRIMARY);
		ui_button(w->x + w->w - 16 - 72, y + 11, 72, 30, "Cancel", 0,
			  1, BTN_NORMAL);
		return;
	}
	for (b = 0; b < FL_BTNS; b++)
		ui_button(w->x + fl_btn_x(w, b), y + 11, fl_btn[b].w, 30,
			  fl_btn[b].label, st->pressed == b,
			  b == FB_NEW || st->sel >= 0, BTN_NORMAL);
	if (vol_mounted())
		snprintf(buf, sizeof(buf), "%d item%s", n, n == 1 ? "" : "s");
	else
		snprintf(buf, sizeof(buf), "Not saved");
	ui_text_fit(x, y + 17, fl_btn_x(w, 0) - 24, buf, FONT_UI, C_TEXT_3);
}

static void files_draw(struct window *w)
{
	struct files_state *st = w->data;
	int n = fs_count(), rows, i;
	int x = w->x + 16, lw = w->w - 32 - SCROLLBAR_W;
	int y;
	char buf[64];

	fl_clamp(w, st);
	rows = fl_rows(w);

	ui_eyebrow(x, w->y + 12, "name", C_TEXT_3);
	snprintf(buf, sizeof(buf), "SIZE");
	fb_text_f(x + lw - fb_text_wf(buf, FONT_UI_BOLD), w->y + 12,
		  buf, FONT_UI_BOLD, C_TEXT_3);
	ui_hairline(x, w->y + FL_HEAD - 8, lw);

	y = w->y + FL_HEAD;
	for (i = 0; i < rows; i++) {
		int idx = st->top + i;
		struct fs_file *f;
		int sel = (idx == st->sel);
		u32 ink;

		if (idx >= n)
			break;
		f = fs_at(idx);
		if (!f)
			break;

		if (sel)
			fb_round_rect_aa(x - 8, y, lw + 16, FL_ROW - 2, 7,
					 C_FILL, 255);
		ink = sel ? C_WHITE : C_TEXT;

		fl_icon(x, y + (FL_ROW - 18) / 2, sel ? C_WHITE : C_TEXT_3);
		fb_text_f(x + 22, y + (FL_ROW - 2 - UI_LINE) / 2, f->name,
			  FONT_UI, ink);
		snprintf(buf, sizeof(buf), "%u", f->size);
		fb_text_f(x + lw - fb_text_wf(buf, FONT_MONO),
			  y + (FL_ROW - 2 - UI_LINE) / 2, buf, FONT_MONO,
			  sel ? C_WHITE : C_TEXT_3);
		y += FL_ROW;
	}

	if (!n)
		fb_text_f(x, w->y + FL_HEAD + 6, "No files on this volume",
			  FONT_UI, C_TEXT_3);

	ui_scrollbar(w->x + w->w - 20, w->y + FL_HEAD, rows * FL_ROW,
		     st->top, n, rows);

	fl_foot(w, st, n);
}

/* What is opened to change it, rather than to look at it. */
static void fl_edit(const char *name)
{
	struct fs_file *f = fs_find(name);
	int w, h;

	if (f && is_pdf((const u8 *)f->data, f->size))
		app_preview(name);	/* there is no changing those */
	else if (f && pic_size((const u8 *)f->data, f->size, &w, &h) &&
		 !is_svg((const u8 *)f->data, f->size))
		app_paint(name);
	else
		app_notepad(name);
}

static void fl_do(struct window *w, int b)
{
	struct files_state *st = w->data;
	struct fs_file *f = fs_at(st->sel);

	if (b == FB_NEW) {
		app_notepad(NULL);
		return;
	}
	if (!f || st->sel < 0)
		return;
	switch (b) {
	case FB_OPEN: app_open_file(f->name); break;
	case FB_EDIT: fl_edit(f->name); break;
	default:
		st->mode = b;
		st->why = NULL;
		strzcpy(st->name, f->name, sizeof(st->name));
		strzcpy(st->edit, f->name, sizeof(st->edit));
		break;
	}
}

/* The answer to either question in the bar. */
static void fl_done(struct window *w, int yes)
{
	struct files_state *st = w->data;

	if (yes && st->mode == FB_DELETE)
		fs_delete(st->name);
	if (yes && st->mode == FB_RENAME && strcmp(st->edit, st->name) != 0 &&
	    fs_rename(st->name, st->edit) == -2) {
		st->why = st->edit[0] ? "That name is taken" : "Type a name";
		return;
	}
	st->mode = 0;
	st->why = NULL;
	if (st->sel >= fs_count())
		st->sel = fs_count() - 1;
}

static void files_click(struct window *w, int x, int y, int down, int dbl)
{
	struct files_state *st = w->data;
	int b, idx;

	if (!down) {
		b = st->pressed;
		st->pressed = -1;
		if (b >= 0) {
			if (ui_hit(x, y, fl_btn_x(w, b), w->h - FL_FOOT + 11,
				   fl_btn[b].w, 30))
				fl_do(w, b);
			gui_invalidate();
		}
		return;
	}
	if (st->mode) {
		if (ui_hit(x, y, w->w - 16 - 72, w->h - FL_FOOT + 11, 72, 30))
			fl_done(w, 0);
		else if (ui_hit(x, y, w->w - 16 - 72 - 8 - 76,
				w->h - FL_FOOT + 11, 76, 30))
			fl_done(w, 1);
		gui_invalidate();
		return;
	}
	if (y >= w->h - FL_FOOT) {
		for (b = 0; b < FL_BTNS; b++)
			if (ui_hit(x, y, fl_btn_x(w, b), w->h - FL_FOOT + 11,
				   fl_btn[b].w, 30) &&
			    (b == FB_NEW || st->sel >= 0))
				st->pressed = b;
		gui_damage_body(w);
		return;
	}
	idx = st->top + (y - FL_HEAD) / FL_ROW;
	if (y < FL_HEAD)
		return;
	if (idx < 0 || idx >= fs_count()) {
		st->sel = -1;
		gui_damage_body(w);
		return;
	}
	st->sel = idx;
	if (dbl)
		fl_do(w, FB_OPEN);
	gui_invalidate();
}

/* Here so that letting go somewhere else is heard of too. */
static void files_motion(struct window *w, int x, int y)
{
	(void)w; (void)x; (void)y;
}

static void files_key(struct window *w, int key)
{
	struct files_state *st = w->data;
	int n = fs_count(), rows = fl_rows(w), l = (int)strlen(st->edit);

	if (st->mode) {
		if (key == '\n' || key == 27) {
			fl_done(w, key == '\n');
		} else if (st->mode == FB_RENAME) {
			st->why = NULL;
			if (key == '\b' && l)
				st->edit[l - 1] = '\0';
			else if (key > ' ' && key < 0x7f && key != '/' &&
				 l < FS_NAME_MAX - 1) {
				st->edit[l] = (char)key;
				st->edit[l + 1] = '\0';
			}
		}
		gui_invalidate();
		return;
	}
	switch (key) {
	case KEY_UP:     st->sel--; break;
	case KEY_DOWN:   st->sel++; break;
	case KEY_PGUP:   st->sel -= rows - 1; break;
	case KEY_PGDN:   st->sel += rows - 1; break;
	case KEY_HOME:   st->sel = 0; break;
	case KEY_END:    st->sel = n - 1; break;
	case '\n':       fl_do(w, FB_OPEN); return;
	case KEY_DELETE: fl_do(w, FB_DELETE); break;
	default:         return;
	}
	if (st->sel > n - 1)
		st->sel = n - 1;
	if (st->sel < 0)
		st->sel = n ? 0 : -1;
	/* Keep the selection on screen, which is the whole reason the
	 * keyboard path has to touch the scroll position at all. */
	if (st->sel >= 0 && st->sel < st->top)
		st->top = st->sel;
	if (st->sel >= st->top + rows)
		st->top = st->sel - rows + 1;
	gui_invalidate();
}

static void files_wheel(struct window *w, int notches)
{
	struct files_state *st = w->data;

	st->top -= notches * cfg(S_WHEEL);
	fl_clamp(w, st);
	gui_damage_body(w);
}

/* Whatever shows this kind of file best. */
void app_open_file(const char *name)
{
	int n = (int)strlen(name), w, h;
	char url[FS_NAME_MAX + 8];
	struct fs_file *f = fs_find(name);

	if (f && n > 4 && !strcasecmp(name + n - 4, ".opk")) {
		app_install(f->data, f->size, "this volume");
	} else if (f && (is_pdf((const u8 *)f->data, f->size) ||
			 pic_size((const u8 *)f->data, f->size, &w, &h))) {
		app_preview(name);
	} else if (f && n > 5 && !strcasecmp(name + n - 5, ".html")) {
		snprintf(url, sizeof(url), "file:%s", name);
		app_browser(url);
	} else if (!strcmp(name, "book1.sheet")) {
		app_sheet();
	} else {
		app_viewer(name);
	}
}

void app_files(void)
{
	struct window *w = win_open("Files", 0, 0, 500, 372);
	struct files_state *st;

	if (!w)
		return;
	st = kcalloc(1, sizeof(*st));
	if (!st) {
		win_close(w);
		return;
	}
	st->sel = st->pressed = -1;
	w->data = st;
	w->min_w = 440;
	w->min_h = 200;
	w->draw = files_draw;
	w->click = files_click;
	w->motion = files_motion;
	w->key = files_key;
	w->wheel = files_wheel;
	win_focus(w);
}

/* ================================================================== *
 * Text viewer
 *
 * Read-only, and deliberately so: Notepad is the editor, and a viewer
 * that cannot write is the one safe way to look at a file the package
 * manager owns.
 * ================================================================== */
#define VW_PAD 14

struct viewer_state { char name[FS_NAME_MAX]; int top; };

static int vw_rows(struct window *w)
{
	int n = (w->h - VW_PAD * 2) / UI_LINE;

	return n < 1 ? 1 : n;
}

/* Lines are counted, not stored: the file lives in the ramfs and
 * copying it into the window would mean a second copy that can go stale
 * the moment anything writes to it. */
static int vw_count(const struct fs_file *f)
{
	int n = 1;
	u32 i;

	if (!f || !f->size)
		return 0;
	for (i = 0; i < f->size; i++)
		if (f->data[i] == '\n')
			n++;
	return n;
}

static void viewer_draw(struct window *w)
{
	struct viewer_state *st = w->data;
	struct fs_file *f = fs_find(st->name);
	int rows = vw_rows(w), total, line = 0, drawn = 0;
	int y = w->y + VW_PAD;
	u32 i, start = 0;
	char buf[160];

	if (!f) {
		fb_text_f(w->x + VW_PAD, y, "This file is gone.", FONT_UI,
			  C_TEXT_3);
		return;
	}

	total = vw_count(f);
	if (st->top > total - rows)
		st->top = total - rows;
	if (st->top < 0)
		st->top = 0;

	for (i = 0; i <= f->size && drawn < rows; i++) {
		if (i < f->size && f->data[i] != '\n')
			continue;

		if (line >= st->top) {
			u32 len = i - start;

			if (len > sizeof(buf) - 1)
				len = sizeof(buf) - 1;
			memcpy(buf, f->data + start, len);
			buf[len] = '\0';
			/* Lines that begin with # are the comment headers
			 * the generated files carry; dimming them makes a
			 * settings or package file readable at a glance. */
			fb_text_f(w->x + VW_PAD, y, buf, FONT_MONO,
				  buf[0] == '#' ? C_TEXT_3 : C_TEXT);
			y += UI_LINE;
			drawn++;
		}
		line++;
		start = i + 1;
	}

	ui_scrollbar(w->x + w->w - 20, w->y + VW_PAD, rows * UI_LINE,
		     st->top, total, rows);
}

static void viewer_key(struct window *w, int key)
{
	struct viewer_state *st = w->data;
	int rows = vw_rows(w);

	switch (key) {
	case KEY_DOWN: st->top++;              break;
	case KEY_UP:   st->top--;              break;
	case KEY_PGDN: st->top += rows - 1;    break;
	case KEY_PGUP: st->top -= rows - 1;    break;
	case KEY_HOME: st->top = 0;            break;
	case 27:       win_close(w);           return;
	default:                               return;
	}
	if (st->top < 0)
		st->top = 0;
	gui_damage_body(w);
}

static void viewer_wheel(struct window *w, int notches)
{
	struct viewer_state *st = w->data;

	st->top -= notches * cfg(S_WHEEL);
	if (st->top < 0)
		st->top = 0;
	gui_damage_body(w);
}

void app_viewer(const char *name)
{
	struct window *w;
	struct viewer_state *st;

	/* One viewer per file: opening the same document twice from the
	 * Files list should bring the existing window forward. */
	w = win_named(name);
	if (w && w->draw == viewer_draw) {
		win_focus(w);
		return;
	}
	w = win_open(name, 0, 0, 560, 400);
	if (!w)
		return;
	st = kcalloc(1, sizeof(*st));
	if (!st) {
		win_close(w);
		return;
	}
	strzcpy(st->name, name, sizeof(st->name));
	w->data = st;
	w->draw = viewer_draw;
	w->key = viewer_key;
	w->wheel = viewer_wheel;
	win_focus(w);
}

/* ================================================================== *
 * Calculator
 * ================================================================== */
struct calc_state {
	struct dec acc, cur;
	struct dec again;	/* what a second "=" does once more */
	char op, again_op;
	char typed[DEC_DIGITS + 3];	/* the number as far as it is typed */
	int  fresh;		/* next digit starts a new number */
	int  pressed;		/* index of the button being held, or -1 */
};

static const char *const calc_keys[20] = {
	"C", "/", "*", "-",
	"7", "8", "9", "+",
	"4", "5", "6", "=",
	"1", "2", "3", "",
	"0", "", ".", ""
};

#define CALC_BW  56
#define CALC_BH  44
#define CALC_PAD 14
#define CALC_GAP 7
#define CALC_TOP 96

static void calc_rect(int i, int *x, int *y, int *w, int *h)
{
	int row = i / 4, col = i % 4;

	*x = CALC_PAD + col * (CALC_BW + CALC_GAP);
	*y = CALC_TOP + row * (CALC_BH + CALC_GAP);
	*w = CALC_BW;
	*h = CALC_BH;
	if (i == 11)			/* the tall "=" key */
		*h = CALC_BH * 3 + CALC_GAP * 2;
	if (i == 16)			/* the wide "0" key */
		*w = CALC_BW * 2 + CALC_GAP;
}

static int calc_is_op(int i)
{
	return i == 1 || i == 2 || i == 3 || i == 7 || i == 11;
}

/* The arithmetic signs, drawn: the font only has the ones a keyboard
 * has, and a slash and an asterisk are not what a calculator says. */
static void calc_sign(char c, int cx, int cy, int r, u32 ink)
{
	switch (c) {
	case '/':
		fb_line(cx - r, cy, cx + r, cy, 2, ink, 255);
		fb_circle(cx, cy - r + 1, 2, ink, 255);
		fb_circle(cx, cy + r, 2, ink, 255);
		break;
	case '*':
		fb_line(cx - r + 1, cy - r + 1, cx + r - 1, cy + r - 1, 2,
			ink, 255);
		fb_line(cx + r - 1, cy - r + 1, cx - r + 1, cy + r - 1, 2,
			ink, 255);
		break;
	case '+':
		fb_line(cx, cy - r, cx, cy + r, 2, ink, 255);
		fb_line(cx - r, cy, cx + r, cy, 2, ink, 255);
		break;
	case '=':
		fb_line(cx - r, cy - 3, cx + r, cy - 3, 2, ink, 255);
		fb_line(cx - r, cy + 3, cx + r, cy + 3, 2, ink, 255);
		break;
	default:
		fb_line(cx - r, cy, cx + r, cy, 2, ink, 255);
		break;
	}
}

static void calc_draw(struct window *w)
{
	struct calc_state *st = w->data;
	char buf[DEC_TEXT];
	int i, tw, font = FONT_DISPLAY;
	int room = w->w - CALC_PAD * 2 - 28;

	/* readout: as large as the number allows */
	fb_round_rect_aa(w->x + CALC_PAD, w->y + CALC_PAD,
			 w->w - CALC_PAD * 2, CALC_TOP - CALC_PAD * 2, 10,
			 C_DWIN, 255);
	if (st->fresh)
		dec_text(st->cur, buf);
	else
		strcpy(buf, st->typed);
	/* The big figures are only that: there are no letters in them. */
	if (strchr(buf, 'E') || strchr(buf, 'e') ||
	    fb_text_wf(buf, font) > room - (st->op ? 18 : 0))
		font = FONT_TITLE;
	if (fb_text_wf(buf, font) > room - (st->op ? 18 : 0))
		font = FONT_UI_BOLD;
	tw = fb_text_wf(buf, font);
	fb_text_f(w->x + w->w - CALC_PAD - 14 - tw,
		  w->y + CALC_TOP / 2 - fb_font_line(font) / 2, buf, font,
		  C_WHITE);
	if (st->op)
		calc_sign(st->op, w->x + CALC_PAD + 18, w->y + CALC_TOP / 2,
			  5, C_ACCENT);

	for (i = 0; i < 20; i++) {
		int x, y, bw, bh, pressed = (st->pressed == i);

		if (!calc_keys[i][0] || i == 15 || i == 17 || i == 19)
			continue;
		calc_rect(i, &x, &y, &bw, &bh);
		x += w->x;
		y += w->y;

		/* One filled key, the one that gives the answer. */
		if (calc_is_op(i)) {
			int eq = (i == 11);

			if (!ui_glass(x, y, bw, bh, eq ? BTN_PRIMARY :
				      BTN_NORMAL, pressed, 1))
				fb_round_rect_aa(x, y, bw, bh, 10,
						 eq ? (pressed ? C_FILL_D
							       : C_FILL)
						    : C_ACCENT,
						 eq ? 255 : pressed ? 60 : 22);
			calc_sign(calc_keys[i][0], x + bw / 2, y + bh / 2, 6,
				  eq ? ui_primary_ink() : C_ACCENT_T);
			continue;
		}
		if (!ui_glass(x, y, bw, bh, BTN_NORMAL, pressed, 1))
			fb_round_rect_aa(x, y, bw, bh, 10,
					 pressed ? C_SEP : C_CHIP, 255);
		tw = fb_text_wf(calc_keys[i], FONT_TITLE);
		fb_text_f(x + (bw - tw) / 2,
			  y + (bh - fb_font_line(FONT_TITLE)) / 2,
			  calc_keys[i], FONT_TITLE,
			  C_TEXT);
	}
}

static struct dec calc_sum(struct dec a, char op, struct dec b)
{
	switch (op) {
	case '+': return dec_add(a, b);
	case '-': return dec_sub(a, b);
	case '*': return dec_mul(a, b);
	case '/': return dec_div(a, b);
	default:  return b;
	}
}

static void calc_input(struct calc_state *st, char c)
{
	int l = (int)strlen(st->typed), i, digits = 0;

	if ((c >= '0' && c <= '9') || c == '.') {
		if (st->fresh) {
			st->fresh = l = 0;
			st->typed[0] = '\0';
		}
		for (i = 0; i < l; i++)
			digits += st->typed[i] != '.';
		if (c == '.' && strchr(st->typed, '.'))
			return;
		if (c != '.' && digits >= DEC_DIGITS)
			return;
		if (c == '.' && !l)
			st->typed[l++] = '0';
		else if (c != '.' && l == 1 && st->typed[0] == '0')
			l = 0;				/* 07 is 7 */
		st->typed[l] = c;
		st->typed[l + 1] = '\0';
		dec_parse(st->typed, &st->cur);
		return;
	}
	switch (c) {
	case 'C':
		memset(st, 0, sizeof(*st));
		st->pressed = -1;
		break;
	case '=':
		if (st->op) {
			st->again = st->cur;
			st->again_op = st->op;
			st->cur = calc_sum(st->acc, st->op, st->cur);
		} else if (st->again_op) {
			st->cur = calc_sum(st->cur, st->again_op, st->again);
		}
		st->op = 0;
		break;
	case '+': case '-': case '*': case '/':
		/* Changing your mind about the sign is not another sum. */
		if (st->op && !st->fresh)
			st->cur = calc_sum(st->acc, st->op, st->cur);
		st->acc = st->cur;
		st->op = c;
		st->again_op = 0;
		break;
	default:
		return;
	}
	st->fresh = 1;
}

static void calc_click(struct window *w, int mx, int my, int down, int dbl)
{
	struct calc_state *st = w->data;
	int i;

	(void)dbl;
	if (!down) {
		if (st->pressed >= 0) {
			int x, y, bw, bh;

			calc_rect(st->pressed, &x, &y, &bw, &bh);
			i = st->pressed;
			st->pressed = -1;
			if (ui_hit(mx, my, x, y, bw, bh))
				calc_input(st, calc_keys[i][0]);
			gui_damage_body(w);
		}
		return;
	}
	for (i = 0; i < 20; i++) {
		int x, y, bw, bh;

		if (!calc_keys[i][0] || i == 15 || i == 17 || i == 19)
			continue;
		calc_rect(i, &x, &y, &bw, &bh);
		if (ui_hit(mx, my, x, y, bw, bh)) {
			st->pressed = i;
			gui_damage_body(w);
			return;
		}
	}
}

/* Here so that letting go somewhere else is heard of too. */
static void calc_motion(struct window *w, int mx, int my)
{
	(void)w; (void)mx; (void)my;
}

static void calc_key(struct window *w, int key)
{
	struct calc_state *st = w->data;

	if (key == '\n')
		key = '=';
	if (key == 27 || key == 'c' || key == 'C')
		key = 'C';
	if (key == ',')
		key = '.';
	if (key == '\b') {
		int l = (int)strlen(st->typed);

		if (!st->fresh && l) {
			st->typed[l - 1] = '\0';
			if (l == 1)
				strcpy(st->typed, "0");
			dec_parse(st->typed, &st->cur);
		}
	} else if (key == 3) {				/* Ctrl-C */
		char buf[DEC_TEXT];

		dec_text(st->cur, buf);
		clip_set(buf, (int)strlen(buf));
	} else if (key < 0x7f) {
		calc_input(st, (char)key);
	}
	gui_damage_body(w);
}

void app_calc(void)
{
	struct window *w;
	struct calc_state *st;

	w = win_open("Calculator", 120, 80,
		     CALC_PAD * 2 + 4 * CALC_BW + 3 * CALC_GAP,
		     CALC_TOP + 5 * (CALC_BH + CALC_GAP) - CALC_GAP + CALC_PAD);
	if (!w)
		return;
	st = kcalloc(1, sizeof(*st));
	if (!st) {
		win_close(w);
		return;
	}
	st->pressed = -1;
	st->fresh = 1;
	w->data = st;
	w->draw = calc_draw;
	w->click = calc_click;
	w->motion = calc_motion;
	w->key = calc_key;
	win_focus(w);
}

/* ================================================================== *
 * Alert
 * ================================================================== */
struct alert_state { char l1[64], l2[64]; };

static void alert_draw(struct window *w)
{
	struct alert_state *st = w->data;
	int cx = w->x + 92;

	/* accent disc with an exclamation */
	fb_circle(w->x + 48, w->y + 44, 26, C_ACCENT, 255);
	fb_round_rect_aa(w->x + 46, w->y + 30, 5, 18, 2, C_WHITE, 255);
	fb_round_rect_aa(w->x + 46, w->y + 53, 5, 5, 2, C_WHITE, 255);

	fb_text_f(cx, w->y + 24, st->l1, FONT_UI_BOLD, C_TEXT);
	fb_text_f(cx, w->y + 24 + UI_LINE + 4, st->l2, FONT_UI, C_TEXT_2);

	ui_button(w->x + w->w - 100, w->y + w->h - 46, 84, 30, "OK",
		  0, 1, BTN_PRIMARY);
}

static void alert_click(struct window *w, int x, int y, int down, int dbl)
{
	(void)dbl;
	if (down && ui_hit(x, y, w->w - 100, w->h - 46, 84, 30))
		win_close(w);
}

static void alert_key(struct window *w, int key)
{
	if (key == '\n' || key == 27)
		win_close(w);
}

void app_alert(const char *title, const char *l1, const char *l2)
{
	struct window *w;
	struct alert_state *st;
	int ww = 440, wh = 150;

	w = win_open(title, (fb_width() - ww) / 2, (fb_height() - wh) / 3,
		     ww, wh);
	if (!w)
		return;
	st = kcalloc(1, sizeof(*st));
	if (!st) {
		win_close(w);
		return;
	}
	strzcpy(st->l1, l1, sizeof(st->l1));
	strzcpy(st->l2, l2, sizeof(st->l2));
	w->data = st;
	w->draw = alert_draw;
	w->click = alert_click;
	w->key = alert_key;
	win_focus(w);
}
