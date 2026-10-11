/* Orvix OS - the PC speaker
 *
 * PIT channel 2 drives the speaker instead of an interrupt line. Load it
 * with a divisor in square-wave mode and the output pin oscillates at
 * 1193182 / divisor Hz; port 0x61 bits 0 and 1 gate that signal through
 * to the cone.
 */
#include "include/orvix.h"

#define PIT_FREQ 1193182u

static int sounding;

void beep_on(u32 hz)
{
	u32 div;

	if (hz < 20)
		hz = 20;
	if (hz > 20000)
		hz = 20000;
	div = PIT_FREQ / hz;
	if (div > 0xffff)
		div = 0xffff;
	if (div < 2)
		div = 2;

	outb(0x43, 0xb6);			/* ch2, mode 3, 16-bit */
	outb(0x42, (u8)(div & 0xff));
	outb(0x42, (u8)(div >> 8));

	/* Only touch the two gate bits: the rest of 0x61 belongs to the
	 * chipset and clobbering it has been known to wedge the NMI
	 * status latches. */
	outb(0x61, (u8)(inb(0x61) | 0x03));
	sounding = 1;
}

void beep_off(void)
{
	outb(0x61, (u8)(inb(0x61) & ~0x03));
	sounding = 0;
}

void beep(u32 hz, u32 ms)
{
	beep_on(hz);
	sleep_ms(ms);
	beep_off();
}

int beep_sounding(void) { return sounding; }
