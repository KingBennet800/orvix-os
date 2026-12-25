/* Orvix OS - the applications' icons
 *
 * They are kept as SVG and drawn by svg.c at the size the display wants, so
 * they are sharp at any scale. That takes a moment, so a picture is kept
 * once it is made: a few sizes of each, until something else needs the slot.
 */
#include "icon.h"
#include "co.h"
#include "picture.h"
#include "vec.h"
#include "store.h"

#define SLOTS 3				/* sizes and shades kept of each */
#define CALENDAR 10

static struct slot {
	u32 *px;
	int  side, how, day;
	u32  used;
} slot[ICONS + STORE_MAX][SLOTS];

static char *text[ICONS + 10];		/* the drawings, then the digits */
static u32 uses;

static int unpack(void)
{
	static int tried;
	char *all;
	u32 n, i, at;

	if (tried)
		return text[0] != NULL;
	tried = 1;
	all = kmalloc(icons_len + 1);
	if (!all)
		return 0;
	if (!gunzip(icons_gz, icons_gz_len, (u8 *)all, icons_len, &n) ||
	    n != icons_len) {
		kfree(all);
		return 0;
	}
	all[n] = 0;
	for (i = at = 0; i < ICONS + 10 && at < n; i++) {
		text[i] = all + at;
		at += strlen(all + at) + 1;
	}
	return 1;
}

static int today(void)
{
	struct rtc_time t;

	rtc_read(&t);
	return t.day < 1 || t.day > 31 ? 1 : t.day;
}

/* The Calendar with the day in it: its drawing has a mark where that goes. */
static char *with_day(const char *s, int day)
{
	int d[2] = { day / 10, day % 10 }, i, first = day < 10;
	int wide = (first ? 0 : icon_digit[d[0]]) + icon_digit[d[1]];
	int at = 5000 - wide / 2;
	u32 cap = strlen(s) + strlen(text[ICONS + d[0]]) +
		  strlen(text[ICONS + d[1]]) + 200, n = 0;
	char *out = kmalloc(cap);

	if (!out)
		return NULL;
	for (; *s && *s != 1; s++)
		out[n++] = *s;
	for (i = first; i < 2; i++) {
		n += (u32)snprintf(out + n, cap - n,
				   "<path fill=\"#26262e\" transform=\""
				   "translate(%d.%02d 80)\" d=\"",
				   at / 100, at % 100);
		strzcpy(out + n, text[ICONS + d[i]], cap - n);
		n += strlen(out + n);
		strzcpy(out + n, "\"/>", cap - n);
		n += 3;
		at += icon_digit[d[i]];
	}
	if (*s)
		s++;
	strzcpy(out + n, s, cap - n);
	return out;
}

struct job { const char *svg; u32 *px; int side, ok; };

static void draw(void *arg)
{
	struct job *j = arg;

	j->ok = svg_draw((const u8 *)j->svg, strlen(j->svg), j->px, j->side,
			 j->side);
}

static void shade(u32 *px, u32 n, int how)
{
	for (; n--; px++) {
		u32 a = *px >> 24, r = *px >> 16 & 255, g = *px >> 8 & 255,
		    b = *px & 255, y = (r * 77 + g * 150 + b * 29) >> 8;

		if (how == ICON_DIM) {	/* most of the way to a flat grey */
			r = (r + 2 * (y / 2 + a / 4)) / 3;
			g = (g + 2 * (y / 2 + a / 4)) / 3;
			b = (b + 2 * (y / 2 + a / 4)) / 3;
		} else {
			r = g = b = y;
		}
		*px = a << 24 | r << 16 | g << 8 | b;
	}
}

/* After Orvix's own come the store's. */
static const char *drawing(int mark)
{
	return mark < ICONS ? text[mark] :
	       mark - ICONS < store_count ? store_apps[mark - ICONS].icon :
	       NULL;
}

static int make(struct slot *s, int mark, int side, int how, int day)
{
	struct job j = { drawing(mark), NULL, side, 0 };
	char *mine = NULL;
	struct co *c;
	u32 before = vec_work;

	kfree(s->px);
	s->px = NULL;
	if (day)
		j.svg = mine = with_day(text[mark], day);
	j.px = kmalloc((u32)(side * side) * 4);
	/* On a stack of its own, so that it does not matter how much of this
	 * one is in use, or whether Preview is half way through a page. */
	c = j.svg && j.px ? co_new(draw, &j) : NULL;
	if (c) {
		while (!co_run(c, 1000))
			;
		co_end(c);
	}
	vec_work = before;		/* it is not work of Preview's */
	kfree(mine);
	if (!j.ok) {
		kfree(j.px);
		return 0;
	}
	if (how != ICON_PLAIN)
		shade(j.px, (u32)(side * side), how);
	s->px = j.px;
	s->side = side;
	s->how = how;
	s->day = day;
	return 1;
}

int icon_draw(int mark, int cx, int cy, int size, int how)
{
	int side = size * fb_scale() / 100, day, i;
	struct slot *s, *old;

	if (mark < 0 || mark >= ICONS + STORE_MAX || side < 4 || !unpack() ||
	    !drawing(mark))
		return 0;
	day = mark == CALENDAR ? today() : 0;
	s = old = slot[mark];
	for (i = 0; i < SLOTS; i++, s++) {
		if (s->px && s->side == side && s->how == how && s->day == day)
			break;
		if (!s->px || (old->px && s->used < old->used))
			old = s;
	}
	if (i == SLOTS) {
		s = old;
		if (!make(s, mark, side, how, day))
			return 0;
	}
	s->used = ++uses;
	fb_image(cx - size / 2, cy - size / 2, size, size, s->px, side, side);
	return 1;
}
