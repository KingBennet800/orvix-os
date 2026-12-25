/* Orvix OS - the App Store's window
 *
 * A card for each application, a page about each, and a list of what is
 * built into Orvix and can be put on the dock or taken off it.
 */
#include "gui.h"
#include "store.h"
#include "icon.h"

#define PAD     24
#define TOP     92			/* the heading */
#define GAP     12
#define CARD_H  92
#define CARD_W  300			/* at least */
#define ROW_H   52
#define BTN_W   78
#define BTN_H   30

struct sw {
	int tab;			/* 0 the store, 1 what is built in */
	int page;			/* the application it is about, or -1 */
	int top;			/* scrolled down, in pixels */
	int hot, sel;
	char said[80];
};

/* ------------------------------------------------------------------ *
 * Where everything is, for drawing it and for clicking on it
 * ------------------------------------------------------------------ */
struct box { int x, y, w, h; };

static int in(const struct box *b, int x, int y)
{
	return ui_hit(x, y, b->x, b->y, b->w, b->h);
}

static struct box tab_box(const struct window *w, int i)
{
	return (struct box){ w->w - PAD - 2 * 84 + i * 84, 24, 84, 28 };
}

static struct box card_box(const struct window *w, const struct sw *s, int i)
{
	int room = w->w - PAD * 2 + GAP, n = room / (CARD_W + GAP);
	struct box b;

	if (n < 1)
		n = 1;
	b.w = room / n - GAP;
	b.h = CARD_H;
	b.x = PAD + i % n * (b.w + GAP);
	b.y = TOP + i / n * (CARD_H + GAP) - s->top;
	return b;
}

static struct box row_box(const struct window *w, const struct sw *s, int i)
{
	return (struct box){ PAD, TOP + i * ROW_H - s->top, w->w - PAD * 2,
			     ROW_H };
}

static struct box button_box(struct box b)
{
	return (struct box){ b.x + b.w - BTN_W - 14, b.y + (b.h - BTN_H) / 2,
			     BTN_W, BTN_H };
}

/* On the page about one: Open or Get, then Remove. */
static struct box page_button(int i)
{
	return (struct box){ PAD + 108 + i * 104, TOP + 58, 96, 32 };
}

static const struct box back_box = { PAD - 8, 26, 104, 28 };

/* What is built in, without what the dock never shows and those that
 * Orvix cannot be without. */
static int built_in(int *out, int max)
{
	int i, n = 0;

	for (i = 0; i < pkg_count() && n < max; i++)
		if (pkg_app(i) != APP_NONE && !kept_back(apps_title(pkg_app(i))))
			out[n++] = i;
	return n;
}

#define SHOWN 32

static int height(const struct window *w, const struct sw *s)
{
	int list[SHOWN];
	struct box b;

	if (s->page >= 0)
		return 0;
	if (s->tab)
		return built_in(list, SHOWN) * ROW_H + PAD;
	b = card_box(w, s, store_count - 1);
	return b.y + s->top + CARD_H + PAD - TOP;
}

static void keep_in(const struct window *w, struct sw *s)
{
	int most = height(w, s) - (w->h - TOP);

	if (s->top > most)
		s->top = most;
	if (s->top < 0)
		s->top = 0;
}

/* ------------------------------------------------------------------ *
 * Drawing
 * ------------------------------------------------------------------ */
/* Words over as many lines as they need, up to `most`. The height used. */
static int wrap(int x, int y, int w, const char *s, int font, u32 ink,
		int most)
{
	char line[160];
	int lines = 0;

	while (*s && lines < most) {
		int n = 0, fit = 0;

		while (s[n] && n < (int)sizeof(line) - 1) {
			line[n] = s[n];
			line[++n] = '\0';
			if (s[n] && s[n] != ' ')
				continue;
			if (fb_text_wf(line, font) > w && fit)
				break;
			fit = n;
		}
		if (lines == most - 1 && s[fit]) {	/* the rest, cut off */
			ui_text_fit(x, y + lines * UI_LINE, w, s, font, ink);
			return most * UI_LINE;
		}
		line[fit] = '\0';
		fb_text_f(x, y + lines++ * UI_LINE, line, font, ink);
		for (s += fit; *s == ' '; s++)
			;
	}
	return lines * UI_LINE;
}

static void store_button(int wx, int wy, struct box b, int i)
{
	int st = store_state(i), x = wx + b.x, y = wy + b.y, pc;

	if (st == APP_GETTING) {
		pc = store_percent(i);
		fb_round_rect_aa(x, y + b.h / 2 - 3, b.w, 6, 3, C_CHIP, 255);
		fb_round_rect_aa(x, y + b.h / 2 - 3, pc < 8 ? b.w * 8 / 100 :
				 b.w * pc / 100, 6, 3, C_FILL, 255);
		return;
	}
	ui_button(x, y, b.w, b.h, st == APP_HERE ? "Open" :
		  st == APP_OLD ? "Update" : "Get", 0, 1,
		  st == APP_HERE ? BTN_NORMAL : BTN_PRIMARY);
}

static void draw_cards(struct window *w, struct sw *s)
{
	int i;

	for (i = 0; i < store_count; i++) {
		const struct store_app *a = &store_apps[i];
		struct box b = card_box(w, s, i), k = button_box(b);
		int x = w->x + b.x, y = w->y + b.y, tw = k.x - b.x - 92;

		if (b.y > w->h || b.y + b.h < 0)
			continue;
		fb_round_rect_aa(x, y, b.w, b.h, 14, s->hot == i ? C_CHIP :
				 C_FIELD, 255);
		fb_round_frame_aa(x, y, b.w, b.h, 14, s->sel == i ? C_ACCENT :
				  C_SEP, 255, 1);
		icon_draw(ICONS + i, x + 14 + 28, y + b.h / 2, 56,
			  cfg(S_THEME) == 3 ? ICON_GREY : ICON_PLAIN);
		ui_text_fit(x + 84, y + 15, tw, a->title, FONT_UI_BOLD, C_TEXT);
		wrap(x + 84, y + 15 + UI_LINE, tw, store_trouble(i) ?
		     store_trouble(i) : a->summary, FONT_UI,
		     store_trouble(i) ? C_WARN : C_TEXT_2, 2);
		store_button(w->x, w->y, k, i);
	}
}

static void draw_rows(struct window *w, struct sw *s)
{
	int list[SHOWN], n = built_in(list, SHOWN), i;

	for (i = 0; i < n; i++) {
		struct box b = row_box(w, s, i);
		int x = w->x + b.x, y = w->y + b.y, p = list[i];
		int on = pkg_is_installed(p), tx = x + b.w - 46;

		if (s->hot == i || s->sel == i)
			fb_round_rect_aa(x - 8, y + 2, b.w + 16, b.h - 4, 10,
					 C_CHIP, s->hot == i ? 255 : 120);
		fb_text_f(x, y + 8, apps_title(pkg_app(p)), FONT_UI_BOLD,
			  C_TEXT);
		ui_text_fit(x, y + 8 + UI_LINE, b.w - 70, pkg_summary(p),
			    FONT_UI, C_TEXT_2);
		fb_round_rect_aa(tx, y + 14, 46, 24, 12, on ? C_FILL : C_CHIP,
				 255);
		if (!on)
			fb_round_frame_aa(tx, y + 14, 46, 24, 12, C_TEXT_3,
					  255, 1);
		if (!ui_glass(on ? tx + 17 : tx - 3, y + 12, 32, 28, BTN_QUIET,
			      0, 1))
			fb_circle(on ? tx + 34 : tx + 12, y + 26, 8,
				  on ? C_WHITE : C_TEXT_3, 255);
		if (i < n - 1 && s->hot != i && s->hot != i + 1)
			ui_hairline(x, y + b.h - 1, b.w);
	}
}

static void fact(struct window *w, int *y, const char *a, const char *b)
{
	int x = w->x + PAD;

	fb_text_f(x, *y, a, FONT_UI, C_TEXT_3);
	*y += wrap(x + 108, *y, w->w - PAD * 2 - 108, b, FONT_UI, C_TEXT_2, 2)
	      + 7;
}

static void draw_page(struct window *w, struct sw *s)
{
	const struct store_app *a = &store_apps[s->page];
	int st = store_state(s->page), x = w->x + PAD, y = w->y + TOP, i, n;
	char b[96];

	icon_draw(ICONS + s->page, x + 44, y + 44, 88,
		  cfg(S_THEME) == 3 ? ICON_GREY : ICON_PLAIN);
	fb_text_f(x + 108, y - 2, a->title, FONT_TITLE, C_TEXT);
	ui_text_fit(x + 108, y + 29, w->w - PAD * 2 - 108, a->summary,
		    FONT_UI, C_TEXT_2);
	store_button(w->x, w->y, page_button(0), s->page);
	if (st == APP_HERE || st == APP_OLD)
		ui_button(w->x + page_button(1).x, w->y + page_button(1).y,
			  96, 32, "Remove", 0, 1, BTN_NORMAL);
	if (store_trouble(s->page))
		wrap(w->x + page_button(st == APP_ABSENT ? 1 : 2).x,
		     w->y + page_button(0).y + 6, w->w - PAD -
		     page_button(st == APP_ABSENT ? 1 : 2).x,
		     store_trouble(s->page), FONT_UI, C_WARN, 2);
	y += 116;
	y += wrap(x, y, w->w - PAD * 2, a->about, FONT_UI, C_TEXT, 5) + 14;
	ui_hairline(x, y, w->w - PAD * 2);
	y += 14;
	fact(w, &y, "Can use", "its own window, and files of its own.");
	fact(w, &y, "Cannot use", "the network, your files, or anything that "
	     "belongs to Orvix or another application.");
	snprintf(b, sizeof(b), "%s, %u KB", a->version,
		 (a->bytes + 1023) / 1024);
	fact(w, &y, "Version", b);
	n = snprintf(b, sizeof(b), "SHA-256 ");
	for (i = 0; i < 12; i++)
		n += snprintf(b + n, sizeof(b) - (u32)n, "%02x%s", a->sha[i],
			      i % 4 == 3 ? " " : "");
	strcpy(b + n, "...");
	fact(w, &y, "Checked by", b);
}

static void sw_draw(struct window *w)
{
	static const char *const tabs[2] = { "Store", "Built in" };
	struct sw *s = w->data;
	int i;

	keep_in(w, s);
	if (s->page >= 0) {
		draw_page(w, s);
	} else {
		if (s->tab)
			draw_rows(w, s);
		else
			draw_cards(w, s);
		ui_scrollbar(w->x + w->w - SCROLLBAR_W, w->y + TOP, w->h - TOP,
			     s->top, height(w, s), w->h - TOP);
	}

	/* The heading goes over what is scrolled up under it. */
	fb_fill(w->x, w->y, w->w, TOP - 10, C_WIN);
	if (s->page >= 0) {
		ui_button(w->x + back_box.x, w->y + back_box.y, back_box.w,
			  back_box.h, "< All apps", 0, 1, BTN_QUIET);
		return;
	}
	fb_text_f(w->x + PAD, w->y + 18, "App Store", FONT_TITLE, C_TEXT);
	ui_text_fit(w->x + PAD, w->y + 50, w->w - PAD * 2 - 180, s->said[0] ?
		    s->said : s->tab ? "Part of Orvix. Choose which of them "
		    "you want." : limited() ? "Built in here: this demo has no "
		    "internet to get them from." :
		    "Made for Orvix, and checked before they run.", FONT_UI,
		    C_TEXT_2);
	fb_round_rect_aa(w->x + tab_box(w, 0).x, w->y + 24, 168, 28,
			 LIQUID ? 14 : 8, C_CHIP, 255);
	for (i = 0; i < 2; i++) {
		struct box b = tab_box(w, i);
		int on = s->tab == i;

		if (on && !ui_glass(w->x + b.x, w->y + b.y, b.w, b.h,
				    BTN_PRIMARY, 0, 1))
			fb_round_rect_aa(w->x + b.x + 2, w->y + b.y + 2,
					 b.w - 4, b.h - 4, 6, C_FILL, 255);
		fb_text_f(w->x + b.x + (b.w - fb_text_wf(tabs[i], FONT_UI)) / 2,
			  w->y + b.y + (b.h - UI_LINE) / 2, tabs[i], FONT_UI,
			  on ? ui_primary_ink() : C_TEXT_2);
	}
}

/* ------------------------------------------------------------------ *
 * Using it
 * ------------------------------------------------------------------ */
static void press(int i)
{
	if (store_state(i) == APP_HERE)
		store_open(i);
	else
		store_get(i);
}

static void flip(struct sw *s, int i)
{
	int list[SHOWN], n = built_in(list, SHOWN), r;
	const char *who = NULL, *name;

	if (i < 0 || i >= n)
		return;
	name = pkg_name(list[i]);
	if (pkg_is_installed(list[i])) {
		r = pkg_remove(name, &who);
		if (r == PKG_EREQUIRED && who)
			snprintf(s->said, sizeof(s->said), "%s is needed by %s",
				 name, who);
	} else {
		r = pkg_install(name, NULL);
	}
	if (r == PKG_OK)
		s->said[0] = '\0';
	else if (r != PKG_EREQUIRED)
		snprintf(s->said, sizeof(s->said), "%s: %s", name,
			 pkg_strerror(r));
}

static int count(const struct sw *s)
{
	int list[SHOWN];

	return s->tab ? built_in(list, SHOWN) : store_count;
}

static int at(const struct window *w, const struct sw *s, int x, int y)
{
	int i, n = count(s);

	if (y < TOP - 10 || s->page >= 0)
		return -1;
	for (i = 0; i < n; i++) {
		struct box b = s->tab ? row_box(w, s, i) : card_box(w, s, i);

		if (in(&b, x, y))
			return i;
	}
	return -1;
}

static void sw_click(struct window *w, int x, int y, int down, int dbl)
{
	struct sw *s = w->data;
	int i;
	struct box b;

	(void)dbl;
	if (!down)
		return;
	gui_damage_body(w);
	if (s->page >= 0) {
		b = page_button(0);
		if (in(&back_box, x, y)) {
			s->page = -1;
		} else if (in(&b, x, y)) {
			press(s->page);
		} else {
			b = page_button(1);
			if (in(&b, x, y) && store_state(s->page) != APP_ABSENT)
				store_remove(s->page);
		}
		return;
	}
	for (i = 0; i < 2; i++) {
		b = tab_box(w, i);
		if (in(&b, x, y)) {
			s->tab = i;
			s->top = 0;
			s->sel = s->hot = -1;
			s->said[0] = '\0';
			return;
		}
	}
	i = at(w, s, x, y);
	if (i < 0)
		return;
	s->sel = i;
	if (s->tab) {
		flip(s, i);
		return;
	}
	b = button_box(card_box(w, s, i));
	if (in(&b, x, y))
		press(i);
	else
		s->page = i;
}

static void sw_hover(struct window *w, int x, int y)
{
	struct sw *s = w->data;
	int i = at(w, s, x, y);

	if (i != s->hot) {
		s->hot = i;
		gui_damage_body(w);
	}
}

static void sw_wheel(struct window *w, int n)
{
	struct sw *s = w->data;

	s->top -= n * cfg(S_WHEEL) * 20;
	s->hot = -1;
	gui_damage_body(w);
}

static void sw_key(struct window *w, int k)
{
	struct sw *s = w->data;
	int n = count(s), across = 1;
	struct box b;

	gui_damage_body(w);
	if (s->page >= 0) {
		if (k == 27 || k == '\b' || k == KEY_LEFT)
			s->page = -1;
		else if (k == '\n')
			press(s->page);
		return;
	}
	if (!s->tab)
		while (across < n && card_box(w, s, across).y ==
				     card_box(w, s, 0).y)
			across++;
	switch (k) {
	case '\t':      s->tab = !s->tab; s->sel = s->top = 0; return;
	case KEY_LEFT:  if (s->sel > 0) s->sel--; break;
	case KEY_RIGHT: if (s->sel < n - 1) s->sel++; break;
	case KEY_UP:    if (s->sel >= across) s->sel -= across; break;
	case KEY_DOWN:
		if (s->sel < 0)
			s->sel = 0;
		else if (s->sel + across < n)
			s->sel += across;
		break;
	case ' ':
	case '\n':
		if (s->sel < 0)
			return;
		if (s->tab)
			flip(s, s->sel);
		else if (k == ' ')
			press(s->sel);
		else
			s->page = s->sel;
		return;
	case 27:        win_close(w); return;
	default:        return;
	}
	if (s->sel < 0)
		return;
	b = s->tab ? row_box(w, s, s->sel) : card_box(w, s, s->sel);
	if (b.y < TOP)
		s->top -= TOP - b.y;
	if (b.y + b.h > w->h - GAP)
		s->top += b.y + b.h - (w->h - GAP);
}

void app_store(void)
{
	struct window *w = win_named("App Store");
	struct sw *s;

	if (kept_app("App Store"))
		return;
	if (w) {
		win_focus(w);
		return;
	}
	w = win_open("App Store", 0, 0, 700, 520);
	s = w ? kcalloc(1, sizeof(*s)) : NULL;
	if (!s) {
		win_close(w);
		return;
	}
	s->page = s->hot = s->sel = -1;
	w->min_w = 400;
	w->min_h = 380;
	w->data = s;
	w->draw = sw_draw;
	w->click = sw_click;
	w->hover = sw_hover;
	w->wheel = sw_wheel;
	w->key = sw_key;
	win_focus(w);
}
