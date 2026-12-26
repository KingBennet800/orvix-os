/* Orvix OS - Clock
 *
 * The time, an alarm, a timer and a stopwatch. What is running is kept here
 * and not in the window, and clock_poll() looks after it from the desktop's
 * own loop: closing the window does not stop the eggs from being ready.
 */
#include "gui.h"
#include "notes.h"

#define CL_FOOT 98
#define CL_TABS 48			/* the row of them at the top */
#define CL_FILE "clock.state"
#define LAPS    5

enum { T_CLOCK, T_ALARM, T_TIMER, T_WATCH, TABS };
static const char *const tab_name[TABS] = {
	"Clock", "Alarm", "Timer", "Stopwatch",
};

struct clock {
	struct rtc_time t;
	int tab, pressed;
};

static int alarm_h = 7, alarm_m = 30, alarm_on;
static int alarm_said = -1;		/* the minute it last went off in */
static u32 timer_end, timer_left = 5 * 60000, timer_set = 5 * 60000;
static int timer_runs;
static u32 watch_from, watch_ms;	/* so much, and since then */
static int watch_runs;
static u32 lap[LAPS];
static int laps;

/* ---- what runs ------------------------------------------------------ */
static void clock_keep(void)
{
	char buf[32];
	int n = snprintf(buf, sizeof(buf), "alarm %02d:%02d %s\n", alarm_h,
			 alarm_m, alarm_on ? "on" : "off");

	fs_write(CL_FILE, buf, (u32)n);
}

static void clock_recall(void)
{
	struct fs_file *f = fs_find(CL_FILE);
	int h, m;

	if (!f || f->size < 14 || strncmp(f->data, "alarm ", 6))
		return;
	h = atoi(f->data + 6);
	m = atoi(f->data + 9);
	if (h < 0 || h > 23 || m < 0 || m > 59)
		return;
	alarm_h = h;
	alarm_m = m;
	alarm_on = f->data[13] == 'n';
}

static void timer_go(u32 ms)
{
	timer_end = timer_ms() + ms;
	timer_runs = 1;
}

static void timer_stop(void)
{
	s32 left = (s32)(timer_end - timer_ms());

	if (timer_runs)
		timer_left = left > 0 ? (u32)left : 0;
	timer_runs = 0;
}

static u32 timer_now(void)
{
	s32 left = (s32)(timer_end - timer_ms());

	return !timer_runs ? timer_left : left > 0 ? (u32)left : 0;
}

static u32 watch_now(void)
{
	return watch_ms + (watch_runs ? timer_ms() - watch_from : 0);
}

/* Called once a second. */
void clock_poll(void)
{
	static int started;
	struct rtc_time t;
	char buf[24];

	if (!started) {
		started = 1;
		clock_recall();
	}
	if (timer_runs && (s32)(timer_ms() - timer_end) >= 0) {
		timer_runs = 0;
		timer_left = timer_set;
		gui_notice("Timer", "Time is up.", NOTE_RINGS, ":Clock");
	}
	if (!alarm_on)
		return;
	rtc_read(&t);
	if (t.hour != alarm_h || t.min != alarm_m) {
		alarm_said = -1;
	} else if (alarm_said != t.min) {
		alarm_said = t.min;
		snprintf(buf, sizeof(buf), "It is %d:%02d.", alarm_h,
			 alarm_m);
		gui_notice("Alarm", buf, NOTE_RINGS, ":Clock");
	}
}

/* From the terminal. */
void clock_timer(u32 ms)
{
	timer_set = timer_left = ms;
	timer_go(ms);
}

/* ---- the face ------------------------------------------------------- */
/* Where a point at radius `r` and `num/den` of a turn clockwise from
 * twelve o'clock lands.
 *
 * A sixty-step sine table would be the obvious thing; this is a quarter
 * turn of one, mirrored, which is the same numbers in a quarter of the
 * space. The kernel's own code is built -mgeneral-regs-only and has no
 * floating point in it at all, so the trigonometry is a table.
 */
static void cl_point(int cx, int cy, int r, int num, int den,
		     int *ox, int *oy)
{
	static const s16 sin60[16] = {
		0, 105, 208, 309, 407, 500, 588, 669,
		743, 809, 866, 914, 951, 978, 995, 1000
	};
	int step = num * 60 / den;
	int q = step % 15, quad = (step / 15) % 4;
	int sn, cs;

	switch (quad) {
	case 0:  sn =  sin60[q];      cs =  sin60[15 - q]; break;
	case 1:  sn =  sin60[15 - q]; cs = -sin60[q];      break;
	case 2:  sn = -sin60[q];      cs = -sin60[15 - q]; break;
	default: sn = -sin60[15 - q]; cs =  sin60[q];      break;
	}

	*ox = cx + sn * r / 1000;
	*oy = cy - cs * r / 1000;
}

/* A hand: a line from the centre out to `r`. */
static void cl_hand(int cx, int cy, int r, int num, int den, int thick,
		    u32 color)
{
	int x, y;

	cl_point(cx, cy, r, num, den, &x, &y);
	fb_line(cx, cy, x, y, thick, color, 255);
}

/* An hour mark: a short tick at the rim, between two radii. Drawn as a
 * segment rather than as a long line with the inner part painted over,
 * because painting over an anti-aliased line leaves the line. */
static void cl_tick(int cx, int cy, int inner, int outer, int num, int den,
		    int thick, u32 color)
{
	int x0, y0, x1, y1;

	cl_point(cx, cy, inner, num, den, &x0, &y0);
	cl_point(cx, cy, outer, num, den, &x1, &y1);
	fb_line(x0, y0, x1, y1, thick, color, 255);
}

static void face_draw(struct window *w, const struct rtc_time t)
{
	int cx = w->x + w->w / 2, room = w->h - CL_TABS - CL_FOOT;
	int face = (w->w < room ? w->w : room) - 24;
	int cy = w->y + CL_TABS + 12 + face / 2;
	int r = face / 2;
	char buf[32];
	int i;

	fb_circle(cx, cy, r, C_FIELD, 255);
	fb_round_frame_aa(cx - r, cy - r, r * 2, r * 2, r, C_SEP, 255, 1);

	/* Twelve marks, the quarters longer and darker. No numerals: at
	 * this size they would be three pixels tall and read as dirt. */
	for (i = 0; i < 12; i++) {
		int quarter = (i % 3 == 0);

		cl_tick(cx, cy, r - (quarter ? 18 : 13), r - 9, i, 12,
			quarter ? 3 : 2,
			quarter ? C_TEXT_2 : C_TEXT_3);
	}

	cl_hand(cx, cy, r * 55 / 100, (t.hour % 12) * 60 + t.min, 720, 5,
		C_TEXT);
	cl_hand(cx, cy, r * 80 / 100, t.min, 60, 3, C_TEXT);
	if (cfg(S_SECONDS))
		cl_hand(cx, cy, r * 84 / 100, t.sec, 60, 2, C_ACCENT);
	fb_circle(cx, cy, 5, cfg(S_SECONDS) ? C_ACCENT : C_TEXT, 255);
	fb_circle(cx, cy, 2, C_FIELD, 255);

	{
		int hh = t.hour, tw;
		int y = w->y + w->h - CL_FOOT;
		const char *half = cfg(S_CLOCK24) ? ""
				 : (t.hour < 12 ? "am" : "pm");

		if (!cfg(S_CLOCK24)) {
			hh = hh % 12;
			if (!hh)
				hh = 12;
		}
		if (cfg(S_SECONDS))
			snprintf(buf, sizeof(buf), "%u:%02u:%02u",
				 hh, t.min, t.sec);
		else
			snprintf(buf, sizeof(buf), "%u:%02u", hh, t.min);
		tw = fb_text_wf(buf, FONT_DISPLAY);
		if (*half)
			tw += 6 + fb_text_wf(half, FONT_UI);
		fb_text_f(cx - tw / 2, y, buf, FONT_DISPLAY, C_TEXT);
		fb_text_f(cx + tw / 2 - fb_text_wf(half, FONT_UI), y + 27,
			  half, FONT_UI, C_TEXT_3);

		ui_date(buf, sizeof(buf), &t);
		fb_text_f(cx - fb_text_wf(buf, FONT_UI) / 2, y + 60, buf,
			  FONT_UI, C_TEXT_3);
	}
}

/* ---- the rest ------------------------------------------------------- */
struct spot { int x, y, w, h; const char *label; int style; };

enum { P_HU, P_HD, P_MU, P_MD, P_ALARM,			/* alarm */
       P_1 = 0, P_5, P_10, P_30, P_GO, P_RESET,		/* timer */
       P_RUN = 0, P_LAP };				/* stopwatch */

static struct spot spot(int x, int y, int w, int h, const char *label,
			int style)
{
	struct spot s = { x, y, w, h, label, style };

	return s;
}

/* The buttons of a tab: the same list to draw them and to find the one
 * under the pointer. */
static int cl_spots(struct window *w, int tab, struct spot *s)
{
	int mid = w->w / 2, y = CL_TABS + 46, n = 0;

	if (tab == T_ALARM) {
		s[n++] = spot(mid - 76, y - 34, 64, 30, "+", BTN_NORMAL);
		s[n++] = spot(mid - 76, y + 66, 64, 30, "-", BTN_NORMAL);
		s[n++] = spot(mid + 12, y - 34, 64, 30, "+", BTN_NORMAL);
		s[n++] = spot(mid + 12, y + 66, 64, 30, "-", BTN_NORMAL);
		s[n++] = spot(mid - 76, y + 118, 152, 36,
			      alarm_on ? "Turn off" : "Turn on",
			      alarm_on ? BTN_NORMAL : BTN_PRIMARY);
	} else if (tab == T_TIMER) {
		static const char *const add[] = {
			"+1 min", "+5", "+10", "+30" };
		int i, x = mid - 130;

		for (i = 0; i < 4; i++) {
			s[n++] = spot(x, y + 66, i ? 58 : 68, 30, add[i],
				      BTN_NORMAL);
			x += (i ? 58 : 68) + 6;
		}
		s[n++] = spot(mid - 130, y + 118, 158, 36,
			      timer_runs ? "Pause" : "Start", BTN_PRIMARY);
		s[n++] = spot(mid + 36, y + 118, 94, 36, "Clear", BTN_NORMAL);
	} else if (tab == T_WATCH) {
		s[n++] = spot(mid - 130, y + 66, 158, 36,
			      watch_runs ? "Stop" : "Start", BTN_PRIMARY);
		s[n++] = spot(mid + 36, y + 66, 94, 36,
			      watch_runs ? "Lap" : "Clear", BTN_NORMAL);
	}
	return n;
}

static void span(char *buf, int n, u32 ms, int tenths)
{
	u32 s = (ms + (tenths ? 0 : 999)) / 1000;

	if (s >= 3600)
		snprintf(buf, (size_t)n, "%u:%02u:%02u", s / 3600,
			 s / 60 % 60, s % 60);
	else if (tenths)
		snprintf(buf, (size_t)n, "%u:%02u.%u", s / 60, s % 60,
			 ms / 100 % 10);
	else
		snprintf(buf, (size_t)n, "%u:%02u", s / 60, s % 60);
}

/* Where a tab starts, and for TABS where the last one ends. Each is as wide
 * as its word and the same room around it, so the long one is not squeezed. */
static int tab_x(struct window *w, int n)
{
	int i, words = 0, before = 0;

	for (i = 0; i < TABS; i++) {
		int tw = fb_text_wf(tab_name[i], FONT_UI);

		words += tw;
		if (i < n)
			before += tw;
	}
	return 10 + before + (w->w - 20 - words) * n / TABS;
}

static void clock_draw(struct window *w)
{
	struct clock *c = w->data;
	struct spot s[8];
	int i, n, mid = w->x + w->w / 2;
	int y = w->y + CL_TABS + 46;
	char buf[32];

	fb_round_rect_aa(w->x + 10, w->y + 10, w->w - 20, 32, LIQUID ? 16 : 9,
			 C_CHIP, 255);
	for (i = 0; i < TABS; i++) {
		int x = w->x + tab_x(w, i);
		int tw = tab_x(w, i + 1) - tab_x(w, i);

		if (i == c->tab && !ui_glass(x + 1, w->y + 11, tw - 2, 30,
					     BTN_PRIMARY, 0, 1))
			fb_round_rect_aa(x + 3, w->y + 13, tw - 6, 26, 7,
					 C_FILL, 255);
		fb_text_f(x + (tw - fb_text_wf(tab_name[i], FONT_UI)) / 2,
			  w->y + 10 + (32 - fb_font_line(FONT_UI)) / 2,
			  tab_name[i], FONT_UI,
			  i == c->tab ? ui_primary_ink() : C_TEXT_2);
	}
	if (c->tab == T_CLOCK) {
		face_draw(w, c->t);
		return;
	}
	if (c->tab == T_ALARM) {
		u32 ink = alarm_on ? C_TEXT : C_TEXT_3;

		snprintf(buf, sizeof(buf), "%02d", alarm_h);
		fb_text_f(mid - 44 - fb_text_wf(buf, FONT_DISPLAY) / 2, y + 6,
			  buf, FONT_DISPLAY, ink);
		fb_text_f(mid - fb_text_wf(":", FONT_DISPLAY) / 2, y + 4, ":",
			  FONT_DISPLAY, ink);
		snprintf(buf, sizeof(buf), "%02d", alarm_m);
		fb_text_f(mid + 44 - fb_text_wf(buf, FONT_DISPLAY) / 2, y + 6,
			  buf, FONT_DISPLAY, ink);
		snprintf(buf, sizeof(buf), "%s",
			 alarm_on ? "Rings every day" : "Off");
		fb_text_f(mid - fb_text_wf(buf, FONT_UI) / 2, y + 170, buf,
			  FONT_UI, C_TEXT_3);
	} else {
		span(buf, sizeof(buf), c->tab == T_TIMER ? timer_now() :
		     watch_now(), c->tab == T_WATCH);
		fb_text_f(mid - fb_text_wf(buf, FONT_DISPLAY) / 2, y + 4, buf,
			  FONT_DISPLAY, C_TEXT);
	}
	for (i = 0; c->tab == T_WATCH && i < laps && i < LAPS; i++) {
		int ly = y + 120 + i * 24;

		snprintf(buf, sizeof(buf), "Lap %d", laps - i);
		fb_text_f(mid - 130, ly, buf, FONT_UI, C_TEXT_3);
		span(buf, sizeof(buf), lap[i], 1);
		fb_text_f(mid + 130 - fb_text_wf(buf, FONT_MONO), ly, buf,
			  FONT_MONO, C_TEXT);
	}
	n = cl_spots(w, c->tab, s);
	for (i = 0; i < n; i++)
		ui_button(w->x + s[i].x, w->y + s[i].y, s[i].w, s[i].h,
			  s[i].label, c->pressed == i, 1, s[i].style);
}

static void clock_do(int tab, int b)
{
	static const u8 add[] = { 1, 5, 10, 30 };
	int i;

	if (tab == T_ALARM) {
		if (b == P_HU || b == P_HD)
			alarm_h = (alarm_h + (b == P_HU ? 1 : 23)) % 24;
		else if (b == P_MU || b == P_MD)
			alarm_m = (alarm_m + (b == P_MU ? 5 : 55)) % 60;
		else
			alarm_on = !alarm_on;
		clock_keep();
	} else if (tab == T_TIMER) {
		if (b <= P_30) {
			u32 ms = add[b] * 60000u, now = timer_now();

			if (now + ms >= 24 * 3600000u)
				return;
			if (timer_runs)
				timer_end += ms;
			else		/* the first one is from nothing */
				timer_left = now == timer_set ? ms : now + ms;
			timer_set = timer_runs ? timer_set + ms : timer_left;
		} else if (b == P_GO) {
			if (timer_runs)
				timer_stop();
			else if (timer_left)
				timer_go(timer_left);
		} else {
			timer_runs = 0;
			timer_left = timer_set = 0;
		}
	} else if (b == P_RUN) {
		if (watch_runs)
			watch_ms = watch_now();
		watch_from = timer_ms();
		watch_runs = !watch_runs;
	} else if (watch_runs) {
		for (i = LAPS - 1; i > 0; i--)
			lap[i] = lap[i - 1];
		lap[0] = watch_now();
		laps++;
	} else {
		watch_ms = 0;
		laps = 0;
	}
}

/* The time is taken here, once a second, and not when drawing: something
 * moving in front of the clock repaints part of it at any moment, and
 * would paint that part with a later second than the rest. */
static void clock_tick(struct window *w)
{
	struct clock *c = w->data;

	rtc_read(&c->t);
	w->tick_ms = c->tab == T_WATCH && watch_runs ? 100 :
		     c->tab == T_TIMER && timer_runs ? 250 : 1000;
	gui_damage_body(w);
}

static void clock_click(struct window *w, int x, int y, int down, int dbl)
{
	struct clock *c = w->data;
	struct spot s[8];
	int i, n = cl_spots(w, c->tab, s);

	(void)dbl;
	if (down && y < CL_TABS) {
		for (i = 0; i < TABS; i++)
			if (x >= tab_x(w, i) && x < tab_x(w, i + 1))
				c->tab = i;
	} else if (down) {
		for (i = 0; i < n; i++)
			if (ui_hit(x, y, s[i].x, s[i].y, s[i].w, s[i].h))
				c->pressed = i;
	} else if (c->pressed >= 0) {
		i = c->pressed;
		c->pressed = -1;
		if (i < n && ui_hit(x, y, s[i].x, s[i].y, s[i].w, s[i].h))
			clock_do(c->tab, i);
	}
	clock_tick(w);
}

/* So that letting go of a button somewhere else is heard of too. */
static void clock_motion(struct window *w, int x, int y)
{
	(void)w; (void)x; (void)y;
}

static void clock_key(struct window *w, int key)
{
	struct clock *c = w->data;

	if (key == KEY_LEFT || key == KEY_RIGHT || key == '\t')
		c->tab = (c->tab + (key == KEY_LEFT ? TABS - 1 : 1)) % TABS;
	else if (key == ' ' || key == '\n')
		clock_do(c->tab, c->tab == T_ALARM ? P_ALARM :
			 c->tab == T_TIMER ? P_GO : P_RUN);
	else
		return;
	clock_tick(w);
}

void app_clock(void)
{
	struct window *w = win_open("Clock", 0, 0, 340, 420);
	struct clock *c;

	if (!w)
		return;
	c = kcalloc(1, sizeof(*c));
	if (!c) {
		win_close(w);
		return;
	}
	c->pressed = -1;
	rtc_read(&c->t);
	w->data = c;
	w->min_w = 300;
	w->min_h = 320;
	w->draw = clock_draw;
	w->click = clock_click;
	w->motion = clock_motion;
	w->key = clock_key;
	w->tick = clock_tick;
	w->tick_ms = 1000;
	win_focus(w);
}
