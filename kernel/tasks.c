/* Orvix OS - Tasks
 *
 * What there is to do, in tasks.txt, a line each: "[ ] ring the dentist",
 * and "[x]" once it is done. It is a plain file so that Notepad, Search and
 * the terminal can all get at it, and if one of those changes it while this
 * is open, the window takes that over.
 */
#include "gui.h"

#define TK_FILE  "tasks.txt"
#define TK_MAX   100
#define TK_LEN   80
#define TK_ROW   34
#define TK_TOP   60
#define TK_FOOT  48

struct tasks {
	struct { char text[TK_LEN]; u8 done; } at[TK_MAX];
	int  n, sel, top;
	char edit[TK_LEN];
	char *file;			/* what it was when last read, */
	u32  size;			/* or written */
};

static void tk_remember(struct tasks *t)
{
	struct fs_file *f = fs_find(TK_FILE);

	if (t->file)
		kfree(t->file);
	t->file = NULL;
	t->size = f ? f->size : 0;
	if (t->size && (t->file = kmalloc(t->size)) != NULL)
		memcpy(t->file, f->data, t->size);
}

static void tk_load(struct tasks *t)
{
	struct fs_file *f = fs_find(TK_FILE);
	const char *p = f && f->size ? f->data : "";
	int i;

	t->n = 0;
	while (*p && t->n < TK_MAX) {
		int done = 0;

		if (p[0] == '[' && p[1] && p[2] == ']') {
			done = p[1] != ' ';
			p += 3;
		}
		while (*p == ' ')
			p++;
		for (i = 0; *p && *p != '\n'; p++)
			if (i < TK_LEN - 1 && *p >= ' ')
				t->at[t->n].text[i++] = *p;
		t->at[t->n].text[i] = '\0';
		t->at[t->n].done = (u8)done;
		if (i)
			t->n++;
		if (*p)
			p++;
	}
	if (t->sel >= t->n)
		t->sel = t->n - 1;
	tk_remember(t);
}

static void tk_save(struct tasks *t)
{
	char *out = kmalloc(TK_MAX * (TK_LEN + 6));
	int i, n = 0;

	if (!out)
		return;
	for (i = 0; i < t->n; i++)
		n += snprintf(out + n, TK_LEN + 6, "[%c] %s\n",
			      t->at[i].done ? 'x' : ' ', t->at[i].text);
	if (fs_write(TK_FILE, out, (u32)n) < 0)
		app_alert("Tasks", "The list could not be saved.",
			  fs_full() ? "There is no room for another file."
				    : "There is not enough memory.");
	kfree(out);
	tk_remember(t);
}

static void tk_drop(struct tasks *t, int i)
{
	memmove(&t->at[i], &t->at[i + 1],
		(size_t)(t->n - i - 1) * sizeof(t->at[0]));
	t->n--;
	if (t->sel >= t->n)
		t->sel = t->n - 1;
}

static int tk_rows(struct window *w)
{
	int n = (w->h - TK_TOP - TK_FOOT) / TK_ROW;

	return n < 1 ? 1 : n;
}

static void tk_clamp(struct window *w)
{
	struct tasks *t = w->data;
	int most = t->n - tk_rows(w);

	if (t->top > most)
		t->top = most;
	if (t->top < 0)
		t->top = 0;
}

static int tk_left(const struct tasks *t)
{
	int i, n = 0;

	for (i = 0; i < t->n; i++)
		n += !t->at[i].done;
	return n;
}

static void tasks_draw(struct window *w)
{
	struct tasks *t = w->data;
	int x = w->x + 14, y = w->y + 14, i, rows = tk_rows(w);
	int cw = fb_char_wf('0', FONT_MONO), fit = (w->w - 28 - 90) / cw;
	int l = (int)strlen(t->edit), left = tk_left(t);
	const char *s = t->edit + (l > fit ? l - fit : 0);
	char buf[40];

	ui_sunken(x, y, w->w - 28 - 68, 32);
	fb_text_f(x + 10, y + 7, s, FONT_MONO, C_TEXT);
	if (!l)
		fb_text_f(x + 14, y + 7, "Something to do", FONT_UI, C_TEXT_3);
	fb_fill(x + 10 + (int)strlen(s) * cw, y + 7, 2, UI_LINE, C_ACCENT);
	ui_button(w->x + w->w - 14 - 60, y, 60, 32, "Add", 0, l > 0,
		  BTN_PRIMARY);

	tk_clamp(w);
	if (!t->n)
		fb_text_f(x + 2, w->y + TK_TOP + 10,
			  "Nothing yet. Type above and press Enter.", FONT_UI,
			  C_TEXT_3);
	for (i = 0; i < rows && t->top + i < t->n; i++) {
		int k = t->top + i, done = t->at[k].done, tw;

		y = w->y + TK_TOP + i * TK_ROW;
		if (k == t->sel)
			fb_round_rect_aa(x - 6, y, w->w - 28, TK_ROW - 2, 8,
					 C_CHIP, 255);
		if (done) {
			fb_round_rect_aa(x + 2, y + 7, 18, 18, 5, C_ACCENT,
					 255);
			fb_line(x + 6, y + 16, x + 9, y + 20, 2, C_WHITE, 255);
			fb_line(x + 9, y + 20, x + 15, y + 12, 2, C_WHITE,
				255);
		} else {
			fb_round_rect_aa(x + 2, y + 7, 18, 18, 5, C_FIELD,
					 255);
			fb_round_frame_aa(x + 2, y + 7, 18, 18, 5, C_TEXT_3,
					  255, 1);
		}
		ui_text_fit(x + 32, y + 6, w->w - 84, t->at[k].text, FONT_UI,
			    done ? C_TEXT_3 : C_TEXT);
		if (done) {
			tw = fb_text_wf(t->at[k].text, FONT_UI);
			if (tw > w->w - 84)
				tw = w->w - 84;
			fb_hline(x + 32, y + 16, tw, C_TEXT_3);
		}
	}
	ui_scrollbar(w->x + w->w - 14, w->y + TK_TOP, rows * TK_ROW, t->top,
		     t->n, rows);

	y = w->y + w->h - TK_FOOT;
	ui_hairline(x, y, w->w - 28);
	if (left)
		snprintf(buf, sizeof(buf), "%d to do", left);
	else
		strcpy(buf, t->n ? "All done" : "");
	fb_text_f(x, y + 15, buf, FONT_UI, C_TEXT_3);
	ui_button(w->x + w->w - 20 - 100, y + 9, 100, 30, "Clear done", 0,
		  left < t->n, BTN_NORMAL);
	ui_button(w->x + w->w - 20 - 100 - 8 - 68, y + 9, 68, 30, "Delete", 0,
		  t->sel >= 0, BTN_NORMAL);
}

static void tk_add(struct window *w)
{
	struct tasks *t = w->data;

	if (!t->edit[0] || t->n >= TK_MAX)
		return;
	strcpy(t->at[t->n].text, t->edit);
	t->at[t->n].done = 0;
	t->n++;
	t->edit[0] = '\0';
	t->top = t->n;			/* it shows the end, where this is */
	tk_save(t);
}

static void tasks_click(struct window *w, int x, int y, int down, int dbl)
{
	struct tasks *t = w->data;
	int i, by = w->h - TK_FOOT + 9;

	(void)dbl;
	if (!down)
		return;
	if (ui_hit(x, y, w->w - 14 - 60, 14, 60, 32)) {
		tk_add(w);
	} else if (ui_hit(x, y, w->w - 20 - 100, by, 100, 30)) {
		for (i = t->n - 1; i >= 0; i--)
			if (t->at[i].done)
				tk_drop(t, i);
		tk_save(t);
	} else if (ui_hit(x, y, w->w - 20 - 100 - 8 - 68, by, 68, 30)) {
		if (t->sel >= 0) {
			tk_drop(t, t->sel);
			tk_save(t);
		}
	} else if (y >= TK_TOP && y < w->h - TK_FOOT) {
		i = t->top + (y - TK_TOP) / TK_ROW;
		t->sel = i < t->n ? i : -1;
		if (i < t->n && x < 44) {
			t->at[i].done ^= 1;
			tk_save(t);
		}
	}
	gui_damage_body(w);
}

static void tasks_key(struct window *w, int key)
{
	struct tasks *t = w->data;
	int l = (int)strlen(t->edit), rows = tk_rows(w);

	switch (key) {
	case '\n':
		if (l) {
			tk_add(w);
		} else if (t->sel >= 0) {
			t->at[t->sel].done ^= 1;
			tk_save(t);
		}
		break;
	case KEY_UP:
	case KEY_DOWN:
		t->sel += key == KEY_UP ? -1 : 1;
		if (t->sel >= t->n)
			t->sel = t->n - 1;
		if (t->sel < 0)
			t->sel = t->n ? 0 : -1;
		if (t->sel >= 0 && t->sel < t->top)
			t->top = t->sel;
		if (t->sel >= t->top + rows)
			t->top = t->sel - rows + 1;
		break;
	case KEY_DELETE:
		if (t->sel >= 0) {
			tk_drop(t, t->sel);
			tk_save(t);
		}
		break;
	case 22:
		clip_line(t->edit + l, TK_LEN - l);
		break;
	case '\b':
		if (l)
			t->edit[l - 1] = '\0';
		break;
	default:
		if (key < ' ' || key > '~' || l >= TK_LEN - 1)
			return;
		t->edit[l] = (char)key;
		t->edit[l + 1] = '\0';
		break;
	}
	gui_damage_body(w);
}

static void tasks_wheel(struct window *w, int notches)
{
	struct tasks *t = w->data;

	t->top -= notches * cfg(S_WHEEL);
	tk_clamp(w);
	gui_damage_body(w);
}

static void tasks_tick(struct window *w)
{
	struct tasks *t = w->data;
	struct fs_file *f = fs_find(TK_FILE);
	u32 size = f ? f->size : 0;

	if (size == t->size &&
	    (!size || !t->file || !memcmp(t->file, f->data, size)))
		return;
	tk_load(t);
	gui_damage_body(w);
}

static void tasks_closed(struct window *w)
{
	struct tasks *t = w->data;

	if (t && t->file)
		kfree(t->file);
}

void app_tasks(void)
{
	struct window *w = win_named("Tasks");
	struct tasks *t;

	if (w) {
		win_focus(w);
		return;
	}
	w = win_open("Tasks", 0, 0, 400, 430);
	if (!w)
		return;
	t = kcalloc(1, sizeof(*t));
	if (!t) {
		win_close(w);
		return;
	}
	t->sel = -1;
	tk_load(t);
	w->data = t;
	w->min_w = 320;
	w->min_h = 220;
	w->draw = tasks_draw;
	w->click = tasks_click;
	w->key = tasks_key;
	w->wheel = tasks_wheel;
	w->tick = tasks_tick;
	w->tick_ms = 1000;
	w->closed = tasks_closed;
	win_focus(w);
}
