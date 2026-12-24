/* Orvix OS - work that is done a bit at a time (co.c)
 *
 * There is one loop and no threads. Drawing a page can take a second all
 * the same, so it gets a stack of its own and is left and gone back to
 * wherever it happens to be. */
#ifndef _ORVIX_CO_H
#define _ORVIX_CO_H

#include "include/orvix.h"

struct co;

struct co *co_new(void (*fn)(void *arg), void *arg);	/* NULL: no room */
int  co_run(struct co *c, u32 ms);	/* for about that long; 1: finished */
void co_end(struct co *c);		/* gives up on it if it is not */

#endif
