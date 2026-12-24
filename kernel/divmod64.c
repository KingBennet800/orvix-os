/* Orvix OS - 64-bit integer division helpers
 *
 * A 32-bit target has no 64-bit divide instruction, so GCC emits calls to
 * these libgcc routines. Providing them here keeps the kernel free of any
 * dependency on a 32-bit libgcc.a being installed on the build host.
 *
 * Plain restoring binary long division: 64 iterations, shifts by constants
 * only, so GCC never needs a shift helper to implement it either.
 */
#include "include/orvix.h"

u64 __udivmoddi4(u64 n, u64 d, u64 *rem)
{
	u64 q = 0, r = 0;
	int i;

	if (d == 0) {			/* undefined; return something tame */
		if (rem)
			*rem = 0;
		return ~0ull;
	}

	for (i = 0; i < 64; i++) {
		r = (r << 1) | (n >> 63);
		n <<= 1;
		q <<= 1;
		if (r >= d) {
			r -= d;
			q |= 1;
		}
	}

	if (rem)
		*rem = r;
	return q;
}

u64 __udivdi3(u64 a, u64 b)
{
	return __udivmoddi4(a, b, NULL);
}

u64 __umoddi3(u64 a, u64 b)
{
	u64 r;

	__udivmoddi4(a, b, &r);
	return r;
}

s64 __divdi3(s64 a, s64 b)
{
	int neg = 0;
	u64 q;

	if (a < 0) { a = -a; neg ^= 1; }
	if (b < 0) { b = -b; neg ^= 1; }
	q = __udivmoddi4((u64)a, (u64)b, NULL);
	return neg ? -(s64)q : (s64)q;
}

s64 __moddi3(s64 a, s64 b)
{
	int neg = (a < 0);
	u64 r;

	if (a < 0) a = -a;
	if (b < 0) b = -b;
	__udivmoddi4((u64)a, (u64)b, &r);
	return neg ? -(s64)r : (s64)r;
}

s64 __divmoddi4(s64 a, s64 b, s64 *rem)
{
	s64 q = __divdi3(a, b);

	*rem = a - q * b;
	return q;
}
