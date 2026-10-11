#ifndef _ORVIX_UNISTD_H
#define _ORVIX_UNISTD_H
#include <stddef.h>
int   access(const char *path, int mode);
int   unlink(const char *path);
void  usleep(unsigned us);
int   isatty(int fd);
#define F_OK 0
#define R_OK 4
#define W_OK 2
#endif
