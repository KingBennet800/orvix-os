/* Orvix OS - decimal numbers (dec.c) */
#ifndef _ORVIX_DEC_H
#define _ORVIX_DEC_H

#include "include/orvix.h"

/* m * 10^e, with at most twelve digits in m and no zeros at its end.
 * `bad` is what dividing by nothing gives, and it stays bad. */
struct dec {
	s64 m;
	int e;
	int bad;
};

#define DEC_DIGITS 12
#define DEC_TEXT   32		/* room enough for any of them, written out */

struct dec dec_int(int v);
struct dec dec_add(struct dec a, struct dec b);
struct dec dec_sub(struct dec a, struct dec b);
struct dec dec_mul(struct dec a, struct dec b);
struct dec dec_div(struct dec a, struct dec b);
struct dec dec_round(struct dec a, int places);	/* after the point */
int        dec_cmp(struct dec a, struct dec b);	/* -1, 0 or 1 */

/* Digits with or without a point, no sign. Returns where it stopped,
 * which is `s` if there was no number there. */
const char *dec_parse(const char *s, struct dec *out);
void        dec_text(struct dec a, char *out);	/* DEC_TEXT bytes */
/* The same in no more than `room` characters, with fewer decimals if that
 * is what it takes, and #### if not even that is enough. */
void        dec_fit(struct dec a, char *out, int room);

#endif
