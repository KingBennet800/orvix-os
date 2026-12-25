/* What most of the store's applications have in common, so that each of them
 * is only about what it does. One that includes this gets kit.c as well, and
 * says who it is with APP(...) in place of an ox_main().
 *
 * The idea that saves the most: a button has a number, and that number is the
 * key that does the same. Drawing one is what makes it work, and act() hears
 * the key and the click alike. Numbers from ID up are for what has no key.
 */
#ifndef ORVIX_KIT_H
#define ORVIX_KIT_H

#include "orvix.h"

typedef long long i64;
typedef unsigned long long u64;
typedef ox_u32 u32;
typedef ox_u8 u8;

extern const struct ox_api *ox;
extern int W, H;			/* the window, in draw() and act() */
extern int mx, my;			/* where the mouse last did something */
extern char kb[256];			/* what say() and its like write in */

struct kit_app {
	const char *title;
	int w, h, min_w, min_h, tick;	/* tick: how often, in ms */
	int hold;			/* 1: held() works, act() still does */
	void (*start)(void), (*draw)(void);
	void (*act)(int what);		/* a key, a button, a zone */
	void (*every)(void);
	void (*down)(int x, int y), (*move)(int x, int y), (*up)(int x, int y);
	void (*wheel)(int notches), (*closed)(void);
};
extern const struct kit_app kit;
#define APP(...) const struct kit_app kit = { __VA_ARGS__ }

#define ID 0x1000
#define LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define RGB(r, g, b) ((u32)(r) << 16 | (u32)(g) << 8 | (u32)(b))

/* The colors of Orvix, whatever its theme is. */
#define C_BACK   ox->color(OX_WINDOW)
#define C_TEXT   ox->color(OX_TEXT)
#define C_TEXT2  ox->color(OX_TEXT_2)
#define C_TEXT3  ox->color(OX_TEXT_3)
#define C_LINE   ox->color(OX_LINE)
#define C_FIELD  ox->color(OX_FIELD)
#define C_CHIP   ox->color(OX_CHIP)
#define C_ACC    ox->color(OX_ACCENT)
#define C_ACCT   ox->color(OX_ACCENT_TEXT)
#define C_FILL   ox->color(OX_FILL)
#define F_TEXT   OX_FONT
#define F_BOLD   OX_FONT_BOLD
#define F_TITLE  OX_FONT_TITLE
#define F_MONO   OX_FONT_MONO
#define F_DIGITS OX_FONT_DIGITS

/* ---- drawing ---- */
#define box(x, y, w, h, c)        ox->fill(x, y, w, h, c)
#define rbox(x, y, w, h, r, c)    ox->round(x, y, w, h, r, c, 255)
#define abox(x, y, w, h, r, c, a) ox->round(x, y, w, h, r, c, a)
#define ring(x, y, w, h, r, c, t) ox->frame(x, y, w, h, r, c, t)
#define line(a, b, c, d, t, k)    ox->line(a, b, c, d, t, k)
#define disc(x, y, r, c)          ox->circle(x, y, r, c)
#define redraw()                  ox->redraw()
/* say(x, y, font, color, "%d", ...): from x on, around x, up to x. */
#define say(x, y, f, c, ...)  (ox->format(kb, sizeof(kb), __VA_ARGS__), \
			       ox->text(x, y, kb, f, c))
#define mid(x, y, f, c, ...)  (ox->format(kb, sizeof(kb), __VA_ARGS__), \
			       ox->text((x) - ox->text_w(kb, f) / 2, y, kb, f, c))
#define rsay(x, y, f, c, ...) (ox->format(kb, sizeof(kb), __VA_ARGS__), \
			       ox->text((x) - ox->text_w(kb, f), y, kb, f, c))
int  para(int x, int y, int w, const char *s, int font, u32 c); /* its height */
void tri(int x0, int y0, int x1, int y1, int x2, int y2, u32 c);
void poly(const int *xy, int n, u32 c);	/* n corners */
u32  mix(u32 a, u32 b, int t);		/* t of 256 on the way to b */
u32  hsv(int h, int s, int v);		/* 0-359, 0-255, 0-255 */
u32  ink_on(u32 back);			/* black or white, to read on it */

/* ---- things to press ---- */
void zone(int id, int x, int y, int w, int h);
void btn(int id, int x, int y, int w, int h, const char *label, int style);
/* One as wide as its word. Where the next one goes. */
int  chip(int id, int x, int y, const char *label, int on);
/* A board of cols x rows between two heights, as big as it fits, and what is
 * pressed is id + row * cols + col; id 0 is only for the measures. */
extern int GX, GY, GS;
void grid(int id, int cols, int rows, int top, int bottom);
#define CX(c) (GX + (c) * GS)
#define CY(r) (GY + (r) * GS)
/* For games: a stage of w x h, stretched over the window as far as it goes,
 * and in the middle. Within it, PX(), PY() and PS() are a place across, a
 * place down and a length; UX() and UY() the way back. */
extern int KX, KY, KS;
void stage(int w, int h, u32 back);
#define PX(x) (KX + (x) * KS / 256)
#define PY(y) (KY + (y) * KS / 256)
#define PS(v) (((v) * KS + 128) / 256)
#define UX(x) (((x) - KX) * 256 / KS)
#define UY(y) (((y) - KY) * 256 / KS)
/* Over all of it: how it ended, and a button for the key 'n'. */
void ended(const char *title, const char *sub);
/* A line to type on. edit() says whether the key was one for it. */
int  edit(char *s, int room, int key);
void field(int id, int x, int y, int w, const char *s, const char *empty,
	   int on);

/* Copies, and adds to the end of, as much as there is room for. */
void strlcpy(char *to, const char *from, int room);
void strlcat(char *to, const char *from, int room);

/* ---- cards and dice ---- */
/* 0-51: thirteen of spades, hearts, clubs, diamonds. -1 is the back of one,
 * -2 an empty place. */
void card(int x, int y, int w, int h, int c);
void suit(int x, int y, int size, int s, u32 c);	/* x, y: its middle */
void shuffle(u8 *a, int n);
void deck(u8 *a, int n);		/* 0 to n - 1, and shuffled */
void die(int x, int y, int size, int n, int on);

/* ---- numbers ---- */
int  rnd(int n);			/* 0 to n - 1 */
int  absi(int v);
int  clamp(int v, int lo, int hi);
int  sgn(int v);
#define TURN 1024
int  sn(int a);				/* 1024 to a turn; +-16384 */
int  cs(int a);
int  angle(int y, int x);		/* 0 to 1023 */
u32  root(u32 v);
int  held(int key);			/* with .hold = 1 */

/* Numbers with a point: 24 bits of 64 are behind it. There is nothing else,
 * because an application may not use the FPU. */
typedef i64 fx;
#define FX(n) ((fx)(n) * (1 << 24))
#define FX_PI 52707179LL
#define FX_E  45605201LL
#define FX_BAD ((fx)1 << 62)		/* no number: what 1 / 0 is */
fx   fmul(fx a, fx b);
fx   fdiv(fx a, fx b);
fx   froot(fx a);
fx   fsin(fx a);
fx   fcos(fx a);
fx   fatan(fx a);
fx   fln(fx a);
fx   fexp(fx a);
fx   fpow(fx a, fx b);
fx   fread(const char *s, const char **end);
char *fstr(fx v, int places);		/* one of eight buffers */
char *money(i64 cents);			/* 1,234.50, likewise */

/* ---- days ---- */
int  day_no(int y, int m, int d);	/* since 1 March of the year 0 */
void day_of(int n, int *y, int *m, int *d);
int  weekday(int n);			/* 0 is Monday */
int  month_len(int y, int m);
int  today(void);
extern const char *const month_name[13], *const day_name[7];

/* ---- keeping things ---- */
int  load(const char *name, void *to, int size);	/* 1: it was there */
void save(const char *name, const void *from, int size);
/* The most there has been, for games: tells it, and keeps it. */
int  best(int score);

/* ---- sound ----
 * Voices that are mixed. sing() goes in every(), at 20 ms or less. */
enum { SINE, TRIANGLE, SQUARE, SAW, PLUCK, NOISE, KICK, SNARE, HAT };
void play(int note, int kind, int loud, int ms);  /* 69 is A, 440 Hz */
void play_hz(int hz, int kind, int loud, int ms);
void hush(void);
void sing(void);
int  singing(void);

#endif
