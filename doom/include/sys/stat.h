#ifndef _ORVIX_SYS_STAT_H
#define _ORVIX_SYS_STAT_H
#include <sys/types.h>
struct stat { off_t st_size; mode_t st_mode; };
int stat(const char *path, struct stat *st);
int mkdir(const char *path, mode_t mode);
#define S_ISDIR(m) (0)
#define S_IFMT  0170000
#define S_IFDIR 0040000
#endif
