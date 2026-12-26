/* Orvix OS - sound (sound.c) */
#ifndef _ORVIX_SOUND_H
#define _ORVIX_SOUND_H

#include "include/orvix.h"

/* Samples as they are in a file. */
struct sound_wave {
	const u8 *data;
	u32 frames, rate;
	int channels, bits;
	volatile u32 at;		/* the frame it is at */
	volatile int playing;
	u32 part, step, whole;		/* the mixer's */
	/* If it is made while it plays: `data` has room for `ring` frames, a
	 * power of two, and goes round. Those before `ready` are there. */
	u32 ring;
	volatile u32 ready;
};

enum { SND_HELLO, SND_NOTICE, SND_ERROR, SND_SNAP, SND_TRASH, SND_TICK };

void sound_init(void);
void sound_tick(void);
int  sound_ready(void);			/* there is more than a speaker */
const char *sound_card(void);
void sound_play(int what);
void sound_note(u32 hz, u32 after_ms, u32 ms, int percent, int soft);
void sound_tone(u32 hz);
/* Sound as it is being made, 16 bits left and right: played after what was
 * given before. How many frames are waiting then, or -1 for no card. NULL
 * lets go of all of it. */
#define STREAM 8192u
int  sound_stream(const s16 *pcm, u32 frames, u32 rate);
void sound_wave(struct sound_wave *w);
int  is_wave(const u8 *d, u32 n);
int  wave_read(const u8 *d, u32 n, struct sound_wave *w);

#endif
