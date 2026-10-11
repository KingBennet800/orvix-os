/* Orvix OS - freestanding string/memory primitives */
#include "include/orvix.h"

void *memset(void *d, int c, size_t n)
{
	u8 *p = d;
	while (n--)
		*p++ = (u8)c;
	return d;
}

void *memcpy(void *d, const void *s, size_t n)
{
	u8 *dp = d;
	const u8 *sp = s;
	while (n--)
		*dp++ = *sp++;
	return d;
}

void *memmove(void *d, const void *s, size_t n)
{
	u8 *dp = d;
	const u8 *sp = s;

	if (dp == sp || n == 0)
		return d;
	if (dp < sp) {
		while (n--)
			*dp++ = *sp++;
	} else {
		dp += n;
		sp += n;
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
