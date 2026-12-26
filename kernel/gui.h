/* Orvix OS - desktop internals shared between the window manager and apps */
#ifndef _ORVIX_GUI_H
#define _ORVIX_GUI_H

#include "include/orvix.h"

/* ------------------------------------------------------------------ *
 * Theme - "Strand"
 *
 * Warm paper over folds of dark cloth, one vermilion accent, hairline
 * rules. Everything lit is lit by the accent, so there is one colour to
 * change and the whole desktop goes with it.
 * ------------------------------------------------------------------ */
#define C_BLACK     RGB(0x00, 0x00, 0x00)
#define C_WHITE     RGB(0xff, 0xff, 0xff)

/* Colours are looked up at draw time, not baked in, so switching theme
 * or accent in Settings repaints in the new palette with no reload. */
enum {
	TH_WIN, TH_HEAD, TH_HEAD_OFF, TH_SEP, TH_FIELD, TH_CHIP,
	TH_TEXT, TH_TEXT2, TH_TEXT3,
	TH_RAIL, TH_TRACK, TH_TRACK_TOP,
	TH_ACCENT, TH_ACCENT_T, TH_ACCENT_D, TH_FILL, TH_FILL_D, TH_OFF, TH_OK, TH_WARN,
	TH_DWIN, TH_DHEAD, TH_DHEAD_OFF, TH_DSEP, TH_DTEXT, TH_DTEXT2,
	TH_COUNT
};

extern u32 theme[TH_COUNT];

#define C_WIN       (theme[TH_WIN])
#define C_HEAD      (theme[TH_HEAD])
#define C_HEAD_OFF  (theme[TH_HEAD_OFF])
#define C_SEP       (theme[TH_SEP])
#define C_FIELD     (theme[TH_FIELD])
#define C_CHIP      (theme[TH_CHIP])
#define C_TEXT      (theme[TH_TEXT])
#define C_TEXT_2    (theme[TH_TEXT2])
#define C_TEXT_3    (theme[TH_TEXT3])
#define C_RAIL      (theme[TH_RAIL])
#define C_TRACK     (theme[TH_TRACK])
#define C_TRACK_TOP (theme[TH_TRACK_TOP])
#define C_ACCENT    (theme[TH_ACCENT])
/* The accent has to do three jobs, and one colour is not legible in all
 * of them. C_ACCENT is the accent itself, for marks and rules. C_ACCENT_T
 * is for words in the accent colour on a window. C_FILL is for a filled
 * control with white words on it, and C_FILL_D the same one pressed. */
#define C_ACCENT_T  (theme[TH_ACCENT_T])
#define C_ACCENT_D  (theme[TH_ACCENT_D])	/* the same, on dark chrome */
#define C_FILL      (theme[TH_FILL])
#define C_FILL_D    (theme[TH_FILL_D])
#define C_OFF       (theme[TH_OFF])	/* words on a disabled control */
#define C_OK        (theme[TH_OK])
#define C_WARN      (theme[TH_WARN])
#define C_DWIN      (theme[TH_DWIN])
#define C_DHEAD     (theme[TH_DHEAD])
#define C_DHEAD_OFF (theme[TH_DHEAD_OFF])
#define C_DSEP      (theme[TH_DSEP])
#define C_DTEXT     (theme[TH_DTEXT])
#define C_DTEXT_2   (theme[TH_DTEXT2])

/* ------------------------------------------------------------------ *
 * Shell geometry
 *
 * The screen is a vertical rail plus a horizontal track. Panels sit
 * side by side in the track and never overlap, so there is no z-order,
 * no desktop behind them and nothing to drag out of reach.
 * ------------------------------------------------------------------ */
#define WIN_MAX     24

/* Driven by Settings; read fresh on every layout and paint. */
#define RAIL_W      cfg(S_RAIL_W)
#define SCREEN_PAD  cfg(S_GAP)
#define NEW_LOOK    cfg(S_NEW_LOOK)	/* or as it was before 2.0 */
#define LIQUID      cfg(S_GLASS)	/* and this one */
#define WIN_RADIUS  (cfg(S_RADIUS) + (NEW_LOOK && cfg(S_RADIUS) ? 6 : 0))
#define HEADER_H    (cfg(S_DENSITY) ? 34 : 44)
#define RAIL_LEFT   (cfg(S_RAIL_SIDE) == 0)

/* The rail floats. It is a pill inset from the edge of the screen
 * rather than a strip welded to it, so the desktop runs underneath and
 * the shell reads as something laid on top of the machine instead of
 * part of the bezel. */
#define RAIL_PAD    12
#define RAIL_X      (RAIL_LEFT ? RAIL_PAD : fb_width() - RAIL_W - RAIL_PAD)
#define RAIL_Y      RAIL_PAD
#define RAIL_H      (fb_height() - RAIL_PAD * 2)
/* In the new look there is a dock along the bottom instead, as wide as
 * what is on it. */
#define DOCK_H      66
#define DOCK_Y      (fb_height() - DOCK_H - RAIL_PAD)
#define RAIL_R      (RAIL_W / 2)	/* fully round ends */

#define DESK_X      (!NEW_LOOK && RAIL_LEFT ? RAIL_W + RAIL_PAD * 2 : 0)
#define DESK_W      (fb_width() - (NEW_LOOK ? 0 : RAIL_W + RAIL_PAD * 2))
#define DESK_H      (NEW_LOOK ? DOCK_Y : fb_height())
#define GRIP        18			/* resize handle */
#define WIN_MIN_W   240
#define WIN_MIN_H   140

struct dec;
struct window {
	int  used, visible;
	int  x, y, w, h;		/* content area                 */
	int  rx, ry, rw, rh;		/* geometry to restore to       */
	int  maximised;
	/* Snapped to half the screen. Not the same as maximised -- the
	 * maximise control would have nothing to toggle -- but it does
	 * mean rx..rh hold somewhere to go back to, so Alt-Down and a
	 * drag off the edge both have an answer. */
	int  snapped;
	int  minimised;
	int  desk;			/* which desktop it is on       */
	/* All of the screen, without even its own header; and what it was
	 * before that. Only ever because somebody pressed Alt-Enter. */
	int  full, was_x, was_y, was_w, was_h;
	int  min_w, min_h;
	char title[40];
	int  dark;			/* dark chrome and content      */
	int  app;			/* APP_*, if the rail needs it  */
	int  scroll;
	int  scroll_max;
	void (*draw)(struct window *);
	void (*click)(struct window *w, int x, int y, int down, int dbl);
	void (*motion)(struct window *w, int x, int y);	/* button held */
	void (*wheel)(struct window *w, int notches);
	void (*hover)(struct window *w, int x, int y);	/* no button down */
	void (*key)(struct window *w, int key);
	/* For games: each key going down and coming up. 0 for all up. */
	void (*press)(struct window *w, int key, int down);
	void (*closed)(struct window *w);
	/* Asked before the user closes the window or the machine goes
	 * down. Returns 1 if there is nothing to lose; otherwise puts the
	 * question on screen itself and returns 0. */
	int  (*can_close)(struct window *w);
	/* Animation. An app that needs to move on its own sets tick_ms to
	 * its frame interval; the window manager calls tick() that often
	 * and repaints, so nothing has to busy-wait or block the desktop. */
	void (*tick)(struct window *w);
	u32   tick_ms, tick_at;
	int   background;		/* tick even when minimised */
	void *data;
	/* The file that is open in it, if any. Moving or renaming one in
	 * Files moves this along, and the title with it. */
	char path[FS_NAME_MAX];
};

struct window *win_open(const char *title, int x, int y, int w, int h);
void           win_close(struct window *w);
void           win_request_close(struct window *w);	/* may ask first */
struct window *win_named(const char *title);
struct window *win_with(int app, const char *path);	/* has it open */
void           win_holds(struct window *w, const char *path);
struct window *gui_window(int i);		/* from the back; or NULL */
struct window *gui_window_at(int x, int y);
void           gui_keep_on_screen(struct window *w);
void           gui_carry(const char *label, int mark);	/* NULL: no more */
void           gui_carry_to(int x, int y, int ok);
void           win_focus(struct window *w);
struct window *win_front(void);
void           gui_apply_scale(void);	/* the look.scale setting */
void           gui_refit(void);		/* the desktop is another shape */
void           gui_invalidate(void);		/* request a repaint */
void           gui_pump(void);			/* paint one frame now */
void           gui_repaint(struct window *w);	/* same, as a tick callback */
void           gui_damage(int x, int y, int w, int h);
void           gui_damage_win(struct window *w);
void           gui_damage_body(struct window *w);	/* without the chrome */

/* The wallpaper: wall.c, and wallart.c, which works them out. In the order of
 * look.wallpaper, where the last one is none of them. */
enum { WALL_PLAIN = 7 };
int            wall_paint(void);		/* 0 if there is none */
int            wall_make(int which, u8 *light, int w, int h);
void           wall_sample(int which, int x, int y, int w, int h, int r);

/* Shared chrome helpers, so apps look like the rest of the system. */
void ui_arrow(int x, int y, int w, int h, int dir);
void ui_date(char *buf, int n, const struct rtc_time *t);
const char *ui_month(int m);
/* Buttons come in three weights: primary is filled with the accent,
 * normal is a light chip, quiet is text only. */
enum { BTN_NORMAL, BTN_PRIMARY, BTN_QUIET };

void ui_button(int x, int y, int w, int h, const char *label,
	       int pressed, int enabled, int style);
int  ui_glass(int x, int y, int w, int h, int style, int pressed,
	      int enabled);		/* only the shape; 0: not wanted */
u32  ui_primary_ink(void);		/* for words on a primary one */
u32  ui_glass_middle(u32 ground);	/* what a plain one comes to */
void ui_text_fit(int x, int y, int w, const char *s, int font, u32 color);
int  ui_beta(int x, int y);			/* the tag; returns its width */
int  ui_hit(int px, int py, int x, int y, int w, int h);
void ui_shadow_frame(int x, int y, int w, int h);
void ui_scrollbar(int x, int y, int h, int pos, int range, int page);
void ui_sunken(int x, int y, int w, int h);
void ui_label(int x, int y, const char *s, int bold);
void ui_text(int x, int y, const char *s, int font, u32 color);
void ui_card(int x, int y, int w, int h);
void ui_hairline(int x, int y, int w);
void ui_eyebrow(int x, int y, const char *s, u32 color);
int  ui_eyebrow_w(const char *s);
int  term_cw(void);
int  term_ch(void);

/* Closing with something unsaved: a bar along the bottom of the window with
 * the question in it (apps.c). Both of the others say -1 for none of them. */
enum { ASK_SAVE, ASK_DISCARD, ASK_CANCEL };
void ui_ask_draw(struct window *w, const char *question);
int  ui_ask_hit(struct window *w, int x, int y);
int  ui_ask_key(int key);

/* clip.c: what was last copied, for all of them */
int         clip_set(const char *s, int n);
const char *clip_get(int *n);
int         clip_line(char *out, int room);	/* its first line; length */

#define SCROLLBAR_W 12
#define UI_LINE     19		/* fb_font_line(FONT_UI) */

/* Apps (apps.c, apps2.c) */
void app_terminal(void);
void app_terminal_command(const char *why, const char *line);
void app_about(void);
void app_files(void);
void app_folder(const char *path);	/* Files, at that one */
void app_calc(void);
void app_viewer(const char *name);
void app_alert(const char *title, const char *l1, const char *l2);
void app_puzzle(void);
void app_clock(void);
void app_notepad(const char *name);
void app_paint(const char *name);
void app_search(void);
void app_tasks(void);
void app_setting(int id);		/* Settings, open at that one */
void app_browse(const char *words);	/* an address, or something to look up */
int  sheet_sum(const char *s, struct dec *out);	/* 1 if it was one */

/* clock.c */
void clock_poll(void);			/* once a second, for the alarm */
void clock_timer(u32 ms);

/* gui.c: a word in the corner of the screen, with a ring or without */
void gui_notice(const char *head, const char *body, int rings);
int         rail_entries(void);
const char *rail_entry(int i);		/* NULL if it is not on the rail */
void        rail_reveal(int i);
void        rail_picture(int i, int cx, int cy, int size);
					/* -1 Settings, -2 the App Store */
void app_monitor(void);
void app_store(void);
void app_settings(void);
void app_disks(void);
void app_sectors(void);
void app_calendar(void);
void app_sheet(const char *path);		/* NULL: the last one */
void app_snake(void);
void app_tones(void);
void app_player(const char *path);	/* sound, from a file */
void app_welcome(void);
void app_browser(const char *url);
void app_open_file(const char *name);	/* with whatever suits it */
void app_preview(const char *name);	/* NULL: to choose one */
void preview_moved(const char *from, const char *to);
void app_preview_bytes(const char *name, const void *p, u32 n);

/* Applications from the store, by number */
struct window *app_window(int app);
void rail_add(int app, const char *name, int group);
void rail_drop(int app);

/* Which of them the dock keeps, as settings.conf has it */
const char *dock_text(void);
void dock_from(const char *text);	/* NULL: as it comes */

/* limited.c: what the website's version keeps back. An ordinary build has
 * none of it, and the compiler drops every question. */
#ifdef LIMITED
int limited(void);			/* and not unlocked yet */
int kept_back(const char *name);
int kept_app(const char *name);		/* the same, and says so */
int kept_command(const char *name);
int unlock(const char *word);
#else
#define limited()       0
#define kept_back(n)    0
#define kept_app(n)     0
#define kept_command(n) 0
#define unlock(w)       0
#endif

#endif
