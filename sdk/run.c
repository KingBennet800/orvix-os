/* Orvix OS - the inside end of sdk/orvix.h: see call.h */
#include "orvix.h"
#include "call.h"

typedef __builtin_va_list va_list;

static struct ox_app app;

static int ask(int what, const void *args)
{
	int r;

	__asm__ volatile("int $0x80" : "=a"(r) : "a"(what), "d"(args)
			 : "memory");
	return r;
}

#define ASK(what, ...) \
	ask(what, (const ox_u32[]){ __VA_ARGS__ })
#define P(p) ((ox_u32)(p))

/* ------------------------------------------------------------------ *
 * Memory: a list of pieces in the order they are in
 * ------------------------------------------------------------------ */
struct piece {
	struct piece *next;
	ox_u32 size, used, pad;
};
static struct piece *heap;

static void *api_alloc(int n)
{
	struct piece *p, *q;
	ox_u32 want;

	if (n <= 0)
		return 0;
	want = ((ox_u32)n + 15) & ~15u;
	for (p = heap; p; p = p->next)
		if (!p->used && p->size >= want)
			break;
	if (!p)
		return 0;
	if (p->size >= want + sizeof(*p) + 16) {
		q = (struct piece *)((ox_u8 *)(p + 1) + want);
		q->next = p->next;
		q->size = p->size - want - sizeof(*p);
		q->used = 0;
		p->next = q;
		p->size = want;
	}
	p->used = 1;
	return memset(p + 1, 0, p->size);
}

static void api_free(void *m)
{
	struct piece *p;

	if (!m)
		return;
	((struct piece *)m - 1)->used = 0;
	for (p = heap; p && p->next; )
		if (!p->used && !p->next->used) {
			p->size += p->next->size + sizeof(*p);
			p->next = p->next->next;
		} else {
			p = p->next;
		}
}

/* ------------------------------------------------------------------ *
 * Drawing: written down here, handed over when draw() returns
 * ------------------------------------------------------------------ */
static ox_u32 *list;
static ox_u32 list_n, list_cap;		/* words */
static int drawing;

static ox_u32 *op(int what, ox_u32 words)
{
	ox_u32 *p;

	if (!drawing || list_n + words + 1 > OX_LIST_MAX / 4)
		return 0;
	if (list_n + words + 1 > list_cap) {
		ox_u32 cap = list_cap ? list_cap * 2 : 2048;

		while (cap < list_n + words + 1)
			cap *= 2;
		p = api_alloc((int)cap * 4);
		if (!p)
			return 0;
		if (list)
			memcpy(p, list, list_n * 4);
		api_free(list);
		list = p;
		list_cap = cap;
	}
	p = list + list_n;
	list_n += words + 1;
	*p = (ox_u32)what | words << 8;
	return p + 1;
}

#define PUT(what, ...) do {						\
	const ox_u32 v_[] = { __VA_ARGS__ };				\
	ox_u32 *p_ = op(what, sizeof(v_) / 4);				\
	if (p_)								\
		memcpy(p_, v_, sizeof(v_));				\
} while (0)

#define I(x) ((ox_u32)(x))

static void api_fill(int x, int y, int w, int h, ox_u32 c)
{
	PUT(OP_FILL, I(x), I(y), I(w), I(h), c);
}

static void api_round(int x, int y, int w, int h, int r, ox_u32 c, int a)
{
	PUT(OP_ROUND, I(x), I(y), I(w), I(h), I(r), c, I(a));
}

static void api_frame(int x, int y, int w, int h, int r, ox_u32 c, int t)
{
	PUT(OP_FRAME, I(x), I(y), I(w), I(h), I(r), c, I(t));
}

static void api_line(int x0, int y0, int x1, int y1, int t, ox_u32 c)
{
	PUT(OP_LINE, I(x0), I(y0), I(x1), I(y1), I(t), c);
}

static void api_circle(int x, int y, int r, ox_u32 c)
{
	PUT(OP_CIRCLE, I(x), I(y), I(r), c);
}

static void words(int what, const ox_u32 *v, ox_u32 n, const char *s)
{
	ox_u32 len = strlen(s), room = len / 4 + 1;
	ox_u32 *p = op(what, n + room);

	if (!p)
		return;
	memcpy(p, v, n * 4);
	p[n + room - 1] = 0;
	memcpy(p + n, s, len);
}

static void api_text(int x, int y, const char *s, int f, ox_u32 c)
{
	words(OP_TEXT, (const ox_u32[]){ I(x), I(y), I(f), c }, 4, s);
}

static void api_button(int x, int y, int w, int h, const char *s, int style,
		       int on)
{
	words(OP_BUTTON, (const ox_u32[]){ I(x), I(y), I(w), I(h), I(style),
					   I(on) }, 6, s);
}

static void api_image(int x, int y, int w, int h, const ox_u32 *px, int sw,
		      int sh)
{
	const ox_u32 v[] = { I(x), I(y), I(w), I(h), I(sw), I(sh) };
	ox_u32 *p;

	if (sw <= 0 || sh <= 0 || sw > 1024 || sh > 1024)
		return;
	p = op(OP_IMAGE, 6 + I(sw * sh));
	if (!p)
		return;
	memcpy(p, v, sizeof(v));
	memcpy(p + 6, px, I(sw * sh) * 4);
}

static void api_screen(int x, int y, int w, int h, const ox_u8 *px,
		       const ox_u32 *colors, int sw, int sh)
{
	const ox_u32 v[] = { I(x), I(y), I(w), I(h), I(sw), I(sh) };
	ox_u32 *p;

	if (sw <= 0 || sh <= 0 || sw > 1024 || sh > 1024)
		return;
	p = op(OP_SCREEN, 6 + 256 + (I(sw * sh) + 3) / 4);
	if (!p)
		return;
	memcpy(p, v, sizeof(v));
	memcpy(p + 6, colors, 256 * 4);
	memcpy(p + 6 + 256, px, I(sw * sh));
}

static void draw(void)
{
	list_n = 0;
	drawing = 1;
	if (app.draw)
		app.draw();
	drawing = 0;
	ASK(SYS_SHOW, P(list), list_n * 4);
}

/* ------------------------------------------------------------------ *
 * The rest of the table
 * ------------------------------------------------------------------ */
static int api_open(const struct ox_app *a)
{
	app = *a;
	if (!ASK(SYS_OPEN, P(a->title), I(a->w), I(a->h), I(a->min_w),
		 I(a->min_h), I(a->tick_ms)))
		return 0;
	if (a->press)
		ask(SYS_KEYS, 0);
	return 1;
}

static void api_size(int *w, int *h)
{
	ox_u32 v = I(ask(SYS_SIZE, 0));

	*w = (int)(v >> 16);
	*h = (int)(v & 0xffff);
}

static void api_close(void)  { ask(SYS_CLOSE, 0); }
static void api_redraw(void) { ask(SYS_REDRAW, 0); }
static void api_tick(int ms) { ASK(SYS_TICK, I(ms)); }
static int  api_text_w(const char *s, int f)
{
	return ASK(SYS_TEXT_W, P(s), I(f));
}
static int    api_text_h(int f) { return ASK(SYS_TEXT_H, I(f)); }
static ox_u32 api_color(int c)  { return I(ASK(SYS_COLOR, I(c))); }
static int api_read(const char *name, void *to, int size)
{
	return ASK(SYS_READ, P(name), P(to), I(size));
}
static int api_write(const char *name, const void *from, int n)
{
	return ASK(SYS_WRITE, P(name), P(from), I(n));
}
static int    api_remove(const char *n)     { return ASK(SYS_REMOVE, P(n)); }
static ox_u32 api_ms(void)                  { return I(ask(SYS_MS, 0)); }
static void   api_clock(struct ox_time *t)  { ASK(SYS_CLOCK, P(t)); }
static ox_u32 api_random(void)              { return I(ask(SYS_RANDOM, 0)); }
static void   api_beep(int hz, int ms)      { ASK(SYS_BEEP, I(hz), I(ms)); }
static void   api_log(const char *s)        { ASK(SYS_LOG, P(s)); }

static void   api_notice(const char *s)     { ASK(SYS_NOTICE, P(s)); }

static int api_sound(const short *pcm, int frames, int rate)
{
	return ASK(SYS_SOUND, P(pcm), I(frames), I(rate));
}

static int api_format(char *out, int size, const char *fmt, ...)
{
	va_list ap;
	int n = 0;

	if (size <= 0)
		return 0;
	__builtin_va_start(ap, fmt);
	for (; *fmt; fmt++) {
		char b[12], pad = ' ';
		const char *s = b;
		int width = 0, left = 0, len, i;
		ox_u32 v;

		if (*fmt != '%') {
			if (n < size - 1)
				out[n++] = *fmt;
			continue;
		}
		fmt++;
		if (*fmt == '-') {
			left = 1;
			fmt++;
		}
		if (*fmt == '0')
			pad = '0';
		while (*fmt >= '0' && *fmt <= '9')
			width = width * 10 + *fmt++ - '0';
		i = sizeof(b);
		switch (*fmt) {
		case 'd':
		case 'u':
		case 'x': {
			ox_u32 base = *fmt == 'x' ? 16 : 10;
			int neg;

			v = __builtin_va_arg(ap, ox_u32);
			neg = *fmt == 'd' && (int)v < 0;
			if (neg)
				v = -v;
			do {
				b[--i] = "0123456789abcdef"[v % base];
				v /= base;
			} while (v);
			if (neg)
				b[--i] = '-';
			s = b + i;
			len = (int)sizeof(b) - i;
			break;
		}
		case 'c':
			b[0] = (char)__builtin_va_arg(ap, int);
			len = 1;
			break;
		case 's':
			s = __builtin_va_arg(ap, const char *);
			len = (int)strlen(s);
			break;
		case '\0':
			fmt--;
			/* fall through */
		default:
			b[0] = '%';
			len = 1;
		}
		if (!left)
			for (i = len; i < width; i++)
				if (n < size - 1)
					out[n++] = pad;
		for (i = 0; i < len; i++)
			if (n < size - 1)
				out[n++] = s[i];
		if (left)
			for (i = len; i < width; i++)
				if (n < size - 1)
					out[n++] = ' ';
	}
	__builtin_va_end(ap);
	out[n] = '\0';
	return n;
}

static const struct ox_api api = {
	.version = OX_API, .open = api_open, .close = api_close,
	.size = api_size, .redraw = api_redraw, .tick_every = api_tick,
	.fill = api_fill, .round = api_round, .frame = api_frame,
	.line = api_line, .circle = api_circle, .text = api_text,
	.text_w = api_text_w, .text_h = api_text_h, .button = api_button,
	.image = api_image, .color = api_color, .read = api_read,
	.write = api_write, .remove = api_remove, .alloc = api_alloc,
	.free = api_free, .ms = api_ms, .clock = api_clock,
	.random = api_random, .beep = api_beep, .log = api_log,
	.notice = api_notice,
	.format = api_format, .screen = api_screen, .sound = api_sound,
};

/* Where the kernel comes in, every time. */
void ox_event(int what, int a, int b, int c);
void ox_event(int what, int a, int b, int c)
{
	switch (what) {
	case EV_INIT:
		heap = (struct piece *)a;
		heap->next = 0;
		heap->used = 0;
		heap->size = (ox_u32)b - sizeof(*heap);
		ox_main(&api);
		break;
	case EV_DRAW:   draw(); break;
	case EV_KEY:    if (app.key) app.key(a); break;
	case EV_CLICK:  if (app.click) app.click(a, b, c & 1, c >> 1); break;
	case EV_DRAG:   if (app.drag) app.drag(a, b); break;
	case EV_WHEEL:  if (app.wheel) app.wheel(a); break;
	case EV_TICK:   if (app.tick) app.tick(); break;
	case EV_CLOSED: if (app.closed) app.closed(); break;
	case EV_PRESS:  if (app.press) app.press(a, b); break;
	}
	for (;;)
		ask(SYS_DONE, 0);
}
