/* Orvix OS - the lock screen, and the password for it
 *
 * What is kept in lock.conf is not the password but what comes out of
 * working on it for some time (PBKDF2 with HMAC-SHA256, and a salt), so
 * that somebody who reads the file has to spend that time on every guess.
 *
 * It is a lock on the desktop and no more than that: the files are not
 * encrypted, and whoever can take the disk or the stick away can read them
 * on another computer. The window that makes a password says so.
 */
#include "gui.h"
#include "net.h"
#include "lock.h"
#include "start.h"
#include "notes.h"

#define CONF  "lock.conf"
#define LONG  32			/* a password, at most */
#define SHORT 4

static int have, on;
static u32 rounds;
static u8  salt[16], sum[32];

static char word[LONG + 1];
static int  wrong, shaking, checking;
static u32  wait_until, shook, touched;

/* ------------------------------------------------------------------ *
 * The password
 * ------------------------------------------------------------------ */
struct mac { struct sha in, out; };	/* HMAC, with the key done already */

static void mac_key(struct mac *m, const char *key)
{
	u8 k[64];
	int i;

	memset(k, 0, sizeof(k));
	memcpy(k, key, strlen(key));	/* never more than LONG */
	for (i = 0; i < 64; i++)
		k[i] ^= 0x36;
	sha_init(&m->in, 32);
	sha_add(&m->in, k, 64);
	for (i = 0; i < 64; i++)
		k[i] ^= 0x36 ^ 0x5c;
	sha_init(&m->out, 32);
	sha_add(&m->out, k, 64);
	memset(k, 0, sizeof(k));
}

static void mac_of(const struct mac *m, const void *p, u32 n, u8 *out)
{
	struct sha s = m->in;

	sha_add(&s, p, n);
	sha_end(&s, out);
	s = m->out;
	sha_add(&s, out, 32);
	sha_end(&s, out);
}

/* `n` rounds of it; or if that is 0 as many as fit in a third of a second.
 * Returns how many there were. */
static u32 stretch(const char *pass, const u8 *with, u32 n, u8 *out)
{
	struct mac m;
	u8 u[32], first[20];
	u32 i, k, t0 = timer_ms(), most = n ? n : 200000;

	mac_key(&m, pass);
	memcpy(first, with, 16);
	memcpy(first + 16, "\0\0\0\1", 4);
	mac_of(&m, first, sizeof(first), u);
	memcpy(out, u, 32);
	for (i = 1; i < most; i++) {
		if (!n && i >= 4096 && !(i & 255) && timer_ms() - t0 > 330)
			break;
		mac_of(&m, u, 32, u);
		for (k = 0; k < 32; k++)
			out[k] ^= u[k];
	}
	memset(&m, 0, sizeof(m));
	return i;
}

static int is_it(const char *pass)
{
	u8 got[32], differ = 0;
	int i;

	stretch(pass, salt, rounds, got);
	for (i = 0; i < 32; i++)
		differ |= got[i] ^ sum[i];
	return !differ;
}

static void hex(char *out, const u8 *p, int n)
{
	int i;

	for (i = 0; i < n; i++)
		snprintf(out + i * 2, 3, "%02x", p[i]);
}

static int unhex(const char *s, u8 *p, int n)
{
	int i, v = 0;

	for (i = 0; i < n * 2; i++) {
		char c = s[i];

		if (c >= '0' && c <= '9')
			v = v << 4 | (c - '0');
		else if (c >= 'a' && c <= 'f')
			v = v << 4 | (c - 'a' + 10);
		else
			return 0;
		if (i & 1)
			p[i / 2] = (u8)v;
		v &= 15;
	}
	return 1;
}

/* NULL for none from now on. 0 if it could not be written down. */
static int set_word(const char *pass)
{
	char b[160], s[33], h[65];
	int n;

	if (!pass) {
		have = 0;
		return !fs_find(CONF) || fs_delete(CONF) >= 0;
	}
	rng_bytes(salt, sizeof(salt));
	rounds = stretch(pass, salt, 0, sum);
	hex(s, salt, 16);
	hex(h, sum, 32);
	n = snprintf(b, sizeof(b), "1 %u %s %s\n", rounds, s, h);
	have = 1;
	return fs_write(CONF, b, (u32)n) >= 0;
}

void lock_init(void)
{
	struct fs_file *f = fs_find(CONF);
	char b[160];
	const char *p;

	if (!f || f->size >= sizeof(b))
		return;
	memcpy(b, f->data, f->size);
	b[f->size] = '\0';
	if (b[0] != '1' || b[1] != ' ')
		return;
	rounds = (u32)atoi(b + 2);
	p = strchr(b + 2, ' ');
	if (!p || !rounds || rounds > 1000000 || strlen(p) < 1 + 32 + 1 + 64 ||
	    p[33] != ' ' || !unhex(p + 1, salt, 16) || !unhex(p + 34, sum, 32))
		return;
	have = on = 1;
}

int lock_has(void) { return have; }
int lock_on(void) { return on; }

/* ------------------------------------------------------------------ *
 * Locking, and being let in
 * ------------------------------------------------------------------ */
void lock_touch(void) { touched = timer_ms(); }

static void forget(void) { memset(word, 0, sizeof(word)); }

void lock_now(void)
{
	if (on)
		return;
	if (!have) {
		app_password();
		return;
	}
	gui_put_down();
	forget();
	on = 1;
	serial_puts("[orvix] locked\n");
	gui_invalidate();
}

static int waiting(void)
{
	s32 left = (s32)(wait_until - timer_ms());

	return wait_until && left > 0 ? left / 1000 + 1 : 0;
}

/* From the fifth on, each wrong one costs more time. */
static void was_wrong(void)
{
	static const u8 secs[] = { 5, 10, 20, 40, 60 };

	if (++wrong >= 5)
		wait_until = timer_ms() + 1000u *
			     secs[wrong - 5 < 4 ? wrong - 5 : 4];
}

static void repaint(void)
{
	struct rect r;

	lock_rect(&r);
	gui_damage(r.x - 40, r.y - 50, r.w + 80, r.h + 90);
}

static void try_it(void)
{
	int good;

	if (!word[0] || waiting())
		return;
	checking = 1;			/* it takes a moment, and shows it */
	repaint();
	gui_pump();
	good = is_it(word);
	checking = 0;
	forget();
	if (good) {
		on = wrong = 0;
		wait_until = 0;
		lock_touch();
		serial_puts("[orvix] unlocked\n");
		gui_invalidate();
		return;
	}
	was_wrong();
	serial_puts("[orvix] wrong password\n");
	shaking = 1;
	shook = timer_ms();
	repaint();
}

/* One more key of a password. 0 if it was not for that. */
static int type(char *s, int key)
{
	int n = (int)strlen(s);

	if (key == '\b') {
		if (n)
			s[n - 1] = '\0';
	} else if (key == 27 || key == KEY_DELETE) {
		memset(s, 0, LONG);
	} else if (key >= ' ' && key < 127) {
		if (n < LONG) {
			s[n] = (char)key;
			s[n + 1] = '\0';
		}
	} else {
		return 0;
	}
	return 1;
}

void lock_key(int key)
{
	if (key == '\n')
		try_it();
	else if (!waiting() && type(word, key))
		repaint();
}

/* ------------------------------------------------------------------ *
 * What it looks like: the time, and where the dock was, a place to type
 * ------------------------------------------------------------------ */
#define BAR_W 380
#define BAR_H 60
#define BIG_BY 3

void lock_rect(struct rect *r)
{
	*r = (struct rect){ (fb_width() - BAR_W) / 2,
			    fb_height() - fb_height() / 5 - BAR_H / 2,
			    BAR_W, BAR_H };
}

static int shake(void)
{
	static const s8 by[] = { 0, 10, 4, -8, -8, 4, 6, 1, -3, 0 };
	u32 t = (timer_ms() - shook) / 40;

	if (!shaking || t >= sizeof(by)) {
		shaking = 0;
		return 0;
	}
	return by[t];
}

static void centred(int y, const char *s, int font, u32 c)
{
	fb_text_fa((fb_width() - fb_text_wf(s, font)) / 2, y, s, font, c, 255);
}

void lock_draw(void)
{
	struct rtc_time t;
	struct rect r;
	char b[64];
	int i, n = (int)strlen(word), left = waiting(), x, h, step;

	fb_fill_alpha(0, 0, fb_width(), fb_height(), C_BLACK, 90);
	rtc_read(&t);
	h = t.hour;
	if (!cfg(S_CLOCK24)) {
		h %= 12;
		h = h ? h : 12;
	}
	snprintf(b, sizeof(b), cfg(S_CLOCK24) ? "%02d:%02d" : "%d:%02d", h,
		 t.min);
	i = BIG_BY * fb_text_wf(b, FONT_DISPLAY);
	fb_text_big((fb_width() - i) / 2, fb_height() / 5, b, FONT_DISPLAY,
		    BIG_BY, C_WHITE);
	ui_date(b, sizeof(b), &t);
	centred(fb_height() / 5 + 62 * BIG_BY, b, FONT_TITLE, C_WHITE);

	lock_rect(&r);
	if (kbd_caps())
		centred(r.y - 34, "Caps lock is on", FONT_UI, C_WHITE);
	r.x += shake();
	if (cfg(S_SHADOWS))
		fb_shadow(r.x, r.y, r.w, r.h, BAR_H / 2, 22, 8);
	fb_frost(r.x, r.y, r.w, r.h, BAR_H / 2, C_WIN, 205);
	fb_round_frame_aa(r.x, r.y, r.w, r.h, BAR_H / 2, C_SEP, 255, 1);

	/* The mark, as on the dock */
	x = r.x + 34;
	h = r.y + BAR_H / 2;
	fb_round_rect_aa(x - 12, h - 10, 24, 4, 2, C_ACCENT, 255);
	fb_round_rect_aa(x - 7, h - 2, 14, 4, 2, C_TEXT_3, 255);
	fb_round_rect_aa(x - 12, h + 6, 24, 4, 2, C_TEXT_3, 255);

	x = r.x + 64;
	if (left)
		snprintf(b, sizeof(b), "Too many tries. Wait %d second%s",
			 left, left == 1 ? "" : "s");
	else
		strcpy(b, checking ? "Checking" : wrong ? "That was not it. "
		       "Try again" : "Password");
	if (!n || checking)
		fb_text_f(x + 6, h - UI_LINE / 2, b, FONT_UI, C_TEXT_2);
	step = n > 17 ? 250 / n : 14;	/* they all have to fit */
	for (i = 0; i < n && !checking; i++)
		fb_circle(x + 6 + i * step, h, step > 10 ? 4 : 3, C_TEXT, 255);
	if (!checking && !left)
		fb_fill(x + (n ? 4 + n * step : 0), h - 9, 2, 18, C_ACCENT);

	x = r.x + r.w - 30;
	fb_circle(x, h, 20, n && !checking ? C_FILL : C_CHIP, 255);
	i = (int)(n && !checking ? C_WHITE : C_TEXT);
	fb_line(x - 2, h - 6, x + 4, h, 2, (u32)i, 255);
	fb_line(x + 4, h, x - 2, h + 6, 2, (u32)i, 255);
}

void lock_press(int mx, int my)
{
	struct rect r;

	lock_rect(&r);
	if (ui_hit(mx, my, r.x + r.w - 54, r.y, 54, r.h))
		try_it();
}

void lock_poll(void)
{
	static const u8 mins[] = { 0, 5, 15, 30 };
	static int was_min = -1, was_left, was_caps;
	struct rtc_time t;
	int m = mins[cfg(S_LOCK) & 3];

	if (!on) {
		if (have && m && timer_ms() - touched > (u32)m * 60000)
			lock_now();
		return;
	}
	rtc_read(&t);
	if (t.min != was_min || kbd_caps() != was_caps) {
		was_min = t.min;
		was_caps = kbd_caps();
		gui_invalidate();
	}
	if (shaking || waiting() != was_left) {
		was_left = waiting();
		repaint();
	}
}

/* When there is no desktop to lock. */
void lock_text(void)
{
	while (on) {
		int k, left = waiting();

		if (left)
			sleep_ms((u32)left * 1000);
		kprintf("Password: ");
		while ((k = kbd_getkey()) != '\n')
			type(word, k);
		kprintf("\n");
		on = !is_it(word);
		forget();
		if (on) {
			was_wrong();
			kprintf("That was not it.\n");
		}
	}
}

/* ------------------------------------------------------------------ *
 * The window in which one is made
 * ------------------------------------------------------------------ */
#define PW 460
#define FIELD_X 170
#define FIELD_H 32

struct making {
	char s[3][LONG + 1];		/* the old one, the new, and again */
	int  at;
	char says[72];
};

static int first(void) { return have ? 0 : 1; }
static int row_y(int i) { return 24 + (i - first()) * 44; }
static int words_y(void) { return row_y(3) + 4; }

static void making_draw(struct window *w)
{
	static const char *const name[] = {
		"Password now", "New password", "Again"
	};
	static const char *const what[] = {
		"It keeps out whoever sits down at this computer.",
		"It does not encrypt your files: somebody who takes the",
		"disk or the USB stick away can read them elsewhere.",
		"If you forget it, nobody can get you back in.",
	};
	struct making *m = w->data;
	int i, k, y;

	for (i = first(); i < 3; i++) {
		int n = (int)strlen(m->s[i]), step = n > 20 ? 240 / n : 11;

		y = w->y + row_y(i);
		fb_text_f(w->x + 24, y + 6, name[i], FONT_UI_BOLD, C_TEXT);
		fb_round_rect_aa(w->x + FIELD_X, y, w->w - FIELD_X - 24,
				 FIELD_H, 8, C_FIELD, 255);
		fb_round_frame_aa(w->x + FIELD_X, y, w->w - FIELD_X - 24,
				  FIELD_H, 8, i == m->at ? C_ACCENT : C_SEP,
				  255, 1);
		for (k = 0; k < n; k++)
			fb_circle(w->x + FIELD_X + 14 + k * step, y + 16, 3,
				  C_TEXT, 255);
		if (i == m->at)
			fb_fill(w->x + FIELD_X + (n ? 11 + n * step : 10),
				y + 8, 2, 16, C_ACCENT);
	}
	y = w->y + words_y();
	for (i = 0; i < 4; i++)
		fb_text_f(w->x + 24, y + i * UI_LINE, what[i], FONT_UI,
			  C_TEXT_2);
	y = w->y + w->h - 46;
	ui_text_fit(w->x + 24, y - 30, w->w - 48, m->says, FONT_UI_BOLD,
		    C_ACCENT_T);
	if (have)
		ui_button(w->x + 20, y, 150, 30, "Remove password", 0, 1,
			  BTN_NORMAL);
	ui_button(w->x + w->w - 204, y, 84, 30, "Cancel", 0, 1, BTN_NORMAL);
	ui_button(w->x + w->w - 110, y, 90, 30, have ? "Change" : "Set", 0, 1,
		  BTN_PRIMARY);
}

static int knows(struct window *w)
{
	struct making *m = w->data;

	if (!have)
		return 1;
	if (waiting()) {
		snprintf(m->says, sizeof(m->says), "Too many tries. Wait %d "
			 "seconds.", waiting());
		return 0;
	}
	if (is_it(m->s[0])) {
		wrong = 0;
		return 1;
	}
	was_wrong();
	strcpy(m->says, "That is not the password now.");
	memset(m->s[0], 0, LONG);
	m->at = 0;
	return 0;
}

static void finish(struct window *w, int remove)
{
	struct making *m = w->data;
	int had = have, ok;

	m->says[0] = '\0';
	gui_damage_body(w);
	if (!remove && strlen(m->s[1]) < SHORT) {
		strcpy(m->says, "The new one needs at least 4 characters.");
		m->at = have && !m->s[0][0] ? 0 : 1;
		return;
	}
	if (!remove && strcmp(m->s[1], m->s[2])) {
		strcpy(m->says, "The two new ones are not the same.");
		m->at = 2;
		memset(m->s[2], 0, LONG);
		return;
	}
	if (!knows(w))
		return;
	ok = set_word(remove ? NULL : m->s[1]);
	win_close(w);
	gui_invalidate();
	if (!ok || (!remove && !vol_mounted()))
		app_alert("Password", remove ? "It is gone for now." :
			  "It is set, until this computer restarts.",
			  "There is nowhere to keep that.");
	else
		gui_notice(remove ? "No password" : had ? "Password changed" :
			   "Password set", remove ? "Orvix starts without one."
			   : "Alt-L locks. So does starting Orvix.", NOTE_PASSING,
			   NULL);
}

static void making_click(struct window *w, int x, int y, int down, int dbl)
{
	struct making *m = w->data;
	int i, by = w->h - 46;

	(void)dbl;
	if (!down)
		return;
	for (i = first(); i < 3; i++)
		if (ui_hit(x, y, 0, row_y(i), w->w, FIELD_H))
			m->at = i;
	gui_damage_body(w);
	if (have && ui_hit(x, y, 20, by, 150, 30))
		finish(w, 1);
	else if (ui_hit(x, y, w->w - 204, by, 84, 30))
		win_close(w);
	else if (ui_hit(x, y, w->w - 110, by, 90, 30))
		finish(w, 0);
}

static void making_key(struct window *w, int key)
{
	struct making *m = w->data;

	if (key == 27) {
		win_close(w);
		return;
	}
	if (key == '\t' || key == KEY_DOWN || (key == '\n' && m->at < 2))
		m->at = m->at < 2 ? m->at + 1 : first();
	else if (key == KEY_UP)
		m->at = m->at > first() ? m->at - 1 : 2;
	else if (key == '\n') {
		finish(w, 0);
		return;
	} else if (!type(m->s[m->at], key))
		return;
	m->says[0] = '\0';
	gui_damage_body(w);
}

static void making_closed(struct window *w)
{
	memset(w->data, 0, sizeof(struct making));
}

void app_password(void)
{
	struct window *w = win_named("Password");
	struct making *m;
	int h = words_y() + 4 * UI_LINE + 90;

	if (w) {
		win_focus(w);
		return;
	}
	w = win_open("Password", (fb_width() - PW) / 2, (fb_height() - h) / 3,
		     PW, h);
	if (!w)
		return;
	m = kcalloc(1, sizeof(*m));
	if (!m) {
		win_close(w);
		return;
	}
	m->at = first();
	w->data = m;
	w->min_w = PW;
	w->min_h = h;
	w->draw = making_draw;
	w->click = making_click;
	w->key = making_key;
	w->closed = making_closed;
	win_focus(w);
}
