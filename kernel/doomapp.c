/* Orvix OS - the window Doom runs in
 *
 * The engine itself is id Software's, with doomgeneric's platform shim
 * in doom/. This file is the Orvix side of that shim: a window that owns
 * the game, a tick callback that advances it one frame, and the
 * translation of Orvix's input into what the engine expects.
 *
 * The engine runs inside the window's tick rather than on a thread of
 * its own, because Orvix has no threads. doomgeneric_Tick() runs exactly
 * one frame and returns, which is the whole reason that port was chosen:
 * the original main loop never returns, and an operating system whose
 * desktop stops responding while a game is open is not a desktop.
 *
 * Nothing here is conditional on the game being any good. It is the one
 * real application on the machine -- hundreds of thousands of lines
 * written against a hosted C library, running on a kernel with no libc
 * -- and that is what it is for: everything it needs that was missing
 * got written, and the rest of the system is better for it.
 */
#include "gui.h"

/* ---- the interface doom/doomgeneric_orvix.c provides ----
 *
 * Declared here rather than in a header of its own because the engine
 * is built with its own include path: doom/ cannot see kernel/gui.h and
 * kernel/ must not see Doom's headers.
 */
#ifdef HAVE_DOOM
int        doom_engine_start(void);		/* 0 on success */
void       doom_engine_tick(void);
int        doom_engine_failed(void);
const u32 *doom_engine_frame(int *w, int *h);
void       doom_engine_title(char *out, int cap);
#endif

#define DOOM_W 640
#define DOOM_H 400

struct doom_state {
	int started;
	int dead;			/* the engine gave up */
	int frames;
	int fps;
	u32 fps_at;
	char why[72];
};

static struct window *doom_win;
static struct doom_state *doom_st;

/* The engine's own exit path calls this: `quit` from its menu, or a
 * fatal error. It cannot simply return into the tick, because by then
 * the engine's own stack is gone. */
static int doom_quit_requested;

void doom_request_quit(void) { doom_quit_requested = 1; }

int doom_app_open(void) { return doom_win != NULL && doom_st != NULL; }
int doom_app_fps(void)  { return doom_st ? doom_st->fps : 0; }

/* ------------------------------------------------------------------ *
 * Painting
 * ------------------------------------------------------------------ */
static void doom_draw(struct window *w)
{
	struct doom_state *s = w->data;
	const u32 *frame = NULL;
	int fw = 0, fh = 0;
	char buf[80];

#ifdef HAVE_DOOM
	if (s->started && !s->dead)
		frame = doom_engine_frame(&fw, &fh);
#endif

	if (frame && fw > 0 && fh > 0) {
		/* Integer scaling only. The engine renders 640x400 and
		 * there is no filtering here; a non-integer scale would
		 * drop or double whole rows of pixels and the result looks
		 * considerably worse than a smaller picture. */
		int scale = w->w / fw;
		int sv = w->h / fh;
		int ox, oy, y;

		if (sv < scale)
			scale = sv;
		if (scale < 1)
			scale = 1;

		ox = w->x + (w->w - fw * scale) / 2;
		oy = w->y + (w->h - fh * scale) / 2;

		/* The letterbox, so a resized window does not keep the
		 * previous frame's edges around the picture. */
		if (fw * scale < w->w || fh * scale < w->h)
			fb_fill(w->x, w->y, w->w, w->h, C_BLACK);

		if (scale == 1) {
			fb_blit32(ox, oy, fw, fh, frame, fw);
		} else {
			/* One source row expanded across `scale` rows. A
			 * per-pixel loop at 1280x800 is four times the work
			 * of a row blit and shows up as dropped frames. */
			static u32 row[DOOM_W * 4];
			int x, k;

			if (fw * scale > (int)(sizeof(row) / sizeof(row[0])))
				scale = (int)(sizeof(row) / sizeof(row[0]))
					/ fw;
			for (y = 0; y < fh; y++) {
				const u32 *src = frame + (u32)y * fw;

				for (x = 0; x < fw; x++)
					for (k = 0; k < scale; k++)
						row[x * scale + k] = src[x];
				for (k = 0; k < scale; k++)
					fb_blit32(ox, oy + y * scale + k,
						  fw * scale, 1, row,
						  fw * scale);
			}
		}
		return;
	}

	/* No picture: say why, in the window, rather than leaving a black
	 * rectangle and a serial log nobody is watching. */
	fb_fill(w->x, w->y, w->w, w->h, RGB(0x12, 0x12, 0x16));
	{
		int cx = w->x + w->w / 2;
		int cy = w->y + w->h / 2;
		const char *line = s->why[0] ? s->why : "starting...";
		int tw = fb_text_wf(line, FONT_UI);

		fb_text_f(cx - tw / 2, cy - 10, line, FONT_UI,
			  RGB(0xc8, 0xc8, 0xd2));

		if (s->dead) {
			snprintf(buf, sizeof(buf),
				 "Close this window and run `doom info` for "
				 "the detail.");
			tw = fb_text_wf(buf, FONT_UI);
			fb_text_f(cx - tw / 2, cy + 16, buf, FONT_UI,
				  RGB(0x7a, 0x7a, 0x86));
		}
	}
}

/* ------------------------------------------------------------------ *
 * One frame
 * ------------------------------------------------------------------ */
static void doom_tick(struct window *w)
{
	struct doom_state *s = w->data;

	if (s->dead)
		return;

#ifdef HAVE_DOOM
	if (!s->started) {
		/* Startup reads the whole WAD directory and builds the
		 * texture tables; it takes long enough to be worth
		 * painting the window first, which gui_pump() in
		 * app_doom() has already done. */
		if (doom_engine_start() != 0) {
			s->dead = 1;
			strzcpy(s->why,
				"The engine stopped during startup; see the "
				"serial log.", sizeof(s->why));
			gui_damage_win(w);
			return;
		}
		s->started = 1;
		s->why[0] = '\0';
	}

	doom_engine_tick();

	if (doom_quit_requested || doom_engine_failed()) {
		/* The engine's global state is not re-initialisable: it
		 * has static tables, a zone allocator with its own free
		 * list, and no teardown path at all. Starting it twice in
		 * one boot does not work, and pretending otherwise would
		 * fail in a far more confusing way than saying so. */
		s->dead = 1;
		strzcpy(s->why, "The engine cannot be restarted in place; "
			"restart Orvix to play again.", sizeof(s->why));
		gui_damage_win(w);
		return;
	}

	s->frames++;
	if ((s32)(timer_ms() - s->fps_at) >= 0) {
		s->fps = s->frames;
		s->frames = 0;
		s->fps_at = timer_ms() + 1000;
	}

	/* The frame is new every tick, so this is always a real repaint
	 * -- but only of the window, never the whole desktop. */
	gui_damage_win(w);
#else
	(void)s;
#endif
}

static void doom_closed(struct window *w)
{
	(void)w;
	doom_win = NULL;
	doom_st = NULL;
}

/* Keys reach the engine through the raw scancode queue rather than
 * through this callback: Doom wants key-down and key-up separately and
 * by physical position, and the cooked queue has neither. The callback
 * exists so that the window still takes focus and so Alt-W can close it
 * -- the desktop claims Alt before any window sees it. */
static void doom_key(struct window *w, int key)
{
	(void)w; (void)key;
}

/* ------------------------------------------------------------------ *
 * Opening it
 * ------------------------------------------------------------------ */
void app_doom(void)
{
	struct window *w;
	struct doom_state *s;

	/* One at a time, always: two windows would be two engines, and
	 * there is only one of everything inside it. */
	if (doom_win) {
		win_focus(doom_win);
		return;
	}

	w = win_open("Doom", 0, 0, DOOM_W, DOOM_H);
	if (!w)
		return;
	s = kcalloc(1, sizeof(*s));
	if (!s) {
		win_close(w);
		return;
	}

	w->data = s;
	w->dark = 1;
	w->min_w = 320;
	w->min_h = 200;
	w->draw = doom_draw;
	w->key = doom_key;
	w->closed = doom_closed;
	doom_win = w;
	doom_st = s;

	s->fps_at = timer_ms() + 1000;

#ifndef HAVE_DOOM
	s->dead = 1;
	strzcpy(s->why, "This build has no Doom engine in it.",
		sizeof(s->why));
#else
	if (!cpu_has_fpu()) {
		s->dead = 1;
		strzcpy(s->why, "Not starting: there is no FPU.",
			sizeof(s->why));
	} else if (!wad_present()) {
		s->dead = 1;
		strzcpy(s->why, "No WAD on this machine. Orvix looks in the "
			"disk region past the volume, and on the ESP.",
			sizeof(s->why));
	} else {
		strzcpy(s->why, "loading the WAD...", sizeof(s->why));
		/* 28 ms is a little faster than the engine's own 35 fps
		 * cap, so the cap is the engine's and not the window
		 * manager's. */
		w->tick = doom_tick;
		w->tick_ms = 28;
	}
#endif

	win_focus(w);
	gui_invalidate();
	gui_pump();			/* show the window before the wait */
}
