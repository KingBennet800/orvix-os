/* Orvix OS - the C library Doom links against
 *
 * The engine is a hundred thousand lines of 1993 C written against a
 * hosted library on a machine with an operating system under it. Orvix
 * has no libc at all: the kernel's own code is built freestanding and
 * uses a dozen string functions it wrote itself. This file is the gap
 * between the two, and it is deliberately the only place that gap is
 * bridged -- the kernel does not grow a libc, the engine is not edited.
 *
 * Three things here are not what they look like:
 *
 *   malloc    is a bump allocator over one large arena, with free() a
 *             no-op except for the most recent block. Doom allocates
 *             nothing dynamically after startup: Z_Init takes one slab
 *             and does all its own allocation inside it with the zone
 *             allocator, which is the whole reason that allocator
 *             exists. So the simplest thing that works really does work.
 *
 *   FILE      is a cursor over the WAD, which is not a file. The engine
 *             opens the WAD, reads the directory, then seeks and reads
 *             lumps for the rest of the run; kernel/wadsrc.c serves all
 *             of that from a disk region or from memory. Every other
 *             open -- the config file, savegames, demos -- fails, and
 *             the engine already handles those failing because they
 *             routinely do not exist on a fresh install.
 *
 *   printf    goes to the serial line, not to the screen. The Doom
 *             window shows the game; its startup chatter is a log, and
 *             a log belongs where the rest of the boot log goes.
 *
 * The kernel's own string and formatting routines are reused where the
 * semantics match exactly. They are declared here rather than included,
 * because kernel/include/orvix.h cannot be read from inside Doom's
 * include path -- that is the point of the separation.
 */
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>

/* ---- what the kernel provides ---- */
/* Shared with the kernel rather than duplicated.
 *
 * The kernel already has these and they mean exactly the same thing on
 * both sides -- including strncpy(), which is the real one that pads
 * without terminating, because Doom's eight-character lump names depend
 * on that. Defining them twice would put two copies in one image and
 * the linker would refuse the build, which is the right answer: there
 * should only be one of each. */
extern void  *memset(void *d, int c, size_t n);
extern void  *memcpy(void *d, const void *s, size_t n);
extern void  *memmove(void *d, const void *s, size_t n);
extern int    memcmp(const void *a, const void *b, size_t n);
extern size_t strlen(const char *s);
extern int    strcmp(const char *a, const char *b);
extern int    strncmp(const char *a, const char *b, size_t n);
extern int    strcasecmp(const char *a, const char *b);
extern char  *strcpy(char *d, const char *s);
extern char  *strncpy(char *d, const char *s, size_t n);
extern char  *strchr(const char *s, int c);
extern int    atoi(const char *s);
extern int    snprintf(char *buf, size_t n, const char *fmt, ...);

extern void  serial_putc(char c);
extern void  serial_puts(const char *s);
extern int   vsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
extern void *kmalloc(size_t n);
extern void  kfree(void *p);
extern void *palloc_contig(unsigned int frames);
extern unsigned int mem_free_kb(void);
extern unsigned int timer_ms(void);
extern void  sleep_ms(unsigned int ms);

extern int   wad_present(void);
extern unsigned int wad_size(void);
extern int   wad_read(unsigned int off, void *dst, unsigned int len);
extern const char *wad_name(void);

/* The window the game runs in; see kernel/doomapp.c. */
extern void  doom_request_quit(void);

int errno;

/* ================================================================== *
 * Memory
 *
 * One arena, taken from the kernel heap at first use. Doom's own zone
 * allocator then subdivides the slab it asks for here, so this sees a
 * few dozen allocations in total and never a free that matters.
 * ================================================================== */
/* Doom's zone allocator wants six megabytes in one piece, and the
 * screen buffer another one. The kernel heap is four megabytes in
 * total, so this cannot come from kmalloc(): it is taken as physical
 * frames instead, which paging_init() has already identity-mapped, so
 * the physical address is usable as it stands.
 *
 * Sized from what is actually free rather than fixed, because Orvix is
 * meant to run on a machine with 64 MB in it, and a fixed ten would be
 * a sixth of that. */
#define ARENA_MIN  (8u * 1024 * 1024)
#define ARENA_MAX  (16u * 1024 * 1024)
#define PAGE_BYTES 4096u

static unsigned char *arena;
static size_t arena_used;
static size_t arena_size;
static size_t last_off = (size_t)-1;	/* so free() can undo one block */

static int arena_init(void)
{
	unsigned int want;

	if (arena)
		return 1;

	/* Leave the system half of what is free; Doom takes the rest. */
	want = mem_free_kb() * 1024u / 2u;
	if (want > ARENA_MAX) want = ARENA_MAX;
	if (want < ARENA_MIN) want = ARENA_MIN;

	for (;;) {
		arena = palloc_contig(want / PAGE_BYTES);
		if (arena)
			break;
		if (want <= ARENA_MIN)
			return 0;
		want -= 1024u * 1024u;	/* try a megabyte less */
	}

	arena_size = want;
	arena_used = 0;
	return 1;
}

void *malloc(size_t n)
{
	unsigned char *p;

	if (!arena_init())
		return NULL;

	n = (n + 15u) & ~15u;		/* 16-byte aligned, always */
	if (n == 0)
		n = 16;
	if (arena_used + n > arena_size)
		return NULL;

	p = arena + arena_used;
	last_off = arena_used;
	arena_used += n;
	return p;
}

void free(void *p)
{
	/* The one case worth handling: freeing the block just allocated,
	 * which is what a failed-then-retried allocation looks like. */
	if (p && arena && (unsigned char *)p == arena + last_off) {
		arena_used = last_off;
		last_off = (size_t)-1;
	}
}

void *calloc(size_t n, size_t sz)
{
	size_t total = n * sz;
	unsigned char *p = malloc(total);
	size_t i;

	if (p)
		for (i = 0; i < total; i++)
			p[i] = 0;
	return p;
}

void *realloc(void *old, size_t n)
{
	unsigned char *p = malloc(n);
	unsigned char *o = old;
	size_t i;

	/* Without block sizes there is no way to know how much to copy,
	 * so copy up to the new size and rely on the caller only ever
	 * growing -- which is the only way the engine uses it. */
	if (p && o)
		for (i = 0; i < n; i++)
			p[i] = o[i];
	return p;
}

/* ================================================================== *
 * Strings and memory
 * ================================================================== */
static int lower(int c)
{
	return (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c;
}

int strncasecmp(const char *a, const char *b, size_t n)
{
	while (n && *a && lower((unsigned char)*a) == lower((unsigned char)*b)) {
		a++; b++; n--;
	}
	if (!n)
		return 0;
	return lower((unsigned char)*a) - lower((unsigned char)*b);
}

/* The real strncpy, not the safe-looking thing that is often written in
 * its place: copies at most n bytes, pads with NULs, and does NOT
 * terminate when the source is n or longer. Doom relies on exactly that
 * for its eight-character lump names, which are padded rather than
 * terminated -- getting this wrong turns TEXTURE1 into TEXTURE and
 * loses every full-width lump in the WAD. */
char *strcat(char *d, const char *s)
{
	char *out = d;

	while (*d)
		d++;
	while ((*d++ = *s++))
		;
	return out;
}

char *strncat(char *d, const char *s, size_t n)
{
	char *out = d;

	while (*d)
		d++;
	while (n-- && *s)
		*d++ = *s++;
	*d = '\0';
	return out;
}

char *strrchr(const char *s, int c)
{
	const char *found = NULL;

	for (; *s; s++)
		if (*s == (char)c)
			found = s;
	if (c == 0)
		return (char *)s;
	return (char *)found;
}

char *strstr(const char *h, const char *n)
{
	size_t len = strlen(n);

	if (!len)
		return (char *)h;
	for (; *h; h++)
		if (strncmp(h, n, len) == 0)
			return (char *)h;
	return NULL;
}

char *strdup(const char *s)
{
	size_t n = strlen(s) + 1;
	char *p = malloc(n);

	if (p)
		memcpy(p, s, n);
	return p;
}

char *strerror(int e)
{
	switch (e) {
	case 2:  return "no such file";
	case 5:  return "I/O error";
	case 12: return "out of memory";
	case 22: return "invalid argument";
	case 28: return "no space left";
	default: return "error";
	}
}

/* ================================================================== *
 * Character classes
 * ================================================================== */
int isdigit(int c)  { return c >= '0' && c <= '9'; }
int isupper(int c)  { return c >= 'A' && c <= 'Z'; }
int islower(int c)  { return c >= 'a' && c <= 'z'; }
int isalpha(int c)  { return isupper(c) || islower(c); }
int isalnum(int c)  { return isalpha(c) || isdigit(c); }
int isspace(int c)  { return c == ' ' || (c >= '\t' && c <= '\r'); }
int isprint(int c)  { return c >= 0x20 && c < 0x7f; }
int ispunct(int c)  { return isprint(c) && !isalnum(c) && c != ' '; }
int isxdigit(int c) { return isdigit(c) || (lower(c) >= 'a' && lower(c) <= 'f'); }
int toupper(int c)  { return islower(c) ? c - 'a' + 'A' : c; }
int tolower(int c)  { return lower(c); }

/* ================================================================== *
 * Numbers
 * ================================================================== */
long strtol(const char *s, char **end, int base)
{
	long v = 0;
	int neg = 0;

	while (isspace((unsigned char)*s))
		s++;
	if (*s == '-') { neg = 1; s++; }
	else if (*s == '+') s++;

	if ((base == 0 || base == 16) && s[0] == '0' &&
	    (s[1] == 'x' || s[1] == 'X')) {
		s += 2;
		base = 16;
	} else if (base == 0) {
		base = (s[0] == '0') ? 8 : 10;
	}

	for (;;) {
		int d;

		if (isdigit((unsigned char)*s))
			d = *s - '0';
		else if (isalpha((unsigned char)*s))
			d = lower((unsigned char)*s) - 'a' + 10;
		else
			break;
		if (d >= base)
			break;
		v = v * base + d;
		s++;
	}
	if (end)
		*end = (char *)s;
	return neg ? -v : v;
}

long atol(const char *s) { return strtol(s, NULL, 10); }

double atof(const char *s)
{
	double v = 0.0, frac = 0.1;
	int neg = 0;

	while (isspace((unsigned char)*s))
		s++;
	if (*s == '-') { neg = 1; s++; }
	else if (*s == '+') s++;

	while (isdigit((unsigned char)*s))
		v = v * 10.0 + (*s++ - '0');
	if (*s == '.') {
		s++;
		while (isdigit((unsigned char)*s)) {
			v += (double)(*s++ - '0') * frac;
			frac *= 0.1;
		}
	}
	return neg ? -v : v;
}

int abs(int v) { return v < 0 ? -v : v; }

char *getenv(const char *name)
{
	/* There is no environment. The engine asks for HOME and DOOMWADDIR
	 * to find a WAD on a filesystem; Orvix's WAD is not on one. */
	(void)name;
	return NULL;
}

int system(const char *cmd)
{
	(void)cmd;
	return -1;
}

/* Insertion sort. The engine sorts exactly one thing -- a few hundred
 * sprite frames at startup -- so the n^2 is invisible and the code is
 * a quarter the size of a quicksort. */
void qsort(void *base, size_t n, size_t sz,
	   int (*cmp)(const void *, const void *))
{
	unsigned char *a = base;
	size_t i, j;

	for (i = 1; i < n; i++) {
		for (j = i; j > 0; j--) {
			unsigned char *x = a + (j - 1) * sz;
			unsigned char *y = a + j * sz;
			size_t k;

			if (cmp(x, y) <= 0)
				break;
			for (k = 0; k < sz; k++) {
				unsigned char t = x[k];

				x[k] = y[k];
				y[k] = t;
			}
		}
	}
}

/* ================================================================== *
 * Floating point
 *
 * Doom's live floating point is one fabs() in v_video.c and the odd
 * constant; the trigonometry in r_main.c sits inside #if 0 because the
 * tables it would build are shipped precomputed in tables.c. These are
 * here so the engine links, and are correct rather than fast.
 * ================================================================== */
double fabs(double x) { return x < 0 ? -x : x; }

double sqrt(double x)
{
	double r;
	int i;

	if (x <= 0.0)
		return 0.0;
	/* Newton-Raphson from a rough start. Converges to double
	 * precision in well under twenty iterations for any input the
	 * engine produces. */
	r = x > 1.0 ? x : 1.0;
	for (i = 0; i < 24; i++)
		r = 0.5 * (r + x / r);
	return r;
}

/* Taylor series, argument reduced into [-pi, pi]. */
static double sin_core(double x)
{
	double term = x, sum = x;
	int i;

	for (i = 1; i < 12; i++) {
		term *= -x * x / (double)((2 * i) * (2 * i + 1));
		sum += term;
	}
	return sum;
}

double sin(double x)
{
	const double two_pi = 6.28318530717958647692;

	while (x >  3.14159265358979323846) x -= two_pi;
	while (x < -3.14159265358979323846) x += two_pi;
	return sin_core(x);
}

double cos(double x) { return sin(x + 1.57079632679489661923); }

double tan(double x)
{
	double c = cos(x);

	return c == 0.0 ? 0.0 : sin(x) / c;
}

/* Only ever called with small integer exponents. */
double pow(double b, double e)
{
	double r = 1.0;
	int n = (int)e;

	if (n < 0) {
		for (; n < 0; n++)
			r /= b;
	} else {
		for (; n > 0; n--)
			r *= b;
	}
	return r;
}

/* ================================================================== *
 * Time
 *
 * Milliseconds since boot is all the engine really wants; the calendar
 * functions exist because savegame headers carry a timestamp.
 * ================================================================== */
typedef long time_t;

struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year,
		tm_wday, tm_yday, tm_isdst; };

struct timeval  { long tv_sec, tv_usec; };
struct timezone { int tz_minuteswest, tz_dsttime; };

time_t time(time_t *t)
{
	time_t v = (time_t)(timer_ms() / 1000u);

	if (t)
		*t = v;
	return v;
}

struct tm *localtime(const time_t *t)
{
	static struct tm tm;
	long secs = t ? *t : 0;

	tm.tm_sec  = (int)(secs % 60);
	tm.tm_min  = (int)((secs / 60) % 60);
	tm.tm_hour = (int)((secs / 3600) % 24);
	tm.tm_mday = 1;
	tm.tm_mon  = 0;
	tm.tm_year = 70;
	tm.tm_wday = 0;
	tm.tm_yday = 0;
	tm.tm_isdst = 0;
	return &tm;
}

int gettimeofday(struct timeval *tv, struct timezone *tz)
{
	unsigned int ms = timer_ms();

	(void)tz;
	if (tv) {
		tv->tv_sec = (long)(ms / 1000u);
		tv->tv_usec = (long)((ms % 1000u) * 1000u);
	}
	return 0;
}

void usleep(unsigned us) { sleep_ms(us / 1000u ? us / 1000u : 1u); }

/* ================================================================== *
 * Files
 *
 * The WAD is the only thing here that can actually be opened. It is not
 * a file on any filesystem: kernel/wadsrc.c serves it out of a region of
 * the disk past the volume, or out of memory where the UEFI loader left
 * it. So a FILE is a cursor over that, and a name is matched loosely --
 * the engine builds paths like "./DOOM1.WAD" and "/usr/share/..." while
 * looking for an IWAD, and any of them should find the one WAD there is.
 *
 * Everything else fails to open. That is not a gap: the config file,
 * savegames and demos are all things the engine already copes with not
 * existing, because on a fresh install they do not.
 * ================================================================== */
struct _ORVIX_FILE {
	int  used;
	int  is_wad;
	int  is_console;	/* stdout / stderr */
	unsigned int pos;
	unsigned int len;
};

/* Defined before <stdio.h> is pulled in, so the typedef in the header
 * names a complete type here and an opaque one everywhere else. */
#include <stdio.h>

static struct _ORVIX_FILE console_out = { 1, 0, 1, 0, 0 };
static struct _ORVIX_FILE console_err = { 1, 0, 1, 0, 0 };
static struct _ORVIX_FILE wad_handle;

FILE *stdout = &console_out;
FILE *stderr = &console_err;
FILE *stdin  = NULL;

/* Does this path name the WAD? Compared on the last path component
 * only, case-insensitively, because the engine tries a dozen
 * directories and the directory part never means anything here. */
static int names_wad(const char *path)
{
	const char *base = path, *p;

	for (p = path; *p; p++)
		if (*p == '/' || *p == '\\')
			base = p + 1;

	if (!wad_present())
		return 0;
	if (strcasecmp(base, wad_name()) == 0)
		return 1;
	/* The engine also tries the standard IWAD names outright. */
	return strcasecmp(base, "doom1.wad") == 0 ||
	       strcasecmp(base, "doom.wad") == 0 ||
	       strcasecmp(base, "doomu.wad") == 0;
}

FILE *fopen(const char *path, const char *mode)
{
	/* Read-only, always: there is nowhere to write to. */
	if (mode && (mode[0] == 'w' || mode[0] == 'a')) {
		errno = 13;			/* EACCES */
		return NULL;
	}
	if (!names_wad(path)) {
		errno = 2;			/* ENOENT */
		return NULL;
	}
	if (wad_handle.used) {
		/* One at a time is enough: the engine opens the WAD once
		 * and keeps the handle for the whole run. */
		errno = 5;
		return NULL;
	}
	wad_handle.used = 1;
	wad_handle.is_wad = 1;
	wad_handle.is_console = 0;
	wad_handle.pos = 0;
	wad_handle.len = wad_size();
	return &wad_handle;
}

int fclose(FILE *f)
{
	if (f && f->is_wad)
		f->used = 0;
	return 0;
}

size_t fread(void *buf, size_t size, size_t n, FILE *f)
{
	unsigned int want, got;

	if (!f || !f->is_wad || !size || !n)
		return 0;
	want = (unsigned int)(size * n);
	if (f->pos >= f->len)
		return 0;
	got = (f->len - f->pos < want) ? f->len - f->pos : want;
	if (wad_read(f->pos, buf, got) < 0)
		return 0;
	f->pos += got;
	return got / size;
}

size_t fwrite(const void *buf, size_t size, size_t n, FILE *f)
{
	/* Writing to stdout or stderr is the only write that happens. */
	if (f && f->is_console) {
		const char *p = buf;
		size_t i, total = size * n;

		for (i = 0; i < total; i++)
			serial_putc(p[i]);
		return n;
	}
	return 0;
}

int fseek(FILE *f, long off, int whence)
{
	long base;

	if (!f || !f->is_wad)
		return -1;
	switch (whence) {
	case SEEK_SET: base = 0;             break;
	case SEEK_CUR: base = (long)f->pos;  break;
	default:       base = (long)f->len;  break;
	}
	if (base + off < 0)
		return -1;
	f->pos = (unsigned int)(base + off);
	return 0;
}

long  ftell(FILE *f)   { return (f && f->is_wad) ? (long)f->pos : -1; }
void  rewind(FILE *f)  { if (f) f->pos = 0; }
int   feof(FILE *f)    { return (!f || !f->is_wad) ? 1 : (f->pos >= f->len); }
int   ferror(FILE *f)  { (void)f; return 0; }
int   fflush(FILE *f)  { (void)f; return 0; }
int   remove(const char *path)  { (void)path; errno = 2; return -1; }
int   rename(const char *a, const char *b) { (void)a; (void)b; errno = 2; return -1; }
int   access(const char *path, int mode) { (void)mode; return names_wad(path) ? 0 : -1; }
int   unlink(const char *path)  { (void)path; return -1; }
int   isatty(int fd)            { (void)fd; return 0; }
int   mkdir(const char *p, unsigned int m) { (void)p; (void)m; return -1; }

struct stat { int st_size; unsigned int st_mode; };

int stat(const char *path, struct stat *st)
{
	if (!names_wad(path))
		return -1;
	if (st) {
		st->st_size = (int)wad_size();
		st->st_mode = 0;
	}
	return 0;
}

/* ================================================================== *
 * Formatted output
 *
 * All of it goes down the serial line. The window shows the game; the
 * engine's startup chatter is a log, and it belongs with the rest of
 * the boot log where it can be read after the fact.
 * ================================================================== */
static void emit_str(const char *s)
{
	serial_puts(s);
}

int vfprintf(FILE *f, const char *fmt, va_list ap)
{
	static char buf[1024];
	int n;

	(void)f;
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	emit_str(buf);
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

int vprintf(const char *fmt, va_list ap) { return vfprintf(stdout, fmt, ap); }

int printf(const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vfprintf(stdout, fmt, ap);
	va_end(ap);
	return n;
}

int sprintf(char *buf, const char *fmt, ...)
{
	va_list ap;
	int r;

	/* Unbounded by definition, and the engine only uses it on fixed
	 * buffers it has already sized. 4 KiB is well past anything it
	 * formats. */
	va_start(ap, fmt);
	r = vsnprintf(buf, 4096, fmt, ap);
	va_end(ap);
	return r;
}

int puts(const char *s)
{
	emit_str(s);
	serial_putc('\n');
	return 0;
}

int putchar(int c)       { serial_putc((char)c); return c; }
int fputs(const char *s, FILE *f) { (void)f; emit_str(s); return 0; }
int fputc(int c, FILE *f) { (void)f; serial_putc((char)c); return c; }
int fgetc(FILE *f)        { (void)f; return EOF; }
char *fgets(char *b, int n, FILE *f) { (void)b; (void)n; (void)f; return NULL; }

/* Enough of sscanf for what the engine asks of it: "%d", "%i", "%x",
 * "%s" and literal characters. It parses the config file and a couple
 * of command-line arguments, nothing more. */
int sscanf(const char *s, const char *fmt, ...)
{
	va_list ap;
	int filled = 0;

	va_start(ap, fmt);
	for (; *fmt; fmt++) {
		if (isspace((unsigned char)*fmt)) {
			while (isspace((unsigned char)*s))
				s++;
			continue;
		}
		if (*fmt != '%') {
			if (*s != *fmt)
				break;
			s++;
			continue;
		}

		fmt++;
		while (isspace((unsigned char)*s))
			s++;

		switch (*fmt) {
		case 'd': case 'i': {
			char *end;
			long v = strtol(s, &end, *fmt == 'i' ? 0 : 10);

			if (end == s)
				goto done;
			*va_arg(ap, int *) = (int)v;
			s = end;
			filled++;
			break;
		}
		case 'x': {
			char *end;
			long v = strtol(s, &end, 16);

			if (end == s)
				goto done;
			*va_arg(ap, unsigned int *) = (unsigned int)v;
			s = end;
			filled++;
			break;
		}
		case 's': {
			char *out = va_arg(ap, char *);

			if (!*s)
				goto done;
			while (*s && !isspace((unsigned char)*s))
				*out++ = *s++;
			*out = '\0';
			filled++;
			break;
		}
		case '%':
			if (*s != '%')
				goto done;
			s++;
			break;
		default:
			goto done;
		}
	}
done:
	va_end(ap);
	return filled;
}

/* ================================================================== *
 * Leaving
 *
 * The engine calls exit() from its quit menu and from I_Error. Neither
 * can return into the caller -- by then the engine's own stack frame is
 * gone -- so this tells the window to close itself and then parks. The
 * window manager notices on its next tick.
 * ================================================================== */
void doom_assert_failed(const char *expr, const char *file, int line)
{
	printf("doom: assertion failed: %s at %s:%d\n", expr, file, line);
	doom_request_quit();
	for (;;)
		__asm__ volatile("hlt");
}

void exit(int code)
{
	printf("doom: exit(%d)\n", code);
	doom_request_quit();
	for (;;)
		__asm__ volatile("hlt");
}

void abort(void)
{
	printf("doom: abort\n");
	doom_request_quit();
	for (;;)
		__asm__ volatile("hlt");
}
