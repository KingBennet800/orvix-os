/* Orvix OS - Preview: pictures, drawings and PDFs, all in one window.
 *
 * What is open is a row of sheets, one under the other: a picture is one
 * sheet and a PDF is as many as it has pages. Only those near what can be
 * seen are kept as pixels, at just the size they are shown at.
 *
 * Decoding and drawing go on in a job with its own stack (co.c) a few
 * milliseconds at a time, so the desktop never waits for them. While there
 * is a job, only the job touches the PDF: it may have been left half way
 * through reading something. */
#include "gui.h"
#include "co.h"
#include "pdf.h"
#include "picture.h"
#include "files.h"

#define BAR     48
#define NOTE    30
#define EDGE    18			/* round the sheets, and between them */
#define GAP     14
#define SLICE   12			/* ms of a job at a time */
#define LONG    (1 << 30)		/* no end to it, near enough */
#define SIDE    16000			/* fb_image() takes no more */

#define TILE_W  148
#define TILE_H  142
#define THUMB_W 124
#define THUMB_H 92
#define NEAR    6			/* rows out of view that stay pixels */

enum { V_HOME, V_OPENING, V_PIC, V_DRAWING, V_FILM, V_PDF, V_SAD };
enum { FIT_FREE, FIT_WIDTH, FIT_ALL };
enum { T_HOME, T_PREV, T_NEXT, T_OUT, T_ZOOM, T_IN, T_FIT, T_TURN, T_EDIT,
       TOOLS };

struct sheet {
	int  w, h;			/* at 100%, before turning; 0: not
					 * measured yet */
	u32 *px;
	int  pw, ph;			/* how big those are, turned */
	u32  key;			/* what they were drawn for */
	int  miss;
};

/* What a job is given and gives back. */
struct job {
	int  what;			/* J_* */
	struct co *co;
	int  sheet;
	u32 *px;
	int  pw, ph, turn;
	u32  key;
	int  ok, miss, alpha;
	u32  shown;			/* when it was last put on screen */
	u8  *data;			/* J_THUMB: its own copy */
	u32  n;
};
enum { J_OPEN = 1, J_SHEET, J_THUMB };

struct thumb {
	char name[FS_NAME_MAX];
	u32  sum;
	u32 *px;
	int  w, h, alpha;
	int  state;			/* 0 to do, 1 there is one, 2 no */
};

struct preview {
	int  view;
	char name[FS_NAME_MAX];
	int  loose;			/* not a file on the volume */
	u8  *data;
	u32  n, sum;
	const char *kind;
	const char *sad, *sad2;		/* V_SAD */
	u32  since;			/* V_OPENING */

	struct pdf *pdf;
	struct sheet *sheet;
	int  sheets, cur;
	int  w, h;			/* a sheet that is not measured */
	int  alpha;
	u32 *full;			/* V_PIC, V_FILM: the picture itself */
	int  fw, fh;			/* and its size, not turned */
	u32 *spun;			/* V_FILM: a frame, turned */
	struct gif_film film;
	u32  next_frame;

	int  fit, zoom;			/* in thousandths */
	int  turn;			/* quarters, clockwise */
	int  sx, sy;
	u32  held;			/* bytes of pixels in sheets */
	u32  room;			/* and how many there may be */
	struct job job;

	int  page_typed;		/* going to a page by its number */
	int  drag;			/* 1 the paper, 2 the bar */
	int  dx, dy, dsx, dsy;
	int  hot, down;			/* tool under the pointer, and held */
	char note[72];

	struct thumb *thumb;
	int  thumbs, sel, top;
	u32  seen;			/* vol_changes() at the last look */
};

static struct preview *V;
static struct window *VW;

static void view_file(const char *name);

/* ------------------------------------------------------------------ *
 * Sizes
 * ------------------------------------------------------------------ */
static int phys(int v) { return (int)((u32)v * (u32)fb_scale() / 100); }

static int is_open(void)
{
	return V->view >= V_PIC && V->view <= V_PDF;
}

static int noted(void)
{
	return is_open() && (V->note[0] || V->sheet[V->cur].miss);
}

static void view_box(int *w, int *h)
{
	*w = VW->w;
	*h = VW->h - BAR - (noted() ? NOTE : 0);
	if (*h < 1)
		*h = 1;
}

/* A sheet's size on the screen. */
static void sheet_box(int i, int *w, int *h)
{
	const struct sheet *s = &V->sheet[i];
	int a = s->w ? s->w : V->w, b = s->w ? s->h : V->h;

	if (V->turn & 1) {
		int t = a;

		a = b;
		b = t;
	}
	*w = (int)(((u64)a * (u32)V->zoom + 500) / 1000);
	*h = (int)(((u64)b * (u32)V->zoom + 500) / 1000);
	if (*w < 1) *w = 1;
	if (*h < 1) *h = 1;
}

static int sheet_top(int i)
{
	int k, w, h, y = EDGE;

	for (k = 0; k < i; k++) {
		sheet_box(k, &w, &h);
		if (y < LONG)
			y += h + GAP;
	}
	return y;
}

static void paper(int *w, int *h)
{
	int i, a, b;

	*w = 0;
	*h = EDGE * 2 - GAP;
	for (i = 0; i < V->sheets; i++) {
		sheet_box(i, &a, &b);
		if (a > *w)
			*w = a;
		if (*h < LONG)
			*h += b + GAP;
	}
	*w += EDGE * 2;
}

/* What the zoom has to be for it to fit, if it is meant to. */
static void refit(void)
{
	int a = V->sheet[0].w ? V->sheet[0].w : V->w;
	int b = V->sheet[0].w ? V->sheet[0].h : V->h;
	int vw, vh, z, y, top = V->view == V_DRAWING ? 8000 :
			      V->view == V_PDF ? 1600 : 1000;

	if (V->fit == FIT_FREE)
		return;
	view_box(&vw, &vh);
	if (V->turn & 1) {
		z = a;
		a = b;
		b = z;
	}
	z = (vw - EDGE * 2) * 1000 / (a ? a : 1);
	if (V->fit == FIT_ALL) {
		y = (vh - EDGE * 2) * 1000 / (b ? b : 1);
		if (y < z)
			z = y;
	}
	if (z > top) z = top;
	if (z < 20) z = 20;
	V->zoom = z;
}

/* Which page is the one being read. */
static void find_cur(void)
{
	int i, w, h, vw, vh, y = EDGE - V->sy;

	view_box(&vw, &vh);
	for (i = 0; i < V->sheets - 1; i++) {
		sheet_box(i, &w, &h);
		y += h + GAP;
		if (y > vh / 2)
			break;
	}
	V->cur = i;
}

static void keep_in(void)
{
	int w, h, vw, vh;

	view_box(&vw, &vh);
	paper(&w, &h);
	if (V->sx > w - vw) V->sx = w - vw;
	if (V->sy > h - vh) V->sy = h - vh;
	if (V->sx < 0) V->sx = 0;
	if (V->sy < 0) V->sy = 0;
	find_cur();
}

/* ------------------------------------------------------------------ *
 * Jobs
 * ------------------------------------------------------------------ */
static u32 sum_of(const char *d, u32 n)
{
	u32 h = 2166136261u ^ n, i, step = 1 + n / 65536;

	for (i = 0; i < n; i += step)
		h = (h ^ (u8)d[i]) * 16777619u;
	return h;
}

/* As it is after `turn` quarters clockwise. */
static void spin(const u32 *s, int w, int h, int turn, u32 *d)
{
	int x, y;

	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++, s++)
			switch (turn) {
			case 1:  d[x * h + h - 1 - y] = *s; break;
			case 2:  d[(h - 1 - y) * w + w - 1 - x] = *s; break;
			case 3:  d[(w - 1 - x) * h + y] = *s; break;
			default: d[y * w + x] = *s; break;
			}
}

/* Every pixel of the result is the mean of the ones it covers. */
static int shrink(const u32 *s, int sw, int sh, u32 *d, int dw, int dh)
{
	int x, y, i, k;

	for (y = 0; y < dh; y++) {
		int y0 = (int)((u32)y * (u32)sh / (u32)dh);
		int y1 = (int)(((u32)y + 1) * (u32)sh / (u32)dh);

		if (y1 <= y0)
			y1 = y0 + 1;
		if (work_beat())
			return 0;
		for (x = 0; x < dw; x++) {
			int x0 = (int)((u32)x * (u32)sw / (u32)dw);
			int x1 = (int)(((u32)x + 1) * (u32)sw / (u32)dw);
			u32 a = 0, r = 0, g = 0, b = 0, n, half;

			if (x1 <= x0)
				x1 = x0 + 1;
			/* 16 across and down is as good as all of them. */
			int dx = 1 + (x1 - x0) / 17, dy = 1 + (y1 - y0) / 17;

			for (n = 0, i = y0; i < y1; i += dy)
				for (k = x0; k < x1; k += dx, n++) {
					u32 c = s[(u32)i * (u32)sw + (u32)k];

					a += c >> 24;
					r += c >> 16 & 255;
					g += c >> 8 & 255;
					b += c & 255;
				}
			half = n / 2;
			*d++ = (a + half) / n << 24 | (r + half) / n << 16 |
			       (g + half) / n << 8 | (b + half) / n;
		}
	}
	return 1;
}

/* The most a picture of w by h may be, for no more than `max` pixels. */
static void at_most(int *w, int *h, u32 max)
{
	int a = *w, b = *h, k;

	for (k = 64; k > 1; k--) {
		a = (int)(((u64)*w * (u32)k) / 64);
		b = (int)(((u64)*h * (u32)k) / 64);
		if (a < 1) a = 1;
		if (b < 1) b = 1;
		if (a <= SIDE && b <= SIDE && (u64)a * (u32)b <= max)
			break;
	}
	*w = a;
	*h = b;
}

static u32 bytes(int w, int h) { return (u32)w * (u32)h * 4; }

static void do_open(struct job *j)
{
	int why, w, h;

	if (is_pdf(V->data, V->n)) {
		V->pdf = pdf_open(V->data, V->n, &why);
		if (V->pdf) {
			pdf_page_size(V->pdf, 0, &w, &h);
			V->w = w * 4 / 3;
			V->h = h * 4 / 3;
			V->sheets = pdf_pages(V->pdf);
			j->ok = V_PDF;
			return;
		}
		V->sad = why == PDF_LOCKED ? "This PDF needs a password." :
			 why == PDF_NOROOM ? "There is not enough memory for "
					     "this PDF." :
			 "This PDF is damaged.";
		V->sad2 = why == PDF_LOCKED ? "Preview can only open the ones "
					      "that anybody may read." :
			  why == PDF_NOROOM ? "Closing other windows may help."
			  : "There is not enough of it left to find the "
			    "pages.";
		return;
	}
	if (!pic_size(V->data, V->n, &w, &h)) {
		V->sad = "Preview cannot open this kind of file.";
		V->sad2 = "It knows PDF, PNG, JPEG, GIF, WebP, SVG, TIFF, BMP, "
			  "ICO, TGA, QOI and PNM.";
		return;
	}
	V->w = V->fw = w;
	V->h = V->fh = h;
	V->sheets = 1;
	if (is_svg(V->data, V->n)) {
		V->alpha = 1;
		j->ok = V_DRAWING;
		return;
	}
	at_most(&V->fw, &V->fh, V->room / 4);
	if (gif_open(&V->film, V->data, V->n)) {
		if (V->film.w == V->fw && V->film.h == V->fh) {
			V->full = big_alloc(bytes(V->fw, V->fh));
			if (V->full) {
				memset(V->full, 0, bytes(V->fw, V->fh));
				V->alpha = 1;
				j->ok = V_FILM;
				return;
			}
		}
		gif_close(&V->film);
		memset(&V->film, 0, sizeof(V->film));
	}
	V->full = big_alloc(bytes(V->fw, V->fh));
	if (!V->full) {
		V->sad = "There is not enough memory for this picture.";
		V->sad2 = "Closing other windows may help.";
		return;
	}
	if (!pic_decode(V->data, V->n, V->full, V->fw, V->fh, &V->alpha)) {
		V->sad = "This picture is damaged.";
		V->sad2 = "There is nothing in it that can still be shown.";
		return;
	}
	j->ok = V_PIC;
}

static void do_sheet(struct job *j)
{
	int w = j->turn & 1 ? j->ph : j->pw, h = j->turn & 1 ? j->pw : j->ph;
	u32 *px = j->px;
	struct vcanvas cv;

	if (j->turn) {
		px = big_alloc(bytes(w, h));
		if (!px)
			return;
	}
	switch (V->view) {
	case V_PDF:
		if (pdf_full(V->pdf) > 60) {
			struct pdf *p = V->pdf;
			int why;

			/* It has read a lot. Only the one page now. */
			work_whole++;
			pdf_close(p);
			V->pdf = pdf_open(V->data, V->n, &why);
			work_whole--;
			if (!V->pdf)
				break;
		}
		memset(&cv, 0, sizeof(cv));
		cv.px = px;
		cv.w = w;
		cv.h = h;
		j->ok = pdf_draw(V->pdf, j->sheet, &cv, &j->miss);
		break;
	case V_DRAWING:
		j->ok = svg_draw(V->data, V->n, px, w, h);
		break;
	case V_PIC:
		j->ok = shrink(V->full, V->fw, V->fh, px, w, h);
		break;
	}
	if (j->turn) {
		if (j->ok)
			spin(px, w, h, j->turn, j->px);
		big_free(px, bytes(w, h));
	}
}

static void do_thumb(struct job *j)
{
	struct vcanvas cv;
	int why;

	if (is_pdf(j->data, j->n)) {
		struct pdf *p = pdf_open(j->data, j->n, &why);
		int w, h, maxw = phys(THUMB_W), maxh = phys(THUMB_H);

		if (!p)
			return;
		pdf_page_size(p, 0, &w, &h);
		if (w < 1) w = 1;
		if (h < 1) h = 1;
		j->pw = maxw;
		j->ph = maxw * h / w;
		if (j->ph > maxh) {
			j->ph = maxh;
			j->pw = maxh * w / h;
		}
		if (j->pw < 1) j->pw = 1;
		if (j->ph < 1) j->ph = 1;
		memset(&cv, 0, sizeof(cv));
		cv.px = j->px;
		cv.w = j->pw;
		cv.h = j->ph;
		j->ok = pdf_draw(p, 0, &cv, &j->miss);
		pdf_close(p);
		return;
	}
	j->ok = pic_decode(j->data, j->n, j->px, j->pw, j->ph, &j->alpha);
}

static void job_main(void *arg)
{
	struct job *j = arg;

	if (j->what == J_OPEN)
		do_open(j);
	else if (j->what == J_SHEET)
		do_sheet(j);
	else
		do_thumb(j);
}

static u32 thumb_bytes(void) { return bytes(phys(THUMB_W), phys(THUMB_H)); }

static int start(void)
{
	V->job.shown = timer_ms();
	V->job.co = co_new(job_main, &V->job);
	if (V->job.co) {
		VW->tick_ms = 1;
		return 1;
	}
	V->job.what = 0;
	return 0;
}

/* Whatever it was doing is not wanted. */
static void job_drop(void)
{
	struct job *j = &V->job;

	if (!j->co)
		return;
	co_end(j->co);
	if (j->what == J_SHEET && j->px) {
		big_free(j->px, bytes(j->pw, j->ph));
		V->held -= bytes(j->pw, j->ph);
	} else if (j->what == J_THUMB) {
		big_free(j->px, thumb_bytes());
		big_free(j->data, j->n);
	}
	memset(j, 0, sizeof(*j));
}

/* ------------------------------------------------------------------ *
 * Opening and closing
 * ------------------------------------------------------------------ */
static void sheet_drop(struct sheet *s)
{
	if (s->px) {
		big_free(s->px, bytes(s->pw, s->ph));
		V->held -= bytes(s->pw, s->ph);
	}
	s->px = NULL;
}

static void let_go(void)
{
	int i;

	job_drop();
	for (i = 0; V->sheet && i < V->sheets; i++)
		sheet_drop(&V->sheet[i]);
	if (V->sheet)
		big_free(V->sheet, (u32)V->sheets * sizeof(*V->sheet));
	if (V->film.src)
		gif_close(&V->film);
	if (V->spun)
		big_free(V->spun, bytes(V->fw, V->fh));
	if (V->full)
		big_free(V->full, bytes(V->fw, V->fh));
	if (V->pdf)
		pdf_close(V->pdf);
	if (V->data)
		big_free(V->data, V->n);
	V->sheet = NULL;
	V->spun = V->full = NULL;
	V->pdf = NULL;
	V->data = NULL;
	memset(&V->film, 0, sizeof(V->film));
	V->sheets = V->cur = V->sx = V->sy = V->turn = V->alpha = 0;
	V->page_typed = V->drag = 0;
	V->note[0] = '\0';
	V->loose = 0;
	V->sad = V->sad2 = NULL;
	V->view = V_HOME;
}

static void thumbs_drop(void)
{
	int i;

	for (i = 0; i < V->thumbs; i++)
		if (V->thumb[i].px)
			big_free(V->thumb[i].px, thumb_bytes());
	V->thumbs = 0;
	kfree(V->thumb);
	V->thumb = NULL;
}

static void open_bytes(const char *name, const void *d, u32 n)
{
	u32 kb;

	let_go();
	files_forget(VW);
	strzcpy(V->name, name, sizeof(V->name));
	V->n = n;
	V->sum = sum_of(d, n);
	V->since = timer_ms();
	V->fit = FIT_ALL;
	V->zoom = 1000;
	V->data = n ? big_alloc(n) : NULL;
	kb = mem_free_kb() / 3;
	if (kb > 48 * 1024)
		kb = 48 * 1024;
	V->room = kb * 1024;
	if (!V->data) {
		V->view = V_SAD;
		V->sad = n ? "There is not enough memory for this file." :
			 "This file is empty.";
		V->sad2 = "";
	} else {
		memcpy(V->data, d, n);
		V->kind = is_pdf(V->data, n) ? "PDF" : pic_kind(V->data, n);
		V->view = V_OPENING;
		V->job.what = J_OPEN;
		if (!start()) {
			V->view = V_SAD;
			V->sad = "There is not enough memory for this file.";
			V->sad2 = "";
		}
	}
	gui_damage_body(VW);
}

static void opened(int view)
{
	V->sheet = view ? big_alloc((u32)V->sheets * sizeof(*V->sheet)) : NULL;
	if (!V->sheet) {
		if (!V->sad) {
			V->sad = "There is not enough memory for this file.";
			V->sad2 = "";
		}
		V->sheets = 0;
		V->view = V_SAD;
		return;
	}
	memset(V->sheet, 0, (u32)V->sheets * sizeof(*V->sheet));
	if (V->w < 1) V->w = 1;
	if (V->h < 1) V->h = 1;
	if (view != V_PDF) {
		V->sheet[0].w = V->w;
		V->sheet[0].h = V->h;
	}
	V->view = view;
	V->fit = view == V_PDF ? FIT_WIDTH : FIT_ALL;
	V->next_frame = timer_ms();
	refit();
	keep_in();
}

/* The file itself may have been changed, by Paint say. */
static void look_again(void)
{
	struct fs_file *f;

	if (V->view == V_HOME || V->loose)
		return;
	f = fs_find(V->name);
	if (f && f->size && (f->size != V->n ||
			     sum_of(f->data, f->size) != V->sum))
		view_file(V->name);
}

/* ------------------------------------------------------------------ *
 * What there is on the volume
 * ------------------------------------------------------------------ */
static int can_open(const struct fs_file *f, int *w, int *h)
{
	return f->size && (is_pdf((const u8 *)f->data, f->size) ||
			   pic_size((const u8 *)f->data, f->size, w, h));
}

/* Folder by folder, and by name in each. */
static void list_files(void)
{
	struct thumb *was = V->thumb, *l;
	int i, k, n = V->thumbs, m = 0, w, h, sel = V->sel;
	char at[FS_NAME_MAX] = "";

	V->seen = vol_changes();
	if (V->job.what == J_THUMB)
		job_drop();
	if (sel >= 0 && sel < n)
		strcpy(at, was[sel].name);
	for (i = 0; i < fs_count(); i++)
		m += fs_at(i)->size > 0;
	l = kcalloc((size_t)m + 1, sizeof(*l));
	V->thumbs = 0;
	for (i = 0; l && i < fs_count(); i++) {
		struct fs_file *f = fs_at(i);
		struct thumb t;

		if (fs_in_trash(f->name) || !can_open(f, &w, &h))
			continue;
		memset(&t, 0, sizeof(t));
		t.sum = sum_of(f->data, f->size);
		for (k = 0; k < n; k++)
			if (was[k].state && was[k].sum == t.sum) {
				t = was[k];
				memset(&was[k], 0, sizeof(was[k]));
				break;
			}
		strcpy(t.name, f->name);
		for (k = V->thumbs; k && strcasecmp(l[k - 1].name, t.name) > 0;
		     k--)
			l[k] = l[k - 1];
		l[k] = t;
		V->thumbs++;
	}
	for (k = 0; k < n; k++)
		if (was[k].px)
			big_free(was[k].px, thumb_bytes());
	kfree(was);
	V->thumb = l;
	for (i = 0; at[0] && i < V->thumbs; i++)
		if (!strcmp(l[i].name, at))
			V->sel = i;
	if (V->sel >= V->thumbs)
		V->sel = V->thumbs - 1;
}

/* The one before or after this one in its folder. */
static void step_file(int by)
{
	char here[FS_NAME_MAX];
	int i, k, n;

	if (V->seen != vol_changes() || !V->thumbs)
		list_files();
	n = V->thumbs;
	for (i = 0; i < n; i++)
		if (!strcmp(V->thumb[i].name, V->name))
			break;
	if (i == n)			/* it is not one of them, or gone */
		i = by > 0 ? -1 : n;
	fs_parent(V->name, here);
	for (k = 1; k <= n; k++) {
		int to = (i + by * k + n * 2) % n;

		if (to != i && fs_in(V->thumb[to].name, here)) {
			V->sel = to;
			view_file(V->thumb[to].name);
			return;
		}
	}
}

static void go_home(void)
{
	int i;

	let_go();
	list_files();
	for (i = 0; i < V->thumbs; i++)
		if (!strcmp(V->thumb[i].name, V->name))
			V->sel = i;
	gui_damage_body(VW);
}

static int columns(void)
{
	int n = (VW->w - 24) / TILE_W;

	return n < 1 ? 1 : n;
}

static void home_keep(int show_sel)
{
	int rows = (V->thumbs + columns() - 1) / columns();
	int vh = VW->h - BAR, max = rows * TILE_H + 24 - vh, y;

	if (show_sel && V->sel >= 0) {
		y = V->sel / columns() * TILE_H;
		if (y < V->top)
			V->top = y;
		if (y + TILE_H + 12 > V->top + vh)
			V->top = y + TILE_H + 12 - vh;
	}
	if (V->top > max) V->top = max;
	if (V->top < 0) V->top = 0;
}

static int thumb_start(void)
{
	struct job *j = &V->job;
	int i, w, h;

	int first = V->top / TILE_H, last = first + (VW->h - BAR) / TILE_H + 1;

	/* Those far away give their pixels back. */
	for (i = 0; i < V->thumbs; i++) {
		struct thumb *t = &V->thumb[i];
		int row = i / columns();

		if (t->px && (row < first - NEAR || row > last + NEAR)) {
			big_free(t->px, thumb_bytes());
			t->px = NULL;
			t->state = 0;
		}
	}
	for (i = 0; i < V->thumbs; i++) {
		struct thumb *t = &V->thumb[i];
		struct fs_file *f;

		if (t->state || i / columns() < first - 1 ||
		    i / columns() > last + 1)
			continue;
		t->state = 2;
		f = fs_find(t->name);
		if (!f || !can_open(f, &w, &h))
			continue;
		memset(j, 0, sizeof(*j));
		j->what = J_THUMB;
		j->sheet = i;
		j->px = big_alloc(thumb_bytes());
		j->data = big_alloc(f->size);
		j->n = f->size;
		if (j->px && j->data) {
			int mw = phys(THUMB_W), mh = phys(THUMB_H);

			memcpy(j->data, f->data, f->size);
			if (!is_pdf(j->data, j->n)) {
				j->pw = w;
				j->ph = h;
				if (w > mw || h > mh || is_svg(j->data, j->n)) {
					j->pw = mw;
					j->ph = (int)(((u64)mw * (u32)h) / (u32)w);
					if (j->ph > mh) {
						j->ph = mh;
						j->pw = (int)(((u64)mh * (u32)w) / (u32)h);
					}
				}
				if (j->pw < 1) j->pw = 1;
				if (j->ph < 1) j->ph = 1;
			}
			if (start())
				return 1;
		}
		if (j->px)
			big_free(j->px, thumb_bytes());
		if (j->data)
			big_free(j->data, j->n);
		memset(j, 0, sizeof(*j));
	}
	return 0;
}

/* ------------------------------------------------------------------ *
 * Sheets
 * ------------------------------------------------------------------ */
/* The pixels it should have: its size on the screen, within reason. */
static u32 wanted(int i, int *pw, int *ph)
{
	int w, h;

	sheet_box(i, &w, &h);
	*pw = phys(w);
	*ph = phys(h);
	if (*pw > SIDE || *ph > SIDE || (u64)*pw * (u32)*ph > V->room / 8)
		at_most(pw, ph, V->room / 8);
	return (u32)*pw * 40503u + (u32)*ph * 4 + (u32)V->turn;
}

/* A picture at its own size or bigger needs nothing made for it. */
static int plain(void)
{
	int w, h;

	if (V->view == V_FILM)
		return 1;
	if (V->view != V_PIC || V->turn)
		return 0;
	sheet_box(0, &w, &h);
	return phys(w) >= V->fw || phys(h) >= V->fh;
}

/* Start on the sheet that is needed most. 1 if there is one. */
static int sheet_start(void)
{
	struct job *j = &V->job;
	int i, k, y, w, h, vw, vh, best = -1, bd = 1 << 30, pw, ph, moved = 0;
	u32 key;

	if (plain())
		return 0;
	view_box(&vw, &vh);
	/* Measure what can be seen, or nearly. */
	y = EDGE - V->sy;
	for (i = 0; i < V->sheets; i++) {
		sheet_box(i, &w, &h);
		if (y + h > -vh && y < vh * 2 && !V->sheet[i].w && V->pdf) {
			int old = h;

			pdf_page_size(V->pdf, i, &w, &h);
			V->sheet[i].w = w * 4 / 3 > 0 ? w * 4 / 3 : 1;
			V->sheet[i].h = h * 4 / 3 > 0 ? h * 4 / 3 : 1;
			sheet_box(i, &w, &h);
			if (y < 0)	/* what is being read stays put */
				V->sy += h - old, y -= h - old;
			moved |= h != old || w != V->w;
		}
		if (y + h > -vh / 2 && y < vh + vh / 2) {
			int d = y + h <= 0 ? 1000 - y - h : y >= vh ?
				y - vh + 1 : i < V->cur ? 0 : i - V->cur - 1;

			key = wanted(i, &pw, &ph);
			if (V->sheet[i].key != key && d < bd) {
				bd = d;
				best = i;
			}
		}
		y += h + GAP;
	}
	if (moved) {
		refit();
		keep_in();
		gui_damage_body(VW);
	}
	if (best < 0)
		return 0;
	i = best;
	key = wanted(i, &pw, &ph);
	/* Room for it, by forgetting what is furthest away. */
	for (;;) {
		int far = -1;

		if (V->held + bytes(pw, ph) <= V->room)
			break;
		for (k = 0; k < V->sheets; k++)
			if (V->sheet[k].px && k != i &&
			    (far < 0 || (k > V->cur ? k - V->cur : V->cur - k)
			     > (far > V->cur ? far - V->cur : V->cur - far)))
				far = k;
		if (far < 0 || (bd > 0 && far >= 0 &&
				(far == V->cur ||
				 (far > V->cur ? far - V->cur : V->cur - far) <=
				 (i > V->cur ? i - V->cur : V->cur - i)))) {
			if (bd > 0)
				return 0;	/* it can wait */
			break;
		}
		sheet_drop(&V->sheet[far]);
		V->sheet[far].key = 0;
	}
	memset(j, 0, sizeof(*j));
	j->what = J_SHEET;
	j->sheet = i;
	j->pw = pw;
	j->ph = ph;
	j->turn = V->turn;
	j->key = key;
	j->px = big_alloc(bytes(pw, ph));
	if (!j->px || (V->held += bytes(pw, ph), !start())) {
		if (j->px) {
			big_free(j->px, bytes(pw, ph));
			V->held -= bytes(pw, ph);
		}
		memset(j, 0, sizeof(*j));
		V->sheet[i].key = key;		/* not again and again */
		V->sheet[i].miss = PDF_TOO_MUCH;
		return 0;
	}
	/* White, or nothing at all, until there is something on it. */
	if (V->view != V_PIC)
		memset(j->px, V->view == V_PDF ? 255 : 0, bytes(pw, ph));
	return 1;
}

static void job_done(void)
{
	struct job j = V->job;

	co_end(j.co);
	memset(&V->job, 0, sizeof(V->job));
	if (j.what == J_OPEN) {
		opened(j.ok);
	} else if (j.what == J_SHEET) {
		struct sheet *s = &V->sheet[j.sheet];

		s->key = j.key;
		if (j.ok) {
			sheet_drop(s);
			s->px = j.px;
			s->pw = j.pw;
			s->ph = j.ph;
			s->miss = j.miss;
		} else {
			big_free(j.px, bytes(j.pw, j.ph));
			V->held -= bytes(j.pw, j.ph);
			s->miss = PDF_TOO_MUCH;
		}
		if (V->view == V_PDF && !V->pdf) {
			let_go();
			V->view = V_SAD;
			V->sad = "There is not enough memory for this PDF.";
			V->sad2 = "Closing other windows may help.";
		}
	} else {
		struct thumb *t = &V->thumb[j.sheet];

		big_free(j.data, j.n);
		if (j.ok) {
			t->px = j.px;
			t->w = j.pw;
			t->h = j.ph;
			t->alpha = j.alpha;
			t->state = 1;
		} else {
			big_free(j.px, thumb_bytes());
		}
	}
	gui_damage_body(VW);
}

static void film_step(void)
{
	int ms = gif_step(&V->film, V->full);

	V->next_frame += (u32)(ms < 20 ? 100 : ms);
	if ((s32)(timer_ms() - V->next_frame) > 0)
		V->next_frame = timer_ms() + 10;	/* no catching up */
	if (V->turn && !V->spun)
		V->spun = big_alloc(bytes(V->fw, V->fh));
	if (V->turn && V->spun)
		spin(V->full, V->fw, V->fh, V->turn, V->spun);
	gui_damage(VW->x, VW->y + BAR, VW->w, VW->h - BAR);
}

static void tick(struct window *w)
{
	struct job *j = &V->job;

	if (V->view == V_FILM) {
		if ((s32)(timer_ms() - V->next_frame) >= 0)
			film_step();
		w->tick_ms = 10;
		return;
	}
	if (j->co) {
		if (co_run(j->co, SLICE)) {
			job_done();
		} else if (timer_ms() - j->shown > 200) {
			/* Something to see while it is being drawn. */
			j->shown = timer_ms();
			if (j->what != J_THUMB)
				gui_damage(w->x, w->y + BAR, w->w, w->h - BAR);
		}
		return;
	}
	if (is_open() ? !sheet_start() :
	    V->view != V_HOME || !thumb_start())
		w->tick_ms = 0;
}

/* ------------------------------------------------------------------ *
 * Moving about
 * ------------------------------------------------------------------ */
static void changed(void)
{
	struct job *j = &V->job;
	int pw, ph;

	refit();
	keep_in();
	/* It is drawing something at a size nobody wants now. */
	if (j->what == J_SHEET && wanted(j->sheet, &pw, &ph) != j->key)
		job_drop();
	gui_damage_body(VW);
}

/* With (ax, ay), measured from the corner of the view, staying put. */
static void set_zoom(int z, int ax, int ay)
{
	int old = V->zoom, i, top, w, h, in, pw, vw, vh;

	if (z < 20) z = 20;
	if (z > 8000) z = 8000;
	view_box(&vw, &vh);
	/* On which sheet, and how far down it, in 4096ths. */
	for (i = 0; ; i++) {
		top = sheet_top(i);
		sheet_box(i, &w, &h);
		if (i == V->sheets - 1 || V->sy + ay < top + h + GAP)
			break;
	}
	in = (int)(((u64)(u32)(V->sy + ay > top ? V->sy + ay - top : 0) << 12) / (u32)h);
	paper(&pw, &h);
	V->fit = FIT_FREE;
	V->zoom = z;
	sheet_box(i, &w, &h);
	V->sy = sheet_top(i) + (int)((s64)h * in >> 12) - ay;
	/* Across it is the middle of the paper that does not move. */
	{
		int c = pw < vw ? 0 : V->sx + ax - pw / 2, nw, nh;

		c = (int)((s64)c * (s32)((u32)z * 1024 / (u32)old) / 1024);
		paper(&nw, &nh);
		V->sx = nw / 2 + c - ax;
	}
	changed();
}

static const u16 steps[] = { 50, 100, 170, 250, 330, 500, 670, 750, 900, 1000,
	1250, 1500, 2000, 3000, 4000, 6000, 8000 };

static void zoom_by(int dir)
{
	int i, n = (int)(sizeof(steps) / sizeof(steps[0])), vw, vh, z = V->zoom;

	view_box(&vw, &vh);
	if (dir > 0) {
		for (i = 0; i < n - 1 && steps[i] <= z + 5; i++)
			;
	} else {
		for (i = n - 1; i > 0 && steps[i] >= z - 5; i--)
			;
	}
	set_zoom(steps[i], vw / 2, vh / 2);
}

static void next_fit(void)
{
	V->fit = V->view != V_PDF || V->fit == FIT_WIDTH ? FIT_ALL : FIT_WIDTH;
	{
		int cur = V->cur;

		refit();
		V->sy = sheet_top(cur) - EDGE;
		if (V->fit == FIT_ALL && V->view == V_PDF) {
			int w, h, vw, vh;

			sheet_box(cur, &w, &h);
			view_box(&vw, &vh);
			V->sy = sheet_top(cur) - (vh - h) / 2;
		}
	}
	changed();
}

static void go_page(int i)
{
	if (i < 0) i = 0;
	if (i > V->sheets - 1) i = V->sheets - 1;
	V->sy = sheet_top(i) - EDGE;
	keep_in();
	V->cur = i;
	gui_damage_body(VW);
}

static void turn_it(void)
{
	int cur = V->cur;

	V->turn = (V->turn + 1) & 3;
	if (V->view == V_FILM && V->turn && !V->spun)
		V->spun = big_alloc(bytes(V->fw, V->fh));
	if (V->view == V_FILM && V->spun)
		spin(V->full, V->fw, V->fh, V->turn, V->spun);
	refit();
	V->sy = V->sheets > 1 ? sheet_top(cur) - EDGE : 0;
	changed();
}

static void keep_it(struct window *w, const char *path)
{
	(void)w;
	if (!V->loose || !V->data)
		return;
	if (fs_write(path, (char *)V->data, V->n) < 0) {
		strcpy(V->note, "There is no room for it.");
	} else {
		strzcpy(V->name, path, sizeof(V->name));
		snprintf(V->note, sizeof(V->note), "Saved as %s",
			 fs_base(path));
		V->loose = 0;
	}
	changed();
}

static void edit_it(void)
{
	if (V->loose) {
		file_save_as(VW, V->name, NULL, keep_it);
		return;
	}
	if (V->view == V_DRAWING)
		app_notepad(V->name);
	else if (V->view == V_PIC || V->view == V_FILM)
		app_paint(V->name);
}

/* ------------------------------------------------------------------ *
 * The bar
 * ------------------------------------------------------------------ */
static int tool_on(int t)
{
	switch (t) {
	case T_HOME: return V->view != V_HOME;
	case T_PREV:
	case T_NEXT: return V->view != V_HOME && V->thumbs > 1;
	case T_EDIT: return is_open() && (V->loose || V->view != V_PDF);
	case T_OUT:  return is_open() && V->zoom > 50;
	case T_IN:   return is_open() && V->zoom < 8000;
	default:     return is_open();
	}
}

static int tool_x(int t, int *w)
{
	static const u8 wide[TOOLS] = { 30, 30, 30, 30, 50, 30, 30, 30, 30 };
	int x, k;

	*w = wide[t];
	if (t <= T_NEXT)
		return 12 + t * 34;
	for (x = VW->w - 12 + 4, k = TOOLS - 1; k >= t; k--)
		x -= wide[k] + 4;
	return x;
}

static int tool_at(int x, int y)
{
	int t, w, tx;

	for (t = 0; t < TOOLS; t++) {
		tx = tool_x(t, &w);
		if (ui_hit(x, y, tx, 9, w, 30))
			return t;
	}
	return -1;
}

static const char *tool_name(int t)
{
	switch (t) {
	case T_HOME: return "All of them";
	case T_PREV: return "The one before";
	case T_NEXT: return "The next one";
	case T_OUT:  return "Smaller";
	case T_IN:   return "Bigger";
	case T_ZOOM: return "Actual size";
	case T_FIT:  return V->view == V_PDF && V->fit == FIT_WIDTH ?
			    "Whole page" : V->view == V_PDF ? "Fit the width" :
			    "Fit the window";
	case T_TURN: return "Turn";
	default:     return V->loose ? "Save to the volume" :
			    V->view == V_DRAWING ? "Edit in Notepad" :
			    "Edit in Paint";
	}
}

static void draw_tool(int t)
{
	int w, x = VW->x + tool_x(t, &w), y = VW->y + 9, on = tool_on(t);
	int cx = x + w / 2, cy = y + 15;
	u32 ink = on ? C_TEXT : C_OFF;
	char b[12];

	if (t != T_ZOOM) {
		int held = V->down == t && V->hot == t && on;

		if (!ui_glass(x, y, w, 30, BTN_NORMAL, held, on))
			fb_round_rect_aa(x, y, w, 30, 8, held ? C_SEP : C_CHIP,
					 255);
	}
	switch (t) {
	case T_HOME:
		for (w = 0; w < 4; w++)
			fb_round_frame_aa(cx - 7 + w % 2 * 8,
					  cy - 7 + w / 2 * 8, 6, 6, 1, ink,
					  255, 2);
		break;
	case T_PREV:
		fb_line(cx + 2, cy - 5, cx - 3, cy, 2, ink, 255);
		fb_line(cx - 3, cy, cx + 2, cy + 5, 2, ink, 255);
		break;
	case T_NEXT:
		fb_line(cx - 2, cy - 5, cx + 3, cy, 2, ink, 255);
		fb_line(cx + 3, cy, cx - 2, cy + 5, 2, ink, 255);
		break;
	case T_IN:
		fb_line(cx, cy - 5, cx, cy + 5, 2, ink, 255);
		/* fall through */
	case T_OUT:
		fb_line(cx - 5, cy, cx + 5, cy, 2, ink, 255);
		break;
	case T_ZOOM:
		if (!is_open())
			break;
		snprintf(b, sizeof(b), "%d%%", (V->zoom + 5) / 10);
		fb_text_f(cx - fb_text_wf(b, FONT_UI) / 2,
			  cy - UI_LINE / 2, b, FONT_UI, C_TEXT_2);
		break;
	case T_FIT:			/* four corners */
		for (w = 0; w < 4; w++) {
			int sx = w & 1 ? 1 : -1, sy = w & 2 ? 1 : -1;

			fb_line(cx + sx * 7, cy + sy * 6, cx + sx * 3,
				cy + sy * 6, 2, ink, 255);
			fb_line(cx + sx * 7, cy + sy * 6, cx + sx * 7,
				cy + sy * 2, 2, ink, 255);
		}
		break;
	case T_TURN:			/* a ring with a gap and a head */
		fb_round_frame_aa(cx - 7, cy - 6, 14, 14, 7, ink, 255, 2);
		fb_fill(cx + 1, cy - 8, 8, 8, ui_glass_middle(C_WIN));
		fb_line(cx + 1, cy - 9, cx + 5, cy - 5, 2, ink, 255);
		fb_line(cx + 5, cy - 5, cx + 1, cy - 1, 2, ink, 255);
		break;
	default:
		if (V->loose) {		/* down, onto a line */
			fb_line(cx, cy - 7, cx, cy + 2, 2, ink, 255);
			fb_line(cx - 4, cy - 2, cx, cy + 2, 2, ink, 255);
			fb_line(cx + 4, cy - 2, cx, cy + 2, 2, ink, 255);
			fb_line(cx - 6, cy + 7, cx + 6, cy + 7, 2, ink, 255);
		} else {		/* a pencil */
			fb_line(cx + 4, cy - 5, cx - 4, cy + 3, 4, ink, 255);
			fb_line(cx - 4, cy + 3, cx - 6, cy + 6, 2, ink, 255);
		}
	}
}

static void size_text(char *b, int room, u32 n)
{
	if (n < 1024)
		snprintf(b, (size_t)room, "%u bytes", n);
	else if (n < 1024 * 1024)
		snprintf(b, (size_t)room, "%u KB", (n + 512) / 1024);
	else
		snprintf(b, (size_t)room, "%u.%u MB", n >> 20,
			 (n >> 10 & 1023) * 10 / 1024);
}

static void draw_bar(void)
{
	int t, w, x = VW->x + 12 + 3 * 34 + 8, room, y = VW->y + 6;
	char b[96], size[16];

	fb_fill(VW->x, VW->y, VW->w, BAR, C_WIN);
	ui_hairline(VW->x, VW->y + BAR - 1, VW->w);
	for (t = 0; t < TOOLS; t++)
		if (t < T_OUT || is_open())
			draw_tool(t);
	room = VW->x + tool_x(T_OUT, &w) - 10 - x;
	size_text(size, sizeof(size), V->n);
	if (V->view == V_HOME) {
		snprintf(b, sizeof(b), V->thumbs == 1 ? "1 picture or PDF"
			 : "%d pictures and PDFs", V->thumbs);
		ui_text_fit(x, y, room, "Preview", FONT_UI_BOLD, C_TEXT);
	} else {
		ui_text_fit(x, y, room, fs_base(V->name), FONT_UI_BOLD, C_TEXT);
		if (V->page_typed)
			snprintf(b, sizeof(b), "Go to page %d", V->page_typed);
		else if (V->view == V_PDF && V->sheets > 1)
			snprintf(b, sizeof(b), "Page %d of %d", V->cur + 1,
				 V->sheets);
		else if (V->view == V_PDF)
			snprintf(b, sizeof(b), "PDF, 1 page, %s", size);
		else if (is_open())
			snprintf(b, sizeof(b), "%s, %d by %d, %s",
				 V->kind ? V->kind : "Picture", V->w, V->h,
				 size);
		else
			snprintf(b, sizeof(b), "%s", size);
	}
	ui_text_fit(x, y + 18, room, b, FONT_UI,
		    V->page_typed ? C_ACCENT_T : C_TEXT_3);
}

/* What the tool under the pointer does. */
static void draw_hint(void)
{
	const char *s;
	int w, x, tw;

	if (V->hot < 0 || V->drag || !tool_on(V->hot) || win_front() != VW)
		return;
	s = tool_name(V->hot);
	x = tool_x(V->hot, &w);
	tw = fb_text_wf(s, FONT_UI) + 20;
	x += (w - tw) / 2;
	if (x > VW->w - tw - 8) x = VW->w - tw - 8;
	if (x < 8) x = 8;
	fb_round_rect_aa(VW->x + x, VW->y + BAR + 4, tw, 28, 8,
			 RGB(0x26, 0x26, 0x2e), 255);
	fb_text_f(VW->x + x + 10, VW->y + BAR + 4 + (28 - UI_LINE) / 2, s,
		  FONT_UI, C_WHITE);
}

/* ------------------------------------------------------------------ *
 * Painting
 * ------------------------------------------------------------------ */
/* What shows through a picture that is not all there. */
static void checks(int x, int y, int w, int h, int cx, int cy, int cw, int ch)
{
	int i, k, x0 = x > cx ? x : cx, y0 = y > cy ? y : cy;
	int x1 = x + w < cx + cw ? x + w : cx + cw;
	int y1 = y + h < cy + ch ? y + h : cy + ch;

	fb_fill(x0, y0, x1 - x0, y1 - y0, RGB(0xff, 0xff, 0xff));
	for (k = (y0 - y) / 8; y + k * 8 < y1; k++)
		for (i = (x0 - x) / 8; x + i * 8 < x1; i++)
			if ((i + k) & 1) {
				int a = x + i * 8, b = y + k * 8;

				fb_fill(a, b, x + w - a < 8 ? x + w - a : 8,
					y + h - b < 8 ? y + h - b : 8,
					RGB(0xe9, 0xe9, 0xec));
			}
}

static void middle(int y, const char *s, int font, u32 ink)
{
	int w = fb_text_wf(s, font);

	if (w > VW->w - 24)
		ui_text_fit(VW->x + 12, y, VW->w - 24, s, font, ink);
	else
		fb_text_f(VW->x + (VW->w - w) / 2, y, s, font, ink);
}

static void draw_home(void)
{
	int i, cols = columns(), vh = VW->h - BAR;
	int left = VW->x + (VW->w - cols * TILE_W) / 2;

	if (!V->thumbs) {
		int y = VW->y + BAR + vh / 2 - 40;

		middle(y, "Nothing to show yet", FONT_TITLE, C_TEXT);
		middle(y + 34, "Pictures and PDFs you save appear here.", FONT_UI, C_TEXT_2);
		middle(y + 54, "In Browser, open one and choose \"Save to "
			       "Downloads\".", FONT_UI, C_TEXT_3);
		return;
	}
	for (i = 0; i < V->thumbs; i++) {
		struct thumb *t = &V->thumb[i];
		int x = left + i % cols * TILE_W + (TILE_W - THUMB_W) / 2;
		int y = VW->y + BAR + 14 + i / cols * TILE_H - V->top;
		int w = t->w * 100 / fb_scale(), h = t->h * 100 / fb_scale();
		const char *name;
		int tw;

		if (y > VW->y + VW->h || y + TILE_H < VW->y + BAR)
			continue;
		if (i == V->sel)
			fb_round_rect_aa(x - 8, y - 8, THUMB_W + 16,
					 TILE_H - 4, 10, C_CHIP, 255);
		if (t->state == 1) {
			int px = x + (THUMB_W - w) / 2;
			int py = y + (THUMB_H - h) / 2;

			if (t->alpha)
				checks(px, py, w, h, VW->x, VW->y + BAR, VW->w,
				       vh);
			fb_image(px, py, w, h, t->px, t->w, t->h);
			fb_frame(px - 1, py - 1, w + 2, h + 2, C_SEP);
		} else {
			fb_round_rect_aa(x + 27, y + 6, 70, 80, 4, C_FIELD,
					 255);
			fb_round_frame_aa(x + 27, y + 6, 70, 80, 4, C_SEP, 255,
					  1);
			if (t->state == 2)
				fb_text_f(x + 62 - fb_text_wf("?", FONT_TITLE)
					  / 2, y + 32, "?", FONT_TITLE,
					  C_TEXT_3);
		}
		name = fs_base(t->name);
		tw = fb_text_wf(name, FONT_UI);
		if (tw > THUMB_W + 8)
			ui_text_fit(x - 4, y + THUMB_H + 10, THUMB_W + 8,
				    name, FONT_UI, C_TEXT);
		else
			fb_text_f(x + (THUMB_W - tw) / 2, y + THUMB_H + 10,
				  name, FONT_UI, C_TEXT);
	}
	ui_scrollbar(VW->x + VW->w - 14, VW->y + BAR + 4, vh - 8, V->top,
		     (V->thumbs + cols - 1) / cols * TILE_H + 24, vh);
}

static const char *what_is_missing(int m)
{
	if (m & PDF_TOO_MUCH)
		return "This page is more than Preview could finish.";
	if (m & PDF_NO_PICTURE)
		return "A picture on this page is of a kind Preview does not "
		       "know (JPEG 2000 or JBIG2).";
	return "This page uses letters that are not in the file and that "
	       "Orvix has none for.";
}

static void draw_sheets(void)
{
	int i, x, y, w, h, vw, vh, pw, ph, top = VW->y + BAR;
	struct job *j = &V->job;

	view_box(&vw, &vh);
	paper(&pw, &ph);
	y = top + (ph < vh ? (vh - ph) / 2 : -V->sy) + EDGE;
	for (i = 0; i < V->sheets; i++, y += h + GAP) {
		struct sheet *s = &V->sheet[i];
		const u32 *px = s->px;
		int iw = s->pw, ih = s->ph;

		sheet_box(i, &w, &h);
		if (y + h < top)
			continue;
		if (y > top + vh)
			break;
		x = VW->x + (pw <= vw ? (vw - w) / 2 : (pw - w) / 2 - V->sx);
		if (V->view == V_FILM && V->turn && V->spun) {
			px = V->spun;
			iw = V->turn & 1 ? V->fh : V->fw;
			ih = V->turn & 1 ? V->fw : V->fh;
		} else if (V->view == V_FILM ||
			   (V->view == V_PIC && !V->turn &&
			    (plain() || !px))) {
			px = V->full;
			iw = V->fw;
			ih = V->fh;
		} else if (V->view != V_PIC && j->what == J_SHEET && !px &&
			   j->sheet == i && !j->turn) {
			px = j->px;	/* as far as it has got */
			iw = j->pw;
			ih = j->ph;
		}
		if (V->alpha)
			checks(x, y, w, h, VW->x, top, vw, vh);
		else if (V->view == V_PDF)
			fb_fill(x, y, w, h, RGB(0xff, 0xff, 0xff));
		if (px)
			fb_image(x, y, w, h, px, iw, ih);
		fb_frame(x - 1, y - 1, w + 2, h + 2, C_SEP);
	}
	ui_scrollbar(VW->x + VW->w - 14, top + 4, vh - 8, V->sy, ph, vh);
	if (pw > vw)
		fb_round_rect_aa(VW->x + 4 + (int)((s64)(vw - 24) * V->sx / pw),
				 top + vh - 9, (int)((s64)(vw - 24) * vw / pw),
				 5, 2, C_TEXT_3, 150);
	if (noted()) {
		int m = V->sheet[V->cur].miss;

		fb_fill(VW->x, top + vh, VW->w, NOTE, C_WIN);
		ui_hairline(VW->x, top + vh, VW->w);
		fb_circle(VW->x + 18, top + vh + NOTE / 2, 3,
			  V->note[0] ? C_OK : C_WARN, 255);
		ui_text_fit(VW->x + 30, top + vh + (NOTE - UI_LINE) / 2,
			    VW->w - 42, V->note[0] ? V->note :
			    what_is_missing(m), FONT_UI, C_TEXT_2);
	}
}

static void draw(struct window *w)
{
	int top = w->y + BAR, vh = w->h - BAR;

	if (V->seen != vol_changes()) {
		list_files();
		look_again();
	}
	fb_clip_set(w->x, top, w->w, vh);
	fb_fill(w->x, top, w->w, vh, is_open() ? C_CHIP : C_WIN);
	if (V->view == V_HOME) {
		home_keep(0);
		draw_home();
	} else if (V->view == V_OPENING) {
		if (timer_ms() - V->since > 300)
			middle(top + vh / 2 - 10, "Opening...", FONT_UI,
			       C_TEXT_3);
	} else if (V->view == V_SAD) {
		middle(top + vh / 2 - 34, V->sad, FONT_TITLE, C_TEXT);
		middle(top + vh / 2 + 4, V->sad2, FONT_UI, C_TEXT_2);
	} else {
		refit();
		keep_in();
		draw_sheets();
	}
	fb_clip_set(w->x, w->y, w->w, w->h);
	draw_bar();
	draw_hint();
	if (!V->job.co && !w->tick_ms)
		w->tick_ms = 1;		/* it will say if there is nothing */
}

/* ------------------------------------------------------------------ *
 * Hands
 * ------------------------------------------------------------------ */
static void scroll_to(int sx, int sy)
{
	V->sx = sx;
	V->sy = sy;
	keep_in();
	if (!V->job.co)
		VW->tick_ms = 1;
	gui_damage_body(VW);
}

static void drag_bar(int y)
{
	int w, h, vw, vh;

	view_box(&vw, &vh);
	if (V->view == V_HOME) {
		h = (V->thumbs + columns() - 1) / columns() * TILE_H + 24;
		V->top = (int)((s64)(y - BAR) * h / vh) - vh / 2;
		home_keep(0);
		gui_damage_body(VW);
		return;
	}
	paper(&w, &h);
	scroll_to(V->sx, (int)((s64)(y - BAR) * h / vh) - vh / 2);
}

static void do_tool(int t)
{
	if (!tool_on(t))
		return;
	V->note[0] = '\0';
	switch (t) {
	case T_HOME: go_home(); break;
	case T_PREV: step_file(-1); break;
	case T_NEXT: step_file(1); break;
	case T_OUT:  zoom_by(-1); break;
	case T_IN:   zoom_by(1); break;
	case T_ZOOM: set_zoom(1000, VW->w / 2, (VW->h - BAR) / 2); break;
	case T_FIT:  next_fit(); break;
	case T_TURN: turn_it(); break;
	default:     edit_it(); break;
	}
}

static int thumb_at(int x, int y)
{
	int cols = columns(), left = (VW->w - cols * TILE_W) / 2, i;

	y += V->top - BAR - 6;
	x -= left;
	if (x < 0 || x >= cols * TILE_W || y < 0)
		return -1;
	i = y / TILE_H * cols + x / TILE_W;
	return i < V->thumbs ? i : -1;
}

static void click(struct window *w, int x, int y, int down, int dbl)
{
	int t;

	(void)w;
	if (!down) {
		t = V->down;
		V->down = -1;
		V->drag = 0;
		if (t >= 0 && tool_at(x, y) == t)
			do_tool(t);
		gui_damage_body(VW);
		return;
	}
	V->page_typed = 0;
	if (y < BAR) {
		V->down = V->hot = tool_at(x, y);
		gui_damage_body(VW);
		return;
	}
	if (V->view != V_HOME && !is_open())
		return;
	if (x >= VW->w - 18) {
		V->drag = 2;
		drag_bar(y);
		return;
	}
	if (V->view == V_HOME) {
		t = thumb_at(x, y);
		if (t >= 0) {
			V->sel = t;
			view_file(V->thumb[t].name);
		}
		return;
	}
	if (dbl) {
		if (V->fit != FIT_FREE)
			set_zoom(V->zoom < 1000 ? 1000 : V->zoom * 2, x,
				 y - BAR);
		else
			next_fit();
		return;
	}
	V->drag = 1;
	V->dx = x;
	V->dy = y;
	V->dsx = V->sx;
	V->dsy = V->sy;
}

static void motion(struct window *w, int x, int y)
{
	(void)w;
	if (V->drag == 2)
		drag_bar(y);
	else if (V->drag == 1)
		scroll_to(V->dsx + V->dx - x, V->dsy + V->dy - y);
}

static void hover(struct window *w, int x, int y)
{
	int t = y < BAR ? tool_at(x, y) : -1;

	(void)w;
	if (t == V->hot)
		return;
	V->hot = t;
	gui_damage_body(VW);
}

static void wheel(struct window *w, int notches)
{
	(void)w;
	if (V->view == V_HOME) {
		V->top -= notches * 48;
		home_keep(0);
		gui_damage_body(VW);
	} else if (is_open()) {
		int by = notches * cfg(S_WHEEL) * 20;

		if (kbd_shift_held())
			scroll_to(V->sx - by, V->sy);
		else
			scroll_to(V->sx, V->sy - by);
	}
}

static void home_key(int key)
{
	int c = columns(), s = V->sel;

	switch (key) {
	case KEY_LEFT:  s--; break;
	case KEY_RIGHT: s++; break;
	case KEY_UP:    s -= c; break;
	case KEY_DOWN:  s += c; break;
	case KEY_HOME:  s = 0; break;
	case KEY_END:   s = V->thumbs - 1; break;
	case '\n':
		if (s >= 0 && s < V->thumbs)
			view_file(V->thumb[s].name);
		return;
	default:
		return;
	}
	if (V->thumbs && s >= 0 && s < V->thumbs)
		V->sel = s;
	else if (V->sel < 0 && V->thumbs)
		V->sel = 0;
	home_keep(1);
	gui_damage_body(VW);
}

static void key(struct window *w, int k)
{
	int pw, ph, vw, vh, pdf = V->view == V_PDF && V->sheets > 1;

	(void)w;
	if (V->view == V_HOME) {
		home_key(k);
		return;
	}
	if (k == 27 && !V->page_typed) {
		go_home();
		return;
	}
	if (!is_open()) {
		if (k == KEY_LEFT || k == KEY_RIGHT)
			step_file(k == KEY_LEFT ? -1 : 1);
		return;
	}
	if (pdf && k >= '0' && k <= '9') {
		if (V->page_typed < 100000)
			V->page_typed = V->page_typed * 10 + k - '0';
		gui_damage_body(VW);
		return;
	}
	if (V->page_typed) {
		if (k == '\b')
			V->page_typed /= 10;
		else if (k == '\n')
			go_page(V->page_typed - 1), V->page_typed = 0;
		else
			V->page_typed = 0;
		gui_damage_body(VW);
		return;
	}
	view_box(&vw, &vh);
	paper(&pw, &ph);
	switch (k) {
	case '+':
	case '=':       do_tool(T_IN); break;
	case '-':       do_tool(T_OUT); break;
	case '1':       do_tool(T_ZOOM); break;
	case '0':
	case 'f':       do_tool(T_FIT); break;
	case 'r':       do_tool(T_TURN); break;
	case 'e':
	case 's':       do_tool(T_EDIT); break;
	case KEY_UP:    scroll_to(V->sx, V->sy - 48); break;
	case KEY_DOWN:  scroll_to(V->sx, V->sy + 48); break;
	case KEY_PGUP:  scroll_to(V->sx, V->sy - vh + 48); break;
	case ' ':
	case KEY_PGDN:  scroll_to(V->sx, V->sy + vh - 48); break;
	case KEY_HOME:  scroll_to(V->sx, 0); break;
	case KEY_END:   scroll_to(V->sx, ph); break;
	/* Across if there is more that way; else the page or the file. */
	case KEY_LEFT:
		if (pw > vw)
			scroll_to(V->sx - 48, V->sy);
		else if (pdf)
			go_page(V->cur - 1);
		else
			step_file(-1);
		break;
	case KEY_RIGHT:
		if (pw > vw)
			scroll_to(V->sx + 48, V->sy);
		else if (pdf)
			go_page(V->cur + 1);
		else
			step_file(1);
		break;
	}
}

static void closed(struct window *w)
{
	(void)w;
	let_go();
	thumbs_drop();
	vf_faces_free();
	kfree(V);
	V = NULL;
	VW = NULL;
}

/* ------------------------------------------------------------------ */
static int have_window(void)
{
	struct window *w;

	if (VW) {
		win_focus(VW);
		return 1;
	}
	w = win_open("Preview", 0, 0, 840, 600);
	if (!w)
		return 0;
	V = kcalloc(1, sizeof(*V));
	if (!V) {
		win_close(w);
		app_alert("Preview", "There is not enough memory for it.",
			  "Closing other windows may help.");
		return 0;
	}
	VW = w;
	V->hot = V->down = -1;
	w->data = V;
	w->min_w = 460;
	w->min_h = 260;
	w->draw = draw;
	w->click = click;
	w->motion = motion;
	w->hover = hover;
	w->wheel = wheel;
	w->key = key;
	w->tick = tick;
	w->closed = closed;
	list_files();
	win_focus(w);
	return 1;
}

static void view_file(const char *name)
{
	char keep[FS_NAME_MAX];
	struct fs_file *f = fs_find(name);

	if (!f)
		return;
	strzcpy(keep, name, sizeof(keep));	/* it may be in what goes */
	open_bytes(keep, f->data, f->size);
}

/* What is open is called something else now. */
void preview_moved(const char *from, const char *to)
{
	if (V && !V->loose)
		fs_follow(V->name, from, to);
}

/* NULL to choose one. */
void app_preview(const char *name)
{
	if (have_window() && name)
		view_file(name);
}

/* Something that is only in memory, which is copied. */
void app_preview_bytes(const char *name, const void *p, u32 n)
{
	if (!have_window())
		return;
	open_bytes(name, p, n);
	V->loose = 1;
}
