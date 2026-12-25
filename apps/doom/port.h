/* Orvix OS - between Doom's engine and sdk/orvix.h. GPL-2. */
#ifndef DOOM_PORT_H
#define DOOM_PORT_H

struct ox_api;
extern const struct ox_api *ox;

/* snd.c */
void snd_init(void);
void snd_more(void);			/* keep the card in sound */

#endif
