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
#include "opk.h"


/* ================================================================== *
 * Package Manager
 * ================================================================== */
#define PM_ROW   28
#define PM_PAD   16
#define PM_TOP   42			/* where the list starts  */
#define PM_INFO  (UI_LINE * 4 + 22)	/* the selection, spelled out */
#define PM_FOOT  50
#define PM_BTN_W 84
#define PM_BTN_H 30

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

/* As many rows as the window has room for. */
static int pm_rows(const struct window *w)
{
	int n = (w->h - PM_TOP - PM_INFO - PM_FOOT) / PM_ROW;

	return n < 1 ? 1 : n;
}

static int pm_max_top(const struct window *w)
{
	int n = pkg_count() - pm_rows(w);

	return n < 0 ? 0 : n;
}

/* "requires  a, b, c" -- or whatever it says when there is nothing. */
static void pm_join(char *out, int size, const char *const *list, int n,
		    const char *none)
{
	int i, o = 0;

	if (!n)
		strzcpy(out, none, (size_t)size);
	for (i = 0; i < n && o < size; i++)
		o += snprintf(out + o, (size_t)(size - o), "%s%s",
			      i ? ", " : "", list[i]);
}

static void pm_fact(struct window *w, int y, const char *name,
		    const char *value)
{
	fb_text_f(w->x + PM_PAD, y, name, FONT_UI, C_TEXT_3);
	ui_text_fit(w->x + PM_PAD + 76, y, w->w - PM_PAD * 2 - 76, value,
		    FONT_UI, C_TEXT_2);
}

static void pm_draw(struct window *w)
{
	struct pm_state *st = w->data;
	int n = pkg_count(), rows = pm_rows(w);
	int ly = w->y + PM_TOP, i;
	int right = w->x + w->w - PM_PAD - SCROLLBAR_W;
	char buf[128];

	/* Packages come and go behind this window's back too. */
	if (st->sel >= n)
		st->sel = n - 1;
	if (st->top > pm_max_top(w))
		st->top = pm_max_top(w);

	ui_eyebrow(w->x + PM_PAD, w->y + 12, "PACKAGES", C_TEXT_3);
	snprintf(buf, sizeof(buf), "%d of %d installed, %u KB",
		 pkg_installed_count(), n, pkg_installed_bytes() / 1024);
	fb_text_f(w->x + w->w - PM_PAD - fb_text_wf(buf, FONT_UI), w->y + 12,
		  buf, FONT_UI, C_TEXT_2);
	ui_hairline(w->x, ly - 1, w->w);

	for (i = 0; i < rows && st->top + i < n; i++) {
		int idx = st->top + i;
		int ry = ly + i * PM_ROW, ty = ry + (PM_ROW - UI_LINE) / 2;
		int inst = pkg_is_installed(idx);
		const char *state = inst ? "Installed" : "Not installed";

		/* The same selection Settings uses: a mark in the accent
		 * and a tint, so the text keeps its own colours. */
		if (idx == st->sel) {
			fb_fill(w->x, ry, w->w, PM_ROW, C_HEAD);
			fb_fill(w->x, ry, 3, PM_ROW, C_ACCENT);
		}
		fb_text_f(w->x + PM_PAD, ty, pkg_name(idx),
			  inst ? FONT_UI_BOLD : FONT_UI, C_TEXT);
		fb_text_f(w->x + PM_PAD + 150, ty, pkg_version(idx), FONT_UI,
			  C_TEXT_2);
		fb_text_f(w->x + PM_PAD + 220, ty, pkg_category(idx), FONT_UI,
			  C_TEXT_2);
		fb_text_f(right - fb_text_wf(state, FONT_UI), ty, state,
			  FONT_UI, inst ? C_TEXT : C_TEXT_3);
	}
	ui_scrollbar(w->x + w->w - SCROLLBAR_W, ly, rows * PM_ROW, st->top, n,
		     rows);

	/* ---- the selection ---- */
	{
		int y = w->y + w->h - PM_FOOT - PM_INFO;
		const char *lst[8];
		int ln;

		ui_hairline(w->x, y, w->w);
		y += 11;
		ui_text_fit(w->x + PM_PAD, y, w->w - PM_PAD * 2,
			    pkg_summary(st->sel), FONT_UI_BOLD, C_TEXT);
		y += UI_LINE;

		snprintf(buf, sizeof(buf), "%u bytes", pkg_size(st->sel));
		pm_fact(w, y, "Size", buf);
		y += UI_LINE;

		pkg_deps_of(st->sel, lst, &ln);
		pm_join(buf, sizeof(buf), lst, ln, "nothing else");
		pm_fact(w, y, "Needs", buf);
		y += UI_LINE;

		pkg_files_of(st->sel, lst, &ln);
		if (!ln && pkg_app(st->sel) != APP_NONE)
			snprintf(buf, sizeof(buf), "the %s application",
				 apps_title(pkg_app(st->sel)));
		else
			pm_join(buf, sizeof(buf), lst, ln, "no files");
		pm_fact(w, y, "Provides", buf);
	}

	/* ---- what to do with it ---- */
	{
		int y = w->y + w->h - PM_FOOT;
		int by = y + (PM_FOOT - PM_BTN_H) / 2;
		int inst = pkg_is_installed(st->sel);
		int tx = w->x + PM_PAD + (PM_BTN_W + 8) * 2 + 8;

		fb_fill(w->x, y, w->w, PM_FOOT, C_HEAD_OFF);
		ui_hairline(w->x, y, w->w);
		ui_button(w->x + PM_PAD, by, PM_BTN_W, PM_BTN_H, "Install",
			  st->pressed == 1, !inst, BTN_PRIMARY);
		ui_button(w->x + PM_PAD + PM_BTN_W + 8, by, PM_BTN_W, PM_BTN_H,
			  "Remove", st->pressed == 2, inst, BTN_NORMAL);
		ui_text_fit(tx, by + (PM_BTN_H - UI_LINE) / 2,
			    w->x + w->w - GRIP - tx, st->status, FONT_UI,
			    C_TEXT_2);
	}
}

static void pm_do_install(struct pm_state *st)
{
	int r;

	if (st->sel < 0)
		return;
	r = pkg_install(pkg_name(st->sel), NULL);
	if (r == PKG_OK)
		pm_say(st, "Installed %s %s", pkg_name(st->sel),
		       pkg_version(st->sel));
	else
		pm_say(st, "%s: %s", pkg_name(st->sel), pkg_strerror(r));
}

static void pm_do_remove(struct pm_state *st)
{
	const char *blocker = NULL;
	char name[24];
	int r;

	if (st->sel < 0)
		return;
	strzcpy(name, pkg_name(st->sel), sizeof(name));
	r = pkg_remove(name, &blocker);
	if (r == PKG_OK) {
		/* One that was added is gone from the list altogether. */
		if (st->sel >= pkg_count())
			st->sel = pkg_count() - 1;
		pm_say(st, "Removed %s", name);
	} else if (r == PKG_EREQUIRED && blocker)
		pm_say(st, "%s is needed by %s", name, blocker);
	else
		pm_say(st, "%s: %s", name, pkg_strerror(r));
}

/* Twice on a package: install it, or, if there is something to open, open
 * it. Never remove one that would have to be found again. */
static void pm_do_twice(struct pm_state *st)
{
	if (!pkg_is_installed(st->sel))
		pm_do_install(st);
	else if (!pkg_is_added(st->sel))
		pm_do_remove(st);
	else if (!pkg_launch(pkg_name(st->sel)))
		pm_say(st, "Installed. It has no program to open");
}

static void pm_click(struct window *w, int mx, int my, int down, int dbl)
{
	struct pm_state *st = w->data;
	int by = w->h - PM_FOOT + (PM_FOOT - PM_BTN_H) / 2;
	int rows = pm_rows(w);

	if (!down) {
		if (st->pressed == 1)
			pm_do_install(st);
		else if (st->pressed == 2)
			pm_do_remove(st);
		st->pressed = 0;
		gui_invalidate();
		return;
	}

	if (ui_hit(mx, my, PM_PAD, by, PM_BTN_W, PM_BTN_H)) {
		if (!pkg_is_installed(st->sel))
			st->pressed = 1;
	} else if (ui_hit(mx, my, PM_PAD + PM_BTN_W + 8, by, PM_BTN_W,
			  PM_BTN_H)) {
		if (pkg_is_installed(st->sel))
			st->pressed = 2;
	} else if (ui_hit(mx, my, w->w - SCROLLBAR_W, PM_TOP, SCROLLBAR_W,
			  rows * PM_ROW)) {
		/* Straight to that part of the list. */
		st->top = pm_max_top(w) * (my - PM_TOP) / (rows * PM_ROW - 1);
	} else if (ui_hit(mx, my, 0, PM_TOP, w->w, rows * PM_ROW)) {
		int idx = st->top + (my - PM_TOP) / PM_ROW;

		if (idx < pkg_count()) {
			st->sel = idx;
			if (dbl)
				pm_do_twice(st);
		}
	}
	gui_invalidate();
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
		pm_do_twice(st);
		break;
	default:
		return;
	}
	if (st->sel < st->top)
		st->top = st->sel;
	if (st->sel >= st->top + pm_rows(w))
		st->top = st->sel - pm_rows(w) + 1;
	gui_invalidate();
}

static void pm_wheel(struct window *w, int notches)
{
	struct pm_state *st = w->data;

	st->top -= notches * cfg(S_WHEEL);
	if (st->top < 0)
		st->top = 0;
	if (st->top > pm_max_top(w))
		st->top = pm_max_top(w);
	gui_damage_body(w);
}

void app_packages(void)
{
	struct window *w;
	struct pm_state *st;

	if (kept_app("Packages"))
		return;
	w = win_open("Package Manager", 0, 0, 600, 460);
	if (!w)
		return;
	st = kcalloc(1, sizeof(*st));
	if (!st) {
		win_close(w);
		return;
	}
	st->sel = 0;
	pm_say(st, ".opk files install from Files or the web");
	w->min_w = 480;
	w->min_h = PM_TOP + PM_ROW * 3 + PM_INFO + PM_FOOT;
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
	int asked;			/* Reset has been clicked once */
	int admin;			/* the password is being typed */
	char word[16];
	char status[72];
};

/* Not a setting: the last row of every section in the limited version,
 * where the password that opens the full one goes. */
#define S_ADMIN S_COUNT
#define ADMIN_BW 84
#define ADMIN_FW 170

static int set_row_h(void)
{
	return cfg(S_DENSITY) ? SET_ROW_T : SET_ROW_C;
}

#define SET_FOOT 36			/* the status line */

static int set_visible(const struct window *w)
{
	int n = (w->h - 14 - SET_FOOT - 4) / set_row_h();

	return n < 1 ? 1 : n;
}

/* Rows currently listed, in table order, filtered by category. */
static int set_rows(struct settings_state *st, int *out, int max)
{
	int i, n = 0;

	for (i = 0; i < S_COUNT && n < max; i++)
		if (cfg_cat(i) == st->cat)
			out[n++] = i;
	if (limited() && n < max)
		out[n++] = S_ADMIN;
	return n;
}

static void set_say(struct settings_state *st, const char *fmt, ...)
{
	__builtin_va_list ap;

	__builtin_va_start(ap, fmt);
	vsnprintf(st->status, sizeof(st->status), fmt, ap);
	__builtin_va_end(ap);
}

/* What the setting is now, and by what name the shell and settings.conf
 * know it. */
static void set_report(struct settings_state *st, int id)
{
	char v[24];

	if (id == S_ADMIN) {
		set_say(st, "Admin");
		return;
	}
	cfg_value_text(id, v, sizeof(v));
	if (id == S_SCALE && cfg(id) && cfg(id) * 50 + 50 != fb_scale())
		set_say(st, "This screen only has room for %d%%", fb_scale());
	else
		set_say(st, "%s = %s", cfg_key(id), v);
}

/* Where a picker goes, for drawing it and for clicking on it: one place,
 * because the two disagreeing by a few pixels is a picker that chooses
 * the option next to the one you pointed at. Segments are as wide as the
 * longest choice needs, not as wide as the row allows, which is what
 * used to push them over the label. Returns the width of one. */
#define SWATCH 34

static int set_segw(int id)
{
	int i, widest = 0;

	if (id == S_ACCENT)
		return SWATCH;
	for (i = 0; i < cfg_nchoices(id); i++) {
		int cw = fb_text_wf(cfg_choice(id, i), FONT_UI);

		if (cw > widest)
			widest = cw;
	}
	return widest + 22;
}

/* How much of the right-hand end of a row its control takes. */
static int set_control_w(int id)
{
	if (id == S_ADMIN)
		return ADMIN_FW + 8 + ADMIN_BW;
	switch (cfg_type(id)) {
	case ST_BOOL: return 46;
	case ST_INT:  return 26 + 54 + 26;
	default:      return set_segw(id) * cfg_nchoices(id);
	}
}

/* Accents are shown rather than named. */
static void set_swatches(int sx, int y, int h)
{
	int i;

	for (i = 0; i < cfg_nchoices(S_ACCENT); i++) {
		int cx = sx + i * SWATCH + SWATCH / 2, cy = y + h / 2;

		if (cfg(S_ACCENT) == i) {
			fb_circle(cx, cy, 14, C_TEXT, 255);
			fb_circle(cx, cy, 12, C_WIN, 255);
		}
		fb_circle(cx, cy, 9, cfg_accent(i), 255);
	}
}

/* The Admin button, and once it is pressed the password beside it. */
static void set_admin(struct settings_state *st, int x, int y, int w, int h)
{
	int bx = x + w - ADMIN_BW, fx = bx - 8 - ADMIN_FW, ty = y + (h - 30) / 2;
	int i, n = (int)strlen(st->word);

	ui_button(bx, ty, ADMIN_BW, 30, st->admin ? "Unlock" : "Admin", 0, 1,
		  st->admin ? BTN_PRIMARY : BTN_NORMAL);
	if (!st->admin)
		return;
	fb_round_rect_aa(fx, ty, ADMIN_FW, 30, 7, C_FIELD, 255);
	fb_round_frame_aa(fx, ty, ADMIN_FW, 30, 7, C_ACCENT, 255, 1);
	if (!n)
		fb_text_f(fx + 14, ty + (30 - UI_LINE) / 2, "Password",
			  FONT_UI, C_TEXT_3);
	for (i = 0; i < n; i++)
		fb_circle(fx + 15 + i * 10, ty + 15, 3, C_TEXT, 255);
	fb_fill(fx + (n ? 12 + n * 10 : 10), ty + 7, 2, 16, C_ACCENT);
}

static void set_unlock(struct settings_state *st)
{
	if (unlock(st->word)) {
		st->admin = 0;
		st->sel = S_THEME;
		st->cat = SC_LOOK;
		set_say(st, "This is the full version now, until it restarts");
	} else {
		set_say(st, st->word[0] ? "That is not the password"
					: "Type the password first");
	}
	st->word[0] = '\0';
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
				 on ? C_FILL : C_CHIP, 255);
		if (!on)
			fb_round_frame_aa(tx, ty, tw, th, th / 2, C_TEXT_3,
					  255, 1);
		fb_circle(on ? tx + tw - th / 2 : tx + th / 2, ty + th / 2,
			  th / 2 - 4, on ? C_WHITE : C_TEXT_3, 255);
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
			  active ? C_ACCENT_T : C_TEXT);
		break;
	}
	default: {				/* segmented picker */
		int th = 26, ty = y + (h - th) / 2;
		int segw, sx;

		n = cfg_nchoices(id);
		segw = set_segw(id);
		sx = x + w - segw * n;
		if (id == S_ACCENT) {
			set_swatches(sx, y, h);
			break;
		}

		fb_round_rect_aa(sx, ty, segw * n, th, 7, C_CHIP, 255);
		fb_round_frame_aa(sx, ty, segw * n, th, 7, C_SEP, 255, 1);
		for (i = 0; i < n; i++) {
			const char *c = cfg_choice(id, i);
			int cw = fb_text_wf(c, FONT_UI);
			int on = (cfg(id) == i);

			if (on)
				fb_round_rect_aa(sx + i * segw + 1, ty + 1,
						 segw - 2, th - 2, 6,
						 C_FILL, 255);
			fb_text_f(sx + i * segw + (segw - cw) / 2,
				  ty + (th - UI_LINE) / 2, c, FONT_UI,
				  on ? C_WHITE : C_TEXT_2);
		}
		break;
	}
	}
}

static void settings_draw(struct window *w)
{
	struct settings_state *st = w->data;
	int rows[S_COUNT + 1], n, i;
	int rh = set_row_h();
	int lx = w->x + SET_CATW;
	int lw = w->w - SET_CATW - 16;
	int ly = w->y + 14;
	int visible = set_visible(w);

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

	/* pinned to the category column */
	ui_button(w->x + 12, w->y + w->h - 44, SET_CATW - 24, 28,
		  st->asked ? "Reset all?" : "Reset", 0, 1,
		  st->asked ? BTN_PRIMARY : BTN_NORMAL);

	/* rows */
	n = set_rows(st, rows, S_COUNT + 1);
	if (st->top > n - visible)
		st->top = n - visible;
	if (st->top < 0)
		st->top = 0;

	for (i = st->top; i < n && i < st->top + visible; i++) {
		int id = rows[i];
		int ry = ly + (i - st->top) * rh;
		int on = (id == st->sel), tw;

		if (on)
			fb_fill(lx, ry, lw + 16, rh, C_HEAD_OFF);

		tw = lw - 16 - set_control_w(id) - 12;
		if (id == S_ADMIN) {
			ui_text_fit(lx + 8, ry + (rh - UI_LINE) / 2, tw,
				    st->admin ? "Admin" :
				    "This is the limited version",
				    FONT_UI_BOLD, C_TEXT);
			set_admin(st, lx + 8, ry, lw - 16, rh);
			ui_hairline(lx + 8, ry + rh - 1, lw);
			continue;
		}
		if (cfg(S_DENSITY)) {
			ui_text_fit(lx + 8, ry + (rh - UI_LINE) / 2, tw,
				    cfg_label(id), FONT_UI_BOLD, C_TEXT);
		} else {
			ui_text_fit(lx + 8, ry + 9, tw, cfg_label(id),
				    FONT_UI_BOLD, C_TEXT);
			ui_text_fit(lx + 8, ry + 9 + UI_LINE, tw,
				    cfg_help(id), FONT_UI, C_TEXT_3);
		}

		set_control(id, lx + 8, ry, lw - 16, rh, on);
		ui_hairline(lx + 8, ry + rh - 1, lw);
	}

	if (n > visible)
		ui_scrollbar(w->x + w->w - 10, ly, visible * rh, st->top, n,
			     visible);

	/* status line */
	fb_fill(lx, w->y + w->h - SET_FOOT, w->w - SET_CATW, SET_FOOT,
		C_WIN);
	ui_hairline(lx, w->y + w->h - SET_FOOT, w->w - SET_CATW);
	ui_text_fit(lx + 8, w->y + w->h - SET_FOOT + 8, lw - GRIP, st->status, FONT_UI,
		    C_TEXT_3);
}

static void settings_click(struct window *w, int mx, int my, int down, int dbl)
{
	struct settings_state *st = w->data;
	int rows[S_COUNT + 1], n, i;
	int rh = set_row_h();
	int lx = SET_CATW, lw = w->w - SET_CATW - 16;
	int ly = 14;
	int visible = set_visible(w);

	int asked = st->asked;

	(void)dbl;
	if (!down)
		return;
	st->asked = 0;			/* anything but Reset withdraws it */

	/* categories */
	for (i = 0; i < SC_COUNT; i++) {
		if (ui_hit(mx, my, 0, 40 + i * 34, SET_CATW, 30)) {
			st->cat = i;
			st->top = 0;
			st->admin = 0;
			st->word[0] = '\0';
			if (set_rows(st, rows, S_COUNT + 1))
				st->sel = rows[0];
			gui_invalidate();
			return;
		}
	}

	/* Settings are saved as they are made, so there is no going back
	 * from this one and it takes a second click. */
	if (ui_hit(mx, my, 12, w->h - 44, SET_CATW - 24, 28)) {
		if (asked) {
			cfg_reset_all();
			set_say(st, "Every setting is back to its default");
		} else {
			st->asked = 1;
			set_say(st, "Click again to reset every setting");
		}
		gui_invalidate();
		return;
	}

	n = set_rows(st, rows, S_COUNT + 1);
	for (i = st->top; i < n && i < st->top + visible; i++) {
		int id = rows[i];
		int ry = ly + (i - st->top) * rh;

		if (!ui_hit(mx, my, lx, ry, lw + 16, rh))
			continue;
		st->sel = id;

		if (id == S_ADMIN) {
			if (mx < lx + 8 + lw - 16 - ADMIN_BW)
				;		/* the field, or the words */
			else if (st->admin)
				set_unlock(st);
			else {
				st->admin = 1;
				set_say(st, "Type the password, then Enter");
			}
			gui_invalidate();
			return;
		}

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
			int segw = set_segw(id);
			int sx = lx + 8 + lw - 16 - segw * nc;

			if (mx >= sx) {
				int pick = (mx - sx) / segw;

				if (pick >= 0 && pick < nc)
					cfg_set(id, pick);
			}
			break;
		}
		}
		set_report(st, id);
		gui_invalidate();
		return;
	}
}

static void settings_key(struct window *w, int key)
{
	struct settings_state *st = w->data;
	int rows[S_COUNT + 1], n, i, pos = 0;

	if (limited() && st->admin) {	/* everything typed is the password */
		int len = (int)strlen(st->word);

		if (key == '\n') {
			set_unlock(st);
		} else if (key == 27) {
			st->admin = 0;
			st->word[0] = '\0';
			set_say(st, "Changes are saved as you make them");
		} else if (key == '\b') {
			if (len)
				st->word[len - 1] = '\0';
		} else if (key >= 32 && key < 127 &&
			   len < (int)sizeof(st->word) - 1) {
			st->word[len] = (char)key;
			st->word[len + 1] = '\0';
		} else {
			return;
		}
		gui_damage_body(w);
		return;
	}

	n = set_rows(st, rows, S_COUNT + 1);
	for (i = 0; i < n; i++)
		if (rows[i] == st->sel)
			pos = i;

	switch (key) {
	case KEY_UP:    if (pos > 0) st->sel = rows[pos - 1]; break;
	case KEY_DOWN:  if (pos < n - 1) st->sel = rows[pos + 1]; break;
	case KEY_LEFT:
		if (st->sel != S_ADMIN)
			cfg_bump(st->sel, -1);
		break;
	case KEY_RIGHT:
	case '\n':
		if (st->sel != S_ADMIN) {
			cfg_bump(st->sel, +1);
		} else if (key == '\n') {
			st->admin = 1;
			set_say(st, "Type the password, then Enter");
			gui_invalidate();
			return;
		}
		break;
	case '\t':
		st->cat = (st->cat + 1) % SC_COUNT;
		st->top = 0;
		n = set_rows(st, rows, S_COUNT + 1);
		if (n)
			st->sel = rows[0];
		break;
	default:
		return;
	}
	/* Follow the selection, or the arrows walk off the end of a list
	 * that is taller than the window. */
	n = set_rows(st, rows, S_COUNT + 1);
	for (i = 0; i < n; i++)
		if (rows[i] == st->sel)
			pos = i;
	if (pos < st->top)
		st->top = pos;
	if (pos >= st->top + set_visible(w))
		st->top = pos - set_visible(w) + 1;
	st->asked = 0;
	set_report(st, st->sel);
	gui_invalidate();
}

static void settings_wheel(struct window *w, int notches)
{
	struct settings_state *st = w->data;

	st->top -= notches * cfg(S_WHEEL);
	if (st->top < 0)
		st->top = 0;
	gui_damage_body(w);
}

void app_settings(void)
{
	struct window *w = win_open("Settings", 0, 0, 720, 440);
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
	set_say(st, "Changes are saved as you make them");
	w->data = st;
	w->min_w = 600;
	w->min_h = 300;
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
#define NP_MAX  (256 * 1024)		/* rescanning stays instant */
#define NP_ROOM 4096			/* the buffer grows by this */
#define NP_PAD  14
#define NP_ASKH 44

struct notepad {
	char name[FS_NAME_MAX];
	char *text;
	int  cap;
	int  len;
	int  caret;
	int  top;			/* first line shown */
	int  dirty;
	int  asking;			/* the unsaved-changes bar is up */
	char status[64];
};

static int np_rows(struct window *w)
{
	int n = (w->h - NP_PAD * 2 - UI_LINE - 14) / UI_LINE;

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
			 fs_full() ? "Not saved: there is no room for"
				     " another file"
				   : "Not saved: out of memory");
		return;
	}
	n->dirty = 0;
	vol_touch();
	snprintf(n->status, sizeof(n->status), "Saved %d bytes to %s",
		 n->len, n->name);
}

/* ------------------------------------------------------------------ *
 * Closing with something unsaved
 *
 * The question goes in the window that has the answer rather than in a
 * dialog over it: the text is still there to look at, and nothing else
 * on the desktop has to stop.
 * ------------------------------------------------------------------ */
enum { NP_SAVE, NP_DISCARD, NP_CANCEL, NP_BTNS };
static const struct { const char *label; int w; } np_btn[NP_BTNS] = {
	{ "Save", 64 }, { "Don't save", 96 }, { "Cancel", 72 },
};

/* Right-aligned, so x for a button is the window's width less the rest. */
static int np_btn_x(struct window *w, int b)
{
	int x = w->w - GRIP;

	for (; b < NP_BTNS; b++)
		x -= np_btn[b].w + (b < NP_BTNS - 1 ? 8 : 0);
	return x;
}

static void np_ask_draw(struct window *w)
{
	struct notepad *n = w->data;
	int y = w->y + w->h - NP_ASKH, b;

	fb_fill(w->x, y, w->w, NP_ASKH, C_HEAD);
	fb_fill(w->x, y, w->w, 2, C_ACCENT);
	ui_text_fit(w->x + NP_PAD, y + (NP_ASKH - UI_LINE) / 2,
		    np_btn_x(w, 0) - NP_PAD - 12,
		    n->status[0] ? n->status : "Save your changes?",
		    FONT_UI_BOLD, C_TEXT);
	for (b = 0; b < NP_BTNS; b++)
		ui_button(w->x + np_btn_x(w, b), y + 8, np_btn[b].w, 28,
			  np_btn[b].label, 0, 1,
			  b == NP_SAVE ? BTN_PRIMARY : BTN_NORMAL);
}

static int np_can_close(struct window *w)
{
	struct notepad *n = w->data;

	/* Typed and then deleted again is not work worth asking about,
	 * unless there is a file it would be emptying. */
	if (!n->dirty || (!n->len && !fs_find(n->name)))
		return 1;
	n->asking = 1;
	n->status[0] = '\0';
	w->minimised = 0;
	gui_invalidate();
	return 0;
}

static void np_answer(struct window *w, int b)
{
	struct notepad *n = w->data;

	if (b == NP_SAVE) {
		np_save(w);
		if (n->dirty)		/* it says why, in the bar */
			return;
	}
	if (b == NP_CANCEL)
		n->asking = 0;
	else
		win_close(w);
	gui_invalidate();
}

static void np_closed(struct window *w)
{
	struct notepad *n = w->data;

	if (n && n->text)
		kfree(n->text);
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
				C_HEAD);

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

	if (n->asking) {
		np_ask_draw(w);
		return;
	}
	ui_hairline(w->x + 4, w->y + w->h - UI_LINE - 17, w->w - 8);
	snprintf(buf, sizeof(buf), "%s%s",
		 n->status[0] ? n->status : "Ctrl-S saves",
		 n->dirty ? "   (modified)" : "");
	fb_text_f(x, w->y + w->h - UI_LINE - 8, buf, FONT_UI, C_TEXT_3);

	ui_scrollbar(w->x + w->w - 18, w->y + NP_PAD, rows * UI_LINE,
		     n->top, total, rows);
}

static int np_grow(struct notepad *n)
{
	int cap = n->cap + NP_ROOM;
	char *t;

	if (cap > NP_MAX)
		return 0;
	t = kmalloc((size_t)cap);
	if (!t)
		return 0;
	memcpy(t, n->text, (size_t)n->len + 1);
	kfree(n->text);
	n->text = t;
	n->cap = cap;
	return 1;
}

static void np_insert(struct notepad *n, char c)
{
	if (n->len >= n->cap - 1 && !np_grow(n)) {
		snprintf(n->status, sizeof(n->status),
			 "That is as long as a file can get here");
		return;
	}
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

	if (n->asking) {
		if (key == '\n' || key == 's' || key == 'S')
			np_answer(w, NP_SAVE);
		else if (key == 'd' || key == 'D')
			np_answer(w, NP_DISCARD);
		else if (key == 27)
			np_answer(w, NP_CANCEL);
		return;
	}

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
	gui_damage_body(w);
}

static void notepad_click(struct window *w, int x, int y, int down, int dbl)
{
	struct notepad *n = w->data;
	int line, start, end, col;

	(void)dbl;
	if (!down)
		return;
	if (n->asking && y >= w->h - NP_ASKH) {
		for (line = 0; line < NP_BTNS; line++) {
			if (ui_hit(x, y, np_btn_x(w, line), w->h - NP_ASKH + 8,
				   np_btn[line].w, 28)) {
				np_answer(w, line);
				return;
			}
		}
		return;
	}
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
	gui_damage_body(w);
}

static void notepad_wheel(struct window *w, int notches)
{
	struct notepad *n = w->data;

	n->top -= notches * cfg(S_WHEEL);
	if (n->top > np_lines(n) - 1)
		n->top = np_lines(n) - 1;
	if (n->top < 0)
		n->top = 0;
	gui_damage_body(w);
}

void app_notepad(const char *name)
{
	struct window *w;
	struct notepad *n;
	struct fs_file *f = name ? fs_find(name) : NULL;
	char title[FS_NAME_MAX];
	int i;

	if (kept_app("Notepad"))
		return;

	if (f && f->size > NP_MAX - NP_ROOM) {
		app_alert("Notepad", "That file is too long to edit here.",
			  "The viewer in Files can open it.");
		return;
	}
	if (name) {
		strzcpy(title, name, sizeof(title));
	} else {
		/* The first name nothing is using, saved or open. Counting
		 * up from one each boot instead would hand out the name of
		 * last week's untitled1.txt and save straight over it. */
		for (i = 1; i < 1000; i++) {
			snprintf(title, sizeof(title), "untitled%d.txt", i);
			if (!fs_find(title) && !win_named(title))
				break;
		}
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

	w->min_w = 420;
	w->can_close = np_can_close;
	w->closed = np_closed;
	w->data = n;
	w->draw = notepad_draw;
	w->app = APP_NOTEPAD;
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
		fb_round_rect_aa(x + 3, y + 3, t - 6, t - 6, 9,
				 p->solved ? C_FILL : C_CHIP, 255);
		snprintf(buf, sizeof(buf), "%d", p->cell[i]);
		fb_text_f(x + (t - fb_text_wf(buf, FONT_TITLE)) / 2,
			  y + (t - fb_font_line(FONT_TITLE)) / 2, buf,
			  FONT_TITLE, p->solved ? C_WHITE : C_TEXT);
	}

	{
		int fy = w->y + w->h - PZ_FOOT + 10;

		if (p->solved)
			fb_text_f(w->x + PZ_PAD, fy, "Solved", FONT_UI_BOLD,
				  C_ACCENT_T);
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
		gui_damage_body(w);
		return;
	}

	gx = (x - ox) / t;
	gy = (y - PZ_PAD) / t;
	if (x < ox || gx < 0 || gx >= PZ_N || gy < 0 || gy >= PZ_N)
		return;
	if (pz_move(p, gy * PZ_N + gx)) {
		p->moves++;
		p->solved = pz_check(p);
		gui_damage_body(w);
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
		gui_damage_body(w);
		return;
	default:
		return;
	}
	if (nx < 0 || nx >= PZ_N || ny < 0 || ny >= PZ_N)
		return;
	if (pz_move(p, ny * PZ_N + nx)) {
		p->moves++;
		p->solved = pz_check(p);
		gui_damage_body(w);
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
#define CL_FOOT 98

/* The time is taken here, once a second, and not when drawing: something
 * moving in front of the clock repaints part of it at any moment, and
 * would paint that part with a later second than the rest. */
static void clock_tick(struct window *w)
{
	rtc_read(w->data);
	gui_damage_body(w);
}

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
	const struct rtc_time t = *(const struct rtc_time *)w->data;
	int cx = w->x + w->w / 2;
	int face = (w->w < w->h - CL_FOOT ? w->w : w->h - CL_FOOT) - 36;
	int cy = w->y + 18 + face / 2;
	int r = face / 2;
	char buf[32];
	int i;

	fb_circle(cx, cy, r, C_FIELD, 255);
	fb_round_frame_aa(cx - r, cy - r, r * 2, r * 2, r, C_SEP, 255, 1);

	/* Twelve marks, the quarters longer and darker. No numerals: at
	 * this size they would be three pixels tall and read as dirt. */
	for (i = 0; i < 12; i++) {
		int quarter = (i % 3 == 0);

		cl_tick(cx, cy, r - (quarter ? 18 : 13), r - 9, i, 12,
			quarter ? 3 : 2,
			quarter ? C_TEXT_2 : C_TEXT_3);
	}

	cl_hand(cx, cy, r * 55 / 100, (t.hour % 12) * 60 + t.min, 720, 5,
		C_TEXT);
	cl_hand(cx, cy, r * 80 / 100, t.min, 60, 3, C_TEXT);
	if (cfg(S_SECONDS))
		cl_hand(cx, cy, r * 84 / 100, t.sec, 60, 2, C_ACCENT);
	fb_circle(cx, cy, 5, cfg(S_SECONDS) ? C_ACCENT : C_TEXT, 255);
	fb_circle(cx, cy, 2, C_FIELD, 255);

	{
		int hh = t.hour, tw;
		int y = w->y + w->h - CL_FOOT;
		const char *half = cfg(S_CLOCK24) ? ""
				 : (t.hour < 12 ? "am" : "pm");

		if (!cfg(S_CLOCK24)) {
			hh = hh % 12;
			if (!hh)
				hh = 12;
		}
		if (cfg(S_SECONDS))
			snprintf(buf, sizeof(buf), "%u:%02u:%02u",
				 hh, t.min, t.sec);
		else
			snprintf(buf, sizeof(buf), "%u:%02u", hh, t.min);
		tw = fb_text_wf(buf, FONT_DISPLAY);
		if (*half)
			tw += 6 + fb_text_wf(half, FONT_UI);
		fb_text_f(cx - tw / 2, y, buf, FONT_DISPLAY, C_TEXT);
		fb_text_f(cx + tw / 2 - fb_text_wf(half, FONT_UI), y + 27,
			  half, FONT_UI, C_TEXT_3);

		ui_date(buf, sizeof(buf), &t);
		fb_text_f(cx - fb_text_wf(buf, FONT_UI) / 2, y + 60, buf,
			  FONT_UI, C_TEXT_3);
	}
}

void app_clock(void)
{
	struct window *w = win_open("Clock", 0, 0, 300, 400);

	if (!w)
		return;
	w->data = kcalloc(1, sizeof(struct rtc_time));
	if (!w->data) {
		win_close(w);
		return;
	}
	rtc_read(w->data);
	w->min_w = 240;
	w->min_h = 300;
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
	int err = dx - dy, e2;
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
		/* Both from the same error: taken again in between, some
		 * lines step past their end and never stop. */
		e2 = err * 2;
		if (e2 > -dy) { err -= dy; x0 += sx; }
		if (e2 <  dx) { err += dx; y0 += sy; }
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

	if (ui_hit(x, y, 12, by, 84, 30))   { p->tool = 0; gui_damage_body(w); return; }
	if (ui_hit(x, y, 102, by, 84, 30))  { p->tool = 1; gui_damage_body(w); return; }
	if (ui_hit(x, y, w->w - 96, by, 84, 30)) {
		memset(p->bits, 0, sizeof(p->bits));
		gui_damage_body(w);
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
	gui_damage_body(w);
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
	gui_damage_body(w);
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
#define MN_CARD    78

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
	gui_damage_body(w);
}

/* One reading: what it is, the figure, and how much of the whole. */
static void mn_card(int x, int y, int w, const char *name, const char *value,
		    const char *of, u32 part, u32 whole)
{
	int bar = w - 24;

	ui_card(x, y, w, MN_CARD);
	ui_text_fit(x + 12, y + 9, bar, name, FONT_UI, C_TEXT_3);
	fb_text_f(x + 12, y + 29, value, FONT_TITLE, C_TEXT);
	ui_text_fit(x + 17 + fb_text_wf(value, FONT_TITLE), y + 34,
		    bar - fb_text_wf(value, FONT_TITLE) - 5, of, FONT_UI,
		    C_TEXT_3);
	if (whole) {
		int full = (int)(part * (u32)bar / whole);

		fb_round_rect_aa(x + 12, y + MN_CARD - 14, bar, 4, 2, C_SEP,
				 255);
		fb_round_rect_aa(x + 12, y + MN_CARD - 14,
				 full < 4 ? 4 : full, 4, 2, C_ACCENT, 255);
	}
}

static void monitor_draw(struct window *w)
{
	struct monitor *m = w->data;
	char a[24], b[32];
	int x = w->x + MN_PAD, cw = w->w - MN_PAD * 2;
	int y = w->y + MN_PAD;
	int third = (cw - 20) / 3;
	u32 up = timer_ms() / 1000;
	int gh, i, top;

	snprintf(a, sizeof(a), "%u", mem_used_kb() / 1024);
	snprintf(b, sizeof(b), "of %u MB", mem_total_kb() / 1024);
	mn_card(x, y, third, "Memory", a, b, mem_used_kb(), mem_total_kb());
	snprintf(a, sizeof(a), "%u", heap_used() / 1024);
	snprintf(b, sizeof(b), "of %u KB", heap_total() / 1024);
	mn_card(x + third + 10, y, third, "Kernel heap", a, b,
		heap_used() / 1024, heap_total() / 1024);
	snprintf(a, sizeof(a), "%d", fs_count());
	snprintf(b, sizeof(b), "of %d", FS_MAX_FILES);
	mn_card(x + (third + 10) * 2, y, cw - (third + 10) * 2, "Files", a, b,
		(u32)fs_count(), FS_MAX_FILES);
	y += MN_CARD + 18;

	/* The scale is a round number with room above the line, so that a
	 * steady heap is a line across the middle and not one along the
	 * top edge. */
	for (top = 16; top * 3 < m->peak * 4; top *= 2)
		;

	ui_eyebrow(x, y, "heap, last two minutes", C_TEXT_3);
	snprintf(a, sizeof(a), "%d KB", top);
	fb_text_f(x + cw - fb_text_wf(a, FONT_UI), y, a, FONT_UI, C_TEXT_3);
	y += UI_LINE + 6;

	/* The graph takes whatever vertical room is left. */
	gh = w->y + w->h - MN_PAD - UI_LINE - 8 - y;
	if (gh < 40)
		gh = 40;
	ui_card(x, y, cw, gh);
	for (i = 1; i < 4; i++)
		fb_fill_alpha(x + 1, y + gh * i / 4, cw - 2, 1, C_SEP, 150);

	/* Newest at the right-hand edge, which is where it stays. */
	for (i = 1; i < m->n; i++) {
		int back = m->n - 1 - i, room = cw - 4;
		int x0 = x + 2 + room - (back + 1) * room / (MN_SAMPLES - 1);
		int x1 = x + 2 + room - back * room / (MN_SAMPLES - 1);
		int y0 = y + gh - 2 - m->heap[i - 1] * (gh - 4) / top;
		int y1 = y + gh - 2 - m->heap[i] * (gh - 4) / top;

		fb_fill_alpha(x0, y1, x1 - x0, y + gh - 1 - y1, C_ACCENT, 34);
		fb_line(x0, y0, x1, y1, 2, C_ACCENT, 255);
	}

	y = w->y + w->h - MN_PAD - UI_LINE + 4;
	snprintf(b, sizeof(b), "Up %u:%02u:%02u", up / 3600, (up / 60) % 60,
		 up % 60);
	fb_text_f(x, y, b, FONT_UI, C_TEXT_3);
	snprintf(b, sizeof(b), "Peak %d KB", m->peak);
	fb_text_f(x + cw - GRIP - fb_text_wf(b, FONT_UI), y, b, FONT_UI,
		  C_TEXT_3);
}

void app_monitor(void)
{
	struct window *w;
	struct monitor *m;

	if (kept_app("Monitor"))
		return;
	w = win_open("Monitor", 0, 0, 500, 400);
	if (!w)
		return;
	m = kcalloc(1, sizeof(*m));
	if (!m) {
		win_close(w);
		return;
	}
	m->peak = (int)(heap_used() / 1024);
	m->heap[m->n++] = (u16)m->peak;
	w->data = m;
	w->min_w = 420;
	w->min_h = 300;
	w->draw = monitor_draw;
	w->tick = monitor_tick;
	w->tick_ms = 1000;
	win_focus(w);
}
