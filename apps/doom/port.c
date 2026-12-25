/* Orvix OS - Doom, as an application from the App Store
 *
 * GPL-2, as the engine is (engine/LICENSE). The engine is doomgeneric, id
 * Software's own source by way of Chocolate Doom. This is what it leaves to
 * the machine: a picture, keys, the time, and a few files. What was changed
 * in the engine itself is in engine/CHANGES.
 *
 * It runs as any other application does, sealed off in ring 3. Nothing in
 * here ever waits: a tick comes, the game moves on by as much as it is
 * late, and that is all until the next.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "engine/doomtype.h"
#include "engine/doomkeys.h"
#include "engine/doomstat.h"
#include "engine/d_event.h"
#include "engine/d_main.h"
#include "engine/i_system.h"
#include "engine/i_timer.h"
#include "engine/i_video.h"
#include "engine/m_argv.h"
#include "engine/m_config.h"
#include "engine/m_fixed.h"
#include "engine/tables.h"
#include "engine/w_file.h"
#include "orvix.h"
#include "call.h"
#include "port.h"

const struct ox_api *ox;

extern byte doom1_wad[], doom1_wad_end[];

/* ------------------------------------------------------------------ *
 * The picture
 * ------------------------------------------------------------------ */
byte *I_VideoBuffer;
boolean screenvisible = true, screensaver_mode;
int usegamma, vanilla_keyboard_mapping = 1, usemouse = 1, mouse_threshold = 10;
static ox_u32 colors[256];
static int begun, gone;
static char trouble[160];

void I_InitGraphics(void)
{
	static byte px[SCREENWIDTH * SCREENHEIGHT];

	I_VideoBuffer = px;
}

void I_SetPalette(byte *p)
{
	int i;

	for (i = 0; i < 256; i++, p += 3)
		colors[i] = (ox_u32)gammatable[usegamma][p[0]] << 16 |
			    (ox_u32)gammatable[usegamma][p[1]] << 8 |
			    gammatable[usegamma][p[2]];
}

int I_GetPaletteIndex(int r, int g, int b)
{
	int i, best = 0, least = 1 << 30;

	for (i = 0; i < 256; i++) {
		int dr = r - (int)(colors[i] >> 16),
		    dg = g - (int)(colors[i] >> 8 & 255),
		    db = b - (int)(colors[i] & 255);
		int d = dr * dr + dg * dg + db * db;

		if (d < least) {
			least = d;
			best = i;
		}
	}
	return best;
}

void I_FinishUpdate(void)       { ox->redraw(); }
void I_ReadScreen(byte *to)
{
	memcpy(to, I_VideoBuffer, SCREENWIDTH * SCREENHEIGHT);
}
void I_UpdateNoBlit(void)       { }
void I_BeginRead(void)          { }
void I_EndRead(void)            { }
void I_EnableLoadingDisk(void)  { }
void I_StartFrame(void)         { }
void I_StartTic(void)           { }
void I_ShutdownGraphics(void)   { }
void I_GraphicsCheckCommandLine(void) { }
void I_CheckIsScreensaver(void) { }
void I_DisplayFPSDots(boolean on) { (void)on; }
void I_InitWindowTitle(void)    { }
void I_InitWindowIcon(void)     { }
void I_BindVideoVariables(void) { }
void I_SetWindowTitle(char *t)  { (void)t; }
void I_SetGrabMouseCallback(grabmouse_callback_t f) { (void)f; }
void I_InitJoystick(void)       { }
void I_BindJoystickVariables(void) { }
void I_Endoom(byte *data);
void I_Endoom(byte *data)       { (void)data; }

/* Doom's pixels are taller than they are wide: 320 by 200 of them were a
 * whole 4:3 screen. */
static void draw(void)
{
	int w, h, pw, ph;

	ox->size(&w, &h);
	ox->fill(0, 0, w, h, 0);
	if (!I_VideoBuffer || !begun) {
		const char *s = *trouble ? trouble : "Doom is loading";

		ox->text((w - ox->text_w(s, OX_FONT)) / 2, h / 2 - 10, s,
			 OX_FONT, 0xb0b0b0);
		return;
	}
	pw = w;
	ph = w * 3 / 4;
	if (ph > h) {
		ph = h;
		pw = h * 4 / 3;
	}
	ox->screen((w - pw) / 2, (h - ph) / 2, pw, ph, I_VideoBuffer, colors,
		   SCREENWIDTH, SCREENHEIGHT);
}

/* ------------------------------------------------------------------ *
 * Keys and the mouse
 * ------------------------------------------------------------------ */
extern boolean menuactive;
extern int messageToPrint, saveStringEnter;
extern char *savegamedir;
extern boolean sendpause;

static int shift, waiting;		/* until somebody is back */

/* W, A, S and D walk, but only when there is somewhere to walk: in a menu
 * they are letters, and the cheats are made of them wherever one is. */
static int key_of(int k)
{
	static const struct { int ox, doom; } same[] = {
		{ OX_UP, KEY_UPARROW }, { OX_DOWN, KEY_DOWNARROW },
		{ OX_LEFT, KEY_LEFTARROW }, { OX_RIGHT, KEY_RIGHTARROW },
		{ OX_HOME, KEY_HOME }, { OX_END, KEY_END },
		{ OX_PGUP, KEY_PGUP }, { OX_PGDN, KEY_PGDN },
		{ OX_DELETE, KEY_DEL }, { OX_INSERT, KEY_INS },
		{ OX_SHIFT, KEY_RSHIFT }, { OX_CTRL, KEY_FIRE },
		{ '\n', KEY_ENTER },
		{ '\b', KEY_BACKSPACE }, { ' ', KEY_USE },
		{ OX_F(1), KEY_F1 }, { OX_F(2), KEY_F2 }, { OX_F(3), KEY_F3 },
		{ OX_F(4), KEY_F4 }, { OX_F(5), KEY_F5 }, { OX_F(6), KEY_F6 },
		{ OX_F(7), KEY_F7 }, { OX_F(8), KEY_F8 }, { OX_F(9), KEY_F9 },
		{ OX_F(10), KEY_F10 }, { OX_F(11), KEY_F11 },
		{ OX_F(12), KEY_F12 },
	};
	unsigned i;

	for (i = 0; i < sizeof(same) / sizeof(same[0]); i++)
		if (same[i].ox == k)
			return same[i].doom;
	return k < 128 ? k : 0;
}

static int walk_of(int k)
{
	switch (k) {
	case 'w': return KEY_UPARROW;
	case 's': return KEY_DOWNARROW;
	case 'a': return KEY_STRAFE_L;
	case 'd': return KEY_STRAFE_R;
	case 'e': return KEY_USE;
	case 'f': return KEY_FIRE;	/* in a web page Ctrl and W close it */
	}
	return 0;
}

static void post(evtype_t type, int a, int b, int c)
{
	event_t e;

	memset(&e, 0, sizeof(e));
	e.type = type;
	e.data1 = a;
	e.data2 = b;
	e.data3 = c;
	D_PostEvent(&e);
}

static int typed(int k)
{
	static const char upper[] = "!@#$%^&*()";
	static const char lower[] = "1234567890";
	const char *p;

	if (k >= 128)
		return 0;
	if (shift && islower(k))
		return toupper(k);
	if (shift && (p = strchr(lower, k)) && k)
		return upper[p - lower];
	return k;
}

static byte held[OX_F(13)], as[OX_F(13)];

static void press(int k, int down)
{
	int menu = menuactive || messageToPrint || saveStringEnter ||
		   gamestate != GS_LEVEL || demoplayback, d;

	if (!begun || gone)
		return;
	if (!k) {
		for (k = 1; k < OX_F(13); k++)
			if (held[k])
				press(k, 0);
		/* Another window is in front now. */
		if (!menu && !paused)
			waiting = sendpause = true;
		return;
	}
	if (down && waiting) {
		waiting = 0;
		if (paused)
			sendpause = true;
	}
	if (k >= OX_F(13))
		return;
	if (k == OX_SHIFT)
		shift = down;
	if (!down) {
		if (held[k])
			post(ev_keyup, as[k], 0, 0);
		held[k] = 0;
		return;
	}
	d = menu ? 0 : walk_of(k);
	if (!d)
		d = key_of(k);
	/* In a menu what shoots and what opens doors choose. */
	if (menu && k == ' ')
		d = saveStringEnter ? ' ' : KEY_ENTER;
	if (menu && k == OX_CTRL)
		d = KEY_ENTER;
	if (!d)
		return;
	held[k] = 1;
	as[k] = (byte)d;
	post(ev_keydown, d, typed(k), 0);
}

/* Holding the button down fires, and moving it at the same time turns. */
static int button, mouse_x;

static void click(int x, int y, int down, int twice)
{
	(void)y; (void)twice;
	button = down;
	mouse_x = x;
	if (begun && !gone)
		post(ev_mouse, down, 0, 0);
}

static void drag(int x, int y)
{
	(void)y;
	if (begun && !gone && button && !menuactive)
		post(ev_mouse, 1, (x - mouse_x) * 6, 0);
	mouse_x = x;
}

/* ------------------------------------------------------------------ *
 * The time
 * ------------------------------------------------------------------ */
static ox_u32 since;

int  I_GetTimeMS(void) { return (int)(ox->ms() - since); }
int  I_GetTime(void)
{
	ox_u32 t = ox->ms() - since;

	return (int)(t / 1000 * TICRATE + t % 1000 * TICRATE / 1000);
}
void I_Sleep(int ms)      { (void)ms; }
void I_WaitVBL(int n)     { (void)n; }
void I_InitTimer(void)    { }

/* ------------------------------------------------------------------ *
 * The machine
 * ------------------------------------------------------------------ */
#define ZONE (5 * 1024 * 1024)

byte *I_ZoneBase(int *size)
{
	byte *z = malloc(ZONE);

	if (!z)
		I_Error("There is not enough memory.");
	*size = ZONE;
	return z;
}

static atexit_func_t at_exit[8];
static int exits;

void I_AtExit(atexit_func_t f, boolean on_error)
{
	(void)on_error;
	if (exits < 8)
		at_exit[exits++] = f;
}

/* The end of this event, wherever in the engine that is. The kernel starts
 * the next one from the top. */
void exit(int code)
{
	(void)code;
	for (;;)
		__asm__ volatile("int $0x80" :: "a"(SYS_DONE), "d"(0)
				 : "memory");
}

void I_Quit(void)
{
	gone = 1;
	while (exits)
		at_exit[--exits]();
	ox->close();
	exit(0);
}

void I_Error(char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(trouble, sizeof(trouble), fmt, ap);
	va_end(ap);
	ox->log(trouble);
	begun = 0;
	gone = 1;
	ox->tick_every(0);
	ox->redraw();
	exit(1);
}

void I_Tactile(int a, int b, int c) { (void)a; (void)b; (void)c; }
boolean I_ConsoleStdout(void)       { return false; }
boolean I_GetMemoryValue(unsigned int at, void *v, int size)
{
	(void)at; (void)v; (void)size;
	return false;
}
void I_PrintBanner(char *s)         { puts(s); }
void I_PrintDivider(void)           { }
void I_PrintStartupBanner(char *s)
{
	puts(s);
	puts("Free software under the GNU GPL, version 2. No warranty.");
}

/* ------------------------------------------------------------------ *
 * The game data: it came with the program and is in memory already
 * ------------------------------------------------------------------ */
static wad_file_t *wad_open(char *path)
{
	static wad_file_t f;
	extern wad_file_class_t stdc_wad_file;
	size_t n = strlen(path);

	if (n < 9 || strcasecmp(path + n - 9, "doom1.wad"))
		return NULL;
	f.file_class = &stdc_wad_file;
	f.mapped = doom1_wad;
	f.length = (unsigned)(doom1_wad_end - doom1_wad);
	return &f;
}

static void wad_close(wad_file_t *f) { (void)f; }

static size_t wad_read(wad_file_t *f, unsigned at, void *to, size_t n)
{
	if (at > f->length)
		return 0;
	if (n > f->length - at)
		n = f->length - at;
	memcpy(to, f->mapped + at, n);
	return n;
}

wad_file_class_t stdc_wad_file = { wad_open, wad_close, wad_read };

/* ------------------------------------------------------------------ *
 * Settings: the few that the menus change
 * ------------------------------------------------------------------ */
static struct { const char *name; int *at; } kept[] = {
	{ "mouse_sensitivity", NULL }, { "sfx_volume", NULL },
	{ "music_volume", NULL }, { "show_messages", NULL },
	{ "screenblocks", NULL }, { "detaillevel", NULL },
	{ "usegamma", &usegamma },
};
#define KEPT ((int)(sizeof(kept) / sizeof(kept[0])))
#define SETTINGS "settings"

char *configdir = "";

void M_BindVariable(char *name, void *at)
{
	int i;

	for (i = 0; i < KEPT; i++)
		if (!strcmp(kept[i].name, name))
			kept[i].at = at;
}

void M_SaveDefaults(void)
{
	byte v[KEPT];
	int i;

	for (i = 0; i < KEPT; i++)
		v[i] = kept[i].at ? (byte)*kept[i].at : 0;
	ox->write(SETTINGS, v, KEPT);
}

void M_LoadDefaults(void)
{
	static const byte most[KEPT] = { 9, 15, 15, 1, 11, 1, 4 };
	byte v[KEPT];
	int i;

	if (ox->read(SETTINGS, v, KEPT) != KEPT)
		return;
	for (i = 0; i < KEPT; i++)
		if (kept[i].at && v[i] <= most[i] &&
		    !(i == 4 && v[i] < 3))
			*kept[i].at = v[i];
}

boolean M_SetVariable(char *n, char *v) { (void)n; (void)v; return false; }
int M_GetIntVariable(char *n)           { (void)n; return 0; }
const char *M_GetStrVariable(char *n)   { (void)n; return NULL; }
void M_SetConfigDir(char *d)            { (void)d; }
void M_SetConfigFilenames(char *a, char *b) { (void)a; (void)b; }
char *M_GetSaveGameDir(char *n)         { (void)n; return ""; }

/* ------------------------------------------------------------------ *
 * Being an application
 * ------------------------------------------------------------------ */
boolean net_client_connected, drone;

static void tick(void)
{
	static int last = -1, frames;
	static ox_u32 second;
	int now;

	if (gone)
		return;
	if (!begun) {
		static char *args[] = { "doom", "-iwad", "doom1.wad", NULL };

		myargc = 3;
		myargv = args;
		since = ox->ms();
		snd_init();
		D_DoomMain();
		begun = 1;
		ox->log("playing");
		return;
	}
	now = I_GetTime();
	if (now != last) {
		last = now;
		doomgeneric_Tick();
		frames++;
	}
	snd_more();
	if (ox->ms() - second >= 10000) {
		char b[40];

		ox->format(b, sizeof(b), "%d pictures in 10 s", frames);
		if (second)
			ox->log(b);
		second = ox->ms();
		frames = 0;
	}
}

static void closed(void)
{
	if (begun && !gone)
		M_SaveDefaults();
	ox->log("over");
}

void ox_main(const struct ox_api *api)
{
	static const struct ox_app app = {
		.title = "Doom", .w = 720, .h = 540, .min_w = 320, .min_h = 240,
		.tick_ms = 14, .draw = draw, .tick = tick, .press = press,
		.click = click, .drag = drag, .closed = closed,
	};

	ox = api;
	ox->open(&app);
}
