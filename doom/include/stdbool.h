#ifndef _ORVIX_STDBOOL_H
#define _ORVIX_STDBOOL_H
/* doomtype.h defines its own `boolean`, and which way it defines it
 * turns on __bool_true_false_are_defined -- the macro a real <stdbool.h>
 * sets. Without it, doomtype.h writes `typedef enum { false = 0, ... }`
 * with `false` already a macro expanding to 0, and the compiler reports
 * a numeric constant where it wanted an identifier. */
#define bool  _Bool
#define true  1
#define false 0
#define __bool_true_false_are_defined 1
#endif
