/* Orvix OS - web pages: from bytes to boxes to pixels (html.c) */
#ifndef _ORVIX_HTML_H
#define _ORVIX_HTML_H

#include "include/orvix.h"

#define FIELD_MAX 256

enum { FLD_NONE, FLD_TEXT, FLD_PASSWORD, FLD_HIDDEN, FLD_CHECK, FLD_RADIO,
       FLD_SELECT, FLD_SUBMIT, FLD_OTHER };

struct field {
	u8  kind, on, was_on, disabled;
	s16 pick, was_pick;		/* FLD_SELECT: which option */
	struct node *form;
	struct field *next;
	struct node *node;
	const char *label;		/* a <button>'s own words */
	char value[FIELD_MAX];
};

/* What a picture on the page has come to. Whoever fetches them fills
 * these in and hangs them on their nodes; a node without one shows its
 * words. */
enum { PIC_WAIT, PIC_BUSY, PIC_READY, PIC_BAD };
struct pic {
	struct node *node;
	u8  state, alpha, laid;
	u8  tries;
	int y;				/* on the page, once laid out */
	int nw, nh;			/* its own size, or 0 until known */
	int pw, ph;			/* the size of what is in px */
	u32 *px;
};

struct node {
	u8  tag, data_table;
	u16 foc;			/* 1.. for links and fields */
	struct node *up, *first, *last, *next;
	const char *s;			/* text, or the tag in the source */
	u32 n;
	int y;				/* where it came out */
	s16 minw, maxw;			/* table cells, once measured; +1 */
	struct field *field;
	struct pic *pic;
	struct node *next_foc;
};

void text_plain(char *out, int size, const char *utf8);

struct box {
	int x, y;
	s16 w, h;
	u8  kind, font, ink, under;
	u16 foc;
	u16 n;
	const char *s;
};

struct doc {
	u8  *mem;			/* nodes and text, then boxes */
	u32  cap, used, mark;
	struct node *root, *cur;
	struct node *focs, *last_foc;
	int  nfoc;
	struct field *fields, *last_field;
	struct node *form;		/* the one being read */
	struct box *box;
	int  nbox, maxbox;
	int  height;
	int  full;			/* the page did not fit in `mem` */
	int  odd;			/* characters there are no letters for */
	int  latin1, plain;
	char title[96];
	char base[512];			/* <base href> */
};

/* `src` has to stay where it is for as long as the doc is used. */
void doc_parse(struct doc *d, void *mem, u32 cap, const char *src, u32 len,
	       int plain, const char *charset);
void doc_layout(struct doc *d, int width);
/* `at` is what has the keyboard, `hover` what is under the pointer. */
void doc_draw(struct doc *d, int x, int y, int h, int scroll, int at,
	      int hover, int typing);
int  doc_hit(struct doc *d, int x, int y);	/* a foc, or 0 */
struct node *doc_foc(struct doc *d, int foc);
int  doc_foc_box(struct doc *d, int foc, int *y, int *h);
int  doc_anchor(struct doc *d, const char *id);	/* its y, or -1 */
int  doc_attr(const struct node *n, const char *name, char *out, int size);
/* Fill in a form's answers. 1: GET, 2: POST, 0: cannot. */
int  doc_submit(struct doc *d, struct field *by, char *action, int asize,
		char *out, int size);
void doc_pick(struct doc *d, struct field *f, int by);
void doc_reset(struct doc *d, struct field *by);
int  is_reset(const struct field *f);

/* Every picture on the page worth having, in order. */
void doc_pics(struct doc *d, void (*fn)(struct node *n));
/* Its address: 0 if there is none that can be used. */
int  doc_pic_src(const struct node *n, char *out, int size);
/* How big it is on the page, if that can be told yet. */
int  doc_pic_box(const struct node *n, int maxw, int *w, int *h);
/* Some text near the top of the view, and where it has got to since. */
const char *doc_mark(struct doc *d, int scroll, int *off);
int  doc_find(struct doc *d, const char *mark);	/* its y, or -1 */

#endif
