/* Orvix OS - 8253/8254 programmable interval timer on IRQ0 */
#include "include/orvix.h"
#include "sound.h"

#define PIT_CH0  0x40
#define PIT_CMD  0x43
#define PIT_BASE 1193182u

static volatile u64 ticks;

static void on_tick(struct regs *r)
{
	(void)r;
	ticks++;
	sound_tick();
}

u64 timer_ticks(void) { return ticks; }
u32 timer_ms(void)    { return (u32)ticks * (1000 / TIMER_HZ); }

void sleep_ms(u32 ms)
{
	u64 target = ticks + ((u64)ms * TIMER_HZ + 999) / 1000;

	while (ticks < target)
		hlt();
}

void timer_init(void)
{
	u32 divisor = PIT_BASE / TIMER_HZ;

	outb(PIT_CMD, 0x36);			/* ch0, lo/hi, square wave */
	outb(PIT_CH0, (u8)(divisor & 0xff));
	outb(PIT_CH0, (u8)((divisor >> 8) & 0xff));
	irq_install(0, on_tick);
}
