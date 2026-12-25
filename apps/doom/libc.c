/* Orvix OS - the C library Doom expects, over sdk/orvix.h
 *
 * GPL-2, like everything in this folder but the game data.
 *
 * Files are the application's own (Apps/Doom), whole in memory while they
 * are open. What the engine prints goes to the serial port, a line at a
 * time.
 */
#include <stdarg.h>
#include <stddef.h>
#include "orvix.h"
#include "port.h"
#include <string.h>
#include <ctype.h>
#include <errno.h>

struct doom_file {
	int used, write;
	char name[32];
	unsigned char *data;
	size_t len, pos, cap;
};
#define _ORVIX_FILE doom_file
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

int errno;

/* ------------------------------------------------------------------ *
 * Memory. The engine takes all it wants at the beginning, and looks after
 * that by itself.
 * ------------------------------------------------------------------ */
void *malloc(size_t n) { return ox->alloc((int)(n ? n : 1)); }
void  free(void *p)    { ox->free(p); }
void *calloc(size_t n, size_t sz) { return malloc(n * sz); }

void *realloc(void *old, size_t n)
{
	void *p = malloc(n);

	if (p && old) {
		size_t had = ((ox_u32 *)old)[-3];	/* struct piece, run.c */

		memcpy(p, old, had < n ? had : n);
		free(old);
	}
	return p;
}

/* ------------------------------------------------------------------ *
 * Words
 * ------------------------------------------------------------------ */
int isdigit(int c)  { return c >= '0' && c <= '9'; }
int isupper(int c)  { return c >= 'A' && c <= 'Z'; }
int islower(int c)  { return c >= 'a' && c <= 'z'; }
int isalpha(int c)  { return isupper(c) || islower(c); }
int isalnum(int c)  { return isalpha(c) || isdigit(c); }
int isspace(int c)  { return c == ' ' || (c >= '\t' && c <= '\r'); }
int isprint(int c)  { return c >= 0x20 && c < 0x7f; }
int toupper(int c)  { return islower(c) ? c - 'a' + 'A' : c; }
int tolower(int c)  { return isupper(c) ? c - 'A' + 'a' : c; }
int abs(int v)      { return v < 0 ? -v : v; }

int strncmp(const char *a, const char *b, size_t n)
{
	for (; n && *a && *a == *b; n--)
		a++, b++;
	return n ? (unsigned char)*a - (unsigned char)*b : 0;
}

int strncasecmp(const char *a, const char *b, size_t n)
{
	for (; n && *a && tolower(*a) == tolower(*b); n--)
		a++, b++;
	return n ? tolower((unsigned char)*a) - tolower((unsigned char)*b) : 0;
}

int strcasecmp(const char *a, const char *b)
{
	return strncasecmp(a, b, (size_t)-1);
}

/* This one fills up with zeroes and does not always end in one. The names
 * in a WAD are like that. */
char *strncpy(char *d, const char *s, size_t n)
{
	size_t i;

	for (i = 0; i < n && s[i]; i++)
		d[i] = s[i];
	for (; i < n; i++)
		d[i] = 0;
	return d;
}

char *strcpy(char *d, const char *s) { return memcpy(d, s, strlen(s) + 1); }

char *strcat(char *d, const char *s)
{
	strcpy(d + strlen(d), s);
	return d;
}

char *strchr(const char *s, int c)
{
	for (; *s != (char)c; s++)
		if (!*s)
			return NULL;
	return (char *)s;
}

char *strrchr(const char *s, int c)
{
	const char *p = s + strlen(s);

	for (; *p != (char)c; p--)
		if (p == s)
			return NULL;
	return (char *)p;
}

char *strstr(const char *h, const char *n)
{
	size_t len = strlen(n);

	for (; *h || !len; h++)
		if (!strncmp(h, n, len))
			return (char *)h;
	return NULL;
}

char *strdup(const char *s)
{
	char *p = malloc(strlen(s) + 1);

	return p ? strcpy(p, s) : NULL;
}

char *strerror(int e) { (void)e; return "there is no such file"; }

int atoi(const char *s)
{
	int v = 0, neg;

	while (isspace(*s))
		s++;
	neg = *s == '-';
	if (*s == '-' || *s == '+')
		s++;
	while (isdigit(*s))
		v = v * 10 + *s++ - '0';
	return neg ? -v : v;
}

/* Only for a number, in tens or after 0x: "%d", "%i", "%x". */
int sscanf(const char *s, const char *fmt, ...)
{
	va_list ap;
	int v = 0, hex = strchr(fmt, 'x') != NULL, any = 0;

	if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
		s += 2, hex = 1;
	for (; isdigit(*s) || (hex && tolower(*s) >= 'a' && tolower(*s) <= 'f');
	     s++, any = 1)
		v = v * (hex ? 16 : 10) +
		    (isdigit(*s) ? *s - '0' : tolower(*s) - 'a' + 10);
	va_start(ap, fmt);
	if (any)
		*va_arg(ap, int *) = v;
	va_end(ap);
	return any;
}

char *getenv(const char *n) { (void)n; return NULL; }
int   system(const char *c) { (void)c; return -1; }

int vsnprintf(char *out, size_t size, const char *fmt, va_list ap)
{
	size_t n = 0;

#define PUTC(c) do { if (n + 1 < size) out[n] = (char)(c); n++; } while (0)
	for (; *fmt; fmt++) {
		char b[16];
		const char *s = b;
		int left = 0, zero = 0, width = 0, prec = -1, len, i;

		if (*fmt != '%') {
			PUTC(*fmt);
			continue;
		}
		for (fmt++; *fmt == '-' || *fmt == '0' || *fmt == '+' ||
			    *fmt == ' '; fmt++) {
			left |= *fmt == '-';
			zero |= *fmt == '0';
		}
		for (; isdigit(*fmt); fmt++)
			width = width * 10 + *fmt - '0';
		if (*fmt == '.')
			for (prec = 0, fmt++; isdigit(*fmt); fmt++)
				prec = prec * 10 + *fmt - '0';
		while (*fmt == 'l' || *fmt == 'h' || *fmt == 'z')
			fmt++;
		i = sizeof(b);
		switch (*fmt) {
		case 'd': case 'i': case 'u': case 'x': case 'X': case 'p': {
			unsigned v = va_arg(ap, unsigned), base =
				*fmt == 'x' || *fmt == 'X' || *fmt == 'p' ?
				16 : 10;
			int neg = (*fmt == 'd' || *fmt == 'i') && (int)v < 0;

			if (neg)
				v = -v;
			do {
				b[--i] = "0123456789abcdef"[v % base];
				v /= base;
			} while (v);
			if (zero && !left && prec < 0)
				prec = width - neg;
			while ((int)sizeof(b) - i < prec && i > 1)
				b[--i] = '0';
			if (neg)
				b[--i] = '-';
			s = b + i;
			len = (int)sizeof(b) - i;
			break;
		}
		case 'c':
			b[0] = (char)va_arg(ap, int);
			len = 1;
			break;
		case 's':
			s = va_arg(ap, const char *);
			if (!s)
				s = "(null)";
			for (len = 0; (prec < 0 || len < prec) && s[len]; len++)
				;
			break;
		case '\0':
			fmt--;
			/* fall through */
		default:
			b[0] = '%';
			len = 1;
		}
		for (i = len; !left && i < width; i++)
			PUTC(' ');
		for (i = 0; i < len; i++)
			PUTC(s[i]);
		for (i = len; left && i < width; i++)
			PUTC(' ');
	}
	if (size)
		out[n < size ? n : size - 1] = '\0';
	return (int)n;
}

int snprintf(char *out, size_t size, const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(out, size, fmt, ap);
	va_end(ap);
	return n;
}

/* ------------------------------------------------------------------ *
 * Files
 * ------------------------------------------------------------------ */
static FILE open_files[4];
static FILE console[2];
FILE *stdout = &console[0], *stderr = &console[1], *stdin;

#define ROOM (256 * 1024)		/* a saved game is less than 200 */

static const char *base_of(const char *path)
{
	const char *b = path, *p;

	for (p = path; *p; p++)
		if (*p == '/')
			b = p + 1;
	return b;
}

FILE *fopen(const char *path, const char *mode)
{
	const char *name = base_of(path);
	FILE *f = NULL;
	int i, n;

	for (i = 0; i < 4; i++)
		if (!open_files[i].used)
			f = &open_files[i];
	if (!f || !*name || strlen(name) >= sizeof(f->name))
		return NULL;
	memset(f, 0, sizeof(*f));
	f->write = mode[0] == 'w';
	/* The engine only asks whether it is there. */
	if (!f->write && !strcmp(name, "doom1.wad")) {
		f->used = 1;
		return f;
	}
	/* Is there one at all? */
	if (!f->write && ox->read(name, &i, 1) < 0) {
		errno = ENOENT;
		return NULL;
	}
	f->data = malloc(ROOM);
	if (!f->data)
		return NULL;
	f->cap = ROOM;
	if (!f->write) {
		n = ox->read(name, f->data, ROOM);
		f->len = n < 0 ? 0 : (size_t)n;
	}
	strcpy(f->name, name);
	f->used = 1;
	return f;
}

int fclose(FILE *f)
{
	int bad = 0;

	if (!f || !f->used)
		return -1;
	if (f->write && ox->write(f->name, f->data, (int)f->len) < 0)
		bad = -1;
	if (f->data)
		free(f->data);
	f->used = 0;
	return bad;
}

size_t fread(void *to, size_t size, size_t n, FILE *f)
{
	size_t want = size * n;

	if (!size || f->write)
		return 0;
	if (want > f->len - f->pos)
		want = f->len - f->pos;
	memcpy(to, f->data + f->pos, want);
	f->pos += want;
	return want / size;
}

static void console_out(const char *s, size_t n)
{
	static char line[200];
	static size_t at;

	while (n--) {
		char c = *s++;

		if (c != '\n' && at < sizeof(line) - 1) {
			line[at++] = c;
			continue;
		}
		line[at] = '\0';
		if (at)
			ox->log(line);
		at = 0;
	}
}

size_t fwrite(const void *from, size_t size, size_t n, FILE *f)
{
	size_t want = size * n;

	if (f == stdout || f == stderr) {
		console_out(from, want);
		return n;
	}
	if (!f->write || want > f->cap - f->pos)
		return 0;
	memcpy(f->data + f->pos, from, want);
	f->pos += want;
	if (f->pos > f->len)
		f->len = f->pos;
	return n;
}

int fseek(FILE *f, long off, int whence)
{
	long to = off + (whence == SEEK_CUR ? (long)f->pos :
			 whence == SEEK_END ? (long)f->len : 0);

	if (to < 0 || to > (long)f->len)
		return -1;
	f->pos = (size_t)to;
	return 0;
}

long ftell(FILE *f)  { return (long)f->pos; }
int  feof(FILE *f)   { return f->pos >= f->len; }
int  ferror(FILE *f) { (void)f; return 0; }
int  fflush(FILE *f) { (void)f; return 0; }
int  remove(const char *path) { return ox->remove(base_of(path)); }
int  mkdir(const char *path, mode_t mode) { (void)path; (void)mode; return 0; }

int rename(const char *from, const char *to)
{
	unsigned char *b = malloc(ROOM);
	int n, bad = -1;

	if (!b)
		return -1;
	n = ox->read(base_of(from), b, ROOM);
	if (n >= 0) {
		/* Not two of them at once: there may not be room. */
		ox->remove(base_of(from));
		bad = ox->write(base_of(to), b, n) < 0 ? -1 : 0;
	}
	free(b);
	return bad;
}

int vfprintf(FILE *f, const char *fmt, va_list ap)
{
	static char b[512];
	int n = vsnprintf(b, sizeof(b), fmt, ap);

	fwrite(b, 1, strlen(b), f);
	return n;
}

int fprintf(FILE *f, const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vfprintf(f, fmt, ap);
	va_end(ap);
	return n;
}

int printf(const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vfprintf(stdout, fmt, ap);
	va_end(ap);
	return n;
}

int puts(const char *s)  { return printf("%s\n", s); }
int putchar(int c)
{
	char b = (char)c;

	console_out(&b, 1);
	return c;
}
