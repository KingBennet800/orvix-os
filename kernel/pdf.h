/* Orvix OS - PDF: pdf.c reads the file, pdfdraw.c and pdffont.c the page */
#ifndef _ORVIX_PDF_H
#define _ORVIX_PDF_H

#include "vec.h"

struct pdf;

enum { PDF_OK, PDF_NOT, PDF_BROKEN, PDF_LOCKED, PDF_NOROOM };

int  is_pdf(const u8 *d, u32 n);
/* The bytes have to stay where they are until pdf_close(). */
struct pdf *pdf_open(const u8 *d, u32 n, int *why);
void pdf_close(struct pdf *p);
int  pdf_pages(const struct pdf *p);
/* How full its memory is, in hundredths. What it has read it keeps, so a long
 * document is worth closing and opening again when this gets high. */
int  pdf_full(const struct pdf *p);
/* How big a page is, in points, the way up it is meant to be. */
void pdf_page_size(struct pdf *p, int page, int *w, int *h);
/* Draw it to fill the canvas, on white. What could not be drawn is in
 * *missing. 0 if it was stopped (see work_beat() in picture.h). */
#define PDF_NO_PICTURE 1		/* JPEG 2000 or JBIG2 */
#define PDF_NO_FONT    2		/* one we have no letters for */
#define PDF_TOO_MUCH   4		/* gave up before the end */
int  pdf_draw(struct pdf *p, int page, struct vcanvas *cv, int *missing);
/* Its title, or "". UTF-8. */
void pdf_title(struct pdf *p, char *out, u32 cap);

#endif
