/* Orvix OS - the App Store's window
 *
 * The shelves are down the left. The first page has one of the applications
 * large, a different one every day, and the beginning of each shelf; a shelf
 * has all that is on it. Typing looks for something, wherever one is. Then
 * there is a page about each, what is installed, and what is built into Orvix
 * and can be put on the dock or taken off it.
 */
#include "gui.h"
#include "store.h"
#include "icon.h"

#define SIDE    184			/* the shelves */
#define SIDE_H  29
#define TOP     64			/* the heading, beside them */
#define PAD     22
#define GAP     12
#define CARD_H  88
#define CARD_W  252			/* at least */
#define HEAD_H  42
#define BANNER  132
#define ROW_H   52
#define BTN_W   72
#define BTN_H   30

/* What is shown: these, or a shelf. */
enum { V_HOME, V_SHELF, V_MINE = 100, V_BUILT };

struct sw {
	int view;
	int page;			/* the application it is about, or -1 */
	int top;			/* scrolled down, in pixels */
	int hot, sel;			/* of what is laid out */
	char find[32];
	char said[80];
};

struct box { int x, y, w, h; };

/* Everything there is to see in the part that scrolls, for drawing it and
 * for clicking on it. There is one window, so there is one of these. */
enum { IT_BANNER, IT_CARD, IT_HEAD, IT_ROW, IT_NONE };
static struct item { u8 kind; short id; struct box b; } item[STORE_MAX + 40];
static int items, tall;

static int in(const struct box *b, int x, int y)
{
	return ui_hit(x, y, b->x, b->y, b->w, b->h);
}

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

static int have(int i)
{
	return store_state(i) == APP_HERE || store_state(i) == APP_OLD;
}

/* How well one fits what was typed; 0 is not at all. */
static int fits(int i, const char *find)
{
	const struct store_app *a = &store_apps[i];
	const char *at;
	char t[32];
	int l;

	strzcpy(t, find, sizeof(t));
	for (l = (int)strlen(t); l && t[l - 1] == ' '; )
		t[--l] = '\0';			/* a word is on its way */
	at = strstr_ci(a->title, t);

	if (at == a->title)
		return 5;
	if (at)
		return 4;
	if (strstr_ci(store_shelf[a->shelf], t))
		return 3;
	if (strstr_ci(a->summary, t))
		return 2;
	return strlen(t) > 2 && strstr_ci(a->about, t);
}

/* A different one every day, and never one that everybody has seen. */
static int todays(void)
{
	struct rtc_time t;
	int i, n;

	rtc_read(&t);
	n = (t.year * 372 + t.month * 31 + t.day) * 37 % store_count;
	for (i = 0; i < store_count && have(n); i++)
		n = (n + 1) % store_count;
	return n;
}

static int lay_across(const struct window *w)
{
	int n = (w->w - SIDE - PAD * 2 + GAP) / (CARD_W + GAP);

	return n < 1 ? 1 : n;
}

static struct item *lay_one(int kind, int id, int x, int y, int w, int h)
{
	static struct item none;
	struct item *it = items < (int)(sizeof(item) / sizeof(item[0])) ?
			  &item[items++] : &none;

	it->kind = (u8)kind;
	it->id = (short)id;
	it->b = (struct box){ x, y, w, h };
	return it;
}

static void lay_cards(const struct window *w, const short *list, int n, int *y)
{
	int cols = lay_across(w), i;
	int wide = (w->w - SIDE - PAD * 2 + GAP) / cols - GAP;

	for (i = 0; i < n; i++)
		lay_one(IT_CARD, list[i], SIDE + PAD + i % cols * (wide + GAP),
			*y + i / cols * (CARD_H + GAP), wide, CARD_H);
	*y += (n + cols - 1) / cols * (CARD_H + GAP);
}

static void lay(const struct window *w, struct sw *s)
{
	int x = SIDE + PAD, wide = w->w - SIDE - PAD * 2, y = 0, i, k, n, most;
	short list[STORE_MAX];
	int own[32];

	items = 0;
	if (s->find[0]) {
		for (n = 0, k = 5; k; k--)
			for (i = 0; i < store_count; i++)
				if (fits(i, s->find) == k)
					list[n++] = (short)i;
		lay_cards(w, list, n, &y);
	} else if (s->view == V_HOME) {
		lay_one(IT_BANNER, todays(), x, y, wide, BANNER);
		y += BANNER + 6;
		for (k = 0; k < store_shelves; k++) {
			most = lay_across(w);
			for (n = i = 0; i < store_count && n < most; i++)
				if (store_apps[i].shelf == k && !have(i))
					list[n++] = (short)i;
			/* If there is nothing new on it, the first ones. */
			for (i = 0; !n && i < store_count && n < most; i++)
				if (store_apps[i].shelf == k)
					list[n++] = (short)i;
			if (!n)
				continue;
			lay_one(IT_HEAD, k, x, y, wide, HEAD_H);
			y += HEAD_H;
			lay_cards(w, list, n, &y);
		}
	} else if (s->view == V_BUILT) {
		n = built_in(own, 32);
		for (i = 0; i < n; i++, y += ROW_H)
			lay_one(IT_ROW, own[i], x, y, wide, ROW_H);
	} else {
		for (n = i = 0; i < store_count; i++)
			if (s->view == V_MINE ? store_state(i) != APP_ABSENT :
			    store_apps[i].shelf == s->view - V_SHELF)
				list[n++] = (short)i;
		lay_cards(w, list, n, &y);
	}
	tall = y + PAD / 2;
	most = tall - (w->h - TOP);
	if (s->top > most)
		s->top = most;
	if (s->top < 0)
		s->top = 0;
	for (i = 0; i < items; i++)
		item[i].b.y += TOP - s->top;
	if (s->sel >= items)
		s->sel = -1;
}

static struct box button_box(const struct item *it)
{
	const struct box *b = &it->b;

	if (it->kind == IT_BANNER)
		return (struct box){ b->x + 132, b->y + BANNER - 46, 88, 32 };
	return (struct box){ b->x + b->w - BTN_W - 12,
			     b->y + (b->h - BTN_H) / 2, BTN_W, BTN_H };
}

/* On the page about one: Open or Get, then Remove. */
static struct box page_button(int i)
{
	return (struct box){ SIDE + PAD + 108 + i * 104, TOP + 58, 96, 32 };
}

static const struct box back_box = { SIDE + PAD - 10, 18, 84, 30 };

static struct box find_box(const struct window *w)
{
	int wide = w->w - SIDE - PAD * 2 - 220;

	wide = wide > 240 ? 240 : wide < 130 ? 130 : wide;
	return (struct box){ w->w - PAD - wide, 16, wide, 34 };
}

/* "Get all", on a shelf that has something new. */
static struct box all_box(const struct window *w)
{
	struct box f = find_box(w);

	return (struct box){ f.x - 86, 18, 76, 30 };
}

static int missing(const struct sw *s)
{
	int i, n = 0;

	if (s->find[0] || s->page >= 0 || s->view < V_SHELF || s->view >= V_MINE)
		return 0;
	for (i = 0; i < store_count; i++)
		n += store_apps[i].shelf == s->view - V_SHELF &&
		     store_state(i) == APP_ABSENT;
	return n;
}

/* ------------------------------------------------------------------ *
 * The shelves, down the left
 * ------------------------------------------------------------------ */
static int side_view(int i)
{
	return i <= store_shelves ? i : V_MINE + i - store_shelves - 1;
}
#define SIDES (store_shelves + 3)

static struct box side_box(int i)
{
	return (struct box){ 8, TOP - 8 + i * SIDE_H +
			     (i > store_shelves ? 13 : i ? 4 : 0), SIDE - 17,
			     SIDE_H - 2 };
}

static const char *view_name(int v)
{
	return v == V_HOME ? "For you" : v == V_MINE ? "Installed" :
	       v == V_BUILT ? "Built in" : store_shelf[v - V_SHELF];
}

static void draw_side(struct window *w, struct sw *s)
{
	int i, k, n;
	char b[12];

	fb_fill(w->x, w->y, SIDE, w->h, C_HEAD);
	fb_vline(w->x + SIDE - 1, w->y, w->h, C_SEP);
	fb_text_f(w->x + 20, w->y + 18, "App Store", FONT_TITLE, C_TEXT);
	for (i = 0; i < SIDES; i++) {
		struct box r = side_box(i);
		int v = side_view(i), on = v == s->view && !s->find[0];
		int x = w->x + r.x, y = w->y + r.y;

		if (i == 1 || i == store_shelves + 1)
			ui_hairline(x + 8, y - (i == 1 ? 3 : 7), SIDE - 32);
		if (on)
			fb_round_rect_aa(x, y, r.w, r.h, 8, C_CHIP, 255);
		fb_text_f(x + 12, y + (r.h - UI_LINE) / 2, view_name(v),
			  on ? FONT_UI_BOLD : FONT_UI, C_TEXT);
		for (n = k = 0; k < store_count; k++)
			n += v == V_HOME || (v == V_MINE ? have(k) :
			     store_apps[k].shelf == v - V_SHELF);
		if (v == V_BUILT)
			continue;
		snprintf(b, sizeof(b), "%d", n);
		fb_text_f(x + r.w - 12 - fb_text_wf(b, FONT_UI),
			  y + (r.h - UI_LINE) / 2, b, FONT_UI, C_TEXT_3);
	}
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

static void draw_icon(int i, int cx, int cy, int size)
{
	icon_draw(ICONS + i, cx, cy, size,
		  cfg(S_THEME) == 3 ? ICON_GREY : ICON_PLAIN);
}

static void draw_today(struct window *w, const struct item *it, int hot)
{
	const struct store_app *a = &store_apps[it->id];
	int x = w->x + it->b.x, y = w->y + it->b.y;

	fb_round_gradient(x, y, it->b.w, it->b.h, 18,
			  rgb_mix(C_CHIP, C_ACCENT, hot ? 26 : 16, 100),
			  rgb_mix(C_CHIP, C_ACCENT, hot ? 44 : 34, 100));
	draw_icon(it->id, x + 68, y + BANNER / 2, 92);
	ui_eyebrow(x + 132, y + 14, "today", C_TEXT_2);
	fb_text_f(x + 132, y + 32, a->title, FONT_TITLE, C_TEXT);
	ui_text_fit(x + 132, y + 60, it->b.w - 150, store_trouble(it->id) ?
		    store_trouble(it->id) : a->summary, FONT_UI,
		    store_trouble(it->id) ? C_WARN : C_TEXT);
}

static void draw_card(struct window *w, const struct item *it, int hot,
		      int sel)
{
	const struct store_app *a = &store_apps[it->id];
	const char *bad = store_trouble(it->id);
	int x = w->x + it->b.x, y = w->y + it->b.y, tw = it->b.w - BTN_W - 100;

	fb_round_rect_aa(x, y, it->b.w, it->b.h, 14, hot ? C_CHIP : C_FIELD,
			 255);
	fb_round_frame_aa(x, y, it->b.w, it->b.h, 14, sel ? C_ACCENT : C_SEP,
			  255, 1);
	draw_icon(it->id, x + 40, y + it->b.h / 2, 52);
	ui_text_fit(x + 78, y + 14, tw, a->title, FONT_UI_BOLD, C_TEXT);
	wrap(x + 78, y + 14 + UI_LINE, tw, bad ? bad : a->summary, FONT_UI,
	     bad ? C_WARN : C_TEXT_2, 2);
}

static void draw_row(struct window *w, const struct item *it, int hot,
		     int sel, int last)
{
	const struct box *b = &it->b;
	int x = w->x + b->x, y = w->y + b->y, p = it->id;
	int on = pkg_is_installed(p), tx = x + b->w - 46;

	if (hot || sel)
		fb_round_rect_aa(x - 8, y + 2, b->w + 16, b->h - 4, 10,
				 C_CHIP, hot ? 255 : 120);
	fb_text_f(x, y + 8, apps_title(pkg_app(p)), FONT_UI_BOLD, C_TEXT);
	ui_text_fit(x, y + 8 + UI_LINE, b->w - 70, pkg_summary(p), FONT_UI,
		    C_TEXT_2);
	fb_round_rect_aa(tx, y + 14, 46, 24, 12, on ? C_FILL : C_CHIP, 255);
	if (!on)
		fb_round_frame_aa(tx, y + 14, 46, 24, 12, C_TEXT_3, 255, 1);
	if (!ui_glass(on ? tx + 17 : tx - 3, y + 12, 32, 28, BTN_QUIET, 0, 1))
		fb_circle(on ? tx + 34 : tx + 12, y + 26, 8,
			  on ? C_WHITE : C_TEXT_3, 255);
	if (!last && !hot)
		ui_hairline(x, y + b->h - 1, b->w);
}

static void draw_items(struct window *w, struct sw *s)
{
	int i, n, k;
	char b[24];

	for (i = 0; i < items; i++) {
		const struct item *it = &item[i];
		int x = w->x + it->b.x, y = w->y + it->b.y;

		if (it->b.y > w->h || it->b.y + it->b.h < TOP - 12)
			continue;
		switch (it->kind) {
		case IT_BANNER:
			draw_today(w, it, s->hot == i || s->sel == i);
			store_button(w->x, w->y, button_box(it), it->id);
			break;
		case IT_CARD:
			draw_card(w, it, s->hot == i, s->sel == i);
			store_button(w->x, w->y, button_box(it), it->id);
			break;
		case IT_ROW:
			draw_row(w, it, s->hot == i, s->sel == i,
				 i == items - 1);
			break;
		case IT_HEAD:
			fb_text_f(x, y + 14, store_shelf[it->id], FONT_UI_BOLD,
				  C_TEXT);
			for (n = k = 0; k < store_count; k++)
				n += store_apps[k].shelf == it->id;
			snprintf(b, sizeof(b), "See all %d  >", n);
			fb_text_f(x + it->b.w - fb_text_wf(b, FONT_UI), y + 14,
				  b, FONT_UI, s->hot == i || s->sel == i ?
				  C_ACCENT_T : C_TEXT_3);
			break;
		}
	}
	if (!items)
		fb_text_f(w->x + SIDE + PAD, w->y + TOP + 6, s->find[0] ?
			  "There is no app like that." :
			  "Nothing yet. What you get will be here.", FONT_UI,
			  C_TEXT_2);
}

static void fact(struct window *w, int *y, const char *a, const char *b)
{
	int x = w->x + SIDE + PAD;

	fb_text_f(x, *y, a, FONT_UI, C_TEXT_3);
	*y += wrap(x + 108, *y, w->w - SIDE - PAD * 2 - 108, b, FONT_UI, C_TEXT_2, 2)
	      + 7;
}

static void draw_page(struct window *w, struct sw *s)
{
	const struct store_app *a = &store_apps[s->page];
	int st = store_state(s->page), x = w->x + SIDE + PAD, y = w->y + TOP, i, n;
	char b[96];

	draw_icon(s->page, x + 44, y + 44, 88);
	fb_text_f(x + 108, y - 2, a->title, FONT_TITLE, C_TEXT);
	ui_text_fit(x + 108, y + 29, w->w - SIDE - PAD * 2 - 108, a->summary,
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
	y += wrap(x, y, w->w - SIDE - PAD * 2, a->about, FONT_UI, C_TEXT, 5) + 14;
	ui_hairline(x, y, w->w - SIDE - PAD * 2);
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
	struct sw *s = w->data;
	struct box f = find_box(w), a = all_box(w);
	int x = w->x + SIDE + PAD, n, caret;
	char b[64];

	lay(w, s);
	if (s->page >= 0) {
		draw_page(w, s);
	} else {
		draw_items(w, s);
		ui_scrollbar(w->x + w->w - SCROLLBAR_W, w->y + TOP,
			     w->h - TOP, s->top, tall, w->h - TOP);
	}

	/* The heading goes over what is scrolled up under it. */
	fb_fill(w->x + SIDE, w->y, w->w - SIDE, TOP - 8, C_WIN);
	draw_side(w, s);
	if (s->page >= 0) {
		ui_button(w->x + back_box.x, w->y + back_box.y, back_box.w,
			  back_box.h, "< Back", 0, 1, BTN_QUIET);
	} else {
		n = missing(s);
		if (s->said[0])
			strzcpy(b, s->said, sizeof(b));
		else if (s->find[0])
			snprintf(b, sizeof(b), "%d found", items);
		else
			strzcpy(b, view_name(s->view), sizeof(b));
		ui_text_fit(x, w->y + (s->said[0] ? 22 : 18), (n ? a.x : f.x) -
			    SIDE - PAD - 12, b, s->said[0] ? FONT_UI :
			    FONT_TITLE, s->said[0] ? C_WARN : C_TEXT);
		if (n)
			ui_button(w->x + a.x, w->y + a.y, a.w, a.h, "Get all",
				  0, 1, BTN_NORMAL);
	}
	fb_round_rect_aa(w->x + f.x, w->y + f.y, f.w, f.h, 17, C_FIELD, 255);
	fb_round_frame_aa(w->x + f.x, w->y + f.y, f.w, f.h, 17,
			  s->find[0] ? C_ACCENT : C_SEP, 255, 1);
	x = w->x + f.x + 12;
	fb_round_frame_aa(x, w->y + f.y + 10, 11, 11, 5, C_TEXT_3, 255, 2);
	fb_line(x + 9, w->y + f.y + 19, x + 13, w->y + f.y + 23, 2, C_TEXT_3,
		255);
	x += 22;
	if (!s->find[0]) {
		snprintf(b, sizeof(b), "Search %d apps", store_count);
		ui_text_fit(x, w->y + f.y + (f.h - UI_LINE) / 2, f.w - 44, b,
			    FONT_UI, C_TEXT_3);
		return;
	}
	fb_text_f(x, w->y + f.y + (f.h - UI_LINE) / 2, s->find, FONT_UI,
		  C_TEXT);
	caret = x + fb_text_wf(s->find, FONT_UI) + 1;
	fb_fill(caret, w->y + f.y + (f.h - UI_LINE) / 2, 2, UI_LINE, C_ACCENT);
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

static void flip(struct sw *s, int p)
{
	const char *who = NULL, *name = pkg_name(p);
	int r;

	if (pkg_is_installed(p)) {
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

static void go(struct sw *s, int view)
{
	s->view = view;
	s->page = s->sel = s->hot = -1;
	s->top = 0;
	s->find[0] = s->said[0] = '\0';
}

static int at(int x, int y)
{
	int i;

	if (y < TOP - 8 || x < SIDE)
		return -1;
	for (i = 0; i < items; i++)
		if (in(&item[i].b, x, y))
			return i;
	return -1;
}

static void choose(struct sw *s, int i)
{
	int id = item[i].id;

	switch (item[i].kind) {
	case IT_ROW:  flip(s, id); break;
	case IT_HEAD: go(s, V_SHELF + id); break;
	default:      s->page = id;
	}
}

static void sw_click(struct window *w, int x, int y, int down, int dbl)
{
	struct sw *s = w->data;
	struct box b;
	int i;

	(void)dbl;
	if (!down)
		return;
	gui_damage_body(w);
	lay(w, s);
	for (i = 0; i < SIDES; i++) {
		b = side_box(i);
		if (in(&b, x, y)) {
			go(s, side_view(i));
			return;
		}
	}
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
	b = all_box(w);
	if (missing(s) && in(&b, x, y)) {
		for (i = 0; i < store_count; i++)
			if (store_apps[i].shelf == s->view - V_SHELF)
				store_get(i);
		return;
	}
	i = at(x, y);
	if (i < 0)
		return;
	s->sel = i;
	b = button_box(&item[i]);
	if (item[i].kind <= IT_CARD && in(&b, x, y))
		press(item[i].id);
	else
		choose(s, i);
}

static void sw_hover(struct window *w, int x, int y)
{
	struct sw *s = w->data;
	int i;

	if (s->page >= 0)
		return;
	lay(w, s);
	i = at(x, y);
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

/* The nearest one that way. */
static int beside(int from, int k)
{
	const struct box *a = &item[from].b;
	int i, best = from, least = 1 << 30, d;

	for (i = 0; i < items; i++) {
		int dx = item[i].b.x - a->x, dy = item[i].b.y - a->y;

		if (k == KEY_UP ? dy >= 0 : k == KEY_DOWN ? dy <= 0 : dy)
			continue;
		if (k == KEY_LEFT ? dx >= 0 : k == KEY_RIGHT ? dx <= 0 : 0)
			continue;
		d = (dy < 0 ? -dy : dy) * 16 + (dx < 0 ? -dx : dx);
		if (d < least)
			least = d, best = i;
	}
	return best;
}

static void sw_key(struct window *w, int k)
{
	struct sw *s = w->data;
	int l = (int)strlen(s->find), i;
	struct box *b;

	gui_damage_body(w);
	lay(w, s);
	if (s->page >= 0) {
		if (k == '\b' || k == KEY_LEFT || k == 27) {
			s->page = -1;
			return;
		}
		if (k == '\n') {
			press(s->page);
			return;
		}
	}
	switch (k) {
	case '\t':
		for (i = 0; i < SIDES && side_view(i) != s->view; i++)
			;
		go(s, side_view((i + 1) % SIDES));
		return;
	case KEY_UP:
	case KEY_DOWN:
	case KEY_LEFT:
	case KEY_RIGHT:
		if (!items)
			return;
		s->sel = s->sel < 0 ? 0 : beside(s->sel, k);
		b = &item[s->sel].b;
		if (b->y < TOP)
			s->top -= TOP - b->y;
		if (b->y + b->h > w->h - GAP)
			s->top += b->y + b->h - (w->h - GAP);
		return;
	case '\n':
		if (s->sel < 0 && s->find[0] && items)
			s->sel = 0;
		if (s->sel >= 0)
			choose(s, s->sel);
		return;
	case 27:
		if (!l)
			win_close(w);
		else
			go(s, s->view);
		return;
	case '\b':
		if (l)
			s->find[l - 1] = '\0';
		break;
	case ' ':
		if (s->sel >= 0) {	/* the arrows went there */
			if (item[s->sel].kind <= IT_CARD)
				press(item[s->sel].id);
			else
				choose(s, s->sel);
			return;
		}
		/* fall through */
	default:
		if (k < ' ' || k > '~' || (k == ' ' && !l) ||
		    l >= (int)sizeof(s->find) - 1)
			return;
		s->find[l] = (char)k;
		s->find[l + 1] = '\0';
	}
	s->page = s->sel = s->hot = -1;
	s->top = 0;
	s->said[0] = '\0';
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
	w = win_open("App Store", 0, 0, 880, 600);
	s = w ? kcalloc(1, sizeof(*s)) : NULL;
	if (!s) {
		win_close(w);
		return;
	}
	s->page = s->hot = s->sel = -1;
	w->min_w = 580;
	w->min_h = 460;
	w->data = s;
	w->draw = sw_draw;
	w->click = sw_click;
	w->hover = sw_hover;
	w->wheel = sw_wheel;
	w->key = sw_key;
	win_focus(w);
}
