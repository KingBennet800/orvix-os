/* Orvix OS - packages from outside
 *
 * A .opk file is a header, a hash and tagged sections; tools/mkpkg.py
 * describes it and makes them. pkg.c decides what is installed. Here is
 * what is in one, how a program in one is run, and the window that asks
 * first.
 *
 * A program becomes part of the kernel. It is given a table of functions
 * (sdk/orvix.h) and is expected to behave: there is nothing on this
 * machine that could make it. So the question before installing one is a
 * real question.
 */
#include "gui.h"
#include "net.h"
#include "opk.h"
#include "../sdk/orvix.h"

static u32 get32(const u8 *p)
{
	return p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

/* ------------------------------------------------------------------ *
 * The file
 * ------------------------------------------------------------------ */
int opk_looks(const void *p, u32 n)
{
	return n >= 40 && !memcmp(p, "OPK1", 4);
}

static int take_text(char *out, u32 size, const u8 *p, u32 n)
{
	u32 i;

	if (n >= size)
		return 0;
	for (i = 0; i < n; i++) {
		if (p[i] < ' ' || p[i] > '~')
			return 0;
		out[i] = (char)p[i];
	}
	out[n] = '\0';
	return 1;
}

static int good_name(const char *s)
{
	if (!*s || *s == '-')
		return 0;
	for (; *s; s++)
		if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') ||
		      *s == '-'))
			return 0;
	return 1;
}

static int ends(const char *s, const char *with)
{
	int a = (int)strlen(s), b = (int)strlen(with);

	return a >= b && !strcasecmp(s + a - b, with);
}

static int good_file(const char *s)
{
	int n;

	if (*s == '.' || ends(s, ".opk") || !strcmp(s, "pkg.state") ||
	    !strcmp(s, "settings.conf") || !strcmp(s, "update.conf") ||
	    !strcmp(s, "clock.state"))
		return 0;
	for (n = 0; s[n]; n++)
		if (!((s[n] >= 'a' && s[n] <= 'z') ||
		      (s[n] >= 'A' && s[n] <= 'Z') ||
		      (s[n] >= '0' && s[n] <= '9') || s[n] == '.' ||
		      s[n] == '_' || s[n] == '-'))
			return 0;
	return n > 0;
}

/* Look a package over. NULL if all is well, or what is wrong with it. The
 * result points into `d`. */
const char *opk_read(const u8 *d, u32 n, struct opk *o)
{
	static const char broken[] = "The package is damaged.";
	u8 h[32];
	u32 at, i;

	memset(o, 0, sizeof(*o));
	if (!opk_looks(d, n))
		return "That is not an Orvix package.";
	if (get32(d + 4) != n)
		return "Part of the package is missing.";
	sha_of(32, d + 40, n - 40, h);
	if (memcmp(h, d + 8, 32))
		return broken;
	memcpy(o->sha, h, 32);
	o->bytes = n;

	for (at = 40; at + 8 <= n; ) {
		const u8 *t = d + at, *p = t + 8;
		u32 len = get32(t + 4);

		if (len > n - at - 8)
			return broken;
		at += 8 + ((len + 3) & ~3u);
		if (!memcmp(t, "NAME", 4)) {
			if (!take_text(o->name, sizeof(o->name), p, len) ||
			    !good_name(o->name))
				return broken;
		} else if (!memcmp(t, "VERS", 4)) {
			if (!take_text(o->version, sizeof(o->version), p, len))
				return broken;
		} else if (!memcmp(t, "TITL", 4)) {
			if (!take_text(o->title, sizeof(o->title), p, len))
				return broken;
		} else if (!memcmp(t, "SUMM", 4)) {
			if (!take_text(o->summary, sizeof(o->summary), p, len))
				return broken;
		} else if (!memcmp(t, "CATG", 4)) {
			if (!take_text(o->category, sizeof(o->category), p,
				       len))
				return broken;
		} else if (!memcmp(t, "DEPS", 4)) {
			if (o->ndeps >= OPK_DEPS ||
			    !take_text(o->deps[o->ndeps],
				       sizeof(o->deps[0]), p, len) ||
			    !good_name(o->deps[o->ndeps++]))
				return broken;
		} else if (!memcmp(t, "ICON", 4)) {
			if (len % 8 || len > sizeof(o->icon))
				return broken;
			memcpy(o->icon, p, len);
			o->nicon = (int)len / 8;
		} else if (!memcmp(t, "FILE", 4)) {
			struct opk_file *f = &o->files[o->nfiles];

			for (i = 0; i < len && p[i]; i++)
				;
			if (o->nfiles >= OPK_FILES || i == len ||
			    !take_text(f->name, sizeof(f->name), p, i) ||
			    !good_file(f->name))
				return broken;
			f->data = p + i + 1;
			f->n = len - i - 1;
			o->nfiles++;
		} else if (!memcmp(t, "PROG", 4)) {
			u32 size, bss, rel;

			if (len < 20 || o->prog)
				return broken;
			size = get32(p + 4);
			bss = get32(p + 8);
			rel = get32(p + 16);
			if (size > len || bss > OPK_PROG_MAX ||
			    size > OPK_PROG_MAX || size + bss > OPK_PROG_MAX ||
			    rel > len / 4 || 20 + rel * 4 + size != len ||
			    get32(p + 12) >= size)
				return broken;
			for (i = 0; i < rel; i++)
				if (get32(p + 20 + i * 4) > size - 4)
					return broken;
			if (size < 4)
				return broken;
			if (get32(p) > OX_API)
				return "It was made for a newer Orvix.";
			o->prog = p;
			o->prog_n = size + bss;
		} else if (t[0] >= 'A' && t[0] <= 'Z') {
			/* A lower case tag is one that can be ignored. */
			return "It was made for a newer Orvix.";
		}
	}
	if (!o->name[0] || !o->version[0])
		return broken;
	if (!o->title[0])
		strzcpy(o->title, o->name, sizeof(o->title));
	if (!o->category[0])
		strcpy(o->category, "other");
	return NULL;
}

void opk_draw_icon(const s8 *s, int n, int cx, int cy, u32 ink)
{
	int i;

	for (i = 0; i < n; i++, s += 8) {
		int x = cx + s[1], y = cy + s[2];

		switch (s[0]) {
		case 0:
			fb_line(x, y, cx + s[3], cy + s[4], s[5], ink, 255);
			break;
		case 1:
			fb_round_frame_aa(x - s[3], y - s[3], s[3] * 2 + 1,
					  s[3] * 2 + 1, s[3], ink, 255, s[4]);
			break;
		case 2:
			fb_circle(x, y, s[3], ink, 255);
			break;
		case 3:
			fb_round_frame_aa(x, y, s[3], s[4], s[5], ink, 255,
					  s[6]);
			break;
		case 4:
			fb_fill(x, y, s[3], s[4], ink);
			break;
		}
	}
	if (!n) {			/* no icon: a plug */
		fb_round_frame_aa(cx - 8, cy - 8, 17, 17, 4, ink, 255, 2);
		fb_circle(cx, cy, 3, ink, 255);
	}
}

/* ------------------------------------------------------------------ *
 * Running one
 * ------------------------------------------------------------------ */
struct chunk {				/* what a program has allocated */
	struct chunk *next, *prev;
};

struct run {
	int id;
	struct window *w;
	struct ox_app app;
	char title[32];
	u8 *mem;
	u32 frames;
	struct chunk head;
	int in_draw, quit;
};

static struct run *now;			/* whose code is running */

static struct run *run_of(const struct window *w) { return w->data; }

static void api_fill(int x, int y, int w, int h, ox_u32 c)
{
	if (now->in_draw)
		fb_fill(now->w->x + x, now->w->y + y, w, h, c);
}

static void api_round(int x, int y, int w, int h, int r, ox_u32 c, int a)
{
	if (now->in_draw && w > 0 && h > 0)
		fb_round_rect_aa(now->w->x + x, now->w->y + y, w, h, r, c,
				 (u8)a);
}

static void api_frame(int x, int y, int w, int h, int r, ox_u32 c, int t)
{
	if (now->in_draw && w > 0 && h > 0)
		fb_round_frame_aa(now->w->x + x, now->w->y + y, w, h, r, c,
				  255, t);
}

static void api_line(int x0, int y0, int x1, int y1, int t, ox_u32 c)
{
	int x = now->w->x, y = now->w->y;

	if (now->in_draw)
		fb_line(x + x0, y + y0, x + x1, y + y1, t, c, 255);
}

static void api_circle(int x, int y, int r, ox_u32 c)
{
	if (now->in_draw)
		fb_circle(now->w->x + x, now->w->y + y, r, c, 255);
}

static int font_ok(int f) { return f >= 0 && f < FONT_COUNT ? f : FONT_UI; }

static void api_text(int x, int y, const char *s, int f, ox_u32 c)
{
	if (now->in_draw)
		fb_text_f(now->w->x + x, now->w->y + y, s, font_ok(f), c);
}

static int api_text_w(const char *s, int f) { return fb_text_wf(s, font_ok(f)); }
static int api_text_h(int f) { return fb_font_line(font_ok(f)); }

static void api_button(int x, int y, int w, int h, const char *s, int style,
		       int on)
{
	if (now->in_draw)
		ui_button(now->w->x + x, now->w->y + y, w, h, s, 0, on, style);
}

static void api_image(int x, int y, int w, int h, const ox_u32 *px, int sw,
		      int sh)
{
	if (now->in_draw && w > 0 && h > 0 && sw > 0 && sh > 0)
		fb_blit_fit(now->w->x + x, now->w->y + y, w, h, (const u32 *)px,
			    sw, sh, sw);
}

static ox_u32 api_color(int which)
{
	switch (which) {
	case OX_WINDOW:      return C_WIN;
	case OX_TEXT_2:      return C_TEXT_2;
	case OX_TEXT_3:      return C_TEXT_3;
	case OX_LINE:        return C_SEP;
	case OX_FIELD:       return C_FIELD;
	case OX_CHIP:        return C_CHIP;
	case OX_ACCENT:      return C_ACCENT;
	case OX_ACCENT_TEXT: return C_ACCENT_T;
	case OX_FILL:        return C_FILL;
	default:             return C_TEXT;
	}
}

static void api_size(int *w, int *h)
{
	*w = now->w->w;
	*h = now->w->h;
}

static void api_redraw(void) { gui_damage_body(now->w); }
static void api_close(void) { now->quit = 1; }

static void api_tick_every(int ms)
{
	now->w->tick_ms = ms < 0 ? 0 : ms && ms < 10 ? 10 : (u32)ms;
	now->w->tick_at = timer_ms() + now->w->tick_ms;
}

static int api_read(const char *name, void *buf, int size)
{
	struct fs_file *f = fs_find(name);
	u32 n;

	if (!f || size < 0)
		return -1;
	n = f->size < (u32)size ? f->size : (u32)size;
	memcpy(buf, f->data, n);
	return (int)n;
}

static int api_write(const char *name, const void *buf, int n)
{
	if (n < 0 || !good_file(name) || strlen(name) >= FS_NAME_MAX)
		return -1;
	return fs_write(name, buf, (u32)n);
}

static int api_remove(const char *name)
{
	return good_file(name) ? fs_delete(name) : -1;
}

static void *api_alloc(int n)
{
	struct chunk *c = n > 0 ? kcalloc(1, sizeof(*c) + (u32)n) : NULL;

	if (!c)
		return NULL;
	c->prev = &now->head;
	c->next = now->head.next;
	if (c->next)
		c->next->prev = c;
	now->head.next = c;
	return c + 1;
}

static void api_free(void *p)
{
	struct chunk *c = (struct chunk *)p - 1;

	if (!p)
		return;
	c->prev->next = c->next;
	if (c->next)
		c->next->prev = c->prev;
	kfree(c);
}

static ox_u32 api_ms(void) { return timer_ms(); }

static void api_clock(struct ox_time *t)
{
	struct rtc_time r;

	rtc_read(&r);
	t->sec = r.sec; t->min = r.min; t->hour = r.hour;
	t->day = r.day; t->month = r.month; t->year = r.year;
}

static ox_u32 api_random(void) { return rng_u32(); }
static void api_beep(int hz, int ms)
{
	if (hz > 20 && ms > 0)
		beep((u32)hz, ms > 1000 ? 1000 : (u32)ms);
}

static void api_log(const char *s)
{
	serial_puts(now->title);
	serial_puts(": ");
	serial_puts(s);
	serial_puts("\n");
}

static int api_format(char *out, int size, const char *fmt, ...)
{
	__builtin_va_list ap;
	int n;

	if (size <= 0)
		return 0;
	__builtin_va_start(ap, fmt);
	n = vsnprintf(out, (size_t)size, fmt, ap);
	__builtin_va_end(ap);
	return n;
}

/* Go into a program, and come out again. If it asked to be closed, that
 * happens here, where nothing of it is still running. */
#define CALL(w, fn, ...) do {					\
	struct run *r_ = run_of(w), *was_ = now;		\
	if (r_ && r_->app.fn) {					\
		now = r_;					\
		r_->app.fn(__VA_ARGS__);			\
		now = was_;					\
		if (r_->quit && !was_ && !r_->in_draw)		\
			win_close(r_->w);			\
	}							\
} while (0)

static void run_draw(struct window *w)
{
	run_of(w)->in_draw = 1;
	CALL(w, draw);
	run_of(w)->in_draw = 0;
}

static void run_key(struct window *w, int k) { CALL(w, key, k); }
static void run_wheel(struct window *w, int n) { CALL(w, wheel, n); }
static void run_tick(struct window *w) { CALL(w, tick); }
static void run_motion(struct window *w, int x, int y) { CALL(w, drag, x, y); }

static void run_click(struct window *w, int x, int y, int down, int dbl)
{
	CALL(w, click, x, y, down, dbl);
}

static void run_free(struct run *r)
{
	while (r->head.next) {
		struct chunk *c = r->head.next;

		r->head.next = c->next;
		kfree(c);
	}
	if (r->mem)
		pfree_contig(r->mem, r->frames);
	r->mem = NULL;
}

static void run_closed(struct window *w)
{
	struct run *r = run_of(w);

	if (!r)
		return;
	r->quit = 0;
	CALL(w, closed);
	run_free(r);
}

static int api_open(const struct ox_app *a)
{
	struct window *w;

	if (now->w)
		return 0;
	now->app = *a;
	strzcpy(now->title, a->title ? a->title : "Program",
		sizeof(now->title));
	w = win_open(now->title, 0, 0, a->w, a->h);
	if (!w)
		return 0;
	now->w = w;
	w->data = now;
	w->app = now->id;
	w->min_w = a->min_w > WIN_MIN_W ? a->min_w : WIN_MIN_W;
	w->min_h = a->min_h > WIN_MIN_H ? a->min_h : WIN_MIN_H;
	w->draw = run_draw;
	w->key = run_key;
	w->click = run_click;
	w->motion = run_motion;
	w->wheel = run_wheel;
	w->tick = run_tick;
	w->closed = run_closed;
	w->tick_ms = a->tick_ms > 0 ? (u32)a->tick_ms : 0;
	w->tick_at = timer_ms() + w->tick_ms;
	win_focus(w);
	return 1;
}

static const struct ox_api api = {
	.version = OX_API, .open = api_open, .close = api_close,
	.size = api_size, .redraw = api_redraw, .tick_every = api_tick_every,
	.fill = api_fill, .round = api_round, .frame = api_frame,
	.line = api_line, .circle = api_circle, .text = api_text,
	.text_w = api_text_w, .text_h = api_text_h, .button = api_button,
	.image = api_image, .color = api_color, .read = api_read,
	.write = api_write, .remove = api_remove, .alloc = api_alloc,
	.free = api_free, .ms = api_ms, .clock = api_clock,
	.random = api_random, .beep = api_beep, .log = api_log,
	.format = api_format,
};

/* Load the program in `o` and start it as application `id`. */
const char *opk_run(const struct opk *o, int id)
{
	const u8 *p = o->prog;
	u32 size, rel, i;
	struct run *r;
	void (*entry)(const struct ox_api *);

	if (!p)
		return "There is no program in it.";
	size = get32(p + 4);
	rel = get32(p + 16);
	r = kcalloc(1, sizeof(*r));
	if (!r)
		return "There is not enough memory.";
	r->id = id;
	r->frames = (o->prog_n + 4095) / 4096;
	r->mem = palloc_contig(r->frames);
	if (!r->mem) {
		kfree(r);
		return "There is not enough memory.";
	}
	memset(r->mem, 0, r->frames * 4096);
	memcpy(r->mem, p + 20 + rel * 4, size);
	for (i = 0; i < rel; i++) {
		u32 at = get32(p + 20 + i * 4), v;

		memcpy(&v, r->mem + at, 4);
		v += (u32)r->mem;
		memcpy(r->mem + at, &v, 4);
	}
	entry = (void (*)(const struct ox_api *))(r->mem + get32(p + 12));
	now = r;
	entry(&api);
	now = NULL;
	if (!r->w) {			/* it did what it does and left */
		run_free(r);
		kfree(r);
	}
	return NULL;
}

/* ------------------------------------------------------------------ *
 * Asking first
 * ------------------------------------------------------------------ */
struct ask {
	struct opk o;
	u8 *d;
	u32 n;
	char from[80];
	char said[128];
	int state;			/* 0 asking, 1 done, 2 it failed */
};

#define ASK_PAD 24

static void ask_buttons(const struct window *w, int *x1, int *x2, int *y)
{
	*x2 = w->w - ASK_PAD - 92;
	*x1 = *x2 - 100;
	*y = w->h - 48;
}

static void ask_fact(struct window *w, int *y, const char *a, const char *b)
{
	fb_text_f(w->x + ASK_PAD, *y, a, FONT_UI, C_TEXT_3);
	ui_text_fit(w->x + ASK_PAD + 84, *y, w->w - ASK_PAD * 2 - 84, b,
		    FONT_UI, C_TEXT_2);
	*y += UI_LINE + 3;
}

static void ask_draw(struct window *w)
{
	struct ask *a = w->data;
	const struct opk *o = &a->o;
	int x = w->x + ASK_PAD, y = w->y + 20, x1, x2, by, i, n;
	char b[200];

	fb_round_rect_aa(x, y, 46, 46, 10, C_FILL, 255);
	opk_draw_icon(o->icon, o->nicon, x + 23, y + 23, C_WHITE);
	snprintf(b, sizeof(b), "%s %s", o->title, o->version);
	ui_text_fit(x + 60, y, w->w - ASK_PAD * 2 - 60, b, FONT_TITLE, C_TEXT);
	ui_text_fit(x + 60, y + 28, w->w - ASK_PAD * 2 - 60, o->summary,
		    FONT_UI, C_TEXT_2);
	y += 64;

	if (o->prog)
		snprintf(b, sizeof(b), "a program, %u KB in memory",
			 (o->prog_n + 1023) / 1024);
	else
		strcpy(b, "no program");
	n = (int)strlen(b);
	for (i = 0; i < o->nfiles && n < (int)sizeof(b); i++)
		n += snprintf(b + n, sizeof(b) - (u32)n, ", %s",
			      o->files[i].name);
	ask_fact(w, &y, "Contains", b);
	for (n = i = 0; i < o->ndeps && n < (int)sizeof(b); i++)
		n += snprintf(b + n, sizeof(b) - (u32)n, "%s%s",
			      i ? ", " : "", o->deps[i]);
	ask_fact(w, &y, "Needs", o->ndeps ? b : "nothing else");
	ask_fact(w, &y, "From", a->from);
	for (i = 0; i < 32; i++)
		snprintf(b + i * 2, 3, "%02x", o->sha[i]);
	ask_fact(w, &y, "SHA-256", b);

	y += 6;
	if (a->state) {
		fb_text_f(x, y, a->state == 1 ? "Installed" : "Not installed",
			  FONT_UI_BOLD, C_TEXT);
		ui_text_fit(x, y + UI_LINE, w->w - ASK_PAD * 2, a->said,
			    FONT_UI, C_TEXT_2);
	} else if (o->prog) {
		fb_text_f(x, y, "Do you trust where this came from?",
			  FONT_UI_BOLD, C_TEXT);
		fb_text_f(x, y + UI_LINE, "Programs have full control of this "
			  "computer and every file on it.", FONT_UI, C_TEXT_2);
		fb_text_f(x, y + UI_LINE * 2, "Nobody has checked this one.",
			  FONT_UI, C_TEXT_2);
	}

	ask_buttons(w, &x1, &x2, &by);
	if (!a->state) {
		ui_button(w->x + x1, w->y + by, 92, 30, "Cancel", 0, 1,
			  BTN_NORMAL);
		ui_button(w->x + x2, w->y + by, 92, 30, "Install", 0, 1,
			  BTN_PRIMARY);
	} else {
		if (a->state == 1 && o->prog)
			ui_button(w->x + x1, w->y + by, 92, 30, "Open", 0, 1,
				  BTN_NORMAL);
		ui_button(w->x + x2, w->y + by, 92, 30, "Done", 0, 1,
			  BTN_PRIMARY);
	}
}

static void ask_install(struct window *w)
{
	struct ask *a = w->data;
	int r = pkg_add(a->d, a->n, a->said, sizeof(a->said));

	a->state = r == PKG_OK ? 1 : 2;
	if (r == PKG_OK)
		strcpy(a->said, a->o.prog ? "It is on the rail now." :
		       "Its files are on the volume now.");
	gui_invalidate();
}

static void ask_open(struct window *w)
{
	char name[24];

	strcpy(name, ((struct ask *)w->data)->o.name);
	win_close(w);
	pkg_launch(name);
}

static void ask_click(struct window *w, int x, int y, int down, int dbl)
{
	struct ask *a = w->data;
	int x1, x2, by;

	(void)dbl;
	ask_buttons(w, &x1, &x2, &by);
	if (!down)
		return;
	if (ui_hit(x, y, x1, by, 92, 30)) {
		if (!a->state)
			win_close(w);
		else if (a->state == 1 && a->o.prog)
			ask_open(w);
	} else if (ui_hit(x, y, x2, by, 92, 30)) {
		if (!a->state)
			ask_install(w);
		else
			win_close(w);
	}
}

/* Enter does not install. It is too easy to be typing when this opens. */
static void ask_key(struct window *w, int key)
{
	struct ask *a = w->data;

	if (key == 27 || (key == '\n' && a->state))
		win_close(w);
}

static void ask_closed(struct window *w)
{
	struct ask *a = w->data;

	if (a)
		kfree(a->d);
}

void app_install(const void *d, u32 n, const char *from)
{
	struct window *w;
	struct ask *a = kcalloc(1, sizeof(*a));
	const char *bad = "There is not enough memory.";

	if (kept_app("Packages")) {
		kfree(a);
		return;
	}

	if (a)
		a->d = kmalloc(n);
	if (a && a->d) {
		memcpy(a->d, d, n);
		a->n = n;
		bad = opk_read(a->d, n, &a->o);
	}
	w = bad ? NULL : win_open("Install a package",
				  (fb_width() - 520) / 2,
				  (fb_height() - 320) / 3, 520, 320);
	if (!w) {
		if (a)
			kfree(a->d);
		kfree(a);
		if (bad)
			app_alert("Install a package", bad,
				  "Nothing was installed.");
		return;
	}
	strzcpy(a->from, from, sizeof(a->from));
	w->data = a;
	w->min_w = 480;
	w->min_h = 320;
	w->draw = ask_draw;
	w->click = ask_click;
	w->key = ask_key;
	w->closed = ask_closed;
	win_focus(w);
}
