/* Orvix OS - either side of the dock
 *
 * On the left the time and the date, on the right how things are: the
 * network, the sound, and whatever else wants to be known. The one on the
 * right opens the quick settings over it.
 *
 * The signs are not pictures. Each is a few circles and lines, worked out
 * for the size they are wanted at, so they are as sharp at 200%.
 */
#include "gui.h"
#include "net.h"
#include "pills.h"
#include "sound.h"
#include "start.h"
#include "update.h"
#include "desks.h"
#include "notes.h"
#include "battery.h"

#define SIGN 24				/* each is as big as this */
/* Red enough to be seen, and dark or light enough to be read */
#define C_LOW (cfg(S_THEME) == 1 ? RGB(0xff, 0x8a, 0x7a) : RGB(0xb3, 0x26, 0x1e))
#define PAD  18
#define GAP  12

enum { SIGN_NET, SIGN_SOUND, SIGN_MOON, SIGN_DROP, SIGN_NEW, SIGN_CAPS,
       SIGN_DESKS, SIGN_BELL, SIGN_BATTERY };

/* ------------------------------------------------------------------ *
 * The signs
 *
 * In a square of 1440 by 1440. `how` is the state of what it stands for.
 * Returns 0 for nothing there, 1 for faint, 2 for ink.
 * ------------------------------------------------------------------ */
static int ring(int x, int y, int from, int to)
{
	int d = x * x + y * y;

	return d >= from * from && d <= to * to;
}

static int bar(int x, int y, int x0, int y0, int x1, int y1)
{
	return x >= x0 && x < x1 && y >= y0 && y < y1;
}

static int sign_at(int kind, int how, int x, int y)
{
	int i, d;

	switch (kind) {
	case SIGN_NET:			/* how: NET_* */
		if (how <= NET_NOLINK) {	/* struck out */
			d = (x - 720) - (y - 720);
			if (d > -75 && d < 75 && x > 240 && x < 1200)
				return 2;
			if (d > -190 && d < 190)
				return 0;
		}
		y -= 1130;
		x -= 720;
		i = how == NET_UP ? 2 : 1;
		if (ring(x, y, 0, 125))
			return i;
		if (y > 0 || (x < 0 ? -x : x) > -y)
			return 0;
		return ring(x, y, 290, 420) || ring(x, y, 580, 710) ||
		       ring(x, y, 870, 1000) ? i : 0;
	case SIGN_SOUND:			/* how: the volume */
		if (bar(x, y, 150, 520, 420, 920))
			return 2;
		if (x >= 400 && x < 700) {
			d = 200 + (x - 400) * 24 / 30;
			return y > 720 - d && y < 720 + d ? 2 : 0;
		}
		if (!how) {
			x -= 1060;
			y -= 720;
			d = x < 0 ? -x : x;
			i = y < 0 ? -y : y;
			return d < 210 && i < 210 && d - i < 80 && i - d < 80
			       ? 2 : 0;
		}
		x -= 640;
		y -= 720;
		if (x < 0 || (y < 0 ? -y : y) > x)
			return 0;
		for (i = 1; i <= 3; i++)
			if (ring(x, y, i * 200 - 10, i * 200 + 95))
				return how >= i ? 2 : 1;
		return 0;
	case SIGN_MOON:
		return ring(x - 700, y - 740, 0, 500) &&
		       !ring(x - 930, y - 560, 0, 430) ? 2 : 0;
	case SIGN_DROP:			/* a lens, with the light in it */
		x -= 720;
		y -= 720;
		return ring(x, y, 420, 530) ||
		       (ring(x, y, 230, 320) && x < 0 && y < 0) ? 2 : 0;
	case SIGN_NEW:			/* it comes down */
		if (bar(x, y, 660, 240, 780, 800))
			return 2;
		d = x < 720 ? 720 - x : x - 720;
		if (y >= 600 && y < 980 && d < 980 - y &&
		    (y < 760 ? d > 760 - y : 1) && d + y > 800)
			return 2;
		return bar(x, y, 300, 1080, 1140, 1200) ? 2 : 0;
	case SIGN_DESKS:		/* how: the one that is shown */
		for (i = 0; i < DESKS; i++) {
			int x0 = 210 + (i & 1) * 550, y0 = 300 + (i >> 1) * 450;

			if (bar(x, y, x0, y0, x0 + 470, y0 + 370))
				return i == how ? 2 : 1;
		}
		return 0;
	case SIGN_BELL:			/* how: struck out */
		if (how) {
			d = x - y;
			if (d > -75 && d < 75 && x > 270 && x < 1170)
				return 2;
			if (d > -190 && d < 190)
				return 0;
		}
		d = x < 720 ? 720 - x : x - 720;
		if (ring(d, y - 1130, 0, 130) && y > 1130)
			return 2;
		if (ring(d, y - 300, 0, 85))
			return 2;
		if (y < 960)
			return (y >= 640 ? d < 330 : ring(d, y - 640, 0, 330))
			       ? 2 : 0;
		return y < 1060 && d < 330 + (y - 960) * 13 / 10 ? 2 : 0;
	case SIGN_BATTERY:		/* how: percent, and 256 plugged in */
		if (bar(x, y, 1240, 600, 1330, 840))
			return 2;
		if (!bar(x, y, 110, 390, 1210, 1050))
			return 0;
		if (!bar(x, y, 200, 480, 1120, 960))
			return 2;
		if (how & 256) {		/* lightning */
			i = 720 - y;
			d = x - 660 - i / 3;
			if (i > -235 && i < 235 &&
			    (i > 0 ? d > -190 + i * 3 / 4 && d < 70 :
				     d > -70 && d < 190 + i * 3 / 4))
				return 2;
			return bar(x, y, 260, 540, 260 + 8 * (how & 255), 900)
			       ? 1 : 0;
		}
		return bar(x, y, 260, 540, 260 + 8 * (how < 8 ? 8 : how), 900)
		       ? 2 : 0;
	default:			/* capitals */
		d = x < 720 ? 720 - x : x - 720;
		if (y >= 200 && y < 720)
			return d < y - 200 ? 2 : 0;
		return bar(x, y, 500, 700, 940, 960) ||
		       bar(x, y, 500, 1060, 940, 1190) ? 2 : 0;
	}
}

static void sign(int kind, int how, int x, int y, u32 ink, u32 round)
{
	int n = SIGN * fb_scale() / 100, px, py, i, k;
	u32 *buf = kmalloc((u32)(n * n) * 4), *p = buf;

	if (!buf)
		return;
	for (py = 0; py < n; py++)
		for (px = 0; px < n; px++) {
			int sum = 0;

			for (i = 0; i < 16; i++) {
				k = sign_at(kind, how,
					    (px * 8 + (i & 3) * 2 + 1) * 180 / n,
					    (py * 8 + (i >> 2) * 2 + 1) * 180 / n);
				sum += k == 2 ? 255 : k ? 80 : 0;
			}
			*p++ = (u32)(sum / 16);
		}
	/* Over words or an edge a little of the other colour round it. */
	for (k = round ? 0 : 4; k < 5; k++) {
		u32 c = k < 4 ? round : ink;

		p = buf;
		for (i = 0; i < n * n; i++) {
			u32 a = p[i];

			p[i] = a << 24 | rgb_mix(0, c, (int)a, 255);
		}
		fb_image(x + (k == 0) - (k == 1), y + (k == 2) - (k == 3),
			 SIGN, SIGN, buf, n, n);
		for (i = 0; i < n * n; i++)	/* as it was */
			p[i] >>= 24;
	}
	kfree(buf);
}

void pill_bell(int struck, int x, int y, u32 ink)
{
	sign(SIGN_BELL, struck, x, y, ink, 0);
}

/* ------------------------------------------------------------------ *
 * The two of them
 * ------------------------------------------------------------------ */
static int roomy;			/* for the date beside the time */

static void time_words(char *hm, int n, const struct rtc_time *t)
{
	int h = t->hour;

	if (!cfg(S_CLOCK24)) {
		h %= 12;
		if (!h)
			h = 12;
	}
	snprintf(hm, (size_t)n, cfg(S_CLOCK24) ? "%02d:%02d" : "%d:%02d", h,
		 t->min);
}

/* "Friday 25 December", as two lines. */
static void date_words(char *day, char *date, int n, const struct rtc_time *t)
{
	char b[48];
	int i;

	ui_date(b, sizeof(b), t);
	strzcpy(day, b, (size_t)n);
	date[0] = '\0';
	for (i = 0; day[i]; i++)
		if (day[i] == ' ') {
			day[i] = '\0';
			strzcpy(date, b + i + 1, (size_t)n);
			break;
		}
}

static int clock_w(int with_date)
{
	struct rtc_time t;
	char hm[16], day[24], date[24];
	int w, a, b;

	rtc_read(&t);
	time_words(hm, sizeof(hm), &t);
	w = fb_text_wf(hm, FONT_CLOCK) + PAD * 2 + 4;
	if (!with_date)
		return w;
	date_words(day, date, sizeof(day), &t);
	a = fb_text_wf(day, FONT_UI_BOLD);
	b = fb_text_wf(date, FONT_UI);
	return w + 14 + (a > b ? a : b);
}

static int caps_shown(void) { return cfg(S_CAPS) && kbd_caps(); }

static int bell_shown(void) { return notes_unread() || cfg(S_QUIET); }

/* How full it is in words, beside the sign for it */
static int battery_w(void)
{
	char b[8];

	if (battery_percent() < 0)
		return 0;
	snprintf(b, sizeof(b), "%d%%", battery_percent());
	return SIGN + 6 + fb_text_wf(b, FONT_UI_BOLD) + GAP;
}

static int battery_sign(void)
{
	return battery_percent() | battery_charging() << 8;
}

static int status_w(void)
{
	int n = 2 + !!update_pending() + caps_shown() + desks_in_use() +
		bell_shown();

	return PAD * 2 + n * SIGN + (n - 1) * GAP + 4 + battery_w();
}

int pills_side(int natural)
{
	int a = clock_w(1), b = status_w();
	int spare = (fb_width() - natural) / 2 - RAIL_PAD * 2;

	roomy = spare >= a;
	if (!roomy)
		a = clock_w(0);
	return a > b ? a : b;
}

void pill_rect(int k, struct rect *r)
{
	r->y = DOCK_Y;
	r->h = DOCK_H;
	r->w = k == PILL_CLOCK ? clock_w(roomy) : status_w();
	r->x = k == PILL_CLOCK ? RAIL_PAD : fb_width() - RAIL_PAD - r->w;
}

const char *pill_says(int k)
{
	static char b[128];
	struct rtc_time t;

	if (k == PILL_CLOCK && roomy)	/* it is all there already */
		return "Calendar";
	if (k == PILL_CLOCK) {
		rtc_read(&t);
		ui_date(b, sizeof(b), &t);
	} else {
		snprintf(b, sizeof(b), "%s%s%s, sound %s",
			 battery_percent() >= 0 ? "Battery " : "",
			 battery_says(), battery_percent() >= 0 ? ". " : "",
			 net_state() == NET_UP ? "Connected" : "Not connected",
			 cfg(S_VOLUME) == 0 ? "off" : cfg(S_VOLUME) == 1 ?
			 "low" : cfg(S_VOLUME) == 2 ? "medium" : "full");
	}
	return b;
}

int pills_changed(void)
{
	static int was = -1;
	int is = net_state() | cfg(S_VOLUME) << 4 | !!update_pending() << 8 |
		 kbd_caps() << 9 | !!update_busy() << 10 |
		 gui_desk() << 11 | desks_in_use() << 13 |
		 cfg(S_QUIET) << 14 | !!notes_unread() << 15 |
		 (battery_percent() + 1) << 16 | battery_charging() << 24;

	if (is == was)
		return 0;
	was = is;
	return 1;
}

void pills_draw(int hot)
{
	struct rtc_time t;
	struct rect r;
	char hm[16], day[24], date[24];
	u32 ink, round;
	int x, y = DOCK_Y + (DOCK_H - SIGN) / 2, k;

	for (k = 0; k < PILLS; k++) {
		pill_rect(k, &r);
		dock_slab(r.x, r.w);
		if (k == hot || (k == PILL_STATUS && quick_is_open()))
			fb_round_rect_aa(r.x + 5, r.y + 5, r.w - 10, r.h - 10,
					 19, C_TEXT, 18);
	}

	pill_rect(PILL_CLOCK, &r);
	rtc_read(&t);
	time_words(hm, sizeof(hm), &t);
	x = r.x + PAD + 2;
	k = fb_text_wf(hm, FONT_CLOCK);
	ink = glass_ink(x, r.y + 18, k, 30, C_TEXT, &round);
	glass_words(x, r.y + (DOCK_H - fb_font_line(FONT_CLOCK)) / 2, hm,
		    FONT_CLOCK, ink, round);
	if (roomy) {
		date_words(day, date, sizeof(day), &t);
		x += k + 14;
		ink = glass_ink(x, r.y + 14, r.x + r.w - PAD - x, 38, C_TEXT,
				&round);
		glass_words(x, r.y + DOCK_H / 2 - UI_LINE + 1, day,
			    FONT_UI_BOLD, ink, round);
		glass_words(x, r.y + DOCK_H / 2 - 1, date, FONT_UI,
			    LIQUID && !cpu_light() ? ink : C_TEXT_2, round);
	}

	pill_rect(PILL_STATUS, &r);
	x = r.x + PAD + 2;
	if (desks_in_use()) {
		ink = glass_ink(x, y, SIGN, SIGN, C_TEXT, &round);
		sign(SIGN_DESKS, gui_desk(), x, y, ink, round);
		x += SIGN + GAP;
	}
	if (bell_shown()) {
		ink = glass_ink(x, y, SIGN, SIGN, C_TEXT, &round);
		sign(SIGN_BELL, cfg(S_QUIET), x, y, ink, round);
		if (notes_unread())
			fb_circle(x + SIGN - 4, y + 5, 4, C_ACCENT, 255);
		x += SIGN + GAP;
	}
	if (caps_shown()) {
		ink = glass_ink(x, y, SIGN, SIGN, C_TEXT, &round);
		sign(SIGN_CAPS, 0, x, y, ink, round);
		x += SIGN + GAP;
	}
	if (update_pending()) {
		ink = glass_ink(x, y, SIGN, SIGN, C_ACCENT, &round);
		sign(SIGN_NEW, 0, x, y, ink, round);
		x += SIGN + GAP;
	}
	if (battery_percent() >= 0) {
		int low = battery_percent() <= 20 && !battery_charging();

		snprintf(hm, sizeof(hm), "%d%%", battery_percent());
		k = battery_w() - GAP;
		ink = glass_ink(x, y, k, SIGN, low ? C_LOW : C_TEXT, &round);
		sign(SIGN_BATTERY, battery_sign(), x, y, ink, round);
		glass_words(x + SIGN + 6, y + (SIGN - UI_LINE) / 2, hm,
			    FONT_UI_BOLD, ink, round);
		x += k + GAP;
	}
	ink = glass_ink(x, y, SIGN, SIGN, C_TEXT, &round);
	sign(SIGN_NET, net_state(), x, y, ink, round);
	x += SIGN + GAP;
	ink = glass_ink(x, y, SIGN, SIGN, C_TEXT, &round);
	sign(SIGN_SOUND, cfg(S_VOLUME), x, y, ink, round);
}

/* ------------------------------------------------------------------ *
 * Quick settings
 * ------------------------------------------------------------------ */
#define QW   348
#define QH   (Q_IN * 2 + ROW_H + TILE_H * 2 + Q_GAP * 4 + VOL_H + FOOT_H)
#define Q_IN 14
#define Q_GAP 10
#define Q_R  20
#define TILE_H 58
#define VOL_H  44
#define ROW_H (MINI_H + 6)
#define FOOT_H 32

enum { Q_NET, Q_NEW, Q_DARK, Q_GLASS, Q_VOLUME, Q_MORE, Q_DESKS,
       Q_ALL };

static int is_open, sel = -1, sliding, holding, in_notes;
static int hot_desk;			/* the pointer is on that */
static int before_dark;			/* the theme to go back to */

int quick_is_open(void) { return is_open; }

void quick_rect(struct rect *r)
{
	r->w = is_open ? QW : 0;
	r->h = is_open ? QH : 0;
	r->x = fb_width() - RAIL_PAD - QW;
	r->y = DOCK_Y - Q_GAP - QH;
}

static void repaint(void)
{
	struct rect r;

	quick_rect(&r);
	gui_damage(r.x - 30, r.y - 30, r.w + 60, r.h + 60);
}

void quick_show(void)
{
	start_hide();
	is_open = 1;
	notes_open(1);
	in_notes = 0;
	sel = -1;
	sliding = 0;
	gui_invalidate();
}

void quick_hide(void)
{
	if (is_open)
		gui_invalidate();
	notes_open(0);
	in_notes = 0;
	if (holding)
		desks_press(0, 0, -99, -99);	/* lets go of it */
	is_open = sliding = holding = 0;
}

static void part(int i, struct rect *r)
{
	int tw = (QW - Q_IN * 2 - Q_GAP) / 2;

	quick_rect(r);
	r->x += Q_IN;
	r->y += Q_IN;
	r->w = QW - Q_IN * 2;
	if (i == Q_DESKS) {
		r->x += 1;
		r->y += 3;
		r->h = MINI_H;
		return;
	}
	r->y += ROW_H + Q_GAP;
	if (i < Q_VOLUME) {
		r->x += (i & 1) * (tw + Q_GAP);
		r->y += (i >> 1) * (TILE_H + Q_GAP);
		r->w = tw;
		r->h = TILE_H;
		return;
	}
	r->y += (TILE_H + Q_GAP) * 2;
	r->h = VOL_H;
	if (i == Q_VOLUME)
		return;
	r->y += VOL_H + Q_GAP;
	r->h = FOOT_H;
	r->x += r->w - 92;
	r->w = 92;
}

/* The line of the volume, from off to full. */
static void slider(int *x, int *w)
{
	struct rect r;

	part(Q_VOLUME, &r);
	*x = r.x + 60;
	*w = r.w - 60 - 22;
}

static void draw_tile(int i, int kind, int how, int on, const char *name,
		      const char *says)
{
	struct rect r;
	u32 ink = on ? C_WHITE : C_TEXT;

	part(i, &r);
	fb_round_rect_aa(r.x, r.y, r.w, r.h, 14, on ? C_FILL : C_CHIP, 255);
	if (i == sel)
		fb_round_rect_aa(r.x, r.y, r.w, r.h, 14, ink, 26);
	sign(kind, how, r.x + 12, r.y + (r.h - SIGN) / 2, ink, 0);
	fb_text_f(r.x + 46, r.y + 10, name, FONT_UI_BOLD, ink);
	ui_text_fit(r.x + 46, r.y + 29, r.w - 54, says, FONT_UI,
		    on ? C_WHITE : C_TEXT_2);
}

void quick_draw(void)
{
	struct rect r;
	char b[64], ip[20];
	int x, w, i, v = cfg(S_VOLUME), up = net_state();

	if (!is_open)
		return;
	notes_draw();
	quick_rect(&r);
	if (cfg(S_SHADOWS))
		fb_shadow(r.x, r.y, r.w, r.h, Q_R, 22, 8);
	fb_frost(r.x, r.y, r.w, r.h, Q_R, C_WIN, 215);
	fb_round_frame_aa(r.x, r.y, r.w, r.h, Q_R, C_SEP, 255, 1);

	part(Q_DESKS, &r);
	desks_draw(r.x, r.y, sel == Q_DESKS ? hot_desk : -1);
	draw_tile(Q_NET, SIGN_NET, up, up == NET_UP, "Network",
		  up == NET_UP ? "Connected" : up == NET_ASKING ?
		  "Connecting" : up == NET_NOLINK ? "No cable" : "None");
	draw_tile(Q_NEW, SIGN_NEW, 0, !!update_pending(), "Updates",
		  update_busy() ? "Looking" : update_pending() ?
		  "There is one" : cfg_choice(S_UPDATE, cfg(S_UPDATE)));
	draw_tile(Q_DARK, SIGN_MOON, 0, cfg(S_THEME) == 1, "Dark",
		  cfg(S_THEME) == 1 ? "On" : "Off");
	draw_tile(Q_GLASS, SIGN_DROP, 0, cfg(S_GLASS) && !cpu_light(), "Glass",
		  cpu_light() ? "Not available" : cfg(S_GLASS) ? "On" : "Off");

	part(Q_VOLUME, &r);
	fb_round_rect_aa(r.x, r.y, r.w, r.h, 14, C_CHIP, 255);
	if (sel == Q_VOLUME)
		fb_round_rect_aa(r.x, r.y, r.w, r.h, 14, C_TEXT, 14);
	sign(SIGN_SOUND, v, r.x + 12, r.y + (r.h - SIGN) / 2, C_TEXT, 0);
	slider(&x, &w);
	i = r.y + r.h / 2;
	fb_round_rect_aa(x - 3, i - 3, w + 6, 6, 3, C_TEXT, 50);
	fb_round_rect_aa(x - 3, i - 3, w * v / 3 + 6, 6, 3, C_FILL, 255);
	for (w /= 3, up = v + 1; up <= 3; up++)
		fb_circle(x + w * up, i, 2, C_TEXT_3, 255);
	fb_circle(x + w * v, i, 10, C_FILL, 255);
	fb_circle(x + w * v, i, 5, C_WHITE, 255);

	part(Q_MORE, &r);
	ui_button(r.x, r.y, r.w, r.h, "Settings", 0, 1,
		  sel == Q_MORE ? BTN_PRIMARY : BTN_NORMAL);
	if (net_state() == NET_UP) {
		ip_text(net_ip(), ip, sizeof(ip));
#ifdef LIMITED
		strcpy(b, "Through this web page");
#else
		snprintf(b, sizeof(b), "%s, by cable", ip);
#endif
	} else {
		strzcpy(b, net_state_text(), sizeof(b));
		if (b[0] >= 'a' && b[0] <= 'z')
			b[0] = (char)(b[0] - 32);
	}
	/* With a battery that is what one wants to know here. */
	if (battery_percent() >= 0)
		strzcpy(b, battery_says(), sizeof(b));
	ui_text_fit(r.x + r.w + Q_IN - QW + Q_IN + 4, r.y + 7,
		    QW - Q_IN * 2 - 92 - 14, b, FONT_UI, C_TEXT_2);
}

static void choose(int i)
{
	int was;

	switch (i) {
	case Q_NET:			/* have another go */
		if (net_state() >= NET_ASKING)
			net_renew();
		break;
	case Q_NEW:
		quick_hide();
		app_updates();
		return;
	case Q_DARK:
		was = cfg(S_THEME);
		cfg_set(S_THEME, was == 1 ? before_dark : 1);
		if (was != 1)
			before_dark = was;
		break;
	case Q_GLASS:
		if (!cpu_light())
			cfg_set(S_GLASS, !cfg(S_GLASS));
		break;
	case Q_VOLUME:
		cfg_set(S_VOLUME, (cfg(S_VOLUME) + 1) % 4);
		break;
	case Q_DESKS:
		gui_desk_go(hot_desk);
		break;
	case Q_MORE:
		quick_hide();
		app_settings();
		return;
	default:
		return;
	}
	repaint();
}

static int at(int mx, int my)
{
	struct rect r;
	int i;

	for (i = 0; i < Q_ALL; i++) {
		part(i, &r);
		if (ui_hit(mx, my, r.x, r.y, r.w, r.h))
			return i;
	}
	return -1;
}

static void slide(int mx)
{
	int x, w, v;

	slider(&x, &w);
	v = (mx - x + w / 6) * 3 / w;
	if (mx < x)
		v = 0;
	v = v > 3 ? 3 : v;
	if (v != cfg(S_VOLUME)) {
		cfg_set(S_VOLUME, v);
		sound_play(SND_TICK);
	}
}

void quick_hover(int mx, int my)
{
	int i = at(mx, my);

	struct rect r;

	if (!sliding && !holding && notes_hover(mx, my))
		return;
	part(Q_DESKS, &r);
	if (sliding) {
		slide(mx);
	} else if (holding) {
		if (desks_drag(mx, my)) {
			hot_desk = desks_at(r.x, r.y, mx, my);
			repaint();
		}
	} else if (i == Q_DESKS && (sel != i ||
			hot_desk != desks_at(r.x, r.y, mx, my))) {
		sel = i;
		hot_desk = desks_at(r.x, r.y, mx, my);
		repaint();
	} else if (i >= 0 && i != sel) {
		sel = i;
		repaint();
	}
}

int quick_press(int mx, int my)
{
	struct rect r;
	int i = at(mx, my);

	in_notes = 0;
	if (notes_press(mx, my))
		return 1;
	quick_rect(&r);
	if (!ui_hit(mx, my, r.x, r.y, r.w, r.h))
		return 0;
	if (i == Q_DESKS) {
		holding = 1;
		part(i, &r);
		desks_press(r.x, r.y, mx, my);
	} else if (i == Q_VOLUME && mx >= (part(i, &r), r.x + 48)) {
		sliding = 1;
		slide(mx);
	} else if (i == Q_VOLUME) {	/* the sign: silence, or not */
		cfg_set(S_VOLUME, cfg(S_VOLUME) ? 0 : cfg_default(S_VOLUME));
	} else {
		choose(i);
	}
	return 1;
}

void quick_release(void)
{
	struct rect r;

	part(Q_DESKS, &r);
	if (holding)
		desks_release(r.x, r.y);
	if (holding && is_open)
		repaint();
	sliding = holding = 0;
}

int quick_key(int key)
{
	if (in_notes && key != 27 && key != '\t') {
		in_notes = notes_key(key);
		return 1;
	}
	if (key == KEY_UP && sel == Q_DESKS && notes_enter()) {
		in_notes = 1;
		sel = -1;
	}
	switch (key) {
	case 27:
		quick_hide();
		return 1;
	case '\n':
	case ' ':
		choose(sel);
		return 1;
	case '\t':
		sel = (sel + 1) % Q_ALL;
		break;
	case KEY_UP:
		if (in_notes)
			break;
		sel = sel < 0 || sel == Q_MORE ? sel < 0 ? Q_MORE : Q_VOLUME :
		      sel == Q_VOLUME ? Q_DARK : sel == Q_DESKS ? Q_DESKS
		      : sel >= 2 ? sel - 2 : Q_DESKS;
		hot_desk = gui_desk();
		break;
	case KEY_DOWN:
		sel = sel < 0 || sel == Q_DESKS ? 0 : sel < 2 ? sel + 2 : sel < Q_VOLUME ?
		      Q_VOLUME : Q_MORE;
		break;
	case KEY_LEFT:
	case KEY_RIGHT:
		if (sel == Q_DESKS) {
			hot_desk += key == KEY_LEFT ? -1 : 1;
			hot_desk = hot_desk < 0 ? 0 : hot_desk >= DESKS ?
				   DESKS - 1 : hot_desk;
		} else if (sel == Q_VOLUME)
			cfg_set(S_VOLUME, cfg(S_VOLUME) +
				(key == KEY_LEFT ? -1 : 1));
		else if (sel < Q_VOLUME)
			sel = sel < 0 ? 0 : key == KEY_LEFT ? sel & ~1 :
			      sel | 1;
		break;
	default:
		return 0;
	}
	repaint();
	return 1;
}
