/* Orvix OS - unpacking the kernel; see unzip.S
 *
 * The kernel's own inflate.c does the work. What it wants from the kernel
 * is a little memory, and here is that.
 */
#include "../kernel/inflate.c"

extern u32 stream_len, stream_out, stream_sum;
extern const u8 stream[];

static u8 room[sizeof(struct inf)];

void *kmalloc(size_t n) { return n <= sizeof(room) ? room : NULL; }
void kfree(void *p) { (void)p; }

void *memset(void *p, int c, size_t n)
{
	void *to = p;

	__asm__ volatile("rep stosb" : "+D"(to), "+c"(n) : "a"(c) : "memory");
	return p;
}

void *memcpy(void *p, const void *q, size_t n)
{
	void *to = p;

	__asm__ volatile("rep movsb" : "+D"(to), "+S"(q), "+c"(n) : :
			 "memory");
	return p;
}

/* By now there may be no text screen, so the serial port hears of it too. */
static void give_up(void)
{
	const char *s = "Orvix is damaged on this disk, and cannot start.";
	volatile u16 *t = (volatile u16 *)0xb8000;

	for (; *s; s++) {
		*t++ = (u16)(0x4f00 | *s);
		outb(0x3f8, (u8)*s);
	}
	for (;;)
		__asm__ volatile("hlt");
}

void unzip(void)
{
	u8 *out = (u8 *)KERNEL_BASE;
	u32 n = 0, a = 1, b = 0, i, k;

	if (gunzip(stream, stream_len, out, stream_out, &n) != 1 ||
	    n != stream_out)
		give_up();
	for (i = 0; i < n; a %= 65521, b %= 65521)
		for (k = 0; k < 5000 && i < n; k++) {
			a += out[i++];
			b += a;
		}
	if ((b << 16 | a) != stream_sum)
		give_up();
}
