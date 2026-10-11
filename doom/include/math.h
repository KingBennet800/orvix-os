#ifndef _ORVIX_MATH_H
#define _ORVIX_MATH_H
/* Doom's only live floating point is one fabs() in v_video.c; the tan()
 * and sin() in r_main.c sit inside #if 0, because the tables they would
 * have built are shipped precomputed in tables.c. */
double fabs(double x);
double sqrt(double x);
double sin(double x);
double cos(double x);
double tan(double x);
double pow(double b, double e);
#define M_PI 3.14159265358979323846
#endif
