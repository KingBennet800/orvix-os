/* Orvix OS - the clipboard: one piece of text, for every application */
#include "gui.h"

#define CLIP_MAX (256 * 1024)

static char *text;
static int len;

int clip_set(const char *s, int n)
{
	char *t;

	if (n <= 0 || n > CLIP_MAX)
		return 0;
	t = kmalloc((size_t)n + 1);
	if (!t)
		return 0;
	memcpy(t, s, (size_t)n);
	t[n] = '\0';
	if (text)
		kfree(text);
	text = t;
	len = n;
	return 1;
}

const char *clip_get(int *n)
{
	*n = len;
	return text ? text : "";
}

/* For a field that holds one line: what comes before the first line end,
 * without anything that cannot be typed. */
int clip_line(char *out, int room)
{
	const char *s = text ? text : "";
	int n = 0;

	for (; *s && *s != '\n' && n < room - 1; s++)
		if (*s >= ' ' && *s < 0x7f)
			out[n++] = *s;
	out[n] = '\0';
	return n;
}
