/* The few functions a C compiler takes for granted. */
#include "orvix.h"

void *memset(void *d, int c, unsigned n)
{
	unsigned char *p = d;

	while (n--)
		*p++ = (unsigned char)c;
	return d;
}

void *memcpy(void *d, const void *s, unsigned n)
{
	return memmove(d, s, n);
}

void *memmove(void *d, const void *s, unsigned n)
{
	unsigned char *a = d;
	const unsigned char *b = s;

	if (a < b)
		while (n--)
			*a++ = *b++;
	else
		while (n--)
			a[n] = b[n];
	return d;
}

int memcmp(const void *a, const void *b, unsigned n)
{
	const unsigned char *x = a, *y = b;

	for (; n--; x++, y++)
		if (*x != *y)
			return *x - *y;
	return 0;
}

unsigned strlen(const char *s)
{
	unsigned n = 0;

	while (s[n])
		n++;
	return n;
}

int strcmp(const char *a, const char *b)
{
	while (*a && *a == *b)
		a++, b++;
	return (unsigned char)*a - (unsigned char)*b;
}
