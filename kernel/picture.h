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

/* A web server's gzip or deflate. 1 good, 0 damaged, 2 did not fit; *len
 * is how much of `dst` is good in every case. */
int gunzip(const u8 *src, u32 n, u8 *dst, u32 cap, u32 *len);

/* PNG, JPEG or GIF: is it one, and how big is it? */
int pic_size(const u8 *src, u32 n, int *w, int *h);

/* Decode into dst, tw by th and never bigger than the picture itself,
 * as alpha << 24 | red << 16 | green << 8 | blue with the alpha already
 * multiplied in. 1 if there is anything to show. */
int pic_decode(const u8 *src, u32 n, u32 *dst, int tw, int th, int *alpha);

/* The other way round (pngout.c): 0x00RRGGBB pixels to a PNG in dst, which
 * png_room() bytes are always enough for. The length, or 0. */
u32 png_room(int w, int h);
u32 png_encode(const u32 *px, int w, int h, u8 *dst, u32 cap);

#endif
