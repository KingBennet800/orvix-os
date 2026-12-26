/* Orvix OS - the Start menu
 *
 * The Orvix mark is three strokes: a long one in the accent colour, a
 * short one, a long one. Pressed, they come off the dock and unfold into
 * three slabs of the same shape: the first is where you type, the short one
 * in the middle has the applications in it, and the last one is about the
 * machine. Nothing holds them together but the way they are placed, and the
 * desktop shows between them.
 *
 * Every application is here, whether the dock keeps it or not. "Edit dock"
 * says which it keeps. If they are too many for the screen, the slab scrolls,
 * a row at a time.
 */
#include "gui.h"
#include "lock.h"
#include "find.h"
#include "start.h"
#include "store.h"
#include "update.h"

#define ST_BAR   52			/* how high the long ones are */
#define ST_GAP   10
#define ST_INSET 24			/* the short one is shorter by this */
#define ST_R     20
#define ST_PAD   10
#define ST_LABEL 24
#define ST_MS    190
#define ST_MOST  (20 + STORE_MAX)

static int is_open, editing;
static int sel = -1;			/* an application, or after them a
					 * button */
static int unfolding;
static u32 since;
static struct search s;

static struct rect slab[3];
static int cell_w, cell_h, cols, labels, n;
static int roll, roll_most;		/* rows that are above the first shown */
static struct { u8 id, col, row; int x, y; } cell[ST_MOST];

static const char *const group_name[] = { "work", "play", "computer" };

static const char *const words[] = { "Edit dock", "Lock", "Tidy up", "Updates",
				     "Restart", "Shut down" };
#define BUTTONS (editing ? 1 : 6)

int start_is_open(void) { return is_open; }

/* How many rows it takes, and where everything goes. */
static int place(int c, int with_labels)
{
	int i, row = 0, col = 0, last = -1;

	n = 0;
	for (i = 0; i < rail_entries() && n < ST_MOST; i++) {
		if (!rail_entry(i))
			continue;
		if (col == c || (with_labels && last >= 0 &&
				 rail_group(i) != last)) {
			row++;
			col = 0;
		}
		last = rail_group(i);
		cell[n].id = (u8)i;
		cell[n].col = (u8)col++;
		cell[n++].row = (u8)row;
	}
	cols = c;
	labels = with_labels;
	return row + 1;
}

/* Is there room for a row this far down? Its name may be cut off no more
 * than the application itself. */
static int shows(int y)
{
	return y >= slab[1].y && y + cell_h <= slab[1].y + slab[1].h;
}

static int row_y(int row)		/* with its name, if it has one */
{
	int i;

	for (i = 0; i < n && cell[i].row != row; i++)
		;
	return i == n ? 0 : cell[i].y - (!i || rail_group(cell[i].id) !=
					 rail_group(cell[i - 1].id) ?
					 ST_LABEL : 0);
}

/* Move all of them up, by as many rows as have been scrolled past. */
static void scroll(int rows)
{
	int top = slab[1].y + ST_PAD, i, by;
	int last = row_y(rows - 1);

	for (roll_most = 0; roll_most < rows - 1 && last + cell_h + ST_LABEL -
	     row_y(roll_most) > slab[1].h - ST_PAD * 2; roll_most++)
		;
	if (roll > roll_most)
		roll = roll_most;
	if (roll < 0)
		roll = 0;
	by = row_y(roll) - top;
	for (i = 0; i < n; i++)
		cell[i].y -= by;
}

static void layout(void);

/* So that the chosen one can be seen. */
static void follow(void)
{
	if (sel < 0 || sel >= n || !roll_most)
		return;
	while (roll > cell[sel].row)
		roll--;
	for (layout(); !shows(cell[sel].y) && roll < roll_most; layout())
		roll++;
}

static void layout(void)
{
	int many = store_have() > 24;		/* they get a wider one */
	int W = many ? 860 : 620, x, i, c, l, rows = 1, room, last = -1, y;

	if (W > fb_width() - 24)
		W = fb_width() - 24;
	x = (fb_width() - W) / 2;

	slab[2] = (struct rect){ x, DOCK_Y - ST_GAP - ST_BAR, W, ST_BAR };
	room = slab[2].y - ST_GAP * 2 - ST_BAR - 12 - ST_PAD * 2;

	/* The roomiest way that fits on this screen. */
	cell_h = 0;
	for (l = 1; l >= 0 && cell_h < 72; l--)
		for (c = many ? W / 90 : 6; c <= (many ? W / 78 : 8) &&
		     cell_h < 72; c++) {
			rows = place(c, l);
			cell_h = (room - (l ? 3 * ST_LABEL : 0)) / rows;
		}
	if (cell_h > 84)
		cell_h = 84;
	roll_most = 0;
	if (cell_h < 60) {			/* too many: it scrolls */
		cell_h = 78;
		rows = place(many ? W / 86 : 7, 1);
		roll_most = 1;
	}
	cell_w = (W - ST_INSET * 2 - ST_PAD * 2) / cols;

	i = rows * cell_h + ST_PAD * 2 + (labels ? 3 * ST_LABEL : 0);
	if (roll_most)
		i = room + ST_PAD * 2;
	slab[1] = (struct rect){ x + ST_INSET, slab[2].y - ST_GAP - i,
				 W - ST_INSET * 2, i };
	slab[0] = (struct rect){ x, slab[1].y - ST_GAP - ST_BAR, W, ST_BAR };

	y = slab[1].y + ST_PAD;
	for (i = 0; i < n; i++) {
		int g = rail_group(cell[i].id);

		if (labels && g != last)
			y += ST_LABEL;
		last = g;
		cell[i].x = slab[1].x + ST_PAD + cell[i].col * cell_w;
		cell[i].y = y + cell[i].row * cell_h;
	}
	if (roll_most)
		scroll(rows);
	else
		roll = 0;
}

static int found_rows(void)
{
	return (slab[1].h - ST_PAD * 2) / SE_ROW;
}

static int typing(void) { return s.text[0] != '\0'; }

/* The first is by itself on the left, the others end on the right. */
static void button_rect(int i, struct rect *r)
{
	const struct rect *b = &slab[2];
	int k;

	r->h = 32;
	r->y = b->y + (b->h - r->h) / 2;
	r->x = b->x + b->w - ST_PAD;
	if (!i) {
		r->w = fb_text_wf(editing ? "Done" : words[0], FONT_UI) + 28;
		r->x = editing ? r->x - r->w : b->x + ST_PAD;
		return;
	}
	for (k = 5; k >= i; k--) {
		r->w = fb_text_wf(words[k], FONT_UI) + 28;
		r->x -= r->w + (k < 5 ? 6 : 0);
	}
}

void start_rect(struct rect *r)
{
	r->x = r->y = r->w = r->h = 0;
	if (!is_open)
		return;
	*r = (struct rect){ slab[0].x, slab[0].y, slab[0].w,
			    slab[2].y + slab[2].h - slab[0].y };
	if (unfolding)			/* and as far as the mark */
		r->h = DOCK_Y + DOCK_H - r->y;
}

static void repaint(void)
{
	struct rect r;

	start_rect(&r);
	gui_damage(r.x - 32, r.y - 32, r.w + 64, r.h + 64);
}

void start_show(void)
{
	if (is_open) {
		editing = 0;
		repaint();
		return;
	}
	is_open = 1;
	editing = 0;
	sel = -1;
	roll = 0;
	s.text[0] = '\0';
	s.n = 0;
	unfolding = !cpu_light();
	since = timer_ms();
	layout();
	gui_invalidate();
}

void start_hide(void)
{
	if (is_open)
		gui_invalidate();
	is_open = 0;
}

void start_poll(void)
{
	if (!is_open || !unfolding)
		return;
	repaint();
	if (timer_ms() - since >= ST_MS)
		unfolding = 0;
}

/* ------------------------------------------------------------------ *
 * Drawing
 * ------------------------------------------------------------------ */
static int between(int a, int b, int t)
{
	return a + (b - a) * t / 256;
}

/* On the way from the strokes of the mark to where they are going. */
static void draw_unfolding(void)
{
	int t = (int)(timer_ms() - since) * 256 / ST_MS, k;

	if (t > 256)
		t = 256;
	t = 256 - t;			/* fast at first, and then gently */
	t = 256 - t * t / 256 * t / 256;
	for (k = 2; k >= 0; k--) {
		struct rect a;
		const struct rect *b = &slab[k];
		int w, h;

		dock_stroke(k, &a);
		w = between(a.w, b->w, t);
		h = between(a.h, b->h, t);
		fb_round_rect_aa(between(a.x, b->x, t), between(a.y, b->y, t),
				 w, h, h / 2 < ST_R ? h / 2 : ST_R,
				 k ? rgb_mix(C_TEXT_2, C_WIN, t, 256) :
				 rgb_mix(C_ACCENT, C_FILL, t, 256),
				 k ? 235 : 255);
	}
}

static void draw_top(void)
{
	const struct rect *b = &slab[0];
	int x = b->x + 18, y = b->y + (ST_BAR - UI_LINE) / 2;
	int cy = b->y + ST_BAR / 2;

	fb_round_rect_aa(b->x, b->y, b->w, b->h, ST_R, C_FILL, 255);
	fb_round_frame_aa(x, cy - 8, 14, 14, 7, C_WHITE, 255, 2);
	fb_line(x + 12, cy + 4, x + 17, cy + 9, 2, C_WHITE, 255);
	x += 32;
	fb_text_f(x, y, s.text, FONT_UI_BOLD, C_WHITE);
	if (!typing())
		fb_text_f(x + 6, y, "Type to find an app, a file, a setting, "
			  "or do a sum", FONT_UI, C_WHITE);
	fb_fill(x + fb_text_wf(s.text, FONT_UI_BOLD) + 1, y, 2, UI_LINE,
		C_WHITE);
}

static void draw_slab(int k)
{
	const struct rect *b = &slab[k];

	fb_frost(b->x, b->y, b->w, b->h, ST_R, C_WIN, 215);
	fb_round_frame_aa(b->x, b->y, b->w, b->h, ST_R, C_SEP, 255, 1);
}

/* Whether the dock keeps it: a tick, or room for one. */
static void draw_badge(int x, int y, int on)
{
	fb_circle(x, y, 11, C_WIN, 255);
	if (on) {
		fb_circle(x, y, 9, C_FILL, 255);
		fb_line(x - 4, y, x - 1, y + 3, 2, C_WHITE, 255);
		fb_line(x - 1, y + 3, x + 4, y - 3, 2, C_WHITE, 255);
	} else {
		fb_round_frame_aa(x - 9, y - 9, 18, 18, 9, C_TEXT_3, 255, 2);
		fb_fill(x - 4, y - 1, 8, 2, C_TEXT_3);
		fb_fill(x - 1, y - 4, 2, 8, C_TEXT_3);
	}
}

static void draw_apps(void)
{
	int i, last = -1, size = cell_h - 32, r;

	if (size > 46)
		size = 46;
	if (size < 22)
		size = 22;
	for (i = 0; i < n; i++) {
		int id = cell[i].id, g = rail_group(id);
		int x = cell[i].x, y = cell[i].y, cx = x + cell_w / 2;
		const char *name = rail_entry(id);
		int gap = (cell_h - size - UI_LINE) / 2, w;

		if (labels && g != last && g >= 0 && g < 3 &&
		    (!roll_most || (y - ST_LABEL >= slab[1].y && shows(y))))
			ui_eyebrow(slab[1].x + ST_PAD + 12, y - ST_LABEL + 8,
				   group_name[g], C_TEXT_3);
		last = g;
		if (!name || (roll_most && !shows(y)))
			continue;
		if (i == sel)
			fb_round_rect_aa(x + 2, y + 1, cell_w - 4, cell_h - 2,
					 12, C_ACCENT, 40);
		rail_tile(id, cx, y + gap + size / 2, size, kept_back(name));
		w = fb_text_wf(name, FONT_UI);
		if (w > cell_w - 6)
			w = cell_w - 6;
		ui_text_fit(cx - w / 2, y + gap + size + 1, w + 1, name,
			    FONT_UI, C_TEXT);
		if (editing)
			draw_badge(cx + size / 2, y + gap + 3,
				   dock_keeps(id));
	}
	if (roll_most) {
		r = cell[n - 1].row + 1;
		ui_scrollbar(slab[1].x + slab[1].w - 15, slab[1].y + ST_PAD,
			     slab[1].h - ST_PAD * 2, roll, r, r - roll_most);
	}
}

static void draw_found(void)
{
	const struct rect *b = &slab[1];
	int i, rows = found_rows();

	for (i = 0; i < rows && s.top + i < s.n; i++)
		se_draw_row(&s.hit[s.top + i], b->x + ST_PAD,
			    b->y + ST_PAD + i * SE_ROW, b->w - ST_PAD * 2 - 8,
			    s.top + i == s.sel);
	ui_scrollbar(b->x + b->w - 15, b->y + ST_PAD, rows * SE_ROW, s.top,
		     s.n, rows);
}

static void draw_bottom(void)
{
	const struct rect *b = &slab[2];
	struct rect r;
	int i;

	if (editing)
		ui_text_fit(b->x + 20, b->y + (ST_BAR - UI_LINE) / 2,
			    b->w - 130, "Click an app to keep it on the dock, "
			    "or to take it off", FONT_UI, C_TEXT_2);
	for (i = 0; i < BUTTONS; i++) {
		int on = !typing() && sel == n + i;

		button_rect(i, &r);
		ui_button(r.x, r.y, r.w, r.h, editing ? "Done" : words[i],
			  0, 1, editing || on ? BTN_PRIMARY : BTN_NORMAL);
		if (!editing && i == 3 && update_pending())
			fb_circle(r.x + r.w - 8, r.y + 7, 4, C_ACCENT, 255);
	}
}

void start_draw(void)
{
	int k;

	if (!is_open)
		return;
	layout();			/* one may have come or gone */
	if (unfolding) {
		draw_unfolding();
		return;
	}
	for (k = 0; k < 3 && cfg(S_SHADOWS); k++)
		fb_shadow(slab[k].x, slab[k].y, slab[k].w, slab[k].h, ST_R,
			  22, 8);
	draw_top();
	draw_slab(1);
	draw_slab(2);
	if (typing())
		draw_found();
	else
		draw_apps();
	draw_bottom();
}

/* ------------------------------------------------------------------ *
 * What is done with it
 * ------------------------------------------------------------------ */
static void choose_found(int i)
{
	struct hit h;
	char w[SE_WORDS];

	if (i < 0 || i >= s.n)
		return;
	h = s.hit[i];
	strcpy(w, s.text);
	start_hide();			/* first: it may ask something */
	se_open(&h, w);
}

static void choose(int i)
{
	if (i < 0)
		return;
	if (i < n) {
		if (editing) {
			dock_keep(cell[i].id, !dock_keeps(cell[i].id));
			return;
		}
		i = cell[i].id;
		start_hide();
		rail_reveal(i);
		return;
	}
	i -= n;
	if (editing || !i) {
		editing = !editing;
		sel = -1;
		repaint();
		return;
	}
	start_hide();
	switch (i) {
	case 1: lock_now();     break;
	case 2: gui_tidy();     break;
	case 3: app_updates();  break;
	case 4: sys_restart();  break;
	case 5: sys_shutdown(); break;
	}
}

/* The nearest one in the next row there is, up or down. */
static int beside(int from, int dir)
{
	int i, best = -1, row = from < n ? cell[from].row : 255;
	int want = from < n ? cell[from].col : 0, d, least = 99, next = -1;

	for (i = 0; i < n; i++)			/* the row, first */
		if (dir > 0 ? cell[i].row > row &&
			      (next < 0 || cell[i].row < next)
			    : cell[i].row < row && cell[i].row >= next)
			next = cell[i].row;
	for (i = 0; i < n && next >= 0; i++) {
		if (cell[i].row != next)
			continue;
		d = cell[i].col - want;
		if (d < 0)
			d = -d;
		if (d < least) {
			least = d;
			best = i;
		}
	}
	return best;
}

void start_key(int key)
{
	int all = n + BUTTONS, to;

	unfolding = 0;
	switch (key) {
	case 27:
		if (typing()) {
			s.text[0] = '\0';
			sel = -1;
		} else if (editing) {
			editing = 0;
			sel = -1;
		} else {
			start_hide();
			return;
		}
		break;
	case '\n':
		if (typing())
			choose_found(s.sel);
		else
			choose(sel);
		return;
	case KEY_UP:
	case KEY_DOWN:
		if (typing()) {
			se_step(&s, key == KEY_UP ? -1 : 1, found_rows());
			break;
		}
		if (sel < 0) {
			sel = key == KEY_UP ? n : 0;
			break;
		}
		if (key == KEY_DOWN && sel >= n)
			break;
		to = beside(sel, key == KEY_UP ? -1 : 1);
		if (to >= 0)
			sel = to;
		else if (key == KEY_DOWN)
			sel = n;		/* the buttons */
		break;
	case '\t':
	case KEY_RIGHT:
		if (!typing())
			sel = (sel + 1) % all;
		break;
	case KEY_LEFT:
		if (!typing())
			sel = sel <= 0 ? all - 1 : sel - 1;
		break;
	default:
		if (!se_type(&s, key))
			return;
		editing = 0;
		sel = -1;
		break;
	}
	if (!typing())
		follow();
	repaint();
}

/* What is there: an application or a button, or a line of what was found.
 * -1 is none of them, -2 is not on it at all. */
static int at(int mx, int my)
{
	struct rect r;
	int i, on = 0;

	for (i = 0; i < 3; i++)
		on |= ui_hit(mx, my, slab[i].x, slab[i].y, slab[i].w,
			     slab[i].h);
	if (!on)
		return -2;
	for (i = 0; i < BUTTONS; i++) {
		button_rect(i, &r);
		if (ui_hit(mx, my, r.x, r.y, r.w, r.h))
			return n + i;
	}
	if (typing()) {
		i = (my - slab[1].y - ST_PAD) / SE_ROW;
		return my >= slab[1].y + ST_PAD && i < found_rows() &&
		       s.top + i < s.n ? s.top + i : -1;
	}
	for (i = 0; i < n; i++)
		if (ui_hit(mx, my, cell[i].x, cell[i].y, cell_w, cell_h) &&
		    (!roll_most || shows(cell[i].y)))
			return i;
	return -1;
}

void start_hover(int mx, int my)
{
	int i = at(mx, my);

	if (i < 0 || unfolding)
		return;
	if (typing()) {
		if (my > slab[2].y || i == s.sel)
			return;
		s.sel = i;
	} else {
		if (i == sel)
			return;
		sel = i;
	}
	repaint();
}

int start_press(int mx, int my, int right)
{
	int i = at(mx, my);

	if (i == -2)
		return 0;
	if (i < 0)
		return 1;
	if (typing() && my < slab[2].y) {
		if (!right)
			choose_found(i);
	} else if (right) {
		if (i < n)		/* without going through Edit dock */
			dock_keep(cell[i].id, !dock_keeps(cell[i].id));
	} else {
		if (typing()) {
			s.text[0] = '\0';
			if (i > n) {
				choose(i);
				return 1;
			}
		}
		choose(i);
	}
	return 1;
}

void start_wheel(int notches)
{
	int most = s.n - found_rows();

	if (!typing()) {
		if (!roll_most)
			return;
		roll -= notches;
		sel = -1;
		layout();
		repaint();
		return;
	}
	s.top -= notches;
	if (s.top > most)
		s.top = most;
	if (s.top < 0)
		s.top = 0;
	repaint();
}
