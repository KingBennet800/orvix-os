/* Orvix OS - the file an application from the store comes in
 *
 * "OPK3", eight numbers, and then, packed: the places in the image that need
 * to be told where it went, and the image, which is code, then what never
 * changes, then what does. tools/mkpkg.py makes them. In "OPK2", from before
 * Orvix 2.4, nothing is packed.
 *
 * Nothing here says who made it. store.c has compared the whole file with
 * the list in Orvix before it gets this far, and the list is what decides.
 * It is read as if that had not happened all the same.
 */
#include "gui.h"
#include "proc.h"
#include "picture.h"
#include "store.h"
#include "../sdk/orvix.h"

enum { H_API, H_SIZE, H_BSS, H_ENTRY, H_CODE, H_FIXED, H_HEAP, H_NREL,
       H_COUNT };
#define HEAD    (4 + H_COUNT * 4u)
#define MOST    (8u << 20)		/* of image, and of heap */

struct room {
	const u8 *in, *end;
	u8 *out;
	u32 left;
};

static int more(void *ctx, const u8 **p, const u8 **end)
{
	struct room *r = ctx;

	*p = r->in;
	*end = r->end;
	r->in = r->end;
	return *p < *end;
}

static int out(void *ctx, const u8 *p, u32 n)
{
	struct room *r = ctx;

	if (n > r->left)
		return 0;
	memcpy(r->out, p, n);
	r->out += n;
	r->left -= n;
	return 1;
}

/* zlib ends with a sum of what was packed: Adler-32, the high byte first. */
static int adds_up(const u8 *p, u32 n, const u8 *end)
{
	u32 a = 1, b = 0, k;

	while (n) {
		k = n < 5000 ? n : 5000;	/* before b can overflow */
		n -= k;
		while (k--) {
			a += *p++;
			b += a;
		}
		a %= 65521;
		b %= 65521;
	}
	return end[0] == b >> 8 && end[1] == (b & 255) && end[2] == a >> 8 &&
	       end[3] == (a & 255);
}

/* What was packed, in *big, which is *bytes of memory. */
static const char *look_over(const u8 *d, u32 n, struct prog *p, u8 **big,
			     u32 *bytes)
{
	static const char broken[] = "Its file is damaged.";
	u32 h[H_COUNT], i;

	if (n < HEAD || (memcmp(d, "OPK2", 4) && memcmp(d, "OPK3", 4)))
		return broken;
	memcpy(h, d + 4, sizeof(h));
	if (h[H_API] < 2 || h[H_API] > OX_API)
		return "It was made for another version of Orvix.";
	if (h[H_SIZE] < 4 || h[H_SIZE] > MOST || h[H_BSS] > MOST ||
	    h[H_SIZE] + h[H_BSS] > MOST || h[H_HEAP] < 4096 ||
	    h[H_HEAP] > MOST || h[H_NREL] > MOST / 4 ||
	    (h[H_CODE] & 4095) || (h[H_FIXED] & 4095) ||
	    h[H_ENTRY] >= h[H_CODE] || h[H_CODE] > h[H_FIXED] ||
	    h[H_FIXED] > h[H_SIZE])
		return broken;
	p->rel = d + HEAD;
	p->nrel = h[H_NREL];
	if (d[3] == '3') {
		struct room r = { d + HEAD, d + n, NULL, 0 };
		const struct inflate_io io = { more, out, &r };

		*bytes = r.left = p->nrel * 4 + h[H_SIZE];
		*big = r.out = big_alloc(*bytes);
		if (!*big)
			return "There is not enough memory.";
		if (!inflate(&io, 1) || r.left || n < HEAD + 4 ||
		    !adds_up(*big, *bytes, d + n - 4))
			return broken;
		p->rel = *big;
	} else if (HEAD + p->nrel * 4 + h[H_SIZE] != n) {
		return broken;
	}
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
	u8 *big = NULL;
	u32 bytes = 0;
	const char *bad = look_over(d, n, &p, &big, &bytes);

	if (!bad) {
		p.name = a->name;
		p.title = a->title;
		bad = proc_start(&p, id);
	}
	if (big)
		big_free(big, bytes);
	return bad;
}
