/* Orvix OS - the loading screen
 *
 * What a machine shows while it starts: the mark, the name, a bar that
 * fills, and one line saying what it is doing. It replaces a wall of
 * boot messages that nobody reads and that tells a stranger nothing
 * except that something technical is happening.
 *
 * The messages are not lost -- every one of them still goes down the
 * serial line, and the whole report is still drawn on screen when
 * something has gone wrong and the detail is the point.
 *
 * It is also a liveness indicator, for the same reason the rail's mark
 * animates once the desktop is up: the bar is advanced by the boot
 * itself, so a machine that stops during startup leaves the bar exactly
 * where it stopped, and the line underneath names the last thing that
 * finished.
 */
#include "include/orvix.h"
#include "gui.h"

static int   active;
static int   steps_done;
static char  current[64];

/* Boot does not know how many steps it will take until it has taken
 * them, so the bar is paced against a nominal count and never quite
 * reaches the end until splash_done() says so. A bar that fills early
 * and then sits there looks broken; one that creeps is forgiven. */
#define NOMINAL_STEPS 22

static int percent(void)
{
	int p = steps_done * 92 / NOMINAL_STEPS;

	return p > 92 ? 92 : p;
}

/* The mark, three strokes, at whatever size it is given. The rail draws
 * the same shape 16 pixels wide; this one is the full-dress version. */
static void mark(int cx, int cy, int w, int t, int gap)
{
	int narrow = w * 4 / 7;

	fb_round_rect_aa(cx - w / 2,      cy - gap - t, w,      t, t / 2,
			 C_ACCENT, 255);
	fb_round_rect_aa(cx - narrow / 2, cy,           narrow, t, t / 2,
			 RGB(0x8a, 0x8a, 0x98), 255);
	fb_round_rect_aa(cx - w / 2,      cy + gap + t, w,      t, t / 2,
			 RGB(0x8a, 0x8a, 0x98), 255);
}

static int bar_width(void)
{
	int barw = fb_width() / 4;

	if (barw < 260) barw = 260;
	if (barw > 520) barw = 520;
	return barw;
}

static void paint(void)
{
	int W = fb_width(), H = fb_height();
	int cx = W / 2, cy = H / 2;
	int barw = bar_width(), barh = 6;
	int bx, by, fill;
	const char *name = "ORVIX";
	int nw;

	if (!fb_ready())
		return;

	fb_clip_reset();
	fb_bounds_reset();
	fb_gradient_v(0, 0, W, H, C_TRACK_TOP, C_TRACK);

	/* Scale with the screen: the same artwork at 1024x768 and at
	 * 2560x1600, not a small thing marooned in the middle. */
	{
		int mw = W / 10;

		if (mw < 72)  mw = 72;
		if (mw > 168) mw = 168;
		mark(cx, cy - 104, mw, 8, 13);
	}

	nw = fb_text_wf(name, FONT_TITLE);
	fb_text_f(cx - nw / 2, cy - 18, name, FONT_TITLE, C_WHITE);

	{
		const char *v = "version " ORVIX_VERSION
				"  \"" ORVIX_CODENAME "\"";
		int vw = fb_text_wf(v, FONT_UI);

		fb_text_fa(cx - vw / 2, cy + 22, v, FONT_UI,
			   RGB(0x7a, 0x7a, 0x88), 255);
	}

	bx = cx - barw / 2;
	by = cy + 74;
	fb_round_rect_aa(bx, by, barw, barh, barh / 2,
			 RGB(0x2a, 0x2a, 0x33), 255);
	fill = barw * percent() / 100;
	if (fill > 0)
		fb_round_rect_aa(bx, by, fill < barh ? barh : fill, barh,
				 barh / 2, C_ACCENT, 255);

	if (current[0]) {
		int tw = fb_text_wf(current, FONT_UI);

		fb_text_fa(cx - tw / 2, by + 26, current, FONT_UI,
			   RGB(0x8e, 0x8e, 0x9c), 255);
	}

	fb_flush();
}

void splash_begin(void)
{
	if (!fb_ready())
		return;
	active = 1;
	steps_done = 0;
	current[0] = '\0';
	paint();
}

int splash_active(void) { return active; }

void splash_step(const char *what)
{
	if (!active)
		return;
	steps_done++;
	if (what) {
		/* The report's own wording, minus the leading spaces the
		 * nested lines carry. */
		while (*what == ' ')
			what++;
		strzcpy(current, what, sizeof(current));
	}
	paint();
}

/* Run the bar out to the end and hold it there for a moment. Without
 * the pause the last thing a person sees is a bar at nine tenths. */
void splash_done(void)
{
	int i;

	if (!active)
		return;
	strzcpy(current, "starting the desktop", sizeof(current));

	for (i = 92; i <= 100; i += 2) {
		int barw = bar_width();
		int bx = fb_width() / 2 - barw / 2;
		int by = fb_height() / 2 + 74;

		steps_done = NOMINAL_STEPS;	/* percent() now reads 92 */
		paint();
		fb_round_rect_aa(bx, by, barw * i / 100, 6, 3, C_ACCENT, 255);
		fb_flush_rect(bx, by, barw, 6);
		sleep_ms(26);
	}
	sleep_ms(260);
	active = 0;
}

/* Hand the screen back for the full report: something has gone wrong
 * and the detail is now the point. */
void splash_abandon(void)
{
	active = 0;
}
