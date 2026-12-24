/* Orvix OS - pictures (picture.c) and what they are squeezed with
 * (inflate.c) */
#ifndef _ORVIX_PICTURE_H
#define _ORVIX_PICTURE_H

#include "include/orvix.h"

/* `more` hands over the next piece of input, or 0 at the end. `out` takes
 * what comes out and may say 0 for enough. Either stops it early. */
struct inflate_io {
	int (*more)(void *ctx, const u8 **p, const u8 **end);
	int (*out)(void *ctx, const u8 *p, u32 n);
	void *ctx;
};
/* 1 for a proper end, 0 for damage. */
int inflate(const struct inflate_io *io, int zlib);

/* Long jobs call this over and over, so that whoever started one can let
 * others have a turn. If it says 1, the job is not wanted any more. */
extern int (*work_pulse)(void);
extern int work_whole;		/* this part has to be finished though */
static inline int work_beat(void)
{
	return work_pulse && (work_pulse() & !work_whole);
}

/* A web server's gzip or deflate. 1 good, 0 damaged, 2 did not fit; *len
 * is how much of `dst` is good in every case. */
int gunzip(const u8 *src, u32 n, u8 *dst, u32 cap, u32 *len);

/* PNG, JPEG, GIF, WebP, BMP, TIFF, an icon, TGA, QOI or PNM: is it one, and
 * how big is it, the way up it is meant to be? */
int pic_size(const u8 *src, u32 n, int *w, int *h);

/* Decode into dst, tw by th and never bigger than the picture itself,
 * as alpha << 24 | red << 16 | green << 8 | blue with the alpha already
 * multiplied in. 1 if there is anything to show. */
int pic_decode(const u8 *src, u32 n, u32 *dst, int tw, int th, int *alpha);

/* A drawing in words, at any size; see-through where nothing is. The two
 * above know about these too. */
int is_svg(const u8 *d, u32 n);
int svg_size(const u8 *d, u32 n, int *w, int *h);
int svg_draw(const u8 *d, u32 n, u32 *px, int w, int h);

const char *pic_kind(const u8 *src, u32 n);	/* what people call it */

/* A GIF that moves. gif_open() says no to one that does not. */
struct gif_film {
	const u8 *src;
	u32 n, at, size;
	int w, h, frames;
	int undo, ux, uy, uw, uh;
	u8 *full, *kept;
};
int  gif_open(struct gif_film *g, const u8 *src, u32 n);
int  gif_step(struct gif_film *g, u32 *px);	/* draws; how long, in ms */
void gif_close(struct gif_film *g);

/* For the decoders: rows of RGBA go in at the picture's own size, and what
 * comes out is shrunk to fit. Set up by pic_decode(). */
struct pic_out {
	int sw, sh, tw, th, y;
	u32 *dst;
	u32 *line, *acc;		/* tw * 4 each */
	int alpha;
	/* Given what is stored, four to a pixel, to make RGBA of. */
	void (*map)(void *ctx, u8 *px, int n, int comps);
	void *ctx;
};
int  pic_begin(struct pic_out *o, u32 *dst, int tw, int th);
void pic_end(struct pic_out *o);
/* A JPEG as it is stored, whichever way up: how many parts to a colour. */
int  pic_comps(const u8 *s, u32 n, int *w, int *h);
int  pic_jpeg(const u8 *src, u32 n, u32 *dst, int tw, int th,
	      void (*map)(void *, u8 *, int, int), void *ctx);
void pic_row(struct pic_out *o, const u8 *rgba);
int  png_decode(const u8 *src, u32 n, struct pic_out *o);
int  webp_size(const u8 *s, u32 n, u32 *w, u32 *h);
int  webp_decode(const u8 *s, u32 n, struct pic_out *o);
int  more_size(const u8 *s, u32 n, u32 *w, u32 *h);	/* picmore.c */
int  more_decode(const u8 *s, u32 n, struct pic_out *o);
const char *more_kind(const u8 *s, u32 n);
int  tiff_turn(const u8 *s, u32 n);

/* The other way round (pngout.c): 0x00RRGGBB pixels to a PNG in dst, which
 * png_room() bytes are always enough for. The length, or 0. */
u32 png_room(int w, int h);
u32 png_encode(const u32 *px, int w, int h, u8 *dst, u32 cap);

#endif
