#ifndef _ORVIX_STDIO_H
#define _ORVIX_STDIO_H
#include <stddef.h>
#include <stdarg.h>

/* Files, as far as Doom is concerned.
 *
 * The engine opens exactly one thing that matters -- the WAD -- and it
 * is not a file on this machine: it lives in a region of the disk past
 * the volume, or in memory where the UEFI loader left it. So FILE is a
 * cursor over whatever wadsrc.c is reading from, and the handful of
 * other opens the engine attempts (config files, savegames, demos) fail
 * cleanly and are handled by code that already copes with them failing.
 */
typedef struct _ORVIX_FILE FILE;

extern FILE *stdout;
extern FILE *stderr;
extern FILE *stdin;

#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define EOF (-1)
#define BUFSIZ 1024

FILE  *fopen(const char *path, const char *mode);
int    fclose(FILE *f);
size_t fread(void *buf, size_t size, size_t n, FILE *f);
size_t fwrite(const void *buf, size_t size, size_t n, FILE *f);
int    fseek(FILE *f, long off, int whence);
long   ftell(FILE *f);
void   rewind(FILE *f);
int    feof(FILE *f);
int    ferror(FILE *f);
int    fflush(FILE *f);
int    remove(const char *path);
int    rename(const char *from, const char *to);

int    printf(const char *fmt, ...);
int    fprintf(FILE *f, const char *fmt, ...);
int    vfprintf(FILE *f, const char *fmt, va_list ap);
int    vprintf(const char *fmt, va_list ap);
int    sprintf(char *buf, const char *fmt, ...);
int    snprintf(char *buf, size_t n, const char *fmt, ...);
int    vsnprintf(char *buf, size_t n, const char *fmt, va_list ap);
int    sscanf(const char *s, const char *fmt, ...);
int    puts(const char *s);
int    putchar(int c);
int    fputs(const char *s, FILE *f);
int    fputc(int c, FILE *f);
int    fgetc(FILE *f);
char  *fgets(char *buf, int n, FILE *f);

#endif
