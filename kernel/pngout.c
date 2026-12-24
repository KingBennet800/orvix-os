/* Orvix OS - writing a PNG
 *
 * picture.c reads them; this is the other way round, for Paint. Every
 * line is stored as its difference from the one above, which turns a
 * drawing mostly into zeros, and then squeezed with the fixed Huffman
 * code. Repeats are only looked for one byte back and one line back:
 * that is where a drawing has them, and it needs no tables.
 */
#include "picture.h"

struct sink {
	u8 *p;
	u32 n, cap;
	u32 bits, count;
};

static void byte(struct sink *s, u32 v)
{
	if (s->n < s->cap)
		s->p[s->n] = (u8)v;
	s->n++;
}

static void be32(struct sink *s, u32 v)
{
	byte(s, v >> 24);
	byte(s, v >> 16);
	byte(s, v >> 8);
	byte(s, v);
}

static void put(struct sink *s, u32 v, u32 n)
{
	s->bits |= v << s->count;
	s->count += n;
	while (s->count >= 8) {
		byte(s, s->bits);
		s->bits >>= 8;
		s->count -= 8;
	}
}

/* Huffman codes go in with their first bit first. */
static void code(struct sink *s, u32 v, u32 n)
{
	u32 r = 0, i;

	for (i = 0; i < n; i++)
		r |= ((v >> i) & 1) << (n - 1 - i);
	put(s, r, n);
}

static void symbol(struct sink *s, u32 v)
{
	if (v < 144)
		code(s, 0x30 + v, 8);
	else if (v < 256)
		code(s, 0x190 + v - 144, 9);
	else if (v < 280)
		code(s, v - 256, 7);
	else
		code(s, 0xc0 + v - 280, 8);
}

/* `len` from 3 to 258, `back` up to 32768. */
static void copy(struct sink *s, u32 len, u32 back)
{
	u32 e = 0, v = len - 3;

	if (len == 258) {
		symbol(s, 285);
	} else {
		while (v >= 8u << e)
			e++;
		symbol(s, 257 + e * 4 + (v >> e));
		put(s, v & ((1u << e) - 1), e);
	}
	v = back - 1;
	for (e = 0; v >= 4u << e; )
		e++;
	code(s, e * 2 + (v >> e), 5);
	put(s, v & ((1u << e) - 1), e);
}

static u32 begin(struct sink *s, const char *kind)
{
	be32(s, 0);
	while (*kind)
		byte(s, (u8)*kind++);
	return s->n - 4;
}

static void finish(struct sink *s, u32 at)
{
	u32 len = s->n - at - 4, c = ~0u, i, k;

	if (s->n > s->cap)
		return;				/* said at the end */
	for (i = at; i < s->n; i++) {
		c ^= s->p[i];
		for (k = 0; k < 8; k++)
			c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1)));
	}
	for (k = 0; k < 4; k++)
		s->p[at - 4 + k] = (u8)(len >> (24 - k * 8));
	be32(s, ~c);
}

/* The byte at `i` of the picture as it goes into the squeezer. */
static u32 at(const u32 *px, u32 w, u32 i)
{
	u32 line = w * 3 + 1, y = i / line, x = i % line, sh;

	if (!x)
		return y ? 2 : 0;		/* "the line above" */
	x--;
	sh = 16 - x % 3 * 8;
	px += y * w + x / 3;
	return ((*px >> sh) - (y ? *(px - w) >> sh : 0)) & 255;
}

u32 png_room(int w, int h)
{
	u32 n = (u32)(w * 3 + 1) * (u32)h;

	return n + n / 8 + 128;
}

/* 0x00RRGGBB pixels into dst; the length, or 0 if it did not fit. */
u32 png_encode(const u32 *px, int w, int h, u8 *dst, u32 cap)
{
	static const u8 magic[8] = { 137, 'P', 'N', 'G', 13, 10, 26, 10 };
	struct sink s = { dst, 0, cap, 0, 0 };
	u32 line = (u32)w * 3 + 1, total = line * (u32)h;
	u32 a = 1, b = 0, i, mark;

	if (w <= 0 || h <= 0 || w > 4096 || h > 4096)
		return 0;
	for (i = 0; i < 8; i++)
		byte(&s, magic[i]);
	mark = begin(&s, "IHDR");
	be32(&s, (u32)w);
	be32(&s, (u32)h);
	be32(&s, 0x08020000);			/* 8 bits of red, green, blue */
	byte(&s, 0);
	finish(&s, mark);

	mark = begin(&s, "IDAT");
	byte(&s, 0x78);
	byte(&s, 0x01);
	put(&s, 1, 1);
	put(&s, 1, 2);
	for (i = 0; i < total; ) {
		u32 best = 0, back = 1, d, k;

		for (d = 1; d <= line && i >= d; d += line - 1) {
			for (k = 0; k < 258 && i + k < total; k++)
				if (at(px, (u32)w, i + k) !=
				    at(px, (u32)w, i + k - d))
					break;
			if (k > best) {
				best = k;
				back = d;
			}
			if (best == 258)
				break;
		}
		if (best < 3)
			best = 1;
		for (k = 0; k < best; k++) {
			a += at(px, (u32)w, i + k);
			if (a >= 65521)
				a -= 65521;
			b += a;
			if (b >= 65521)
				b -= 65521;
		}
		if (best > 1)
			copy(&s, best, back);
		else
			symbol(&s, at(px, (u32)w, i));
		i += best;
	}
	symbol(&s, 256);
	if (s.count)
		put(&s, 0, 8 - s.count);
	be32(&s, b << 16 | a);
	finish(&s, mark);
	finish(&s, begin(&s, "IEND"));
	return s.n <= cap ? s.n : 0;
}
