/* Orvix OS - several desktops, seen small
 *
 * A window is on one of four desktops, and the screen shows one of them.
 * Which, is a number in the window (gui.c looks at it wherever it looks at
 * what is on the screen). This draws all four as little screens with their
 * windows on them: over the dock for a moment after going to another, and
 * in the quick settings, where a window can be dragged from one to another.
 */
#include "gui.h"
#include "desks.h"

#define GAP   10
#define SHOW  1300			/* how long it stays, in ms */
#define SLIDE 160
#define HUD_W (DESKS * (MINI_W + GAP) - GAP + 28)
#define HUD_H (MINI_H + 28)

static u32 since;
static int shown, came_from;
static struct window *carried;		/* by the pointer, from here to there */
static int at_x, at_y;

/* Where a window is on a little screen that begins at x, y. */
static void small(const struct window *w, int x, int y, struct rect *r)
{
	int W = fb_width(), H = fb_height(), top = w->full ? 0 : HEADER_H;
	int x0 = w->x < 0 ? 0 : w->x, y0 = w->y - top < 0 ? 0 : w->y - top;
	int x1 = w->x + w->w > W ? W : w->x + w->w;
	int y1 = w->y + w->h > H ? H : w->y + w->h;

	r->x = x + x0 * MINI_W / W;
	r->y = y + y0 * MINI_H / H;
	r->w = (x1 - x0) * MINI_W / W;
	r->h = (y1 - y0) * MINI_H / H;
	if (r->w < 6)
		r->w = 6;
	if (r->h < 5)
		r->h = 5;
}

static void draw_small(const struct window *w, const struct rect *r)
{
	fb_round_rect_aa(r->x - 1, r->y - 1, r->w + 2, r->h + 2, 4, C_BLACK,
			 90);
	fb_round_rect_aa(r->x, r->y, r->w, r->h, 3, w->dark ? C_DWIN : C_WIN,
			 255);
	fb_fill(r->x + 3, r->y + 2, r->w > 14 ? 8 : r->w - 6, 1, C_ACCENT);
}

/* All of them in a row from x, y. The frame of the one that is shown is a
 * little further along if it is still on its way. */
void desks_draw(int x, int y, int lit)
{
	struct window *w;
	struct rect r;
	int i, k, fx = x + gui_desk() * (MINI_W + GAP);
	int t = (int)(timer_ms() - since);

	if (shown && t < SLIDE)
		fx += (came_from - gui_desk()) * (MINI_W + GAP) *
		      (SLIDE - t) / SLIDE;
	fb_round_rect_aa(fx - 4, y - 4, MINI_W + 8, MINI_H + 8, 11, C_ACCENT,
			 255);
	fb_round_rect_aa(fx - 2, y - 2, MINI_W + 4, MINI_H + 4, 9, C_WIN, 255);
	for (i = 0; i < DESKS; i++) {
		int dx = x + i * (MINI_W + GAP);

		wall_sample(cfg(S_WALL), dx, y, MINI_W, MINI_H, 7);
		for (k = 0; (w = gui_window(k)) != NULL; k++) {
			if (w->desk != i || w->minimised || w == carried)
				continue;
			small(w, dx, y, &r);
			draw_small(w, &r);
		}
		if (i == lit)
			fb_round_frame_aa(dx, y, MINI_W, MINI_H, 7, C_WHITE,
					  200, 2);
	}
	if (carried) {
		small(carried, 0, 0, &r);
		r.x = at_x - r.w / 2;
		r.y = at_y - r.h / 2;
		draw_small(carried, &r);
	}
}

/* Which one is at mx, my: -1 for none. */
int desks_at(int x, int y, int mx, int my)
{
	int i;

	for (i = 0; i < DESKS; i++)
		if (ui_hit(mx, my, x + i * (MINI_W + GAP) - GAP / 2, y - 4,
			   MINI_W + GAP, MINI_H + 8))
			return i;
	return -1;
}

/* The pointer goes down on them, moves about, and comes up. */
void desks_press(int x, int y, int mx, int my)
{
	struct window *w;
	struct rect r;
	int i = desks_at(x, y, mx, my), k;

	carried = NULL;
	at_x = mx;
	at_y = my;
	if (i < 0)
		return;
	for (k = 0; (w = gui_window(k)) != NULL; k++) {
		if (w->desk != i || w->minimised)
			continue;
		small(w, x + i * (MINI_W + GAP), y, &r);
		if (ui_hit(mx, my, r.x, r.y, r.w, r.h))
			carried = w;	/* the last is the topmost */
	}
	if (!carried)
		gui_desk_go(i);
}

int desks_drag(int mx, int my)
{
	at_x = mx;
	at_y = my;
	return carried != NULL;
}

void desks_release(int x, int y)
{
	struct window *w = carried;
	int i = desks_at(x, y, at_x, at_y);

	carried = NULL;
	if (!w || !w->used || i < 0)
		return;
	if (i == w->desk)		/* a click, then */
		gui_desk_go(i);
	else
		gui_desk_send(w, i);
}

int desks_in_use(void)
{
	struct window *w;
	int k;

	for (k = 0; (w = gui_window(k)) != NULL; k++)
		if (w->desk)
			return 1;
	return gui_desk() != 0;
}

/* ------------------------------------------------------------------ *
 * Over the dock, for a moment
 * ------------------------------------------------------------------ */
void desks_rect(struct rect *r)
{
	*r = (struct rect){ (fb_width() - HUD_W) / 2,
			    (NEW_LOOK ? DOCK_Y : fb_height()) - HUD_H - 24,
			    HUD_W, shown ? HUD_H : 0 };
	if (!shown)
		r->w = 0;
}

static void repaint(void)
{
	struct rect r;

	desks_rect(&r);
	if (r.w)
		gui_damage(r.x - 30, r.y - 30, r.w + 60, r.h + 60);
}

void desks_show(int from)
{
	came_from = from;
	since = timer_ms();
	shown = 1;
	repaint();
}

void desks_hide(void)
{
	repaint();
	shown = 0;
}

void desks_poll(void)
{
	static int sliding;
	u32 t = timer_ms() - since;

	if (!shown)
		return;
	if (t > SHOW) {
		desks_hide();
	} else if (t < SLIDE || sliding) {
		sliding = t < SLIDE;
		repaint();
	}
}

void desks_draw_hud(void)
{
	struct rect r;

	desks_rect(&r);
	if (!r.w)
		return;
	if (cfg(S_SHADOWS))
		fb_shadow(r.x, r.y, r.w, r.h, 20, 22, 8);
	fb_frost(r.x, r.y, r.w, r.h, 20, C_WIN, 205);
	fb_round_frame_aa(r.x, r.y, r.w, r.h, 20, C_SEP, 255, 1);
	desks_draw(r.x + 14, r.y + 14, -1);
}
