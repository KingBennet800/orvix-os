/* Orvix OS - COM1 serial console (mirrors kernel output for debugging) */
#include "include/orvix.h"

#define COM1 0x3f8

static int serial_ok;

void serial_init(void)
{
	outb(COM1 + 1, 0x00);	/* interrupts off                   */
	outb(COM1 + 3, 0x80);	/* enable divisor latch             */
	outb(COM1 + 0, 0x03);	/* 115200 / 3 = 38400 baud          */
	outb(COM1 + 1, 0x00);
	outb(COM1 + 3, 0x03);	/* 8 bits, no parity, one stop bit  */
	outb(COM1 + 2, 0xc7);	/* FIFO on, cleared, 14-byte thresh */
	outb(COM1 + 4, 0x0b);	/* RTS/DSR set, OUT2 on             */

	/* Loopback test: if nothing comes back there is no UART here. */
	outb(COM1 + 4, 0x1e);
	outb(COM1 + 0, 0xae);
	serial_ok = (inb(COM1 + 0) == 0xae);
	outb(COM1 + 4, 0x0b);
}

void serial_putc(char c)
{
	int spin = 0;

	if (!serial_ok)
		return;
	if (c == '\n')
		serial_putc('\r');
	while (!(inb(COM1 + 5) & 0x20) && spin++ < 100000)
		;
	outb(COM1, (u8)c);
}

void serial_puts(const char *s)
{
	while (*s)
		serial_putc(*s++);
}
