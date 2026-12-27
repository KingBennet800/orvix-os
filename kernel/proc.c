/* Orvix OS - store applications, each sealed off
 *
 * An application from the store runs in ring 3. Of all the machine's
 * memory the processor lets it touch only its own, and of that it cannot
 * change the code or run the data. It has no ports, no interrupts and no
 * pointers to anything. What it can do is in proc_syscall(), and that is
 * short on purpose: a window, its own files, the time, a beep. There is
 * nothing in there about the network, so none of them can use it.
 *
 * It is started once for each thing that happens (sdk/call.h) and says
 * when it is done. Each has a kernel stack, so it can be left in the middle
 * of something: after a few hundredths of a second the timer takes the
 * processor away, the desktop gets its turn, and later it goes on. That
 * only ever happens in ring 3, never halfway through the kernel, which is
 * why nothing in the kernel needs a lock.
 *
 * It does not draw on the screen either. It hands over a list of what is
 * in its window, and that is painted when the window has to be, whether or
 * not the application is doing anything at the time.
 *
 * Addresses are the same in ring 3 as in the kernel. So a pointer from an
 * application is good if it is within its memory, and otherwise not.
 */
#include "gui.h"
#include "net.h"
#include "proc.h"
#include "sound.h"
#include "../sdk/orvix.h"
#include "../sdk/call.h"
#include "notes.h"

#define NPROC    10
#define KSTACK   (16 * 1024u)
#define USTACK   (32 * 1024u)
#define MARK     0x5ea1ed00u
#define SLICE    2			/* timer ticks */
#define STUCK_MS 4000u			/* at one thing, of its own time */
#define LAST_MS  1500u			/* to put things away when closed */
#define NEVENTS  64
#define DISK_MAX (2u << 20)

struct event { int what, a, b, c; };

struct proc {
	int used, id;
	char name[21], title[21];
	char wtitle[40];

	u8  *mem;			/* the stack, then the image, ... */
	u32 frames, entry;
	u32 code, fixed, data, top;	/* addresses; it can write from data */

	u32 *kstack, *sp;
	int running;			/* in the middle of something */
	int dead, quit, closing, stuck;
	u32 noted;			/* when it last had something to say */
	u32 ran, born;			/* ms: at this thing, and ever */
	const char *why;

	struct event q[NEVENTS];
	int  qn;
	int  want_draw, want_tick, want_closed;
	int  games_keys, sounded;

	struct window *w;
	u32 *list;			/* what to paint */
	u32 list_n, list_cap;		/* bytes */
	int seen_w, seen_h;		/* what it was drawn for */
	u32 seen_look;
};

static struct proc procs[NPROC];
static struct proc *now, *mapped;
static u32 *main_sp;
static u32 slice_end;

void co_switch(u32 **from, u32 *to);	/* co.c */

/* ------------------------------------------------------------------ *
 * Its memory
 * ------------------------------------------------------------------ */
static int allow(struct proc *p)
{
	u32 base = (u32)p->mem;

	if (mapped == p)
		return 1;
	if (mapped)
		paging_set((u32)mapped->mem, mapped->top, PG_KERNEL);
	mapped = p;
	return paging_set(base, base + USTACK, PG_APP_DATA) &&
	       paging_set(base + USTACK, p->code, PG_APP_CODE) &&
	       paging_set(p->code, p->fixed, PG_APP_CONST) &&
	       paging_set(p->fixed, p->top, PG_APP_DATA);
}

static int its_to_read(u32 at, u32 n)
{
	u32 base = (u32)now->mem;

	return at >= base && at <= now->top && n <= now->top - at;
}

static int its_to_write(u32 at, u32 n)
{
	u32 base = (u32)now->mem;

	return its_to_read(at, n) &&
	       (at >= now->data || at + n <= base + USTACK);
}

static const char *its_text(u32 at, u32 most)
{
	u32 i;

	for (i = 0; i < most && its_to_read(at + i, 1); i++)
		if (!*(const char *)(at + i))
			return (const char *)at;
	return NULL;
}

/* ------------------------------------------------------------------ *
 * In and out
 * ------------------------------------------------------------------ */
static void hush(struct proc *p)
{
	if (p->sounded)
		sound_stream(NULL, 0, 0);
	p->sounded = 0;
}

static void bury(struct proc *p)
{
	if (mapped == p) {
		paging_set((u32)p->mem, p->top, PG_KERNEL);
		mapped = NULL;
	}
	hush(p);
	if (p->mem)
		pfree_contig(p->mem, p->frames);
	if (p->kstack)
		big_free(p->kstack, KSTACK);
	if (p->list)
		big_free(p->list, p->list_cap);
	memset(p, 0, sizeof(*p));
}

/* Ring 3 begins here, with nothing in the registers that it should not
 * know. */
void proc_enter(void);
__asm__(
	".text\n"
	".globl proc_enter\n"
	"proc_enter:\n"
	"	movw $0x23, %ax\n"
	"	movw %ax, %ds\n"
	"	movw %ax, %es\n"
	"	movw %ax, %fs\n"
	"	movw %ax, %gs\n"
	"	xorl %eax, %eax\n"
	"	xorl %ecx, %ecx\n"
	"	xorl %edx, %edx\n"
	"	iret\n");

static u32 *kstack_top(struct proc *p) { return p->kstack + KSTACK / 4; }

static void begin(struct proc *p, const struct event *e)
{
	u32 *u = (u32 *)(p->mem + USTACK), *k = kstack_top(p);

	*--u = 0;
	*--u = (u32)e->c;
	*--u = (u32)e->b;
	*--u = (u32)e->a;
	*--u = (u32)e->what;
	*--u = 0;			/* it does not return */

	*--k = SEL_UDATA;
	*--k = (u32)u;
	*--k = 0x202;			/* interrupts on */
	*--k = SEL_UCODE;
	*--k = p->entry;
	*--k = (u32)proc_enter;
	*--k = 0;
	*--k = 0;
	*--k = 0;
	*--k = 0;
	p->sp = k;
	p->running = 1;
	p->ran = 0;
}

static void leave(void) { co_switch(&now->sp, main_sp); }

/* Let it run until it is done, or its time is up. */
static void turn(struct proc *p)
{
	u32 at = timer_ms(), cr0;

	if (!allow(p)) {
		p->dead = 1;
		p->why = "There was no memory left for it.";
		return;
	}
	gdt_stack((u32)kstack_top(p));
	/* It does not get to see, or upset, what is in the FPU. */
	__asm__ volatile("movl %%cr0, %0" : "=r"(cr0));
	__asm__ volatile("movl %0, %%cr0" :: "r"(cr0 | 8));
	now = p;
	slice_end = (u32)timer_ticks() + SLICE;
	cli();
	co_switch(&main_sp, p->sp);
	sti();
	now = NULL;
	__asm__ volatile("clts");
	if (p->kstack[0] != MARK)
		panic("the kernel stack of %s overflowed", p->name);
	at = timer_ms() - at;
	p->ran += at;
}

void proc_tick(void)
{
	if (now && (s32)((u32)timer_ticks() - slice_end) >= 0)
		leave();
}

void proc_fault(struct regs *r, const char *what)
{
	char b[120];

	if (!now)
		panic("ring 3 without an application");
	snprintf(b, sizeof(b), "[orvix] stopped %s: %s at +0x%x\n", now->name,
		 what, r->eip - (u32)now->mem - USTACK);
	serial_puts(b);
	now->dead = 1;
	now->why = "It did something it is not allowed to.";
	leave();
	panic("an application came back from the dead");
}

/* ------------------------------------------------------------------ *
 * What it drew
 * ------------------------------------------------------------------ */
static const u16 op_words[OP_COUNT] = { 5, 7, 7, 6, 4, 5, 7, 7,
				       6 + 256 };

static u32 clamped(u32 v, int lo, int hi)
{
	int i = (int)v;

	return (u32)(i < lo ? lo : i > hi ? hi : i);
}

/* Look a list over, and put anything silly in it right. After this it can
 * be painted without another thought. */
static int list_good(u32 *l, u32 n)
{
	u32 at = 0, ops = 0;

	while (at < n) {
		u32 op = l[at] & 255, k = l[at] >> 8, *v = l + at + 1, i;

		if (op >= OP_COUNT || k < op_words[op] || k > n - at - 1 ||
		    ++ops > OX_OPS_MAX)
			return 0;
		at += 1 + k;
		for (i = 0; i < (op == OP_LINE ? 4u : 2u); i++)
			v[i] = clamped(v[i], -16000, 16000);
		if (op == OP_LINE)
			v[4] = clamped(v[4], 1, 64);
		else if (op == OP_CIRCLE)
			v[2] = clamped(v[2], 0, 2000);
		else if (op != OP_TEXT)
			for (i = 2; i < 4; i++)
				v[i] = clamped(v[i], 0, 8000);
		if (op == OP_ROUND || op == OP_FRAME) {
			v[4] = clamped(v[4], 0, 2000);
			v[6] = clamped(v[6], 0, op == OP_ROUND ? 255 : 64);
		}
		if (op == OP_TEXT || op == OP_BUTTON) {
			if (l[at - 1] >> 24)
				return 0;	/* no end to the words */
			if (op == OP_TEXT)
				v[2] = v[2] < FONT_COUNT ? v[2] : FONT_UI;
			else
				v[4] = v[4] <= BTN_QUIET ? v[4] : BTN_NORMAL;
		}
		if (op == OP_IMAGE &&
		    (v[4] < 1 || v[5] < 1 || v[4] > 1024 || v[5] > 1024 ||
		     k != 6 + v[4] * v[5]))
			return 0;
		if (op == OP_SCREEN &&
		    (v[4] < 1 || v[5] < 1 || v[4] > 1024 || v[5] > 1024 ||
		     k != 6 + 256 + (v[4] * v[5] + 3) / 4))
			return 0;
	}
	return 1;
}

static void paint(const struct proc *p, int ox, int oy)
{
	const u32 *l = p->list, *end = l + p->list_n / 4;

	while (l < end) {
		const u32 *v = l + 1;
		int x = ox + (int)v[0], y = oy + (int)v[1];
		int a = (int)v[2], b = (int)v[3];

		switch (*l & 255) {
		case OP_FILL:
			fb_fill(x, y, a, b, v[4]);
			break;
		case OP_ROUND:
			if (a && b)
				fb_round_rect_aa(x, y, a, b, (int)v[4], v[5],
						 (u8)v[6]);
			break;
		case OP_FRAME:
			if (a && b)
				fb_round_frame_aa(x, y, a, b, (int)v[4], v[5],
						  255, (int)v[6]);
			break;
		case OP_LINE:
			fb_line(x, y, ox + a, oy + b, (int)v[4], v[5], 255);
			break;
		case OP_CIRCLE:
			fb_circle(x, y, a, v[3], 255);
			break;
		case OP_TEXT:
			fb_text_f(x, y, (const char *)(v + 4), a, v[3]);
			break;
		case OP_BUTTON:
			ui_button(x, y, a, b, (const char *)(v + 6), 0,
				  v[5] != 0, (int)v[4]);
			break;
		case OP_IMAGE:
			if (a && b)
				fb_blit_fit(x, y, a, b, v + 6, (int)v[4],
					    (int)v[5], C_WIN);
			break;
		case OP_SCREEN:
			fb_blit_screen(x, y, a, b, (const u8 *)(v + 6 + 256),
				       v + 6, (int)v[4], (int)v[5]);
			break;
		}
		l += 1 + (*l >> 8);
	}
}

/* Changes when anything it asked about to draw with has. */
static u32 look(void)
{
	return C_WIN * 31 + C_TEXT * 17 + C_ACCENT * 7 + C_FIELD * 3 +
	       C_FILL + (u32)fb_scale();
}

/* ------------------------------------------------------------------ *
 * The window
 * ------------------------------------------------------------------ */
static void happen(struct window *w, int what, int a, int b, int c)
{
	struct proc *p = w->data;
	struct event *e;

	if (!p)
		return;
	e = p->qn ? &p->q[p->qn - 1] : NULL;
	/* Where the pointer is now is what counts, not all of the way. */
	if (e && e->what == what && what == EV_DRAG) {
		e->a = a;
		e->b = b;
		return;
	}
	if (p->qn == NEVENTS)
		return;
	p->q[p->qn++] = (struct event){ what, a, b, c };
}

static void on_draw(struct window *w)
{
	struct proc *p = w->data;

	if (!p)
		return;
	paint(p, w->x, w->y);
	if (p->stuck) {
		fb_round_rect_aa(w->x + w->w / 2 - 110, w->y + w->h / 2 - 17,
				 220, 34, 17, C_TEXT, 230);
		fb_text_f(w->x + (w->w - fb_text_wf("It is not answering",
			  FONT_UI)) / 2, w->y + (w->h - UI_LINE) / 2,
			  "It is not answering", FONT_UI, C_WIN);
	}
	if (p->seen_w != w->w || p->seen_h != w->h || p->seen_look != look())
		p->want_draw = 1;
}

static void on_key(struct window *w, int k)
{
	if (w->data && !((struct proc *)w->data)->games_keys)
		happen(w, EV_KEY, k, 0, 0);
}
static void on_press(struct window *w, int k, int down)
{
	if (w->data)
		happen(w, EV_PRESS, k, down, 0);
}
static void on_wheel(struct window *w, int n) { happen(w, EV_WHEEL, n, 0, 0); }
static void on_motion(struct window *w, int x, int y)
{
	happen(w, EV_DRAG, x, y, 0);
}
static void on_click(struct window *w, int x, int y, int down, int dbl)
{
	happen(w, EV_CLICK, x, y, (down ? 1 : 0) | (dbl ? 2 : 0));
}
static void on_tick(struct window *w)
{
	if (w->data)
		((struct proc *)w->data)->want_tick = 1;
}

static void on_closed(struct window *w)
{
	struct proc *p = w->data;

	w->data = NULL;			/* not the window's to free */
	if (!p)
		return;
	p->w = NULL;
	hush(p);
	p->qn = p->want_tick = p->want_draw = 0;
	p->closing = p->want_closed = 1;
	p->born = 0;			/* counts what is left to it */
	if (p->stuck)
		p->dead = 1;
}

static int sys_open(const u32 *a)
{
	struct proc *p = now;
	const char *t = its_text(a[0], 200);
	struct window *w;

	if (p->w || p->closing || !t)
		return 0;
	strzcpy(p->wtitle, t, sizeof(p->wtitle));
	w = win_open(p->wtitle, 0, 0, (int)clamped(a[1], 120, 4000),
		     (int)clamped(a[2], 80, 4000));
	if (!w)
		return 0;
	p->w = w;
	w->data = p;
	w->app = p->id;
	w->min_w = (int)clamped(a[3], WIN_MIN_W, 2000);
	w->min_h = (int)clamped(a[4], WIN_MIN_H, 2000);
	w->draw = on_draw;
	w->key = on_key;
	w->press = p->games_keys ? on_press : NULL;
	w->click = on_click;
	w->motion = on_motion;
	w->wheel = on_wheel;
	w->tick = on_tick;
	w->closed = on_closed;
	w->tick_ms = clamped(a[5], 0, 3600000);
	w->tick_at = timer_ms() + w->tick_ms;
	p->want_draw = 1;
	win_focus(w);
	return 1;
}

static int sys_show(u32 at, u32 n)
{
	struct proc *p = now;

	if ((n & 3) || n > OX_LIST_MAX || !its_to_read(at, n))
		return 0;
	if (n > p->list_cap) {
		u32 cap = (n + n / 2 + PAGE_SIZE) & ~(PAGE_SIZE - 1);
		u32 *l = big_alloc(cap);

		if (!l)
			return 0;
		if (p->list)
			big_free(p->list, p->list_cap);
		p->list = l;
		p->list_cap = cap;
	}
	memcpy(p->list, (const void *)at, n);
	p->list_n = list_good(p->list, n / 4) ? n : 0;
	if (p->w)
		gui_damage_body(p->w);
	return p->list_n == n;
}

/* ------------------------------------------------------------------ *
 * Its files: Apps/<title>/<name>, and no others
 * ------------------------------------------------------------------ */
#define FOLDER "Apps"

static int path_of(u32 name, char *out)
{
	const char *s = its_text(name, 32), *c;

	if (!s || !*s || *s == '.')
		return 0;
	for (c = s; *c; c++)
		if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
		      (*c >= '0' && *c <= '9') || *c == '.' || *c == '_' ||
		      *c == '-' || *c == ' '))
			return 0;
	snprintf(out, FS_NAME_MAX, FOLDER "/%s/%s", now->title, s);
	return 1;
}

static int sys_read(const u32 *a)
{
	char path[FS_NAME_MAX];
	struct fs_file *f;
	u32 n;

	if ((s32)a[2] < 0 || !its_to_write(a[1], a[2]) || !path_of(a[0], path))
		return -1;
	f = fs_find(path);
	if (!f)
		return -1;
	n = f->size < a[2] ? f->size : a[2];
	memcpy((void *)a[1], f->data, n);
	return (int)n;
}

static int sys_write(const u32 *a)
{
	char path[FS_NAME_MAX], dir[FS_NAME_MAX];
	u32 sum = a[2], files = 0;
	int i;

	if ((s32)a[2] < 0 || !its_to_read(a[1], a[2]) || !path_of(a[0], path))
		return -1;
	fs_parent(path, dir);
	for (i = 0; i < fs_count(); i++) {
		const struct fs_file *f = fs_at(i);

		if (f && fs_under(f->name, dir) && strcmp(f->name, path)) {
			sum += f->size;
			files++;
		}
	}
	if (sum > DISK_MAX || files > 64)
		return -1;
	return fs_write(path, (const char *)a[1], a[2]) < 0 ? -1 : (int)a[2];
}

/* ------------------------------------------------------------------ *
 * What it can ask for
 * ------------------------------------------------------------------ */
static u32 color_of(u32 which)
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

static int font_of(u32 f) { return f < FONT_COUNT ? (int)f : FONT_UI; }

void proc_syscall(struct regs *r)
{
	static const u8 args[SYS_COUNT] = {
		[SYS_OPEN] = 6, [SYS_TICK] = 1, [SYS_SHOW] = 2,
		[SYS_TEXT_W] = 2, [SYS_TEXT_H] = 1, [SYS_COLOR] = 1,
		[SYS_READ] = 3, [SYS_WRITE] = 3, [SYS_REMOVE] = 1,
		[SYS_CLOCK] = 1, [SYS_BEEP] = 2, [SYS_LOG] = 1,
		[SYS_NOTICE] = 1, [SYS_SOUND] = 3,
	};
	struct proc *p = now;
	struct window *w = p->w;
	u32 a[8], what = r->eax;
	char path[FS_NAME_MAX];
	const char *s;
	int v = 0;

	sti();
	if (what >= SYS_COUNT ||
	    (args[what] && !its_to_read(r->edx, args[what] * 4u))) {
		proc_fault(r, "a call that makes no sense");
		return;
	}
	memcpy(a, (const void *)r->edx, args[what] * 4u);

	switch (what) {
	case SYS_DONE:
		p->running = 0;
		cli();
		leave();
		break;
	case SYS_OPEN:   v = sys_open(a); break;
	case SYS_CLOSE:  p->quit = 1; break;
	case SYS_SIZE:   v = w ? w->w << 16 | (w->h & 0xffff) : 0; break;
	case SYS_REDRAW: p->want_draw = !p->closing; break;
	case SYS_TICK:
		if (w) {
			w->tick_ms = (s32)a[0] <= 0 ? 0 : a[0] < 10 ? 10 : a[0];
			w->tick_at = timer_ms() + w->tick_ms;
			if (!w->tick_ms)
				p->want_tick = 0;
		}
		break;
	case SYS_SHOW:   v = sys_show(a[0], a[1]); break;
	case SYS_TEXT_W:
		s = its_text(a[0], 4096);
		v = s ? fb_text_wf(s, font_of(a[1])) : 0;
		break;
	case SYS_TEXT_H: v = fb_font_line(font_of(a[0])); break;
	case SYS_COLOR:  v = (int)color_of(a[0]); break;
	case SYS_READ:   v = sys_read(a); break;
	case SYS_WRITE:  v = sys_write(a); break;
	case SYS_REMOVE:
		v = path_of(a[0], path) && fs_find(path) ? fs_delete(path)
							 : -1;
		break;
	case SYS_MS:     v = (int)timer_ms(); break;
	case SYS_CLOCK:
		if (its_to_write(a[0], sizeof(struct ox_time))) {
			struct ox_time *t = (struct ox_time *)a[0];
			struct rtc_time n;

			rtc_read(&n);
			t->sec = n.sec; t->min = n.min; t->hour = n.hour;
			t->day = n.day; t->month = n.month; t->year = n.year;
		}
		break;
	case SYS_RANDOM: v = (int)rng_u32(); break;
	case SYS_BEEP:
		if ((s32)a[0] > 20 && (s32)a[1] > 0)
			beep(a[0] > 20000 ? 20000 : a[0],
			     a[1] > 1000 ? 1000 : a[1]);
		break;
	case SYS_NOTICE: {
		char from[48];

		/* Always with its own name over it, so that it cannot pass
		 * for Orvix, and not so often that it is all one sees. */
		s = its_text(a[0], 80);
		if (s && (!p->noted || timer_ms() - p->noted > 10000)) {
			p->noted = timer_ms() | 1;
			snprintf(from, sizeof(from), ":%s", p->title);
			gui_notice(p->title, s, NOTE_PLAIN, from);
		}
		break;
	}
	case SYS_KEYS:
		p->games_keys = 1;
		if (w)
			w->press = on_press;
		break;
	case SYS_SOUND:
		if (a[1] > STREAM || a[2] < 4000 || a[2] > 48000 ||
		    !its_to_read(a[0], a[1] * 4) || !p->w)
			v = -1;
		else
			v = sound_stream((const s16 *)a[0], a[1], a[2]);
		if (v >= 0)
			p->sounded = 1;
		break;
	case SYS_LOG:
		s = its_text(a[0], 240);
		if (s) {
			char line[272];
			int i;

			/* On a line of its own, and nothing but words: this
			 * is where the kernel's own messages go. */
			snprintf(line, sizeof(line), "%s: %s", p->title, s);
			for (i = 0; line[i]; i++)
				if (line[i] < ' ' || line[i] > '~')
					line[i] = ' ';
			serial_puts(line);
			serial_putc('\n');
		}
		break;
	}
	r->eax = (u32)v;
	cli();
}

/* ------------------------------------------------------------------ *
 * Starting, and taking turns
 * ------------------------------------------------------------------ */
const char *proc_start(const struct prog *g, int id)
{
	static const char no_room[] = "There is not enough memory.";
	struct proc *p = NULL;
	u32 heap = (g->heap + 4095) & ~4095u, base, i, span;
	struct event e = { EV_INIT, 0, 0, 0 };
	int k;

	for (k = 0; k < NPROC; k++) {
		/* It is being opened again before it has quite gone. */
		if (procs[k].used && procs[k].id == id)
			bury(&procs[k]);
		if (!procs[k].used)
			p = &procs[k];
	}
	if (!p)
		return "Too many applications are open.";
	memset(p, 0, sizeof(*p));
	p->used = 1;
	p->id = id;
	strzcpy(p->name, g->name, sizeof(p->name));
	strzcpy(p->title, g->title, sizeof(p->title));
	span = (g->size + g->bss + 4095) & ~4095u;
	p->frames = (USTACK + span + heap) / PAGE_SIZE;
	p->mem = palloc_contig(p->frames);
	p->kstack = big_alloc(KSTACK);
	if (!p->mem || !p->kstack) {
		bury(p);
		return no_room;
	}
	p->kstack[0] = MARK;
	memset(p->mem, 0, p->frames * PAGE_SIZE);
	base = (u32)p->mem + USTACK;
	memcpy((void *)base, g->image, g->size);
	for (i = 0; i < g->nrel; i++) {
		u32 at, v;

		memcpy(&at, g->rel + i * 4, 4);
		memcpy(&v, (u8 *)base + at, 4);
		v += base;
		memcpy((u8 *)base + at, &v, 4);
	}
	p->entry = base + g->entry;
	p->code = base + g->code;
	p->fixed = p->data = base + g->fixed;
	p->top = (u32)p->mem + p->frames * PAGE_SIZE;
	e.a = (int)(base + span);
	e.b = (int)heap;
	begin(p, &e);
	return NULL;
}

/* The next thing it has to be told, if any. */
static int next(struct proc *p, struct event *e)
{
	memset(e, 0, sizeof(*e));
	if (p->qn) {
		*e = p->q[0];
		memmove(p->q, p->q + 1, (size_t)--p->qn * sizeof(p->q[0]));
	} else if (p->want_tick) {
		p->want_tick = 0;
		e->what = EV_TICK;
	} else if (p->want_draw && p->w) {
		p->want_draw = 0;
		p->seen_w = p->w->w;
		p->seen_h = p->w->h;
		p->seen_look = look();
		e->what = EV_DRAW;
	} else if (p->want_closed) {
		p->want_closed = 0;
		e->what = EV_CLOSED;
	} else {
		return 0;
	}
	return 1;
}

static void step(struct proc *p)
{
	struct event e;
	int k;

	for (k = 0; k < NEVENTS + 4 && !p->dead; k++) {
		u32 before = p->ran;

		if (!p->running) {
			if (!next(p, &e))
				break;
			begin(p, &e);
			before = 0;
		}
		turn(p);
		p->born += p->ran - before;
		if (p->running)
			break;			/* somebody else's turn */
		if (p->stuck) {
			p->stuck = 0;
			gui_invalidate();
		}
		if (p->quit && p->w)
			win_close(p->w);
	}
	if (!p->dead && p->running && p->w && !p->stuck && p->ran > STUCK_MS) {
		p->stuck = 1;
		serial_puts("[orvix] not answering: ");
		serial_puts(p->name);
		serial_putc('\n');
		gui_invalidate();
	}
	if (p->dead) {
		char title[21];
		const char *why = p->why;

		strzcpy(title, p->title, sizeof(title));
		if (p->w) {
			p->w->data = NULL;
			win_close(p->w);
		}
		bury(p);
		if (why)
			app_alert(title, why,
				  "It has been closed. Nothing else was "
				  "touched.");
		return;
	}
	/* Closed and all put away, or it never opened a window. */
	if ((!p->running && !p->w && !p->want_closed) ||
	    (p->closing && p->born > LAST_MS))
		bury(p);
}

void proc_poll(void)
{
	int i;

	if (now)
		return;
	for (i = 0; i < NPROC; i++)
		if (procs[i].used)
			step(&procs[i]);
}

int proc_busy(void)
{
	int i;

	for (i = 0; i < NPROC; i++) {
		const struct proc *p = &procs[i];

		if (p->used && (p->running || p->qn || p->want_tick ||
				p->want_closed || (p->want_draw && p->w)))
			return 1;
	}
	return 0;
}

void proc_finish(void)
{
	u32 at = timer_ms();
	int i, left = 1;

	for (i = 0; i < NPROC; i++)
		if (procs[i].w)
			win_close(procs[i].w);
	while (left && timer_ms() - at < 2 * LAST_MS)
		for (i = left = 0; i < NPROC; i++)
			if (procs[i].used && procs[i].closing) {
				step(&procs[i]);
				left = 1;
			}
}

int proc_count(void)
{
	int i, n = 0;

	for (i = 0; i < NPROC; i++)
		n += procs[i].used;
	return n;
}
