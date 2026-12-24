/* Orvix OS - applications that keep their work
 *
 * Calendar, Sheet, Snake and Tones. What these four have in common is
 * that everything you do in them is written to a file, and the volume
 * puts that file on the disk a moment later -- so the notes, the
 * spreadsheet, the high score and the pattern are all still there after
 * a reboot without anyone having to press save.
 */
#include "gui.h"
#include "files.h"
#include "dec.h"
#include "sound.h"

/* ================================================================== *
 * Calendar
 *
 * Notes are kept in calendar.txt, one per line, as "YYYY-MM-DD text".
 * A plain text file rather than a packed format, so `cat calendar.txt`
 * in the terminal shows exactly what the calendar shows.
 * ================================================================== */
#define CAL_FILE "calendar.txt"
#define CAL_NOTE 60
#define CAL_HEAD 96
#define CAL_FOOT 84
#define CAL_DOT  30			/* the disc behind a day */

struct calendar {
	int  year, month;		/* month is 1-12 */
	int  sel;			/* selected day, 0 for none */
	char edit[CAL_NOTE];
	int  editing;
	char status[56];
};

static const char *const cal_months[] = {
	"January", "February", "March", "April", "May", "June", "July",
	"August", "September", "October", "November", "December"
};
static const char *const cal_days[] = { "Mon", "Tue", "Wed", "Thu",
					"Fri", "Sat", "Sun" };

static int cal_leap(int y)
{
	return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

static int cal_dim(int y, int m)
{
	static const int d[] = { 31, 28, 31, 30, 31, 30,
				 31, 31, 30, 31, 30, 31 };

	if (m == 2 && cal_leap(y))
		return 29;
	return d[m - 1];
}

/* Sakamoto's method, shifted so Monday is column 0. */
static int cal_dow(int y, int m, int d)
{
	static const int t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
	int w;

	if (m < 3)
		y--;
	w = (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
	return (w + 6) % 7;			/* 0 = Monday */
}

static void cal_key_of(char *out, int n, int y, int m, int d)
{
	snprintf(out, n, "%04d-%02d-%02d", y, m, d);
}

/* Copy the note for one day out of the file, if there is one. */
static int cal_note_get(int y, int m, int d, char *out, int n)
{
	struct fs_file *f = fs_find(CAL_FILE);
	char key[12];
	const char *p;

	out[0] = '\0';
	if (!f || !f->size)
		return 0;
	cal_key_of(key, sizeof(key), y, m, d);

	for (p = f->data; *p; ) {
		const char *line = p;
		int i = 0;

		while (*p && *p != '\n')
			p++;
		if (strncmp(line, key, 10) == 0 && line[10] == ' ') {
			line += 11;
			while (line < p && i < n - 1)
				out[i++] = *line++;
			out[i] = '\0';
			return 1;
		}
		if (*p == '\n')
			p++;
	}
	return 0;
}

/* Rewrite the file with one day's note replaced, added or removed. An
 * empty note deletes the line rather than leaving a blank entry. */
static int cal_note_set(int y, int m, int d, const char *note)
{
	struct fs_file *f = fs_find(CAL_FILE);
	char key[12];
	char *out;
	u32 cap, n = 0;

	cal_key_of(key, sizeof(key), y, m, d);
	cap = (f ? f->size : 0) + CAL_NOTE + 32;
	out = kmalloc(cap);
	if (!out)
		return -1;

	if (f && f->size) {
		const char *p = f->data;

		while (*p) {
			const char *line = p;
			u32 len;

			while (*p && *p != '\n')
				p++;
			len = (u32)(p - line);
			if (*p == '\n')
				p++;
			if (!len)
				continue;
			if (strncmp(line, key, 10) == 0)
				continue;	/* the one being replaced */
			if (n + len + 2 >= cap)
				break;
			memcpy(out + n, line, len);
			n += len;
			out[n++] = '\n';
		}
	}

	if (note && note[0]) {
		n += (u32)snprintf(out + n, cap - n, "%s %s\n", key, note);
	}

	if (n)
		fs_write(CAL_FILE, out, n);
	else
		fs_delete(CAL_FILE);
	kfree(out);
	return 0;
}

static int cal_has_note(int y, int m, int d)
{
	char buf[CAL_NOTE];

	return cal_note_get(y, m, d, buf, sizeof(buf));
}

static void cal_select(struct calendar *c, int day)
{
	c->sel = day;
	c->editing = 0;
	cal_note_get(c->year, c->month, day, c->edit, sizeof(c->edit));
	snprintf(c->status, sizeof(c->status),
		 c->edit[0] ? "Enter to edit, Backspace clears"
			    : "type a note for this day");
}

static void cal_shift(struct calendar *c, int dir)
{
	c->month += dir;
	if (c->month > 12) { c->month = 1;  c->year++; }
	if (c->month < 1)  { c->month = 12; c->year--; }
	if (c->sel > cal_dim(c->year, c->month))
		c->sel = cal_dim(c->year, c->month);
	cal_select(c, c->sel);
}

static void cal_today(struct calendar *c)
{
	struct rtc_time t;

	rtc_read(&t);
	c->year  = t.year;
	c->month = t.month;
	cal_select(c, t.day);
}

/* Geometry of the day grid, recomputed every paint so the month fills
 * whatever size the window has been dragged to. */
static void cal_geom(struct window *w, int *ox, int *oy, int *cw, int *chh)
{
	int availw = w->w - 24;
	int availh = w->h - CAL_HEAD - CAL_FOOT;

	*cw = availw / 7;
	*chh = availh / 6;
	if (*cw < 28) *cw = 28;
	if (*chh < 24) *chh = 24;
	*ox = w->x + 12;
	*oy = w->y + CAL_HEAD;
}

static void cal_draw(struct window *w)
{
	struct calendar *c = w->data;
	struct rtc_time now;
	char buf[80];
	int ox, oy, cw, chh;
	int first, dim, d, i;

	rtc_read(&now);
	cal_geom(w, &ox, &oy, &cw, &chh);

	/* ---- month header ---- */
	snprintf(buf, sizeof(buf), "%s", cal_months[c->month - 1]);
	fb_text_f(w->x + 16, w->y + 14, buf, FONT_TITLE, C_TEXT);
	snprintf(buf, sizeof(buf), "%d", c->year);
	fb_text_f(w->x + 23 + fb_text_wf(cal_months[c->month - 1], FONT_TITLE),
		  w->y + 19, buf, FONT_UI, C_TEXT_3);

	ui_arrow(w->x + w->w - 158, w->y + 14, 34, 28, -1);
	ui_arrow(w->x + w->w - 120, w->y + 14, 34, 28, 1);
	ui_button(w->x + w->w - 78, w->y + 14, 66, 28, "Today", 0, 1,
		  BTN_NORMAL);

	/* ---- weekday rule ---- */
	for (i = 0; i < 7; i++)
		ui_text(ox + i * cw + (cw - fb_text_wf(cal_days[i], FONT_UI))
				/ 2, w->y + CAL_HEAD - 34, cal_days[i],
			FONT_UI, C_TEXT_3);
	ui_hairline(ox + 4, w->y + CAL_HEAD - 9, cw * 7 - 8);

	/* ---- the month ---- */
	first = cal_dow(c->year, c->month, 1);
	dim   = cal_dim(c->year, c->month);

	for (d = 1; d <= dim; d++) {
		int idx = first + d - 1;
		int cx  = ox + (idx % 7) * cw;
		int cy  = oy + (idx / 7) * chh;
		int today = (c->year == now.year && c->month == now.month &&
			     d == now.day);
		int mx = cx + cw / 2, my = cy + CAL_DOT / 2;
		u32 ink = idx % 7 > 4 ? C_TEXT_3 : C_TEXT;

		if (cy + chh > w->y + w->h - CAL_FOOT)
			break;

		if (d == c->sel) {
			fb_circle(mx, my, CAL_DOT / 2, C_FILL, 255);
			ink = C_WHITE;
		} else if (today) {
			fb_round_frame_aa(mx - CAL_DOT / 2, my - CAL_DOT / 2,
					  CAL_DOT, CAL_DOT, CAL_DOT / 2,
					  C_ACCENT, 255, 2);
		}

		snprintf(buf, sizeof(buf), "%d", d);
		i = today || d == c->sel ? FONT_UI_BOLD : FONT_UI;
		fb_text_f(mx - fb_text_wf(buf, i) / 2,
			  my - fb_font_line(i) / 2, buf, i, ink);

		/* The start of the note if the cell can carry it, or a dot
		 * to say that there is one. */
		if (cal_has_note(c->year, c->month, d)) {
			char note[CAL_NOTE];

			cal_note_get(c->year, c->month, d, note, sizeof(note));
			if (cw > 70 && chh >= CAL_DOT + UI_LINE)
				ui_text_fit(cx + 6, cy + CAL_DOT + 1, cw - 12,
					    note, FONT_UI, C_ACCENT_T);
			else
				fb_circle(mx + CAL_DOT / 2 + 5, my, 3,
					  C_ACCENT, 255);
		}
	}

	/* ---- the note for the selected day ---- */
	{
		int fy = w->y + w->h - CAL_FOOT + 12;

		fb_fill(w->x, w->y + w->h - CAL_FOOT, w->w, CAL_FOOT, C_HEAD);
		ui_hairline(w->x, w->y + w->h - CAL_FOOT, w->w);

		if (c->sel) {
			snprintf(buf, sizeof(buf), "%s %d",
				 cal_months[c->month - 1], c->sel);
			fb_text_f(w->x + 16, fy, buf, FONT_UI_BOLD, C_TEXT);
		}

		ui_sunken(w->x + 16, fy + 26, w->w - 32, 32);
		fb_clip_set(w->x + 22, fy + 28, w->w - 44, 28);
		fb_text_f(w->x + 27, fy + 32,
			  c->edit[0] || c->editing ? c->edit : "No note", FONT_UI,
			  c->edit[0] ? C_TEXT : C_TEXT_3);
		if (c->editing) {
			int cx = w->x + 28 + fb_text_wf(c->edit, FONT_UI);

			fb_fill(cx, fy + 33, 2, UI_LINE - 2, C_ACCENT);
		}
		fb_clip_reset();

		fb_text_f(w->x + w->w - 16 - fb_text_wf(c->status, FONT_UI),
			  fy, c->status, FONT_UI, C_TEXT_3);
	}
}

static void cal_commit(struct calendar *c)
{
	if (!c->sel)
		return;
	cal_note_set(c->year, c->month, c->sel, c->edit);
	snprintf(c->status, sizeof(c->status), "saved to " CAL_FILE);
}

static void cal_click(struct window *w, int mx, int my, int down, int dbl)
{
	struct calendar *c = w->data;
	int ox, oy, cw, chh, col, row, first, day;

	if (!down)
		return;

	/* Going somewhere else finishes the note, as it does in Sheet. */
	if (c->editing && my < w->h - CAL_FOOT) {
		c->editing = 0;
		cal_commit(c);
	}

	if (ui_hit(mx, my, w->w - 158, 14, 34, 28)) { cal_shift(c, -1); goto out; }
	if (ui_hit(mx, my, w->w - 120, 14, 34, 28)) { cal_shift(c, 1);  goto out; }
	if (ui_hit(mx, my, w->w - 78, 14, 66, 28))  { cal_today(c);     goto out; }

	if (my >= w->h - CAL_FOOT) {		/* the note field */
		c->editing = 1;
		snprintf(c->status, sizeof(c->status), "Enter saves");
		goto out;
	}

	cal_geom(w, &ox, &oy, &cw, &chh);
	col = (mx - 12) / cw;
	row = (my - CAL_HEAD) / chh;
	if (col < 0 || col > 6 || row < 0 || row > 5)
		goto out;

	first = cal_dow(c->year, c->month, 1);
	day = row * 7 + col - first + 1;
	if (day >= 1 && day <= cal_dim(c->year, c->month)) {
		cal_select(c, day);
		if (dbl)
			c->editing = 1;
	}
out:
	gui_damage_body(w);
}

/* Keep a note that was being typed when the window closed. */
static int cal_can_close(struct window *w)
{
	struct calendar *c = w->data;

	if (c->editing) {
		c->editing = 0;
		cal_commit(c);
	}
	return 1;
}

static void cal_key(struct window *w, int key)
{
	struct calendar *c = w->data;
	int len = (int)strlen(c->edit);
	int dim = cal_dim(c->year, c->month);

	switch (key) {
	case '\n':
		if (c->editing) {
			c->editing = 0;
			cal_commit(c);
		} else {
			c->editing = 1;
			snprintf(c->status, sizeof(c->status), "Enter saves");
		}
		break;
	case 27:				/* Escape abandons the edit */
		c->editing = 0;
		cal_select(c, c->sel);
		break;
	case '\b':
		if (len) {
			c->edit[len - 1] = '\0';
			c->editing = 1;
			cal_commit(c);
		}
		break;
	case KEY_LEFT:
		if (c->editing) break;
		if (c->sel > 1) cal_select(c, c->sel - 1); else cal_shift(c, -1);
		break;
	case KEY_RIGHT:
		if (c->editing) break;
		if (c->sel < dim) cal_select(c, c->sel + 1); else cal_shift(c, 1);
		break;
	case KEY_UP:
		if (c->editing) break;
		if (c->sel > 7) cal_select(c, c->sel - 7);
		break;
	case KEY_DOWN:
		if (c->editing) break;
		if (c->sel + 7 <= dim) cal_select(c, c->sel + 7);
		break;
	case KEY_PGUP: cal_shift(c, -1); break;
	case KEY_PGDN: cal_shift(c, 1);  break;
	default:
		if (key >= 0x20 && key < 0x7f && len < CAL_NOTE - 1) {
			c->edit[len] = (char)key;
			c->edit[len + 1] = '\0';
			c->editing = 1;
			/* Written on every keystroke. The volume batches the
			 * disk write, so this costs a memcpy, not a seek. */
			cal_commit(c);
		}
		break;
	}
	gui_damage_body(w);
}

void app_calendar(void)
{
	struct window *w = win_open("Calendar", 170, 110, 560, 460);
	struct calendar *c;

	if (!w)
		return;
	c = kcalloc(1, sizeof(*c));
	if (!c) {
		win_close(w);
		return;
	}
	cal_today(c);

	w->data  = c;
	w->draw  = cal_draw;
	w->can_close = cal_can_close;
	w->click = cal_click;
	w->key   = cal_key;
	w->min_w = 420;
	w->min_h = 340;
	win_focus(w);
}

/* ================================================================== *
 * Sheet - a small spreadsheet
 *
 * Decimal arithmetic (dec.c), so a column of prices adds up to the cent.
 * Formulas start with '=' and understand + - * / ( ), cell references, and
 * SUM, AVG, MIN, MAX and COUNT over a rectangular range.
 * ================================================================== */
#define SH_COLS  8
#define SH_ROWS  24
#define SH_CELL  32			/* characters per cell */
#define SH_FILE  "book1.sheet"		/* there was only one, once */
#define SH_BAR   46
#define SH_HDRH  24
#define SH_ROWW  34			/* row-number gutter */

struct sheet {
	char cell[SH_ROWS][SH_COLS][SH_CELL];
	int  cr, cc;			/* cursor */
	int  top;			/* first visible row */
	int  editing;
	char edit[SH_CELL];
	char status[60];
	int  pressed;			/* a button, from 1 */
	u8   state[SH_ROWS][SH_COLS];	/* of the values below, SH_NEW etc. */
	struct dec val[SH_ROWS][SH_COLS];
	int  fresh;			/* they are all worked out */
	int  deep, late;		/* see sh_work() */
};

#define SH_DEEP 60			/* about 40 KB of stack */

enum { SH_NEW, SH_BUSY, SH_DONE, SH_WRONG };

/* Is all of this cell a number? */
static int sh_number(const char *t, struct dec *v)
{
	int neg;
	const char *q;

	while (*t == ' ')
		t++;
	neg = *t == '-';
	q = dec_parse(t + neg, v);
	if (q == t + neg)
		return 0;
	while (*q == ' ')
		q++;
	if (neg)
		*v = dec_sub(dec_int(0), *v);
	if (*q)
		*v = dec_int(0);		/* 3 apples is words */
	return !*q;
}

static struct dec sh_value(struct sheet *s, int r, int c, int *ok);

/* ---- the expression parser ---- *
 * Recursive descent over one cell's text. `p` walks the string; every
 * level returns a value and leaves p on the first character it did not
 * consume. A reference to an empty cell is zero, and anything that does
 * not parse clears *ok, which the caller shows as #ERR.
 */
struct sh_parse {
	struct sheet *s;
	const char   *p;
	int           ok;
};

static struct dec sh_expr(struct sh_parse *ps);

static void sh_spaces(struct sh_parse *ps)
{
	while (*ps->p == ' ')
		ps->p++;
}

/* A1 style: one letter, then one or two digits. */
static int sh_ref(struct sh_parse *ps, int *r, int *c)
{
	const char *q = ps->p;
	int col, row = 0, digits = 0;

	if (*q >= 'a' && *q <= 'z')
		col = *q - 'a';
	else if (*q >= 'A' && *q <= 'Z')
		col = *q - 'A';
	else
		return 0;
	q++;
	while (*q >= '0' && *q <= '9' && digits < 3) {
		row = row * 10 + (*q - '0');
		q++;
		digits++;
	}
	if (!digits || col >= SH_COLS || row < 1 || row > SH_ROWS)
		return 0;
	*r = row - 1;
	*c = col;
	ps->p = q;
	return 1;
}

/* An error is a value too: it goes through every sum it is in. */
static struct dec sh_bad(struct sh_parse *ps)
{
	ps->ok = 0;
	return dec_int(0);
}

/* SUM(A1:B4), and the others that take a range: inclusive, in either
 * corner order. Returns 0 if this is not one of them. */
static int sh_range(struct sh_parse *ps, struct dec *out)
{
	static const char *const names[] = { "SUM(", "AVG(", "MIN(", "MAX(",
					     "COUNT(" };
	int which, r0, c0, r1, c1, r, c, l = 0, n = 0;
	struct dec v = dec_int(0), one;

	for (which = 0; which < 5; which++) {
		l = (int)strlen(names[which]);
		for (c = 0; c < l; c++) {
			char ch = ps->p[c];

			if (ch >= 'a' && ch <= 'z')
				ch -= 32;
			if (ch != names[which][c])
				break;
		}
		if (c == l)
			break;
	}
	if (which == 5)
		return 0;
	ps->p += l;
	*out = v;
	if (!sh_ref(ps, &r0, &c0) || *ps->p != ':') {
		ps->ok = 0;
		return 1;
	}
	ps->p++;
	if (!sh_ref(ps, &r1, &c1) || *ps->p != ')') {
		ps->ok = 0;
		return 1;
	}
	ps->p++;
	if (r0 > r1) { r = r0; r0 = r1; r1 = r; }
	if (c0 > c1) { c = c0; c0 = c1; c1 = c; }
	for (r = r0; r <= r1; r++) {
		for (c = c0; c <= c1; c++) {
			const char *t = ps->s->cell[r][c];

			/* Words and empty cells are not counted. */
			if (t[0] != '=' && !sh_number(t, &one))
				continue;
			one = sh_value(ps->s, r, c, &ps->ok);
			if (which < 2)
				v = dec_add(v, one);
			else if (!n || (which == 2 && dec_cmp(one, v) < 0) ||
				 (which == 3 && dec_cmp(one, v) > 0))
				v = one;
			n++;
		}
	}
	if (which == 1)
		v = dec_div(v, dec_int(n));
	*out = which == 4 ? dec_int(n) : v;
	return 1;
}

static struct dec sh_atom(struct sh_parse *ps);

static struct dec sh_factor(struct sh_parse *ps)
{
	struct dec v;

	if (ps->s->deep >= SH_DEEP)
		ps->s->late = 1;
	if (ps->s->late)
		return sh_bad(ps);
	ps->s->deep++;
	v = sh_atom(ps);
	ps->s->deep--;
	return v;
}

static struct dec sh_atom(struct sh_parse *ps)
{
	struct dec v;
	const char *q;
	int r, c;

	sh_spaces(ps);
	if (*ps->p == '-') {
		ps->p++;
		return dec_sub(dec_int(0), sh_factor(ps));
	}
	if (*ps->p == '+') {
		ps->p++;
		return sh_factor(ps);
	}
	if (*ps->p == '(') {
		ps->p++;
		v = sh_expr(ps);
		sh_spaces(ps);
		if (*ps->p != ')')
			return sh_bad(ps);
		ps->p++;
		return v;
	}
	q = dec_parse(ps->p, &v);
	if (q != ps->p) {
		ps->p = q;
		return v;
	}
	if (sh_range(ps, &v))
		return v;
	if (sh_ref(ps, &r, &c))
		return sh_value(ps->s, r, c, &ps->ok);
	return sh_bad(ps);
}

static struct dec sh_term(struct sh_parse *ps)
{
	struct dec v = sh_factor(ps);

	for (;;) {
		sh_spaces(ps);
		if (*ps->p == '*') {
			ps->p++;
			v = dec_mul(v, sh_factor(ps));
		} else if (*ps->p == '/') {
			ps->p++;
			v = dec_div(v, sh_factor(ps));
		} else {
			return v;
		}
	}
}

static struct dec sh_expr(struct sh_parse *ps)
{
	struct dec v = sh_term(ps);

	for (;;) {
		sh_spaces(ps);
		if (*ps->p == '+') {
			ps->p++;
			v = dec_add(v, sh_term(ps));
		} else if (*ps->p == '-') {
			ps->p++;
			v = dec_sub(v, sh_term(ps));
		} else {
			return v;
		}
	}
}

/* The value of one cell: a formula is evaluated, a number is itself,
 * and text is zero. `busy` breaks reference cycles, so =A1 in A1 shows
 * #ERR instead of recursing until the stack runs out. */
static struct dec sh_value(struct sheet *s, int r, int c, int *ok)
{
	const char *t;
	struct sh_parse ps;
	struct dec v = dec_int(0);

	if (r < 0 || c < 0 || r >= SH_ROWS || c >= SH_COLS) {
		*ok = 0;
		return v;
	}
	t = s->cell[r][c];
	if (t[0] != '=') {
		sh_number(t, &v);
		return v;
	}
	if (s->state[r][c] == SH_BUSY) {
		*ok = 0;
		return v;
	}
	/* Worked out once for each time the sheet changes. Without that a
	 * column where every cell uses the one above twice takes 2^24. */
	if (s->state[r][c] == SH_NEW) {
		s->state[r][c] = SH_BUSY;
		ps.s  = s;
		ps.p  = t + 1;
		ps.ok = 1;
		v = sh_expr(&ps);
		sh_spaces(&ps);
		if (*ps.p || v.bad)
			ps.ok = 0;		/* trailing rubbish */
		if (s->late) {			/* no answer yet */
			s->state[r][c] = SH_NEW;
			*ok = 0;
			return v;
		}
		s->val[r][c] = v;
		s->state[r][c] = ps.ok ? SH_DONE : SH_WRONG;
	}
	if (s->state[r][c] == SH_WRONG)
		*ok = 0;
	return s->val[r][c];
}

/* Work out every cell. A long chain, each using the one before, would run
 * down the stack, so one that gets too deep is dropped and tried again when
 * more of the chain is known. When a round finds out nothing new, what is
 * left goes in a circle. */
static void sh_work(struct sheet *s)
{
	int r, c, ok, more = 1, was;

	if (s->fresh)
		return;
	memset(s->state, SH_NEW, sizeof(s->state));
	while (more) {
		for (more = r = 0; r < SH_ROWS; r++)
			for (c = 0; c < SH_COLS; c++) {
				was = s->state[r][c];
				s->deep = s->late = 0;
				if (s->cell[r][c][0] == '=' && was == SH_NEW)
					sh_value(s, r, c, &ok);
				more |= was != s->state[r][c];
			}
	}
	for (r = 0; r < SH_ROWS; r++)
		for (c = 0; c < SH_COLS; c++)
			if (s->state[r][c] == SH_NEW)
				s->state[r][c] = SH_WRONG;
	s->deep = s->late = 0;
	s->fresh = 1;
}

/* One sum on its own, for Search and the terminal: there are no cells. */
int sheet_sum(const char *text, struct dec *out)
{
	struct sheet *s = kcalloc(1, sizeof(*s));
	struct sh_parse ps;

	if (!s)
		return 0;
	ps.s = s;
	ps.p = text;
	ps.ok = 1;
	*out = sh_expr(&ps);
	sh_spaces(&ps);
	kfree(s);
	return ps.ok && !*ps.p;
}

/* ---- the file ---- */
static void sh_save(struct window *w)
{
	struct sheet *s = w->data;
	char *out;
	u32 cap = SH_ROWS * SH_COLS * (SH_CELL + 6) + 64;
	u32 n = 0;
	int r, c;

	s->fresh = 0;
	out = kmalloc(cap);
	if (!out)
		return;
	n += (u32)snprintf(out + n, cap - n,
			   "# Orvix Sheet - one cell per line\n");
	for (r = 0; r < SH_ROWS; r++) {
		for (c = 0; c < SH_COLS; c++) {
			if (!s->cell[r][c][0])
				continue;
			n += (u32)snprintf(out + n, cap - n, "%c%d=%s\n",
					   'A' + c, r + 1, s->cell[r][c]);
		}
	}
	r = fs_write(w->path, out, n);
	kfree(out);
	strcpy(s->status, r < 0 ? "Not saved: no room" : "Saved");
}

static void sh_load(struct sheet *s, const char *path)
{
	struct fs_file *f = fs_find(path);
	const char *p;
	int loaded = 0;

	if (!f || !f->size)
		return;

	for (p = f->data; *p; ) {
		int c, r = 0, i = 0;

		while (*p == ' ')
			p++;
		if (*p == '#') {
			while (*p && *p != '\n')
				p++;
			if (*p)
				p++;
			continue;
		}
		c = (*p >= 'A' && *p <= 'Z') ? *p - 'A'
		  : (*p >= 'a' && *p <= 'z') ? *p - 'a' : -1;
		p++;
		while (*p >= '0' && *p <= '9')
			r = r * 10 + (*p++ - '0');
		if (*p != '=' || c < 0 || c >= SH_COLS ||
		    r < 1 || r > SH_ROWS) {
			while (*p && *p != '\n')
				p++;
			if (*p)
				p++;
			continue;
		}
		p++;
		while (*p && *p != '\n' && i < SH_CELL - 1)
			s->cell[r - 1][c][i++] = *p++;
		s->cell[r - 1][c][i] = '\0';
		while (*p && *p != '\n')
			p++;
		if (*p)
			p++;
		loaded++;
	}
	snprintf(s->status, sizeof(s->status), "%d cell%s", loaded,
		 loaded == 1 ? "" : "s");
}

/* ---- drawing ---- */
static int sh_colw(struct window *w)
{
	int cw = (w->w - SH_ROWW - 8) / SH_COLS;

	return cw < 56 ? 56 : cw;
}

enum { SH_NEWB, SH_OPEN, SH_AS, SH_BTNS };
static const char *const sh_btn[SH_BTNS] = { "New", "Open", "Save as" };

static int sh_btn_w(int b) { return fb_text_wf(sh_btn[b], FONT_UI) + 20; }

static int sh_btn_x(struct window *w, int b)
{
	int x = w->w - 12 + 6;

	for (; b < SH_BTNS; b++)
		x -= sh_btn_w(b) + 6;
	return x;
}

static int sh_btn_at(struct window *w, int x, int y)
{
	int b;

	for (b = 0; b < SH_BTNS; b++)
		if (ui_hit(x, y, sh_btn_x(w, b), 8, sh_btn_w(b), 30))
			return b + 1;
	return 0;
}

static int sh_rowh(void) { return UI_LINE + 7; }

static int sh_visible(struct window *w)
{
	int n = (w->h - SH_BAR - SH_HDRH - 6) / sh_rowh();

	return n < 1 ? 1 : n;
}

static void sh_draw(struct window *w)
{
	struct sheet *s = w->data;
	int cw = sh_colw(w), rh = sh_rowh();
	int vis = sh_visible(w);
	int gx = w->x + SH_ROWW, gy = w->y + SH_BAR + SH_HDRH;
	char buf[80];
	int r, c;

	sh_work(s);

	/* ---- formula bar ---- */
	fb_fill(w->x, w->y, w->w, SH_BAR, C_HEAD);
	ui_hairline(w->x, w->y + SH_BAR - 1, w->w);
	snprintf(buf, sizeof(buf), "%c%d", 'A' + s->cc, s->cr + 1);
	fb_text_f(w->x + 14, w->y + 13, buf, FONT_UI_BOLD, C_TEXT);

	{
		/* The field takes whatever the status line leaves, so the
		 * two never print over each other however long the status
		 * happens to be. */
		const char *shown = s->editing ? s->edit : s->cell[s->cr][s->cc];
		int sw = fb_text_wf(s->status, FONT_UI);
		int fw = sh_btn_x(w, 0) - 70 - sw - 24;

		if (fw < 120)
			fw = 120;

		ui_sunken(w->x + 56, w->y + 9, fw, 28);
		fb_clip_set(w->x + 60, w->y + 11, fw - 8, 24);
		if (s->editing) {
			int fit = (fw - 20) / fb_char_wf('0', FONT_MONO);
			int l = (int)strlen(shown);

			if (l > fit)		/* the end is being typed */
				shown += l - fit;
		}
		fb_text_f(w->x + 62, w->y + 13, shown, FONT_MONO, C_TEXT);
		if (s->editing)
			fb_fill(w->x + 64 + fb_text_wf(shown, FONT_MONO),
				w->y + 13, 2, UI_LINE - 2, C_ACCENT);
		fb_clip_reset();

		fb_text_f(w->x + sh_btn_x(w, 0) - 12 - sw, w->y + 13,
			  s->status, FONT_UI, C_TEXT_3);
		for (c = 0; c < SH_BTNS; c++)
			ui_button(w->x + sh_btn_x(w, c), w->y + 8, sh_btn_w(c),
				  30, sh_btn[c], s->pressed == c + 1, 1,
				  BTN_NORMAL);
	}

	/* ---- column and row headers ---- */
	fb_fill(w->x, w->y + SH_BAR, w->w, SH_HDRH, C_FIELD);
	for (c = 0; c < SH_COLS; c++) {
		int x = gx + c * cw;

		if (x + cw > w->x + w->w)
			break;
		buf[0] = (char)('A' + c);
		buf[1] = '\0';
		fb_text_f(x + cw / 2 - 4, w->y + SH_BAR + 3, buf,
			  c == s->cc ? FONT_UI_BOLD : FONT_UI,
			  c == s->cc ? C_ACCENT_T : C_TEXT_2);
		fb_vline(x, w->y + SH_BAR, SH_HDRH, C_SEP);
	}

	for (r = 0; r < vis && s->top + r < SH_ROWS; r++) {
		int y = gy + r * rh;
		int row = s->top + r;

		snprintf(buf, sizeof(buf), "%d", row + 1);
		fb_fill(w->x, y, SH_ROWW, rh, C_FIELD);
		fb_text_f(w->x + SH_ROWW - 8 - fb_text_wf(buf, FONT_UI), y + 3,
			  buf, row == s->cr ? FONT_UI_BOLD : FONT_UI,
			  row == s->cr ? C_ACCENT_T : C_TEXT_2);
		ui_hairline(w->x, y, w->w);
	}

	/* ---- cells ---- */
	for (r = 0; r < vis && s->top + r < SH_ROWS; r++) {
		int row = s->top + r;
		int y = gy + r * rh;

		for (c = 0; c < SH_COLS; c++) {
			int x = gx + c * cw;
			const char *t = s->cell[row][c];
			int sel = (row == s->cr && c == s->cc);

			if (x + cw > w->x + w->w)
				break;
			fb_vline(x, y, rh, C_SEP);

			if (sel)
				fb_round_frame_aa(x + 1, y + 1, cw - 2, rh - 2,
						  2, C_ACCENT, 255, 2);

			if (!t[0])
				continue;

			fb_clip_set(x + 4, y + 1, cw - 8, rh - 2);
			if (t[0] == '=') {
				int ok = 1;
				struct dec v = sh_value(s, row, c, &ok);

				if (ok)
					dec_fit(v, buf, (cw - 10) /
						fb_char_wf('0', FONT_MONO));
				else
					strcpy(buf, "#ERR");
				/* Numbers right-align, like every other
				 * spreadsheet, so columns of figures line
				 * up on their units. */
				fb_text_f(x + cw - 6 -
					  fb_text_wf(buf, FONT_MONO), y + 3,
					  buf, FONT_MONO,
					  ok ? C_TEXT : C_WARN);
			} else if ((t[0] >= '0' && t[0] <= '9') ||
				   (t[0] == '-' && t[1])) {
				fb_text_f(x + cw - 6 -
					  fb_text_wf(t, FONT_MONO), y + 3, t,
					  FONT_MONO, C_TEXT);
			} else {
				fb_text_f(x + 5, y + 3, t, FONT_MONO, C_TEXT);
			}
			fb_clip_reset();
		}
	}

	if (SH_ROWS > vis)
		ui_scrollbar(w->x + w->w - 13, gy, vis * rh, s->top, SH_ROWS,
			     vis);
}

static void sh_scroll_to_cursor(struct window *w, struct sheet *s)
{
	int vis = sh_visible(w);

	if (s->cr < s->top)
		s->top = s->cr;
	if (s->cr >= s->top + vis)
		s->top = s->cr - vis + 1;
	if (s->top < 0)
		s->top = 0;
}

static void sh_commit(struct window *w, struct sheet *s)
{
	if (!s->editing)
		return;
	strncpy(s->cell[s->cr][s->cc], s->edit, SH_CELL - 1);
	s->cell[s->cr][s->cc][SH_CELL - 1] = '\0';
	s->editing = 0;
	s->edit[0] = '\0';
	sh_save(w);
}

/* A cell half typed is still something typed. */
static int sh_can_close(struct window *w)
{
	sh_commit(w, w->data);
	return 1;
}

static void sh_saved_as(struct window *w, const char *path)
{
	struct window *o = win_with(APP_SHEET, path);

	if (o && o != w)
		win_close(o);
	win_holds(w, path);
	sh_save(w);
}

static void sh_opened(struct window *w, const char *path)
{
	(void)w;
	app_sheet(path);
}

static void sh_do(struct window *w, int b)
{
	char p[FS_NAME_MAX];

	sh_commit(w, w->data);
	if (b == SH_NEWB) {
		file_new_name("Documents", "book", ".sheet", p);
		app_sheet(p);
	} else if (b == SH_OPEN) {
		file_open(w, fs_parent(w->path, p), MARK(I_SHEET), sh_opened);
	} else {
		file_save_as(w, w->path, ".sheet", sh_saved_as);
	}
}

static void sh_click(struct window *w, int mx, int my, int down, int dbl)
{
	struct sheet *s = w->data;
	int cw = sh_colw(w), rh = sh_rowh();
	int r, c;

	if (!down) {
		c = s->pressed;
		s->pressed = 0;
		gui_damage_body(w);
		if (c && sh_btn_at(w, mx, my) == c)
			sh_do(w, c - 1);
		return;
	}
	s->pressed = sh_btn_at(w, mx, my);
	gui_damage_body(w);
	if (my < SH_BAR + SH_HDRH)
		return;

	c = (mx - SH_ROWW) / cw;
	r = s->top + (my - SH_BAR - SH_HDRH) / rh;
	if (c < 0 || c >= SH_COLS || r < 0 || r >= SH_ROWS)
		return;

	sh_commit(w, s);
	s->cr = r;
	s->cc = c;
	if (dbl) {				/* edit in place */
		s->editing = 1;
		strzcpy(s->edit, s->cell[r][c], sizeof(s->edit));
		snprintf(s->status, sizeof(s->status), "Enter saves");
	}
	gui_damage_body(w);
}

/* A tab starts the next column and a line end the next row, which is how
 * other spreadsheets hand theirs over. */
static void sh_paste(struct window *w)
{
	struct sheet *s = w->data;
	int n, r = s->cr, c = s->cc, i = 0;
	const char *p = clip_get(&n), *end = p + n;

	if (!n)
		return;
	if (s->editing) {
		i = (int)strlen(s->edit);
		for (; p < end && *p != '\n' && i < SH_CELL - 1; p++)
			if (*p >= ' ' && *p < 0x7f)
				s->edit[i++] = *p;
		s->edit[i] = '\0';
		return;
	}
	for (; p <= end; p++) {
		int stop = p == end || *p == '\n' || *p == '\t';

		if (r < SH_ROWS && c < SH_COLS) {
			/* A last line end is not one more empty cell. */
			if (stop && (i || p < end))
				s->cell[r][c][i] = '\0';
			else if (!stop && i < SH_CELL - 1 && *p >= ' ' &&
				 *p < 0x7f)
				s->cell[r][c][i++] = *p;
		}
		if (!stop)
			continue;
		i = 0;
		c = p < end && *p == '\t' ? c + 1 : s->cc;
		r += p < end && *p == '\n';
	}
	sh_save(w);
}

static void sh_key(struct window *w, int key)
{
	struct sheet *s = w->data;
	int len;

	switch (key) {
	case 3:						/* Ctrl-C, Ctrl-X */
	case 24:
		if (s->editing || !s->cell[s->cr][s->cc][0])
			break;
		clip_set(s->cell[s->cr][s->cc],
			 (int)strlen(s->cell[s->cr][s->cc]));
		if (key == 24) {
			s->cell[s->cr][s->cc][0] = '\0';
			sh_save(w);
		}
		snprintf(s->status, sizeof(s->status), "%s",
			 key == 24 ? "Cut" : "Copied");
		break;
	case 22:					/* Ctrl-V */
		sh_paste(w);
		break;
	case '\n':
		if (s->editing) {
			sh_commit(w, s);
			if (s->cr < SH_ROWS - 1)
				s->cr++;
		} else {
			s->editing = 1;
			strzcpy(s->edit, s->cell[s->cr][s->cc], sizeof(s->edit));
			snprintf(s->status, sizeof(s->status), "Enter saves");
		}
		break;
	case 27:
		s->editing = 0;
		s->edit[0] = '\0';
		break;
	case '\b':
		if (s->editing) {
			len = (int)strlen(s->edit);
			if (len)
				s->edit[len - 1] = '\0';
		} else {
			/* Clearing a cell is a change like any other, so it
			 * is written straight out too. */
			s->cell[s->cr][s->cc][0] = '\0';
			sh_save(w);
		}
		break;
	case KEY_DELETE:
		s->cell[s->cr][s->cc][0] = '\0';
		s->editing = 0;
		sh_save(w);
		break;
	case KEY_UP:    if (!s->editing && s->cr > 0) s->cr--; break;
	case KEY_DOWN:  if (!s->editing && s->cr < SH_ROWS - 1) s->cr++; break;
	case KEY_LEFT:  if (!s->editing && s->cc > 0) s->cc--; break;
	case KEY_RIGHT: if (!s->editing && s->cc < SH_COLS - 1) s->cc++; break;
	case '\t':
		sh_commit(w, s);
		if (s->cc < SH_COLS - 1)
			s->cc++;
		break;
	case KEY_HOME:  s->cc = 0; break;
	case KEY_END:   s->cc = SH_COLS - 1; break;
	case KEY_PGUP:  s->cr -= sh_visible(w); if (s->cr < 0) s->cr = 0; break;
	case KEY_PGDN:
		s->cr += sh_visible(w);
		if (s->cr >= SH_ROWS)
			s->cr = SH_ROWS - 1;
		break;
	default:
		if (key >= 0x20 && key < 0x7f) {
			if (!s->editing) {	/* typing replaces the cell */
				s->editing = 1;
				s->edit[0] = '\0';
			}
			len = (int)strlen(s->edit);
			if (len < SH_CELL - 1) {
				s->edit[len] = (char)key;
				s->edit[len + 1] = '\0';
			}
			snprintf(s->status, sizeof(s->status), "Enter saves");
		}
		break;
	}
	sh_scroll_to_cursor(w, s);
	gui_damage_body(w);
}

static void sh_wheel(struct window *w, int notches)
{
	struct sheet *s = w->data;
	int vis = sh_visible(w);

	s->top -= notches * cfg(S_WHEEL);
	if (s->top > SH_ROWS - vis)
		s->top = SH_ROWS - vis;
	if (s->top < 0)
		s->top = 0;
	gui_damage_body(w);
}

/* `path` may be NULL for the one that was in use last. */
void app_sheet(const char *path)
{
	struct window *w;
	struct sheet *s;
	char p[FS_NAME_MAX] = "Documents/" SH_FILE;
	int i;
	u32 last = 0;

	if (kept_app("Sheet"))
		return;
	for (i = 0; !path && i < fs_count(); i++) {
		struct fs_file *f = fs_at(i);
		int l = (int)strlen(f->name);

		if (!f->dir && l > 6 && f->stamp >= last &&
		    !strcasecmp(f->name + l - 6, ".sheet") &&
		    !fs_in_trash(f->name)) {
			last = f->stamp;
			strcpy(p, f->name);
		}
	}
	if (path)
		strzcpy(p, path, sizeof(p));
	/* One window on each: two would save over what the other one did. */
	w = win_with(APP_SHEET, p);
	if (w) {
		win_focus(w);
		return;
	}
	w = win_open("", 160, 100, 680, 466);
	if (!w)
		return;
	win_holds(w, p);
	s = kcalloc(1, sizeof(*s));
	if (!s) {
		win_close(w);
		return;
	}
	snprintf(s->status, sizeof(s->status), "=A1+B2, =SUM(A1:A9)");
	sh_load(s, p);

	w->data  = s;
	w->draw  = sh_draw;
	w->app   = APP_SHEET;
	w->can_close = sh_can_close;
	w->click = sh_click;
	w->key   = sh_key;
	w->wheel = sh_wheel;
	w->min_w = 540;
	w->min_h = 260;
	win_focus(w);
}

/* ================================================================== *
 * Snake
 *
 * The one place a tick callback really earns its keep: the window
 * manager advances the game every so many milliseconds and repaints,
 * so the desktop stays responsive and the game does not busy-wait.
 * ================================================================== */
#define SN_MAX   900
#define SN_FILE  "snake.score"
#define SN_BAR   40

struct snake {
	s16 x[SN_MAX], y[SN_MAX];
	int len;
	int dir;			/* 0 right, 1 down, 2 left, 3 up */
	int pending;
	int cols, rows, cell;
	int fx, fy;
	int score, best;
	int dead, paused;
	u32 seed;
};

static u32 sn_rnd(struct snake *s)
{
	s->seed = s->seed * 1103515245u + 12345u;
	return (s->seed >> 16) & 0x7fff;
}

static void sn_geom(struct window *w, struct snake *s)
{
	int availw = w->w - 16, availh = w->h - SN_BAR - 16;

	s->cell = 16;
	s->cols = availw / s->cell;
	s->rows = availh / s->cell;
	if (s->cols > 54) s->cols = 54;
	if (s->rows > 34) s->rows = 34;
	if (s->cols < 10) s->cols = 10;
	if (s->rows < 8)  s->rows = 8;
}

static int sn_on_snake(struct snake *s, int x, int y)
{
	int i;

	for (i = 0; i < s->len; i++)
		if (s->x[i] == x && s->y[i] == y)
			return 1;
	return 0;
}

static void sn_place_food(struct snake *s)
{
	int tries = 0;

	do {
		s->fx = (int)(sn_rnd(s) % (u32)s->cols);
		s->fy = (int)(sn_rnd(s) % (u32)s->rows);
	} while (sn_on_snake(s, s->fx, s->fy) && ++tries < 400);
}

static void sn_read_best(struct snake *s)
{
	struct fs_file *f = fs_find(SN_FILE);

	s->best = f && f->size ? atoi(f->data) : 0;
}

static void sn_write_best(struct snake *s)
{
	char buf[32];
	int n = snprintf(buf, sizeof(buf), "%d\n", s->best);

	fs_write(SN_FILE, buf, (u32)n);
}

static void sn_reset(struct window *w, struct snake *s)
{
	int i;

	sn_geom(w, s);
	s->len = 4;
	for (i = 0; i < s->len; i++) {
		s->x[i] = (s16)(s->cols / 2 - i);
		s->y[i] = (s16)(s->rows / 2);
	}
	s->dir = 0;
	s->pending = 0;
	s->score = 0;
	s->dead = 0;
	s->paused = 0;
	if (!s->seed)
		s->seed = (u32)timer_ticks() | 1;
	sn_place_food(s);
}

static void sn_step(struct window *w)
{
	struct snake *s = w->data;
	int nx, ny, i;

	if (s->dead || s->paused)
		return;

	sn_geom(w, s);
	if (s->pending)
		s->dir = s->pending - 1;
	s->pending = 0;

	nx = s->x[0] + (s->dir == 0) - (s->dir == 2);
	ny = s->y[0] + (s->dir == 1) - (s->dir == 3);

	/* Walls are solid: wrapping makes the game easier than it should
	 * be and removes the only thing you have to plan around. */
	if (nx < 0 || ny < 0 || nx >= s->cols || ny >= s->rows ||
	    sn_on_snake(s, nx, ny)) {
		s->dead = 1;
		if (s->score > s->best) {
			s->best = s->score;
			sn_write_best(s);
		}
		beep(180, 120);
		gui_damage_body(w);
		return;
	}

	for (i = s->len; i > 0; i--) {
		s->x[i] = s->x[i - 1];
		s->y[i] = s->y[i - 1];
	}
	s->x[0] = (s16)nx;
	s->y[0] = (s16)ny;

	if (nx == s->fx && ny == s->fy) {
		if (s->len < SN_MAX - 1)
			s->len++;
		s->score += 10;
		sn_place_food(s);
		beep(1180, 14);
		/* Speed up as it gets longer, with a floor so it stays
		 * playable rather than becoming a reflex test. */
		w->tick_ms = 130 - (u32)(s->score / 10) * 3;
		if (w->tick_ms < 55)
			w->tick_ms = 55;
	}
	gui_damage_body(w);
}

static void sn_draw(struct window *w)
{
	struct snake *s = w->data;
	char buf[64];
	int bx, by, i;

	sn_geom(w, s);
	bx = w->x + (w->w - s->cols * s->cell) / 2;
	by = w->y + SN_BAR + (w->h - SN_BAR - s->rows * s->cell) / 2;

	/* ---- score strip ---- */
	fb_fill(w->x, w->y, w->w, SN_BAR, C_HEAD);
	ui_hairline(w->x, w->y + SN_BAR - 1, w->w);
	snprintf(buf, sizeof(buf), "Score %d", s->score);
	fb_text_f(w->x + 14, w->y + 11, buf, FONT_UI_BOLD, C_TEXT);
	snprintf(buf, sizeof(buf), "Best %d", s->best);
	fb_text_f(w->x + 120, w->y + 11, buf, FONT_UI, C_TEXT_2);
	snprintf(buf, sizeof(buf), "%dx%d", s->cols, s->rows);
	fb_text_f(w->x + w->w - 14 - fb_text_wf(buf, FONT_UI), w->y + 11, buf,
		  FONT_UI, C_TEXT_3);

	ui_sunken(bx - 2, by - 2, s->cols * s->cell + 4,
		  s->rows * s->cell + 4);

	/* ---- the board ---- */
	fb_round_rect_aa(bx + s->fx * s->cell + 3, by + s->fy * s->cell + 3,
			 s->cell - 6, s->cell - 6, (s->cell - 6) / 2,
			 C_ACCENT, 255);

	for (i = s->len - 1; i >= 0; i--) {
		int px = bx + s->x[i] * s->cell;
		int py = by + s->y[i] * s->cell;
		u32 ink = i ? C_TEXT_2 : C_TEXT;

		fb_round_rect_aa(px + 1, py + 1, s->cell - 2, s->cell - 2,
				 i ? 2 : 3, ink, i ? 200 : 255);
	}

	/* ---- overlays ---- */
	if (s->dead || s->paused) {
		const char *t = s->dead ? "Game over" : "Paused";
		const char *h = s->dead ? "Enter plays again"
					: "Space resumes";
		int bw = 230, bh = 86;
		int ox = w->x + (w->w - bw) / 2;
		int oy = w->y + SN_BAR + (w->h - SN_BAR - bh) / 2;

		fb_fill_alpha(w->x, w->y + SN_BAR, w->w, w->h - SN_BAR,
			      C_WIN, 180);
		ui_card(ox, oy, bw, bh);
		fb_text_f(ox + (bw - fb_text_wf(t, FONT_TITLE)) / 2, oy + 14,
			  t, FONT_TITLE, C_TEXT);
		fb_text_f(ox + (bw - fb_text_wf(h, FONT_UI)) / 2, oy + 52, h,
			  FONT_UI, C_TEXT_3);
	}
}

static void sn_key(struct window *w, int key)
{
	struct snake *s = w->data;
	int want = -1;

	switch (key) {
	case KEY_RIGHT: case 'd': case 'D': want = 0; break;
	case KEY_DOWN:  case 's': case 'S': want = 1; break;
	case KEY_LEFT:  case 'a': case 'A': want = 2; break;
	case KEY_UP:    case 'w': case 'W': want = 3; break;
	case ' ':
		if (!s->dead)
			s->paused = !s->paused;
		break;
	case '\n':
		if (s->dead) {
			sn_reset(w, s);
			w->tick_ms = 130;
		}
		break;
	default:
		break;
	}

	/* A reversal would run straight into the second segment, so it is
	 * ignored rather than being an instant loss. */
	if (want >= 0 && ((want + 2) % 4) != s->dir) {
		s->pending = want + 1;
		s->paused = 0;
	}
	gui_damage_body(w);
}

static void sn_click(struct window *w, int mx, int my, int down, int dbl)
{
	struct snake *s = w->data;

	if (down && s->dead) {
		sn_reset(w, s);
		w->tick_ms = 130;
		gui_damage_body(w);
	}
}

void app_snake(void)
{
	struct window *w;
	struct snake *s;

	if (kept_app("Snake"))
		return;
	w = win_open("Snake", 220, 130, 520, 440);
	if (!w)
		return;
	s = kcalloc(1, sizeof(*s));
	if (!s) {
		win_close(w);
		return;
	}
	sn_read_best(s);
	sn_reset(w, s);

	w->data    = s;
	w->draw    = sn_draw;
	w->key     = sn_key;
	w->click   = sn_click;
	w->tick    = sn_step;
	w->tick_ms = 130;
	w->min_w   = 300;
	w->min_h   = 240;
	win_focus(w);
}

/* ================================================================== *
 * Tones - a step sequencer
 *
 * Eight pitches by sixteen steps. With a sound card a column with several
 * marks is a chord. The speaker can only hold one note at a time, so
 * without one the lowest of them is played.
 * ================================================================== */
#define TN_ROWS  8
#define TN_STEPS 16
#define TN_FILE  "tones.seq"
#define TN_BAR   46
#define TN_FOOT  30

struct tones {
	u8  grid[TN_ROWS][TN_STEPS];
	int playing;
	int step;
	int tempo;			/* beats per minute */
	char status[48];
};

/* A major scale from middle C up an octave, in Hz. */
static const u16 tn_hz[TN_ROWS] = {
	523, 494, 440, 392, 349, 330, 294, 262
};
static const char *const tn_name[TN_ROWS] = {
	"C5", "B4", "A4", "G4", "F4", "E4", "D4", "C4"
};

static void tn_save(struct tones *t)
{
	char out[TN_ROWS * (TN_STEPS + 2) + 96];
	int r, c, n = 0;

	n += snprintf(out + n, sizeof(out) - n, "# tempo %d\n", t->tempo);
	for (r = 0; r < TN_ROWS; r++) {
		for (c = 0; c < TN_STEPS; c++)
			out[n++] = t->grid[r][c] ? 'x' : '.';
		out[n++] = '\n';
	}
	fs_write(TN_FILE, out, (u32)n);
	strncpy(t->status, "saved to " TN_FILE, sizeof(t->status) - 1);
}

static void tn_load(struct tones *t)
{
	struct fs_file *f = fs_find(TN_FILE);
	const char *p;
	int r = 0;

	if (!f || !f->size)
		return;
	for (p = f->data; *p && r < TN_ROWS; ) {
		int c = 0;

		if (*p == '#') {
			if (strncmp(p, "# tempo ", 8) == 0) {
				int v = atoi(p + 8);

				if (v >= 40 && v <= 300)
					t->tempo = v;
			}
			while (*p && *p != '\n')
				p++;
			if (*p)
				p++;
			continue;
		}
		while (*p && *p != '\n') {
			if (c < TN_STEPS)
				t->grid[r][c] = (*p == 'x' || *p == 'X');
			c++;
			p++;
		}
		if (*p)
			p++;
		r++;
	}
	strncpy(t->status, "loaded " TN_FILE, sizeof(t->status) - 1);
}

static u32 tn_interval(struct tones *t)
{
	/* Four steps to the beat: 60000 ms / bpm / 4. */
	u32 ms = 15000u / (u32)(t->tempo ? t->tempo : 120);

	return ms < 40 ? 40 : ms;
}

static void tn_voice(struct tones *t)
{
	int r;

	if (sound_ready()) {			/* all of them at once */
		for (r = 0; r < TN_ROWS; r++)
			if (t->grid[r][t->step])
				sound_note(tn_hz[r], 0, 420, 34, 0);
		return;
	}
	for (r = TN_ROWS - 1; r >= 0; r--) {	/* lowest pitch wins */
		if (t->grid[r][t->step]) {
			beep_on(tn_hz[r]);
			return;
		}
	}
	beep_off();
}

static void tn_tick(struct window *w)
{
	struct tones *t = w->data;

	if (!t->playing) {
		beep_off();
		return;
	}
	t->step = (t->step + 1) % TN_STEPS;
	tn_voice(t);
	gui_damage_body(w);
}

static void tn_geom(struct window *w, int *cw, int *rh, int *ox, int *oy)
{
	*ox = w->x + 46;
	*oy = w->y + TN_BAR + 8;
	*cw = (w->w - 58) / TN_STEPS;
	*rh = (w->h - TN_BAR - TN_FOOT - 16) / TN_ROWS;
	if (*cw < 14) *cw = 14;
	if (*rh < 14) *rh = 14;
}

static void tn_draw(struct window *w)
{
	struct tones *t = w->data;
	char buf[48];
	int cw, rh, ox, oy, r, c;

	tn_geom(w, &cw, &rh, &ox, &oy);

	/* ---- transport ---- */
	fb_fill(w->x, w->y, w->w, TN_BAR, C_HEAD);
	ui_hairline(w->x, w->y + TN_BAR - 1, w->w);
	ui_button(w->x + 12, w->y + 9, 70, 28,
		  t->playing ? "Stop" : "Play", 0, 1,
		  t->playing ? BTN_PRIMARY : BTN_NORMAL);
	ui_button(w->x + 90, w->y + 9, 64, 28, "Clear", 0, 1, BTN_NORMAL);
	ui_button(w->x + 162, w->y + 9, 30, 28, "-", 0, 1, BTN_NORMAL);
	snprintf(buf, sizeof(buf), "%d bpm", t->tempo);
	fb_text_f(w->x + 198, w->y + 9 + (28 - UI_LINE) / 2, buf, FONT_UI,
		  C_TEXT_2);
	ui_button(w->x + 262, w->y + 9, 30, 28, "+", 0, 1, BTN_NORMAL);

	fb_text_f(w->x + w->w - 14 - fb_text_wf(t->status, FONT_UI),
		  w->y + 9 + (28 - UI_LINE) / 2, t->status, FONT_UI,
		  C_TEXT_3);

	/* ---- the grid ---- */
	for (r = 0; r < TN_ROWS; r++) {
		int y = oy + r * rh;

		fb_text_f(w->x + 12, y + (rh - UI_LINE) / 2, tn_name[r],
			  FONT_UI, C_TEXT_3);

		for (c = 0; c < TN_STEPS; c++) {
			int x = ox + c * cw;
			int on = t->grid[r][c];
			int beat = (c % 4) == 0;
			int now = t->playing && c == t->step;

			fb_round_rect_aa(x + 1, y + 1, cw - 3, rh - 3, 3,
					 on ? C_ACCENT
					    : (now ? C_CHIP
						   : (beat ? C_FIELD
							   : C_WIN)), 255);
			if (!on)
				fb_round_frame_aa(x + 1, y + 1, cw - 3, rh - 3,
						  3, C_SEP, 255, 1);
			if (now)
				fb_round_frame_aa(x + 1, y + 1, cw - 3, rh - 3,
						  3, C_ACCENT, 255, 2);
		}
	}

	/* ---- step ruler ---- */
	for (c = 0; c < TN_STEPS; c += 4) {
		snprintf(buf, sizeof(buf), "%d", c / 4 + 1);
		fb_text_f(ox + c * cw + 3, oy + TN_ROWS * rh + 4, buf,
			  FONT_UI, C_TEXT_3);
	}
	if (!beep_sounding() && t->playing)
		fb_text_f(ox + 3, oy + TN_ROWS * rh + 4, "", FONT_UI, C_TEXT_3);
}

static void tn_click(struct window *w, int mx, int my, int down, int dbl)
{
	struct tones *t = w->data;
	int cw, rh, ox, oy, r, c;

	if (!down)
		return;

	if (my < TN_BAR) {
		if (ui_hit(mx, my, 12, 9, 70, 28)) {
			t->playing = !t->playing;
			if (t->playing) {
				t->step = 0;
				w->tick_ms = tn_interval(t);
				tn_voice(t);
			} else {
				beep_off();
			}
		} else if (ui_hit(mx, my, 90, 9, 64, 28)) {
			memset(t->grid, 0, sizeof(t->grid));
			tn_save(t);
		} else if (ui_hit(mx, my, 162, 9, 30, 28)) {
			if (t->tempo > 50)
				t->tempo -= 10;
			w->tick_ms = tn_interval(t);
			tn_save(t);
		} else if (ui_hit(mx, my, 262, 9, 30, 28)) {
			if (t->tempo < 280)
				t->tempo += 10;
			w->tick_ms = tn_interval(t);
			tn_save(t);
		}
		gui_damage_body(w);
		return;
	}

	tn_geom(w, &cw, &rh, &ox, &oy);
	c = (mx - (ox - w->x)) / cw;
	r = (my - (oy - w->y)) / rh;
	if (r >= 0 && r < TN_ROWS && c >= 0 && c < TN_STEPS) {
		t->grid[r][c] = !t->grid[r][c];
		if (t->grid[r][c] && !t->playing)
			beep(tn_hz[r], sound_ready() ? 420 : 70);	/* audition the note */
		tn_save(t);
	}
	gui_damage_body(w);
}

static void tn_key(struct window *w, int key)
{
	struct tones *t = w->data;

	if (key == ' ') {
		t->playing = !t->playing;
		if (t->playing) {
			t->step = 0;
			w->tick_ms = tn_interval(t);
			tn_voice(t);
		} else {
			beep_off();
		}
		gui_damage_body(w);
	}
}

/* The speaker is a global: leaving it on after the window shuts would
 * leave the machine humming with nothing on screen to explain it. */
static void tn_closed(struct window *w)
{
	struct tones *t = w->data;

	t->playing = 0;
	beep_off();
}

void app_tones(void)
{
	struct window *w;
	struct tones *t;

	if (kept_app("Tones"))
		return;
	w = win_open("Tones", 240, 150, 560, 380);
	if (!w)
		return;
	t = kcalloc(1, sizeof(*t));
	if (!t) {
		win_close(w);
		return;
	}
	t->tempo = 120;
	strncpy(t->status, "click the grid", sizeof(t->status) - 1);
	tn_load(t);

	w->data    = t;
	w->draw    = tn_draw;
	w->click   = tn_click;
	w->key     = tn_key;
	w->closed  = tn_closed;
	w->tick    = tn_tick;
	w->tick_ms = 125;
	w->min_w   = 420;
	w->min_h   = 260;
	win_focus(w);
}
