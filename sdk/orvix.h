/* Orvix OS - what an application in the App Store can use
 *
 * This is all of it: one header, no library to install. An application is
 * some C files, linked by tools/mkpkg.py, and starts at
 *
 *     void ox_main(const struct ox_api *ox);
 *
 * which fills in a struct ox_app and calls ox->open() with it. After that
 * everything is a callback. There is one window, and it closes when the
 * user closes it or the application calls ox->close().
 *
 * Coordinates are layout pixels from the top left of the window's inside.
 * The kernel scales them, so 1 is the same size on every display and the
 * text is always sharp. Colours are 0xRRGGBB, but prefer ox->color(),
 * which follows the theme the user picked.
 *
 * It runs by itself, in ring 3. The only memory it can reach is its own,
 * and it cannot change its own code. Its files are in a folder of its own,
 * and it cannot see any others. There is no way for it to use the network.
 * If it does something it may not, or crashes, it is closed and nothing
 * else notices; if it hangs, the desktop goes on without it.
 *
 * There is no floating point, no 64-bit division and 32 KB of stack, so
 * big arrays have to be static or from ox->alloc(). An application can be
 * 8 MB, and so can what it allocates.
 */
#ifndef ORVIX_SDK_H
#define ORVIX_SDK_H

typedef unsigned char  ox_u8;
typedef unsigned short ox_u16;
typedef unsigned int   ox_u32;

#define OX_API 3

/* Keys. Everything else is ASCII; Ctrl-A to Ctrl-Z are 1 to 26. */
#define OX_UP     0x100
#define OX_DOWN   0x101
#define OX_LEFT   0x102
#define OX_RIGHT  0x103
#define OX_HOME   0x104
#define OX_END    0x105
#define OX_DELETE 0x106
#define OX_PGUP   0x107
#define OX_PGDN   0x108
/* These only come to press(). */
#define OX_INSERT 0x109
#define OX_SHIFT  0x110
#define OX_CTRL   0x111
#define OX_ALT    0x112
#define OX_F(n)   (0x120 + (n))		/* 1 to 12 */

enum { OX_FONT, OX_FONT_BOLD, OX_FONT_TITLE, OX_FONT_MONO,
       OX_FONT_DIGITS };		/* big, and only 0-9 : . - */

enum { OX_WINDOW,			/* what is already behind you */
       OX_TEXT, OX_TEXT_2, OX_TEXT_3,	/* quieter each time */
       OX_LINE, OX_FIELD, OX_CHIP,
       OX_ACCENT,			/* for shapes */
       OX_ACCENT_TEXT,			/* for words */
       OX_FILL };			/* behind white words */

enum { OX_BTN_NORMAL, OX_BTN_PRIMARY, OX_BTN_QUIET };

struct ox_time { ox_u8 sec, min, hour, day, month; ox_u16 year; };

struct ox_app {
	const char *title;
	int w, h;			/* asked for; the user can change it */
	int min_w, min_h;
	int tick_ms;			/* how often to call tick(), or 0 */
	/* Any of these can be left out. */
	void (*draw)(void);
	void (*key)(int key);
	void (*click)(int x, int y, int down, int twice);
	void (*drag)(int x, int y);	/* moved with the button down */
	void (*wheel)(int notches);	/* up is positive */
	void (*tick)(void);
	void (*closed)(void);
	/* Every key as it goes down and as it comes up, for a game. What is
	 * printed on the key, so a small letter also with Shift held. An
	 * application with this one does not get key(). Key 0: everything
	 * was let go of, because another window is in front now. */
	void (*press)(int key, int down);
};

struct ox_api {
	ox_u32 version;			/* OX_API or later */

	/* the window */
	int  (*open)(const struct ox_app *app);		/* 0: no room */
	void (*close)(void);
	void (*size)(int *w, int *h);
	void (*redraw)(void);		/* call draw() again soon */
	void (*tick_every)(int ms);	/* 0 stops it */

	/* drawing, inside draw() only */
	void (*fill)(int x, int y, int w, int h, ox_u32 color);
	void (*round)(int x, int y, int w, int h, int r, ox_u32 color,
		      int alpha);			/* alpha 0-255 */
	void (*frame)(int x, int y, int w, int h, int r, ox_u32 color,
		      int thick);
	void (*line)(int x0, int y0, int x1, int y1, int thick,
		     ox_u32 color);
	void (*circle)(int x, int y, int r, ox_u32 color);
	void (*text)(int x, int y, const char *s, int font, ox_u32 color);
	int  (*text_w)(const char *s, int font);
	int  (*text_h)(int font);
	void (*button)(int x, int y, int w, int h, const char *label,
		       int style, int enabled);
	/* sw x sh pixels, 0xRRGGBB, stretched to w x h */
	void (*image)(int x, int y, int w, int h, const ox_u32 *px, int sw,
		      int sh);
	ox_u32 (*color)(int which);

	/* its own files, in Apps/<title>: names up to 31 letters, no
	 * folders, 2 MB altogether */
	int  (*read)(const char *name, void *buf, int size);	/* or -1 */
	int  (*write)(const char *name, const void *buf, int n); /* or -1 */
	int  (*remove)(const char *name);

	/* the rest */
	void *(*alloc)(int n);		/* zeroed; `memory` in package.txt */
	void (*free)(void *p);
	ox_u32 (*ms)(void);		/* since the machine started */
	void (*clock)(struct ox_time *t);
	ox_u32 (*random)(void);
	void (*beep)(int hz, int ms);
	void (*log)(const char *s);	/* the serial port */
	/* A word in the corner of the screen, under your title. One in ten
	 * seconds at most. */
	void (*notice)(const char *s);
	/* %d %u %x %c %s %%, with a width, 0 and - */
	int  (*format)(char *out, int size, const char *fmt, ...);

	/* since API 3 */
	/* Inside draw(): sw x sh pixels that are numbers of one of 256
	 * colors, stretched to w x h exactly. A quarter of the work of
	 * image(). */
	void (*screen)(int x, int y, int w, int h, const ox_u8 *px,
		       const ox_u32 *colors, int sw, int sh);
	/* Sound of one's own: 16 bits, left and right in turn. It is played
	 * after what was handed over before; the answer is how many frames
	 * are waiting now, or -1 when there is nothing to play it on. What
	 * goes beyond OX_SOUND_MAX waiting is dropped. */
	int  (*sound)(const short *pcm, int frames, int rate);
};
#define OX_SOUND_MAX 8191

void ox_main(const struct ox_api *ox);

/* lib.c, linked in if you use them */
void *memset(void *d, int c, unsigned n);
void *memcpy(void *d, const void *s, unsigned n);
void *memmove(void *d, const void *s, unsigned n);
int   memcmp(const void *a, const void *b, unsigned n);
unsigned strlen(const char *s);
int   strcmp(const char *a, const char *b);

#endif
