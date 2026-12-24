/* Orvix OS - Search
 *
 * One field that finds whatever there is: applications, files by their
 * name and by what is in them, settings, the answer to a sum, and the web
 * for the rest. With nothing typed it lists the applications.
 */
#include "gui.h"
#include "dec.h"
#include "icon.h"
#include "files.h"

#define SE_MAX   24
#define SE_ROW   40
#define SE_TOP   62
#define SE_WORDS 48

enum { SE_APP, SE_SUM, SE_PKG, SE_FILE, SE_SETTING, SE_WEB };

struct hit {
	int  kind, id;
	char name[FS_NAME_MAX];		/* of a file, all of it */
	char note[64];
};

struct search {
	char text[SE_WORDS];
	struct hit hit[SE_MAX];
	int  n, sel, top;
};

static struct hit *se_add(struct search *s, int kind, int id,
			  const char *name)
{
	struct hit *h;

	if (s->n >= SE_MAX)
		return NULL;
	h = &s->hit[s->n++];
	h->kind = kind;
	h->id = id;
	h->note[0] = '\0';
	strzcpy(h->name, name, sizeof(h->name));
	return h;
}

/* The line a word was found in, from a little before it. */
static void se_line(const char *text, const char *at, char *out, int room)
{
	const char *p = at;
	int n = 0;

	while (p > text && p[-1] != '\n' && at - p < 16)
		p--;
	if (p > text && p[-1] != '\n')		/* and from a whole word on */
		while (p < at && p[-1] != ' ')
			p++;
	for (; *p && *p != '\n' && n < room - 1; p++)
		if (n || *p != ' ')
			out[n++] = *p < ' ' ? ' ' : *p;
	out[n] = '\0';
}

static int se_text(const struct fs_file *f)
{
	u32 i;

	for (i = 0; i < f->size && i < 512; i++)
		if (!f->data[i] || (u8)f->data[i] > 0x7e)
			return 0;
	return f->size > 0;
}

/* What was thrown away stays out of it, and what is not a person's. */
static int se_looks(const struct fs_file *f)
{
	return f && strcmp(f->name, FS_TRASH) && !fs_in_trash(f->name) &&
	       !fs_is_system(f->name);
}

static void se_where(const struct fs_file *f, char *out, int room)
{
	char up[FS_NAME_MAX];

	fs_parent(f->name, up);
	snprintf(out, (size_t)room, "%s in %s", f->dir ? "Folder" : "File",
		 up[0] ? fs_base(up) : "Home");
}

static void se_find(struct search *s)
{
	const char *t = s->text;
	struct hit *h;
	struct dec v;
	char buf[24];
	int i, c, sum = 0;

	s->n = s->sel = s->top = 0;
	while (*t == ' ')
		t++;
	for (i = 0; t[i]; i++)			/* 1999 alone is no sum */
		sum |= strchr("+-*/(", t[i]) != NULL && i;
	if ((sum || *t == '(') && sheet_sum(t, &v)) {
		char out[DEC_TEXT];

		dec_text(v, out);
		h = se_add(s, SE_SUM, 0, out);
		strcpy(h->note, "Enter copies it");
	}
	for (i = 0; i < rail_entries(); i++)
		if (rail_entry(i) && strstr_ci(rail_entry(i), t)) {
			h = se_add(s, SE_APP, i, rail_entry(i));
			if (h && *t)
				strcpy(h->note, "Application");
		}
	if (!*t)
		return;
	/* An application that could be here is found as well. */
	for (i = 0; i < pkg_count() && !kept_back("Packages"); i++)
		if (!pkg_is_installed(i) && pkg_app(i) != APP_NONE &&
		    strstr_ci(apps_title(pkg_app(i)), t)) {
			h = se_add(s, SE_PKG, i, apps_title(pkg_app(i)));
			if (h)
				strcpy(h->note, "Not here yet: Enter installs "
				       "it");
		}
	for (i = 0; i < fs_count(); i++) {
		struct fs_file *f = fs_at(i);

		if (*t && se_looks(f) && strstr_ci(fs_base(f->name), t)) {
			h = se_add(s, SE_FILE, i, f->name);
			if (h)
				se_where(f, h->note, sizeof(h->note));
		}
	}
	for (i = 0; i < S_COUNT; i++)
		if (strstr_ci(cfg_label(i), t)) {
			h = se_add(s, SE_SETTING, i, cfg_label(i));
			if (h)
				snprintf(h->note, sizeof(h->note),
					 "Setting, now %s",
					 cfg_value_text(i, buf, sizeof(buf)));
		}
	/* What is in them comes after what they are called. One letter is in
	 * all of them. */
	for (c = 0; t[c] && c < 2; c++)
		;
	for (i = 0; c == 2 && i < fs_count() && s->n < SE_MAX - 1; i++) {
		struct fs_file *f = fs_at(i);
		const char *at;

		if (!se_looks(f) || strstr_ci(fs_base(f->name), t) ||
		    !se_text(f))
			continue;
		at = strstr_ci(f->data, t);
		if (!at)
			continue;
		h = se_add(s, SE_FILE, i, f->name);
		se_line(f->data, at, h->note, sizeof(h->note));
	}
	if (s->n == SE_MAX)
		s->n--;
	h = se_add(s, SE_WEB, 0, "Search the web");
	snprintf(h->note, sizeof(h->note), "for \"%s\"", t);
}

static int se_rows(struct window *w)
{
	int n = (w->h - SE_TOP - 8) / SE_ROW;

	return n < 1 ? 1 : n;
}

static void search_draw(struct window *w)
{
	struct search *s = w->data;
	int x = w->x + 14, y = w->y + 14, i, rows = se_rows(w);
	int cw = fb_char_wf('0', FONT_MONO);

	fb_round_rect_aa(x, y, w->w - 28, 36, 8, C_FIELD, 255);
	fb_round_frame_aa(x, y, w->w - 28, 36, 8, C_ACCENT, 255, 2);
	fb_round_frame_aa(x + 11, y + 9, 13, 13, 6, C_TEXT_3, 255, 2);
	fb_line(x + 22, y + 21, x + 26, y + 25, 2, C_TEXT_3, 255);
	fb_text_f(x + 36, y + 9, s->text, FONT_MONO, C_TEXT);
	if (!s->text[0])
		fb_text_f(x + 40, y + 9, "Applications, files, settings, "
			  "sums", FONT_UI, C_TEXT_3);
	fb_fill(x + 36 + (int)strlen(s->text) * cw, y + 9, 2, UI_LINE,
		C_ACCENT);

	for (i = 0; i < rows && s->top + i < s->n; i++) {
		const struct hit *h = &s->hit[s->top + i];
		int sel = s->top + i == s->sel, nw;
		u32 ink = sel ? C_WHITE : C_TEXT;
		u32 dim = sel ? C_WHITE : C_TEXT_3;
		const char *name;

		y = w->y + SE_TOP + i * SE_ROW;
		if (sel)
			fb_round_rect_aa(x - 6, y, w->w - 28, SE_ROW - 3, 8,
					 C_FILL, 255);
		if (h->kind == SE_APP)
			rail_picture(h->id, x + 16, y + SE_ROW / 2 - 2, 28);
		else if (h->kind == SE_SUM)
			fb_text_f(x + 11, y + 9, "=", FONT_UI_BOLD, dim);
		else if (h->kind == SE_FILE) {
			const struct fs_file *f = fs_find(h->name);

			icon_draw(f ? file_mark(f) : I_FOLDER, x + 16,
				  y + SE_ROW / 2 - 2, 26, ICON_PLAIN);
		} else if (h->kind == SE_PKG) {
			rail_picture(-2, x + 16, y + SE_ROW / 2 - 2, 28);
		} else if (h->kind == SE_SETTING) {
			rail_picture(-1, x + 16, y + SE_ROW / 2 - 2, 28);
		} else {
			fb_round_frame_aa(x + 9, y + 11, 15, 15, 7, dim, 255,
					  1);
			fb_hline(x + 10, y + 18, 13, dim);
			fb_vline(x + 16, y + 12, 13, dim);
		}
		name = h->kind == SE_FILE ? fs_base(h->name) : h->name;
		nw = fb_text_wf(name, FONT_UI_BOLD);
		if (nw > w->w / 2)
			nw = w->w / 2;
		ui_text_fit(x + 38, y + 9, nw, name, FONT_UI_BOLD, ink);
		ui_text_fit(x + 50 + nw, y + 9, w->w - 28 - 74 - nw, h->note,
			    FONT_UI, dim);
	}
	ui_scrollbar(w->x + w->w - 14, w->y + SE_TOP, rows * SE_ROW, s->top,
		     s->n, rows);
}

static void se_go(struct window *w, int i)
{
	struct search *s = w->data;
	struct hit h;
	char words[SE_WORDS];

	if (i < 0 || i >= s->n)
		return;
	h = s->hit[i];
	strcpy(words, s->text);
	/* First, so that what opens is not behind it. */
	win_close(w);
	switch (h.kind) {
	case SE_APP:
		rail_reveal(h.id);
		break;
	case SE_SUM:
		clip_set(h.name, (int)strlen(h.name));
		gui_notice("Copied", h.name, 0);
		break;
	case SE_PKG:
		i = pkg_install(pkg_name(h.id), NULL);
		if (i == PKG_OK)
			apps_launch(pkg_app(h.id));
		else
			app_alert("Search", h.name, pkg_strerror(i));
		break;
	case SE_FILE:
		/* By name: the list may have moved since it was made. */
		if (fs_exists(h.name))
			app_open_file(h.name);
		break;
	case SE_SETTING:
		app_setting(h.id);
		break;
	case SE_WEB:
		app_browse(words);
		break;
	}
	gui_invalidate();
}

static void search_click(struct window *w, int x, int y, int down, int dbl)
{
	struct search *s = w->data;
	int i = s->top + (y - SE_TOP) / SE_ROW;

	(void)x; (void)dbl;
	if (y < SE_TOP || i >= s->n)
		return;
	if (down) {
		s->sel = i;
		gui_damage_body(w);
	} else if (i == s->sel) {
		se_go(w, i);
	}
}

static void search_key(struct window *w, int key)
{
	struct search *s = w->data;
	int l = (int)strlen(s->text), rows = se_rows(w);

	switch (key) {
	case 27:       win_close(w); return;
	case '\n':     se_go(w, s->sel); return;
	case KEY_UP:   if (s->sel > 0) s->sel--; break;
	case KEY_DOWN: if (s->sel < s->n - 1) s->sel++; break;
	case 21:       s->text[0] = '\0'; se_find(s); break;
	case 22:
		clip_line(s->text + l, SE_WORDS - 4 - l);
		se_find(s);
		break;
	case '\b':
		if (l)
			s->text[l - 1] = '\0';
		se_find(s);
		break;
	default:
		if (key < ' ' || key > '~' || l >= SE_WORDS - 6)
			return;
		s->text[l] = (char)key;
		s->text[l + 1] = '\0';
		se_find(s);
		break;
	}
	if (s->sel < s->top)
		s->top = s->sel;
	if (s->sel >= s->top + rows)
		s->top = s->sel - rows + 1;
	gui_damage_body(w);
}

static void search_wheel(struct window *w, int notches)
{
	struct search *s = w->data;
	int most = s->n - se_rows(w);

	s->top -= notches;
	if (s->top > most)
		s->top = most;
	if (s->top < 0)
		s->top = 0;
	gui_damage_body(w);
}

void app_search(void)
{
	struct window *w = win_named("Search");
	struct search *s;
	int h = SE_TOP + SE_ROW * 8 + 8;

	if (w) {
		win_focus(w);
		return;
	}
	w = win_open("Search", 0, 0, 520, h);
	if (!w)
		return;
	s = kcalloc(1, sizeof(*s));
	if (!s) {
		win_close(w);
		return;
	}
	se_find(s);
	/* In the middle, where it is looked for, and not in the cascade. */
	w->x = DESK_X + (DESK_W - w->w) / 2;
	w->y = (fb_height() - w->h) / 3 + HEADER_H / 2;
	w->data = s;
	w->min_w = 360;
	w->min_h = SE_TOP + SE_ROW * 2;
	w->draw = search_draw;
	w->click = search_click;
	w->key = search_key;
	w->wheel = search_wheel;
	win_focus(w);
	gui_invalidate();
}
