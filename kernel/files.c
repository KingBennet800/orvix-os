/* Orvix OS - Files, and the window every application opens and saves with
 *
 * Both are the same thing to look at: the places down the side, the folder
 * that is shown, as a list or as pictures, and a bar along the bottom that
 * has what can be done. What is in the bar is all that sets them apart.
 *
 * What is shown is a list of the entries themselves, made anew whenever
 * anything about the files has changed, so refresh() comes before all use of
 * it. What has to outlive that goes by an entry's number, not its place.
 */
#include "gui.h"
#include "icon.h"
#include "pdf.h"
#include "picture.h"
#include "files.h"
#include "sound.h"

#define SIDE     156			/* the places */
#define PLACE_H  32
#define TOP      48			/* the way here, and two buttons */
#define HEAD     26			/* what the columns are */
#define ROW      28
#define TILE_W   112
#define TILE_H   104
#define FOOT     50
#define NAMES    64			/* longest that is typed here */

enum {
	BT_NONE, BT_UP, BT_VIEW, BT_NEW, BT_EMPTY, BT_ALL,
	BT_OPEN, BT_EDIT, BT_RENAME, BT_DELETE, BT_BACK, BT_GONE, BT_UNDO,
	BT_YES, BT_NO, BT_SAVE, BT_CANCEL,
};
enum { ASK_NOTHING, ASK_GONE, ASK_EMPTY, ASK_REPLACE };

struct item { struct fs_file *f; u32 id; u8 on; u8 mark; };

/* The part that is only there when an application asked. */
struct ask {
	int   save;
	u32   marks;			/* what may be opened, a bit each */
	char  name[NAMES];
	int   fresh;			/* the next letter starts it over */
	const char *ext;
	struct window *owner;
	void (*done)(struct window *owner, const char *path);
};

struct browse {
	char dir[FS_NAME_MAX];
	struct item *it;
	int  n, cap;
	u32  seen;			/* vol_changes() at the last look */
	int  all;			/* and with those of the system */
	int  sel;			/* where the keys are, or -1 */
	u32  sel_id;
	int  top;			/* the first row in view */
	int  pressed;			/* a button that is held down */
	int  asking;
	u32  edit_id;			/* being renamed, in place */
	char edit[NAMES];
	int  edit_fresh;
	char note[96];
	int  warn;			/* it is bad news */
	int  down, px, py;		/* the button is, since there */
	int  only;			/* let go, just this one is selected */
	int  carrying;
	struct ask *ask;
};

static int show_all, as_icons;		/* the same in every one of them */

/* Where what is being carried would go. */
static struct window *drop_win;
static char drop_dir[FS_NAME_MAX];
static int  drop_ok;

/* What can be undone: the last thing that moved anything. */
static struct { u32 id; char was[FS_NAME_MAX]; } *undo;
static int undos;
#define UNDO_MAX 256

static const struct { const char *name, *dir; int mark; } place[] = {
	{ "Home",      "",          I_HOME },
	{ "Documents", "Documents", I_DOCUMENTS },
	{ "Pictures",  "Pictures",  I_PICTURES },
	{ "Downloads", "Downloads", I_DOWNLOADS },
	{ "Trash",     FS_TRASH,    I_TRASH },
};
#define PLACES 5
#define TRASH  4

static int ends(const char *s, const char *with)
{
	int a = (int)strlen(s), b = (int)strlen(with);

	return a > b && !strcasecmp(s + a - b, with);
}

/* ------------------------------------------------------------------ *
 * What there is
 * ------------------------------------------------------------------ */
int file_mark(const struct fs_file *f)
{
	int w, h;
	u32 i;

	if (f->dir) {
		for (i = 1; i < TRASH; i++)
			if (!strcmp(f->name, place[i].dir))
				return place[i].mark;
		return I_FOLDER;
	}
	if (is_pdf((const u8 *)f->data, f->size))
		return I_PDF;
	if (pic_size((const u8 *)f->data, f->size, &w, &h))
		return I_PICTURE;
	if (ends(f->name, ".html") || ends(f->name, ".htm"))
		return I_WEB;
	if (ends(f->name, ".sheet") || ends(f->name, ".csv"))
		return I_SHEET;
	if (ends(f->name, ".opk"))
		return I_PACKAGE;
	if (is_wave((const u8 *)f->data, f->size) || ends(f->name, ".seq") ||
	    ends(f->name, ".mp3"))
		return I_MUSIC;
	for (i = 0; i < f->size && i < 512; i++)
		if (!f->data[i])
			return I_FILE;
	return I_TEXT;
}

static void refresh(struct browse *b)
{
	struct item *was = b->it, *it = NULL;
	int i, k, n = 0, m = b->n;

	if (b->seen == vol_changes() && b->all == show_all && b->it)
		return;
	b->seen = vol_changes();
	b->all = show_all;
	while (!fs_is_dir(b->dir)) {		/* it went away */
		fs_parent(b->dir, b->dir);
		b->sel_id = 0;
	}
	for (i = 0; i < fs_count(); i++)
		n += fs_in(fs_at(i)->name, b->dir);
	it = kcalloc((size_t)n + 1, sizeof(*it));
	b->it = it;
	b->n = 0;
	for (i = 0; it && i < fs_count(); i++) {
		struct fs_file *f = fs_at(i);

		if (!fs_in(f->name, b->dir) || !strcmp(f->name, FS_TRASH) ||
		    (!show_all && fs_is_system(f->name)))
			continue;
		/* In its place among the ones there are. */
		for (k = b->n; k > 0 && fs_before(f, it[k - 1].f); k--)
			it[k] = it[k - 1];
		it[k] = (struct item){ f, f->id, 0, 0 };
		b->n++;
	}
	for (i = 0; i < m; i++)
		for (k = 0; was[i].on && k < b->n; k++)
			if (it[k].id == was[i].id)
				it[k].on = 1;
	b->sel = -1;
	for (k = 0; k < b->n; k++) {
		it[k].mark = (u8)file_mark(it[k].f);
		if (it[k].id == b->sel_id)
			b->sel = k;
	}
	if (b->sel >= 0)
		it[b->sel].on = 1;
	for (k = 0; k < b->n && it[k].id != b->edit_id; k++)
		;
	if (k == b->n)
		b->edit_id = 0;
	kfree(was);
}

static int chosen(const struct browse *b)
{
	int i, n = 0;

	for (i = 0; i < b->n; i++)
		n += b->it[i].on;
	return n;
}

/* The only one, or NULL. */
static struct item *the_one(struct browse *b)
{
	struct item *one = NULL;
	int i;

	for (i = 0; i < b->n; i++)
		if (b->it[i].on) {
			if (one)
				return NULL;
			one = &b->it[i];
		}
	return one;
}

static void select_only(struct browse *b, int i)
{
	int k;

	for (k = 0; k < b->n; k++)
		b->it[k].on = k == i;
	b->sel = i;
	b->sel_id = i >= 0 ? b->it[i].id : 0;
}

static void say(struct browse *b, int warn, const char *s)
{
	strzcpy(b->note, s, sizeof(b->note));
	b->warn = warn;
}

static void go(struct browse *b, const char *dir)
{
	strzcpy(b->dir, dir, sizeof(b->dir));
	b->seen--;
	b->sel_id = b->edit_id = 0;
	b->top = 0;
	b->asking = ASK_NOTHING;
	b->note[0] = '\0';
	refresh(b);
	select_only(b, -1);
}

static void go_up(struct browse *b)
{
	char from[FS_NAME_MAX], up[FS_NAME_MAX];
	int i;

	if (!b->dir[0])
		return;
	strcpy(from, b->dir);
	fs_parent(from, up);
	go(b, up);
	for (i = 0; i < b->n; i++)
		if (!strcmp(b->it[i].f->name, from))
			select_only(b, i);
}

/* ------------------------------------------------------------------ *
 * Where it all is, measured from the window
 * ------------------------------------------------------------------ */
static int list_top(void) { return TOP + (as_icons ? 8 : HEAD); }

static int columns(struct window *w)
{
	int n = (w->w - SIDE - 24) / TILE_W;

	return !as_icons ? 1 : n < 1 ? 1 : n;
}

static int rows(struct window *w)
{
	int n = (w->h - list_top() - FOOT) / (as_icons ? TILE_H : ROW);

	return n < 1 ? 1 : n;
}

static void keep_in(struct window *w, struct browse *b, int show_sel)
{
	int c = columns(w), all = (b->n + c - 1) / c, r = rows(w);

	if (show_sel && b->sel >= 0) {
		if (b->sel / c < b->top)
			b->top = b->sel / c;
		if (b->sel / c >= b->top + r)
			b->top = b->sel / c - r + 1;
	}
	if (b->top > all - r)
		b->top = all - r;
	if (b->top < 0)
		b->top = 0;
}

/* 0 if it is out of view. */
static int item_rect(struct window *w, struct browse *b, int i, struct rect *r)
{
	int c = columns(w), row = i / c - b->top;
	int wide = (w->w - SIDE - 28) / c;

	if (row < 0 || row >= rows(w))
		return 0;
	if (as_icons)
		*r = (struct rect){ SIDE + 12 + i % c * wide,
				    list_top() + row * TILE_H,
				    wide - 8, TILE_H - 8 };
	else
		*r = (struct rect){ SIDE + 8, list_top() + row * ROW,
				    w->w - SIDE - 16 - SCROLLBAR_W, ROW - 2 };
	return 1;
}

static int item_at(struct window *w, struct browse *b, int x, int y)
{
	struct rect r;
	int i;

	for (i = b->top * columns(w); i < b->n; i++) {
		if (!item_rect(w, b, i, &r))
			break;
		if (ui_hit(x, y, r.x, r.y, r.w, r.h))
			return i;
	}
	return -1;
}

static int place_y(struct window *w, int i)
{
	(void)w;
	return 12 + i * PLACE_H + (i == TRASH ? 13 : 0);
}

static int place_at(struct window *w, int x, int y)
{
	int i;

	for (i = 0; i < PLACES; i++)
		if (ui_hit(x, y, 8, place_y(w, i), SIDE - 16, PLACE_H - 2))
			return i;
	return -1;
}

/* ---- buttons --------------------------------------------------------- */
struct btn { int id, x, y, w, on, style; const char *label; };

static void add_btn(struct btn *l, int *n, int id, const char *label, int on,
		    int style)
{
	l[*n] = (struct btn){ id, 0, 0, fb_text_wf(label, FONT_UI) + 26, on,
			      style, label };
	(*n)++;
}

/* All there are at the moment, in where they are. */
static int buttons(struct window *w, struct browse *b, struct btn *l)
{
	int n = 0, k = 0, i, x, trash = !strcmp(b->dir, FS_TRASH) ||
					fs_in_trash(b->dir);
	int some = chosen(b);
	struct item *one = the_one(b);
	struct ask *a = b->ask;

	if (b->asking) {
		add_btn(l, &n, BT_YES, b->asking == ASK_REPLACE ? "Replace" :
			b->asking == ASK_EMPTY ? "Empty Trash" :
			"Delete for good", 1, BTN_PRIMARY);
		add_btn(l, &n, BT_NO, "Cancel", 1, BTN_NORMAL);
	} else if (a && a->save) {
		add_btn(l, &n, BT_CANCEL, "Cancel", 1, BTN_NORMAL);
		add_btn(l, &n, BT_SAVE, "Save", a->name[0] && !trash,
			BTN_PRIMARY);
	} else if (a) {
		add_btn(l, &n, BT_CANCEL, "Cancel", 1, BTN_NORMAL);
		add_btn(l, &n, BT_OPEN, "Open", one && (one->f->dir ||
			(a->marks >> (one->mark - I_FOLDER) & 1)),
			BTN_PRIMARY);
	} else if (trash) {
		add_btn(l, &n, BT_BACK, "Put back", some > 0, BTN_NORMAL);
		add_btn(l, &n, BT_GONE, "Delete for good", some > 0,
			BTN_NORMAL);
	} else if (b->note[0] && !b->warn && undos && !some) {
		add_btn(l, &n, BT_UNDO, "Undo", 1, BTN_NORMAL);
	} else {
		add_btn(l, &n, BT_OPEN, "Open", one != NULL, BTN_NORMAL);
		add_btn(l, &n, BT_EDIT, "Edit", one && !one->f->dir &&
			one->mark != I_FILE, BTN_NORMAL);
		add_btn(l, &n, BT_RENAME, "Rename", one != NULL, BTN_NORMAL);
		add_btn(l, &n, BT_DELETE, "Delete", some > 0, BTN_NORMAL);
	}
	for (i = n - 1, x = w->w - GRIP; i >= 0; i--) {
		x -= l[i].w;
		l[i].x = x;
		l[i].y = w->h - FOOT + 11;
		x -= 6;
	}
	k = n;
	if (trash && !a)
		add_btn(l, &n, BT_EMPTY, "Empty Trash", fs_trash_count() > 0,
			BTN_NORMAL);
	else
		add_btn(l, &n, BT_NEW, "New folder", !trash, BTN_NORMAL);
	l[k].x = w->w - 12 - l[k].w;
	l[k].y = 9;
	add_btn(l, &n, BT_VIEW, "", 1, BTN_NORMAL);
	l[n - 1].w = 36;
	l[n - 1].x = l[k].x - 42;
	l[n - 1].y = 9;
	add_btn(l, &n, BT_UP, "", b->dir[0] != 0, BTN_NORMAL);
	l[n - 1].w = 32;
	l[n - 1].x = SIDE + 12;
	l[n - 1].y = 9;
	return n;
}
#define BTNS 12

static int button_at(struct window *w, struct browse *b, int x, int y)
{
	struct btn l[BTNS];
	int n = buttons(w, b, l), i;

	for (i = 0; i < n; i++)
		if (l[i].on && ui_hit(x, y, l[i].x, l[i].y, l[i].w, 30))
			return l[i].id;
	if (!b->ask && ui_hit(x, y, 8, w->h - 34, SIDE - 16, 26))
		return BT_ALL;
	return BT_NONE;
}

/* The way here, a word at a time. Draws it, or says which folder is at x. */
static int crumbs(struct window *w, struct browse *b, int hit, char *out)
{
	struct btn l[BTNS];
	int n = buttons(w, b, l), at[16], k = 0, i, x = SIDE + 56, end;
	char part[FS_NAME_MAX];
	const char *p = b->dir;

	end = l[n - 2].x - 12;
	/* Where each begins; the first is Home, before all of them. */
	at[k++] = -1;
	for (i = 0; p[i] && k < 16; i++)
		if (!i || p[i - 1] == '/')
			at[k++] = i;
	/* As many of the last as fit. */
	for (n = 0; n < k - 1; n++) {
		int wide = 0;

		for (i = n; i < k; i++) {
			const char *s = at[i] < 0 ? "Home" : p + at[i];
			int c;

			for (c = 0; s[c] && s[c] != '/'; c++)
				part[c] = s[c];
			part[c] = '\0';
			wide += fb_text_wf(part, FONT_UI_BOLD) + 22;
		}
		if (x + wide <= end + 22)
			break;
	}
	for (i = n; i < k; i++) {
		const char *s = at[i] < 0 ? "Home" : p + at[i];
		int c, tw;

		for (c = 0; s[c] && s[c] != '/'; c++)
			part[c] = s[c];
		part[c] = '\0';
		tw = fb_text_wf(part, FONT_UI_BOLD);
		if (tw > end - x)
			tw = end - x;
		if (hit >= 0) {
			if (hit >= x - 6 && hit < x + tw + 8) {
				c += at[i] < 0 ? 0 : at[i];
				if (at[i] < 0)
					c = 0;
				memcpy(out, p, (size_t)c);
				out[c] = '\0';
				return 1;
			}
		} else {
			ui_text_fit(w->x + x, w->y + 14, tw, part,
				    FONT_UI_BOLD,
				    i == k - 1 ? C_TEXT : C_TEXT_3);
			if (i < k - 1) {
				int cx = w->x + x + tw + 9, cy = w->y + 24;

				fb_line(cx, cy - 4, cx + 4, cy, 1, C_TEXT_3,
					255);
				fb_line(cx + 4, cy, cx, cy + 4, 1, C_TEXT_3,
					255);
			}
		}
		x += tw + 22;
	}
	return 0;
}

/* ------------------------------------------------------------------ *
 * Drawing
 * ------------------------------------------------------------------ */
static void size_text(u32 n, char *b, int room)
{
	if (n < 1000)
		snprintf(b, (size_t)room, "%u bytes", n);
	else if (n < 1000 * 1000)
		snprintf(b, (size_t)room, "%u KB", (n + 512) / 1024);
	else
		snprintf(b, (size_t)room, "%u.%u MB", n / 1048576,
			 n % 1048576 * 10 / 1048576);
}

static void when_text(const struct fs_file *f, char *b, int room)
{
	u32 stamp = f->stamp;
	struct rtc_time t;
	int y, mo, d, h, mi;

	if (!stamp) {
		/* Older volumes did not keep it. */
		snprintf(b, (size_t)room, f->saved ? "" : "Just now");
		return;
	}
	vol_unpack(stamp, &y, &mo, &d, &h, &mi);
	rtc_read(&t);
	if (y == t.year && mo == t.month && d == t.day)
		snprintf(b, (size_t)room, "Today %02d:%02d", h, mi);
	else
		snprintf(b, (size_t)room, "%d %.3s %d", d, ui_month(mo), y);
}

/* What is typed, from its end back as far as it fits, with the caret. */
static void typed(int x, int y, int w, const char *s, int fresh)
{
	int tw;

	while ((tw = fb_text_wf(s, FONT_UI)) > w - 20 && *s)
		s++;
	ui_sunken(x, y, w, 26);
	fb_round_frame_aa(x, y, w, 26, NEW_LOOK ? 10 : 6, C_ACCENT, 255, 2);
	if (fresh && *s)
		fb_fill_alpha(x + 7, y + 4, tw + 4, UI_LINE - 1, C_ACCENT, 70);
	fb_text_f(x + 9, y + 3, s, FONT_UI, C_TEXT);
	if (!fresh)
		fb_fill(x + 10 + tw, y + 4, 2, UI_LINE - 1, C_ACCENT);
}

static int is_drop(struct window *w, const char *dir)
{
	return drop_win == w && drop_ok && !strcmp(drop_dir, dir);
}

static void draw_side(struct window *w, struct browse *b)
{
	int i, x = w->x + 8;

	fb_fill(w->x, w->y, SIDE, w->h, C_HEAD);
	fb_vline(w->x + SIDE - 1, w->y, w->h, C_SEP);
	for (i = 0; i < PLACES; i++) {
		int y = w->y + place_y(w, i), here = !strcmp(b->dir,
							     place[i].dir);

		if (i == TRASH) {
			ui_hairline(x + 8, y - 8, SIDE - 32);
			here |= fs_in_trash(b->dir);
		}
		if (here)
			fb_round_rect_aa(x, y, SIDE - 17, PLACE_H - 2, 8,
					 C_CHIP, 255);
		if (is_drop(w, place[i].dir))
			fb_round_frame_aa(x, y, SIDE - 17, PLACE_H - 2, 8,
					  C_ACCENT, 255, 2);
		icon_draw(i == TRASH && fs_trash_count() ? I_TRASH_FULL :
			  place[i].mark, x + 17, y + 15, 20, ICON_PLAIN);
		fb_text_f(x + 34, y + 6, place[i].name,
			  here ? FONT_UI_BOLD : FONT_UI, C_TEXT);
	}
	if (!b->ask)
		ui_text_fit(x + 8, w->y + w->h - 31, SIDE - 32, show_all ?
			    "Hide system files" : "Show system files",
			    FONT_UI, C_TEXT_3);
}

static void draw_item(struct window *w, struct browse *b, int i,
		      const struct rect *at)
{
	struct item *it = &b->it[i];
	struct fs_file *f = it->f;
	const char *name = fs_base(f->name);
	int x = w->x + at->x, y = w->y + at->y, edit = it->id == b->edit_id;
	int dim = b->ask && !f->dir &&
		  !(b->ask->marks >> (it->mark - I_FOLDER) & 1);
	u32 ink = dim ? C_OFF : C_TEXT;
	char s[40];

	if (as_icons) {
		int tw = fb_text_wf(name, FONT_UI);

		if (it->on)
			fb_round_rect_aa(x, y, at->w, at->h, 12, C_CHIP, 255);
		if (f->dir && is_drop(w, f->name))
			fb_round_frame_aa(x, y, at->w, at->h, 12, C_ACCENT,
					  255, 2);
		icon_draw(it->mark, x + at->w / 2, y + 38, 56,
			  dim ? ICON_DIM : ICON_PLAIN);
		if (edit) {
			typed(x, y + 67, at->w, b->edit, b->edit_fresh);
			return;
		}
		if (tw > at->w - 12)
			tw = at->w - 12;
		if (it->on)
			fb_round_rect_aa(x + (at->w - tw) / 2 - 6, y + 70,
					 tw + 12, UI_LINE + 1, 7, C_FILL, 255);
		ui_text_fit(x + (at->w - tw) / 2, y + 71, tw + 1, name,
			    FONT_UI, it->on ? C_WHITE : ink);
		return;
	}
	if (it->on)
		fb_round_rect_aa(x, y, at->w, at->h, 7, C_FILL, 255);
	if (f->dir && is_drop(w, f->name))
		fb_round_frame_aa(x, y, at->w, at->h, 7, C_ACCENT, 255, 2);
	icon_draw(it->mark, x + 16, y + at->h / 2, 20,
		  dim ? ICON_DIM : ICON_PLAIN);
	if (it->on)
		ink = C_WHITE;
	else if (!dim)
		dim = 1, ink = C_TEXT;
	y += (at->h - UI_LINE) / 2;
	if (edit)
		typed(x + 30, y - 3, at->w - 230, b->edit, b->edit_fresh);
	else
		ui_text_fit(x + 34, y, at->w - 34 - 210, name, FONT_UI, ink);
	ink = it->on ? C_WHITE : C_TEXT_3;
	if (!f->dir) {
		when_text(f, s, sizeof(s));
		fb_text_f(x + at->w - 196, y, s, FONT_UI, ink);
		size_text(f->size, s, sizeof(s));
		fb_text_f(x + at->w - 10 - fb_text_wf(s, FONT_UI), y, s,
			  FONT_UI, ink);
	}
}

static void draw_glyph(int id, int x, int y, int on)
{
	u32 ink = on ? C_TEXT : C_OFF;
	int i;

	if (id == BT_UP) {
		fb_line(x + 18, y + 9, x + 12, y + 15, 2, ink, 255);
		fb_line(x + 12, y + 15, x + 18, y + 21, 2, ink, 255);
	} else if (as_icons) {		/* what it would change to */
		for (i = 0; i < 3; i++) {
			fb_fill(x + 10, y + 9 + i * 5, 2, 2, ink);
			fb_fill(x + 14, y + 9 + i * 5, 12, 2, ink);
		}
	} else {
		for (i = 0; i < 4; i++)
			fb_round_frame_aa(x + 10 + (i & 1) * 9,
					  y + 7 + (i >> 1) * 9, 7, 7, 2, ink,
					  255, 1);
	}
}

static void draw_foot(struct window *w, struct browse *b, struct btn *l)
{
	int x = w->x + SIDE + 14, y = w->y + w->h - FOOT, n = chosen(b);
	int room = l[0].x - SIDE - 26;
	struct item *one = the_one(b);
	char s[FS_NAME_MAX + 60], t[40];
	u32 ink = C_TEXT_3;
	int font = FONT_UI;

	ui_hairline(w->x + SIDE, y + 3, w->w - SIDE);
	if (b->asking) {
		ink = C_TEXT;
		font = FONT_UI_BOLD;
		if (b->asking == ASK_REPLACE)
			snprintf(s, sizeof(s), "%s is already there",
				 b->ask->name);
		else if (b->asking == ASK_EMPTY)
			n = fs_trash_count();
		if (b->asking == ASK_GONE && one)
			snprintf(s, sizeof(s), "Delete %s?",
				 fs_base(one->f->name));
		else if (b->asking != ASK_REPLACE)
			snprintf(s, sizeof(s), "%d item%s will be gone", n,
				 n == 1 ? "" : "s");
	} else if (b->ask && b->ask->save && !b->note[0]) {
		typed(x - 2, y + 13, room + 4, b->ask->name, b->ask->fresh);
		return;
	} else if (b->note[0]) {
		strzcpy(s, b->note, sizeof(s));
		ink = b->warn ? C_WARN : C_TEXT_2;
		if (b->warn)
			font = FONT_UI_BOLD;
	} else if (one && !strcmp(b->dir, FS_TRASH) && one->f->from[0]) {
		char up[FS_NAME_MAX];

		fs_parent(one->f->from, up);
		snprintf(s, sizeof(s), "Was in %s",
			 up[0] ? fs_base(up) : "Home");
	} else if (n > 1) {
		u32 total = 0;
		int i;

		for (i = 0; i < b->n; i++)
			total += b->it[i].on ? b->it[i].f->size : 0;
		size_text(total, t, sizeof(t));
		snprintf(s, sizeof(s), "%d of %d, %s", n, b->n, t);
	} else {
		snprintf(s, sizeof(s), "%d item%s%s", b->n,
			 b->n == 1 ? "" : "s", vol_mounted() ? "" :
			 ", not saved");
	}
	ui_text_fit(x, y + 17, room, s, font, ink);
}

static void draw(struct window *w)
{
	struct browse *b = w->data;
	struct btn l[BTNS];
	int i, n, c, x = w->x + SIDE;
	struct rect r;

	refresh(b);
	keep_in(w, b, 0);
	draw_side(w, b);
	crumbs(w, b, -1, NULL);
	n = buttons(w, b, l);
	for (i = 0; i < n; i++) {
		ui_button(w->x + l[i].x, w->y + l[i].y, l[i].w, 30, l[i].label,
			  b->pressed == l[i].id, l[i].on, l[i].style);
		if (l[i].id == BT_UP || l[i].id == BT_VIEW)
			draw_glyph(l[i].id, w->x + l[i].x, w->y + l[i].y,
				   l[i].on);
	}
	ui_hairline(x, w->y + TOP - 1, w->w - SIDE);
	if (!as_icons && b->n) {
		int right = x + 8 + w->w - SIDE - 16 - SCROLLBAR_W;

		fb_text_f(x + 42, w->y + TOP + 4, "Name", FONT_UI, C_TEXT_3);
		fb_text_f(right - 196, w->y + TOP + 4, "Changed", FONT_UI,
			  C_TEXT_3);
		fb_text_f(right - 10 - fb_text_wf("Size", FONT_UI),
			  w->y + TOP + 4, "Size", FONT_UI, C_TEXT_3);
	}
	c = columns(w);
	for (i = b->top * c; i < b->n && item_rect(w, b, i, &r); i++)
		draw_item(w, b, i, &r);
	if (!b->n) {
		const char *s = !strcmp(b->dir, FS_TRASH) ? "Trash is empty" :
				"Nothing in here yet";
		int cx = x + (w->w - SIDE) / 2;
		int cy = w->y + (TOP + w->h - FOOT) / 2;

		icon_draw(!strcmp(b->dir, FS_TRASH) ? I_TRASH : I_FOLDER, cx,
			  cy - 26, 56, ICON_DIM);
		fb_text_f(cx - fb_text_wf(s, FONT_UI) / 2, cy + 12, s,
			  FONT_UI, C_TEXT_3);
	}
	/* The folder itself, when that is where it would go. */
	if (is_drop(w, b->dir))
		fb_round_frame_aa(x + 4, w->y + TOP + 3, w->w - SIDE - 8,
				  w->h - TOP - FOOT - 4, 10, C_ACCENT, 255, 2);
	ui_scrollbar(w->x + w->w - 14, w->y + list_top(),
		     rows(w) * (as_icons ? TILE_H : ROW), b->top,
		     (b->n + c - 1) / c, rows(w));
	draw_foot(w, b, l);
}

/* ------------------------------------------------------------------ *
 * Doing things
 * ------------------------------------------------------------------ */
static void undo_begin(void)
{
	if (!undo)
		undo = kmalloc(UNDO_MAX * sizeof(*undo));
	undos = 0;
}

static void undo_add(struct fs_file *f)
{
	if (!undo || undos >= UNDO_MAX)
		return;
	undo[undos].id = f->id;
	strcpy(undo[undos++].was, f->name);
}

static void undo_it(struct browse *b)
{
	char to[FS_NAME_MAX], s[96];
	int i, k, n = 0;

	for (i = 0; i < undos; i++)
		for (k = 0; k < fs_count(); k++) {
			struct fs_file *f = fs_at(k);

			if (f->id != undo[i].id)
				continue;
			strcpy(to, undo[i].was);
			fs_free_name(to);
			if (fs_rename(f->name, to) == 0) {
				fs_from(to, "");
				n++;
			}
			break;
		}
	undos = 0;
	snprintf(s, sizeof(s), n ? "Undone" : "There is nothing to undo");
	say(b, 0, s);
	gui_invalidate();
}

static const char *trouble(int r)
{
	return r == -4 ? "A folder cannot go inside itself" :
	       r == -3 ? "That would make a name too long" :
	       "There is something in the way";
}

/* All that is selected, to there. To Trash means thrown away. */
static void move_to(struct browse *b, const char *dir)
{
	char to[FS_NAME_MAX * 2], s[96], what[40];
	int i, n = 0, r, bad = 0, trash = !strcmp(dir, FS_TRASH);
	int all = chosen(b);

	undo_begin();
	for (i = 0; i < b->n; i++) {
		struct fs_file *f = b->it[i].f;

		if (!b->it[i].on)
			continue;
		strzcpy(what, fs_base(f->name), sizeof(what));
		undo_add(f);
		if (trash) {
			r = fs_trash(f->name);
		} else {
			snprintf(to, sizeof(to), "%s%s%s", dir,
				 dir[0] ? "/" : "", fs_base(f->name));
			if (strlen(to) >= FS_NAME_MAX) {
				r = -3;
			} else {
				fs_free_name(to);
				r = fs_rename(f->name, to);
				if (r == 0)
					fs_from(to, "");
			}
		}
		if (r) {
			bad = r;
			undos -= undos > 0;
		} else {
			n++;
		}
	}
	if (all > 1)
		snprintf(what, sizeof(what), "%d items", n);
	if (bad)
		say(b, 1, trouble(bad));
	else {
		snprintf(s, sizeof(s), "%s: %s", trash ? "In Trash now" :
			 dir[0] ? fs_base(dir) : "Home", what);
		if (!trash)
			snprintf(s, sizeof(s), "Moved %s to %s", what,
				 dir[0] ? fs_base(dir) : "Home");
		say(b, 0, s);
	}
	b->sel_id = 0;
	gui_invalidate();
}

static void put_back(struct browse *b)
{
	char to[FS_NAME_MAX] = "", s[96];
	int i, n = 0, bad = 0;

	for (i = 0; i < b->n; i++)
		if (b->it[i].on) {
			if (fs_restore(b->it[i].f->name, to))
				bad = 1;
			else
				n++;
		}
	fs_parent(to, to);
	if (n == 1)
		snprintf(s, sizeof(s), "Back in %s",
			 to[0] ? fs_base(to) : "Home");
	else
		snprintf(s, sizeof(s), "%d items are back", n);
	say(b, bad, bad ? "Not all of it could go back" : s);
	b->sel_id = 0;
	gui_invalidate();
}

static void gone(struct browse *b)
{
	int i, n = 0;
	char s[40];

	for (i = 0; i < b->n; i++)
		if (b->it[i].on) {
			fs_delete(b->it[i].f->name);
			n++;
		}
	snprintf(s, sizeof(s), "%d item%s deleted", n, n == 1 ? "" : "s");
	say(b, 0, s);
	b->sel_id = 0;
	gui_invalidate();
}

static void begin_edit(struct browse *b, struct item *it)
{
	b->edit_id = it->id;
	strzcpy(b->edit, fs_base(it->f->name), sizeof(b->edit));
	b->edit_fresh = 1;
	b->note[0] = '\0';
}

static void end_edit(struct window *w, struct browse *b, int yes)
{
	char to[FS_NAME_MAX * 2];
	int i, r;

	refresh(b);
	for (i = 0; i < b->n && b->it[i].id != b->edit_id; i++)
		;
	if (i == b->n || !yes ||
	    !strcmp(b->edit, fs_base(b->it[i].f->name))) {
		b->edit_id = 0;
		gui_damage_body(w);
		return;
	}
	snprintf(to, sizeof(to), "%s%s%s", b->dir, b->dir[0] ? "/" : "",
		 b->edit);
	if (!b->edit[0]) {
		say(b, 1, "Type a name");
	} else if (strlen(to) >= FS_NAME_MAX) {
		say(b, 1, "That name is too long");
	} else {
		r = fs_rename(b->it[i].f->name, to);
		if (r == 0) {
			b->edit_id = 0;
			b->note[0] = '\0';
			undos = 0;
			refresh(b);
			keep_in(w, b, 1);
		} else {
			say(b, 1, r == -2 && fs_exists(to) ?
			    "That name is taken" : r == -2 ?
			    "Nothing can be called that" : trouble(r));
		}
	}
	gui_invalidate();
}

static void new_folder(struct window *w, struct browse *b)
{
	char path[FS_NAME_MAX * 2];
	int i;

	snprintf(path, sizeof(path), "%s%sNew folder", b->dir,
		 b->dir[0] ? "/" : "");
	if (strlen(path) >= FS_PATH_MAX) {
		say(b, 1, "This is as deep as folders go");
		return;
	}
	fs_free_name(path);
	if (fs_mkdir(path)) {
		say(b, 1, fs_full() ? "There is no room for more" :
		    "There is not enough memory");
		return;
	}
	refresh(b);
	for (i = 0; i < b->n; i++)
		if (!strcmp(b->it[i].f->name, path)) {
			select_only(b, i);
			begin_edit(b, &b->it[i]);
		}
	keep_in(w, b, 1);
	gui_invalidate();
}

/* What is opened to change it, rather than to look at it. */
static void edit_file(const char *path, int mark)
{
	const struct fs_file *f = fs_find(path);

	if (mark == I_SHEET && f)
		app_open_file(path);
	else if (mark == I_MUSIC)
		app_open_file(path);
	else if (mark == I_PDF)
		app_preview(path);	/* there is no changing those */
	else if (mark == I_PICTURE && f && !is_svg((u8 *)f->data, f->size))
		app_paint(path);
	else
		app_notepad(path);
}

/* What was asked for is `path`. The window goes first, so that what the
 * application does next is not behind it. */
static void answer(struct window *w, const char *path)
{
	struct browse *b = w->data;
	struct ask a = *b->ask;
	char p[FS_NAME_MAX];

	strzcpy(p, path, sizeof(p));
	win_close(w);
	if (a.owner)
		win_focus(a.owner);
	a.done(a.owner, p);
	gui_invalidate();
}

static void save_it(struct window *w, struct browse *b, int sure)
{
	struct ask *a = b->ask;
	char p[FS_NAME_MAX * 2], c[FS_NAME_MAX];
	int l;

	/* An ending says what it is, to whoever looks at the name. */
	l = (int)strlen(a->name);
	if (l && a->ext && !ends(a->name, a->ext) &&
	    (!strchr(a->name, '.') || !strcmp(a->ext, ".png")) &&
	    l + (int)strlen(a->ext) < NAMES)
		strcpy(a->name + l, a->ext);
	snprintf(p, sizeof(p), "%s%s%s", b->dir, b->dir[0] ? "/" : "",
		 a->name);
	b->note[0] = '\0';
	if (!l)
		return;
	if (strchr(a->name, '/') || strlen(p) > FS_PATH_MAX ||
	    !fs_path("", p, c) || strcmp(c, p)) {
		say(b, 1, strlen(p) > FS_PATH_MAX ? "That name is too long" :
		    "Nothing can be called that");
	} else if (fs_is_dir(p)) {
		say(b, 1, "There is a folder called that");
	} else if (fs_find(p) && !sure) {
		b->asking = ASK_REPLACE;
	} else if (!fs_find(p) && fs_full()) {
		say(b, 1, "There is no room for another file");
	} else {
		answer(w, p);
		return;
	}
	gui_invalidate();
}

/* The one that is selected, whatever opening it means here. */
static void open_it(struct window *w, struct browse *b)
{
	struct item *one = the_one(b);
	char path[FS_NAME_MAX];

	if (!one)
		return;
	strcpy(path, one->f->name);
	if (one->f->dir) {
		go(b, path);
		gui_damage_body(w);
	} else if (!b->ask) {
		app_open_file(path);
	} else if (b->ask->marks >> (one->mark - I_FOLDER) & 1) {
		if (b->ask->save)
			save_it(w, b, 0);
		else
			answer(w, path);
	}
}

/* There may be no window any more afterwards. */
static void press(struct window *w, int id)
{
	struct browse *b = w->data;
	struct item *one = the_one(b);

	if (id != BT_UNDO && id != BT_YES)
		b->note[0] = '\0';
	switch (id) {
	case BT_UP:     go_up(b); break;
	case BT_VIEW:   as_icons ^= 1; b->top = 0; keep_in(w, b, 1); break;
	case BT_NEW:    new_folder(w, b); break;
	case BT_ALL:    show_all ^= 1; break;
	case BT_OPEN:   open_it(w, b); return;
	case BT_EDIT:
		if (one) {
			char p[FS_NAME_MAX];

			strcpy(p, one->f->name);
			edit_file(p, one->mark);
			return;
		}
		break;
	case BT_RENAME:
		if (one)
			begin_edit(b, one);
		break;
	case BT_DELETE: move_to(b, FS_TRASH); break;
	case BT_BACK:   put_back(b); break;
	case BT_GONE:   b->asking = ASK_GONE; break;
	case BT_EMPTY:  b->asking = ASK_EMPTY; break;
	case BT_UNDO:   undo_it(b); break;
	case BT_SAVE:   save_it(w, b, 0); return;
	case BT_CANCEL: win_close(w); return;
	case BT_NO:
		if (b->ask)
			b->ask->fresh = 1;	/* for another name */
		b->asking = ASK_NOTHING;
		break;
	case BT_YES:
		if (b->asking == ASK_REPLACE) {
			b->asking = ASK_NOTHING;
			save_it(w, b, 1);
			return;
		}
		if (b->asking == ASK_EMPTY) {
			fs_empty_trash();
			sound_play(SND_TRASH);
			undos = 0;
		} else {
			gone(b);
		}
		b->asking = ASK_NOTHING;
		break;
	}
	gui_invalidate();
}

/* ------------------------------------------------------------------ *
 * The pointer
 * ------------------------------------------------------------------ */

/* The folder of a window that this point is over. */
static int folder_at(struct window *w, int x, int y, char *out)
{
	struct browse *b = w->data;
	int i = place_at(w, x, y);

	if (i >= 0) {
		strcpy(out, place[i].dir);
		return 1;
	}
	if (x < SIDE || y < 0 || y >= w->h)
		return 0;
	if (y < TOP)
		return crumbs(w, b, x, out);
	refresh(b);
	i = item_at(w, b, x, y);
	strcpy(out, i >= 0 && b->it[i].f->dir ? b->it[i].f->name : b->dir);
	return 1;
}

static void draw_files(struct window *w) { draw(w); }

/* Is there any sense in what is carried going there? */
static int may_go(struct browse *b, const char *dir)
{
	int i;

	if (!strcmp(dir, b->dir))
		return 0;
	if (fs_in_trash(dir))		/* in it, but not in its folders */
		return 0;
	for (i = 0; i < b->n; i++)
		if (b->it[i].on && b->it[i].f->dir &&
		    (!strcmp(dir, b->it[i].f->name) ||
		     fs_under(dir, b->it[i].f->name)))
			return 0;
	return 1;
}

static void motion(struct window *w, int x, int y)
{
	struct browse *b = w->data;
	struct window *over, *was = drop_win;
	char to[FS_NAME_MAX] = "";
	int ok = 0, n;

	if (!b->down || b->ask)
		return;
	if (!b->carrying) {
		int dx = x - b->px, dy = y - b->py;
		struct item *one;

		if (dx * dx + dy * dy < 36)
			return;
		refresh(b);
		n = chosen(b);
		if (!n || b->edit_id)
			return;
		one = the_one(b);
		b->carrying = 1;
		if (n > 1)
			snprintf(to, sizeof(to), "%d items", n);
		else
			strcpy(to, fs_base(one->f->name));
		gui_carry(to, one ? one->mark : I_FILE);
		to[0] = '\0';
	}
	over = gui_window_at(w->x + x, w->y + y);
	if (over && over->draw == draw_files)
		ok = folder_at(over, w->x + x - over->x, w->y + y - over->y,
			       to) && may_go(b, to);
	else if (over && (over->app == APP_NOTEPAD || over->app == APP_PAINT ||
			  !strcmp(over->title, "Preview")))
		ok = the_one(b) && !the_one(b)->f->dir;
	gui_carry_to(w->x + x, w->y + y, ok);
	if (over != was || ok != drop_ok || strcmp(to, drop_dir)) {
		if (was && was->used)
			gui_damage_body(was);
		drop_win = over;
		drop_ok = ok;
		strcpy(drop_dir, to);
		if (over)
			gui_damage_body(over);
	}
}

static void let_go(struct window *w)
{
	struct browse *b = w->data;
	struct window *over = drop_win;
	struct item *one = the_one(b);
	char dir[FS_NAME_MAX], path[FS_NAME_MAX] = "";
	int ok = drop_ok;

	strcpy(dir, drop_dir);
	drop_win = NULL;
	drop_ok = 0;
	b->carrying = 0;
	gui_carry(NULL, 0);
	gui_invalidate();
	refresh(b);
	if (!ok || !over || !over->used)
		return;
	if (over->draw == draw_files) {
		move_to(b, dir);
		return;
	}
	if (one)
		strcpy(path, one->f->name);
	if (over->app == APP_NOTEPAD)
		app_notepad(path);
	else if (over->app == APP_PAINT)
		app_paint(path);
	else
		app_preview(path);
}

static void click(struct window *w, int x, int y, int down, int dbl)
{
	struct browse *b = w->data;
	int i, k, from;
	char to[FS_NAME_MAX];

	refresh(b);
	if (!down) {
		i = b->pressed;
		b->pressed = BT_NONE;
		if (b->carrying) {
			b->down = 0;
			let_go(w);
			return;
		}
		if (b->down && b->only >= 0 && b->only < b->n)
			select_only(b, b->only);
		b->down = 0;
		gui_damage_body(w);
		if (i && button_at(w, b, x, y) == i)
			press(w, i);
		return;
	}
	b->only = -1;
	i = button_at(w, b, x, y);
	if (i) {
		if (b->edit_id)
			end_edit(w, b, 1);
		b->pressed = i;
		gui_damage_body(w);
		return;
	}
	if (b->asking)
		return;
	if (b->edit_id) {
		end_edit(w, b, 1);
		if (b->edit_id)
			return;
	}
	i = place_at(w, x, y);
	if (i >= 0) {
		if (!fs_is_dir(place[i].dir))	/* it can be made again */
			fs_mkdir(place[i].dir);
		go(b, place[i].dir);
		gui_damage_body(w);
		return;
	}
	if (y < TOP && x >= SIDE) {
		if (crumbs(w, b, x, to))
			go(b, to);
		gui_damage_body(w);
		return;
	}
	if (x < SIDE || y >= w->h - FOOT)
		return;
	b->note[0] = '\0';
	i = item_at(w, b, x, y);
	if (i < 0) {
		select_only(b, -1);
		gui_damage_body(w);
		return;
	}
	b->down = 1;
	b->px = x;
	b->py = y;
	if (dbl) {
		b->down = 0;
		select_only(b, i);
		if (b->ask && b->ask->save && !b->it[i].f->dir)
			strzcpy(b->ask->name, fs_base(b->it[i].f->name),
				NAMES);
		open_it(w, b);
		return;
	}
	if (kbd_shift_held() && b->sel >= 0 && !b->ask) {
		from = b->sel < i ? b->sel : i;
		for (k = 0; k < b->n; k++)
			b->it[k].on = k >= from && k <= b->sel + i - from;
	} else if (kbd_ctrl_held() && !b->ask) {
		b->it[i].on ^= 1;
		b->sel = b->it[i].on ? i : -1;
		b->sel_id = b->it[i].on ? b->it[i].id : 0;
	} else if (b->it[i].on) {
		b->only = i;		/* unless they are all being moved */
	} else {
		select_only(b, i);
	}
	if (b->ask && b->ask->save && !b->it[i].f->dir) {
		strzcpy(b->ask->name, fs_base(b->it[i].f->name), NAMES);
		b->ask->fresh = 0;
	}
	gui_damage_body(w);
}

static void wheel(struct window *w, int notches)
{
	struct browse *b = w->data;

	b->top -= as_icons ? notches : notches * cfg(S_WHEEL);
	keep_in(w, b, 0);
	gui_damage_body(w);
}

/* ------------------------------------------------------------------ *
 * The keys
 * ------------------------------------------------------------------ */

/* 1 if it was one for a line of text. */
static int type_in(char *s, int *fresh, int k)
{
	int l = (int)strlen(s);

	if (k == '\b') {
		s[*fresh || !l ? 0 : l - 1] = '\0';
	} else if (k >= ' ' && k < 0x7f && k != '/') {
		if (*fresh)
			l = 0;
		if (l < NAMES - 1 && (l || k != ' ')) {
			s[l] = (char)k;
			s[l + 1] = '\0';
		}
	} else {
		return 0;
	}
	*fresh = 0;
	return 1;
}

static void key(struct window *w, int k)
{
	struct browse *b = w->data;
	int c = columns(w), i, by = 0;

	refresh(b);
	if (b->edit_id) {
		if (k == '\n' || k == 27)
			end_edit(w, b, k == '\n');
		else if (k == KEY_RIGHT || k == KEY_END)
			b->edit_fresh = 0;
		else if (type_in(b->edit, &b->edit_fresh, k))
			b->note[0] = '\0';
		gui_damage_body(w);
		return;
	}
	if (b->asking) {
		if (k == '\n')
			press(w, BT_YES);
		else if (k == 27)
			press(w, BT_NO);
		return;
	}
	if (b->ask) {
		if (k == 27) {
			win_close(w);
			return;
		}
		if (b->ask->save && k == '\n') {
			save_it(w, b, 0);
			return;
		}
		if (b->ask->save && (k == KEY_RIGHT || k == KEY_END) &&
		    b->ask->fresh) {
			b->ask->fresh = 0;
			gui_damage_body(w);
			return;
		}
		if (b->ask->save && type_in(b->ask->name, &b->ask->fresh, k)) {
			b->note[0] = '\0';
			gui_damage_body(w);
			return;
		}
	}
	switch (k) {
	case KEY_UP:    by = -c; break;
	case KEY_DOWN:  by = b->sel < 0 ? 1 : c; break;
	case KEY_LEFT:  by = as_icons ? -1 : 0; break;
	case KEY_RIGHT: by = as_icons ? 1 : 0; break;
	case KEY_PGUP:  by = -(rows(w) - 1) * c; break;
	case KEY_PGDN:  by = (rows(w) - 1) * c; break;
	case KEY_HOME:  by = -b->n; break;
	case KEY_END:   by = b->n; break;
	case '\n':      open_it(w, b); return;
	case '\b':      go_up(b); break;
	case 1:				/* Ctrl-A */
		for (i = 0; i < b->n && !b->ask; i++)
			b->it[i].on = 1;
		break;
	case 26:			/* Ctrl-Z */
		if (!b->ask)
			undo_it(b);
		break;
	case KEY_DELETE:
		if (b->ask || !chosen(b))
			return;
		press(w, fs_in_trash(b->it[0].f->name) ? BT_GONE : BT_DELETE);
		return;
	default:
		/* A letter goes to the next that begins with it. */
		if (k <= ' ' || k >= 0x7f || !b->n)
			return;
		for (i = 1; i <= b->n; i++) {
			int at = (b->sel + i + b->n) % b->n;
			char s = fs_base(b->it[at].f->name)[0];

			if ((s | 32) == (k | 32)) {
				select_only(b, at);
				break;
			}
		}
	}
	if (by && b->n) {
		int to = (b->sel < 0 ? by > 0 ? -1 : 0 : b->sel) + by;

		if (to >= b->n)
			to = b->n - 1;
		if (to < 0)
			to = 0;
		if (kbd_shifted() && b->sel >= 0 && !b->ask) {
			int a = b->sel < to ? b->sel : to;

			for (i = a; i <= b->sel + to - a; i++)
				b->it[i].on = 1;
			b->sel = to;
			b->sel_id = b->it[to].id;
		} else {
			select_only(b, to);
		}
	}
	keep_in(w, b, 1);
	gui_damage_body(w);
}

/* ------------------------------------------------------------------ *
 * The windows
 * ------------------------------------------------------------------ */
static void closed(struct window *w)
{
	struct browse *b = w->data;

	if (drop_win == w)
		drop_win = NULL;
	if (!b)
		return;
	if (b->carrying)
		gui_carry(NULL, 0);
	kfree(b->it);
	kfree(b->ask);
	b->it = NULL;
	b->ask = NULL;
}

static struct browse *browse(struct window *w)
{
	struct browse *b = kcalloc(1, sizeof(*b));

	if (!b) {
		win_close(w);
		return NULL;
	}
	b->sel = b->only = -1;
	b->seen = vol_changes() - 1;
	w->data = b;
	w->min_w = 580;
	w->min_h = 280;
	w->draw = draw;
	w->click = click;
	w->motion = motion;
	w->key = key;
	w->wheel = wheel;
	w->closed = closed;
	return b;
}

void app_folder(const char *path)
{
	struct window *w = win_open("Files", 0, 0, 700, 440);
	struct browse *b;

	if (!w)
		return;
	b = browse(w);
	if (!b)
		return;
	w->draw = draw_files;
	go(b, path);
	win_focus(w);
}

void app_files(void) { app_folder(""); }

/* The one this window has asked with, if it is still there. */
static struct window *asked_by(struct window *owner)
{
	struct window *w;
	int i;

	for (i = 0; (w = gui_window(i)) != NULL; i++)
		if (w->draw == draw && w->data) {
			struct ask *a = ((struct browse *)w->data)->ask;

			if (a && a->owner == owner)
				return w;
		}
	return NULL;
}

static struct browse *ask(struct window *owner, const char *title,
			  const char *dir,
			  void (*done)(struct window *, const char *))
{
	struct window *w = asked_by(owner);
	struct browse *b;

	if (w)
		win_close(w);
	w = win_open(title, 0, 0, 620, 400);
	if (!w)
		return NULL;
	b = browse(w);
	if (!b)
		return NULL;
	b->ask = kcalloc(1, sizeof(*b->ask));
	if (!b->ask) {
		win_close(w);
		return NULL;
	}
	b->ask->owner = owner;
	b->ask->done = done;
	b->ask->marks = ~0u;
	go(b, fs_is_dir(dir) ? dir : "");
	if (owner) {			/* over the window it is for */
		w->x = owner->x + (owner->w - w->w) / 2;
		w->y = owner->y + 30;
		gui_keep_on_screen(w);
	}
	win_focus(w);
	return b;
}

/* `like` is where it is to begin with, name and all. */
void file_save_as(struct window *owner, const char *like, const char *ext,
		  void (*done)(struct window *owner, const char *path))
{
	char dir[FS_NAME_MAX];
	struct browse *b;

	fs_parent(like, dir);
	b = ask(owner, "Save as", dir, done);
	if (!b)
		return;
	b->ask->save = 1;
	b->ask->fresh = 1;
	b->ask->ext = ext;
	strzcpy(b->ask->name, fs_base(like), NAMES);
}

void file_open(struct window *owner, const char *dir, u32 marks,
	       void (*done)(struct window *owner, const char *path))
{
	struct browse *b = ask(owner, "Open", dir, done);

	if (b)
		b->ask->marks = marks;
}

/* A window is closing, and nobody is left to tell. */
void files_forget(struct window *owner)
{
	struct window *w = asked_by(owner);

	if (w && w != owner)
		win_close(w);
}

/* "Documents/untitled1.txt", or the first like it that nothing has, saved
 * or in a window. */
void file_new_name(const char *dir, const char *stem, const char *ext,
		   char *out)
{
	int i;

	for (i = 1; i < 10000; i++) {
		snprintf(out, FS_NAME_MAX, "%s%s%s%d%s", dir, dir[0] ? "/" :
			 "", stem, i, ext);
		if (!fs_exists(out) && !win_named(fs_base(out)))
			return;
	}
}
