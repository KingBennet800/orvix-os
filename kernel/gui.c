/* Orvix OS - the Strand shell
 *
 * Ordinary floating windows: movable, resizable, overlapping, with a
 * z-order. Maximise expands the frame and the application lays its
 * content out to whatever size it is given, so a bigger window shows
 * more rather than the same thing surrounded by empty paper.
 *
 * The launcher is a RAIL: a pill inset from one edge of the screen,
 * floating above the desktop rather than welded to the bezel. It holds
 * one flat mark per application, a system tile and the clock.
 *
 * Painting is damage-tracked. A full recomposite at 2560x1600 is
 * sixteen megabytes of work and almost nothing that happens needs it:
 * a keystroke changes one window, the clock changes one corner of the
 * rail. Callers say what changed and the compositor confines itself to
 * that rectangle.
 */
#include "gui.h"
#include "lock.h"
#include "desks.h"
#include "start.h"
#include "pills.h"
#include "icon.h"
#include "glass.h"
#include "picture.h"
#include "net.h"
#include "proc.h"
#include "store.h"
#include "update.h"
#include "files.h"
#include "sound.h"

/* ------------------------------------------------------------------ *
 * Pointer
 * ------------------------------------------------------------------ */
#define CUR_W 16
#define CUR_H 16

/* The pointer, in six shapes.
 *
 * B is the outline, W the fill, '.' transparent. Line art rather than
 * a bitmap blob so the shapes can be read and edited here, and so the
 * outline is explicit -- a white arrow with no outline disappears over
 * white paper, which is most of a window.
 *
 * A shape that only ever appears while something is being dragged, or
 * while the pointer is over a handle, is the only hint there is that
 * the handle exists at all: window edges are five pixels wide and
 * nothing else marks them.
 */
enum {
	CUR_NONE = -1,			/* over a game on all of the screen */
	CUR_ARROW, CUR_SIZE_H, CUR_SIZE_V, CUR_SIZE_NWSE, CUR_SIZE_NESW,
	CUR_MOVE, CUR_COUNT
};

static const char *const cursor_art[CUR_COUNT][CUR_H] = {
	[CUR_ARROW] = {
		"B...............",
		"BB..............",
		"BWB.............",
		"BWWB............",
		"BWWWB...........",
		"BWWWWB..........",
		"BWWWWWB.........",
		"BWWWWWWB........",
		"BWWWWWWWB.......",
		"BWWWWWWWWB......",
		"BWWWWWBBBB......",
		"BWWBWWB.........",
		"BWB.BWWB........",
		"BB..BWWB........",
		"B....BWWB.......",
		"......BBB.......",
	},
	[CUR_SIZE_H] = {
		"................",
		"................",
		"................",
		"................",
		"...B........B...",
		"..BWB......BWB..",
		".BWWBBBBBBBBWWB.",
		"BWWWWWWWWWWWWWWB",
		"BWWWWWWWWWWWWWWB",
		".BWWBBBBBBBBWWB.",
		"..BWB......BWB..",
		"...B........B...",
		"................",
		"................",
		"................",
		"................",
	},
	[CUR_SIZE_V] = {
		".......BB.......",
		"......BWWB......",
		".....BWWWWB.....",
		"....BWWWWWWB....",
		"...BBBBWWBBBB...",
		"......BWWB......",
		"......BWWB......",
		"......BWWB......",
		"......BWWB......",
		"......BWWB......",
		"......BWWB......",
		"...BBBBWWBBBB...",
		"....BWWWWWWB....",
		".....BWWWWB.....",
		"......BWWB......",
		".......BB.......",
	},
	[CUR_SIZE_NWSE] = {
		"BBBBBBB.........",
		"BWWWWWB.........",
		"BWWWWB..........",
		"BWWWB...........",
		"BWWWWB..........",
		"BWBBWWB.........",
		"BB..BWWB........",
		"B....BWWB.......",
		".......BWWB....B",
		"........BWWBBBWB",
		".........BWWWWWB",
		"..........BWWWWB",
		"...........BWWWB",
		"..........BWWWWB",
		".........BWWWWWB",
		".........BBBBBBB",
	},
	[CUR_SIZE_NESW] = {
		".........BBBBBBB",
		".........BWWWWWB",
		"..........BWWWWB",
		"...........BWWWB",
		"..........BWWWWB",
		".........BWWWWWB",
		"........BWWBBBWB",
		".......BWWB....B",
		"B....BWWB.......",
		"BB..BWWB........",
		"BWBBWWB.........",
		"BWWWWB..........",
		"BWWWB...........",
		"BWWWWB..........",
		"BWWWWWB.........",
		"BBBBBBB.........",
	},
	[CUR_MOVE] = {
		".......BB.......",
		"......BWWB......",
		".....BWWWWB.....",
		"...BBBBWWBBBB...",
		"..BWB..WW..BWB..",
		".BWWB..WW..BWWB.",
		"BWWWWBBWWBBWWWWB",
		"BWWWWWWWWWWWWWWB",
		"BWWWWWWWWWWWWWWB",
		"BWWWWBBWWBBWWWWB",
		".BWWB..WW..BWWB.",
		"..BWB..WW..BWB..",
		"...BBBBWWBBBB...",
		".....BWWWWB.....",
		"......BWWB......",
		".......BB.......",
	},
};

static u32 cursor_save[FB_SCALED(CUR_W) * FB_SCALED(CUR_H)];
static int cursor_sx = -1, cursor_sy = -1;
static int cursor_shape;		/* what is on screen now */
static int cursor_want;			/* what the pointer is over */

static void cursor_paint(int x, int y, int shape)
{
	int row, col;

	for (row = 0; row < CUR_H; row++) {
		for (col = 0; col < CUR_W; col++) {
			char c = cursor_art[shape][row][col];

			if (c == 'B')
				fb_pixel(x + col, y + row, RGB(0x10, 0x10, 0x12));
			else if (c == 'W')
				fb_pixel(x + col, y + row, C_WHITE);
		}
	}
}

/* Where the hotspot sits inside the bitmap. The arrow points from its
 * top-left corner; every other shape is centred on what it is pointing
 * at, so it has to be drawn offset by half its size. */
static void cursor_origin(int shape, int x, int y, int *ox, int *oy)
{
	if (shape == CUR_ARROW) {
		*ox = x;
		*oy = y;
	} else {
		*ox = x - CUR_W / 2;
		*oy = y - CUR_H / 2;
	}
}

static int cursor_now(void);

static void cursor_show(int x, int y)
{
	int ox, oy;

	cursor_shape = cursor_now();
	cursor_origin(cursor_shape == CUR_NONE ? CUR_ARROW : cursor_shape, x,
		      y, &ox, &oy);

	fb_clip_reset();
	fb_save_rect(ox, oy, CUR_W, CUR_H, cursor_save);
	cursor_sx = ox;
	cursor_sy = oy;
	if (cursor_shape != CUR_NONE)
		cursor_paint(ox, oy, cursor_shape);
}

static void cursor_hide(void)
{
	if (cursor_sx < 0)
		return;
	fb_restore_rect(cursor_sx, cursor_sy, CUR_W, CUR_H, cursor_save);
	cursor_sx = cursor_sy = -1;
}


/* ------------------------------------------------------------------ *
 * Windows
 * ------------------------------------------------------------------ */
static struct window wins[WIN_MAX];
static struct window *zorder[WIN_MAX];	/* back to front */
static int wcount;
static int desk;			/* the desktop that is shown */

/* There to be seen, if nothing is in front of it. */
static int in_sight(const struct window *w)
{
	return w->visible && !w->minimised && w->desk == desk;
}
static int dirty = 1;

static int hot_win = -1, hot_ctl;
static int rail_hot = -1;
static int sheet_open;
static int sheet_hot = -1;

enum { DRAG_NONE, DRAG_MOVE, DRAG_SIZE };
static int drag_mode;
static struct window *held;		/* pressed inside, and not let go yet */
static struct window *bare_win;	/* being dragged, without its shadow */
static struct window *drag_win;
static int drag_dx, drag_dy;

/* Which edges a resize is pulling. A corner is two of them at once,
 * which is why this is a mask rather than one of eight cases. */
enum { EDGE_L = 1, EDGE_R = 2, EDGE_T = 4, EDGE_B = 8 };
static int drag_edges;
static int drag_ox, drag_oy, drag_ow, drag_oh;	/* geometry at grab time */

/* Snapping. While a window is being dragged by its header, holding the
 * pointer against an edge of the screen offers to fill half of it --
 * or all of it, at the top. The offer is shown as a translucent
 * rectangle and taken when the button comes up. */
enum { SNAP_NONE, SNAP_LEFT, SNAP_RIGHT, SNAP_MAX };
static int snap_zone;

static u32 last_click_ms;
static int last_click_x, last_click_y;

/* Damage tracking.
 *
 * gui_invalidate() means "I do not know what changed", which is the
 * honest answer for anything structural -- a window opening, moving,
 * closing, a theme change -- and costs a full frame. gui_damage() is
 * the narrow path. Only gui_damage() may leave damage_full clear: a
 * bare dirty flag used to mean "repaint everything" right up until some
 * unrelated gui_damage() in the same frame quietly narrowed it to a
 * strip, which is how a focus change landing on the same tick as the
 * clock left the old window's edge on screen.
 */
#define DAMAGES 6
static struct rect damage[DAMAGES];
static int ndamage;
static int damage_full = 1;		/* nothing has been painted yet */

void gui_invalidate(void)
{
	dirty = 1;
	damage_full = 1;
}

static struct rect both(const struct rect *a, const struct rect *b)
{
	struct rect u;
	int x2 = a->x + a->w > b->x + b->w ? a->x + a->w : b->x + b->w;
	int y2 = a->y + a->h > b->y + b->h ? a->y + a->h : b->y + b->h;

	u.x = a->x < b->x ? a->x : b->x;
	u.y = a->y < b->y ? a->y : b->y;
	u.w = x2 - u.x;
	u.h = y2 - u.y;
	return u;
}

/* What repainting them as one costs over painting them apart. */
static int waste(const struct rect *a, const struct rect *b)
{
	struct rect u = both(a, b);

	return u.w * u.h - a->w * a->h - b->w * b->h;
}

/* Several places at once, because the clock and a line of text are at
 * opposite ends of the screen and what lies between is most of it. */
#define FROSTED 7
static void frosted(int i, struct rect *r);

void gui_damage(int x, int y, int w, int h)
{
	struct rect r, g;
	int i, best = 0;

	/* What is frosted is blurred from all of what is behind it, so it is
	 * painted again as a whole or not at all. Taking one in may reach
	 * another. */
	r.x = x; r.y = y; r.w = w; r.h = h;
	for (i = 0; i < FROSTED && (NEW_LOOK || LIQUID) && w > 0 && h > 0;
	     i++) {
		struct rect all;

		frosted(i, &g);
		if (!g.w || r.x >= g.x + g.w || g.x >= r.x + r.w ||
		    r.y >= g.y + g.h || g.y >= r.y + r.h)
			continue;
		all = both(&r, &g);
		if (all.w != r.w || all.h != r.h) {
			r = all;
			i = -1;
		}
	}
	x = r.x; y = r.y; w = r.w; h = r.h;

	if (x < 0)                 { w += x; x = 0; }
	if (y < 0)                 { h += y; y = 0; }
	if (x + w > fb_width())    w = fb_width() - x;
	if (y + h > fb_height())   h = fb_height() - y;
	if (w <= 0 || h <= 0)
		return;
	dirty = 1;
	if (damage_full)
		return;
	r.x = x; r.y = y; r.w = w; r.h = h;
again:
	for (i = 0; i < ndamage; i++)
		if (waste(&damage[i], &r) <= 2000) {
			r = both(&damage[i], &r);
			damage[i] = damage[--ndamage];
			goto again;
		}
	if (ndamage == DAMAGES) {
		for (i = 1; i < ndamage; i++)
			if (waste(&damage[i], &r) < waste(&damage[best], &r))
				best = i;
		r = both(&damage[best], &r);
		damage[best] = damage[--ndamage];
		goto again;
	}
	damage[ndamage++] = r;
}

/* A window and everything the chrome draws around it: the header above,
 * the grip below, and room for the shadow when one is enabled. */
void gui_damage_win(struct window *w)
{
	int pad = cfg(S_SHADOWS) && !(w && w == bare_win) ? 40 : 8;

	if (w && w->used && w->desk != desk)
		return;
	if (!w || !w->visible || w->minimised) {
		gui_invalidate();
		return;
	}
	gui_damage(w->x - pad, w->y - HEADER_H - pad,
		   w->w + pad * 2, w->h + HEADER_H + GRIP + pad * 2);
}

/* Only what the application itself draws. */
void gui_damage_body(struct window *w)
{
	if (w && in_sight(w))
		gui_damage(w->x, w->y, w->w, w->h);
}

void gui_repaint(struct window *w) { gui_damage_body(w); }

struct window *win_front(void)
{
	int i;

	for (i = wcount - 1; i >= 0; i--)
		if (in_sight(zorder[i]))
			return zorder[i];
	return NULL;
}

/* The one that has all of the screen, if that is how things are. */
static struct window *filling(void)
{
	struct window *w = win_front();

	return w && w->full && !start_is_open() && !quick_is_open() &&
	       !sheet_open ? w : NULL;
}

/* A game on all of the screen has no use for the pointer. */
static int cursor_now(void)
{
	struct window *w = filling();

	if (lock_on())
		return CUR_ARROW;
	return w && w->press ? CUR_NONE : cursor_want;
}

static void frame_of(struct window *w, int *fx, int *fy, int *fw, int *fh)
{
	*fx = w->x;
	*fy = w->y - HEADER_H;
	*fw = w->w;
	*fh = w->h + HEADER_H;
}

/* The rectangle a maximised window fills. */
static void work_area(int *x, int *y, int *w, int *h)
{
	int pad = SCREEN_PAD;

	*x = DESK_X + pad;
	*y = pad + HEADER_H;
	*w = DESK_W - pad * 2;
	*h = DESK_H - pad * 2 - HEADER_H;
}

static void win_clamp(struct window *w)
{
	int minx = DESK_X + 8;
	int maxx = DESK_X + DESK_W - 8;

	if (w->full) {
		w->x = w->y = 0;
		w->w = fb_width();
		w->h = fb_height();
		return;
	}
	if (w->w < w->min_w) w->w = w->min_w;
	if (w->h < w->min_h) w->h = w->min_h;
	if (w->w > DESK_W - 16) w->w = DESK_W - 16;
	if (w->h > DESK_H - HEADER_H - 16)
		w->h = DESK_H - HEADER_H - 16;

	if (w->y < HEADER_H + 6)
		w->y = HEADER_H + 6;
	if (w->y > fb_height() - 40)
		w->y = fb_height() - 40;
	if (NEW_LOOK && w->y > DESK_H - 2)	/* not under the dock */
		w->y = DESK_H - 2;
	if (w->x + w->w < minx + 80)
		w->x = minx + 80 - w->w;
	if (w->x > maxx - 80)
		w->x = maxx - 80;
}

struct window *win_open(const char *title, int x, int y, int w, int h)
{
	static int cascade;
	struct window *p = NULL;
	int i, ax, ay, aw, ah;

	for (i = 0; i < WIN_MAX; i++) {
		if (!wins[i].used) {
			p = &wins[i];
			break;
		}
	}
	if (!p)
		return NULL;

	memset(p, 0, sizeof(*p));
	p->used = p->visible = 1;
	p->desk = desk;
	strzcpy(p->title, title, sizeof(p->title));

	work_area(&ax, &ay, &aw, &ah);

	/* The application's request is a hint; the configured size class
	 * scales it so one preference covers every window. */
	if (w <= 0) w = 520;
	if (h <= 0) h = 380;
	switch (cfg(S_DEF_WIDTH)) {
	case 0: w = w * 4 / 5; h = h * 4 / 5; break;	/* small  */
	case 2: w = w * 5 / 4; h = h * 5 / 4; break;	/* large  */
	default: break;					/* medium */
	}
	p->w = w;
	p->h = h;
	p->min_w = WIN_MIN_W;
	p->min_h = WIN_MIN_H;

	if (cfg(S_OPEN_SIDE) == 1 || x < 0) {		/* centre */
		p->x = ax + (aw - p->w) / 2;
		p->y = ay + (ah - p->h) / 2;
	} else {					/* cascade */
		p->x = ax + 24 + cascade * 3 / 2;
		p->y = ay + 18 + cascade;
		cascade = (cascade + 34) % 170;
		/* on a small screen, all of it in view before the steps */
		if (p->x + p->w > ax + aw)
			p->x = p->w < aw ? ax + aw - p->w : ax;
		if (p->y + p->h > ay + ah)
			p->y = p->h < ah ? ay + ah - p->h : ay;
	}
	win_clamp(p);

	zorder[wcount++] = p;
	gui_invalidate();
	return p;
}

void win_close(struct window *w)
{
	int i, j;

	if (!w || !w->used)
		return;
	files_forget(w);
	if (w->closed)
		w->closed(w);
	if (w->data)
		kfree(w->data);

	for (i = 0; i < wcount; i++) {
		if (zorder[i] == w) {
			for (j = i; j < wcount - 1; j++)
				zorder[j] = zorder[j + 1];
			wcount--;
			break;
		}
	}
	memset(w, 0, sizeof(*w));
	hot_win = -1;
	gui_invalidate();
}

/* What every close control and shortcut calls. win_close() is for when
 * the decision has already been made. */
void win_request_close(struct window *w)
{
	if (w && (!w->can_close || w->can_close(w)))
		win_close(w);
}

void win_focus(struct window *w)
{
	int i, j;

	if (!w)
		return;
	w->minimised = 0;
	gui_desk_go(w->desk);

	if (cfg(S_SOLO)) {		/* minimise everything else */
		for (j = 0; j < wcount; j++)
			if (zorder[j] != w && zorder[j]->desk == desk)
				zorder[j]->minimised = 1;
		gui_invalidate();
	}

	if (wcount && zorder[wcount - 1] == w) {
		gui_invalidate();
		return;
	}
	for (i = 0; i < wcount; i++) {
		if (zorder[i] != w)
			continue;
		for (j = i; j < wcount - 1; j++)
			zorder[j] = zorder[j + 1];
		zorder[wcount - 1] = w;
		gui_invalidate();
		return;
	}
}

static void win_fill(struct window *w, int on)
{
	if (w->full == on)
		return;
	w->full = on;
	if (on) {
		w->was_x = w->x; w->was_y = w->y;
		w->was_w = w->w; w->was_h = w->h;
		gui_notice(w->title, "Alt and Enter leaves full screen.", 0);
	} else {
		w->x = w->was_x; w->y = w->was_y;
		w->w = w->was_w; w->h = w->was_h;
	}
	win_clamp(w);
	gui_invalidate();
}

static void win_maximise(struct window *w)
{
	int ax, ay, aw, ah;

	win_fill(w, 0);
	w->snapped = 0;
	if (!w->maximised) {
		w->rx = w->x; w->ry = w->y;
		w->rw = w->w; w->rh = w->h;
		work_area(&ax, &ay, &aw, &ah);
		w->x = ax; w->y = ay;
		w->w = aw; w->h = ah;
		w->maximised = 1;
	} else {
		w->x = w->rx; w->y = w->ry;
		w->w = w->rw; w->h = w->rh;
		w->maximised = 0;
	}
	win_clamp(w);
	gui_invalidate();
}

/* The shape a given edge mask calls for. */
static int cursor_for_edges(int e)
{
	if ((e & (EDGE_L | EDGE_T)) == (EDGE_L | EDGE_T) ||
	    (e & (EDGE_R | EDGE_B)) == (EDGE_R | EDGE_B))
		return CUR_SIZE_NWSE;
	if ((e & (EDGE_R | EDGE_T)) == (EDGE_R | EDGE_T) ||
	    (e & (EDGE_L | EDGE_B)) == (EDGE_L | EDGE_B))
		return CUR_SIZE_NESW;
	if (e & (EDGE_L | EDGE_R))
		return CUR_SIZE_H;
	if (e & (EDGE_T | EDGE_B))
		return CUR_SIZE_V;
	return CUR_ARROW;
}

/* Where a snapped window ends up. */
static void snap_rect(int zone, int *x, int *y, int *w, int *h)
{
	int ax, ay, aw, ah;

	work_area(&ax, &ay, &aw, &ah);
	switch (zone) {
	case SNAP_LEFT:
		*x = ax; *y = ay; *w = aw / 2; *h = ah;
		break;
	case SNAP_RIGHT:
		*x = ax + aw - aw / 2; *y = ay; *w = aw / 2; *h = ah;
		break;
	default:				/* SNAP_MAX */
		*x = ax; *y = ay; *w = aw; *h = ah;
		break;
	}
}

/* Which snap the pointer is currently offering, if any. */
static int snap_at(int mx, int my)
{
	int margin = 8;

	if (my <= margin)
		return SNAP_MAX;
	if (mx <= DESK_X + margin)
		return SNAP_LEFT;
	if (mx >= DESK_X + DESK_W - margin)
		return SNAP_RIGHT;
	return SNAP_NONE;
}

struct window *win_named(const char *title)
{
	struct window *w = NULL;
	int i;

	for (i = 0; i < wcount; i++)
		if (zorder[i]->used && strcmp(zorder[i]->title, title) == 0) {
			if (zorder[i]->desk == desk)
				return zorder[i];
			if (!w)
				w = zorder[i];
		}
	return w;
}

struct window *win_with(int app, const char *path)
{
	int i;

	for (i = 0; path[0] && i < wcount; i++)
		if (zorder[i]->app == app && !strcmp(zorder[i]->path, path))
			return zorder[i];
	return NULL;
}

void win_holds(struct window *w, const char *path)
{
	strzcpy(w->path, path, sizeof(w->path));
	strzcpy(w->title, fs_base(path), sizeof(w->title));
	gui_damage_win(w);
}

int first_run;

static void file_moved(const char *from, const char *to)
{
	int i;

	for (i = 0; i < wcount; i++)
		if (zorder[i]->path[0] && fs_follow(zorder[i]->path, from, to))
			win_holds(zorder[i], zorder[i]->path);
	preview_moved(from, to);
}

struct window *gui_window(int i)
{
	return i >= 0 && i < wcount ? zorder[i] : NULL;
}

void gui_keep_on_screen(struct window *w)
{
	int ax, ay, aw, ah;

	work_area(&ax, &ay, &aw, &ah);
	if (w->x + w->w > ax + aw)
		w->x = ax + aw - w->w;
	if (w->y + w->h > ay + ah)
		w->y = ay + ah - w->h;
	if (w->x < ax)
		w->x = ax;
	win_clamp(w);
}

/* ------------------------------------------------------------------ *
 * Shared widgets
 * ------------------------------------------------------------------ */
int ui_hit(int px, int py, int x, int y, int w, int h)
{
	return px >= x && px < x + w && py >= y && py < y + h;
}

void ui_text(int x, int y, const char *s, int font, u32 color)
{
	fb_text_f(x, y, s, font, color);
}

void ui_label(int x, int y, const char *s, int bold)
{
	fb_text_f(x, y, s, bold ? FONT_UI_BOLD : FONT_UI, C_TEXT);
}

/* One line, in the width there is: cut short with an ellipsis rather
 * than run under whatever comes next. */
void ui_text_fit(int x, int y, int w, const char *s, int font, u32 color)
{
	char buf[128];
	int n, dots = fb_text_wf("...", font), used = 0;

	if (fb_text_wf(s, font) <= w) {
		fb_text_f(x, y, s, font, color);
		return;
	}
	for (n = 0; s[n] && n < (int)sizeof(buf) - 4; n++) {
		used += fb_char_wf(s[n], font);
		if (used + dots > w)
			break;
		buf[n] = s[n];
	}
	while (n > 0 && buf[n - 1] == ' ')
		n--;
	if (!n)
		return;
	strcpy(buf + n, "...");
	fb_text_f(x, y, buf, font, color);
}

void ui_hairline(int x, int y, int w)
{
	fb_fill(x, y, w, 1, C_SEP);
}

void ui_eyebrow(int x, int y, const char *s, u32 color)
{
	int cx = x;

	while (*s) {
		char one[2] = { *s >= 'a' && *s <= 'z'
				? (char)(*s - 'a' + 'A') : *s, 0 };

		fb_text_f(cx, y, one, FONT_UI_BOLD, color);
		cx += fb_text_wf(one, FONT_UI_BOLD) + 2;
		s++;
	}
}

int ui_eyebrow_w(const char *s)
{
	int w = 0;

	while (*s) {
		char one[2] = { *s >= 'a' && *s <= 'z'
				? (char)(*s - 'a' + 'A') : *s, 0 };

		w += fb_text_wf(one, FONT_UI_BOLD) + 2;
		s++;
	}
	return w;
}

void ui_card(int x, int y, int w, int h)
{
	if (NEW_LOOK) {
		fb_round_rect_aa(x, y, w, h, 14, C_FIELD, 255);
		return;
	}
	fb_round_rect_aa(x, y, w, h, 8, C_FIELD, 255);
	fb_round_frame_aa(x, y, w, h, 8, C_SEP, 255, 1);
}

void ui_sunken(int x, int y, int w, int h)
{
	int r = NEW_LOOK ? 10 : 6;

	fb_round_rect_aa(x, y, w, h, r, C_FIELD, 255);
	fb_round_frame_aa(x, y, w, h, r, C_SEP, 255, 1);
}

/* The tag on what works, and is not finished. */
int ui_beta(int x, int y)
{
	int w = fb_text_wf("Beta", FONT_UI_BOLD) + 14;

	fb_round_rect_aa(x, y, w, 20, 10, C_FILL, 255);
	fb_text_f(x + 7, y + (20 - fb_font_line(FONT_UI_BOLD)) / 2, "Beta",
		  FONT_UI_BOLD, C_WHITE);
	return w;
}

static int is_beta(const char *name) { return !strcmp(name, "Browser"); }

void ui_shadow_frame(int x, int y, int w, int h)
{
	if (cfg(S_SHADOWS))
		fb_shadow(x, y, w, h, WIN_RADIUS, 22, 8);
}

/* ------------------------------------------------------------------ *
 * Buttons of glass
 *
 * They are clear. On a plain window there is little to bend, so what makes
 * one a button is its shadow, its rim and the line inside that. One that
 * matters has the accent in it, the most where the glass is thickest.
 * ------------------------------------------------------------------ */
#define DARK_THEME (cfg(S_THEME) == 1)

int ui_glass(int x, int y, int w, int h, int style, int pressed, int enabled)
{
	struct glass g = { C_WHITE, 0, 0, 255, DARK_THEME ? 70 : 40 };
	int r = h < w ? h / 2 : w / 2;

	if (!LIQUID || cpu_light())
		return 0;
	if (style == BTN_PRIMARY && enabled) {
		g.tint = C_FILL;
		g.dye = pressed ? 120 : 64;
		g.edge = 190;
		g.shade = 10;
	} else if (style == BTN_QUIET) {	/* the knob of a switch */
		g.dye = 70;
	} else if (pressed) {
		g.tint = C_TEXT;
		g.dye = 36;
		g.edge = 24;
		g.shade = 90;
	}
	if (!enabled) {
		g.shine = 120;
		g.shade = 24;
	} else if (!pressed) {
		fb_shadow(x, y, w, h, r, h > 40 ? 8 : 5, 2);
	}
	return fb_glass(x, y, w, h, r, &g);
}

/* A mark with a gap in it needs the colour of what it is drawn on. */
u32 ui_glass_middle(u32 ground)
{
	return LIQUID && !cpu_light() ? ground : C_CHIP;
}

u32 ui_primary_ink(void)
{
	return LIQUID && !cpu_light() ? C_TEXT : C_WHITE;
}

/* What is under a clear dock can be anything. White or black, whichever
 * shows there, and over words or an edge a little of the other round it. */
u32 glass_ink(int x, int y, int w, int h, u32 usual, u32 *round)
{
	const u32 dark = RGB(0x12, 0x10, 0x14);
	int busy, bright;
	u32 ink;

	*round = 0;
	if (!LIQUID || cpu_light())
		return usual;
	bright = fb_bright(x, y, w, h, &busy);
	ink = bright > 128 ? dark : C_WHITE;
	if (busy > 9)
		*round = ink == dark ? C_WHITE : dark;
	return ink;
}

void glass_words(int x, int y, const char *s, int font, u32 ink, u32 round)
{
	int dx, dy;

	for (dy = -1; dy <= 1 && round; dy++)
		for (dx = -1; dx <= 1; dx++)
			if (dx || dy)
				fb_text_f(x + dx, y + dy, s, font, round);
	fb_text_f(x, y, s, font, ink);
}

void ui_button(int x, int y, int w, int h, const char *label,
	       int pressed, int enabled, int style)
{
	u32 bg, fg;
	int tw = fb_text_wf(label, FONT_UI);
	int r = !NEW_LOOK ? 7 : h < w ? h / 2 : w / 2;

	if (style == BTN_PRIMARY) {
		bg = pressed ? C_FILL_D : C_FILL;
		fg = ui_primary_ink();
	} else if (style == BTN_QUIET) {
		bg = pressed ? C_CHIP : C_WIN;
		fg = C_TEXT_2;
	} else {
		bg = pressed ? C_SEP : C_CHIP;
		fg = C_TEXT;
	}
	if (!enabled) {			/* visibly not on offer */
		bg = C_CHIP;
		fg = C_OFF;
	}

	if (style != BTN_QUIET || pressed) {
		if (ui_glass(x, y, w, h, style, pressed, enabled))
			style = BTN_QUIET;	/* it has an edge */
		else
			fb_round_rect_aa(x, y, w, h, r, bg, 255);
	}
	if (style == BTN_NORMAL && !NEW_LOOK)
		fb_round_frame_aa(x, y, w, h, r, C_SEP, 255, 1);

	fb_text_f(x + (w - tw) / 2, y + (h - fb_font_line(FONT_UI)) / 2,
		  label, FONT_UI, fg);
}

/* A button with a chevron on it, pointing left (-1) or right (1). */
void ui_arrow(int x, int y, int w, int h, int dir)
{
	int cx = x + w / 2, cy = y + h / 2;

	ui_button(x, y, w, h, "", 0, 1, BTN_NORMAL);
	fb_line(cx - 2 * dir, cy - 5, cx + 3 * dir, cy, 2, C_TEXT, 255);
	fb_line(cx + 3 * dir, cy, cx - 2 * dir, cy + 5, 2, C_TEXT, 255);
}

const char *ui_month(int m)
{
	static const char *const names[12] = {
		"January", "February", "March", "April", "May", "June",
		"July", "August", "September", "October", "November",
		"December"
	};

	return names[m >= 1 && m <= 12 ? m - 1 : 0];
}

/* "Wednesday 23 December" */
void ui_date(char *buf, int n, const struct rtc_time *t)
{
	static const char *const days[7] = {
		"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday",
		"Friday", "Saturday"
	};
	static const u8 shift[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
	int m = t->month >= 1 && t->month <= 12 ? t->month : 1;
	int y = t->year - (m < 3);

	snprintf(buf, (size_t)n, "%s %d %s",
		 days[(y + y / 4 - y / 100 + y / 400 + shift[m - 1] + t->day)
		      % 7],
		 t->day, ui_month(m));
}

void ui_scrollbar(int x, int y, int h, int pos, int range, int page)
{
	int thumb_h, thumb_y;

	if (range <= page)
		return;			/* it all fits: nothing to say */

	thumb_h = h * page / range;
	if (thumb_h < 24)
		thumb_h = 24;
	thumb_y = y + (h - thumb_h) * pos / (range - page);
	fb_round_rect_aa(x + 3, thumb_y, 5, thumb_h, 2, C_TEXT_3, 150);
}

/* ------------------------------------------------------------------ *
 * Application registry
 *
 * Packages turn applications on; the rail lists whatever is registered,
 * so installing or removing a package changes the rail immediately.
 * ------------------------------------------------------------------ */
static u8 app_on[APP_COUNT];

static const char *const app_names[APP_COUNT] = {
	"", "Notepad", "Puzzle", "Clock", "Paint", "Monitor",
	"Calendar", "Sheet", "Snake", "Tones"
};

void apps_register(int a)
{
	if (a > APP_NONE && a < APP_COUNT) {
		app_on[a] = 1;
		gui_invalidate();
	}
}

void apps_unregister(int a)
{
	if (a > APP_NONE && a < APP_COUNT) {
		app_on[a] = 0;
		gui_invalidate();
	}
}

int apps_available(int a)
{
	return a >= APP_COUNT || (a > APP_NONE && app_on[a]);
}

const char *apps_title(int a)
{
	return store_by_app(a) >= 0 ? store_apps[store_by_app(a)].title :
	       a > APP_NONE ? app_names[a] : "";
}

void apps_launch(int a)
{
	switch (a) {
	case APP_NOTEPAD: app_notepad(NULL); break;
	case APP_PUZZLE:  app_puzzle();      break;
	case APP_CLOCK:   app_clock();       break;
	case APP_PAINT:   app_paint(NULL);   break;
	case APP_MONITOR: app_monitor();     break;
	case APP_SNAKE:   app_snake();       break;
	case APP_TONES:   app_tones();       break;
	case APP_SHEET:   app_sheet(NULL);   break;
	case APP_CALENDAR: app_calendar();   break;
	default:
		if (a >= APP_COUNT)
			store_open(store_by_app(a));
		break;
	}
}

/* ------------------------------------------------------------------ *
 * The rail
 * ------------------------------------------------------------------ */
struct launcher {
	const char *name;		/* label shown on hover         */
	const char *match;		/* panel title it owns, or NULL
					 * for apps that allow several  */
	int  app;			/* APP_NONE => always present   */
	void (*open)(void);
	int  mark;			/* which glyph rail_mark draws  */
	int  group;			/* a rule is drawn between them */
	int  y;				/* set at layout                */
	int  x;				/* the same, on the dock        */
};

static void lx_term(void)  { app_terminal(); }
static void lx_files(void) { app_files(); }
static void lx_tasks(void) { app_tasks(); }
static void lx_pkg(void)   { app_store(); }
static void lx_calc(void)  { app_calc(); }
static void lx_note(void)  { app_notepad(NULL); }
static void lx_puzz(void)  { app_puzzle(); }
static void lx_clock(void) { app_clock(); }
static void lx_paint(void) { app_paint(NULL); }
static void lx_mon(void)   { app_monitor(); }
static void lx_about(void) { app_about(); }
static void lx_set(void)   { app_settings(); }
static void lx_disks(void) { app_disks(); }
static void lx_sect(void)  { app_sectors(); }
static void lx_cal(void)   { app_calendar(); }
static void lx_sheet(void) { app_sheet(NULL); }
static void lx_snake(void) { app_snake(); }
static void lx_tones(void) { app_tones(); }
static void lx_web(void)   { app_browser(NULL); }
static void lx_prev(void)  { app_preview(NULL); }

/* `match` is the title of the panel the launcher owns. The label and the
 * panel title are not always the same word, and matching on the label
 * silently opened a second copy every time. */
#define RAIL_MAX (20 + STORE_MAX)
static struct launcher rail[RAIL_MAX] = {
	/* what you work in */
	{ "Terminal",   "Terminal",            APP_NONE,    lx_term,   0, 0, 0, 0 },
	{ "Files",      "Files",               APP_NONE,    lx_files,  1, 0, 0, 0 },
	{ "Browser",    "Browser",             APP_NONE,    lx_web,   17, 0, 0, 0 },
	{ "Notepad",    NULL,                  APP_NOTEPAD, lx_note,   4, 0, 0, 0 },
	{ "Calculator", "Calculator",          APP_NONE,    lx_calc,   3, 0, 0, 0 },
	{ "Sheet",      NULL,                  APP_SHEET,   lx_sheet,  9, 0, 0, 0 },
	{ "Tasks",      "Tasks",               APP_NONE,    lx_tasks, 18, 0, 0, 0 },
	{ "Calendar",   "Calendar",            APP_CALENDAR, lx_cal,  10, 0, 0, 0 },
	{ "Clock",      "Clock",               APP_CLOCK,   lx_clock,  6, 0, 0, 0 },
	{ "Preview",    "Preview",             APP_NONE,    lx_prev,  19, 0, 0, 0 },
	/* what you play with */
	{ "Paint",      NULL,                  APP_PAINT,   lx_paint,  7, 1, 0, 0 },
	{ "Tones",      "Tones",               APP_TONES,   lx_tones, 12, 1, 0, 0 },
	{ "Puzzle",     "Puzzle",              APP_PUZZLE,  lx_puzz,   5, 1, 0, 0 },
	{ "Snake",      "Snake",               APP_SNAKE,   lx_snake, 11, 1, 0, 0 },
	/* the machine itself */
	{ "App Store",  "App Store",           APP_NONE,    lx_pkg,    2, 2, 0, 0 },
	{ "Monitor",    "Monitor",             APP_MONITOR, lx_mon,    8, 2, 0, 0 },
	{ "Disks",      "Disks",               APP_NONE,    lx_disks, 13, 2, 0, 0 },
	{ "Sectors",    "Disk Sectors",        APP_NONE,    lx_sect,  14, 2, 0, 0 },
	{ "Settings",   "Settings",            APP_NONE,    lx_set,   16, 2, 0, 0 },
	{ "About",      "About This Computer", APP_NONE,    lx_about, 15, 2, 0, 0 },
};
static int nrail;
#define NRAIL nrail

static void rail_count(void)
{
	while (!nrail || (nrail < RAIL_MAX && rail[nrail].name))
		nrail++;
}

/* Applications from the store join the end of their group and leave again. */
void rail_add(int app, const char *name, int group)
{
	int i, at;

	rail_count();
	if (nrail >= RAIL_MAX)
		return;
	for (at = 0; at < nrail && rail[at].group <= group; at++)
		;
	for (i = nrail++; i > at; i--)
		rail[i] = rail[i - 1];
	memset(&rail[at], 0, sizeof(rail[at]));
	rail[at].name = name;
	rail[at].app = app;
	rail[at].group = group;
	rail_hot = -1;			/* they are not where they were */
	gui_invalidate();
}

void rail_drop(int app)
{
	int i, k;

	for (i = 0; i < nrail; i++)
		if (rail[i].app == app) {
			for (k = i; k < nrail - 1; k++)
				rail[k] = rail[k + 1];
			memset(&rail[--nrail], 0, sizeof(rail[0]));
			break;
		}
	rail_hot = -1;
	gui_invalidate();
}

/* Tile height is computed, not fixed: every installed application has to
 * reach the rail without it scrolling or running off the bottom, so the
 * tiles close up as more are installed. */
static int tile_size = 44;

#define RAIL_TILE tile_size
#define RAIL_TOP  64
#define RAIL_FOOT 116			/* system tile plus the clock */
#define RAIL_RULE 13			/* room for the rule between groups */

static int rail_visible(int i)
{
	return rail[i].app == APP_NONE || apps_available(rail[i].app);
}

/* On a screen too short for all of them, the rail leaves out the two that
 * the system menu has as well. Search and the menu still open those. */
static int rail_short;

/* What the dock keeps, by name and with commas between: an application from
 * the store may not be here yet when this is read. Anything else is on the
 * dock for as long as it is open. */
#define DOCK_USUAL "Terminal,Files,Browser,Notepad,Calendar,Preview,Paint," \
		   "App Store,Settings"
static char dock_names[400] = DOCK_USUAL;
static int dock_n;			/* how many are on it now */

static char *dock_find(const char *name)
{
	int l = (int)strlen(name);
	char *p = dock_names;

	while (*p) {
		if (!strncmp(p, name, (size_t)l) && (!p[l] || p[l] == ','))
			return p;
		while (*p && *p != ',')
			p++;
		if (*p)
			p++;
	}
	return NULL;
}

int dock_keeps(int i)
{
	return dock_find(rail[i].name) != NULL;
}

void dock_keep(int i, int on)
{
	const char *name = rail[i].name;
	char *p = dock_find(name);
	int l = (int)strlen(name), n = (int)strlen(dock_names);

	if (on && !p && (n + l + 2 >= (int)sizeof(dock_names) ||
			 (dock_n + 1) * 26 > fb_width() - 420)) {
		gui_notice("The dock is full", "Take something off it first.",
			   0);
		return;
	}
	if (on && !p) {
		if (n)
			dock_names[n++] = ',';
		strcpy(dock_names + n, name);
	} else if (!on && p) {
		char *next = p + l + (p[l] == ',');

		memmove(p, next, strlen(next) + 1);
		n = (int)strlen(dock_names);
		if (n && dock_names[n - 1] == ',')
			dock_names[n - 1] = '\0';
	}
	cfg_write_file();
	gui_invalidate();
}

/* For settings.conf. "none" is a dock with only what is open. */
const char *dock_text(void)
{
	return dock_names[0] ? dock_names : "none";
}

void dock_from(const char *text)
{
	if (!text)
		text = DOCK_USUAL;
	strzcpy(dock_names, strcmp(text, "none") ? text : "",
		sizeof(dock_names));
}

static struct window *rail_window(int i);

static int rail_shown(int i)
{
	if (NEW_LOOK)
		return rail_visible(i) && (dock_keeps(i) || rail_window(i));
	if (rail[i].app >= APP_COUNT && store_have() > 10)	/* no room */
		return rail_visible(i) && (dock_keeps(i) || rail_window(i));
	return rail_visible(i) &&
	       !(rail_short && (rail[i].open == lx_pkg ||
				rail[i].open == lx_about));
}

struct window *app_window(int app)
{
	int k;

	struct window *w = NULL;

	for (k = wcount - 1; k >= 0; k--)
		if (zorder[k]->app == app) {
			if (zorder[k]->desk == desk)
				return zorder[k];
			if (!w)			/* better than none */
				w = zorder[k];
		}
	return w;
}

/* The front window belonging to a tile. Notepad and Sheet name theirs
 * after the file, so those are found by which application opened them. */
static struct window *rail_window(int i)
{
	if (rail[i].match)
		return win_named(rail[i].match);
	return app_window(rail[i].app);
}

/* For Search: what is on the rail, by number. NULL for one that is not. */
int rail_entries(void) { return NRAIL; }
int rail_group(int i)  { return rail[i].group; }

const char *rail_entry(int i)
{
	return rail_visible(i) ? rail[i].name : NULL;
}

static int running;			/* the desktop, not the text shell */
static void rail_layout(void);
static void tile_box(int i, int *x, int *y, int *w, int *h);

/* Put the display scale the settings ask for into effect.
 *
 * The screen just became a different size as far as every layout is
 * concerned, so anything measured against the old one is measured again.
 * Called at boot too, before there is a desktop for it to disturb. */
void gui_apply_scale(void)
{
	static const int pct[] = { 0, 100, 150, 200 };
	if (!fb_ready() || !fb_set_scale(pct[cfg(S_SCALE)]))
		return;
	mouse_bounds(fb_width(), fb_height());
	cursor_sx = cursor_sy = -1;	/* the whole screen is repainted */
	fb_bounds_reset();

	gui_refit();
}

/* For the page this may be running in: the size of the screen, and where to
 * click for a Terminal, if there is anywhere. Said again when it moves, which
 * it does as applications open. */
static void say_layout(void)
{
	static char said[64];
	int x, y, w, h;
	char b[64];

	if (!limited() || !running)
		return;
	tile_box(0, &x, &y, &w, &h);
	if (rail_shown(0))
		snprintf(b, sizeof(b), "[orvix] layout %d %d %d %d\n",
			 fb_width(), fb_height(), x + w / 2, y + h / 2);
	else
		snprintf(b, sizeof(b), "[orvix] layout %d %d\n", fb_width(),
			 fb_height());
	if (!strcmp(b, said))
		return;
	strzcpy(said, b, sizeof(said));
	serial_puts(b);
}

void gui_refit(void)
{
	int i, x, y, w, h;

	if (!running)
		return;
	start_hide();
	quick_hide();
	sheet_open = 0;
	rail_layout();
	work_area(&x, &y, &w, &h);
	for (i = 0; i < wcount; i++) {
		struct window *p = zorder[i];

		if (p->full) {
			;			/* win_clamp knows */
		} else if (p->maximised) {
			p->x = x; p->y = y; p->w = w; p->h = h;
		} else if (p->x < DESK_X + 8) {	/* the rail came back */
			p->x = DESK_X + 8;
		}
		win_clamp(p);
	}
	say_layout();
	gui_invalidate();
}

/* The dock: the mark and the applications. The clock and the rest of what
 * there is to know are to either side of it (pills.c). */
#define DOCK_LEAD 60
#define DOCK_TAIL 8

static int dock_x, dock_w;
static u8  dock_order[RAIL_MAX];	/* left to right */
static int dock_kept;

static void dock_layout(void)
{
	int i, avail, step = 52, x, rule;

	/* What it keeps, and after a rule what is open besides. */
	dock_n = 0;
	for (i = 0; i < NRAIL; i++)
		if (rail_shown(i) && dock_keeps(i))
			dock_order[dock_n++] = (u8)i;
	dock_kept = dock_n;
	for (i = 0; i < NRAIL; i++)
		if (rail_shown(i) && !dock_keeps(i))
			dock_order[dock_n++] = (u8)i;
	rule = dock_kept && dock_kept < dock_n ? RAIL_RULE : 0;

	/* It stays in the middle, whichever of the two needs more room. */
	avail = DOCK_LEAD + dock_n * step + rule + DOCK_TAIL;
	avail = fb_width() - (RAIL_PAD * 2 + pills_side(avail)) * 2 -
		DOCK_LEAD - DOCK_TAIL - rule;
	if (dock_n > 0 && avail / dock_n < step)
		step = avail / dock_n;
	if (step < 22)
		step = 22;
	tile_size = step - (step > 40 ? 8 : 4);
	dock_w = DOCK_LEAD + dock_n * step + rule + DOCK_TAIL;
	dock_x = (fb_width() - dock_w) / 2;

	x = dock_x + DOCK_LEAD + (step - tile_size) / 2;
	for (i = 0; i < dock_n; i++) {
		if (i == dock_kept)
			x += rule;
		rail[dock_order[i]].x = x;
		rail[dock_order[i]].y = DOCK_Y + (DOCK_H - tile_size) / 2;
		x += step;
	}
}

static void rail_layout(void)
{
	int i, n, rules, last, avail, step = 48, y;

	if (NEW_LOOK) {
		dock_layout();
		say_layout();
		return;
	}

	for (rail_short = 0; ; rail_short = 1) {
		n = rules = 0;
		last = -1;
		for (i = 0; i < NRAIL; i++) {
			if (!rail_shown(i))
				continue;
			if (last >= 0 && rail[i].group != last)
				rules++;
			last = rail[i].group;
			n++;
		}
		avail = RAIL_H - RAIL_TOP - RAIL_FOOT - rules * RAIL_RULE;
		if (rail_short || n == 0 || avail / n >= 24)
			break;
	}
	if (n > 0 && avail / n < step)
		step = avail / n;
	if (step < 20)
		step = 20;
	tile_size = step < 24 ? 20 : step - 4;

	y = RAIL_Y + RAIL_TOP;
	last = -1;
	for (i = 0; i < NRAIL; i++) {
		if (!rail_shown(i))
			continue;
		if (last >= 0 && rail[i].group != last)
			y += RAIL_RULE;
		last = rail[i].group;
		rail[i].y = y;
		y += step;
	}
}

/* ------------------------------------------------------------------ *
 * Boot animation
 *
 * The Orvix mark is three strokes with the accent on the top one. Once,
 * at startup, the accent walks down it -- top, middle, bottom -- and
 * returns to rest.
 *
 * This is a liveness indicator, not decoration. Every step is driven
 * from the main loop in gui_run(), so a stall anywhere in that loop --
 * a USB poll that never returns, a driver spinning on a device that is
 * not answering -- stops the mark exactly where it happened.
 * ------------------------------------------------------------------ */
#define LOGO_STEPS   4			/* top, middle, bottom, rest */
#define LOGO_STEP_MS 260

static int logo_step;			/* 0..3; 3 is back at rest */
static int logo_running = 1;
static u32 logo_next;

/* The strokes, top to bottom. The middle one is shorter: that offset is
 * the mark, so the animation must not change the widths. */
static const int logo_y[3] = { 0, 8, 16 };
static const int logo_w[3] = { 28, 16, 28 };

/* A stroke of the mark, where it is on the dock. */
void dock_stroke(int k, struct rect *r)
{
	r->x = dock_x + 32 - logo_w[k] / 2;
	r->y = DOCK_Y + DOCK_H / 2 - 10 + logo_y[k];
	r->w = logo_w[k];
	r->h = 4;
}

static void draw_logo(int rx, int rw, int top)
{
	u32 round, dim = glass_ink(rx + rw / 2 - 16, top - 4, 32, 26,
				   RGB(0x6e, 0x6e, 0x7a), &round);
	int lit = (logo_step >= 3) ? 0 : logo_step;
	int k;

	for (k = 0; k < 3; k++)
		fb_fill(rx + rw / 2 - logo_w[k] / 2, top + logo_y[k],
			logo_w[k], 3, k == lit ? C_ACCENT : dim);
}

/* One step of the animation, if it is time. Returns 1 when the mark
 * changed and the caller should repaint it. */
static int logo_tick(void)
{
	if (!logo_running)
		return 0;
	if (cpu_light()) {		/* at rest from the start */
		logo_step = LOGO_STEPS - 1;
		logo_running = 0;
		return 0;
	}
	if ((s32)(timer_ms() - logo_next) < 0)
		return 0;

	logo_step++;
	if (logo_step >= LOGO_STEPS - 1)
		logo_running = 0;	/* settled; never runs again */
	else
		logo_next = timer_ms() + LOGO_STEP_MS;
	return 1;
}

/* One flat mark per application. Line art, no tile, no gloss.
 *
 * `i` is the launcher's `mark`, not its position in the table: these
 * used to be the same number, so inserting a tile in the middle of the
 * rail silently handed every icon below it to the wrong application. */
static void rail_mark(int i, int cx, int cy, u32 ink)
{
	switch (i) {
	case 0:					/* Terminal: a prompt */
		fb_line(cx - 7, cy - 6, cx - 1, cy, 2, ink, 255);
		fb_line(cx - 1, cy, cx - 7, cy + 6, 2, ink, 255);
		fb_fill(cx + 2, cy + 5, 7, 2, ink);
		break;
	case 1:					/* Files: a folder */
		/* A folder is recognised at this size by the step in its
		 * top edge and by nothing else, so the tab is drawn as a
		 * continuous outline into the body rather than as two
		 * short strokes that read as specks. */
		fb_round_frame_aa(cx - 9, cy - 4, 18, 12, 2, ink, 255, 2);
		fb_line(cx - 9, cy - 3, cx - 9, cy - 8, 2, ink, 255);
		fb_line(cx - 9, cy - 8, cx - 3, cy - 8, 2, ink, 255);
		fb_line(cx - 3, cy - 8, cx - 1, cy - 5, 2, ink, 255);
		fb_line(cx - 1, cy - 5, cx + 8, cy - 5, 2, ink, 255);
		break;
	case 2:					/* Packages: a tied parcel */
		/* Both straps run the full way across, because a strap
		 * that stops half way reads as a crack rather than as
		 * string. */
		fb_round_frame_aa(cx - 8, cy - 7, 17, 15, 2, ink, 255, 2);
		fb_line(cx - 8, cy - 1, cx + 8, cy - 1, 2, ink, 255);
		fb_line(cx, cy - 7, cx, cy + 8, 2, ink, 255);
		break;
	case 3:					/* Calculator: display and keys */
		fb_round_frame_aa(cx - 7, cy - 8, 15, 17, 2, ink, 255, 2);
		fb_fill(cx - 4, cy - 5, 9, 3, ink);
		fb_fill(cx - 4, cy + 1, 2, 2, ink);
		fb_fill(cx - 1, cy + 1, 2, 2, ink);
		fb_fill(cx + 2, cy + 1, 2, 2, ink);
		fb_fill(cx - 4, cy + 5, 2, 2, ink);
		fb_fill(cx - 1, cy + 5, 2, 2, ink);
		fb_fill(cx + 2, cy + 5, 2, 2, ink);
		break;
	case 4:					/* Notepad: a written page */
		fb_round_frame_aa(cx - 7, cy - 8, 15, 17, 2, ink, 255, 2);
		fb_line(cx - 4, cy - 4, cx + 4, cy - 4, 2, ink, 255);
		fb_line(cx - 4, cy, cx + 4, cy, 2, ink, 255);
		fb_line(cx - 4, cy + 4, cx + 1, cy + 4, 2, ink, 255);
		break;
	case 5:					/* Puzzle: offset squares */
		fb_round_frame_aa(cx - 8, cy - 8, 9, 9, 1, ink, 255, 2);
		fb_round_frame_aa(cx + 1, cy + 1, 9, 9, 1, ink, 255, 2);
		break;
	case 6:					/* Clock: a dial */
		fb_round_frame_aa(cx - 9, cy - 9, 19, 19, 9, ink, 255, 2);
		fb_line(cx, cy, cx, cy - 5, 2, ink, 255);
		fb_line(cx, cy, cx + 4, cy, 2, ink, 255);
		break;
	case 7:					/* Paint: a brush */
		fb_line(cx + 2, cy - 8, cx + 7, cy - 3, 3, ink, 255);
		fb_line(cx - 3, cy - 3, cx + 2, cy + 2, 5, ink, 255);
		fb_line(cx - 7, cy + 7, cx - 2, cy + 2, 2, ink, 255);
		fb_line(cx - 8, cy + 8, cx - 5, cy + 8, 2, ink, 190);
		break;
	case 8:					/* Monitor: rising bars */
		fb_line(cx - 6, cy + 7, cx - 6, cy + 1, 3, ink, 255);
		fb_line(cx, cy + 7, cx, cy - 3, 3, ink, 255);
		fb_line(cx + 6, cy + 7, cx + 6, cy - 7, 3, ink, 255);
		break;
	case 9:					/* Sheet: a ruled grid */
		fb_round_frame_aa(cx - 8, cy - 7, 17, 15, 1, ink, 255, 2);
		fb_fill(cx - 7, cy - 6, 15, 4, ink);	/* header row */
		fb_line(cx - 8, cy + 1, cx + 8, cy + 1, 2, ink, 190);
		fb_line(cx - 2, cy - 2, cx - 2, cy + 7, 2, ink, 190);
		fb_line(cx + 3, cy - 2, cx + 3, cy + 7, 2, ink, 190);
		break;
	case 10:				/* Calendar: a page of days */
		fb_round_frame_aa(cx - 8, cy - 6, 17, 14, 2, ink, 255, 2);
		fb_line(cx - 8, cy - 1, cx + 8, cy - 1, 2, ink, 255);
		fb_line(cx - 4, cy - 9, cx - 4, cy - 6, 2, ink, 200);
		fb_line(cx + 4, cy - 9, cx + 4, cy - 6, 2, ink, 200);
		fb_fill(cx - 5, cy + 2, 2, 2, ink);
		fb_fill(cx - 1, cy + 2, 2, 2, ink);
		fb_fill(cx + 3, cy + 2, 2, 2, ink);
		break;
	case 11:				/* Snake: a coil with a head */
		fb_line(cx - 8, cy - 5, cx + 4, cy - 5, 3, ink, 255);
		fb_line(cx + 4, cy - 5, cx + 4, cy + 1, 3, ink, 255);
		fb_line(cx + 4, cy + 1, cx - 5, cy + 1, 3, ink, 255);
		fb_line(cx - 5, cy + 1, cx - 5, cy + 6, 3, ink, 255);
		fb_circle(cx - 5, cy + 7, 2, ink, 255);
		break;
	case 12:				/* Tones: a cone and waves */
		fb_line(cx - 6, cy - 4, cx - 6, cy + 4, 3, ink, 255);
		fb_line(cx - 6, cy - 4, cx - 1, cy - 8, 2, ink, 255);
		fb_line(cx - 6, cy + 4, cx - 1, cy + 8, 2, ink, 255);
		fb_line(cx - 1, cy - 8, cx - 1, cy + 8, 3, ink, 255);
		fb_line(cx + 3, cy - 4, cx + 3, cy + 4, 2, ink, 190);
		fb_line(cx + 7, cy - 7, cx + 7, cy + 7, 2, ink, 130);
		break;
	case 13:				/* Disks: a stack of platters */
		fb_round_frame_aa(cx - 8, cy - 8, 17, 7, 3, ink, 255, 2);
		fb_round_frame_aa(cx - 8, cy + 1, 17, 7, 3, ink, 255, 2);
		fb_fill(cx + 3, cy - 6, 3, 3, ink);	/* the drive light */
		break;
	case 14: {				/* Sectors: a map, one picked */
		/* Deliberately not a pie slice: that is a clock face at
		 * this size, and the clock is four tiles up. */
		int r, c;

		for (r = 0; r < 3; r++)
			for (c = 0; c < 3; c++) {
				int x = cx - 8 + c * 6, y = cy - 8 + r * 6;

				if (r == 1 && c == 1)
					fb_fill(x, y, 5, 5, ink);
				else
					fb_fill_alpha(x + 1, y + 1, 3, 3,
						      ink, 170);
			}
		break;
	}
	case 15:				/* About: an i */
		fb_circle(cx, cy - 6, 2, ink, 255);
		fb_line(cx, cy - 1, cx, cy + 7, 2, ink, 255);
		break;
	case 17:				/* Browser: a globe */
		fb_round_frame_aa(cx - 8, cy - 8, 17, 17, 8, ink, 255, 2);
		fb_round_frame_aa(cx - 4, cy - 8, 9, 17, 4, ink, 255, 1);
		fb_line(cx - 7, cy, cx + 7, cy, 1, ink, 255);
		break;
	case 18:				/* Tasks: two of them, one done */
		fb_line(cx - 8, cy - 5, cx - 6, cy - 2, 2, ink, 255);
		fb_line(cx - 6, cy - 2, cx - 2, cy - 7, 2, ink, 255);
		fb_fill(cx + 1, cy - 5, 8, 2, ink);
		fb_round_frame_aa(cx - 8, cy + 2, 6, 6, 1, ink, 255, 2);
		fb_fill(cx + 1, cy + 4, 8, 2, ink);
		break;
	case 19:				/* Preview: hills in a frame */
		fb_round_frame_aa(cx - 9, cy - 8, 19, 17, 3, ink, 255, 2);
		fb_line(cx - 6, cy + 5, cx - 2, cy, 2, ink, 255);
		fb_line(cx - 2, cy, cx + 1, cy + 3, 2, ink, 255);
		fb_line(cx + 1, cy + 3, cx + 3, cy + 1, 2, ink, 255);
		fb_line(cx + 3, cy + 1, cx + 6, cy + 4, 2, ink, 255);
		fb_circle(cx + 4, cy - 3, 2, ink, 255);
		break;
	default:				/* Settings: sliders */
		fb_line(cx - 8, cy - 5, cx + 8, cy - 5, 2, ink, 255);
		fb_line(cx - 8, cy + 3, cx + 8, cy + 3, 2, ink, 255);
		fb_circle(cx + 2, cy - 5, 3, ink, 255);
		fb_circle(cx - 3, cy + 3, 3, ink, 255);
		break;
	}
}

/* The tile of entry i, or after the last of them what opens the menu, as
 * far as it can be clicked. On the dock that is the mark. */
static void tile_box(int i, int *x, int *y, int *w, int *h)
{
	if (i > NRAIL) {		/* what is beside the dock */
		struct rect r;

		pill_rect(i - NRAIL - 1, &r);
		*x = r.x; *y = r.y; *w = r.w; *h = r.h;
		return;
	}
	if (NEW_LOOK) {
		*x = i < NRAIL ? rail[i].x - 2 : dock_x;
		*y = DOCK_Y;
		*w = i < NRAIL ? RAIL_TILE + 4 : DOCK_LEAD - 2;
		*h = DOCK_H;
		return;
	}
	*x = RAIL_X;
	*y = i < NRAIL ? rail[i].y : RAIL_Y + RAIL_H - 104;
	*w = RAIL_W;
	*h = RAIL_TILE;
}

/* A colour for each application's mark, in the order of rail_mark. */
static const u32 hues[] = {
	0x2b2d38, 0x3b82e0, 0xb07a3c, 0x5c6470, 0xe09a1c, 0x7a5be0, 0xe4572e,
	0xd9468c, 0x2c9a63, 0x1f9d6b, 0xe04848, 0x4f9a35, 0x8a4fd0, 0x4a6785,
	0x64748b, 0x2f8fc4, 0x747a86, 0x2277d8, 0x189a94, 0x3f6fe8,
};

static u32 hue_of(const struct launcher *r)
{
	int i = r->app >= APP_COUNT ? 12 : r->mark;

	return cfg(S_THEME) == 3 ? C_BLACK :	/* Mono */
	       hues[i < (int)(sizeof(hues) / sizeof(hues[0])) ? i : 16];
}

static void clock_words(const struct rtc_time *t, char *hm, char *day, int n)
{
	int hh = t->hour;

	if (!cfg(S_CLOCK24)) {
		hh %= 12;
		if (!hh)
			hh = 12;
	}
	snprintf(hm, (size_t)n, "%02d:%02d", hh, t->min);
	snprintf(day, (size_t)n, "%d %.3s", t->day, ui_month(t->month));
}

/* What stands for an application, wherever one does. A package that brings a
 * program brings a mark for it too, and that goes on a tile of its own. */
static void tile_picture(int i, int cx, int cy, int s, int dim)
{
	u32 hue = hue_of(&rail[i]);
	int own = store_by_app(rail[i].app);

	s &= ~1;
	if (icon_draw(own >= 0 ? ICONS + own : rail[i].mark, cx, cy, s,
			      dim ? ICON_DIM :
			      cfg(S_THEME) == 3 ? ICON_GREY : ICON_PLAIN))
		return;
	if (dim)
		hue = rgb_mix(hue, 0x9a9aa4, 75, 100);
	fb_round_gradient(cx - s / 2, cy - s / 2, s, s, s * 13 / 44,
			  rgb_mix(hue, 0xffffff, 16, 100), hue);
	if (own < 0)
		rail_mark(rail[i].mark, cx, cy, C_WHITE);
}

/* The same, and a small padlock on one the web page keeps back. */
void rail_tile(int i, int cx, int cy, int s, int locked)
{
	tile_picture(i, cx, cy, s, locked);
	if (locked) {
		int lx = cx + s / 2 - 9, ly = cy + s / 2 - 12;

		fb_circle(lx + 3, ly + 4, 9, C_WIN, 255);
		fb_round_frame_aa(lx, ly - 2, 7, 9, 3, C_TEXT, 255, 1);
		fb_round_rect_aa(lx - 2, ly + 2, 11, 8, 2, C_TEXT, 255);
	}
}

/* What the dock is made of, and the two beside it. */
void dock_slab(int x, int w)
{
	if (cfg(S_SHADOWS))
		fb_shadow(x, DOCK_Y, w, DOCK_H, LIQUID ? 33 : 24, 24, 8);
	if (LIQUID && fb_glass(x, DOCK_Y, w, DOCK_H, 33,
			       &(struct glass){ C_WHITE, 0, 0, 255, 40 }))
		return;
	fb_frost(x, DOCK_Y, w, DOCK_H, 24, C_RAIL, 180);
	fb_round_frame_aa(x, DOCK_Y, w, DOCK_H, 24, C_WHITE,
			  cfg(S_THEME) == 1 ? 40 : 120, 1);
}

static void draw_dock(void)
{
	int k, i, cy = DOCK_Y + DOCK_H / 2, x, y, w;
	u32 ink, round;
	int lit = logo_step >= 3 ? 0 : logo_step;

	rail_layout();
	dock_slab(dock_x, dock_w);
	pills_draw(start_is_open() ? -1 : rail_hot - NRAIL - 1);

	ink = glass_ink(dock_x + 16, cy - 12, 32, 24, C_TEXT_2, &round);
	if (rail_hot == NRAIL && !start_is_open())
		fb_round_rect_aa(dock_x + 9, cy - 23, 46, 46, 14, ink, 30);
	for (i = 0; i < 3; i++) {
		struct rect r;

		dock_stroke(i, &r);
		if (start_is_open()) {	/* they are up there */
			fb_round_rect_aa(r.x, r.y, r.w, r.h, 2, ink, 60);
			continue;
		}
		if (round)
			fb_round_rect_aa(r.x - 1, r.y - 1, r.w + 2, 6, 3,
					 round, 255);
		fb_round_rect_aa(r.x, r.y, r.w, r.h, 2,
				 i == lit && (round || !LIQUID) ? C_ACCENT :
				 ink, 255);
	}
	for (k = 0; k < dock_n; k++) {
		struct window *p;
		int s = RAIL_TILE;

		i = dock_order[k];
		x = rail[i].x;
		y = rail[i].y - (rail_hot == i ? 3 : 0);
		if (k && k == dock_kept)
			fb_fill_alpha(x - RAIL_RULE / 2 - 5, cy - 14, 1, 28,
				      glass_ink(x - RAIL_RULE / 2 - 7, cy - 14,
						5, 28, C_TEXT, &round), 60);

		rail_tile(i, x + s / 2, y + s / 2, s,
			       kept_back(rail[i].name));

		/* Under the one you are in, a line; one that is open
		 * somewhere else has a dot. */
		p = rail_window(i);
		if (p && p == win_front())
			fb_round_rect_aa(x + s / 2 - 8, DOCK_Y + DOCK_H - 7,
					 16, 4, 2,
					 glass_ink(x + s / 2 - 8,
						   DOCK_Y + DOCK_H - 7, 16, 4,
						   C_ACCENT, &round), 255);
		else if (p)
			fb_circle(x + s / 2, DOCK_Y + DOCK_H - 5, 2,
				  glass_ink(x + s / 2 - 4, DOCK_Y + DOCK_H - 7,
					    8, 5, C_TEXT_2, &round), 255);
	}

	/* Its name, above. */
	if (rail_hot >= 0 && !start_is_open() && !quick_is_open()) {
		const char *name = rail_hot < NRAIL ? rail[rail_hot].name :
				   rail_hot == NRAIL ? "Start" :
				   pill_says(rail_hot - NRAIL - 1);
		int mid = rail_hot < NRAIL ? rail[rail_hot].x + RAIL_TILE / 2 :
			  rail_hot == NRAIL ? dock_x + 32 :
			  rail_hot == NRAIL + 1 ? 0 : fb_width();
		int beta = is_beta(name);
		int tw = fb_text_wf(name, FONT_UI_BOLD);

		w = tw + 28 + (beta ? 54 : 0);
		x = mid - w / 2;
		if (x < RAIL_PAD)
			x = RAIL_PAD;
		if (x + w > fb_width() - RAIL_PAD)
			x = fb_width() - RAIL_PAD - w;
		y = DOCK_Y - 40;
		fb_round_rect_aa(x, y, w, 32, 16, C_WIN, 255);
		fb_text_f(x + 14, y + (32 - fb_font_line(FONT_UI_BOLD)) / 2,
			  name, FONT_UI_BOLD, C_TEXT);
		if (beta)
			ui_beta(x + 14 + tw + 9, y + 6);
	}
}

static void draw_rail(void)
{
	/* One set of greys, whatever the theme: the rail is dark in all
	 * of them. Resting icons are 6:1 on it. */
	const u32 rest = RGB(0x9c, 0x9c, 0xa8), lit = RGB(0xec, 0xec, 0xf2);
	u32 round;
	struct rtc_time t;
	char buf[16], day[16];
	int i, last = -1;
	int rx = RAIL_X, rw = RAIL_W;

	if (NEW_LOOK) {
		draw_dock();
		return;
	}
	rail_layout();

	/* A pill, lifted off the desktop by a shadow and finished with a
	 * hairline so its edge survives against a dark background. A
	 * little of the wallpaper comes through it. */
	if (cfg(S_SHADOWS))
		fb_shadow(rx, RAIL_Y, rw, RAIL_H, RAIL_R, 18, 6);
	if (!LIQUID || !fb_glass(rx, RAIL_Y, rw, RAIL_H, RAIL_R,
				 &(struct glass){ C_WHITE, 0, 0, 220, 50 })) {
		fb_round_rect_aa(rx, RAIL_Y, rw, RAIL_H, RAIL_R, C_RAIL, 236);
		fb_round_frame_aa(rx, RAIL_Y, rw, RAIL_H, RAIL_R, C_WHITE, 26,
				  1);
	}

	draw_logo(rx, rw, RAIL_Y + 30);

	if (cfg(S_CAPS) && kbd_caps())
		fb_fill(rx + rw / 2 - 14, RAIL_Y + 54, 28, 3, C_WARN);

	for (i = 0; i < NRAIL; i++) {
		struct window *p;
		int is_focus, hot;
		int side = rw - 16 < RAIL_TILE + 2 ? rw - 16 : RAIL_TILE + 2;
		int tx = rx + (rw - 44) / 2, tw2 = 44;
		int ty = rail[i].y + (RAIL_TILE - side) / 2;

		if (!rail_shown(i))
			continue;
		if (last >= 0 && rail[i].group != last)
			fb_fill_alpha(rx + rw / 2 - 10,
				      rail[i].y - RAIL_RULE / 2 - 3, 20, 1,
				      glass_ink(rx + rw / 2 - 10,
						rail[i].y - RAIL_RULE / 2 - 5,
						20, 5, C_WHITE, &round), 60);
		last = rail[i].group;

		p = rail_window(i);
		is_focus = p && p == win_front();
		hot = (rail_hot == i);

		/* The one you are in has a bar beside it. One that is open
		 * somewhere else has a dot. */
		if (hot)
			fb_round_rect_aa(tx, ty, tw2, side, 10, C_WHITE, 34);
		if (is_focus)
			fb_round_rect_aa(RAIL_LEFT ? rx + 3 : rx + rw - 6,
					 rail[i].y + RAIL_TILE / 2 - 8, 3, 16,
					 1, C_ACCENT, 255);
		else if (p)
			fb_circle(RAIL_LEFT ? rx + 6 : rx + rw - 6,
				  rail[i].y + RAIL_TILE / 2, 2, C_ACCENT, 255);

		{
			int mx = rx + rw / 2, my = rail[i].y + RAIL_TILE / 2;
			int kept = kept_back(rail[i].name);

			tile_picture(i, mx, my, RAIL_TILE > 34 ? 32 :
				     RAIL_TILE - 1, kept);
			if (kept) {		/* a small padlock */
				fb_circle(mx + 12, my + 8, 8, C_RAIL, 255);
				fb_round_frame_aa(mx + 9, my + 2, 7, 9, 3, lit,
						  255, 1);
				fb_round_rect_aa(mx + 7, my + 6, 11, 8, 2, lit,
						 255);
			}
		}

		if (hot) {			/* name, out over the desktop */
			int nw = fb_text_wf(rail[i].name, FONT_UI);
			int beta = is_beta(rail[i].name);
			int tw = nw + (beta ? 52 : 0);
			int lx = RAIL_LEFT ? rx + rw + 10 : rx - tw - 34;
			int ly = rail[i].y + (RAIL_TILE - 30) / 2;

			fb_round_rect_aa(lx, ly, tw + 24, 30, 8,
					 RGB(0x26, 0x26, 0x2e), 255);
			fb_round_frame_aa(lx, ly, tw + 24, 30, 8, C_WHITE,
					  30, 1);
			fb_text_f(lx + 12, ly + (30 - fb_font_line(FONT_UI)) / 2,
				  rail[i].name, FONT_UI, C_WHITE);
			if (beta)
				ui_beta(lx + 12 + nw + 10, ly + 5);
		}
	}

	/* system tile, then the clock, pinned to the foot of the pill */
	{
		int sy = RAIL_Y + RAIL_H - 104, on = rail_hot == NRAIL;
		u32 ink = glass_ink(rx + (rw - 44) / 2, sy, 44, RAIL_TILE,
				    on || sheet_open ? lit : rest, &round);

		if (on || sheet_open)
			fb_round_rect_aa(rx + (rw - 44) / 2, sy - 1, 44,
					 RAIL_TILE + 2, 10, C_WHITE, 26);
		fb_circle(rx + rw / 2 - 6, sy + RAIL_TILE / 2, 2, ink, 255);
		fb_circle(rx + rw / 2,     sy + RAIL_TILE / 2, 2, ink, 255);
		fb_circle(rx + rw / 2 + 6, sy + RAIL_TILE / 2, 2, ink, 255);
		if (update_pending())	/* something new in there */
			fb_circle(rx + rw / 2 + 14, sy + 9, 3, C_ACCENT, 255);
	}

	rtc_read(&t);
	clock_words(&t, buf, day, sizeof(buf));
	last = (int)glass_ink(rx + 6, RAIL_Y + RAIL_H - 54, rw - 12, 36,
			      C_WHITE, &round);
	glass_words(rx + (rw - fb_text_wf(buf, FONT_UI_BOLD)) / 2,
		    RAIL_Y + RAIL_H - 54, buf, FONT_UI_BOLD, (u32)last, round);
	glass_words(rx + (rw - fb_text_wf(day, FONT_UI)) / 2,
		    RAIL_Y + RAIL_H - 35, day, FONT_UI,
		    LIQUID && !cpu_light() ? (u32)last : rest, round);
}

static int rail_at(int mx, int my)
{
	int i, x, y, w, h;

	if (filling())
		return -1;
	/* The last is the system tile, and after it what is beside a dock. */
	for (i = 0; i <= NRAIL + (NEW_LOOK ? PILLS : 0); i++) {
		if (i < NRAIL && !rail_shown(i))
			continue;
		tile_box(i, &x, &y, &w, &h);
		if (ui_hit(mx, my, x, y, w, h))
			return i;
	}
	return -1;
}

/* On the bar itself, whatever it is that is there. */
static int on_bar(int mx, int my)
{
	if (filling())
		return 0;
	return NEW_LOOK ? ui_hit(mx, my, dock_x, DOCK_Y, dock_w, DOCK_H)
			: ui_hit(mx, my, RAIL_X, RAIL_Y, RAIL_W, RAIL_H);
}

/* What a rail tile does when it is chosen, whether by click or by
 * Alt-number: reveal what is already open, or start it. */
static void rail_activate(int r)
{
	struct window *p;

	if (r < 0 || r >= NRAIL || !rail_visible(r))
		return;
	if (rail[r].app >= APP_COUNT) {
		apps_launch(rail[r].app);	/* there is only ever one */
		return;
	}
	p = rail_window(r);

	if (p && (limited() || p->minimised || p != win_front()))
		win_focus(p);
	else if (p && !cfg(S_SOLO) && rail[r].open)
		rail[r].open();
	else if (!p && rail[r].open)
		rail[r].open();
	else if (p)
		win_focus(p);
}

/* Open it, or bring it back; never a second one. */
void rail_reveal(int r)
{
	struct window *p = r >= 0 && r < NRAIL ? rail_window(r) : NULL;

	if (p)
		win_focus(p);
	else
		rail_activate(r);
}

/* The i'th tile actually on the rail, which is not the i'th entry in
 * the table: uninstalled applications are not shown and must not be
 * counted, or Alt-5 would mean something different per machine. */
static int rail_nth_visible(int n)
{
	int i;

	if (NEW_LOOK)
		return n < dock_n ? dock_order[n] : -1;
	for (i = 0; i < NRAIL; i++)
		if (rail_shown(i) && n-- == 0)
			return i;
	return -1;
}

/* ------------------------------------------------------------------ *
 * Window chrome
 *
 *   minimise  a chevron dropping onto a shelf
 *   maximise  four corner brackets pointing outward; once the window
 *             already fills the screen the mark becomes a plain window
 *             outline, meaning "put it back"
 *   close     a diagonal cross
 *
 * In the new look each is on a round of its own, and the marks are plainer:
 * a line, a square (two of them to put it back) and the cross.
 * ------------------------------------------------------------------ */
#define CTL_SIZE 26
#define CTL_GAP  (NEW_LOOK ? 6 : 2)
#define CTL_EDGE 10

static void ctl_rect(struct window *w, int idx, int *x, int *y,
		     int *cw, int *ch)
{
	*cw = CTL_SIZE;
	*ch = CTL_SIZE;
	*y  = w->y - HEADER_H + (HEADER_H - CTL_SIZE) / 2;
	*x  = w->x + w->w - CTL_EDGE - (3 - idx) * (CTL_SIZE + CTL_GAP);
}

static void ctl_plain(int idx, int cx, int cy, u32 ink, int maxed)
{
	if (idx == 0) {
		fb_round_rect_aa(cx - 5, cy - 1, 10, 2, 1, ink, 255);
	} else if (idx == 1 && maxed) {
		fb_round_rect_aa(cx - 3, cy - 6, 9, 2, 1, ink, 255);
		fb_round_rect_aa(cx + 4, cy - 6, 2, 9, 1, ink, 255);
		fb_round_frame_aa(cx - 6, cy - 3, 9, 9, 2, ink, 255, 2);
	} else if (idx == 1) {
		fb_round_frame_aa(cx - 5, cy - 5, 10, 10, 3, ink, 255, 2);
	} else {
		fb_line(cx - 4, cy - 4, cx + 3, cy + 3, 2, ink, 255);
		fb_line(cx + 3, cy - 4, cx - 4, cy + 3, 2, ink, 255);
	}
}

static void ctl_mark(int idx, int cx, int cy, u32 ink, int maxed)
{
	switch (idx) {
	case 0:					/* minimise */
		/* A chevron coming down onto a shelf. The shelf is the
		 * half of the mark that says where the window is going;
		 * drawn short it read as a speck rather than as a line,
		 * so it now runs the full width of the chevron. */
		fb_line(cx - 5, cy - 4, cx, cy + 1, 2, ink, 255);
		fb_line(cx, cy + 1, cx + 5, cy - 4, 2, ink, 255);
		fb_fill(cx - 6, cy + 4, 13, 2, ink);
		break;
	case 1:					/* maximise / restore */
		if (maxed) {
			fb_round_frame_aa(cx - 5, cy - 5, 11, 11, 1,
					  ink, 255, 2);
		} else {
			fb_line(cx - 6, cy - 6, cx - 2, cy - 6, 2, ink, 255);
			fb_line(cx - 6, cy - 6, cx - 6, cy - 2, 2, ink, 255);
			fb_line(cx + 2, cy - 6, cx + 6, cy - 6, 2, ink, 255);
			fb_line(cx + 6, cy - 6, cx + 6, cy - 2, 2, ink, 255);
			fb_line(cx - 6, cy + 2, cx - 6, cy + 6, 2, ink, 255);
			fb_line(cx - 6, cy + 6, cx - 2, cy + 6, 2, ink, 255);
			fb_line(cx + 2, cy + 6, cx + 6, cy + 6, 2, ink, 255);
			fb_line(cx + 6, cy + 2, cx + 6, cy + 6, 2, ink, 255);
		}
		break;
	default:				/* close */
		fb_line(cx - 5, cy - 5, cx + 5, cy + 5, 2, ink, 255);
		fb_line(cx + 5, cy - 5, cx - 5, cy + 5, 2, ink, 255);
		break;
	}
}

/* The application a window belongs to, or -1. */
static int rail_of_window(const struct window *w)
{
	int i;

	for (i = 0; i < NRAIL; i++)
		if (rail[i].match ? !strcmp(rail[i].match, w->title)
				  : w->app && rail[i].app == w->app)
			return i;
	return -1;
}

/* The top of a window in the new look: the light falls on it in the colour
 * of its application, and is gone where the header ends. */
#define ICON_AT (HEADER_H / 2 + 2)	/* the middle, from either side */

static void draw_head(struct window *w, int focused, int fx, int fy, int fw,
		      u32 body)
{
	int i = rail_of_window(w), s = HEADER_H > 40 ? 22 : 18, k;
	u32 hue = i >= 0 ? hue_of(&rail[i]) : C_ACCENT;

	if (w->dark)
		hue = rgb_mix(hue, C_WHITE, 40, 100);
	for (k = 0; focused && cfg(S_THEME) != 3 && k < HEADER_H - 2; k += 2) {
		u32 c = rgb_mix(body, hue, (HEADER_H - k) * 15 / HEADER_H, 100);

		if (k >= WIN_RADIUS) {
			fb_fill(fx, fy + k, fw, 2, c);
			continue;
		}
		fb_clip_set(fx, fy + k, fw, 2);
		fb_round_rect_aa(fx, fy, fw, HEADER_H * 2, WIN_RADIUS, c, 255);
		fb_clip_reset();
	}
	if (i < 0)
		fb_round_rect_aa(fx + ICON_AT - 6, fy + HEADER_H / 2 - 6, 12,
				 12, 4, focused ? hue : w->dark ? C_DSEP :
				 C_SEP, 255);
	else
		tile_picture(i, fx + ICON_AT, fy + HEADER_H / 2, s, !focused);
}

static void draw_window(struct window *w, int focused, int hotc)
{
	int fx, fy, fw, fh, c;
	u32 head = w->dark
		 ? (focused ? C_DHEAD : C_DHEAD_OFF)
		 : (focused ? C_HEAD  : C_HEAD_OFF);
	u32 body = w->dark ? C_DWIN : C_WIN;
	u32 tint = w->dark ? C_DTEXT : C_TEXT;
	int new = NEW_LOOK, tx;
	int rule = focused && cfg(S_FOCUS_RULE) && !new ? 2 : 0;

	frame_of(w, &fx, &fy, &fw, &fh);

	if (cfg(S_SHADOWS) && w != bare_win) {
		fb_shadow(fx, fy, fw, fh, WIN_RADIUS, focused ? 28 : 16,
			  focused ? 10 : 5);
		if (new && focused)	/* and close to, where it stands */
			fb_shadow(fx, fy, fw, fh, WIN_RADIUS, 6, 1);
	}

	fb_corners_save(fx, fy, fw, fh, WIN_RADIUS);
	fb_round_rect_aa(fx, fy, fw, fh, WIN_RADIUS, body, 255);
	/* The header is the same rounded shape, clipped to its own
	 * height, so the top corners round and the bottom two do not. The
	 * accent rule is that shape again, showing above it: that way it
	 * follows the corners round instead of being cut off at them. */
	/* In the new look there is no header to see: it is all one sheet. */
	fb_clip_set(fx, fy, fw, new ? 0 : HEADER_H);
	if (rule)
		fb_round_rect_aa(fx, fy, fw, HEADER_H * 2, WIN_RADIUS,
				 C_ACCENT, 255);
	fb_round_rect_aa(fx, fy + rule, fw, HEADER_H * 2, WIN_RADIUS, head,
			 255);
	fb_clip_reset();

	if (!new)
		fb_fill(fx, fy + HEADER_H - 1, fw, 1,
			w->dark ? C_DSEP : C_SEP);
	tx = fx + (new ? ICON_AT * 2 - 4 : 16);
	if (new)
		draw_head(w, focused, fx, fy, fw, body);

	/* The title, cut short before it reaches the controls. A long
	 * one used to run straight under them. */
	{
		char buf[sizeof(w->title) + 4];
		int beta = is_beta(w->title);
		int avail = fx + fw - tx - CTL_EDGE - 10 -
			    3 * (CTL_SIZE + CTL_GAP) - (beta ? 54 : 0);
		int ty = fy + (HEADER_H - fb_font_line(FONT_UI_BOLD)) / 2;
		u32 ink = focused ? tint : (w->dark ? C_DTEXT_2 : C_TEXT_2);

		strzcpy(buf, w->title, sizeof(buf));
		if (avail > 24 && fb_text_wf(buf, FONT_UI_BOLD) > avail) {
			int n = (int)strlen(buf);

			/* Trim a character at a time and measure: the face
			 * is proportional, so there is no width to divide
			 * by. Titles are short and this only runs when one
			 * does not fit. */
			while (n > 1) {
				buf[n - 1] = '\0';
				strcpy(buf + n - 1, "...");
				if (fb_text_wf(buf, FONT_UI_BOLD) <= avail)
					break;
				buf[n - 1] = '\0';
				n--;
			}
		}
		if (avail > 24)
			fb_text_f(tx, ty, buf, FONT_UI_BOLD, ink);
		if (avail > 24 && beta)
			ui_beta(tx + fb_text_wf(buf, FONT_UI_BOLD) + 10,
				fy + (HEADER_H - 20) / 2);
	}

	for (c = 0; c < 3; c++) {
		int cx, cy, cw, ch;
		int hot = (hotc == c + 1);
		u32 ink;

		ctl_rect(w, c, &cx, &cy, &cw, &ch);

		if (hot && c == 2) {
			/* Close fills red and turns its cross white. The
			 * one control you must not hit by accident is the
			 * one worth making unmistakable. */
			if (!LIQUID || !fb_glass(cx, cy, cw, ch, cw / 2,
				&(struct glass){ RGB(0xd0, 0x45, 0x38), 255,
						 200, 255, 40 }))
				fb_round_rect_aa(cx, cy, cw, ch,
						 new ? cw / 2 : 5,
						 RGB(0xd0, 0x45, 0x38), 255);
			ink = C_WHITE;
		} else if (hot) {
			if (!LIQUID || !fb_glass(cx, cy, cw, ch, cw / 2,
				&(struct glass){ w->dark ? C_WHITE : C_BLACK,
						 22, 8, 255, 50 }))
				fb_round_rect_aa(cx, cy, cw, ch,
						 new ? cw / 2 : 5,
						 w->dark ? C_WHITE : C_BLACK,
						 20);
			ink = tint;
		} else {
			ink = focused ? (w->dark ? C_DTEXT_2 : C_TEXT_3)
				      : (w->dark ? C_DSEP : RGB(0xbc, 0xb8, 0xae));
			if (new && !focused)
				ink = rgb_mix(body, tint, 38, 100);
			if (new && focused) {
				ink = w->dark ? C_DTEXT_2 : C_TEXT_2;
				fb_circle(cx + cw / 2, cy + ch / 2, cw / 2,
					  w->dark ? C_WHITE : C_BLACK, 16);
			}
		}
		if (new)
			ctl_plain(c, cx + cw / 2, cy + ch / 2, ink,
				  w->maximised);
		else
			ctl_mark(c, cx + cw / 2, cy + ch / 2, ink, w->maximised);
	}

	if (w->draw) {
		fb_clip_set(w->x, w->y, w->w, w->h);
		w->draw(w);
		fb_clip_reset();
	}

	/* In the new look the grip follows the corner round. */
	if (!w->maximised && focused && new) {
		int in = 5, r = WIN_RADIUS > in + 2 ? WIN_RADIUS - in : 2;

		fb_clip_set(fx + fw - in - r - 3, fy + fh - in - r - 3, r + 3,
			    r + 3);
		fb_round_frame_aa(fx + fw - in - 60, fy + fh - in - 60, 60, 60,
				  r, w->dark ? C_DTEXT_2 : C_TEXT_3, 170, 2);
		fb_clip_reset();
	}
	/* The resize grip: a triangle of dots in the corner. Hatched
	 * diagonal lines read as a texture at this size; dots read as a
	 * handle, which is what it is. Only on the focused window, since
	 * only the focused window is the one you are about to resize. */
	if (!w->maximised && focused && !new) {
		int gx = w->x + w->w - GRIP, gy = w->y + w->h - GRIP;
		u32 g = w->dark ? C_DTEXT_2 : C_TEXT_3;
		int r, c2;

		for (r = 0; r < 3; r++)
			for (c2 = 0; c2 <= r; c2++)
				fb_fill(gx + GRIP - 5 - (r - c2) * 5,
					gy + GRIP - 5 - c2 * 5, 2, 2, g);
	}

	fb_corners_restore(fx, fy, fw, fh, WIN_RADIUS);
	if (rule)				/* the rule is its own edge */
		fb_clip_set(fx, fy + rule + 1, fw, fh);
	fb_round_frame_aa(fx, fy, fw, fh, WIN_RADIUS, C_SEP,
			  w->dark ? 60 : new && cfg(S_THEME) != 3 ? 120 : 255,
			  1);
	fb_clip_reset();
}

/* ------------------------------------------------------------------ *
 * System sheet - what a menu bar used to be for. In the look from before
 * 2.0, that is; the other one has the Start menu (start.c).
 * ------------------------------------------------------------------ */
struct sheet_item {
	const char *label;
	const char *note;
	void (*fn)(void);
};

static void sh_pkg(void)   { sheet_open = 0; app_store(); }
static void sh_updates(void) { sheet_open = 0; app_updates(); }
static void sh_about(void) { sheet_open = 0; app_about(); }
static void sh_tidy(void);
static void sh_set(void)   { sheet_open = 0; app_settings(); }

void gui_tidy(void) { sh_tidy(); }

/* Un-minimise everything and lay it out in a tidy cascade. */
static void sh_tidy(void)
{
	int ax, ay, aw, ah, i, step = 0;

	work_area(&ax, &ay, &aw, &ah);
	for (i = 0; i < wcount; i++) {
		struct window *w = zorder[i];

		if (w->desk != desk)
			continue;
		w->minimised = 0;
		win_fill(w, 0);
		if (w->maximised)
			continue;
		w->x = ax + 24 + step * 3 / 2;
		w->y = ay + 18 + step;
		step = (step + 34) % 170;
		win_clamp(w);
	}
	sheet_open = 0;
	gui_invalidate();
}

/* ------------------------------------------------------------------ *
 * Going down
 *
 * Every way of stopping the machine comes through here -- the system
 * sheet, the shell, Ctrl-Alt-Del -- so that none of them can forget to
 * write out what has not been saved. If that is something only the
 * person can decide about, the window concerned asks, and the machine
 * stays up.
 * ------------------------------------------------------------------ */
static int ready_to_go(void)
{
	static int warned;
	int i;

	for (i = 0; i < WIN_MAX; i++) {
		if (wins[i].used && wins[i].can_close &&
		    !wins[i].can_close(&wins[i])) {
			win_focus(&wins[i]);
			return 0;
		}
	}
	proc_finish();
	if (vol_waits())
		update_settle();
	/* Once is a warning. Twice is an instruction. */
	if (vol_flush() < 0 && !warned && running) {
		warned = 1;
		app_alert("Not saved", "The last changes could not be written.",
			  "Do it again to go down without them.");
		return 0;
	}
	return 1;
}

void sys_restart(void)
{
	if (ready_to_go())
		cpu_reboot();
}

static void off_screen(void);

void sys_shutdown(void)
{
	if (!ready_to_go())
		return;
	if (running)
		off_screen();
	kprintf("\nIt is now safe to turn off your computer.\n");
	cpu_halt();
}

static void off_screen(void)
{
	const char *a = "Orvix";
	const char *b = "It is now safe to switch off your computer.";
	int cy = fb_height() / 2;

	fb_clip_reset();
	fb_fill(0, 0, fb_width(), fb_height(), C_TRACK);
	fb_fill((fb_width() - 120) / 2, cy - 92, 120, 4, C_ACCENT);
	fb_text_f((fb_width() - fb_text_wf(a, FONT_TITLE)) / 2, cy - 68, a,
		  FONT_TITLE, C_DTEXT);
	fb_text_fa((fb_width() - fb_text_wf(b, FONT_UI)) / 2, cy - 24, b,
		   FONT_UI, C_DTEXT_2, 255);
	fb_flush();
	cpu_halt();
}

static void sh_search(void) { sheet_open = 0; app_search(); }

static const struct sheet_item sheet[] = {
	{ "Search",       "applications, files, sums: Alt-F", sh_search },
	{ "Settings",     "appearance, layout, behavior", sh_set   },
	{ "App Store",    "more applications, made for Orvix", sh_pkg },
	{ "Updates",      NULL,				 sh_updates },
	{ "About Orvix",  "version and hardware",        sh_about   },
	{ "Lock",         "with a password: Alt-L",	 lock_now },
	{ "Tidy up",      "restore and cascade every window", sh_tidy },
	{ "Restart",      "saves first",                 sys_restart },
	{ "Shut down",    "saves first",                 sys_shutdown },
};
#define NSHEET ((int)(sizeof(sheet) / sizeof(sheet[0])))

#define SH_ROW 46

static void sheet_rect(int *x, int *y, int *w, int *h)
{
	*w = 360;
	*h = 34 + NSHEET * SH_ROW + 8;
	*x = RAIL_LEFT ? RAIL_X + RAIL_W + 10 : RAIL_X - *w - 10;
	*y = RAIL_Y + RAIL_H - 104 - *h + RAIL_TILE;
	if (*y < RAIL_Y)
		*y = RAIL_Y;
}

static void draw_sheet(void)
{
	int x, y, w, h, i;

	if (!sheet_open)
		return;
	sheet_rect(&x, &y, &w, &h);

	if (cfg(S_SHADOWS))
		fb_shadow(x, y, w, h, 14, 30, 12);
	fb_round_rect_aa(x, y, w, h, 14, C_WIN, 255);
	fb_round_frame_aa(x, y, w, h, 14, C_SEP, 255, 1);

	ui_eyebrow(x + 18, y + 12, "system", C_TEXT_3);

	for (i = 0; i < NSHEET; i++) {
		int ry = y + 34 + i * SH_ROW;
		u32 ink = C_TEXT;

		if (sheet_hot == i) {
			fb_round_rect_aa(x + 8, ry, w - 16, SH_ROW - 2, 8,
					 C_ACCENT, 28);
			ink = C_ACCENT_T;
		}
		fb_text_f(x + 18, ry + 6, sheet[i].label, FONT_UI_BOLD, ink);
		ui_text_fit(x + 18, ry + 24, w - 36,
			    sheet[i].note ? sheet[i].note : update_line(),
			    FONT_UI, C_TEXT_3);
		if (!sheet[i].note && update_pending())
			fb_circle(x + 18 + fb_text_wf(sheet[i].label,
						      FONT_UI_BOLD) + 12,
				  ry + 15, 3, C_ACCENT, 255);
	}
}

static int sheet_at(int mx, int my)
{
	int x, y, w, h, i;

	if (!sheet_open)
		return -1;
	sheet_rect(&x, &y, &w, &h);
	if (!ui_hit(mx, my, x, y, w, h))
		return -2;		/* outside: dismiss */
	for (i = 0; i < NSHEET; i++)
		if (ui_hit(mx, my, x, y + 34 + i * SH_ROW, w, SH_ROW))
			return i;
	return -1;
}

/* ------------------------------------------------------------------ *
 * USB self-report
 *
 * Five seconds after the desktop comes up, if USB input is not working,
 * the desktop runs `usb` for you and leaves the output in a terminal.
 *
 * It has to do this itself. The one thing that would tell you why a USB
 * keyboard did not come up is a command you would have to type on that
 * keyboard, and the whole report scrolls past in the boot messages
 * before anyone can read it.
 * ------------------------------------------------------------------ */
#define USB_CHECK_MS 5000

static int usb_input_missing(void)
{
	if (!pci_find_class(0x0c, 0x03, -1, 0))
		return 0;		/* no USB hardware on this machine */
	if (xhci_keyboards() || ehci_keyboards() || uhci_keyboards())
		return 0;		/* a USB keyboard is working */
	if (uhci_device_count())
		return 0;		/* a tablet, beside a PS/2 keyboard */
	if (uhci_unusable())
		return 1;
	if (!xhci_present() && !ehci_present() && uhci_present())
		return 0;		/* an old machine using PS/2 */
	if (!xhci_present() && !ehci_present())
		return 1;		/* hardware here, driver did not take it */
	if (xhci_ports_connected() > 0 || ehci_ports_connected() > 0)
		return 1;
	/* A driver took a controller and then found nothing at all. That
	 * is not a quiet machine, it is a driver that is not working. */
	return (xhci_present() && !xhci_device_count())
	    || (ehci_present() && !ehci_device_count());
}

/* ------------------------------------------------------------------ *
 * Keyboard shortcuts
 *
 * Alt-anything belongs to the desktop and never reaches the focused
 * panel, so no application can swallow the key that closes it.
 * ------------------------------------------------------------------ */
static void screenshot(void);

/* ------------------------------------------------------------------ *
 * Several desktops: which of them is shown (desks.c shows them small)
 * ------------------------------------------------------------------ */
int gui_desk(void) { return desk; }

void gui_desk_go(int n)
{
	int was = desk;

	if (n == desk || n < 0 || n >= DESKS)
		return;
	desk = n;
	if (drag_mode == DRAG_MOVE && drag_win) {
		drag_win->desk = n;	/* it is being held: it comes along */
		win_focus(drag_win);
	} else {
		drag_mode = DRAG_NONE;
		drag_win = bare_win = held = NULL;
	}
	hot_win = -1;
	hot_ctl = 0;
	if (!quick_is_open())
		desks_show(was);
	serial_puts("[orvix] desktop ");
	serial_putc((char)('1' + n));
	serial_putc('\n');
	gui_invalidate();
}

void gui_desk_send(struct window *w, int n)
{
	if (!w || n < 0 || n >= DESKS)
		return;
	w->desk = n;
	hot_win = -1;
	gui_invalidate();
}

static void focus_cycle(int back)
{
	int at = -1, i, n;
	struct window *f = win_front();

	/* Walk wins[] rather than the z-order. The z-order shuffles every
	 * time focus moves, so cycling through it only ever reaches the
	 * top two panels; the array order is stable, which is what makes
	 * repeated Alt-Tab visit everything. */
	for (i = 0; i < WIN_MAX; i++)
		if (&wins[i] == f)
			at = i;

	/* With everything minimised win_front() is NULL and `at` is -1, so
	 * the scan starts at wins[0] and win_focus() brings that panel
	 * back -- the only way to reach a hidden panel without the mouse. */
	for (n = 1; n <= WIN_MAX; n++) {
		i = back ? (at - n + 2 * WIN_MAX) % WIN_MAX
			 : (at + n) % WIN_MAX;
		if (wins[i].used && wins[i].desk == desk) {
			win_focus(&wins[i]);
			return;
		}
	}
}

/* Every Alt-key is consumed here, claimed or not: letting an unclaimed
 * one through as plain text is how Alt-F ends up typed into a document. */
static void gui_shortcut(int c)
{
	struct window *w = win_front();
	int start_was = start_is_open(), quick_was = quick_is_open();

	start_hide();
	quick_hide();

	/* `c` is the whole key with the Alt flag taken off, not a byte:
	 * masking it to eight bits turned every arrow key into zero. */
	if (kbd_ctrled()) {
		int to = c == KEY_LEFT ? desk - 1 : c == KEY_RIGHT ? desk + 1 :
			 c >= '1' && c < '1' + DESKS ? c - '1' : -1;

		if (to < 0 || to >= DESKS)
			return;
		if (kbd_shifted() && w) {	/* and what is in front */
			gui_desk_send(w, to);
			win_focus(w);
		}
		gui_desk_go(to);
		return;
	}
	if (c >= '1' && c <= '9') {
		rail_activate(rail_nth_visible(c - '1'));
		return;
	}

	if (w && w->full && (c == 'm' || c == 'h' || (c >= KEY_UP &&
						       c <= KEY_RIGHT))) {
		win_fill(w, 0);
		if (c != 'h')
			return;
	}

	switch (c) {
	case '\n':
		if (w)
			win_fill(w, !w->full);
		return;
	case '\t':
		focus_cycle(0);
		return;
	case '`':
		focus_cycle(1);
		return;
	case ' ':
		if (NEW_LOOK) {
			if (!start_was)
				start_show();
			return;
		}
		sheet_open = !sheet_open;
		sheet_hot = -1;
		gui_invalidate();
		return;
	case 'q':
		if (NEW_LOOK && !quick_was)
			quick_show();
		return;
	case 'l':
		lock_now();
		return;
	case 't':
		sh_tidy();
		return;
	case 'f':
		app_search();
		return;
	case 'p':
		screenshot();
		return;
	case 'w':
		win_request_close(w);
		return;
	case 'm':
		if (w) {
			w->minimised = 0;
			win_maximise(w);
		}
		return;
	case 'h':
		if (w) {
			w->minimised = 1;
			gui_invalidate();
		}
		return;

	/* The same snapping the mouse offers at the screen edges, for
	 * people who are already typing. Alt-Up fills the screen,
	 * Alt-Down puts it back or hides it, Alt-Left and Alt-Right take
	 * a half. */
	case KEY_LEFT:
	case KEY_RIGHT:
		if (w) {
			int zone = (c == KEY_LEFT) ? SNAP_LEFT : SNAP_RIGHT;

			if (!w->maximised) {
				w->rx = w->x; w->ry = w->y;
				w->rw = w->w; w->rh = w->h;
			}
			w->maximised = 0;
			w->snapped = 1;
			snap_rect(zone, &w->x, &w->y, &w->w, &w->h);
			win_clamp(w);
			gui_invalidate();
		}
		return;
	case KEY_UP:
		if (w && !w->maximised)
			win_maximise(w);
		return;
	case KEY_DOWN:
		if (!w)
			return;
		if (w->maximised) {
			win_maximise(w);	/* back to its old size */
		} else if (w->snapped) {
			w->x = w->rx; w->y = w->ry;
			w->w = w->rw; w->h = w->rh;
			w->snapped = 0;
			win_clamp(w);
		} else {
			w->minimised = 1;	/* already small: get out */
		}
		gui_invalidate();
		return;
	}
}

/* Arrow keys in the system sheet, so it is not the one part of the
 * desktop that insists on a mouse. */
static int sheet_key(int key)
{
	switch (key) {
	case 27:
		sheet_open = 0;
		break;
	case KEY_UP:
		sheet_hot = (sheet_hot <= 0) ? NSHEET - 1 : sheet_hot - 1;
		break;
	case KEY_DOWN:
		sheet_hot = (sheet_hot + 1) % NSHEET;
		break;
	case '\n':
		if (sheet_hot >= 0 && sheet_hot < NSHEET) {
			void (*fn)(void) = sheet[sheet_hot].fn;

			sheet_open = 0;
			gui_invalidate();
			if (fn)
				fn();
			return 1;
		}
		sheet_open = 0;
		break;
	default:
		break;			/* swallowed: the sheet is modal */
	}
	gui_invalidate();
	return 1;
}

/* ------------------------------------------------------------------ *
 * Compositing
 * ------------------------------------------------------------------ */
/* The snap offer, in two parts.
 *
 * The wash goes under the windows, because it is a statement about the
 * desktop. The outline goes over them, because the window being dragged
 * covers most of what the wash was meant to show -- at the top edge it
 * covers all of it, and an offer you cannot see is not an offer.
 */
static void draw_snap_preview(int outline)
{
	int sx, sy, sw, sh;

	if (snap_zone == SNAP_NONE || drag_mode != DRAG_MOVE)
		return;

	snap_rect(snap_zone, &sx, &sy, &sw, &sh);
	sy -= HEADER_H;			/* the frame, not just the content */
	sh += HEADER_H;

	if (outline)
		fb_round_frame_aa(sx, sy, sw, sh, WIN_RADIUS, C_ACCENT,
				  220, 3);
	else
		fb_round_rect_aa(sx, sy, sw, sh, WIN_RADIUS, C_ACCENT, 40);
}

/* With nothing open the desktop is a clock. It stands in the top corner,
 * which is where the wallpaper is dark. */
#define IDLE_X (DESK_X + 48)
#define IDLE_Y 44
#define IDLE_H 150

static void draw_idle(void)
{
	struct rtc_time t;
	char buf[40];
	int hh;

	rtc_read(&t);
	hh = t.hour;
	if (!cfg(S_CLOCK24)) {
		hh %= 12;
		if (!hh)
			hh = 12;
	}
	snprintf(buf, sizeof(buf), "%d:%02d", hh, t.min);
	fb_text_f(IDLE_X - 3, IDLE_Y, buf, FONT_DISPLAY, C_WHITE);
	ui_date(buf, sizeof(buf), &t);
	fb_text_f(IDLE_X, IDLE_Y + 60, buf, FONT_TITLE,
		  RGB(0xec, 0xe8, 0xe4));
	fb_text_f(IDLE_X, IDLE_Y + 94, "Pick something from the rail",
		  FONT_UI, RGB(0xa8, 0xa4, 0xa4));
}

/* A tile's picture, for Search to draw. */
void rail_picture(int i, int cx, int cy, int size)
{
	int mark = i == -2 ? 2 : 16, k;

	for (k = 0; i < 0 && k < NRAIL; k++)
		if (rail[k].mark == mark && rail[k].app < APP_COUNT)
			i = k;
	if (i >= 0)
		tile_picture(i, cx, cy, size, 0);
}

/* ------------------------------------------------------------------ *
 * Notices
 *
 * Something has happened that nobody was looking at: a timer is done, a
 * picture is saved. It comes up in the top corner, goes by itself, and one
 * that rings does so until it is clicked or half a minute has passed.
 * ------------------------------------------------------------------ */
#define NOTE_W 320
#define NOTE_H 62
#define NOTE_X (fb_width() - NOTE_W - 24)
#define NOTE_Y 24

static char note_head[32], note_body[64];
static u32 note_end, note_next;
static int note_on, note_rings;

static void note_damage(void)
{
	gui_damage(NOTE_X - 30, NOTE_Y - 20, NOTE_W + 60, NOTE_H + 60);
}

void gui_notice(const char *head, const char *body, int rings)
{
	serial_puts("[orvix] notice: ");
	serial_puts(head);
	serial_puts(": ");
	serial_puts(body);
	serial_putc('\n');
	/* What rings is not to be pushed aside by what does not. */
	if (note_on && note_rings && !rings)
		return;
	strzcpy(note_head, head, sizeof(note_head));
	strzcpy(note_body, body, sizeof(note_body));
	note_rings = rings;
	note_on = 1;
	if (!rings && strcmp(head, "Screenshot"))	/* that has clicked */
		sound_play(SND_NOTICE);
	note_next = timer_ms();
	note_end = note_next + (rings ? 30000 : 4500);
	note_damage();
}

static void notice_end(void)
{
	if (note_rings)
		beep_off();
	note_on = note_rings = 0;
	note_damage();
}

/* Two short notes, then a rest. */
static void notice_poll(void)
{
	static int step;
	u32 now = timer_ms();

	if (!note_on)
		return;
	if ((s32)(now - note_end) >= 0) {
		notice_end();
		return;
	}
	if (!note_rings || (s32)(now - note_next) < 0)
		return;
	if (sound_ready()) {
		if (!(step & 1))
			sound_note(step ? 1175 : 880, 0, 500, 45, 0);
	} else if (step & 1)
		beep_off();
	else
		beep_on(step ? 1175 : 880);
	note_next = now + (step == 3 ? 700 : 120);
	step = (step + 1) & 3;
}

static int notice_press(int mx, int my)
{
	if (!note_on || !ui_hit(mx, my, NOTE_X, NOTE_Y, NOTE_W, NOTE_H))
		return 0;
	notice_end();
	return 1;
}

static void draw_notice(void)
{
	int x = NOTE_X, y = NOTE_Y;

	if (!note_on)
		return;
	if (cfg(S_SHADOWS))
		fb_shadow(x, y, NOTE_W, NOTE_H, 12, 20, 8);
	if (NEW_LOOK)
		fb_frost(x, y, NOTE_W, NOTE_H, 12, C_WIN, 205);
	else
		fb_round_rect_aa(x, y, NOTE_W, NOTE_H, 12, C_WIN, 255);
	fb_round_frame_aa(x, y, NOTE_W, NOTE_H, 12, C_SEP, 255, 1);
	fb_round_rect_aa(x + 12, y + 14, 4, NOTE_H - 28, 2, C_ACCENT, 255);
	fb_text_f(x + 28, y + 11, note_head, FONT_UI_BOLD, C_TEXT);
	/* Not everything is for whoever walks by. */
	ui_text_fit(x + 28, y + 32, NOTE_W - 44, lock_on() && !note_rings ?
		    "Unlock to read it" : note_body, FONT_UI, C_TEXT_2);
}

/* The window in front, or all of the screen if there is none, as a PNG. */
static void screenshot(void)
{
	struct window *w = win_front();
	int x = 0, y = 0, sw = fb_width(), sh = fb_height(), i, ok = 0;
	char name[FS_NAME_MAX];
	u32 *px, bytes, room, n;
	u8 *out;

	sound_play(SND_SNAP);
	note_on = 0;				/* not in the picture */
	gui_invalidate();
	gui_pump();
	if (w)
		frame_of(w, &x, &y, &sw, &sh);
	if (x < 0) { sw += x; x = 0; }
	if (y < 0) { sh += y; y = 0; }
	if (sw > fb_width() - x) sw = fb_width() - x;
	if (sh > fb_height() - y) sh = fb_height() - y;
	x = x * fb_scale() / 100;
	y = y * fb_scale() / 100;
	sw = sw * fb_scale() / 100;
	sh = sh * fb_scale() / 100;
	for (i = 1; i < 1000; i++) {
		snprintf(name, sizeof(name), "Pictures/screenshot%d.png",
			 i);
		if (!fs_find(name))
			break;
	}
	bytes = (u32)sw * (u32)sh * 4;
	room = png_room(sw, sh);
	px = big_alloc(bytes);
	out = big_alloc(room);
	if (px && out) {
		fb_read(x, y, sw, sh, px);
		n = png_encode(px, sw, sh, out, room);
		ok = n && fs_write(name, (const char *)out, n) >= 0;
	}
	if (px)
		big_free(px, bytes);
	if (out)
		big_free(out, room);
	gui_notice(ok ? "Screenshot" : "No screenshot",
		   ok ? fs_base(name) : fs_full() ? "There is no room for another file."
			     : "There is not enough memory for it.", 0);
}

/* ------------------------------------------------------------------ *
 * What the pointer is carrying from one place to another
 * ------------------------------------------------------------------ */
static char carry_label[40];
static int  carry_on, carry_mark, carry_x, carry_y, carry_ok, carry_w;
#define CARRY_H 48

static void carry_damage(void)
{
	gui_damage(carry_x - 2, carry_y - 2, carry_w + 4, CARRY_H + 4);
}

void gui_carry(const char *label, int mark)
{
	if (carry_on)
		carry_damage();
	carry_on = label != NULL;
	if (!label)
		return;
	strzcpy(carry_label, label, sizeof(carry_label));
	carry_mark = mark;
	carry_w = 48 + fb_text_wf(carry_label, FONT_UI) + 20;
	carry_x = -1000;
}

void gui_carry_to(int x, int y, int ok)
{
	carry_damage();
	carry_x = x + 10;		/* clear of what it points at */
	carry_y = y + 8;
	carry_ok = ok;
	carry_damage();
}

static void draw_carry(void)
{
	if (!carry_on)
		return;
	icon_draw(carry_mark, carry_x + 22, carry_y + 24, 40, ICON_PLAIN);
	fb_round_rect_aa(carry_x + 48, carry_y + 12, carry_w - 48, 24, 8,
			 carry_ok ? C_FILL : C_CHIP, 255);
	fb_text_f(carry_x + 58, carry_y + 15, carry_label, FONT_UI,
		  carry_ok ? C_WHITE : C_TEXT_2);
}

/* Where there is frosted glass: the dock and what is beside it, the menu,
 * the quick settings, a notice. */
static void frosted(int i, struct rect *r)
{
	r->x = r->y = r->w = r->h = 0;
	if (lock_on()) {
		if (!i)
			lock_rect(r);
		else if (i == 2 && note_on)
			*r = (struct rect){ NOTE_X, NOTE_Y, NOTE_W, NOTE_H };
		return;
	}
	if (i == 0 && !NEW_LOOK)
		*r = (struct rect){ RAIL_X, RAIL_Y, RAIL_W, RAIL_H };
	else if (i == 0 && dock_w)
		*r = (struct rect){ dock_x, DOCK_Y, dock_w, DOCK_H };
	if (!NEW_LOOK)
		return;
	if (i == 1)
		start_rect(r);
	if (i == 2 && note_on)
		*r = (struct rect){ NOTE_X, NOTE_Y, NOTE_W, NOTE_H };
	if (i == 3 || i == 4)
		pill_rect(i - 3, r);
	if (i == 5)
		quick_rect(r);
	if (i == 6)
		desks_rect(r);
}

static int meets(const struct rect *r, int x, int y, int w, int h)
{
	return x < r->x + r->w && r->x < x + w &&
	       y < r->y + r->h && r->y < y + h;
}

/* What is under window `top`, within r.
 *
 * Nothing shows through a window but at its rounded corners, so what
 * would be behind one is not painted: the wallpaper and whatever else is
 * down there are only asked for the four pieces around it. */
static void paint_under(int top, struct rect r, int depth)
{
	int i, x2 = r.x + r.w, y2 = r.y + r.h;

	if (r.w <= 0 || r.h <= 0)
		return;
	for (i = top - 1; i >= 0 && depth; i--) {
		struct window *w = zorder[i];
		int fx, fy, fw, fh, cx2, cy2;

		if (!in_sight(w))
			continue;
		frame_of(w, &fx, &fy, &fw, &fh);
		fy += WIN_RADIUS + 2;
		fh -= WIN_RADIUS * 2 + 4;
		fx++;
		fw -= 2;
		cx2 = fx + fw < x2 ? fx + fw : x2;
		cy2 = fy + fh < y2 ? fy + fh : y2;
		if (fx < r.x) fx = r.x;
		if (fy < r.y) fy = r.y;
		if (cx2 <= fx || cy2 <= fy ||
		    (cx2 - fx) * (cy2 - fy) < r.w * r.h / 4)
			continue;
		paint_under(i, (struct rect){ r.x, r.y, r.w, fy - r.y },
			    depth - 1);
		paint_under(i, (struct rect){ r.x, cy2, r.w, y2 - cy2 },
			    depth - 1);
		paint_under(i, (struct rect){ r.x, fy, fx - r.x, cy2 - fy },
			    depth - 1);
		paint_under(i, (struct rect){ cx2, fy, x2 - cx2, cy2 - fy },
			    depth - 1);
		break;
	}
	fb_bounds_set(r.x, r.y, r.w, r.h);
	if (i < 0 || !depth) {
		int W = fb_width(), H = fb_height();

		/* The desktop runs edge to edge, underneath the rail.
		 * Without the wallpaper it is a gradient rather than a flat
		 * fill, because a shadow on a single flat colour reads as a
		 * smudge. */
		if (!wall_paint())
			fb_gradient_v(0, 0, W, H, C_TRACK_TOP, C_TRACK);
		if (cfg(S_RULERS)) {
			int x, y;

			for (y = 24; y < H; y += 48)
				for (x = 24; x < W; x += 48)
					fb_fill_alpha(x, y, 1, 1, C_WHITE, 30);
		}
		draw_snap_preview(0);	/* the wash, under the windows */
		i = 0;
	}
	for (; i < top; i++) {
		struct window *w = zorder[i];

		if (!in_sight(w) ||
		    !meets(&r, w->x - 40, w->y - HEADER_H - 40, w->w + 80,
			   w->h + HEADER_H + 80))
			continue;
		draw_window(w, w == win_front(),
			    (w == (hot_win >= 0 && hot_win < wcount
				   ? zorder[hot_win] : NULL)) ? hot_ctl : 0);
	}
}

static void compose(struct rect r)
{
	struct window *w = filling();

	if (lock_on()) {
		fb_bounds_set(r.x, r.y, r.w, r.h);
		if (!wall_paint())
			fb_gradient_v(0, 0, fb_width(), fb_height(),
				      C_TRACK_TOP, C_TRACK);
		lock_draw();
		draw_notice();
		return;
	}
	if (w && w->draw) {		/* and nothing else */
		fb_bounds_set(r.x, r.y, r.w, r.h);
		fb_fill(0, 0, w->w, w->h, w->dark ? C_DWIN : C_WIN);
		fb_clip_set(0, 0, w->w, w->h);
		w->draw(w);
		fb_clip_reset();
		desks_draw_hud();
		draw_notice();
		return;
	}
	paint_under(wcount, r, 2);
	if (!NEW_LOOK && !win_front())	/* the dock has the time beside it */
		draw_idle();
	draw_snap_preview(1);		/* the outline, over them */
	/* With a name showing beside it, there is no saying how wide it is. */
	if (rail_hot >= 0 ||
	    (NEW_LOOK ? meets(&r, 0, DOCK_Y - 50, fb_width(), DOCK_H + 80)
		      : meets(&r, RAIL_X - 30, 0, RAIL_W + 60, fb_height())))
		draw_rail();
	draw_sheet();
	start_draw();
	quick_draw();
	desks_draw_hud();
	draw_notice();
	draw_carry();
}

/* ------------------------------------------------------------------ *
 * Input
 * ------------------------------------------------------------------ */
static int win_index_at(int mx, int my)
{
	int i;

	for (i = wcount - 1; i >= 0; i--) {
		struct window *w = zorder[i];
		int fx, fy, fw, fh;

		if (!in_sight(w))
			continue;
		frame_of(w, &fx, &fy, &fw, &fh);
		if (ui_hit(mx, my, fx, fy, fw, fh + GRIP))
			return i;
	}
	return -1;
}

struct window *gui_window_at(int x, int y)
{
	int i = win_index_at(x, y);

	return i < 0 ? NULL : zorder[i];
}

/* Which edges of a window the pointer is close enough to grab.
 *
 * The corner grip is still there and still the obvious handle, but a
 * window you can only resize from one corner is a window you have to
 * move first whenever you want it wider on the other side. The band is
 * a few pixels wide and reaches a little outside the frame, because
 * aiming at a one-pixel border is not a reasonable thing to ask. */
#define EDGE_BAND 5

static int edges_at(struct window *w, int mx, int my)
{
	int fx, fy, fw, fh, e = 0;

	if (w->maximised || w->full)
		return 0;
	frame_of(w, &fx, &fy, &fw, &fh);

	/* The corner grip counts as both of its edges, so the familiar
	 * handle keeps working exactly as it did. */
	if (ui_hit(mx, my, w->x + w->w - GRIP, w->y + w->h - GRIP,
		   GRIP + EDGE_BAND, GRIP + EDGE_BAND))
		return EDGE_R | EDGE_B;

	if (!ui_hit(mx, my, fx - EDGE_BAND, fy - EDGE_BAND,
		    fw + EDGE_BAND * 2, fh + EDGE_BAND * 2))
		return 0;

	if (mx <= fx + EDGE_BAND)          e |= EDGE_L;
	if (mx >= fx + fw - EDGE_BAND)     e |= EDGE_R;
	if (my <= fy + EDGE_BAND)          e |= EDGE_T;
	if (my >= fy + fh - EDGE_BAND)     e |= EDGE_B;

	/* Inside the frame but not near any edge. */
	return e;
}


static void damage_header(struct window *w)
{
	gui_damage(w->x, w->y - HEADER_H, w->w, HEADER_H);
}

/* The mark on the rail, which is the way to Search. */
static void damage_mark(void)
{
	if (NEW_LOOK)
		gui_damage(dock_x, DOCK_Y, DOCK_LEAD, DOCK_H);
	else
		gui_damage(RAIL_X - 10, 0, RAIL_W + 20, RAIL_Y + RAIL_TOP);
}

/* All there is along the bottom. */
static void damage_bar(void)
{
	gui_damage(0, DOCK_Y, fb_width(), DOCK_H);
}

/* A tile of the rail and the name that shows beside it. */
static void damage_tile(int r)
{
	int x, y, w, h;

	if (r < 0)
		return;
	tile_box(r, &x, &y, &w, &h);
	if (NEW_LOOK)			/* and the longest of the names */
		gui_damage(x - (r > NRAIL ? 260 : 150), y - 50,
			   w + (r > NRAIL ? 520 : 300), h + 50);
	else
		gui_damage(x - 240, y - 4, w + 480, h + 8);
}

static void update_hover(int mx, int my)
{
	int r = rail_at(mx, my);
	int hw = -1, hc = 0;
	int sh = sheet_open ? sheet_at(mx, my) : -1;
	int idx;

	if (start_is_open()) {
		if (r != rail_hot) {
			damage_tile(rail_hot);
			damage_tile(r);
			rail_hot = r;
		}
		cursor_want = CUR_ARROW;
		start_hover(mx, my);
		return;
	}
	if (quick_is_open()) {
		if (r != rail_hot) {
			damage_tile(rail_hot);
			damage_tile(r);
			rail_hot = r;
		}
		cursor_want = CUR_ARROW;
		quick_hover(mx, my);
		return;
	}
	if (sheet_open) {
		if (sh != sheet_hot) { sheet_hot = sh; gui_invalidate(); }
		if (r != rail_hot)   { rail_hot = r;   gui_invalidate(); }
		return;
	}

	idx = (r >= 0 || on_bar(mx, my)) ? -1 : win_index_at(mx, my);

	/* The shape says what a drag from here would do. While one is
	 * already in progress it says what is being done, and stays put
	 * even when the pointer runs off the window it is resizing. */
	if (drag_mode == DRAG_SIZE)
		cursor_want = cursor_for_edges(drag_edges);
	else if (drag_mode == DRAG_MOVE)
		cursor_want = CUR_MOVE;
	else if (idx >= 0)
		cursor_want = cursor_for_edges(edges_at(zorder[idx], mx, my));
	else
		cursor_want = CUR_ARROW;

	if (idx >= 0) {
		struct window *w = zorder[idx];

		hw = idx;
		if (my < w->y) {
			int c, cx, cy, cw, ch;

			for (c = 0; c < 3; c++) {
				ctl_rect(w, c, &cx, &cy, &cw, &ch);
				if (ui_hit(mx, my, cx, cy, cw, ch)) {
					hc = c + 1;
					break;
				}
			}
		}
	}

	/* Optional: hovering a window hands it the keyboard. */
	if (cfg(S_FOCUS_FOLLOW) && idx >= 0 && zorder[idx] != win_front())
		win_focus(zorder[idx]);

	if (r != rail_hot || hw != hot_win || hc != hot_ctl) {
		/* All a window shows of the pointer is which of the three
		 * controls in its header it is on. */
		if (hot_ctl && hot_win >= 0 && hot_win < wcount)
			damage_header(zorder[hot_win]);
		if (hc && hw >= 0 && hw < wcount)
			damage_header(zorder[hw]);
		/* The hover label sits outside the rail, on whichever side
		 * the rail is not: to its right with the rail on the left,
		 * and to its left with the rail on the right. Damaging
		 * only rightwards left the label smeared on a right-hand
		 * rail. */
		if (r != rail_hot) {
			damage_tile(rail_hot);
			damage_tile(r);
		}

		rail_hot = r;
		hot_win = hw;
		hot_ctl = hc;
	}
}

static int let_go;		/* that was not for a window to hear */

/* On something of the rail, or of the dock and what is beside it. */
static void bar_press(int r)
{
	int i;

	if (r < NRAIL) {
		rail_activate(r);
	} else if (r == NRAIL && NEW_LOOK) {
		let_go = 1;
		start_show();
	} else if (r == NRAIL) {
		sheet_open = 1;
		sheet_hot = -1;
		gui_invalidate();
	} else if (r == NRAIL + 1 + PILL_STATUS) {
		let_go = 1;
		quick_show();
	} else {
		for (i = 0; i < NRAIL; i++)
			if (rail[i].open == lx_cal)
				rail_reveal(i);
	}
}

static void handle_press(int mx, int my)
{
	u32 now = timer_ms();
	int dbl, idx, r;

	dbl = (now - last_click_ms < 450) &&
	      (mx - last_click_x < 6) && (last_click_x - mx < 6) &&
	      (my - last_click_y < 6) && (last_click_y - my < 6);
	last_click_ms = now;
	last_click_x = mx;
	last_click_y = my;

	if (start_is_open()) {
		let_go = 1;
		if (start_press(mx, my, 0))
			return;
		start_hide();
		r = rail_at(mx, my);
		if (r >= 0 && r != NRAIL)	/* on to the next thing */
			bar_press(r);
		return;
	}
	if (quick_is_open()) {
		let_go = 1;
		if (quick_press(mx, my))
			return;
		quick_hide();
		r = rail_at(mx, my);
		if (r >= 0 && r != NRAIL + 1 + PILL_STATUS)
			bar_press(r);
		return;
	}
	if (sheet_open) {
		int hit = sheet_at(mx, my);

		sheet_open = 0;
		gui_invalidate();
		if (hit >= 0 && sheet[hit].fn)
			sheet[hit].fn();
		return;
	}

	if (notice_press(mx, my))
		return;
	if (!NEW_LOOK && ui_hit(mx, my, RAIL_X, RAIL_Y, RAIL_W,
				RAIL_TOP - 4)) {
		app_search();			/* the mark at the top */
		return;
	}

	r = rail_at(mx, my);
	if (r >= 0) {
		bar_press(r);
		return;
	}
	if (on_bar(mx, my))
		return;

	idx = win_index_at(mx, my);
	if (idx < 0)
		return;				/* bare desktop */

	{
		struct window *w = zorder[idx];
		int e;

		win_focus(w);

		/* Alt and a drag moves a window from anywhere inside it.
		 * The header is a small target on a window that is mostly
		 * content, and it is sometimes entirely off the top of
		 * the screen. */
		if (kbd_alt_held() && !w->maximised && !w->full) {
			drag_mode = DRAG_MOVE;
			drag_win = w;
			drag_dx = mx - w->x;
			drag_dy = my - w->y;
			return;
		}

		e = edges_at(w, mx, my);
		if (e && my >= w->y - EDGE_BAND) {
			drag_mode = DRAG_SIZE;
			drag_win = w;
			drag_edges = e;
			drag_dx = mx;
			drag_dy = my;
			drag_ox = w->x; drag_oy = w->y;
			drag_ow = w->w; drag_oh = w->h;
			return;
		}

		if (my < w->y) {		/* title bar */
			int c, cx, cy, cw, ch, hit = -1;

			for (c = 0; c < 3; c++) {
				ctl_rect(w, c, &cx, &cy, &cw, &ch);
				if (ui_hit(mx, my, cx, cy, cw, ch)) {
					hit = c;
					break;
				}
			}
			if (hit == 0) {
				w->minimised = 1;
				gui_invalidate();
				return;
			}
			if (hit == 1) {
				win_maximise(w);
				return;
			}
			if (hit == 2) {
				win_request_close(w);
				return;
			}
			if (dbl) {
				if (cfg(S_DBLCLICK) == 1)
					w->minimised = 1;
				else
					win_maximise(w);
				gui_invalidate();
				return;
			}
			/* Dragging a maximised window by its header takes
			 * it back to its old size, under the pointer --
			 * the usual way to undo a snap. */
			if (w->maximised) {
				int ax, ay, aw, ah;

				work_area(&ax, &ay, &aw, &ah);
				win_maximise(w);		/* restore */
				w->x = mx - w->w / 2;
				w->y = ay + HEADER_H / 2;
				win_clamp(w);
			}
			drag_mode = DRAG_MOVE;
			drag_win = w;
			drag_dx = mx - w->x;
			drag_dy = my - w->y;
			snap_zone = SNAP_NONE;
			return;
		}

		if (w->click) {
			held = w;
			w->click(w, mx - w->x, my - w->y, 1, dbl);
		}
	}
}

static void handle_release(int mx, int my)
{
	struct window *w = win_front();

	if (let_go) {
		let_go = 0;
		quick_release();
		return;
	}
	if (drag_mode == DRAG_MOVE && drag_win && snap_zone != SNAP_NONE) {
		struct window *d = drag_win;

		/* Remember where it came from, so the maximise control
		 * and a drag off the edge both have somewhere to put it
		 * back to. */
		d->rx = drag_ox ? drag_ox : d->x;
		d->ry = d->y;
		d->rw = d->w;
		d->rh = d->h;

		if (snap_zone == SNAP_MAX) {
			d->maximised = 0;
			d->snapped = 0;
			win_maximise(d);
		} else {
			snap_rect(snap_zone, &d->x, &d->y, &d->w, &d->h);
			d->maximised = 0;
			d->snapped = 1;
			win_clamp(d);
		}
		gui_invalidate();
	}
	snap_zone = SNAP_NONE;

	if (bare_win) {
		struct window *b = bare_win;

		bare_win = NULL;
		if (b->used)
			gui_damage_win(b);
	}
	drag_mode = DRAG_NONE;
	drag_win = NULL;
	/* A window that follows the pointer hears that it was let go
	 * wherever that was; the others only of a click on themselves. */
	if (w && !w->minimised && w->click &&
	    ((w == held && w->motion) ||
	     (my >= w->y && ui_hit(mx, my, w->x, w->y, w->w, w->h))))
		w->click(w, mx - w->x, my - w->y, 0, 0);
	held = NULL;
}

static void handle_motion(int mx, int my)
{
	update_hover(mx, my);

	if (drag_mode == DRAG_NONE || !drag_win) {
		static struct window *over;
		struct window *w = win_front();

		/* The one that was in front has seen the last of the pointer,
		 * and may have a label up for what was under it. */
		if (over && over != w && over->used && over->hover)
			over->hover(over, -1, -1);
		over = w;
		if (w && w == held) {
			if (w->motion)
				w->motion(w, mx - w->x, my - w->y);
		} else if (w && w->hover) {
			w->hover(w, mx - w->x, my - w->y);
		}
		return;
	}

	gui_damage_win(drag_win);		/* where it was */
	/* The shadow is most of the work of moving a window, and nobody
	 * misses it on the way. It is back when the window is let go. */
	if (cpu_light())
		bare_win = drag_win;

	if (drag_mode == DRAG_MOVE) {
		int was = snap_zone;

		drag_win->snapped = 0;	/* moved by hand: no longer snapped */
		drag_win->x = mx - drag_dx;
		drag_win->y = my - drag_dy;

		snap_zone = snap_at(mx, my);
		if (snap_zone != was)
			gui_invalidate();	/* the preview changed */
	} else {
		int dx = mx - drag_dx, dy = my - drag_dy;

		drag_win->snapped = 0;	/* resized by hand, so not a half */

		/* Each edge moves its own side, measured from where the
		 * window was when it was grabbed. Working from the
		 * original geometry rather than the previous frame's is
		 * what stops a resize drifting when the pointer runs into
		 * the minimum size and comes back out of it. */
		if (drag_edges & EDGE_R)
			drag_win->w = drag_ow + dx;
		if (drag_edges & EDGE_B)
			drag_win->h = drag_oh + dy;
		if (drag_edges & EDGE_L) {
			int nw = drag_ow - dx;

			if (nw < drag_win->min_w)
				nw = drag_win->min_w;
			drag_win->x = drag_ox + (drag_ow - nw);
			drag_win->w = nw;
		}
		if (drag_edges & EDGE_T) {
			int nh = drag_oh - dy;

			if (nh < drag_win->min_h)
				nh = drag_win->min_h;
			drag_win->y = drag_oy + (drag_oh - nh);
			drag_win->h = nh;
		}
	}

	win_clamp(drag_win);
	gui_damage_win(drag_win);		/* and where it is */
}

/* ------------------------------------------------------------------ *
 * The loop
 * ------------------------------------------------------------------ */
/* Where the cursor was last actually drawn. File-scope because the
 * paint below is reachable from outside the event loop. */
static int draw_x = -1, draw_y = -1;

/* One frame: compose whatever is dirty and put it on the display.
 *
 * Lifted out of the event loop so that an application doing something
 * slow -- reading a big file, say -- can get its window
 * painted first instead of leaving a blank rectangle on screen. */
void gui_pump(void)
{
	if (dirty) {
		int ox = cursor_sx, oy = cursor_sy;

		/* Lift the cursor properly rather than forgetting it:
		 * with a partial repaint, compose() no longer paints
		 * over wherever it used to be. */
		cursor_hide();

		if (damage_full) {
			compose((struct rect){ 0, 0, fb_width(),
					       fb_height() });
			fb_bounds_reset();
			cursor_show(mouse_x(), mouse_y());
			fb_flush();
		} else {
			int i;

			for (i = 0; i < ndamage; i++)
				compose(damage[i]);
			fb_bounds_reset();
			cursor_show(mouse_x(), mouse_y());
			for (i = 0; i < ndamage; i++)
				fb_flush_rect(damage[i].x, damage[i].y,
					      damage[i].w, damage[i].h);
			/* The cursor moved pixels of its own, in both its
			 * old place and its new one. */
			if (ox >= 0)
				fb_flush_rect(ox, oy, CUR_W, CUR_H);
			fb_flush_rect(cursor_sx, cursor_sy, CUR_W, CUR_H);
		}

		dirty = 0;
		damage_full = 0;
		ndamage = 0;
		draw_x = mouse_x();
		draw_y = mouse_y();
	} else if (mouse_x() != draw_x || mouse_y() != draw_y ||
		   cursor_now() != cursor_shape) {
		int ox = cursor_sx, oy = cursor_sy;

		cursor_hide();
		if (ox >= 0)
			fb_flush_rect(ox, oy, CUR_W, CUR_H);
		draw_x = mouse_x();
		draw_y = mouse_y();
		cursor_show(draw_x, draw_y);
		fb_flush_rect(cursor_sx, cursor_sy, CUR_W, CUR_H);
	} else if (!proc_busy()) {
		hlt();
	}
}

/* Keys as they go down and up, for the window in front if it wants them. */
static void presses(void)
{
	static struct window *had;
	struct window *w = start_is_open() || quick_is_open() || sheet_open ||
			   lock_on() ? NULL : win_front();
	int k, down;

	if (had != w) {
		if (had && had->used && had->press)
			had->press(had, 0, 0);
		had = w;
	}
	/* What goes with Alt is for the desktop. */
	while ((k = kbd_press(&down)) != 0)
		if (w && w->press && !(down && kbd_alt_held() &&
				       k != KEY_P_ALT))
			w->press(w, k, down);
}

/* The menus go, and so does whatever the pointer was holding. */
void gui_put_down(void)
{
	start_hide();
	quick_hide();
	desks_hide();
	sheet_open = 0;
	gui_carry(NULL, 0);
	snap_zone = SNAP_NONE;
	drag_mode = DRAG_NONE;
	drag_win = bare_win = held = NULL;
	let_go = 0;
	cursor_want = CUR_ARROW;
}

void gui_run(void)
{
	u8  last_btn = 0;
	int last_mx = -1, last_my = -1;
	u32 last_clock = 0, last_fs = 0;
	int last_min = -1, last_day = 0, last_caps = 0;
	u32 usb_check_at = timer_ms() + USB_CHECK_MS;
	int usb_checked = 0;

	running = 1;
	fs_moved = file_moved;
	rail_count();
	rail_layout();

	/* Start the mark before anything else the desktop does, so that
	 * it is already moving while the first panel is being built. */
	logo_next = timer_ms() + LOGO_STEP_MS;
	gui_invalidate();
	gui_pump();

	if (limited()) {		/* something that moves, to begin with */
		struct window *w;

		app_clock();
		w = win_front();
		if (w && fb_width() > 900) {
			w->x = fb_width() - w->w - 40;
			w->y = HEADER_H + 40;
		}
	}
	app_terminal();
	if (first_run && !limited())
		app_welcome();
	/* The page draws from here on, and steers the pointer by these. */
	say_layout();
	if (limited())
		kprintf("[orvix] desktop ready\n");

	for (;;) {
		int key, ex, ey, wheel;
		u8  ebtn;
		u32 secs = timer_ms() / 1000;

		/* USB input is polled, not interrupt-driven, so this is
		 * where a USB keyboard or mouse actually gets read. */
		usb_poll();
		net_poll();
		http_tidy();
		update_poll();
		store_poll();

		presses();
		while ((key = kbd_poll()) != 0) {
			struct window *w = win_front();

			lock_touch();
			if (lock_on()) {
				lock_key(key);
				continue;
			}
			if (key & KEY_ALT) {
				gui_shortcut(key & ~KEY_ALT);
				continue;
			}
			if (start_is_open()) {
				start_key(key);
				continue;
			}
			if (quick_is_open()) {
				if (quick_key(key))
					continue;
				quick_hide();	/* for the window, then */
			}
			if (sheet_open && sheet_key(key))
				continue;
			if (w && w->key)
				w->key(w, key);
		}

		/* Every packet is consumed, so no press or release is lost
		 * even when a frame took longer than the click. */
		while (mouse_poll(&ex, &ey, &ebtn)) {
			u8 pressed  = (u8)(ebtn & ~last_btn);
			u8 released = (u8)(last_btn & ~ebtn);

			lock_touch();
			if (lock_on()) {
				if (pressed & MOUSE_LEFT &&
				    !notice_press(ex, ey))
					lock_press(ex, ey);
				last_btn = ebtn;
				last_mx = ex;
				last_my = ey;
				continue;
			}
			if (ex != last_mx || ey != last_my)
				handle_motion(ex, ey);
			if (pressed & MOUSE_LEFT)
				handle_press(ex, ey);
			if ((pressed & MOUSE_RIGHT) && start_is_open())
				start_press(ex, ey, 1);
			if (released & MOUSE_LEFT)
				handle_release(ex, ey);

			last_btn = ebtn;
			last_mx = ex;
			last_my = ey;
		}

		wheel = mouse_take_wheel();
		if (wheel)
			lock_touch();
		if (wheel && !lock_on()) {
			struct window *w = win_front();

			if (start_is_open())
				start_wheel(wheel);
			else if (w && w->wheel)
				w->wheel(w, wheel);
		}

		/* Stepped here rather than on a window tick: the point is
		 * to show whether THIS loop is still turning. */
		lock_poll();
		notice_poll();
		start_poll();
		desks_poll();
		if (logo_tick())
			damage_mark();

		/* Once, five seconds in. */
		if (!usb_checked && (s32)(timer_ms() - usb_check_at) >= 0) {
			usb_checked = 1;
			if (usb_input_missing())
				app_terminal_command(
					"No USB input after 5 seconds. "
					"Running 'usb' to say why:", "usb");
		}

		/* Animated windows. Each one asks for its own interval, so
		 * a game at 10 fps does not make the clock redraw ten times
		 * a second as well. */
		{
			u32 now = timer_ms();
			int i;

			for (i = 0; i < WIN_MAX; i++) {
				struct window *w = &wins[i];

				if (!w->used || !w->tick || !w->tick_ms)
					continue;
				if ((w->minimised || w->desk != desk) &&
				    !w->background)
					continue;
				if ((s32)(now - w->tick_at) < 0)
					continue;
				w->tick_at = now + w->tick_ms;
				w->tick(w);
			}
		}

		/* The mark for caps lock. The keyboard driver sets it, and
		 * no event for it ever gets here. Nor of the network. */
		if (NEW_LOOK) {
			if (pills_changed()) {
				damage_bar();
				if (quick_is_open())
					gui_invalidate();
			}
		} else if (last_caps != kbd_caps()) {
			last_caps = kbd_caps();
			damage_mark();
		}

		proc_poll();

		/* Files came, went or grew: any window may be showing them. */
		if (last_fs != vol_changes()) {
			last_fs = vol_changes();
			gui_invalidate();
		}

		if (secs != last_clock) {
			struct rtc_time t;

			last_clock = secs;
			clock_poll();
			rtc_read(&t);
			if (t.min != last_min) {
				last_min = t.min;
				if (NEW_LOOK)
					damage_bar();
				else if (t.day != last_day)	/* Calendar */
					gui_damage(RAIL_X, RAIL_Y, RAIL_W,
						   RAIL_H);
				else
					gui_damage(RAIL_X, RAIL_Y + RAIL_H - 60,
						   RAIL_W, 60);
				if (!win_front())
					gui_damage(DESK_X, 0, DESK_W, NEW_LOOK ?
						   DESK_H : IDLE_Y + IDLE_H);
				last_day = t.day;
			}
			/* Anything changed on the filesystem gets written
			 * out here, once the changes have stopped coming. */
			vol_tick();
		}

		gui_pump();
	}
}
