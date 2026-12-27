/* Orvix OS - MP3 (mp3.c) */
#ifndef _ORVIX_MP3_H
#define _ORVIX_MP3_H

#include "include/orvix.h"

#define MP3_MOST 1152			/* frames of sound that one part has */

struct mp3_state;

struct mp3 {
	const u8 *d;			/* the file, which has to stay */
	u32 n;
	u32 rate, frames;		/* of sound: left and right */
	int channels, kbits;
	char title[64], artist[64];	/* UTF-8, or empty */

	u32 *part, parts;		/* where each starts */
	u32 each;			/* frames in one */
	u32 skip;			/* that are silence, at the start */
	u32 at;				/* the frame that comes next */
	u32 next;			/* the part that comes next */
	struct mp3_state *s, *aside;	/* one to play, one to look */
};

int  is_mp3(const u8 *d, u32 n);
int  mp3_open(struct mp3 *m, const u8 *d, u32 n);	/* 0 if it is not one */
void mp3_close(struct mp3 *m);
void mp3_seek(struct mp3 *m, u32 frame);
/* The next few frames, MP3_MOST at the most, 16 bits left and right. How
 * many that were: 0 at the end. */
u32  mp3_read(struct mp3 *m, s16 *out);
/* How loud it is there, to 32768. Leaves alone what is being read. */
int  mp3_loud(const struct mp3 *m, u32 frame);

/* mp3tab.c */
struct mp3_book { u16 at; u8 first, more; };
extern const u16 mp3_codes[];
extern const struct mp3_book mp3_books[34];
extern const u16 mp3_long[9][23];
extern const u8  mp3_short[9][14];
extern const u32 mp3_pow[1028], mp3_root[4];
extern const s32 mp3_window[257], mp3_alias[8][2];
extern const s32 mp3_cos36[18][18], mp3_cos12[6][6], mp3_shape[4][36];
extern const s32 mp3_half[31], mp3_place[7];

#endif
