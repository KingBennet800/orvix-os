/* Orvix OS - the applications' icons (icon.c) */
#ifndef _ORVIX_ICON_H
#define _ORVIX_ICON_H

#include "include/orvix.h"

#define ICONS 21

enum { ICON_PLAIN, ICON_GREY, ICON_DIM };

/* The picture of the application with this `mark`, its middle at cx, cy.
 * `size` is best even: it is then a whole number of pixels at any scale.
 * 0: there is none, or no room to draw it in. */
int icon_draw(int mark, int cx, int cy, int size, int how);

/* icons.c, which tools/mkicons.py makes */
extern const u8  icons_gz[];
extern const u32 icons_gz_len, icons_len;
extern const u16 icon_digit[10];

#endif
