/* Orvix OS - liquid glass: a lens with a bright rim (glass.c) */
#ifndef _ORVIX_GLASS_H
#define _ORVIX_GLASS_H

#include "include/orvix.h"

struct glass {
	u32 tint;			/* what it is dyed with... */
	u8  dye;			/* ...and how much of that, of 255 */
	u8  edge;			/* the same, at the rim */
	u8  shine;			/* how bright the rim is, of 255 */
	u8  shade;			/* and how dark the line inside it */
};

/* In the display's own pixels. `see` is what may be read and written. */
void glass_paint(u32 *px, int stride, const struct rect *see, int x, int y,
		 int w, int h, int r, const struct glass *g);

#endif
