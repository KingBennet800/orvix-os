/* Orvix OS - package files (opk.c) */
#ifndef _ORVIX_OPK_H
#define _ORVIX_OPK_H

#include "include/orvix.h"

#define OPK_DEPS     4
#define OPK_FILES    8
#define OPK_PROG_MAX (2u << 20)
#define OPK_MAX      10			/* installed at once */

struct opk_file {
	char name[FS_NAME_MAX];
	const u8 *data;
	u32 n;
};

struct opk {
	char name[21], version[13], title[21], summary[97], category[13];
	char deps[OPK_DEPS][21];
	int  ndeps;
	struct opk_file files[OPK_FILES];
	int  nfiles;
	s8   icon[16 * 8];
	int  nicon;
	const u8 *prog;
	u32  prog_n;			/* bytes of memory it needs */
	u32  bytes;
	u8   sha[32];
};

int         opk_looks(const void *p, u32 n);
const char *opk_read(const u8 *d, u32 n, struct opk *o);
const char *opk_run(const struct opk *o, int id);
void        opk_draw_icon(const s8 *strokes, int n, int cx, int cy, u32 ink);

/* pkg.c. Application numbers from APP_COUNT up belong to these. */
int  pkg_add(const u8 *d, u32 n, char *why, int size);
int  pkg_launch(const char *name);
int  pkg_run_app(int id);
int  pkg_is_added(int i);		/* it came from a file */
void pkg_app_icon(int id, int cx, int cy, u32 ink);

#endif
