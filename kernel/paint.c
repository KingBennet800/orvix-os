/* Orvix OS - Paint
 *
 * Brushes, an eraser, a fill, and undo, on a picture that is kept as a PNG.
 *
 * A stroke is not painted on top of itself. What it has covered so far is
 * kept apart, a byte a pixel, and the canvas is mixed again from how it was
 * when the button went down: so its edges are smooth, and going over the
 * same place twice in one stroke does not thicken them.
 */
#include "gui.h"
#include "files.h"
#include "picture.h"

#define PT_W     600			/* a new drawing */
#define PT_H     380
#define PT_MAXW  1024			/* one that is opened */
#define PT_MAXH  768
#define PT_TOP   46
#define PT_BOT   44
#define PT_PAD   10
#define PT_UNDO  12
#define PT_SPARE 4096			/* KB of memory undo leaves alone */
#define OPAQUE   0xff000000u
#define PAPER    0xffffffffu

struct pt_pile { u32 *at[PT_UNDO]; int n; };

struct paint {
	int  cw, ch;
	u32 *px;			/* opaque, as fb_image() takes it */
	u32 *was;			/* the same before this stroke */
	u8  *cover;
	struct pt_pile undo, redo;
	int  tool, size, ink;
	int  drawing, pressed;
	int  lx, ly;			/* where the brush was, in 16ths */
	int  dirty, asking;
};

enum { B_OPEN, B_SAVE, B_SAVE_AS, B_UNDO, B_REDO, B_BRUSH, B_ERASER, B_FILL,
       B_CLEAR, PT_BTNS };
static const char *const pt_btn[PT_BTNS] = {
	"Open", "Save", "Save as", "Undo", "Redo", "Brush", "Eraser", "Fill",
	"Clear",
};

static const u8 pt_size[] = { 2, 5, 11, 22 };
static const u8 pt_dot[] = { 2, 4, 7, 11 };	/* as shown to pick from */
#define PT_SIZES 4

static const u32 pt_ink[] = {
	RGB(0x1c, 0x1c, 0x22), RGB(0x8a, 0x8d, 0x96), RGB(0xff, 0xff, 0xff),
	RGB(0xe0, 0x3a, 0x3e), RGB(0xf3, 0x8b, 0x2a), RGB(0xf7, 0xc9, 0x31),
	RGB(0x3a, 0xa8, 0x5a), RGB(0x2f, 0xb5, 0xc4), RGB(0x2f, 0x6b, 0xea),
	RGB(0x7a, 0x4f, 0xd6), RGB(0xe8, 0x6a, 0xb0), RGB(0x8a, 0x5a, 0x36),
};
#define PT_INKS ((int)(sizeof(pt_ink) / sizeof(pt_ink[0])))

static u32 pt_bytes(const struct paint *p)
{
	return (u32)p->cw * (u32)p->ch * 4;
}

/* ---- undo ----------------------------------------------------------- */
static void pile_pop0(struct paint *p, struct pt_pile *s)
{
	big_free(s->at[0], pt_bytes(p));
	s->n--;
	memmove(&s->at[0], &s->at[1], (size_t)s->n * sizeof(s->at[0]));
}

static void pt_keep(struct paint *p)
{
	u32 *c;

	while (p->redo.n)
		pile_pop0(p, &p->redo);
	while (p->undo.n && (p->undo.n >= PT_UNDO ||
			     mem_free_kb() < PT_SPARE + pt_bytes(p) / 1024))
		pile_pop0(p, &p->undo);
	c = big_alloc(pt_bytes(p));
	if (!c)
		return;			/* it can be drawn, not undone */
	copy32(c, p->px, pt_bytes(p) / 4);
	p->undo.at[p->undo.n++] = c;
}

static void pt_back(struct paint *p, struct pt_pile *from,
		    struct pt_pile *to)
{
	u32 *now = p->px;

	if (!from->n || p->drawing)
		return;
	p->px = from->at[--from->n];
	if (to->n >= PT_UNDO)
		pile_pop0(p, to);
	to->at[to->n++] = now;
	p->dirty = 1;
}

/* ---- drawing -------------------------------------------------------- */
static u32 mix(u32 a, u32 b, u32 t)		/* t of 255 of b */
{
	u32 rb, g;

	t += t >> 7;
	rb = (a & 0xff00ff) * (256 - t) + (b & 0xff00ff) * t;
	g = (a & 0x00ff00) * (256 - t) + (b & 0x00ff00) * t;
	return OPAQUE | (rb >> 8 & 0xff00ff) | (g >> 8 & 0x00ff00);
}

static int root(int v)
{
	int r = 0, b;

	for (b = 1 << 12; b; b >>= 1)
		if ((r + b) * (r + b) <= v)
			r += b;
	return r;
}

/* One piece of a stroke, no longer than 64 pixels so that everything here
 * fits in 32 bits. Coordinates are in 16ths of a pixel. */
static void pt_piece(struct paint *p, int ax, int ay, int bx, int by, int r)
{
	u32 ink = p->tool == B_ERASER ? PAPER : pt_ink[p->ink];
	int dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
	int in = r > 8 ? (r - 8) * (r - 8) : -1, out = (r + 8) * (r + 8);
	int x0 = ((ax < bx ? ax : bx) - r) / 16 - 1;
	int y0 = ((ay < by ? ay : by) - r) / 16 - 1;
	int x1 = ((ax > bx ? ax : bx) + r) / 16 + 1;
	int y1 = ((ay > by ? ay : by) + r) / 16 + 1;
	int x, y;

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= p->cw) x1 = p->cw - 1;
	if (y1 >= p->ch) y1 = p->ch - 1;
	for (y = y0; y <= y1; y++) {
		for (x = x0; x <= x1; x++) {
			int qx = x * 16 + 8 - ax, qy = y * 16 + 8 - ay;
			int along = qx * dx + qy * dy, d2, c, i;

			if (along >= len2 && len2) {
				qx -= dx;
				qy -= dy;
			} else if (along > 0) {
				u32 t = (u32)along * 1024 / (u32)len2;

				qx -= dx * (int)t / 1024;
				qy -= dy * (int)t / 1024;
			}
			d2 = qx * qx + qy * qy;
			if (d2 >= out)
				continue;
			c = d2 <= in ? 255 : (r + 8 - root(d2)) * 255 / 16;
			i = y * p->cw + x;
			if (c > 255)
				c = 255;
			if (c <= p->cover[i])
				continue;
			p->cover[i] = (u8)c;
			p->px[i] = mix(p->was[i], ink, (u32)c);
		}
	}
}

static int pt_radius(const struct paint *p)
{
	/* In 16ths: half the width. The eraser is twice as wide. */
	return pt_size[p->size] * (p->tool == B_ERASER ? 16 : 8);
}

static void pt_stroke(struct paint *p, int x, int y)
{
	int dx = x - p->lx, dy = y - p->ly, i, n;
	int fx = dx < 0 ? -dx : dx, fy = dy < 0 ? -dy : dy;
	int x0 = p->lx, y0 = p->ly;

	n = (fx > fy ? fx : fy) / 1024 + 1;
	for (i = 1; i <= n; i++) {
		int x1 = p->lx + dx * i / n, y1 = p->ly + dy * i / n;

		pt_piece(p, x0, y0, x1, y1, pt_radius(p));
		x0 = x1;
		y0 = y1;
	}
	p->lx = x;
	p->ly = y;
	p->dirty = 1;
}

/* How different two colours are, from 0 to 765. */
static int apart(u32 a, u32 b)
{
	int s, d = 0, k;

	for (s = 0; s < 24; s += 8) {
		k = (int)(a >> s & 255) - (int)(b >> s & 255);
		d += k < 0 ? -k : k;
	}
	return d;
}

static int alike(u32 a, u32 b) { return apart(a, b) < 90; }

/* The edge of a smooth line is a mix of the line and what it was drawn on.
 * Fill that with something else, and the old colour stays behind as a thin
 * seam: so the pixel `b`, next to one that was filled and with `c` behind
 * it, is mixed again with the new one in the same measure. */
static void pt_seam(struct paint *p, u32 b, u32 c, u32 from, u32 ink)
{
	int near = apart(p->px[b], from), rest = apart(p->px[b], p->px[c]);
	int all = apart(p->px[c], from);

	if (all < 30 || near + rest > all + 24)
		return;				/* it is no mix of the two */
	p->px[b] = mix(p->px[c], ink, (u32)(rest * 255 / (near + rest)));
	p->cover[b] = 2;
}

/* Everything of about this colour that hangs together. A pixel goes in the
 * queue once at most, so the queue is as long as the picture. */
static void pt_fill(struct paint *p, int x, int y)
{
	u32 ink = pt_ink[p->ink] | OPAQUE, n = 0, i = 0, from;
	u32 *q, w = (u32)p->cw, all = w * (u32)p->ch;

	from = p->px[(u32)y * w + (u32)x];
	if (from == ink)
		return;
	q = big_alloc(all * 4);
	if (!q)
		return;
	pt_keep(p);
	memset(p->cover, 0, all);
	q[n++] = (u32)y * w + (u32)x;
	p->cover[q[0]] = 1;
	while (i < n) {
		u32 at = q[i++], k, to[4];

		to[0] = at % w ? at - 1 : at;
		to[1] = at % w < w - 1 ? at + 1 : at;
		to[2] = at >= w ? at - w : at;
		to[3] = at + w < all ? at + w : at;
		p->px[at] = ink;
		for (k = 0; k < 4; k++)
			if (!p->cover[to[k]] && alike(p->px[to[k]], from)) {
				p->cover[to[k]] = 1;
				q[n++] = to[k];
			}
	}
	for (i = 0; i < n; i++) {
		u32 at = q[i], x1 = at % w;

		if (x1 > 1 && !p->cover[at - 1] && !p->cover[at - 2])
			pt_seam(p, at - 1, at - 2, from, ink);
		if (x1 + 2 < w && !p->cover[at + 1] && !p->cover[at + 2])
			pt_seam(p, at + 1, at + 2, from, ink);
		if (at >= w * 2 && !p->cover[at - w] && !p->cover[at - w * 2])
			pt_seam(p, at - w, at - w * 2, from, ink);
		if (at + w * 2 < all && !p->cover[at + w] &&
		    !p->cover[at + w * 2])
			pt_seam(p, at + w, at + w * 2, from, ink);
	}
	big_free(q, all * 4);
	p->dirty = 1;
}

/* ---- the file ------------------------------------------------------- */
static int pt_write(struct window *w)
{
	struct paint *p = w->data;
	u32 room = png_room(p->cw, p->ch), n = 0;
	u8 *out = big_alloc(room);
	int ok = 0;

	if (out) {
		n = png_encode(p->px, p->cw, p->ch, out, room);
		ok = n && fs_write(w->path, (const char *)out, n) >= 0;
		big_free(out, room);
	}
	if (!ok) {
		app_alert("Paint", "The drawing could not be saved.",
			  fs_full() ? "There is no room for another file."
				    : "There is not enough memory.");
		return 0;
	}
	p->dirty = 0;
	return 1;
}

static void pt_save_to(struct window *w, const char *path)
{
	struct window *o = win_with(APP_PAINT, path);

	if (o && o != w) {
		if (((struct paint *)o->data)->dirty) {
			app_alert("Paint", "That drawing is open, and has "
				  "changes.", "Save it under another name.");
			return;
		}
		win_close(o);
	}
	win_holds(w, path);
	pt_write(w);
	gui_invalidate();
}

static void pt_save_and_go(struct window *w, const char *path)
{
	pt_save_to(w, path);
	if (!((struct paint *)w->data)->dirty)
		win_close(w);
}

static void pt_save_as(struct window *w,
		       void (*done)(struct window *, const char *))
{
	char like[FS_NAME_MAX];

	if (w->path[0] && !fs_in_trash(w->path))
		strcpy(like, w->path);
	else
		snprintf(like, sizeof(like), "Pictures/%s", w->title);
	file_save_as(w, like, ".png", done);
}

static void pt_save(struct window *w)
{
	if (w->path[0] && !fs_in_trash(w->path))
		pt_write(w);
	else
		pt_save_as(w, pt_save_to);
}

static int pt_blank(const struct paint *p)
{
	u32 i, n = pt_bytes(p) / 4;

	for (i = 0; i < n; i++)
		if (p->px[i] != PAPER)
			return 0;
	return 1;
}

static int pt_can_close(struct window *w)
{
	struct paint *p = w->data;

	if (!p->dirty || (pt_blank(p) && !w->path[0]))
		return 1;
	p->asking = 1;
	p->drawing = 0;
	w->minimised = 0;
	gui_invalidate();
	return 0;
}

static void pt_answer(struct window *w, int b)
{
	struct paint *p = w->data;

	if (b != ASK_DISCARD)
		p->asking = 0;
	if (b == ASK_SAVE && !w->path[0])
		pt_save_as(w, pt_save_and_go);
	else if (b == ASK_DISCARD || (b == ASK_SAVE && pt_write(w)))
		win_close(w);
	gui_invalidate();
}

static void pt_free(struct paint *p)
{
	while (p->undo.n)
		pile_pop0(p, &p->undo);
	while (p->redo.n)
		pile_pop0(p, &p->redo);
	if (p->px)
		big_free(p->px, pt_bytes(p));
	if (p->was)
		big_free(p->was, pt_bytes(p));
	if (p->cover)
		big_free(p->cover, pt_bytes(p) / 4);
}

static void pt_closed(struct window *w)
{
	if (w->data)
		pt_free(w->data);
}

/* ---- the window ----------------------------------------------------- */
static int pt_btn_at(int b, int *bw)
{
	int x = 10, i;

	for (i = 0; ; i++) {
		*bw = fb_text_wf(i == B_SAVE ? "Saved" : pt_btn[i], FONT_UI)
			+ 20;
		if (i == b)
			return x;
		x += *bw + 6 +
		     (i == B_SAVE_AS || i == B_REDO || i == B_FILL) * 6;
	}
}

static int pt_btn_on(const struct paint *p, int b)
{
	return b == B_SAVE ? p->dirty : b == B_UNDO ? p->undo.n > 0 :
	       b == B_REDO ? p->redo.n > 0 : 1;
}

/* Where the picture is in the window: all of it, as large as fits. */
static void pt_area(struct window *w, int *x, int *y, int *aw, int *ah)
{
	struct paint *p = w->data;
	int rw = w->w - PT_PAD * 2, rh = w->h - PT_TOP - PT_BOT - PT_PAD * 2;

	if (rw < 16) rw = 16;
	if (rh < 16) rh = 16;
	*aw = rw;
	*ah = rw * p->ch / p->cw;
	if (*ah > rh) {
		*ah = rh;
		*aw = rh * p->cw / p->ch;
	}
	if (*aw < 1) *aw = 1;
	if (*ah < 1) *ah = 1;
	*x = (w->w - *aw) / 2;
	*y = PT_TOP + PT_PAD + (rh - *ah) / 2;
}

/* The sizes and the colours share the bottom row. */
#define SIZE_X(i) (10 + (i) * 32)
#define INK_X(i)  (10 + PT_SIZES * 32 + 12 + (i) * 28)

static void paint_draw(struct window *w)
{
	struct paint *p = w->data;
	int x, y, aw, ah, b, bw, by = w->y + w->h - PT_BOT, cy = by + 22;

	for (b = 0; b < PT_BTNS; b++) {
		x = w->x + pt_btn_at(b, &bw);
		ui_button(x, w->y + 8, bw, 30,
			  b == B_SAVE && !p->dirty && w->path[0] ?
			  "Saved" : pt_btn[b], p->pressed == b,
			  pt_btn_on(p, b), b == p->tool ||
			  (b == B_SAVE && p->dirty) ? BTN_PRIMARY :
			  BTN_NORMAL);
	}
	ui_hairline(w->x, w->y + PT_TOP - 1, w->w);

	pt_area(w, &x, &y, &aw, &ah);
	fb_image(w->x + x, w->y + y, aw, ah, p->px, p->cw, p->ch);
	fb_frame(w->x + x - 1, w->y + y - 1, aw + 2, ah + 2, C_SEP);

	if (p->asking) {
		ui_ask_draw(w, "Save this drawing?");
		return;
	}
	ui_hairline(w->x, by, w->w);
	for (b = 0; b < PT_SIZES; b++) {
		x = w->x + SIZE_X(b);
		if (b == p->size)
			fb_round_rect_aa(x, by + 8, 28, 28, 7, C_CHIP, 255);
		fb_circle(x + 14, cy, pt_dot[b],
			  b == p->size ? C_ACCENT_T : C_TEXT_2, 255);
	}
	for (b = 0; b < PT_INKS; b++) {
		x = w->x + INK_X(b) + 12;
		if (b == p->ink)
			fb_circle(x, cy, 13, C_ACCENT, 255);
		fb_circle(x, cy, b == p->ink ? 11 : 10, C_SEP, 255);
		fb_circle(x, cy, b == p->ink ? 10 : 9, pt_ink[b], 255);
	}
}

static void pt_opened(struct window *w, const char *path)
{
	if (!w->path[0] && pt_blank(w->data))
		win_close(w);
	app_paint(path);
}

static void pt_do(struct window *w, int b)
{
	struct paint *p = w->data;
	char dir[FS_NAME_MAX];

	switch (b) {
	case B_OPEN:
		file_open(w, w->path[0] ? fs_parent(w->path, dir) : "Pictures",
			  MARK(I_PICTURE), pt_opened);
		break;
	case B_SAVE: pt_save(w); break;
	case B_SAVE_AS: pt_save_as(w, pt_save_to); break;
	case B_UNDO: pt_back(p, &p->undo, &p->redo); break;
	case B_REDO: pt_back(p, &p->redo, &p->undo); break;
	case B_CLEAR:
		if (pt_blank(p))
			break;
		pt_keep(p);
		fill32(p->px, PAPER, pt_bytes(p) / 4);
		p->dirty = 1;
		break;
	default:
		p->tool = b;
		break;
	}
}

/* Repaint what lies between the last place and this one, and no more: the
 * whole picture on every step of the mouse is what makes drawing lag. */
static void pt_show(struct window *w, int mx, int my, int ox, int oy)
{
	struct paint *p = w->data;
	int x, y, aw, ah, r;

	pt_area(w, &x, &y, &aw, &ah);
	r = pt_radius(p) * aw / p->cw / 16 + 3;
	gui_damage(w->x + (mx < ox ? mx : ox) - r,
		   w->y + (my < oy ? my : oy) - r,
		   (mx < ox ? ox - mx : mx - ox) + r * 2,
		   (my < oy ? oy - my : my - oy) + r * 2);
}

static void paint_click(struct window *w, int mx, int my, int down, int dbl)
{
	struct paint *p = w->data;
	int x, y, aw, ah, b, bw;

	(void)dbl;
	if (!down) {
		b = p->pressed;
		p->pressed = -1;
		if (b >= 0) {
			x = pt_btn_at(b, &bw);
			if (ui_hit(mx, my, x, 8, bw, 30))
				pt_do(w, b);
		}
		if (b >= 0 || p->drawing) {	/* and Save is on offer now */
			p->drawing = 0;
			gui_damage_body(w);
		}
		return;
	}
	if (p->asking) {
		b = ui_ask_hit(w, mx, my);
		if (b >= 0)
			pt_answer(w, b);
		return;
	}
	for (b = 0; b < PT_BTNS; b++) {
		x = pt_btn_at(b, &bw);
		if (ui_hit(mx, my, x, 8, bw, 30) && pt_btn_on(p, b))
			p->pressed = b;
	}
	if (my >= w->h - PT_BOT) {
		for (b = 0; b < PT_SIZES; b++)
			if (ui_hit(mx, my, SIZE_X(b), w->h - PT_BOT, 30,
				   PT_BOT))
				p->size = b;
		for (b = 0; b < PT_INKS; b++)
			if (ui_hit(mx, my, INK_X(b) - 2, w->h - PT_BOT, 28,
				   PT_BOT)) {
				p->ink = b;
				if (p->tool == B_ERASER)
					p->tool = B_BRUSH;
			}
	}
	pt_area(w, &x, &y, &aw, &ah);
	if (!ui_hit(mx, my, x, y, aw, ah)) {
		gui_damage_body(w);
		return;
	}
	if (p->tool == B_FILL) {
		pt_fill(p, (mx - x) * p->cw / aw, (my - y) * p->ch / ah);
		gui_damage_body(w);
		return;
	}
	pt_keep(p);
	copy32(p->was, p->px, pt_bytes(p) / 4);
	memset(p->cover, 0, pt_bytes(p) / 4);
	p->drawing = 1;
	p->lx = (mx - x) * p->cw * 16 / aw + 8;
	p->ly = (my - y) * p->ch * 16 / ah + 8;
	pt_stroke(p, p->lx, p->ly);
	pt_show(w, mx, my, mx, my);
}

static void paint_motion(struct window *w, int mx, int my)
{
	struct paint *p = w->data;
	int x, y, aw, ah, ox, oy;

	if (!p->drawing)
		return;
	pt_area(w, &x, &y, &aw, &ah);
	ox = x + p->lx * aw / (p->cw * 16);
	oy = y + p->ly * ah / (p->ch * 16);
	pt_stroke(p, (mx - x) * p->cw * 16 / aw + 8,
		  (my - y) * p->ch * 16 / ah + 8);
	pt_show(w, mx, my, ox, oy);
}

static void paint_key(struct window *w, int key)
{
	struct paint *p = w->data;
	int b;

	if (p->asking) {
		b = ui_ask_key(key);
		if (b >= 0)
			pt_answer(w, b);
		return;
	}
	if (p->drawing)
		return;
	switch (key) {
	case 15: pt_do(w, B_OPEN); break;
	case 19: pt_do(w, B_SAVE); break;
	case 25: pt_do(w, B_REDO); break;
	case 26: pt_do(w, B_UNDO); break;
	case 'b': p->tool = B_BRUSH; break;
	case 'e': p->tool = B_ERASER; break;
	case 'f': p->tool = B_FILL; break;
	case '[': if (p->size) p->size--; break;
	case ']': if (p->size < PT_SIZES - 1) p->size++; break;
	default: return;
	}
	gui_damage_body(w);
}

/* `name` may be NULL for a new one. */
void app_paint(const char *name)
{
	struct fs_file *f = name ? fs_find(name) : NULL;
	struct window *w;
	struct paint *p;
	int pw = PT_W, ph = PT_H, copy = 0, alpha = 0;
	char title[FS_NAME_MAX];
	u32 i;

	if (f) {
		w = win_with(APP_PAINT, name);
		if (w) {
			win_focus(w);
			return;
		}
		if (!pic_size((const u8 *)f->data, f->size, &pw, &ph))
			return;
		/* Smaller than it was, or not a PNG: what is saved is
		 * another file, and the one it came from stays. */
		copy = f->size < 4 || memcmp(f->data, "\x89PNG", 4) != 0;
		if (pw > PT_MAXW) {
			ph = ph * PT_MAXW / pw;
			pw = PT_MAXW;
			copy = 1;
		}
		if (ph > PT_MAXH) {
			pw = pw * PT_MAXH / ph;
			ph = PT_MAXH;
			copy = 1;
		}
		if (pw < 1) pw = 1;
		if (ph < 1) ph = 1;
	}
	p = kcalloc(1, sizeof(*p));
	if (!p)
		return;
	p->cw = pw;
	p->ch = ph;
	p->tool = B_BRUSH;
	p->size = 1;
	p->pressed = -1;
	p->px = big_alloc(pt_bytes(p));
	p->was = big_alloc(pt_bytes(p));
	p->cover = big_alloc(pt_bytes(p) / 4);
	if (!p->px || !p->was || !p->cover ||
	    (f && !pic_decode((const u8 *)f->data, f->size, p->px, pw, ph,
			      &alpha))) {
		pt_free(p);
		kfree(p);
		app_alert("Paint", f ? "That picture could not be opened." :
			  "There is not enough memory to paint.", "");
		return;
	}
	if (!f) {
		fill32(p->px, PAPER, pt_bytes(p) / 4);
	} else {
		for (i = 0; i < pt_bytes(p) / 4; i++) {
			u32 rest = 255 - (p->px[i] >> 24);	/* paper */

			p->px[i] = OPAQUE | ((p->px[i] & 0xffffff) +
					     rest * 0x010101);
		}
	}
	/* Not the same file any more: called something like it, to begin
	 * with, and asked about when it is saved. */
	if (!f || copy)
		file_new_name("Pictures", "drawing", ".png", title);
	w = win_open(f && !copy ? "" : fs_base(title), 0, 0,
		     PT_W + PT_PAD * 2, PT_H + PT_TOP + PT_BOT + PT_PAD * 2);
	if (!w) {
		pt_free(p);
		kfree(p);
		return;
	}
	w->min_w = PT_W + PT_PAD * 2;
	w->min_h = 260;
	w->app = APP_PAINT;
	if (f && !copy)
		win_holds(w, name);
	w->data = p;
	w->draw = paint_draw;
	w->click = paint_click;
	w->motion = paint_motion;
	w->key = paint_key;
	w->can_close = pt_can_close;
	w->closed = pt_closed;
	win_focus(w);
}
