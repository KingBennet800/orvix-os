/* Orvix OS - Welcome, the first time a computer starts it
 *
 * Three things to choose, each shown as what it looks like, and the desktop
 * behind the window follows along. They are ordinary settings; this is only
 * a nicer place to meet them.
 */
#include "gui.h"
#include "sound.h"

#define WW      600
#define WH      484
#define PAD     28
#define GAP     14
#define LOOK_Y  112
#define LOOK_H  104
#define THEME_Y 254
#define THEME_H 70
#define TINT_Y  362

enum { R_LOOK, R_THEME, R_TINT, ROWS };
static const int count[ROWS] = { 3, 4, 6 };

struct welcome { int row, keys, pressed; };	/* keys: they are in use */

static int chosen(int row)
{
	return row == R_LOOK ? cfg(S_NEW_LOOK) + (cfg(S_NEW_LOOK) &&
						  cfg(S_GLASS)) :
	       row == R_THEME ? cfg(S_THEME) : cfg(S_ACCENT);
}

static void choose(int row, int i)
{
	if (i < 0 || i >= count[row] || i == chosen(row))
		return;
	if (row == R_LOOK) {
		cfg_set(S_GLASS, i == 2);
		cfg_set(S_NEW_LOOK, i > 0);
	} else {
		cfg_set(row == R_THEME ? S_THEME : S_ACCENT, i);
	}
	sound_play(SND_TICK);
}

static struct rect spot(int row, int i)
{
	int w;

	if (row == R_TINT)
		return (struct rect){ PAD + i * 48, TINT_Y, 38, 38 };
	w = (WW - PAD * 2 - GAP * (count[row] - 1)) / count[row];
	return (struct rect){ PAD + i * (w + GAP),
			      row == R_LOOK ? LOOK_Y : THEME_Y, w,
			      row == R_LOOK ? LOOK_H : THEME_H };
}

/* A desktop the size of a stamp: folds, a window, and a rail or a dock. */
static void mini_desk(int x, int y, int w, int h, int look)
{
	u32 a = cfg_accent(cfg(S_ACCENT)), dark = rgb_mix(0x0c0c0f, a, 22, 100);
	int i, dw = look ? 86 : 9, dx = look ? x + (w - dw) / 2 : x + 6;
	int dh = look ? 13 : h - 14, dy = look ? y + h - 19 : y + 7;

	fb_round_rect_aa(x, y, w, h, 9, look ? rgb_mix(dark, a, 30, 100) :
			 dark, 255);
	for (i = 0; i < 3; i++)
		fb_line(x + 12 + i * 34, y + h - 6, x + w - 40 + i * 14,
			y + 12 + i * 24, 7 - i, a, (u8)(look ? 200 : 90));
	fb_round_rect_aa(x + 34, y + 16, 74, 48, look ? 7 : 3, C_WIN, 255);
	fb_round_rect_aa(x + 34, y + 16, 74, 11, look ? 5 : 3, C_HEAD, 255);
	fb_fill(x + 42, y + 36, 40, 3, C_SEP);
	fb_fill(x + 42, y + 43, 54, 3, C_SEP);
	fb_fill(x + 42, y + 50, 30, 3, C_SEP);
	if (look == 2) {
		fb_round_rect_aa(dx, dy, dw, dh, 6, 0xffffff, 40);
		fb_round_frame_aa(dx, dy, dw, dh, 6, 0xffffff, 220, 1);
	} else {
		fb_round_rect_aa(dx, dy, dw, dh, look ? 6 : 4,
				 look ? 0xffffff : 0x1d1d22, look ? 200 : 255);
	}
	for (i = 0; i < 6; i++)
		fb_round_rect_aa(look ? dx + 7 + i * 13 : dx + 2,
				 look ? dy + 3 : dy + 5 + i * 9,
				 look ? 7 : 5, look ? 7 : 5, 2,
				 i == 2 ? a : look ? 0x7088a8 : 0x8d8d99, 255);
}

static void mini_theme(int x, int y, int w, int h, int t)
{
	u32 c[4];

	cfg_theme_sample(t, c);			/* window, head, text, line */
	fb_round_rect_aa(x, y, w, h, 9, c[0], 255);
	fb_round_rect_aa(x, y, w, 24, 9, c[1], 255);
	fb_fill(x, y + 16, w, 8, c[1]);
	fb_fill(x, y + 24, w, 1, c[3]);
	fb_circle(x + 14, y + 12, 4, cfg_accent(cfg(S_ACCENT)), 255);
	fb_fill(x + 24, y + 11, w / 3, 3, c[2]);
	fb_fill(x + 12, y + 38, w - 40, 3, rgb_mix(c[0], c[2], 60, 100));
	fb_fill(x + 12, y + 48, w - 60, 3, rgb_mix(c[0], c[2], 35, 100));
	fb_round_frame_aa(x, y, w, h, 9, C_SEP, 255, 1);
}

static void heading(struct window *w, int y, int row, const char *what)
{
	const char *is = row == R_LOOK ? (chosen(row) == 0 ? "Classic" :
					  chosen(row) == 1 ? "New look, beta" :
					  "Liquid glass, beta") :
			 cfg_choice(row == R_THEME ? S_THEME : S_ACCENT,
				    chosen(row));
	int x = w->x + PAD;

	fb_text_f(x, w->y + y, what, FONT_UI_BOLD, C_TEXT);
	fb_text_f(x + fb_text_wf(what, FONT_UI_BOLD) + 10, w->y + y, is,
		  FONT_UI, C_TEXT_3);
}

static void draw(struct window *w)
{
	struct welcome *s = w->data;
	int row, i;

	fb_text_f(w->x + PAD, w->y + 22, "Make it yours", FONT_TITLE, C_TEXT);
	ui_text_fit(w->x + PAD, w->y + 52, w->w - PAD * 2,
		    "Click around, and the desktop follows. All of this stays "
		    "in Settings.", FONT_UI, C_TEXT_2);
	heading(w, LOOK_Y - 26, R_LOOK, "Look");
	heading(w, THEME_Y - 26, R_THEME, "Theme");
	heading(w, TINT_Y - 26, R_TINT, "Accent");
	for (row = 0; row < ROWS; row++)
		for (i = 0; i < count[row]; i++) {
			struct rect r = spot(row, i);
			int x = w->x + r.x, y = w->y + r.y, on;

			on = i == chosen(row);
			if (row == R_LOOK)
				mini_desk(x, y, r.w, r.h, i);
			else if (row == R_THEME)
				mini_theme(x, y, r.w, r.h, i);
			else
				fb_circle(x + 19, y + 19, 13, cfg_accent(i),
					  255);
			if (!on)
				continue;
			if (row == R_TINT)
				fb_round_frame_aa(x, y, 38, 38, 19, C_TEXT,
						  255, 2);
			else
				fb_round_frame_aa(x - 4, y - 4, r.w + 8,
						  r.h + 8, 13, C_ACCENT, 255,
						  s->keys && s->row == row ?
						  4 : 3);
		}
	ui_hairline(w->x, w->y + w->h - 62, w->w);
	fb_text_f(w->x + PAD, w->y + w->h - 41, chosen(R_LOOK) == 2 ?
		  "Glass needs a computer with some speed" :
		  "Orvix " ORVIX_VERSION, FONT_UI, C_TEXT_3);
	ui_button(w->x + w->w - PAD - 130, w->y + w->h - 47, 130, 32,
		  "Start using it", s->pressed, 1, BTN_PRIMARY);
}

static void click(struct window *w, int mx, int my, int down, int dbl)
{
	struct welcome *s = w->data;
	int row, i, over = ui_hit(mx, my, w->w - PAD - 130, w->h - 47, 130,
				  32);

	(void)dbl;
	if (!down) {
		i = s->pressed;
		s->pressed = 0;
		gui_damage_body(w);
		if (i && over)
			win_close(w);
		return;
	}
	s->pressed = over;
	s->keys = 0;
	for (row = 0; row < ROWS; row++)
		for (i = 0; i < count[row]; i++) {
			struct rect r = spot(row, i);

			if (ui_hit(mx, my, r.x, r.y, r.w, r.h)) {
				s->row = row;
				choose(row, i);
			}
		}
	gui_damage_body(w);
}

static void key(struct window *w, int k)
{
	struct welcome *s = w->data;

	if (k == '\n' || k == 27) {
		win_close(w);
		return;
	}
	s->keys = 1;
	if (k == '\t' || k == KEY_DOWN)
		s->row = (s->row + 1) % ROWS;
	else if (k == KEY_UP)
		s->row = (s->row + ROWS - 1) % ROWS;
	else if (k == KEY_LEFT || k == KEY_RIGHT)
		choose(s->row, chosen(s->row) + (k == KEY_RIGHT ? 1 : -1));
	gui_damage_body(w);
}

void app_welcome(void)
{
	struct window *w = win_named("Welcome to Orvix");
	struct welcome *s;

	if (w) {
		win_focus(w);
		return;
	}
	w = win_open("Welcome to Orvix", -1, -1, WW, WH);
	if (!w)
		return;
	s = kcalloc(1, sizeof(*s));
	if (!s) {
		win_close(w);
		return;
	}
	w->w = w->min_w = WW;		/* whatever size others open at */
	w->h = w->min_h = WH;
	w->x = (fb_width() - WW) / 2;
	w->y = (fb_height() - WH) / 2;
	gui_keep_on_screen(w);
	w->data = s;
	w->draw = draw;
	w->click = click;
	w->key = key;
	win_focus(w);
}
