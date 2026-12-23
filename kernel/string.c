/* Orvix OS - freestanding string/memory primitives */
#include "include/orvix.h"

/* Four bytes at a time, eight times over. Not "rep movs": a processor that
 * is being interpreted, as in UTM SE, takes that a step at a time, and goes
 * six times faster through this than through a loop of bytes. */
void fill32(u32 *d, u32 v, u32 n)
{
	for (; n >= 8; n -= 8, d += 8) {
		d[0] = v; d[1] = v; d[2] = v; d[3] = v;
		d[4] = v; d[5] = v; d[6] = v; d[7] = v;
	}
	while (n--)
		*d++ = v;
}

void copy32(u32 *d, const u32 *s, u32 n)
{
	for (; n >= 8; n -= 8, d += 8, s += 8) {
		d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3];
		d[4] = s[4]; d[5] = s[5]; d[6] = s[6]; d[7] = s[7];
	}
	while (n--)
		*d++ = *s++;
}

void *memset(void *d, int c, size_t n)
{
	u8 *p = d;

	if (n >= 16) {
		while ((u32)p & 3) {
			*p++ = (u8)c;
			n--;
		}
		fill32((u32 *)p, (u8)c * 0x01010101u, n / 4);
		p += n & ~3u;
		n &= 3;
	}
	while (n--)
		*p++ = (u8)c;
	return d;
}

void *memcpy(void *d, const void *s, size_t n)
{
	u8 *dp = d;
	const u8 *sp = s;

	if (n >= 16) {
		while ((u32)dp & 3) {
			*dp++ = *sp++;
			n--;
		}
		copy32((u32 *)dp, (const u32 *)sp, n / 4);
		dp += n & ~3u;
		sp += n & ~3u;
		n &= 3;
	}
	while (n--)
		*dp++ = *sp++;
	return d;
}

/* Each word is read before anything is written over it, whichever way the
 * two overlap, as long as they are at least a word apart. */
void *memmove(void *d, const void *s, size_t n)
{
	u8 *dp = d;
	const u8 *sp = s;

	if (dp == sp || n == 0)
		return d;
	if (dp < sp) {
		if ((u32)(sp - dp) >= 4)
			for (; n >= 4; n -= 4, dp += 4, sp += 4)
				*(u32 *)dp = *(const u32 *)sp;
		while (n--)
			*dp++ = *sp++;
	} else {
		dp += n;
		sp += n;
		if ((u32)(dp - sp) >= 4)
			while (n >= 4) {
				dp -= 4;
				sp -= 4;
				n -= 4;
				*(u32 *)dp = *(const u32 *)sp;
			}
		while (n--)
			*--dp = *--sp;
	}
	return d;
}

int memcmp(const void *a, const void *b, size_t n)
{
	const u8 *x = a, *y = b;
	while (n--) {
		if (*x != *y)
			return (int)*x - (int)*y;
		x++; y++;
	}
	return 0;
}

size_t strlen(const char *s)
{
	size_t n = 0;
	while (s[n])
		n++;
	return n;
}

int strcmp(const char *a, const char *b)
{
	while (*a && *a == *b) {
		a++; b++;
	}
	return (int)(u8)*a - (int)(u8)*b;
}

int strncmp(const char *a, const char *b, size_t n)
{
	while (n && *a && *a == *b) {
		a++; b++; n--;
	}
	if (!n)
		return 0;
	return (int)(u8)*a - (int)(u8)*b;
}

static char lower(char c)
{
	return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

int strcasecmp(const char *a, const char *b)
{
	while (*a && lower(*a) == lower(*b)) {
		a++; b++;
	}
	return (int)(u8)lower(*a) - (int)(u8)lower(*b);
}

char *strcpy(char *d, const char *s)
{
	char *r = d;
	while ((*d++ = *s++))
		;
	return r;
}

/* Bounded copy that always terminates.
 *
 * This is what the kernel actually wants everywhere, and it used to be
 * called strncpy() -- which it is not. Real strncpy() copies up to n
 * bytes and leaves the result unterminated when the source is at least
 * that long. The difference went unnoticed for as long as the only
 * caller was Orvix's own code, written around the safe behaviour, and
 * then cost an afternoon the first time real C was linked in: Doom
 * stores lump names in char[8], so "TEXTURE1" came back as "TEXTURE"
 * and every eight-character lump in the WAD vanished.
 *
 * Both now exist, each under the right name. */
char *strzcpy(char *d, const char *s, size_t n)
{
	size_t i = 0;

	for (; i + 1 < n && s[i]; i++)
		d[i] = s[i];
	if (n)
		d[i] = '\0';
	return d;
}

/* The C one, pad bytes, missing terminator and all. */
char *strncpy(char *d, const char *s, size_t n)
{
	size_t i = 0;

	for (; i < n && s[i]; i++)
		d[i] = s[i];
	for (; i < n; i++)
		d[i] = '\0';
	return d;
}

char *strchr(const char *s, int c)
{
	for (; *s; s++)
		if (*s == (char)c)
			return (char *)s;
	return (c == 0) ? (char *)s : NULL;
}

/* Case-insensitive substring search, for `pkg search`. */
const char *strstr_ci(const char *hay, const char *needle)
{
	size_t n = strlen(needle);
	size_t i;

	if (!n)
		return hay;
	for (; *hay; hay++) {
		for (i = 0; i < n; i++)
			if (lower(hay[i]) != lower(needle[i]))
				break;
		if (i == n)
			return hay;
	}
	return NULL;
}

int atoi(const char *s)
{
	int sign = 1, v = 0;

	while (*s == ' ' || *s == '\t')
		s++;
	if (*s == '-') { sign = -1; s++; }
	else if (*s == '+') s++;
	while (*s >= '0' && *s <= '9')
		v = v * 10 + (*s++ - '0');
	return v * sign;
}

/* Parse hex, with or without a 0x prefix. */
u32 strtoul16(const char *s)
{
	u32 v = 0;

	while (*s == ' ' || *s == '\t')
		s++;
	if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
		s += 2;
	for (;;) {
		char c = *s++;
		u32 d;

		if (c >= '0' && c <= '9')      d = (u32)(c - '0');
		else if (c >= 'a' && c <= 'f') d = (u32)(c - 'a' + 10);
		else if (c >= 'A' && c <= 'F') d = (u32)(c - 'A' + 10);
		else break;
		v = (v << 4) | d;
	}
	return v;
}
