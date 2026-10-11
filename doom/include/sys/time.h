#ifndef _ORVIX_SYS_TIME_H
#define _ORVIX_SYS_TIME_H
struct timeval  { long tv_sec, tv_usec; };
struct timezone { int tz_minuteswest, tz_dsttime; };
int gettimeofday(struct timeval *tv, struct timezone *tz);
#endif
