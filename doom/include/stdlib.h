#ifndef _ORVIX_STDLIB_H
#define _ORVIX_STDLIB_H
#include <stddef.h>
void  *malloc(size_t n);
void  *calloc(size_t n, size_t sz);
void  *realloc(void *p, size_t n);
void   free(void *p);
__attribute__((noreturn)) void exit(int code);
__attribute__((noreturn)) void abort(void);
int    atoi(const char *s);
long   atol(const char *s);
double atof(const char *s);
long   strtol(const char *s, char **end, int base);
int    abs(int v);
char  *getenv(const char *name);
void   qsort(void *base, size_t n, size_t sz,
	     int (*cmp)(const void *, const void *));
int    system(const char *cmd);
#define RAND_MAX 32767
#endif
