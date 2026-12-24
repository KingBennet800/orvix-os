/* Orvix OS - the older ways of squeezing things, which PDF and TIFF share */
#ifndef _ORVIX_UNPACK_H
#define _ORVIX_UNPACK_H

#include "include/orvix.h"

/* A buffer that grows, up to a limit. */
struct grow {
	u8 *p;
	u32 n, cap, max;
	int full;
};
void gr_init(struct grow *g, u32 max);
void gr_free(struct grow *g);
int  gr_put(struct grow *g, const u8 *p, u32 n);	/* 0: no more room */
int  gr_byte(struct grow *g, u8 c);

void un_flate(const u8 *p, u32 n, struct grow *g);
void un_lzw(const u8 *p, u32 n, struct grow *g, int early);
void un_runs(const u8 *p, u32 n, struct grow *g);	/* PackBits */
void un_ascii85(const u8 *p, u32 n, struct grow *g);
void un_hex(const u8 *p, u32 n, struct grow *g);
/* A fax: k < 0 is Group 4, 0 plain Group 3, more both kinds of row. Rows of
 * bits come out, with 1 for white. `rows` may be 0 for as many as come. */
struct fax { int k, cols, rows, align, black1; };
void un_fax(const u8 *p, u32 n, struct grow *g, const struct fax *f);

#endif
