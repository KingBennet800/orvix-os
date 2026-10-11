/* Orvix OS - the doomgeneric platform layer
 *
 * doomgeneric reduces a port to six functions: start up, hand over a
 * frame, sleep, say what time it is, hand over a key, set the window
 * title. Everything above them is the 1993 engine untouched.
 *
 * The reason that port was chosen over any other is doomgeneric_Tick():
 * it runs exactly one frame and returns. Doom's own main loop never
 * returns, and an operating system whose desktop freezes while a game
 * is open is not a desktop. Here the tick is driven from the window
 * manager's per-window timer, so the rest of Orvix keeps running --
 * windows still drag, the clock still ticks, the terminal still takes
 * commands -- while the game is playing.
 *
 * This file is compiled with Doom's flags and Doom's headers, so it
 * cannot see kernel/gui.h and does not know what a window is. The four
 * doom_engine_* functions at the bottom are the whole interface to
 * kernel/doomapp.c, which does.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "doomgeneric.h"
#include "doomkeys.h"

/* ---- what the kernel provides ---- */
extern unsigned int timer_ms(void);
extern void         sleep_ms(unsigned int ms);
extern void         serial_puts(const char *s);
extern int          kbd_raw_poll(void);		/* set-1 scancode, 0 = none */
extern void         kbd_raw_flush(void);
extern int          setjmp(unsigned long env[6]);
extern void         longjmp(unsigned long env[6], int val);

void doomgeneric_Create(int argc, char **argv);
void doomgeneric_Tick(void);

/* ================================================================== *
 * Keys
 *
 * Doom wants key-down and key-up separately, and it wants the physical
 * key rather than the character it would produce: its bindings are by
 * position, and holding a movement key is a state rather than a stream
 * of repeats. Orvix's cooked key queue has neither property -- it has
 * no releases in it at all -- so this reads the raw queue instead,
 * which both the PS/2 and the USB driver publish set-1 scancodes to.
 * ================================================================== */
static unsigned char scan_to_doom(unsigned char sc)
{
	switch (sc) {
	case 0x01: return KEY_ESCAPE;
	case 0x1c: return KEY_ENTER;
	case 0x0f: return KEY_TAB;
	case 0x0e: return KEY_BACKSPACE;
	case 0x39: return ' ';

	case 0x48: return KEY_UPARROW;
	case 0x50: return KEY_DOWNARROW;
	case 0x4b: return KEY_LEFTARROW;
	case 0x4d: return KEY_RIGHTARROW;

	case 0x1d: return KEY_FIRE;		/* left control */
	case 0x38: return KEY_LALT;		/* left alt: strafe */
	case 0x2a: return KEY_RSHIFT;		/* left shift: run  */
	case 0x36: return KEY_RSHIFT;		/* right shift      */

	/* Use is Space on a modern keyboard and Enter in the menus; the
	 * engine's own default is Space, which is already mapped above.
	 * E is added because nobody under forty reaches for Space. */
	case 0x12: return KEY_USE;		/* E */

	case 0x3b: return KEY_F1;
	case 0x3c: return KEY_F2;
	case 0x3d: return KEY_F3;
	case 0x3e: return KEY_F4;
	case 0x3f: return KEY_F5;
	case 0x40: return KEY_F6;
	case 0x41: return KEY_F7;
	case 0x42: return KEY_F8;
	case 0x43: return KEY_F9;
	case 0x44: return KEY_F10;
	case 0x57: return KEY_F11;
	case 0x58: return KEY_F12;

	case 0x4a: return KEY_MINUS;
	case 0x4e: return KEY_EQUALS;
	case 0x0c: return KEY_MINUS;
	case 0x0d: return KEY_EQUALS;
	case 0x3a: return KEY_CAPSLOCK;
	case 0x47: return KEY_HOME;
	case 0x4f: return KEY_END;
	case 0x49: return KEY_PGUP;
	case 0x51: return KEY_PGDN;
	case 0x52: return KEY_INS;
	case 0x53: return KEY_DEL;
	case 0x45: return KEY_PAUSE;

	default: break;
	}

	/* The number row, for weapon selection -- which is the only thing
	 * most people ever press that is not a movement key. */
	if (sc >= 0x02 && sc <= 0x0b) {
		static const char row[10] = {
			'1','2','3','4','5','6','7','8','9','0'
		};

		return (unsigned char)row[sc - 0x02];
	}

	/* The rest of the letters, for the menus and the cheat codes. */
	{
		static const char letters[0x36] = {
			[0x10] = 'q', [0x11] = 'w', [0x12] = 'e', [0x13] = 'r',
			[0x14] = 't', [0x15] = 'y', [0x16] = 'u', [0x17] = 'i',
			[0x18] = 'o', [0x19] = 'p',
			[0x1e] = 'a', [0x1f] = 's', [0x20] = 'd', [0x21] = 'f',
			[0x22] = 'g', [0x23] = 'h', [0x24] = 'j', [0x25] = 'k',
			[0x26] = 'l',
			[0x2c] = 'z', [0x2d] = 'x', [0x2e] = 'c', [0x2f] = 'v',
			[0x30] = 'b', [0x31] = 'n', [0x32] = 'm',
		};

		if (sc < sizeof(letters) && letters[sc])
			return (unsigned char)letters[sc];
	}
	return 0;
}

int DG_GetKey(int *pressed, unsigned char *key)
{
	for (;;) {
		int sc = kbd_raw_poll();
		unsigned char k;

		if (!sc)
			return 0;		/* nothing waiting */

		/* 0xE0 prefixes an extended key. The second byte carries
		 * the same low seven bits as the equivalent unextended
		 * key for everything Doom cares about, so the prefix is
		 * simply dropped. */
		if (sc == 0xe0)
			continue;

		k = scan_to_doom((unsigned char)(sc & 0x7f));
		if (!k)
			continue;		/* a key Doom has no use for */

		*pressed = (sc & 0x80) ? 0 : 1;
		*key = k;
		return 1;
	}
}

/* ================================================================== *
 * The platform functions
 * ================================================================== */
static char window_title[64] = "Doom";
static int  frame_ready;

void DG_Init(void)
{
	/* Whatever accumulated in the raw queue while the engine was
	 * loading the WAD is not input to the game. */
	kbd_raw_flush();
	frame_ready = 0;
}

void DG_DrawFrame(void)
{
	/* Nothing is pushed to the screen here. The window manager owns
	 * the display, and it repaints when it repaints; this only says
	 * that DG_ScreenBuffer now holds a complete frame. Blitting from
	 * inside the engine would mean drawing over whatever window
	 * happens to be in front of the game. */
	frame_ready = 1;
}

void DG_SleepMs(uint32_t ms)
{
	sleep_ms(ms);
}

uint32_t DG_GetTicksMs(void)
{
	return timer_ms();
}

void DG_SetWindowTitle(const char *title)
{
	if (!title)
		return;
	strncpy(window_title, title, sizeof(window_title) - 1);
	window_title[sizeof(window_title) - 1] = '\0';
}

/* ================================================================== *
 * What kernel/doomapp.c calls
 *
 * The engine has no teardown path -- static tables, a zone allocator
 * with its own free list, and an I_Error that longjmps out of wherever
 * it was. So startup is guarded with setjmp: a failure during
 * initialisation comes back here rather than taking the kernel with it,
 * and is reported as the engine having stopped.
 * ================================================================== */
static unsigned long start_env[6];
static int engine_running;
static int engine_dead;

/* I_Error() in i_system.c calls exit(), which orvix_libc.c turns into a
 * quit request and a halt. That is right once the game is running, but
 * during startup it would hang the machine on, say, a corrupt WAD. So
 * startup runs under setjmp and I_Error's path back is this. */
void doom_engine_abort(void)
{
	if (!engine_running)
		longjmp(start_env, 1);
}

int doom_engine_start(void)
{
	static char arg0[] = "doom";
	static char *argv[1] = { arg0 };

	if (engine_dead)
		return -1;

	if (setjmp(start_env) != 0) {
		engine_dead = 1;
		serial_puts("[doom] the engine stopped during startup\n");
		return -1;
	}

	serial_puts("[doom] starting\n");
	doomgeneric_Create(1, argv);
	engine_running = 1;
	serial_puts("[doom] running\n");
	return 0;
}

void doom_engine_tick(void)
{
	if (engine_running && !engine_dead)
		doomgeneric_Tick();
}

int doom_engine_failed(void)
{
	return engine_dead;
}

/* The frame the window should draw, in exactly the layout the back
 * buffer uses: 32-bit xRGB, no padding. That is why fb_blit32() can
 * take it a row at a time with no conversion at all. */
const uint32_t *doom_engine_frame(int *w, int *h)
{
	if (!engine_running || !frame_ready || !DG_ScreenBuffer)
		return NULL;
	if (w) *w = DOOMGENERIC_RESX;
	if (h) *h = DOOMGENERIC_RESY;
	return (const uint32_t *)DG_ScreenBuffer;
}

void doom_engine_title(char *out, int cap)
{
	if (out && cap > 0) {
		strncpy(out, window_title, (size_t)cap - 1);
		out[cap - 1] = '\0';
	}
}

/* ================================================================== *
 * Hardware Orvix does not have
 *
 * The engine is built without the joystick and network modules -- there
 * is no gamepad driver and no network stack -- but a handful of call
 * sites reference them unconditionally. These are the four symbols that
 * leaves, and all four are the "nothing is attached" answer.
 * ================================================================== */
#include "doomtype.h"

boolean net_client_connected;	/* never: there is no network */
boolean drone;			/* a spectator in a netgame     */

void I_InitJoystick(void) { }
void I_BindJoystickVariables(void) { }
