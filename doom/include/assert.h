#ifndef _ORVIX_ASSERT_H
#define _ORVIX_ASSERT_H
void doom_assert_failed(const char *expr, const char *file, int line);
#ifdef NDEBUG
#define assert(x) ((void)0)
#else
#define assert(x) ((x) ? (void)0 : doom_assert_failed(#x, __FILE__, __LINE__))
#endif
#endif
