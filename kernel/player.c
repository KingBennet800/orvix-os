/* Orvix OS - Player, for sound that is in a file (WAV)
 *
 * The file is copied first, since the mixer reads it from an interrupt and
 * somebody may well delete it while it plays.
 */
#include "gui.h"
#include "files.h"
#include "sound.h"

#define PEAKS 120

struct player {
	struct sound_wave w;
	u8  *data;
	u32  size;
	u8   peak[PEAKS];		/* 0..100, how loud it is there */
	int  held;			/* the time is being dragged */
	int  over;
};

static struct window *owner;		/* whose sound it is */

static void pause(struct window *w)
{
	struct player *p = w->data;

	p->w.playing = 0;
	w->tick_ms = 0;
}

static void play(struct window *w)
{
	struct player *p = w->data;

	if (!sound_ready())
		return;
	if (owner && owner != w) {
		pause(owner);
		gui_damage_body(owner);
	}
	if (p->w.at >= p->w.frames)
		p->w.at = 0;
	owner = w;
	sound_wave(&p->w);
	p->w.playing = 1;
	w->tick_ms = 100;
}

/* The bars: where they are. */
static void bars(struct window *w, int *x, int *y, int *wide, int *h)
{
	*x = 88;
	*y = 22;
	*wide = w->w - 88 - 20;
	*h = w->h - 22 - 48;
}

static void clock_text(char *b, int room, u32 s)
{
	snprintf(b, (size_t)room, "%u:%02u", s / 60, s % 60);
}

static void draw(struct window *w)
{
	struct player *p = w->data;
	int x, y, wide, h, i, cx = w->x + 46, cy, n, at;
	char b[64];

	bars(w, &x, &y, &wide, &h);
	x += w->x;
	y += w->y;
	cy = y + h / 2;
	fb_circle(cx, cy, 24, C_FILL, 255);
	if (p->w.playing) {
		fb_round_rect_aa(cx - 8, cy - 9, 6, 18, 2, C_WHITE, 255);
		fb_round_rect_aa(cx + 2, cy - 9, 6, 18, 2, C_WHITE, 255);
	} else {
		for (i = -8; i <= 8; i += 2)
			fb_line(cx - 4, cy + i, cx + 8, cy, 3, C_WHITE, 255);
	}
	n = wide / 5;
	if (n > PEAKS)
		n = PEAKS;
	at = (int)((u64)p->w.at * (u32)n / p->w.frames);
	for (i = 0; i < n; i++) {
		int k = p->peak[i * PEAKS / n] * h / 100;

		if (k < 4)
			k = 4;
		fb_round_rect_aa(x + i * wide / n, cy - k / 2, 3, k, 1,
				 i < at ? C_ACCENT : C_SEP, 255);
	}
	y = w->y + w->h - 36;
	clock_text(b, sizeof(b), p->w.at / p->w.rate);
	fb_text_f(x, y, b, FONT_UI, C_TEXT_2);
	clock_text(b, sizeof(b), p->w.frames / p->w.rate);
	fb_text_f(x + wide - fb_text_wf(b, FONT_UI), y, b, FONT_UI, C_TEXT_3);
	if (!sound_ready())
		strcpy(b, "This computer has no sound card Orvix knows");
	else if (!cfg(S_VOLUME))
		strcpy(b, "The volume is off, in Settings");
	else
		snprintf(b, sizeof(b), "%u.%u kHz, %d-bit, %s",
			 p->w.rate / 1000, p->w.rate % 1000 / 100, p->w.bits,
			 p->w.channels == 1 ? "mono" : "stereo");
	i = fb_text_wf(b, FONT_UI);
	if (i < wide - 80)
		fb_text_f(x + (wide - i) / 2, y, b, FONT_UI, C_TEXT_3);
}

static void seek(struct window *w, int mx)
{
	struct player *p = w->data;
	int x, y, wide, h;

	bars(w, &x, &y, &wide, &h);
	mx = mx < x ? 0 : mx > x + wide ? wide : mx - x;
	p->w.at = (u32)((u64)p->w.frames * (u32)mx / (u32)wide);
	p->w.part = 0;
	gui_damage_body(w);
}

static void toggle(struct window *w)
{
	struct player *p = w->data;

	if (p->w.playing)
		pause(w);
	else
		play(w);
	gui_damage_body(w);
}

static void click(struct window *w, int mx, int my, int down, int dbl)
{
	struct player *p = w->data;

	(void)my; (void)dbl;
	if (!down) {
		p->held = 0;
	} else if (mx < 80) {
		toggle(w);
	} else {
		p->held = 1;
		seek(w, mx);
	}
}

static void motion(struct window *w, int x, int y)
{
	(void)y;
	if (((struct player *)w->data)->held)
		seek(w, x);
}

static void key(struct window *w, int k)
{
	struct player *p = w->data;
	u32 five = p->w.rate * 5;

	switch (k) {
	case ' ':
	case '\n':      toggle(w); break;
	case KEY_LEFT:  p->w.at = p->w.at > five ? p->w.at - five : 0; break;
	case KEY_RIGHT: p->w.at += five; break;
	case KEY_HOME:  p->w.at = 0; break;
	}
	if (p->w.at > p->w.frames)
		p->w.at = p->w.frames;
	gui_damage_body(w);
}

static void tick(struct window *w)
{
	if (!((struct player *)w->data)->w.playing)
		w->tick_ms = 0;		/* that was all of it */
	gui_damage_body(w);
}

static void closed(struct window *w)
{
	struct player *p = w->data;

	if (!p)
		return;
	if (owner == w) {
		sound_wave(NULL);
		owner = NULL;
	}
	if (p->data)
		big_free(p->data, p->size);
}

/* How loud it is, along the way. */
static void look(struct player *p)
{
	u32 i, k, top = 1, b = (u32)p->w.bits / 8 * (u32)p->w.channels;
	u32 each = p->w.frames / PEAKS, m[PEAKS];

	for (i = 0; i < PEAKS; i++) {
		u32 step = each / 400 + 1;

		m[i] = 0;
		for (k = 0; k < each; k += step) {
			const u8 *s = p->w.data + (i * each + k) * b;
			int n = p->w.bits / 8;
			s32 v = n == 1 ? (s[0] - 128) * 256 :
				(s16)(s[n - 2] | s[n - 1] << 8);

			if (v < 0)
				v = -v;
			if ((u32)v > m[i])
				m[i] = (u32)v;
		}
		if (m[i] > top)
			top = m[i];
	}
	for (i = 0; i < PEAKS; i++)
		p->peak[i] = (u8)(m[i] * 100 / top);
}

void app_player(const char *path)
{
	struct fs_file *f = fs_find(path);
	struct sound_wave have;
	struct window *w;
	struct player *p;

	w = win_with(APP_NONE, path);
	if (w && w->draw == draw) {
		win_focus(w);
		return;
	}
	if (!f || !wave_read((const u8 *)f->data, f->size, &have)) {
		app_alert("Player", "This sound cannot be played.",
			  "Orvix plays WAV files that are not compressed.");
		return;
	}
	w = win_open("", 0, 0, 460, 190);
	if (!w)
		return;
	p = kcalloc(1, sizeof(*p));
	w->data = p;
	w->closed = closed;
	if (p)
		p->data = big_alloc(f->size);
	if (!p || !p->data) {
		win_close(w);
		app_alert("Player", "There is not enough memory for it.", "");
		return;
	}
	p->size = f->size;
	memcpy(p->data, f->data, f->size);
	wave_read(p->data, p->size, &p->w);
	look(p);
	win_holds(w, path);
	w->min_w = 340;
	w->min_h = 130;
	w->draw = draw;
	w->click = click;
	w->motion = motion;
	w->key = key;
	w->tick = tick;
	win_focus(w);
	play(w);
}
