/* Orvix OS - the stack guard
 *
 * The compiler puts a secret number between a function's arrays and the
 * address it returns to, and looks at it again before returning. Something
 * that wrote past the end of an array to change where the function goes
 * back to has to have gone over the number, and does not know it.
 */
#include "include/orvix.h"
#include "net.h"

u32 __stack_chk_guard = 0x6f727678;

__attribute__((noreturn)) void __stack_chk_fail(void);
void __stack_chk_fail(void)
{
	panic("something wrote past the end of the stack, near %p",
	      __builtin_return_address(0));
}

/* Called by kmain only, which never returns: whoever is halfway through a
 * function while the number changes would think the worst. */
__attribute__((optimize("no-stack-protector"))) void guard_init(void)
{
	/* rng_u32 is protected itself, but starts and ends in here. */
	u32 v = rng_u32();

	/* A zero byte stops anything that copies text. */
	__stack_chk_guard = v & 0xffffff00u;
}
