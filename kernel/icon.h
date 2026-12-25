/* Orvix OS - the applications' icons (icon.c) */
#ifndef _ORVIX_ICON_H
#define _ORVIX_ICON_H

#include "include/orvix.h"

/* After the applications' come those of Files. */
enum {
	I_FOLDER = 20, I_DOCUMENTS, I_PICTURES, I_DOWNLOADS, I_HOME, I_TRASH,
	I_TRASH_FULL, I_FILE, I_TEXT, I_PDF, I_WEB, I_SHEET, I_MUSIC,
	I_PICTURE, I_PACKAGE, ICONS
};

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
