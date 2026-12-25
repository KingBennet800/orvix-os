/* Orvix OS - what is either side of the dock, and the quick settings
 * (pills.c) */
#ifndef PILLS_H
#define PILLS_H

#include "include/orvix.h"

enum { PILL_CLOCK, PILL_STATUS, PILLS };

int  pills_side(int natural);		/* room to leave each side of a dock
					 * that would like to be this wide */
void pill_rect(int k, struct rect *r);
void pills_draw(int hot);		/* the one the pointer is on, or -1 */
const char *pill_says(int k);		/* what to put above it */
int  pills_changed(void);		/* since it was last asked */

int  quick_is_open(void);
void quick_show(void);
void quick_hide(void);
void quick_rect(struct rect *r);
void quick_draw(void);
void quick_hover(int mx, int my);
int  quick_press(int mx, int my);	/* 0: not on it */
void quick_release(void);
int  quick_key(int key);		/* 0: not for it */

/* What it needs of the dock (gui.c) */
void dock_slab(int x, int w);
u32  glass_ink(int x, int y, int w, int h, u32 usual, u32 *round);
void glass_words(int x, int y, const char *s, int font, u32 ink, u32 round);

#endif
