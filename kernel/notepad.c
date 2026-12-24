/* Orvix OS - Notepad
 *
 * A text editor that writes back to the volume. The text is one flat
 * buffer with a caret offset, because a line table would have to be
 * rebuilt on every keystroke and the files are small enough that walking
 * them costs nothing. Every change goes through np_replace(), so what can
 * be typed, cut, pasted or found can also be undone.
 *
 * Lines are broken at words to fit the window. A `row` below is a line as
 * it is seen, which may be part of a longer one.
 */
#include "gui.h"
#include "files.h"

#define NP_MAX   (256 * 1024)		/* walking it stays instant */
#define NP_ROOM  4096			/* the buffer grows by this */
#define NP_PAD   14
#define NP_TOP   46			/* the buttons */
#define NP_BAR   44			/* a question, or what to find */
#define NP_FOOT  (UI_LINE + 14)
#define NP_UNDO  64
#define NP_KEEP  (512 * 1024)	/* bytes of undo, all told */

struct np_was { char *text; int len, caret; };
struct np_pile { struct np_was at[NP_UNDO]; int n; };

struct notepad {
	char *text;
	int  cap, len;
	int  caret;
	int  mark;			/* other end of the selection, or -1 */
	int  want;			/* the column Up and Down aim for, or -1 */
	int  top;			/* first row shown */
	int  dirty;
	int  asking;			/* the unsaved-changes bar is up */
	int  finding;			/* or the one with something to find */
	int  group;			/* what the last change was part of */
	int  pressed;			/* a button held down, or -1 */
	int  selecting;
	char find[40];
	char status[64];
	struct np_pile undo, redo;
};

enum { G_NONE, G_TYPE, G_BACK, G_DELETE };

/* ---- rows ----------------------------------------------------------- */
static int np_cols(struct window *w)
{
	int n = (w->w - NP_PAD * 2 - SCROLLBAR_W) / fb_char_wf('0', FONT_MONO)
		- 1;

	return n < 10 ? 10 : n;
}

static int np_rows(struct window *w)
{
	struct notepad *n = w->data;
	int h = w->h - NP_TOP - 8 - (n->asking || n->finding ? NP_BAR : NP_FOOT);

	return h < UI_LINE ? 1 : h / UI_LINE;
}

/* The row that starts at `s`: where what is seen of it ends, and where the
 * next one starts, or -1 if this is the last. A space or a line end that a
 * row was broken at still belongs to it, so the caret can stand there. */
static int np_row(const struct notepad *n, int s, int cols, int *next)
{
	int i, sp = -1;

	for (i = s; i < n->len && n->text[i] != '\n' && i - s < cols; i++)
		if (n->text[i] == ' ')
			sp = i;
	if (i >= n->len) {
		*next = -1;
		return i;
	}
	if (n->text[i] != '\n' && n->text[i] != ' ' && sp > s)
		i = sp;
	*next = n->text[i] == '\n' || n->text[i] == ' ' ? i + 1 : i;
	return i;
}

/* Which row an offset is in, and where that starts. */
static int np_find_row(const struct notepad *n, int off, int cols, int *start)
{
	int s = 0, next, row = 0;

	for (;;) {
		np_row(n, s, cols, &next);
		if (next < 0 || off < next)
			break;
		s = next;
		row++;
	}
	if (start)
		*start = s;
	return row;
}

static int np_row_start(const struct notepad *n, int row, int cols)
{
	int s = 0, next;

	while (row-- > 0) {
		np_row(n, s, cols, &next);
		if (next < 0)
			break;
		s = next;
	}
	return s;
}

static int np_total(const struct notepad *n, int cols)
{
	return np_find_row(n, n->len, cols, NULL) + 1;
}

static void np_clamp(struct window *w)
{
	struct notepad *n = w->data;
	int most = np_total(n, np_cols(w)) - np_rows(w);

	if (n->top > most)
		n->top = most;
	if (n->top < 0)
		n->top = 0;
}

static void np_show_caret(struct window *w)
{
	struct notepad *n = w->data;
	int row = np_find_row(n, n->caret, np_cols(w), NULL);
	int rows = np_rows(w);

	if (row < n->top)
		n->top = row;
	if (row >= n->top + rows)
		n->top = row - rows + 1;
	np_clamp(w);
}

/* ---- changing it ---------------------------------------------------- */
static void pile_drop(struct np_pile *p, int i)
{
	kfree(p->at[i].text);
	memmove(&p->at[i], &p->at[i + 1],
		(size_t)(p->n - i - 1) * sizeof(p->at[0]));
	p->n--;
}

static void pile_empty(struct np_pile *p)
{
	while (p->n)
		pile_drop(p, p->n - 1);
}

/* Keep the text as it is now. Without the memory for it the change still
 * happens; it just cannot be taken back. */
static void pile_add(struct np_pile *p, const struct notepad *n)
{
	struct np_was w;
	int i, bytes = n->len;

	for (i = 0; i < p->n; i++)
		bytes += p->at[i].len;
	while (p->n && (p->n >= NP_UNDO || bytes > NP_KEEP)) {
		bytes -= p->at[0].len;
		pile_drop(p, 0);
	}
	w.text = kmalloc((size_t)n->len + 1);
	if (!w.text)
		return;
	memcpy(w.text, n->text, (size_t)n->len + 1);
	w.len = n->len;
	w.caret = n->caret;
	p->at[p->n++] = w;
}

static int np_room(struct notepad *n, int need)
{
	int cap;
	char *t;

	if (need < n->cap)
		return 1;
	cap = need + NP_ROOM;
	if (cap > NP_MAX)
		cap = NP_MAX;
	if (need >= cap || !(t = kmalloc((size_t)cap))) {
		snprintf(n->status, sizeof(n->status),
			 "That is as long as a file can get here");
		return 0;
	}
	memcpy(t, n->text, (size_t)n->len + 1);
	kfree(n->text);
	n->text = t;
	n->cap = cap;
	return 1;
}

/* Put `len` characters where `from` to `to` was. Changes of the same kind
 * in a row are undone together. */
static void np_replace(struct notepad *n, int from, int to, const char *s,
		       int len, int group)
{
	if (from == to && !len)
		return;
	if (!np_room(n, n->len - (to - from) + len))
		return;
	if (group == G_NONE || group != n->group)
		pile_add(&n->undo, n);
	n->group = group;
	pile_empty(&n->redo);

	memmove(n->text + from + len, n->text + to, (size_t)(n->len - to + 1));
	memcpy(n->text + from, s, (size_t)len);
	n->len += len - (to - from);
	n->caret = from + len;
	n->mark = -1;
	n->want = -1;
	n->dirty = 1;
	n->status[0] = '\0';
}

static void np_take_back(struct notepad *n, struct np_pile *from,
			 struct np_pile *to)
{
	struct np_was w;

	if (!from->n) {
		snprintf(n->status, sizeof(n->status), "Nothing to %s",
			 from == &n->undo ? "undo" : "redo");
		return;
	}
	pile_add(to, n);
	w = from->at[--from->n];
	kfree(n->text);
	n->text = w.text;
	n->len = w.len;
	n->cap = w.len + 1;
	n->caret = w.caret;
	n->mark = -1;
	n->want = -1;
	n->group = G_NONE;
	n->dirty = 1;
	n->status[0] = '\0';
}

/* The selection, or nothing at the caret. */
static int np_sel(const struct notepad *n, int *from, int *to)
{
	int m = n->mark < 0 ? n->caret : n->mark;

	*from = m < n->caret ? m : n->caret;
	*to = m < n->caret ? n->caret : m;
	return *to > *from;
}

static void np_type(struct notepad *n, const char *s, int len, int group)
{
	int from, to;

	if (np_sel(n, &from, &to))
		group = G_NONE;
	np_replace(n, from, to, s, len, group);
}

static int np_copy(struct notepad *n)
{
	int from, to;

	if (!np_sel(n, &from, &to)) {
		snprintf(n->status, sizeof(n->status),
			 "Select something first");
		return 0;
	}
	if (!clip_set(n->text + from, to - from))
		return 0;
	snprintf(n->status, sizeof(n->status), "Copied %d character%s",
		 to - from, to - from == 1 ? "" : "s");
	return 1;
}

static void np_paste(struct notepad *n)
{
	int len;
	const char *s = clip_get(&len);

	if (len)
		np_type(n, s, len, G_NONE);
	else
		snprintf(n->status, sizeof(n->status), "Nothing copied yet");
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

/* The next one after the caret, or from the top again. */
static void np_find_next(struct notepad *n)
{
	int l = (int)strlen(n->find), k, i, from, to;

	if (!l)
		return;
	np_sel(n, &from, &to);
	for (k = 0; k <= n->len; k++) {
		int at = (from + (to > from) + k) % (n->len + 1);

		for (i = 0; i < l && at + i < n->len; i++)
			if (lower(n->text[at + i]) != lower(n->find[i]))
				break;
		if (i == l) {
			n->mark = at;
			n->caret = at + l;
			n->status[0] = '\0';
			return;
		}
	}
	n->mark = -1;
	snprintf(n->status, sizeof(n->status), "Not in here");
}

static void np_write(struct window *w)
{
	struct notepad *n = w->data;

	if (fs_write(w->path, n->text, (u32)n->len) < 0) {
		snprintf(n->status, sizeof(n->status),
			 fs_full() ? "Not saved: there is no room for"
				     " another file"
				   : "Not saved: out of memory");
		return;
	}
	n->dirty = 0;
	n->group = G_NONE;
	snprintf(n->status, sizeof(n->status), "Saved %d bytes", n->len);
}

/* One that is open in another window would have two ideas of what is in
 * it, so that one goes, unless there is something in it to lose. */
static void np_save_to(struct window *w, const char *path)
{
	struct window *o = win_with(APP_NOTEPAD, path);
	struct notepad *n = w->data;

	if (o && o != w) {
		if (((struct notepad *)o->data)->dirty) {
			snprintf(n->status, sizeof(n->status),
				 "Not saved: that is open, and has changes");
			return;
		}
		win_close(o);
	}
	win_holds(w, path);
	np_write(w);
}

static void np_save_and_go(struct window *w, const char *path)
{
	np_save_to(w, path);
	if (!((struct notepad *)w->data)->dirty)
		win_close(w);
}

static void np_save_as(struct window *w,
		       void (*done)(struct window *, const char *))
{
	char like[FS_NAME_MAX];

	if (w->path[0] && !fs_in_trash(w->path))
		strcpy(like, w->path);
	else
		snprintf(like, sizeof(like), "Documents/%s", w->title);
	file_save_as(w, like, ".txt", done);
}

static void np_save(struct window *w)
{
	if (w->path[0] && !fs_in_trash(w->path))
		np_write(w);
	else
		np_save_as(w, np_save_to);
}

/* ---- closing with something unsaved --------------------------------- *
 * The question goes in the window that has the answer rather than in a
 * dialog over it: the text is still there to look at, and nothing else on
 * the desktop has to stop. */
static int np_can_close(struct window *w)
{
	struct notepad *n = w->data;

	/* Typed and then deleted again is not work worth asking about,
	 * unless there is a file it would be emptying. */
	if (!n->dirty || (!n->len && !w->path[0]))
		return 1;
	n->asking = 1;
	n->finding = 0;
	n->status[0] = '\0';
	w->minimised = 0;
	gui_invalidate();
	return 0;
}

static void np_answer(struct window *w, int b)
{
	struct notepad *n = w->data;

	if (b == ASK_SAVE && !w->path[0]) {
		n->asking = 0;
		np_save_as(w, np_save_and_go);
		return;
	}
	if (b == ASK_SAVE) {
		np_write(w);
		if (n->dirty)		/* it says why, in the bar */
			return;
	}
	if (b == ASK_CANCEL)
		n->asking = 0;
	else
		win_close(w);
	gui_invalidate();
}

static void np_closed(struct window *w)
{
	struct notepad *n = w->data;

	if (!n)
		return;
	pile_empty(&n->undo);
	pile_empty(&n->redo);
	if (n->text)
		kfree(n->text);
}

/* ---- the window ----------------------------------------------------- */
enum { B_OPEN, B_SAVE, B_SAVE_AS, B_UNDO, B_REDO, B_CUT, B_COPY, B_PASTE,
       B_FIND, NP_BTNS };
static const char *const np_btn[NP_BTNS] = {
	"Open", "Save", "Save as", "Undo", "Redo", "Cut", "Copy", "Paste",
	"Find",
};

static int np_btn_at(int b, int *bw)
{
	int x = 10, i;

	for (i = 0; ; i++) {
		*bw = fb_text_wf(np_btn[i], FONT_UI) + 20;
		if (i == b)
			return x;
		x += *bw + 6 +
		     (i == B_SAVE_AS || i == B_REDO || i == B_PASTE) * 8;
	}
}

static int np_btn_on(const struct notepad *n, int b)
{
	int from, to, len;

	switch (b) {
	case B_SAVE:  return n->dirty;
	case B_UNDO:  return n->undo.n > 0;
	case B_REDO:  return n->redo.n > 0;
	case B_CUT:
	case B_COPY:  return np_sel(n, &from, &to);
	case B_PASTE: clip_get(&len); return len > 0;
	default:      return 1;
	}
}

static void notepad_draw(struct window *w)
{
	struct notepad *n = w->data;
	int cols = np_cols(w), rows = np_rows(w), cw, r, b, bw, from, to;
	int x = w->x + NP_PAD, y = w->y + NP_TOP + 6;
	int crow, s, e, next, sel = np_sel(n, &from, &to);
	char buf[160];

	for (b = 0; b < NP_BTNS; b++) {
		int bx = np_btn_at(b, &bw);

		ui_button(w->x + bx, w->y + 8, bw, 30, np_btn[b],
			  n->pressed == b, np_btn_on(n, b),
			  b == B_SAVE && n->dirty ? BTN_PRIMARY : BTN_NORMAL);
	}
	ui_hairline(w->x, w->y + NP_TOP - 1, w->w);

	cw = fb_char_wf('0', FONT_MONO);
	np_clamp(w);
	crow = np_find_row(n, n->caret, cols, NULL);
	s = np_row_start(n, n->top, cols);
	for (r = 0; r < rows; r++, s = next, y += UI_LINE) {
		int i, len;

		e = np_row(n, s, cols, &next);
		len = e - s;
		if (len > (int)sizeof(buf) - 1)
			len = (int)sizeof(buf) - 1;
		if (n->top + r == crow && !sel)
			fb_fill(w->x + 4, y, w->w - 8 - SCROLLBAR_W,
				UI_LINE, C_HEAD);
		if (sel && from <= e && to > s) {
			int a = from > s ? from - s : 0;
			int z = to <= e ? to - s : len;

			/* A line end that is selected shows as a sliver. */
			fb_fill_alpha(x + a * cw, y,
				      (z - a) * cw + (to > e) * 5, UI_LINE,
				      C_ACCENT, 70);
		}
		for (i = 0; i < len; i++) {
			char c = n->text[s + i];

			buf[i] = c == '\t' || c == '\r' ? ' ' : c;
		}
		buf[len] = '\0';
		fb_text_f(x, y, buf, FONT_MONO, C_TEXT);
		/* The caret sits between characters, so it is a rule and
		 * not a block that would hide the one it is before. */
		if (n->top + r == crow && !n->finding)
			fb_fill(x + (n->caret - s) * cw, y, 2, UI_LINE,
				C_ACCENT);
		if (next < 0)
			break;
	}
	ui_scrollbar(w->x + w->w - 18, w->y + NP_TOP + 6, rows * UI_LINE,
		     n->top, np_total(n, cols), rows);

	if (n->asking) {
		ui_ask_draw(w, n->status[0] ? n->status :
				"Save your changes?");
		return;
	}
	if (n->finding) {
		int by = w->y + w->h - NP_BAR, sw;

		fb_fill(w->x, by, w->w, NP_BAR, C_HEAD);
		ui_hairline(w->x, by, w->w);
		fb_text_f(x, by + 13, "Find", FONT_UI_BOLD, C_TEXT);
		ui_sunken(x + 44, by + 8, 200, 28);
		fb_text_f(x + 52, by + 13, n->find, FONT_MONO, C_TEXT);
		fb_fill(x + 52 + (int)strlen(n->find) * cw, by + 12, 2,
			UI_LINE, C_ACCENT);
		sw = fb_text_wf("Next", FONT_UI) + 20;
		ui_button(x + 252, by + 8, sw, 28, "Next", 0, n->find[0] != 0,
			  BTN_PRIMARY);
		ui_button(w->x + w->w - NP_PAD - 58, by + 8, 58, 28, "Done",
			  0, 1, BTN_NORMAL);
		ui_text_fit(x + 262 + sw, by + 13, w->w - 262 - sw - 58 -
			    NP_PAD * 2 - 8, n->status, FONT_UI, C_TEXT_2);
		return;
	}
	y = w->y + w->h - UI_LINE - 7;
	ui_hairline(w->x + 4, y - 6, w->w - 8);
	ui_text_fit(x, y, w->w - 130, n->status[0] ? n->status :
		    n->dirty ? "Not saved yet" : "", FONT_UI, C_TEXT_3);
	for (b = 0, from = 0, to = 0; b < n->caret; b++, to++)
		if (n->text[b] == '\n') {
			from++;
			to = -1;
		}
	snprintf(buf, sizeof(buf), "%d:%d", from + 1, to + 1);
	fb_text_f(w->x + w->w - NP_PAD - fb_text_wf(buf, FONT_UI), y, buf,
		  FONT_UI, C_TEXT_3);
}

/* In place of one that nothing was ever typed in. */
static void np_opened(struct window *w, const char *path)
{
	struct notepad *n = w->data;

	if (!w->path[0] && !n->len)
		win_close(w);
	app_notepad(path);
}

static void np_do(struct window *w, int b)
{
	struct notepad *n = w->data;
	char dir[FS_NAME_MAX];
	int from, to;

	switch (b) {
	case B_OPEN:
		file_open(w, w->path[0] ? fs_parent(w->path, dir) :
			  "Documents", MARK(I_TEXT) | MARK(I_WEB) |
			  MARK(I_SHEET), np_opened);
		break;
	case B_SAVE:  np_save(w); break;
	case B_SAVE_AS: np_save_as(w, np_save_to); break;
	case B_UNDO:  np_take_back(n, &n->undo, &n->redo); break;
	case B_REDO:  np_take_back(n, &n->redo, &n->undo); break;
	case B_COPY:  np_copy(n); break;
	case B_PASTE: np_paste(n); break;
	case B_FIND:
		n->finding = !n->finding;
		n->status[0] = '\0';
		break;
	case B_CUT:
		if (np_copy(n)) {
			np_sel(n, &from, &to);
			np_replace(n, from, to, "", 0, G_NONE);
		}
		break;
	}
}

/* Move the caret. With Shift the other end of the selection stays. */
static void np_go(struct notepad *n, int to, int keep)
{
	if (!keep)
		n->mark = -1;
	else if (n->mark < 0)
		n->mark = n->caret;
	n->caret = to < 0 ? 0 : to > n->len ? n->len : to;
	if (n->mark == n->caret)
		n->mark = -1;
	n->group = G_NONE;
}

static void np_vertical(struct window *w, int by, int keep)
{
	struct notepad *n = w->data;
	int cols = np_cols(w), s, e, next, row, to, want;

	row = np_find_row(n, n->caret, cols, &s);
	want = n->want < 0 ? n->caret - s : n->want;
	row += by;
	if (row < 0) {
		to = 0;
	} else if (row >= np_total(n, cols)) {
		to = n->len;
	} else {
		s = np_row_start(n, row, cols);
		e = np_row(n, s, cols, &next);
		/* The end of a row broken inside a word is the next one's
		 * start, so there the last place in it is one before. */
		to = s + want < e ? s + want : next == e ? e - 1 : e;
	}
	np_go(n, to, keep);
	n->want = want;
}

static void np_find_key(struct window *w, int key)
{
	struct notepad *n = w->data;
	int l = (int)strlen(n->find);

	if (key == 27) {
		n->finding = 0;
	} else if (key == '\n') {
		np_find_next(n);
	} else if (key == 22) {
		clip_line(n->find, 21);
	} else if (key == '\b') {
		if (l)
			n->find[l - 1] = '\0';
	} else if (key >= ' ' && key < 0x7f && l < 20) {
		n->find[l] = (char)key;
		n->find[l + 1] = '\0';
	}
}

static void notepad_key(struct window *w, int key)
{
	struct notepad *n = w->data;
	int keep = kbd_shifted(), cols = np_cols(w), s, e, next, from, to;
	char c;

	if (n->asking) {
		int b = ui_ask_key(key);

		if (b >= 0)
			np_answer(w, b);
		return;
	}
	if (key == 6) {					/* Ctrl-F */
		np_do(w, B_FIND);
	} else if (n->finding) {
		np_find_key(w, key);
		np_show_caret(w);
		gui_damage_body(w);
		return;
	}
	if (key != KEY_UP && key != KEY_DOWN && key != KEY_PGUP &&
	    key != KEY_PGDN)
		n->want = -1;

	switch (key) {
	case 6:   break;
	case 1:						/* Ctrl-A */
		n->mark = n->len ? 0 : -1;
		n->caret = n->len;
		gui_damage_body(w);
		return;				/* and stay where we are */
	case 3:   np_do(w, B_COPY); break;
	case 15:  np_do(w, B_OPEN); break;
	case 19:  np_do(w, B_SAVE); break;
	case 22:  np_do(w, B_PASTE); break;
	case 24:  np_do(w, B_CUT); break;
	case 25:  np_do(w, B_REDO); break;
	case 26:  np_do(w, B_UNDO); break;
	case '\b':
	case KEY_DELETE:
		if (np_sel(n, &from, &to))
			np_replace(n, from, to, "", 0, G_NONE);
		else if (key == '\b' && n->caret > 0)
			np_replace(n, n->caret - 1, n->caret, "", 0, G_BACK);
		else if (key == KEY_DELETE && n->caret < n->len)
			np_replace(n, n->caret, n->caret + 1, "", 0,
				   G_DELETE);
		break;
	case KEY_LEFT:
	case KEY_RIGHT:
		/* Without Shift an arrow leaves the selection at its end. */
		if (np_sel(n, &from, &to) && !keep)
			np_go(n, key == KEY_LEFT ? from : to, 0);
		else
			np_go(n, n->caret + (key == KEY_LEFT ? -1 : 1), keep);
		break;
	case KEY_UP:   np_vertical(w, -1, keep); break;
	case KEY_DOWN: np_vertical(w, 1, keep); break;
	case KEY_PGUP: np_vertical(w, 1 - np_rows(w), keep); break;
	case KEY_PGDN: np_vertical(w, np_rows(w) - 1, keep); break;
	case KEY_HOME:
	case KEY_END:
		np_find_row(n, n->caret, cols, &s);
		e = np_row(n, s, cols, &next);
		np_go(n, key == KEY_HOME ? s : next == e ? e - 1 : e, keep);
		break;
	case '\n':
		np_type(n, "\n", 1, G_NONE);
		break;
	case '\t':
		np_type(n, "  ", 2, G_TYPE);
		break;
	default:
		if (key < 0x20 || key >= 0x7f)
			return;
		c = (char)key;
		np_type(n, &c, 1, G_TYPE);
		break;
	}
	np_show_caret(w);
	gui_damage_body(w);
}

static int np_offset(struct window *w, int x, int y)
{
	struct notepad *n = w->data;
	int cols = np_cols(w), cw = fb_char_wf('0', FONT_MONO);
	int row = n->top + (y - NP_TOP - 4) / UI_LINE, s, e, next, col;

	if (y < NP_TOP + 4)
		row = n->top - 1;
	if (row < 0)
		return 0;
	if (row >= np_total(n, cols))
		return n->len;
	s = np_row_start(n, row, cols);
	e = np_row(n, s, cols, &next);
	col = x < NP_PAD ? 0 : (x - NP_PAD + cw / 2) / cw;
	return s + col < e ? s + col : next == e ? e - 1 : e;
}

static int np_wordy(char c)
{
	return (c >= '0' && c <= '9') || (lower(c) >= 'a' && lower(c) <= 'z')
	       || c == '_' || c == '\'' || (u8)c >= 0x80;
}

static void notepad_click(struct window *w, int x, int y, int down, int dbl)
{
	struct notepad *n = w->data;
	int b, bw, at;

	if (!down) {
		b = n->pressed;
		n->pressed = -1;
		n->selecting = 0;
		if (b >= 0) {
			at = np_btn_at(b, &bw);
			if (ui_hit(x, y, at, 8, bw, 30))
				np_do(w, b);
			if (b != B_FIND)
				np_show_caret(w);
			gui_damage_body(w);
		}
		return;
	}
	if (n->asking) {
		b = ui_ask_hit(w, x, y);
		if (b >= 0)
			np_answer(w, b);
		return;
	}
	if (y < NP_TOP) {
		for (b = 0; b < NP_BTNS; b++) {
			at = np_btn_at(b, &bw);
			if (ui_hit(x, y, at, 8, bw, 30) && np_btn_on(n, b))
				n->pressed = b;
		}
		gui_damage_body(w);
		return;
	}
	if (n->finding && y >= w->h - NP_BAR) {
		bw = fb_text_wf("Next", FONT_UI) + 20;
		if (ui_hit(x, y, NP_PAD + 252, w->h - NP_BAR + 8, bw, 28)) {
			np_find_next(n);
			np_show_caret(w);
		} else if (ui_hit(x, y, w->w - NP_PAD - 58,
				  w->h - NP_BAR + 8, 58, 28)) {
			n->finding = 0;
		}
		gui_damage_body(w);
		return;
	}
	if (y >= w->h - NP_FOOT)
		return;

	at = np_offset(w, x, y);
	n->want = -1;
	if (dbl) {				/* the word under it */
		int a = at, z = at;

		while (a > 0 && np_wordy(n->text[a - 1]))
			a--;
		while (z < n->len && np_wordy(n->text[z]))
			z++;
		n->mark = a < z ? a : -1;
		n->caret = z;
	} else {
		np_go(n, at, kbd_shift_held());
		n->selecting = 1;
	}
	gui_damage_body(w);
}

static void notepad_motion(struct window *w, int x, int y)
{
	struct notepad *n = w->data;

	if (!n->selecting)
		return;
	np_go(n, np_offset(w, x, y), 1);
	np_show_caret(w);
	gui_damage_body(w);
}

static void notepad_wheel(struct window *w, int notches)
{
	struct notepad *n = w->data;

	n->top -= notches * cfg(S_WHEEL);
	np_clamp(w);
	gui_damage_body(w);
}

/* `name` may be NULL for a new one. */
void app_notepad(const char *name)
{
	struct window *w;
	struct notepad *n;
	struct fs_file *f = name ? fs_find(name) : NULL;
	char title[FS_NAME_MAX];
	u32 i;

	if (kept_app("Notepad"))
		return;
	if (f) {
		w = win_with(APP_NOTEPAD, name);
		if (w) {
			win_focus(w);
			return;
		}
		if (f->size > NP_MAX - NP_ROOM) {
			app_alert("Notepad",
				  "That file is too long to edit here.",
				  "The viewer in Files can open it.");
			return;
		}
		for (i = 0; i < f->size; i++)
			if (!f->data[i]) {
				app_alert("Notepad", "That file is not text.",
					  "Changing it here would break it.");
				return;
			}
	}
	/* A name that nothing has, saved or open; what it is really to be
	 * called is asked when it is saved. */
	if (!name)
		file_new_name("Documents", "untitled", ".txt", title);
	w = win_open(name ? "" : fs_base(title), 0, 0, 640, 420);
	if (!w)
		return;
	if (name)
		win_holds(w, name);
	n = kcalloc(1, sizeof(*n));
	if (!n) {
		win_close(w);
		return;
	}
	n->mark = n->want = n->pressed = -1;
	n->cap  = (f ? (int)f->size : 0) + NP_ROOM;
	n->text = kmalloc((size_t)n->cap);
	if (!n->text) {
		kfree(n);
		win_close(w);
		return;
	}
	if (f) {
		memcpy(n->text, f->data, f->size);
		n->len = (int)f->size;
	}
	n->text[n->len] = '\0';

	w->min_w = 600;
	w->min_h = 220;
	w->can_close = np_can_close;
	w->closed = np_closed;
	w->data = n;
	w->draw = notepad_draw;
	w->app = APP_NOTEPAD;
	w->key = notepad_key;
	w->click = notepad_click;
	w->motion = notepad_motion;
	w->wheel = notepad_wheel;
	win_focus(w);
}
