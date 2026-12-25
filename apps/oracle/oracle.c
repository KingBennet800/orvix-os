/* A ball that knows. */
#include "kit.h"

static const char *const say_[24] = { "Yes", "No", "Of course", "Not at all",
	"Ask again\nlater", "Without\na doubt", "Better not", "Looks\ngood",
	"Very\nunlikely", "Most\nlikely", "I would\nnot bet\non it", "Count\n"
	"on it", "Who can\nsay?", "Only on\nTuesdays", "If you\ntry hard",
	"Ask your\nmother", "Yes, but\nslowly", "Not today", "The signs\nsay yes",
	"The signs\nsay no", "Sleep\non it", "You know\nit already", "Why not?",
	"Definitely\nmaybe" };
static int what = -1, t = 60, deg;

static void act(int k)
{
	int last = what;

	if (k != ' ' && k != '\n' && k != ID)
		return;
	while (what == last)
		what = rnd(24);
	t = 0;
	deg = rnd(120) - 60;
	ox->beep(140, 80);
}

static void every(void)
{
	if (t < 60)
		t++, redraw();
}

static void draw(void)
{
	int r = MIN(W, H - 60) * 2 / 5, sh = t < 24 ? (24 - t) * sn(t * 150) /
		16384 : 0, cx = W / 2 + sh, cy = (H - 40) / 2, i, q = r / 2,
	    see = clamp((t - 24) * 8, 0, 255);

	abox(W / 2 - r * 3 / 4, cy + r - 8, r * 3 / 2, 24, 12, 0, 50);
	for (i = 0; i < 12; i++)
		disc(cx - r * i / 48, cy - r * i / 40, r - r * i / 14,
		     mix(0x0c0c12, 0x5a5a6a, i * i));
	disc(cx, cy, q + 8, 0x050508);
	disc(cx, cy, q, 0x10143a);
	if (what >= 0 && see) {
		int a = deg * (60 - t) / 60, p[6];
		char l[40], *s = l, *e;
		int n = 1, y;

		for (i = 0; i < 3; i++) {
			p[i * 2] = cx + q * 9 / 10 * cs(i * 341 - 256 + a) /
				   16384;
			p[i * 2 + 1] = cy + q * 9 / 10 * sn(i * 341 - 256 + a) /
				       16384;
		}
		poly(p, 3, mix(0x10143a, 0x3a5af0, see));
		strlcpy(l, say_[what], sizeof(l));
		for (i = 0; l[i]; i++)
			n += l[i] == '\n';
		y = cy + q / 6 - n * 10;
		while (s) {
			for (e = s; *e && *e != '\n'; e++)
				;
			i = *e;
			*e = 0;
			mid(cx, y, F_BOLD, mix(0x3a5af0, 0xffffff, see), "%s",
			    s);
			y += 19;
			s = i ? e + 1 : 0;
		}
	} else if (what < 0) {
		mid(cx, cy - 13, F_TITLE, 0xffffff, "?");
	}
	zone(ID, cx - r, cy - r, 2 * r, 2 * r);
	mid(W / 2, H - 38, F_TEXT, C_TEXT2, "Think of a question, and click the "
	    "ball");
}

APP("Oracle", 440, 480, 300, 340, 30, .draw = draw, .act = act,
    .every = every);
