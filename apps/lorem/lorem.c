/* Text about nothing. */
#include "kit.h"

static const char *const latin[] = { "lorem", "ipsum", "dolor", "sit", "amet",
	"consectetur", "adipiscing", "elit", "sed", "do", "eiusmod", "tempor",
	"incididunt", "ut", "labore", "et", "dolore", "magna", "aliqua", "enim",
	"ad", "minim", "veniam", "quis", "nostrud", "exercitation", "ullamco",
	"laboris", "nisi", "aliquip", "ex", "ea", "commodo", "consequat", "duis",
	"aute", "irure", "in", "voluptate", "velit", "esse", "cillum", "fugiat",
	"nulla", "pariatur", "excepteur", "sint", "occaecat", "cupidatat", "non",
	"proident", "sunt", "culpa", "qui", "officia", "deserunt", "mollit" };
static const char *const who[2][12] = { { "The old harbor", "A small lamp",
	"My neighbor", "The last train", "Every second cloud", "The baker",
	"An empty chair", "The river", "Nobody", "The cat on the wall",
	"A letter from March", "The blue door" }, { "The team", "Our roadmap",
	"Every stakeholder", "The new process", "Leadership", "This quarter",
	"The platform", "A shared vision", "Our core value", "The workstream",
	"Next year's budget", "The customer" } };
static const char *const does[2][12] = { { "waits for", "remembers", "looks past",
	"has forgotten", "walks around", "paints over", "listens to", "borrows",
	"leaves behind", "counts", "smells of", "dreams about" }, { "aligns with",
	"unlocks", "circles back to", "is owned by", "drives", "de-risks",
	"takes offline", "leverages", "deep-dives into", "socializes",
	"moves the needle on", "sunsets" } };
static const char *const it[2][12] = { { "the garden", "a quiet morning",
	"three apples", "the sound of rain", "yesterday", "a paper boat",
	"the long way home", "warm bread", "somebody's umbrella", "the stairs",
	"a song without words", "the other side" }, { "the low-hanging fruit",
	"a holistic approach", "key learnings", "the bigger picture",
	"actionable insights", "the next sprint", "our north star", "best practice",
	"the value chain", "a single source of truth", "bandwidth",
	"the end of the day" } };
static char text[6000];
static int kind, paras = 3, wide = 1, words, scroll;

static void add(const char *s, int cap)
{
	int n = (int)strlen(text);

	strlcat(text, s, sizeof(text));
	if (cap && text[n] >= 'a' && text[n] <= 'z')
		text[n] -= 32;
}

static void make(void)
{
	int p, s, i, w;

	text[0] = 0;
	words = scroll = 0;
	for (p = 0; p < paras; p++) {
		if (p)
			add("\n\n", 0);
		for (s = 0; s < 3 + rnd(4); s++) {
			if (s)
				add(" ", 0);
			if (kind == 0) {
				w = 5 + rnd(9);
				for (i = 0; i < w; i++) {
					if (i)
						add(" ", 0);
					add(latin[!p && !s && i < 5 ? i :
						  rnd(LEN(latin))], !i);
					if (i > 2 && i < w - 3 && !rnd(6))
						add(",", 0);
				}
			} else {
				add(who[kind - 1][rnd(12)], 1);
				add(" ", 0);
				add(does[kind - 1][rnd(12)], 0);
				add(" ", 0);
				add(it[kind - 1][rnd(12)], 0);
				if (rnd(2)) {
					add(rnd(2) ? ", and " : " while ", 0);
					i = (int)strlen(text);
					add(who[kind - 1][rnd(12)], 0);
					if (!memcmp(text + i, "The ", 4) ||
					    !memcmp(text + i, "A ", 2) ||
					    !memcmp(text + i, "An ", 3) ||
					    !memcmp(text + i, "Our ", 4) ||
					    !memcmp(text + i, "My ", 3) ||
					    !memcmp(text + i, "This ", 5) ||
					    !memcmp(text + i, "E", 1) ||
					    !memcmp(text + i, "N", 1))
						text[i] += 32;
					add(" ", 0);
					add(does[kind - 1][rnd(12)], 0);
					add(" ", 0);
					add(it[kind - 1][rnd(12)], 0);
				}
			}
			add(".", 0);
		}
	}
	for (i = 0; text[i]; i++)
		words += text[i] > ' ' && text[i + 1] <= ' ';
	redraw();
}

static void act(int k)
{
	redraw();
	if (k == 'n') make();
	if (k == 'k') kind = (kind + 1) % 3, make();
	if (k == '+' && paras < 9) paras++, make();
	if (k == '-' && paras > 1) paras--, make();
	if (k == 'w') wide = (wide + 1) % 3, scroll = 0;
	if (k == OX_DOWN) scroll += 40;
	if (k == OX_UP) scroll = MAX(scroll - 40, 0);
	if (k == 's')
		ox->notice(ox->write("lorem.txt", text, (int)strlen(text)) > 0 ?
			   "It is in Files, Apps, Lorem: lorem.txt" :
			   "There is no room for it.");
}

static void wheel(int n) { scroll = MAX(scroll - n * 40, 0); redraw(); }

static void draw(void)
{
	static const char *const kn[3] = { "Latin", "Plain", "Office" },
			  *const wn[3] = { "Phone", "Column", "Full width" };
	int x, w = wide == 0 ? 300 : wide == 1 ? 440 : W - 60, h;
	char *s = text, *e;
	int y = 72 - scroll;

	w = MIN(w, W - 60);
	rbox((W - w) / 2 - 16, 52, w + 32, H - 88, 12, C_FIELD);
	while (*s) {				/* a paragraph at a time */
		for (e = s; *e && *e != '\n'; e++)
			;
		h = *e;
		*e = 0;
		y += para((W - w) / 2, y, w, s, F_TEXT, C_TEXT) + 12;
		*e = (char)h;
		for (s = e; *s == '\n'; s++)
			;
	}
	h = y + scroll - 72;			/* no further than its end */
	if (scroll > MAX(h - (H - 130), 0))
		scroll = MAX(h - (H - 130), 0), redraw();
	box(0, 0, W, 52, C_BACK);
	box(0, H - 36, W, 36, C_BACK);
	x = chip('n', 14, 11, "Again", 0);
	x = chip('k', x, 11, kn[kind], 0);
	x = chip('-', x, 11, "-", 0);
	say(x + 2, 17, F_TEXT, C_TEXT, "%d", paras);
	x = chip('+', x + 18, 11, "+", 0);
	x = chip('w', x, 11, wn[wide], 0);
	chip('s', x, 11, "Save", 0);
	rsay(W - 18, H - 28, F_TEXT, C_TEXT2, "%d words, %d letters", words,
	     (int)strlen(text));
}

APP("Lorem", 560, 520, 400, 300, .start = make, .draw = draw, .act = act,
    .wheel = wheel);
