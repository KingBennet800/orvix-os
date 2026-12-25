/* The few functions a C compiler takes for granted. */
#include "orvix.h"

void *memset(void *d, int c, unsigned n)
{
	void *to = d;
	unsigned words = n / 4;

	__asm__ volatile("rep stosl" : "+D"(to), "+c"(words)
			 : "a"((unsigned char)c * 0x01010101u) : "memory");
	n &= 3;
	__asm__ volatile("rep stosb" : "+D"(to), "+c"(n)
			 : "a"(c) : "memory");
	return d;
}

void *memcpy(void *d, const void *s, unsigned n)
{
	void *to = d;
	unsigned words = n / 4;

	__asm__ volatile("rep movsl" : "+D"(to), "+S"(s), "+c"(words)
			 :: "memory");
	n &= 3;
	__asm__ volatile("rep movsb" : "+D"(to), "+S"(s), "+c"(n)
			 :: "memory");
	return d;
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
