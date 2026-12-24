/* Orvix OS - work that is done a bit at a time: see co.h */
#include "co.h"
#include "picture.h"

#define CO_STACK (96 * 1024)
#define CO_MARK  0x0c0ffee0u

struct co {
	u32 *sp, *back;		/* where it is, and where whoever runs it is */
	u32 *stack;
	void (*fn)(void *);
	void *arg;
	u32 until;
	int done, stop, whole;
};

static struct co *now;

/* Leave the one, go on with the other. What the compiler expects to find
 * again is on the stack that is left. */
void co_switch(u32 **from, u32 *to);
__asm__(
	".text\n"
	".globl co_switch\n"
	"co_switch:\n"
	"	movl 4(%esp), %eax\n"
	"	movl 8(%esp), %edx\n"
	"	pushl %ebp\n"
	"	pushl %ebx\n"
	"	pushl %esi\n"
	"	pushl %edi\n"
	"	movl %esp, (%eax)\n"
	"	movl %edx, %esp\n"
	"	popl %edi\n"
	"	popl %esi\n"
	"	popl %ebx\n"
	"	popl %ebp\n"
	"	ret\n");

static void begin(void)
{
	struct co *c = now;

	c->fn(c->arg);
	c->done = 1;
	co_switch(&c->sp, c->back);
	for (;;)		/* nobody comes back here */
		;
}

/* What work_beat() asks. */
static int beat(void)
{
	struct co *c = now;

	if (!c->stop && (s32)(timer_ms() - c->until) >= 0)
		co_switch(&c->sp, c->back);
	return c->stop;
}

struct co *co_new(void (*fn)(void *), void *arg)
{
	struct co *c = kcalloc(1, sizeof(*c));
	u32 *sp;

	if (!c)
		return NULL;
	c->stack = big_alloc(CO_STACK);
	if (!c->stack) {
		kfree(c);
		return NULL;
	}
	c->stack[0] = CO_MARK;
	c->fn = fn;
	c->arg = arg;
	/* As if it had been left just before its first line, with the stack
	 * the way a call leaves it. */
	sp = c->stack + CO_STACK / 4 - 8;
	*--sp = 0;
	*--sp = (u32)begin;
	*--sp = 0;
	*--sp = 0;
	*--sp = 0;
	*--sp = 0;
	c->sp = sp;
	return c;
}

int co_run(struct co *c, u32 ms)
{
	int (*was)(void) = work_pulse, whole = work_whole;
	struct co *outer = now;

	if (c->done)
		return 1;
	c->until = timer_ms() + ms;
	now = c;
	work_pulse = beat;
	work_whole = c->whole;
	co_switch(&c->back, c->sp);
	c->whole = work_whole;
	work_whole = whole;
	work_pulse = was;
	now = outer;
	if (c->stack[0] != CO_MARK)
		panic("co: a job ran off the end of its stack");
	return c->done;
}

void co_end(struct co *c)
{
	if (!c)
		return;
	c->stop = 1;
	while (!co_run(c, 1000))
		;
	big_free(c->stack, CO_STACK);
	kfree(c);
}
