/* Orvix OS - notices
 *
 * Something has happened that nobody was looking at: a timer is done, a
 * picture is saved. It comes up in the top corner, goes by itself, and one
 * that rings does so until it is clicked or half a minute has passed.
 *
 * The last of them are kept until the machine is switched off, in a list
 * over the quick settings. With "Do not disturb" they go straight there,
 * but for those that ring: somebody has set an alarm to be disturbed.
 */
#include "gui.h"
#include "lock.h"
#include "notes.h"
#include "pills.h"
#include "sound.h"
#include "update.h"

struct note {
	char head[32], body[80], opens[FS_NAME_MAX];
	u8   hour, min;
};

/* ------------------------------------------------------------------ *
 * The one in the corner
 * ------------------------------------------------------------------ */
#define NOTE_W 320
#define NOTE_H 62
#define NOTE_X (fb_width() - NOTE_W - 24)
#define NOTE_Y 24

static struct note up;
static u32 note_end, note_next;
static int note_on, note_rings;

static void keep(const struct note *n);

static void note_damage(void)
{
	gui_damage(NOTE_X - 30, NOTE_Y - 20, NOTE_W + 60, NOTE_H + 60);
}

void gui_notice(const char *head, const char *body, int how,
		const char *opens)
{
	struct rtc_time t;
	struct note n;

	serial_puts("[orvix] notice: ");
	serial_puts(head);
	serial_puts(": ");
	serial_puts(body);
	serial_putc('\n');
	memset(&n, 0, sizeof(n));
	strzcpy(n.head, head, sizeof(n.head));
	strzcpy(n.body, body, sizeof(n.body));
	if (opens)
		strzcpy(n.opens, opens, sizeof(n.opens));
	rtc_read(&t);
	n.hour = (u8)t.hour;
	n.min = (u8)t.min;
	if (how != NOTE_PASSING)
		keep(&n);
	/* What rings is not to be pushed aside by what does not. */
	if (how != NOTE_RINGS && ((note_on && note_rings) ||
				  (cfg(S_QUIET) && how == NOTE_PLAIN)))
		return;
	up = n;
	note_rings = how == NOTE_RINGS;
	note_on = 1;
	if (!note_rings && strcmp(head, "Screenshot"))	/* that has clicked */
		sound_play(SND_NOTICE);
	note_next = timer_ms();
	note_end = note_next + (note_rings ? 30000 : 4500);
	note_damage();
}

static void notice_end(void)
{
	if (note_rings)
		beep_off();
	note_on = note_rings = 0;
	note_damage();
}

int  notice_shown(void) { return note_on; }

void notice_off(void)
{
	if (note_on)
		notice_end();
}

/* Two short notes, then a rest. */
void notes_poll(void)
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

static void bring_up(const char *what)
{
	int i;

	if (!*what || lock_on())
		return;
	if (*what != ':') {
		if (fs_find(what))
			app_open_file(what);
		else
			app_alert(fs_base(what), "It is not there any more.",
				  "");
		return;
	}
	if (!strcmp(what, ":Updates")) {
		app_updates();
		return;
	}
	for (i = 0; i < rail_entries(); i++)
		if (rail_entry(i) && !strcmp(rail_entry(i), what + 1)) {
			rail_reveal(i);
			return;
		}
}

void notice_rect(struct rect *r)
{
	*r = (struct rect){ NOTE_X, NOTE_Y, NOTE_W, NOTE_H };
	if (!note_on)
		r->w = r->h = 0;
}

int notice_press(int mx, int my)
{
	int rang = note_rings;

	if (!note_on || !ui_hit(mx, my, NOTE_X, NOTE_Y, NOTE_W, NOTE_H))
		return 0;
	notice_end();
	if (!rang)			/* else it was to have it quiet */
		bring_up(up.opens);
	return 1;
}

void notice_draw(void)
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
	fb_text_f(x + 28, y + 11, up.head, FONT_UI_BOLD, C_TEXT);
	/* Not everything is for whoever walks by. */
	ui_text_fit(x + 28, y + 32, NOTE_W - 44, lock_on() && !note_rings ?
		    "Unlock to read it" : up.body, FONT_UI, C_TEXT_2);
}

/* ------------------------------------------------------------------ *
 * What there has been
 * ------------------------------------------------------------------ */
#define KEPT   16
#define TOP    42			/* the line over them */
#define ROW    58
#define ROWS   5
#define IN     14

static struct note list[KEPT];		/* the newest first */
static int count, unread, open_now, first, at = -1;
enum { ON_QUIET = 100, ON_CLEAR };

int notes_unread(void) { return unread; }

static void keep(const struct note *n)
{
	int i, from = 0;

	/* The same thing again: once is enough, with the new time. */
	while (from < count && (strcmp(list[from].head, n->head) ||
				strcmp(list[from].body, n->body)))
		from++;
	if (from == count) {
		if (count < KEPT)
			count++;
		else
			from--;
	}
	for (i = from; i > 0; i--)
		list[i] = list[i - 1];
	list[0] = *n;
	if (!open_now && unread < KEPT)
		unread++;
	if (unread > count)
		unread = count;
	if (open_now)
		gui_invalidate();
}

static int rows(void)
{
	struct rect q;
	int fit;

	quick_rect(&q);
	fit = (q.y - 20 - TOP - IN) / ROW;
	if (fit > ROWS)
		fit = ROWS;
	return count < fit ? count : fit < 0 ? 0 : fit;
}

void notes_rect(struct rect *r)
{
	int n = rows();

	quick_rect(r);
	r->h = open_now && r->w && r->y > TOP + 20 ?
	       TOP + n * ROW + (n ? 8 : 2) : 0;
	r->y -= 10 + r->h;
	if (!r->h)
		r->w = 0;
}

static void repaint(void)
{
	struct rect r;

	notes_rect(&r);
	gui_damage(r.x - 30, r.y - 30, r.w + 60, r.h + 60);
}

void notes_open(int yes)
{
	open_now = yes;
	first = 0;
	at = -1;
	if (yes)
		unread = 0;
}

static void part(int i, struct rect *b)
{
	struct rect r;

	notes_rect(&r);
	if (i == ON_CLEAR)
		*b = (struct rect){ r.x + r.w - IN - 62, r.y + 8, 62, 26 };
	else if (i == ON_QUIET)
		*b = (struct rect){ r.x + r.w - IN - (count ? 100 : 30),
				    r.y + 6, 30, 30 };
	else
		*b = (struct rect){ r.x + 8, r.y + TOP + (i - first) * ROW,
				    r.w - 16, ROW - 4 };
}

void notes_draw(void)
{
	struct rect r, b;
	int i, n = rows();

	notes_rect(&r);
	if (!r.w)
		return;
	if (first > count - n)
		first = count - n;
	if (cfg(S_SHADOWS))
		fb_shadow(r.x, r.y, r.w, r.h, 20, 22, 8);
	fb_frost(r.x, r.y, r.w, r.h, 20, C_WIN, 215);
	fb_round_frame_aa(r.x, r.y, r.w, r.h, 20, C_SEP, 255, 1);
	fb_text_f(r.x + IN + 6, r.y + 12, cfg(S_QUIET) ? "Do not disturb" :
		  count ? "Notifications" : "No notifications", FONT_UI_BOLD,
		  C_TEXT);

	part(ON_QUIET, &b);
	if (cfg(S_QUIET) || at == ON_QUIET)
		fb_circle(b.x + 15, b.y + 15, 15, cfg(S_QUIET) ? C_FILL :
			  C_CHIP, 255);
	pill_bell(cfg(S_QUIET), b.x + 3, b.y + 3,
		  cfg(S_QUIET) ? C_WHITE : C_TEXT);
	if (count) {
		part(ON_CLEAR, &b);
		ui_button(b.x, b.y, b.w, b.h, "Clear", 0, 1,
			  at == ON_CLEAR ? BTN_PRIMARY : BTN_NORMAL);
	}

	for (i = first; i < first + n; i++) {
		const struct note *t = &list[i];
		char when[16];
		int h = t->hour, tw;

		if (!cfg(S_CLOCK24)) {
			h %= 12;
			h = h ? h : 12;
		}
		snprintf(when, sizeof(when), cfg(S_CLOCK24) ? "%02d:%02d" :
			 "%d:%02d", h, t->min);
		part(i, &b);
		fb_round_rect_aa(b.x, b.y, b.w, b.h, 13, C_CHIP, 255);
		if (i == at)
			fb_round_rect_aa(b.x, b.y, b.w, b.h, 13, C_TEXT, 18);
		tw = fb_text_wf(when, FONT_UI);
		fb_text_f(b.x + b.w - 14 - tw, b.y + 8, when, FONT_UI,
			  C_TEXT_3);
		ui_text_fit(b.x + 14, b.y + 8, b.w - 42 - tw, t->head,
			    FONT_UI_BOLD, C_TEXT);
		ui_text_fit(b.x + 14, b.y + 27, b.w - 28, t->body, FONT_UI,
			    C_TEXT_2);
	}
	if (count > n)
		ui_scrollbar(r.x + r.w - 7, r.y + TOP, n * ROW - 4, first,
			     count, n);
}

/* ------------------------------------------------------------------ *
 * What is done with it
 * ------------------------------------------------------------------ */
static int under(int mx, int my)
{
	struct rect b;
	int i, n = rows();

	for (i = count ? ON_CLEAR : ON_QUIET; i >= ON_QUIET; i--) {
		part(i, &b);
		if (ui_hit(mx, my, b.x, b.y, b.w, b.h))
			return i;
	}
	for (i = first; i < first + n; i++) {
		part(i, &b);
		if (ui_hit(mx, my, b.x, b.y, b.w, b.h))
			return i;
	}
	return -1;
}

static int on_it(int mx, int my)
{
	struct rect r;

	notes_rect(&r);
	return r.w && ui_hit(mx, my, r.x, r.y, r.w, r.h);
}

int notes_hover(int mx, int my)
{
	int i = on_it(mx, my) ? under(mx, my) : -1;

	if (i != at) {
		at = i;
		repaint();
	}
	return on_it(mx, my);
}

static void take(int i)
{
	char what[FS_NAME_MAX];

	if (i == ON_QUIET) {
		cfg_set(S_QUIET, !cfg(S_QUIET));
	} else if (i == ON_CLEAR) {
		count = first = 0;
		at = -1;
	} else if (i >= 0 && i < count && list[i].opens[0]) {
		strcpy(what, list[i].opens);
		quick_hide();
		bring_up(what);
	}
	gui_invalidate();
}

int notes_press(int mx, int my)
{
	if (!on_it(mx, my))
		return 0;
	take(under(mx, my));
	return 1;
}

void notes_wheel(int by)
{
	int most = count - rows();

	first += by;
	if (first > most)
		first = most;
	if (first < 0)
		first = 0;
	at = -1;
	repaint();
}

int notes_enter(void)
{
	struct rect r;

	notes_rect(&r);
	if (!r.w)
		return 0;
	at = rows() ? first + rows() - 1 : ON_QUIET;
	return 1;
}

int notes_key(int key)
{
	int last = first + rows() - 1;

	switch (key) {
	case KEY_UP:
		if (at < ON_QUIET && at > 0)
			at--;
		else if (at == 0)
			at = ON_CLEAR;
		break;
	case KEY_DOWN:
		if (at >= ON_QUIET && count && rows()) {
			at = first = 0;
		} else if (at >= ON_QUIET || at == count - 1 ||
			   (at == last && last < 0)) {
			at = -1;
			repaint();
			return 0;
		} else {
			at++;
		}
		break;
	case KEY_LEFT:
	case KEY_RIGHT:
		if (at >= ON_QUIET && count)
			at = at == ON_QUIET ? ON_CLEAR : ON_QUIET;
		break;
	case '\n':
	case ' ':
		take(at);
		return 1;
	case KEY_DELETE:
	case '\b':
		if (at < 0 || at >= count)
			break;
		for (last = at; last < count - 1; last++)
			list[last] = list[last + 1];
		count--;
		if (at >= count)
			at = count ? count - 1 : ON_QUIET;
		gui_invalidate();
		break;
	}
	if (at < ON_QUIET && at < first)
		first = at;
	if (at < ON_QUIET && rows() && at >= first + rows())
		first = at - rows() + 1;
	repaint();
	return 1;
}

void notes_print(void)
{
	int i;

	if (!count)
		kprintf("nothing has happened\n");
	for (i = 0; i < count; i++)
		kprintf("  %02d:%02d  %s: %s\n", list[i].hour, list[i].min,
			list[i].head, list[i].body);
}

/* ------------------------------------------------------------------ *
 * What nobody else says anything about
 * ------------------------------------------------------------------ */
void notes_watch(void)
{
	static int away, bad;
	const char *s = vol_status();
	int now;

	if (vol_mounted() || away) {
		now = vol_mounted() && disk_lost();
		if (now && !away)
			gui_notice("The USB stick is out", "Put it back in, or "
				   "nothing new is kept", NOTE_PLAIN, NULL);
		else if (away && !now)
			gui_notice("The USB stick is back", vol_mounted() ?
				   "Everything new is saved to it again" :
				   "It was changed elsewhere. Restart to use it",
				   NOTE_PLAIN, NULL);
		away = now;
	}
	now = !strcmp(s, "volume full") || !strcmp(s, "write error") ||
	      !strcmp(s, "the stick is write-protected");
	if (now && !bad)
		gui_notice("Not saved", !strcmp(s, "volume full") ?
			   "There is no room left. Delete something" :
			   !strcmp(s, "write error") ? "The disk would not take it"
			   : "The USB stick is write-protected", NOTE_PLAIN,
			   ":Files");
	bad = now;
}
