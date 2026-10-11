/* Orvix OS - minimal formatted output */
#include "include/orvix.h"
#include <stdarg.h>

struct sink {
	char  *buf;		/* NULL => write straight to the console */
	size_t size;
	size_t len;
};

static void emit(struct sink *s, char c)
{
	if (s->buf) {
		if (s->len + 1 < s->size)
			s->buf[s->len] = c;
	} else {
		/* Through the console, not at the VGA text buffer.
		 *
		 * Which console that is changes several times during a
		 * boot -- VGA text, then the framebuffer, then whichever
		 * Terminal window is running a command -- and writing
		 * straight to VGA means every kprintf lands in an 80x25
		 * text buffer that nothing is displaying. The symptom is
		 * a command that produces its whole output on the serial
		 * line and nothing at all on screen. */
		console_putc(c);
	}
	s->len++;
}

static void emit_pad(struct sink *s, char c, int n)
{
	while (n-- > 0)
		emit(s, c);
}

static int u64_to_str(char *out, u64 v, unsigned base, int upper)
{
	const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
	char tmp[24];
	int n = 0, i;

	if (v == 0)
		tmp[n++] = '0';
	while (v) {
		tmp[n++] = digits[v % base];
		v /= base;
	}
	for (i = 0; i < n; i++)
		out[i] = tmp[n - 1 - i];
	out[n] = '\0';
	return n;
}

int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
	struct sink s = { buf, size, 0 };
	char num[32];

	for (; *fmt; fmt++) {
		int left = 0, zero = 0, width = 0, longs = 0, neg = 0;
		int prec = -1;			/* -1 == not given */
		int len, pad;
		u64 uv = 0;
		const char *str;
		char conv;

		if (*fmt != '%') {
			emit(&s, *fmt);
			continue;
		}
		fmt++;

		for (;;) {			/* flags */
			if (*fmt == '-')      { left = 1; fmt++; }
			else if (*fmt == '0') { zero = 1; fmt++; }
			else break;
		}
		while (*fmt >= '0' && *fmt <= '9')	/* width */
			width = width * 10 + (*fmt++ - '0');

		/* Precision. On an integer it is a minimum number of digits,
		 * zero-padded on the left; on a string it is a maximum
		 * length. Doom builds its font lump names with "%.3d", and
		 * without this the format fell through to the default case
		 * and emitted the characters "%.3" -- so every glyph it
		 * looked up was called STCFN%.3 and none of them existed. */
		if (*fmt == '.') {
			fmt++;
			prec = 0;
			if (*fmt == '*') {
				prec = va_arg(ap, int);
				fmt++;
			} else {
				while (*fmt >= '0' && *fmt <= '9')
					prec = prec * 10 + (*fmt++ - '0');
			}
			if (prec < 0)
				prec = -1;
		}

		while (*fmt == 'l') { longs++; fmt++; }
		while (*fmt == 'h') fmt++;

		conv = *fmt;
		if (!conv)
			break;

		switch (conv) {
		case 'c':
			num[0] = (char)va_arg(ap, int);
			num[1] = '\0';
			str = num;
			len = 1;
			goto output;

		case 's':
			str = va_arg(ap, const char *);
			if (!str)
				str = "(null)";
			len = (int)strlen(str);
			/* On a string, precision is a maximum rather than a
			 * minimum, and the string need not be terminated
			 * within it. */
			if (prec >= 0 && prec < len)
				len = prec;
			goto output;

		case 'd':
		case 'i': {
			s64 sv = (longs >= 2) ? va_arg(ap, s64)
					      : (s64)va_arg(ap, s32);
			if (sv < 0) { neg = 1; uv = (u64)(-sv); }
			else        { uv = (u64)sv; }
			len = u64_to_str(num, uv, 10, 0);
			str = num;
			break;
		}
		case 'u':
			uv = (longs >= 2) ? va_arg(ap, u64)
					  : (u64)va_arg(ap, u32);
			len = u64_to_str(num, uv, 10, 0);
			str = num;
			break;

		case 'x':
		case 'X':
			uv = (longs >= 2) ? va_arg(ap, u64)
					  : (u64)va_arg(ap, u32);
			len = u64_to_str(num, uv, 16, conv == 'X');
			str = num;
			break;

		case 'p':
			uv = (u64)(u32)va_arg(ap, void *);
			emit(&s, '0');
			emit(&s, 'x');
			len = u64_to_str(num, uv, 16, 0);
			pad = 8 - len;
			emit_pad(&s, '0', pad);
			while (*num)
				emit(&s, *(char *)num), memmove(num, num + 1, strlen(num));
			continue;

		case '%':
			emit(&s, '%');
			continue;

		default:
			emit(&s, '%');
			emit(&s, conv);
			continue;
		}

		/* numeric output with sign, zero- or space-padding
		 *
		 * Precision comes first and is a minimum number of digits:
		 * "%.3d" of 7 is "007". Width is applied around whatever
		 * that produced, and an explicit precision turns the '0'
		 * flag off, because the zeros are already accounted for.
		 */
		{
			int zeros = (prec > len) ? prec - len : 0;

			if (prec >= 0)
				zero = 0;

			pad = width - len - zeros - neg;
			if (!left && zero) {
				if (neg)
					emit(&s, '-');
				emit_pad(&s, '0', pad);
			} else if (!left) {
				emit_pad(&s, ' ', pad);
				if (neg)
					emit(&s, '-');
			} else if (neg) {
				emit(&s, '-');
			}
			emit_pad(&s, '0', zeros);
			while (*str)
				emit(&s, *str++);
			if (left)
				emit_pad(&s, ' ', pad);
		}
		continue;

output:
		pad = width - len;
		if (!left)
			emit_pad(&s, zero ? '0' : ' ', pad);
		while (len--)
			emit(&s, *str++);
		if (left)
			emit_pad(&s, ' ', pad);
	}

	if (s.buf && s.size)
		s.buf[(s.len < s.size) ? s.len : s.size - 1] = '\0';
	return (int)s.len;
}

int snprintf(char *buf, size_t size, const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf, size, fmt, ap);
	va_end(ap);
	return n;
}

void kprintf(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(NULL, 0, fmt, ap);
	va_end(ap);
}

void kputs(const char *s)
{
	console_puts(s);
	console_putc('\n');
}

void panic(const char *fmt, ...)
{
	va_list ap;

	cli();
	/* Whatever owns the console may be exactly what has just failed,
	 * so panic takes the screen back first and draws on the
	 * framebuffer directly -- a window that needs an event loop to
	 * appear is no use once the event loop is the thing that died. */
	console_panic_mode();
	console_puts("\n*** ORVIX KERNEL PANIC ***\n");
	va_start(ap, fmt);
	vsnprintf(NULL, 0, fmt, ap);
	va_end(ap);
	console_puts("\nSystem halted.\n");
	fb_flush();
	for (;;)
		hlt();
}
