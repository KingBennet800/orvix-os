/* Orvix OS - the rest of the applications
 *
 * Package Manager and Settings are here because they are the two that
 * change the system rather than just running in it: one decides which
 * applications exist, the other decides how all of them look and
 * behave. The small accessories -- Notepad, Paint, Clock, Monitor,
 * Puzzle -- follow, because they are what the Package Manager switches
 * on and off, and it is useful to read the two halves together.
 */
#include "gui.h"


/* ================================================================== *
 * Package Manager
 * ================================================================== */
#define PM_ROW   16
#define PM_ROWS  9
#define PM_LISTH (PM_ROW * PM_ROWS)

struct pm_state {
	int  sel;
	int  top;
	char status[72];
	int  pressed;		/* 0 none, 1 install, 2 remove */
};

static void pm_say(struct pm_state *st, const char *fmt, ...)
{
	__builtin_va_list ap;

	__builtin_va_start(ap, fmt);
	vsnprintf(st->status, sizeof(st->status), fmt, ap);
	__builtin_va_end(ap);
}

static void pm_draw(struct window *w)
{
	struct pm_state *st = w->data;
	int n = pkg_count();
	int lx = w->x + 8, ly = w->y + 26;
	int lw = w->w - 16 - SCROLLBAR_W;
	char buf[96];
	int i;

	ui_label(w->x + 8, w->y + 6, "Available packages", 1);
	snprintf(buf, sizeof(buf), "%d installed, %u KB",
		 pkg_installed_count(), pkg_installed_bytes() / 1024);
	ui_label(w->x + w->w - 8 - fb_text_w(buf, 0), w->y + 6, buf, 0);

	ui_sunken(lx, ly, lw, PM_LISTH);

	for (i = 0; i < PM_ROWS; i++) {
		int idx = st->top + i;
		int ry = ly + i * PM_ROW;
		int sel, inst;
		u32 ink;

		if (idx >= n)
			break;
		sel  = (idx == st->sel);
		inst = pkg_is_installed(idx);
		ink  = sel ? C_WHITE : C_BLACK;

		if (sel)
			fb_fill(lx + 1, ry, lw - 2, PM_ROW, C_BLACK);

		/* a filled box marks an installed package */
		fb_frame(lx + 5, ry + 3, 9, 9, ink);
		if (inst)
			fb_fill(lx + 7, ry + 5, 5, 5, ink);

		fb_text(lx + 20, ry, pkg_name(idx), ink, -1, inst);
		fb_text(lx + 150, ry, pkg_version(idx), ink, -1, 0);
		fb_text(lx + 215, ry, pkg_category(idx),
			sel ? C_WHITE : C_TEXT_2, -1, 0);
	}

	ui_scrollbar(lx + lw + 1, ly, PM_LISTH, st->top, n, PM_ROWS);

	/* details for the selection */
	{
		int dy = ly + PM_LISTH + 10;
		const char *lst[3];
		int ln, k;

		fb_hline(w->x + 8, dy - 4, w->w - 16, C_SEP);

		if (st->sel >= 0 && st->sel < n) {
			fb_text(w->x + 8, dy, pkg_summary(st->sel),
				C_BLACK, -1, 0);
			dy += 17;

			snprintf(buf, sizeof(buf), "%s %s   %u bytes   %s",
				 pkg_name(st->sel), pkg_version(st->sel),
				 pkg_size(st->sel),
				 pkg_is_installed(st->sel) ? "INSTALLED"
							   : "not installed");
			fb_text(w->x + 8, dy, buf, C_TEXT_2, -1, 0);
			dy += 17;

			pkg_deps_of(st->sel, lst, &ln);
			strcpy(buf, "requires: ");
			if (!ln) {
				strcpy(buf + 10, "nothing");
			} else {
				int o = 10;

				for (k = 0; k < ln; k++) {
					int l = (int)strlen(lst[k]);

					if (k) buf[o++] = ' ';
					memcpy(buf + o, lst[k], (size_t)l);
					o += l;
				}
				buf[o] = '\0';
			}
			fb_text(w->x + 8, dy, buf, C_TEXT_2, -1, 0);
			dy += 17;

			pkg_files_of(st->sel, lst, &ln);
			if (ln) {
				int o;

				strcpy(buf, "files: ");
				o = 7;
				for (k = 0; k < ln; k++) {
					int l = (int)strlen(lst[k]);

					if (k) buf[o++] = ' ';
					memcpy(buf + o, lst[k], (size_t)l);
					o += l;
				}
				buf[o] = '\0';
				fb_text(w->x + 8, dy, buf, C_TEXT_2, -1, 0);
			} else if (pkg_app(st->sel) != APP_NONE) {
				snprintf(buf, sizeof(buf),
					 "provides the %s application",
					 apps_title(pkg_app(st->sel)));
				fb_text(w->x + 8, dy, buf, C_TEXT_2, -1, 0);
			}
		}
	}

	/* actions */
	{
		int by = w->y + w->h - 32;
		int inst = st->sel >= 0 && pkg_is_installed(st->sel);

		ui_button(w->x + 8, by, 80, 24, "Install",
			  st->pressed == 1, !inst, !inst);
		ui_button(w->x + 96, by, 80, 24, "Remove",
			  st->pressed == 2, inst, 0);
		fb_text(w->x + 188, by + 5, st->status, C_BLACK, -1, 0);
	}
}

static void pm_do_install(struct pm_state *st)
{
	int r;

	if (st->sel < 0)
		return;
	r = pkg_install(pkg_name(st->sel), NULL);
	if (r == PKG_OK)
		pm_say(st, "installed %s %s", pkg_name(st->sel),
		       pkg_version(st->sel));
	else
		pm_say(st, "%s: %s", pkg_name(st->sel), pkg_strerror(r));
}

static void pm_do_remove(struct pm_state *st)
{
	const char *blocker = NULL;
	int r;

	if (st->sel < 0)
		return;
	r = pkg_remove(pkg_name(st->sel), &blocker);
	if (r == PKG_OK)
		pm_say(st, "removed %s", pkg_name(st->sel));
	else if (r == PKG_EREQUIRED && blocker)
		pm_say(st, "%s is needed by %s", pkg_name(st->sel), blocker);
	else
		pm_say(st, "%s: %s", pkg_name(st->sel), pkg_strerror(r));
}

static void pm_click(struct window *w, int mx, int my, int down, int dbl)
{
	struct pm_state *st = w->data;
	int ly = 26, lw = w->w - 16 - SCROLLBAR_W;
	int by = w->h - 32;

	if (!down) {
		if (st->pressed == 1)
			pm_do_install(st);
		else if (st->pressed == 2)
			pm_do_remove(st);
		st->pressed = 0;
		gui_invalidate();
		return;
	}

	if (ui_hit(mx, my, 8, by, 80, 24)) {
		if (st->sel >= 0 && !pkg_is_installed(st->sel))
			st->pressed = 1;
		gui_invalidate();
		return;
	}
	if (ui_hit(mx, my, 96, by, 80, 24)) {
		if (st->sel >= 0 && pkg_is_installed(st->sel))
			st->pressed = 2;
		gui_invalidate();
		return;
	}

	/* scrollbar arrows */
	if (ui_hit(mx, my, 8 + lw + 1, ly, SCROLLBAR_W, SCROLLBAR_W)) {
		if (st->top > 0)
			st->top--;
		gui_invalidate();
		return;
	}
	if (ui_hit(mx, my, 8 + lw + 1, ly + PM_LISTH - SCROLLBAR_W,
		   SCROLLBAR_W, SCROLLBAR_W)) {
		if (st->top + PM_ROWS < pkg_count())
			st->top++;
		gui_invalidate();
		return;
	}

	if (ui_hit(mx, my, 8, ly, lw, PM_LISTH)) {
		int idx = st->top + (my - ly) / PM_ROW;

		if (idx >= 0 && idx < pkg_count()) {
			st->sel = idx;
			if (dbl) {
				if (pkg_is_installed(idx))
					pm_do_remove(st);
				else
					pm_do_install(st);
			}
		}
		gui_invalidate();
	}
}

static void pm_key(struct window *w, int key)
{
	struct pm_state *st = w->data;
	int n = pkg_count();

	switch (key) {
	case KEY_UP:
		if (st->sel > 0)
			st->sel--;
		break;
	case KEY_DOWN:
		if (st->sel < n - 1)
			st->sel++;
		break;
	case '\n':
		if (pkg_is_installed(st->sel))
			pm_do_remove(st);
		else
			pm_do_install(st);
		break;
	default:
		return;
	}
	if (st->sel < st->top)
		st->top = st->sel;
	if (st->sel >= st->top + PM_ROWS)
		st->top = st->sel - PM_ROWS + 1;
	gui_invalidate();
}

static void pm_wheel(struct window *w, int notches)
{
	struct pm_state *st = w->data;

	st->top -= notches * cfg(S_WHEEL);
	if (st->top < 0)
		st->top = 0;
	if (st->top > pkg_count() - 1)
		st->top = pkg_count() - 1;
	gui_invalidate();
}

void app_packages(void)
{
	struct window *w = win_open("Package Manager", 110, 70,
				    520, 330);
	struct pm_state *st;

	if (!w)
		return;
	st = kcalloc(1, sizeof(*st));
	if (!st) {
		win_close(w);
		return;
	}
	st->sel = 0;
	pm_say(st, "double-click a package to install or remove it");
	w->data = st;
	w->draw = pm_draw;
	w->click = pm_click;
	w->key = pm_key;
	w->wheel = pm_wheel;
	win_focus(w);
}

/* ================================================================== *
 * Settings
 *
 * Categories down the left, controls on the right. Every change is
 * applied immediately -- the panel you are editing repaints in the new
 * theme under your cursor, which is the point of reading the values at
 * draw time rather than caching them.
 * ================================================================== */
#define SET_CATW   136
#define SET_ROW_C  58			/* comfortable */
#define SET_ROW_T  46			/* compact     */

struct settings_state {
	int cat;
	int sel;
	int top;
	int pressed;			/* -2 reset, -1 save, >=0 a row */
	char status[72];
};

static int set_row_h(void)
{
	return cfg(S_DENSITY) ? SET_ROW_T : SET_ROW_C;
}

/* Rows currently listed, in table order, filtered by category. */
static int set_rows(struct settings_state *st, int *out, int max)
{
	int i, n = 0;

	for (i = 0; i < S_COUNT && n < max; i++)
		if (cfg_cat(i) == st->cat)
			out[n++] = i;
	return n;
}

static void set_say(struct settings_state *st, const char *fmt, ...)
{
	__builtin_va_list ap;

	__builtin_va_start(ap, fmt);
	vsnprintf(st->status, sizeof(st->status), fmt, ap);
	__builtin_va_end(ap);
}

/* The control for one row: a switch, a stepper, or a segmented picker. */
static void set_control(int id, int x, int y, int w, int h, int active)
{
	char buf[24];
	int i, n;

	switch (cfg_type(id)) {
	case ST_BOOL: {
		int on = cfg(id);
		int tw = 46, th = 24;
		int tx = x + w - tw, ty = y + (h - th) / 2;

		fb_round_rect_aa(tx, ty, tw, th, th / 2,
				 on ? C_ACCENT : C_CHIP, 255);
		if (!on)
			fb_round_frame_aa(tx, ty, tw, th, th / 2, C_SEP,
					  255, 1);
		fb_circle(on ? tx + tw - th / 2 : tx + th / 2, ty + th / 2,
			  th / 2 - 3, C_WIN, 255);
		break;
	}
	case ST_INT: {
		int bw = 26, th = 26;
		int ty = y + (h - th) / 2;
		int rx = x + w - bw;

		snprintf(buf, sizeof(buf), "%d", cfg(id));
		ui_button(rx, ty, bw, th, "+", 0, cfg(id) < cfg_max(id),
			  BTN_NORMAL);
		ui_button(rx - bw - 46 - 8, ty, bw, th, "-", 0,
			  cfg(id) > cfg_min(id), BTN_NORMAL);
		fb_text_f(rx - 46 - 4 +
			  (46 - fb_text_wf(buf, FONT_UI_BOLD)) / 2,
			  ty + (th - UI_LINE) / 2, buf, FONT_UI_BOLD,
			  active ? C_ACCENT : C_TEXT);
		break;
	}
	default: {				/* segmented picker */
		int th = 26, ty = y + (h - th) / 2;
		int segw, sx;

		n = cfg_nchoices(id);
		if (n < 1) n = 1;
		segw = w / n;
		if (segw > 110) segw = 110;
		sx = x + w - segw * n;

		fb_round_rect_aa(sx, ty, segw * n, th, 3, C_CHIP, 255);
		fb_round_frame_aa(sx, ty, segw * n, th, 3, C_SEP, 255, 1);
		for (i = 0; i < n; i++) {
			const char *c = cfg_choice(id, i);
			int cw = fb_text_wf(c, FONT_UI);
			int on = (cfg(id) == i);

			if (on)
				fb_round_rect_aa(sx + i * segw + 1, ty + 1,
						 segw - 2, th - 2, 2,
						 C_ACCENT, 255);
			fb_text_f(sx + i * segw + (segw - cw) / 2,
				  ty + (th - UI_LINE) / 2, c, FONT_UI,
				  on ? C_WIN : C_TEXT_2);
		}
		break;
	}
	}
}

static void settings_draw(struct window *w)
{
	struct settings_state *st = w->data;
	int rows[S_COUNT], n, i;
	int rh = set_row_h();
	int lx = w->x + SET_CATW;
	int lw = w->w - SET_CATW - 16;
	int ly = w->y + 14;
	int visible = (w->h - 70) / rh;
	char vbuf[24];

	/* categories */
	fb_fill(w->x, w->y, SET_CATW, w->h, C_HEAD);
	fb_fill(w->x + SET_CATW - 1, w->y, 1, w->h, C_SEP);
	ui_eyebrow(w->x + 16, w->y + 14, "SECTION", C_TEXT_3);
	for (i = 0; i < SC_COUNT; i++) {
		int cy = w->y + 40 + i * 34;
		int on = (st->cat == i);

		if (on) {
			fb_fill(w->x, cy, 3, 30, C_ACCENT);
			fb_fill(w->x + 3, cy, SET_CATW - 4, 30, C_WIN);
		}
		fb_text_f(w->x + 16, cy + (30 - UI_LINE) / 2,
			  cfg_cat_name(i), on ? FONT_UI_BOLD : FONT_UI,
			  on ? C_TEXT : C_TEXT_2);
	}

	/* footer actions, pinned to the category column */
	ui_button(w->x + 12, w->y + w->h - 44, 52, 28, "Reset",
		  st->pressed == -2, 1, BTN_NORMAL);
	ui_button(w->x + 70, w->y + w->h - 44, 52, 28, "Save",
		  st->pressed == -1, 1, BTN_NORMAL);

	/* rows */
	n = set_rows(st, rows, S_COUNT);
	if (st->top > n - visible)
		st->top = n - visible;
	if (st->top < 0)
		st->top = 0;

	for (i = st->top; i < n && i < st->top + visible; i++) {
		int id = rows[i];
		int ry = ly + (i - st->top) * rh;
		int on = (id == st->sel);

		if (on)
			fb_fill(lx, ry, lw + 16, rh, C_HEAD_OFF);

		fb_text_f(lx + 8, ry + 8, cfg_label(id), FONT_UI_BOLD,
			  C_TEXT);
		if (!cfg(S_DENSITY))
			fb_text_f(lx + 8, ry + 8 + UI_LINE - 1, cfg_help(id),
				  FONT_UI, C_TEXT_3);

		set_control(id, lx + 8, ry, lw - 16, rh, on);
		ui_hairline(lx + 8, ry + rh - 1, lw);
	}

	if (n > visible)
		ui_scrollbar(w->x + w->w - 10, ly, visible * rh, st->top, n,
			     visible);

	/* status line */
	fb_fill(lx, w->y + w->h - 26, w->w - SET_CATW, 26, C_WIN);
	ui_hairline(lx, w->y + w->h - 26, w->w - SET_CATW);
	fb_text_f(lx + 8, w->y + w->h - 22,
		  st->status[0] ? st->status : cfg_key(st->sel),
		  FONT_UI, C_TEXT_3);
	(void)vbuf;
}

static void settings_click(struct window *w, int mx, int my, int down, int dbl)
{
	struct settings_state *st = w->data;
	int rows[S_COUNT], n, i;
	int rh = set_row_h();
	int lx = SET_CATW, lw = w->w - SET_CATW - 16;
	int ly = 14;
	int visible = (w->h - 70) / rh;
	char vbuf[24];

	(void)dbl;
	if (!down) {
		st->pressed = 0;
		gui_invalidate();
		return;
	}

	/* categories */
	for (i = 0; i < SC_COUNT; i++) {
		if (ui_hit(mx, my, 0, 40 + i * 34, SET_CATW, 30)) {
			st->cat = i;
			st->top = 0;
			set_rows(st, rows, S_COUNT);
			gui_invalidate();
			return;
		}
	}

	if (ui_hit(mx, my, 12, w->h - 44, 52, 28)) {
		cfg_reset_all();
		st->pressed = -2;
		set_say(st, "every setting back to its default");
		gui_invalidate();
		return;
	}
	if (ui_hit(mx, my, 70, w->h - 44, 52, 28)) {
		st->pressed = -1;
		if (cfg_write_file() < 0)
			set_say(st, "could not write settings.conf");
		else
			set_say(st, "written to settings.conf in the ramfs");
		gui_invalidate();
		return;
	}

	n = set_rows(st, rows, S_COUNT);
	for (i = st->top; i < n && i < st->top + visible; i++) {
		int id = rows[i];
		int ry = ly + (i - st->top) * rh;

		if (!ui_hit(mx, my, lx, ry, lw + 16, rh))
			continue;
		st->sel = id;

		switch (cfg_type(id)) {
		case ST_BOOL:
			cfg_set(id, !cfg(id));
			break;
		case ST_INT: {
			int bw = 26;
			int rx = lx + 8 + lw - 16 - bw;

			if (ui_hit(mx, my, rx, ry, bw, rh))
				cfg_bump(id, +1);
			else if (ui_hit(mx, my, rx - bw - 54, ry, bw, rh))
				cfg_bump(id, -1);
			break;
		}
		default: {
			int nc = cfg_nchoices(id);
			int segw = (lw - 16) / (nc ? nc : 1);
			int sx;

			if (segw > 110) segw = 110;
			sx = lx + 8 + lw - 16 - segw * nc;
			if (mx >= sx) {
				int pick = (mx - sx) / segw;

				if (pick >= 0 && pick < nc)
					cfg_set(id, pick);
			}
			break;
		}
		}
		set_say(st, "%s = %s", cfg_key(id),
			cfg_value_text(id, vbuf, sizeof(vbuf)));
		gui_invalidate();
		return;
	}
}

static void settings_key(struct window *w, int key)
{
	struct settings_state *st = w->data;
	int rows[S_COUNT], n, i, pos = 0;
	char vbuf[24];

	n = set_rows(st, rows, S_COUNT);
	for (i = 0; i < n; i++)
		if (rows[i] == st->sel)
			pos = i;

	switch (key) {
	case KEY_UP:    if (pos > 0) st->sel = rows[pos - 1]; break;
	case KEY_DOWN:  if (pos < n - 1) st->sel = rows[pos + 1]; break;
	case KEY_LEFT:  cfg_bump(st->sel, -1); break;
	case KEY_RIGHT: cfg_bump(st->sel, +1); break;
	case '\n':      cfg_bump(st->sel, +1); break;
	case '\t':
		st->cat = (st->cat + 1) % SC_COUNT;
		st->top = 0;
		n = set_rows(st, rows, S_COUNT);
		if (n)
			st->sel = rows[0];
		break;
	default:
		return;
	}
	set_say(st, "%s = %s", cfg_key(st->sel),
		cfg_value_text(st->sel, vbuf, sizeof(vbuf)));
	gui_invalidate();
}

static void settings_wheel(struct window *w, int notches)
{
	struct settings_state *st = w->data;

	st->top -= notches * cfg(S_WHEEL);
	if (st->top < 0)
		st->top = 0;
	gui_invalidate();
}

void app_settings(void)
{
	struct window *w = win_open("Settings", 0, 0, 700, 0);
	struct settings_state *st;

	if (!w)
		return;
	st = kcalloc(1, sizeof(*st));
	if (!st) {
		win_close(w);
		return;
	}
	st->cat = SC_LOOK;
	st->sel = S_THEME;
	set_say(st, "arrow keys adjust, Tab changes section");
	w->data = st;
	w->draw = settings_draw;
	w->click = settings_click;
	w->key = settings_key;
	w->wheel = settings_wheel;
	win_focus(w);
}

/* ================================================================== *
 * Notepad
 *
 * A text editor that writes back to the volume. One screenful of lines
 * kept as a flat buffer with a caret offset, because a line table would
 * have to be rebuilt on every keystroke and the files are small enough
 * that scanning for newlines costs nothing.
 * ================================================================== */
#define NP_MAX  4096
#define NP_PAD  14

struct notepad {
	char name[FS_NAME_MAX];
	char text[NP_MAX];
	int  len;
	int  caret;
	int  top;			/* first line shown */
	int  dirty;
	char status[64];
};

static int np_rows(struct window *w)
{
	int n = (w->h - NP_PAD * 2 - UI_LINE - 6) / UI_LINE;

	return n < 1 ? 1 : n;
}

/* Where a line starts, and how long it is. Everything about the caret
 * is derived from the buffer rather than cached beside it: one source
 * of truth means an edit cannot leave the two disagreeing. */
static int np_line_of(const struct notepad *n, int off)
{
	int i, line = 0;

	for (i = 0; i < off && i < n->len; i++)
		if (n->text[i] == '\n')
			line++;
	return line;
}

static int np_line_start(const struct notepad *n, int line)
{
	int i, cur = 0;

	if (line <= 0)
		return 0;
	for (i = 0; i < n->len; i++)
		if (n->text[i] == '\n' && ++cur == line)
			return i + 1;
	return n->len;
}

static int np_line_end(const struct notepad *n, int start)
{
	int i;

	for (i = start; i < n->len; i++)
		if (n->text[i] == '\n')
			return i;
	return n->len;
}

static int np_lines(const struct notepad *n)
{
	return np_line_of(n, n->len) + 1;
}

static void np_scroll_to_caret(struct window *w)
{
	struct notepad *n = w->data;
	int line = np_line_of(n, n->caret);
	int rows = np_rows(w);

	if (line < n->top)
		n->top = line;
	if (line >= n->top + rows)
		n->top = line - rows + 1;
	if (n->top < 0)
		n->top = 0;
}

static void np_save(struct window *w)
{
	struct notepad *n = w->data;
	if (fs_write(n->name, n->text, (u32)n->len) < 0) {
		snprintf(n->status, sizeof(n->status),
			 "save failed: ramfs is full");
		return;
	}
	n->dirty = 0;
	vol_touch();
	snprintf(n->status, sizeof(n->status), "saved %d bytes to %s",
		 n->len, n->name);
}

static void notepad_draw(struct window *w)
{
	struct notepad *n = w->data;
	int rows = np_rows(w), r;
	int x = w->x + NP_PAD, y = w->y + NP_PAD;
	int cline = np_line_of(n, n->caret);
	int total = np_lines(n);
	char buf[200];

	for (r = 0; r < rows; r++) {
		int line = n->top + r;
		int start, end, len;

		if (line >= total)
			break;
		start = np_line_start(n, line);
		end   = np_line_end(n, start);
		len   = end - start;
		if (len > (int)sizeof(buf) - 1)
			len = (int)sizeof(buf) - 1;

		if (line == cline)
			fb_fill(w->x + 4, y - 2, w->w - 8, UI_LINE + 2,
				C_FIELD);

		memcpy(buf, n->text + start, (size_t)len);
		buf[len] = '\0';
		fb_text_f(x, y, buf, FONT_MONO, C_TEXT);

		/* The caret sits between characters, so it is drawn as a
		 * rule rather than a block: a block would hide the
		 * character it is standing in front of. */
		if (line == cline) {
			int col = n->caret - start;
			char tmp[200];

			if (col > len)
				col = len;
			memcpy(tmp, buf, (size_t)col);
			tmp[col] = '\0';
			fb_fill(x + fb_text_wf(tmp, FONT_MONO), y - 1, 2,
				UI_LINE, C_ACCENT);
		}
		y += UI_LINE;
	}

	ui_hairline(w->x + 4, w->y + w->h - UI_LINE - 8, w->w - 8);
	snprintf(buf, sizeof(buf), "%s%s",
		 n->status[0] ? n->status : "Ctrl-S saves",
		 n->dirty ? "   (modified)" : "");
	fb_text_f(x, w->y + w->h - UI_LINE - 2, buf, FONT_UI, C_TEXT_3);

	ui_scrollbar(w->x + w->w - 18, w->y + NP_PAD, rows * UI_LINE,
		     n->top, total, rows);
}

static void np_insert(struct notepad *n, char c)
{
	if (n->len >= NP_MAX - 1)
		return;
	memmove(n->text + n->caret + 1, n->text + n->caret,
		(size_t)(n->len - n->caret));
	n->text[n->caret++] = c;
	n->len++;
	n->text[n->len] = '\0';
	n->dirty = 1;
	n->status[0] = '\0';
}

static void notepad_key(struct window *w, int key)
{
	struct notepad *n = w->data;
	int line, start, end, col;

	switch (key) {
	case 19:				/* Ctrl-S */
		np_save(w);
		break;
	case '\b':
		if (n->caret > 0) {
			memmove(n->text + n->caret - 1, n->text + n->caret,
				(size_t)(n->len - n->caret));
			n->caret--;
			n->len--;
			n->text[n->len] = '\0';
			n->dirty = 1;
			n->status[0] = '\0';
		}
		break;
	case KEY_DELETE:
		if (n->caret < n->len) {
			memmove(n->text + n->caret, n->text + n->caret + 1,
				(size_t)(n->len - n->caret - 1));
			n->len--;
			n->text[n->len] = '\0';
			n->dirty = 1;
			n->status[0] = '\0';
		}
		break;
	case KEY_LEFT:
		if (n->caret > 0)
			n->caret--;
		break;
	case KEY_RIGHT:
		if (n->caret < n->len)
			n->caret++;
		break;
	case KEY_UP:
	case KEY_DOWN:
		/* Keep the column across a vertical move, clamped to the
		 * length of the line being moved to -- which is what makes
		 * walking down a ragged file feel right. */
		line  = np_line_of(n, n->caret);
		start = np_line_start(n, line);
		col   = n->caret - start;
		line += (key == KEY_DOWN) ? 1 : -1;
		if (line < 0 || line >= np_lines(n))
			break;
		start = np_line_start(n, line);
		end   = np_line_end(n, start);
		n->caret = start + (col < end - start ? col : end - start);
		break;
	case KEY_HOME:
		n->caret = np_line_start(n, np_line_of(n, n->caret));
		break;
	case KEY_END:
		n->caret = np_line_end(n,
				np_line_start(n, np_line_of(n, n->caret)));
		break;
	case KEY_PGUP:
		n->top -= np_rows(w) - 1;
		if (n->top < 0)
			n->top = 0;
		n->caret = np_line_start(n, n->top);
		break;
	case KEY_PGDN:
		n->top += np_rows(w) - 1;
		if (n->top > np_lines(n) - 1)
			n->top = np_lines(n) - 1;
		n->caret = np_line_start(n, n->top);
		break;
	case '\n':
		np_insert(n, '\n');
		break;
	case '\t':
		np_insert(n, ' ');
		np_insert(n, ' ');
		break;
	default:
		if (key >= 0x20 && key < 0x7f)
			np_insert(n, (char)key);
		break;
	}
	np_scroll_to_caret(w);
	gui_invalidate();
}

static void notepad_click(struct window *w, int x, int y, int down, int dbl)
{
	struct notepad *n = w->data;
	int line, start, end, col;

	(void)dbl;
	if (!down)
		return;
	line = n->top + (y - NP_PAD) / UI_LINE;
	if (line < 0)
		line = 0;
	if (line > np_lines(n) - 1)
		line = np_lines(n) - 1;
	start = np_line_start(n, line);
	end   = np_line_end(n, start);

	/* Find the character boundary nearest the click by measuring
	 * prefixes: the font is proportional in general, and measuring is
	 * the only way that works for the mono face too. */
	for (col = 0; col < end - start; col++) {
		char tmp[200];
		int len = col + 1;

		if (len > (int)sizeof(tmp) - 1)
			break;
		memcpy(tmp, n->text + start, (size_t)len);
		tmp[len] = '\0';
		if (fb_text_wf(tmp, FONT_MONO) > x - NP_PAD)
			break;
	}
	n->caret = start + col;
	gui_invalidate();
}

static void notepad_wheel(struct window *w, int notches)
{
	struct notepad *n = w->data;

	n->top -= notches * cfg(S_WHEEL);
	if (n->top > np_lines(n) - 1)
		n->top = np_lines(n) - 1;
	if (n->top < 0)
		n->top = 0;
	gui_invalidate();
}

void app_notepad(const char *name)
{
	static int untitled = 1;
	struct window *w;
	struct notepad *n;
	char title[FS_NAME_MAX];

	if (name) {
		strzcpy(title, name, sizeof(title));
	} else {
		snprintf(title, sizeof(title), "untitled%d.txt", untitled);
		untitled++;
	}

	w = win_open(title, 0, 0, 520, 380);
	if (!w)
		return;
	n = kcalloc(1, sizeof(*n));
	if (!n) {
		win_close(w);
		return;
	}
	strzcpy(n->name, title, sizeof(n->name));

	if (name) {
		struct fs_file *f = fs_find(name);

		if (f) {
			u32 len = f->size;

			if (len > NP_MAX - 1)
				len = NP_MAX - 1;
			memcpy(n->text, f->data, len);
			n->len = (int)len;
		}
	}
	n->text[n->len] = '\0';

	w->data = n;
	w->draw = notepad_draw;
	w->key = notepad_key;
	w->click = notepad_click;
	w->wheel = notepad_wheel;
	win_focus(w);
}

/* ================================================================== *
 * Puzzle - the sliding fifteen
 *
 * Shuffled by walking the blank at random rather than by permuting the
 * tiles, because half of all permutations of a fifteen puzzle cannot be
 * solved, and a board that cannot be solved is indistinguishable from a
 * bug in the move checker.
 * ================================================================== */
#define PZ_N    4
#define PZ_PAD  16
#define PZ_FOOT 44

struct puzzle {
	u8  cell[PZ_N * PZ_N];		/* 0 is the blank */
	int moves;
	int solved;
	u32 seed;
};

static u32 pz_rand(struct puzzle *p)
{
	/* The usual 32-bit xorshift. The RTC seconds seed it, so two
	 * games in the same second start the same way; nobody has ever
	 * minded. */
	p->seed ^= p->seed << 13;
	p->seed ^= p->seed >> 17;
	p->seed ^= p->seed << 5;
	return p->seed;
}

static int pz_blank(struct puzzle *p)
{
	int i;

	for (i = 0; i < PZ_N * PZ_N; i++)
		if (!p->cell[i])
			return i;
	return PZ_N * PZ_N - 1;
}

static int pz_check(struct puzzle *p)
{
	int i;

	for (i = 0; i < PZ_N * PZ_N - 1; i++)
		if (p->cell[i] != i + 1)
			return 0;
	return p->cell[PZ_N * PZ_N - 1] == 0;
}

/* Slide the tile at `idx` into the blank, if it is next to it. */
static int pz_move(struct puzzle *p, int idx)
{
	int b = pz_blank(p);
	int bx = b % PZ_N, by = b / PZ_N;
	int ix = idx % PZ_N, iy = idx / PZ_N;
	int dx = ix > bx ? ix - bx : bx - ix;
	int dy = iy > by ? iy - by : by - iy;

	if (dx + dy != 1)
		return 0;
	p->cell[b] = p->cell[idx];
	p->cell[idx] = 0;
	return 1;
}

static void pz_shuffle(struct puzzle *p)
{
	int i;

	for (i = 0; i < PZ_N * PZ_N - 1; i++)
		p->cell[i] = (u8)(i + 1);
	p->cell[PZ_N * PZ_N - 1] = 0;

	/* Walking the blank keeps the board solvable by construction. */
	for (i = 0; i < 600; i++) {
		int b = pz_blank(p);
		int dir = (int)(pz_rand(p) % 4);
		int bx = b % PZ_N, by = b / PZ_N;
		int nx = bx + (dir == 0) - (dir == 1);
		int ny = by + (dir == 2) - (dir == 3);

		if (nx < 0 || nx >= PZ_N || ny < 0 || ny >= PZ_N)
			continue;
		pz_move(p, ny * PZ_N + nx);
	}
	p->moves = 0;
	p->solved = pz_check(p);
}

static int pz_tile(struct window *w)
{
	int aw = w->w - PZ_PAD * 2;
	int ah = w->h - PZ_PAD * 2 - PZ_FOOT;
	int side = aw < ah ? aw : ah;

	return side / PZ_N;
}

static void puzzle_draw(struct window *w)
{
	struct puzzle *p = w->data;
	int t = pz_tile(w);
	int ox = w->x + (w->w - t * PZ_N) / 2;
	int oy = w->y + PZ_PAD;
	char buf[16];
	int i;

	for (i = 0; i < PZ_N * PZ_N; i++) {
		int x = ox + (i % PZ_N) * t;
		int y = oy + (i / PZ_N) * t;

		if (!p->cell[i]) {
			ui_sunken(x + 3, y + 3, t - 6, t - 6);
			continue;
		}
		fb_round_rect_aa(x + 3, y + 3, t - 6, t - 6, 6,
				 p->solved ? C_ACCENT : C_CHIP, 255);
		snprintf(buf, sizeof(buf), "%d", p->cell[i]);
		fb_text_f(x + (t - fb_text_wf(buf, FONT_TITLE)) / 2,
			  y + (t - fb_font_line(FONT_TITLE)) / 2, buf,
			  FONT_TITLE, p->solved ? C_WHITE : C_TEXT);
	}

	{
		int fy = w->y + w->h - PZ_FOOT + 10;

		if (p->solved)
			fb_text_f(w->x + PZ_PAD, fy, "Solved", FONT_UI_BOLD,
				  C_ACCENT);
		else {
			snprintf(buf, sizeof(buf), "%d moves", p->moves);
			fb_text_f(w->x + PZ_PAD, fy, buf, FONT_UI, C_TEXT_3);
		}
		ui_button(w->x + w->w - PZ_PAD - 92, fy - 6, 92, 30,
			  "Shuffle", 0, 1, BTN_NORMAL);
	}
}

static void puzzle_click(struct window *w, int x, int y, int down, int dbl)
{
	struct puzzle *p = w->data;
	int t = pz_tile(w);
	int ox = (w->w - t * PZ_N) / 2;
	int gx, gy;

	(void)dbl;
	if (!down)
		return;

	if (ui_hit(x, y, w->w - PZ_PAD - 92, w->h - PZ_FOOT + 4, 92, 30)) {
		pz_shuffle(p);
		gui_invalidate();
		return;
	}

	gx = (x - ox) / t;
	gy = (y - PZ_PAD) / t;
	if (x < ox || gx < 0 || gx >= PZ_N || gy < 0 || gy >= PZ_N)
		return;
	if (pz_move(p, gy * PZ_N + gx)) {
		p->moves++;
		p->solved = pz_check(p);
		gui_invalidate();
	}
}

/* Arrow keys move the blank, which is the opposite of moving a tile:
 * pressing Left means "slide the tile on the blank's right leftwards". */
static void puzzle_key(struct window *w, int key)
{
	struct puzzle *p = w->data;
	int b = pz_blank(p);
	int bx = b % PZ_N, by = b / PZ_N;
	int nx = bx, ny = by;

	switch (key) {
	case KEY_LEFT:  nx = bx + 1; break;
	case KEY_RIGHT: nx = bx - 1; break;
	case KEY_UP:    ny = by + 1; break;
	case KEY_DOWN:  ny = by - 1; break;
	case ' ':
		pz_shuffle(p);
		gui_invalidate();
		return;
	default:
		return;
	}
	if (nx < 0 || nx >= PZ_N || ny < 0 || ny >= PZ_N)
		return;
	if (pz_move(p, ny * PZ_N + nx)) {
		p->moves++;
		p->solved = pz_check(p);
		gui_invalidate();
	}
}

void app_puzzle(void)
{
	struct window *w = win_open("Puzzle", 0, 0, 360, 420);
	struct puzzle *p;
	struct rtc_time t;

	if (!w)
		return;
	p = kcalloc(1, sizeof(*p));
	if (!p) {
		win_close(w);
		return;
	}
	rtc_read(&t);
	p->seed = (u32)(t.sec * 7919 + t.min * 104729 + timer_ms() + 1);
	pz_shuffle(p);
	w->data = p;
	w->min_w = 260;
	w->min_h = 300;
	w->draw = puzzle_draw;
	w->click = puzzle_click;
	w->key = puzzle_key;
	win_focus(w);
}

/* ================================================================== *
 * Clock
 *
 * An analogue face driven by the CMOS RTC, with the date and a digital
 * readout underneath. It ticks once a second through the window
 * manager's tick callback rather than redrawing the whole desktop.
 * ================================================================== */
#define CL_FOOT 62

static void clock_tick(struct window *w) { gui_damage_win(w); }

/* Where a point at radius `r` and `num/den` of a turn clockwise from
 * twelve o'clock lands.
 *
 * A sixty-step sine table would be the obvious thing; this is a quarter
 * turn of one, mirrored, which is the same numbers in a quarter of the
 * space. The kernel's own code is built -mgeneral-regs-only and has no
 * floating point in it at all, so the trigonometry is a table.
 */
static void cl_point(int cx, int cy, int r, int num, int den,
		     int *ox, int *oy)
{
	static const s16 sin60[16] = {
		0, 105, 208, 309, 407, 500, 588, 669,
		743, 809, 866, 914, 951, 978, 995, 1000
	};
	int step = num * 60 / den;
	int q = step % 15, quad = (step / 15) % 4;
	int sn, cs;

	switch (quad) {
	case 0:  sn =  sin60[q];      cs =  sin60[15 - q]; break;
	case 1:  sn =  sin60[15 - q]; cs = -sin60[q];      break;
	case 2:  sn = -sin60[q];      cs = -sin60[15 - q]; break;
	default: sn = -sin60[15 - q]; cs =  sin60[q];      break;
	}

	*ox = cx + sn * r / 1000;
	*oy = cy - cs * r / 1000;
}

/* A hand: a line from the centre out to `r`. */
static void cl_hand(int cx, int cy, int r, int num, int den, int thick,
		    u32 color)
{
	int x, y;

	cl_point(cx, cy, r, num, den, &x, &y);
	fb_line(cx, cy, x, y, thick, color, 255);
}

/* An hour mark: a short tick at the rim, between two radii. Drawn as a
 * segment rather than as a long line with the inner part painted over,
 * because painting over an anti-aliased line leaves the line. */
static void cl_tick(int cx, int cy, int inner, int outer, int num, int den,
		    int thick, u32 color)
{
	int x0, y0, x1, y1;

	cl_point(cx, cy, inner, num, den, &x0, &y0);
	cl_point(cx, cy, outer, num, den, &x1, &y1);
	fb_line(x0, y0, x1, y1, thick, color, 255);
}

static void clock_draw(struct window *w)
{
	struct rtc_time t;
	int cx = w->x + w->w / 2;
	int face = (w->w < w->h - CL_FOOT ? w->w : w->h - CL_FOOT) - 36;
	int cy = w->y + 18 + face / 2;
	int r = face / 2;
	char buf[32];
	int i;

	rtc_read(&t);

	fb_circle(cx, cy, r, C_SEP, 255);
	fb_circle(cx, cy, r - 2, C_WIN, 255);

	/* Twelve marks, the quarters longer and darker. No numerals: at
	 * this size they would be three pixels tall and read as dirt. */
	for (i = 0; i < 12; i++) {
		int quarter = (i % 3 == 0);

		cl_tick(cx, cy, r - (quarter ? 16 : 9), r - 5, i, 12,
			quarter ? 3 : 2,
			quarter ? C_TEXT_2 : C_TEXT_3);
	}

	cl_hand(cx, cy, r * 55 / 100, (t.hour % 12) * 60 + t.min, 720, 5,
		C_TEXT);
	cl_hand(cx, cy, r * 80 / 100, t.min, 60, 3, C_TEXT);
	if (cfg(S_SECONDS))
		cl_hand(cx, cy, r * 88 / 100, t.sec, 60, 2, C_ACCENT);
	fb_circle(cx, cy, 4, C_TEXT, 255);
	fb_circle(cx, cy, 2, C_WIN, 255);

	{
		int hh = t.hour;
		int y = w->y + w->h - CL_FOOT + 8;

		if (!cfg(S_CLOCK24)) {
			hh = hh % 12;
			if (!hh)
				hh = 12;
		}
		if (cfg(S_SECONDS))
			snprintf(buf, sizeof(buf), "%02u:%02u:%02u%s",
				 hh, t.min, t.sec,
				 cfg(S_CLOCK24) ? ""
				 : (t.hour < 12 ? " am" : " pm"));
		else
			snprintf(buf, sizeof(buf), "%02u:%02u%s",
				 hh, t.min,
				 cfg(S_CLOCK24) ? ""
				 : (t.hour < 12 ? " am" : " pm"));
		fb_text_f(cx - fb_text_wf(buf, FONT_TITLE) / 2, y, buf,
			  FONT_TITLE, C_TEXT);

		snprintf(buf, sizeof(buf), "%04u-%02u-%02u",
			 t.year, t.month, t.day);
		fb_text_f(cx - fb_text_wf(buf, FONT_UI) / 2, y + 30, buf,
			  FONT_UI, C_TEXT_3);
	}
}

void app_clock(void)
{
	struct window *w = win_open("Clock", 0, 0, 300, 380);

	if (!w)
		return;
	w->min_w = 220;
	w->min_h = 280;
	w->draw = clock_draw;
	w->tick = clock_tick;
	w->tick_ms = 1000;
	win_focus(w);
}

/* ================================================================== *
 * Paint - a one-bit drawing pad
 *
 * One bit per pixel in a fixed-size bitmap, scaled to whatever the
 * window is. One bit rather than colour because the point is the
 * plumbing -- a drawing surface, a tool, a pointer that tracks between
 * events -- and a palette would add nothing to any of it.
 * ================================================================== */
#define PT_W    240
#define PT_H    160
#define PT_TOOL 44

struct paint {
	u8  bits[PT_W * PT_H / 8];
	int tool;			/* 0 pencil, 1 eraser */
	int drawing;
	int last_x, last_y;		/* in bitmap coordinates */
};

static void pt_set(struct paint *p, int x, int y, int on)
{
	int i;

	if (x < 0 || y < 0 || x >= PT_W || y >= PT_H)
		return;
	i = y * PT_W + x;
	if (on)
		p->bits[i >> 3] |= (u8)(1u << (i & 7));
	else
		p->bits[i >> 3] &= (u8)~(1u << (i & 7));
}

static int pt_get(const struct paint *p, int x, int y)
{
	int i = y * PT_W + x;

	return (p->bits[i >> 3] >> (i & 7)) & 1;
}

/* A line between two pointer samples, because the mouse reports
 * position rather than every pixel it passed over: without this,
 * drawing quickly leaves a dotted line. */
static void pt_stroke(struct paint *p, int x0, int y0, int x1, int y1)
{
	int dx = x1 > x0 ? x1 - x0 : x0 - x1;
	int dy = y1 > y0 ? y1 - y0 : y0 - y1;
	int sx = x0 < x1 ? 1 : -1;
	int sy = y0 < y1 ? 1 : -1;
	int err = dx - dy;
	int on = (p->tool == 0);

	for (;;) {
		/* Two pixels wide: one-pixel strokes vanish once the
		 * bitmap is scaled down to fit a small window. */
		pt_set(p, x0, y0, on);
		pt_set(p, x0 + 1, y0, on);
		pt_set(p, x0, y0 + 1, on);
		pt_set(p, x0 + 1, y0 + 1, on);

		if (x0 == x1 && y0 == y1)
			return;
		if (err * 2 > -dy) { err -= dy; x0 += sx; }
		if (err * 2 <  dx) { err += dx; y0 += sy; }
	}
}

static void pt_area(struct window *w, int *ax, int *ay, int *aw, int *ah)
{
	int iw = w->w - 24;
	int ih = w->h - PT_TOOL - 24;
	int scale = iw / PT_W;
	int sv = ih / PT_H;

	if (sv < scale)
		scale = sv;
	if (scale < 1)
		scale = 1;
	*aw = PT_W * scale;
	*ah = PT_H * scale;
	*ax = w->x + (w->w - *aw) / 2;
	*ay = w->y + 12;
}

static void paint_draw(struct window *w)
{
	struct paint *p = w->data;
	int ax, ay, aw, ah, scale, x, y;

	pt_area(w, &ax, &ay, &aw, &ah);
	scale = aw / PT_W;

	fb_fill(ax, ay, aw, ah, C_WHITE);
	for (y = 0; y < PT_H; y++)
		for (x = 0; x < PT_W; x++)
			if (pt_get(p, x, y))
				fb_fill(ax + x * scale, ay + y * scale,
					scale, scale, RGB(0x20, 0x20, 0x26));
	fb_round_frame_aa(ax - 1, ay - 1, aw + 2, ah + 2, 2, C_SEP, 255, 1);

	{
		int by = w->y + w->h - PT_TOOL + 6;

		ui_button(w->x + 12, by, 84, 30, "Pencil",
			  p->tool == 0, 1,
			  p->tool == 0 ? BTN_PRIMARY : BTN_NORMAL);
		ui_button(w->x + 102, by, 84, 30, "Eraser",
			  p->tool == 1, 1,
			  p->tool == 1 ? BTN_PRIMARY : BTN_NORMAL);
		ui_button(w->x + w->w - 96, by, 84, 30, "Clear", 0, 1,
			  BTN_NORMAL);
	}
}

static void paint_click(struct window *w, int x, int y, int down, int dbl)
{
	struct paint *p = w->data;
	int ax, ay, aw, ah, scale;
	int by = w->h - PT_TOOL + 6;

	(void)dbl;
	if (!down) {
		p->drawing = 0;
		return;
	}

	if (ui_hit(x, y, 12, by, 84, 30))   { p->tool = 0; gui_invalidate(); return; }
	if (ui_hit(x, y, 102, by, 84, 30))  { p->tool = 1; gui_invalidate(); return; }
	if (ui_hit(x, y, w->w - 96, by, 84, 30)) {
		memset(p->bits, 0, sizeof(p->bits));
		gui_invalidate();
		return;
	}

	pt_area(w, &ax, &ay, &aw, &ah);
	scale = aw / PT_W;
	ax -= w->x;
	ay -= w->y;
	if (!ui_hit(x, y, ax, ay, aw, ah))
		return;

	p->drawing = 1;
	p->last_x = (x - ax) / scale;
	p->last_y = (y - ay) / scale;
	pt_stroke(p, p->last_x, p->last_y, p->last_x, p->last_y);
	gui_damage_win(w);
}

static void paint_motion(struct window *w, int x, int y)
{
	struct paint *p = w->data;
	int ax, ay, aw, ah, scale, bx, by;

	if (!p->drawing)
		return;
	pt_area(w, &ax, &ay, &aw, &ah);
	scale = aw / PT_W;
	ax -= w->x;
	ay -= w->y;

	bx = (x - ax) / scale;
	by = (y - ay) / scale;
	pt_stroke(p, p->last_x, p->last_y, bx, by);
	p->last_x = bx;
	p->last_y = by;
	gui_damage_win(w);
}

void app_paint(void)
{
	struct window *w = win_open("Paint", 0, 0, 520, 400);
	struct paint *p;

	if (!w)
		return;
	p = kcalloc(1, sizeof(*p));
	if (!p) {
		win_close(w);
		return;
	}
	w->data = p;
	w->min_w = PT_W + 24;
	w->min_h = PT_H + PT_TOOL + 24;
	w->draw = paint_draw;
	w->click = paint_click;
	w->motion = paint_motion;
	win_focus(w);
}

/* ================================================================== *
 * Monitor
 *
 * What the machine is doing, sampled once a second. The heap graph is
 * the point of it: a kernel with no virtual memory and no swap will
 * simply stop when the heap is gone, and a line going steadily upwards
 * is the only warning there is.
 * ================================================================== */
#define MN_SAMPLES 120
#define MN_PAD     16

struct monitor {
	u16 heap[MN_SAMPLES];		/* KiB, one per second */
	int n;
	int peak;
	u32 last;
};

static void monitor_tick(struct window *w)
{
	struct monitor *m = w->data;
	int kb = (int)(heap_used() / 1024);
	int i;

	if (m->n == MN_SAMPLES) {
		for (i = 1; i < MN_SAMPLES; i++)
			m->heap[i - 1] = m->heap[i];
		m->n--;
	}
	m->heap[m->n++] = (u16)kb;
	if (kb > m->peak)
		m->peak = kb;
	gui_damage_win(w);
}

static void monitor_draw(struct window *w)
{
	struct monitor *m = w->data;
	char buf[72];
	int x = w->x + MN_PAD, cw = w->w - MN_PAD * 2;
	int y = w->y + MN_PAD;
	u32 up = timer_ms() / 1000;
	int gh, i;

	snprintf(buf, sizeof(buf), "Uptime  %u:%02u:%02u",
		 up / 3600, (up / 60) % 60, up % 60);
	fb_text_f(x, y, buf, FONT_MONO, C_TEXT);
	y += UI_LINE + 2;
	snprintf(buf, sizeof(buf), "Heap    %u of %u KB used",
		 heap_used() / 1024, heap_total() / 1024);
	fb_text_f(x, y, buf, FONT_MONO, C_TEXT);
	y += UI_LINE + 2;
	snprintf(buf, sizeof(buf), "Memory  %u of %u MB used",
		 mem_used_kb() / 1024, mem_total_kb() / 1024);
	fb_text_f(x, y, buf, FONT_MONO, C_TEXT);
	y += UI_LINE + 2;
	snprintf(buf, sizeof(buf), "Packages  %d installed, %u KB",
		 pkg_installed_count(), pkg_installed_bytes() / 1024);
	fb_text_f(x, y, buf, FONT_MONO, C_TEXT_2);
	y += UI_LINE + 2;
	snprintf(buf, sizeof(buf), "Files     %d in ramfs", fs_count());
	fb_text_f(x, y, buf, FONT_MONO, C_TEXT_2);
	y += UI_LINE + 14;

	/* The graph takes whatever vertical room is left. */
	gh = w->y + w->h - MN_PAD - UI_LINE - 8 - y;
	if (gh < 40)
		gh = 40;
	ui_sunken(x, y, cw, gh);

	if (m->n > 1 && m->peak > 0) {
		int scale = m->peak;
		int step = cw > MN_SAMPLES ? cw / MN_SAMPLES : 1;

		/* A faint rule at the peak, so the shape has something to
		 * be read against. */
		fb_fill(x + 1, y + 2, cw - 2, 1, C_SEP);

		for (i = 1; i < m->n; i++) {
			int x0 = x + 1 + (i - 1) * step;
			int x1 = x + 1 + i * step;
			int y0 = y + gh - 2 - m->heap[i - 1] * (gh - 4) / scale;
			int y1 = y + gh - 2 - m->heap[i] * (gh - 4) / scale;

			if (x1 > x + cw - 2)
				break;
			fb_line(x0, y0, x1, y1, 2, C_ACCENT, 255);
		}
	} else {
		fb_text_f(x + 10, y + gh / 2 - UI_LINE / 2,
			  "sampling...", FONT_UI, C_TEXT_3);
	}

	snprintf(buf, sizeof(buf), "heap, 1 sample/s   peak %d KB", m->peak);
	fb_text_f(x, w->y + w->h - MN_PAD - UI_LINE + 4, buf, FONT_UI,
		  C_TEXT_3);
}

void app_monitor(void)
{
	struct window *w = win_open("Monitor", 0, 0, 480, 400);
	struct monitor *m;

	if (!w)
		return;
	m = kcalloc(1, sizeof(*m));
	if (!m) {
		win_close(w);
		return;
	}
	m->peak = (int)(heap_used() / 1024);
	w->data = m;
	w->min_w = 360;
	w->min_h = 300;
	w->draw = monitor_draw;
	w->tick = monitor_tick;
	w->tick_ms = 1000;
	win_focus(w);
}
