/* Orvix OS - the file an application from the store comes in
 *
 * "OPK2", eight numbers, the places in the image that need to be told where
 * it went, and the image: code, then what never changes, then what does.
 * tools/mkpkg.py makes them.
 *
 * Nothing here says who made it. store.c has compared the whole file with
 * the list in Orvix before it gets this far, and the list is what decides.
 * It is read as if that had not happened all the same.
 */
#include "gui.h"
#include "proc.h"
#include "store.h"
#include "../sdk/orvix.h"

enum { H_API, H_SIZE, H_BSS, H_ENTRY, H_CODE, H_FIXED, H_HEAP, H_NREL,
       H_COUNT };
#define HEAD    (4 + H_COUNT * 4u)
#define MOST    (1u << 20)		/* of image, and of heap */

static const char *look_over(const u8 *d, u32 n, struct prog *p)
{
	static const char broken[] = "Its file is damaged.";
	u32 h[H_COUNT], i;

	if (n < HEAD || memcmp(d, "OPK2", 4))
		return broken;
	memcpy(h, d + 4, sizeof(h));
	if (h[H_API] != OX_API)
		return "It was made for another version of Orvix.";
	if (h[H_SIZE] < 4 || h[H_SIZE] > MOST || h[H_BSS] > MOST ||
	    h[H_SIZE] + h[H_BSS] > MOST || h[H_HEAP] < 4096 ||
	    h[H_HEAP] > MOST || h[H_NREL] > n / 4 ||
	    HEAD + h[H_NREL] * 4 + h[H_SIZE] != n ||
	    (h[H_CODE] & 4095) || (h[H_FIXED] & 4095) ||
	    h[H_ENTRY] >= h[H_CODE] || h[H_CODE] > h[H_FIXED] ||
	    h[H_FIXED] > h[H_SIZE])
		return broken;
	p->rel = d + HEAD;
	p->nrel = h[H_NREL];
	p->image = p->rel + p->nrel * 4;
	p->size = h[H_SIZE];
	p->bss = h[H_BSS];
	p->entry = h[H_ENTRY];
	p->code = h[H_CODE];
	p->fixed = h[H_FIXED];
	p->heap = h[H_HEAP];
	for (i = 0; i < p->nrel; i++) {
		u32 at;

		memcpy(&at, p->rel + i * 4, 4);
		if (at > p->size - 4)
			return broken;
	}
	return NULL;
}

const char *opk_run(const u8 *d, u32 n, const struct store_app *a, int id)
{
	struct prog p;
	const char *bad = look_over(d, n, &p);

	if (bad)
		return bad;
	p.name = a->name;
	p.title = a->title;
	return proc_start(&p, id);
}
