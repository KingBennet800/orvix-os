/* Regular expressions, by trying one way after the other. */
#include "kit.h"

static char pat[80] = "#[0-9a-f]+", text[500] = "The new red is #d95f3a, and "
	"#fff is white. Write to ana@example.com or call 555-0142 before "
	"2027-03-14. Colour or color? It costs 12.50, or 9 with a coupon.";
static int on, wrong, steps, found;
static const char *const ready[6][2] = { { "Hex", "#[0-9a-f]+" }, { "Mail",
	"[\\w.]+@[\\w.]+\\w" }, { "Date", "\\d+-\\d+-\\d+" }, { "Number",
	"\\d+(\\.\\d+)?" }, { "Either", "colou?r|white" }, { "Capitals",
	"\\b[A-Z]\\w*" } };

typedef int (*next_fn)(const char *s, void *more);

static int word_(int c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' &&
	       c <= '9') || c == '_';
}

static int kind(int k, int c)			/* \d and the like */
{
	switch (k) {
	case 'd': return c >= '0' && c <= '9';
	case 'w': return word_(c);
	case 's': return c == ' ' || c == '\n' || c == '\t';
	case 'D': return c && !kind('d', c);
	case 'W': return c && !kind('w', c);
	case 'S': return c && !kind('s', c);
	default: return c == k;
	}
}

/* The end of one thing: a letter, a set, a group. */
static const char *atom_end(const char *p, const char *e)
{
	int d = 0;

	if (*p == '\\')
		return p + 2 <= e ? p + 2 : (wrong = 1, e);
	if (*p == '[') {
		p++;
		if (*p == '^') p++;
		if (*p == ']') p++;
		while (p < e && *p != ']')
			p += *p == '\\' ? 2 : 1;
		return p < e ? p + 1 : (wrong = 1, e);
	}
	if (*p == '(') {
		for (; p < e; p++) {
			if (*p == '\\') { p++; continue; }
			if (*p == '[') { p = atom_end(p, e) - 1; continue; }
			d += (*p == '(') - (*p == ')');
			if (!d)
				return p + 1;
		}
		wrong = 1;
		return e;
	}
	return p + 1;
}

static int one(const char *p, const char *e, int c)
{
	int no, hit = 0;

	if (!c)
		return 0;
	if (*p == '.') return c != '\n';
	if (*p == '\\') return kind(p[1], c);
	if (*p != '[') return *p == c;
	p++, e--;
	no = *p == '^';
	p += no;
	for (; p < e; p++) {
		if (*p == '\\') hit |= kind(*++p, c);
		else if (p + 2 < e && p[1] == '-') hit |= c >= *p && c <= p[2],
						   p += 2;
		else hit |= *p == c;
	}
	return hit != no;
}

struct seq { const char *p, *e; next_fn then; void *more; };
struct rep { const char *a, *ae; int lo, hi; struct seq rest; const char *from; };

static int alt(const char *p, const char *e, const char *s, next_fn then,
	       void *more);

static int seq(const char *p, const char *e, const char *s, next_fn then,
	       void *more);

static int go_rest(const char *s, void *v)
{
	struct seq *q = v;

	return seq(q->p, q->e, s, q->then, q->more);
}

static int again(const char *s, void *v)	/* a group, once more */
{
	struct rep r = *(struct rep *)v;
	int k = -1;

	if (r.lo <= 0 && s == r.from)
		return -1;
	r.from = s;
	r.lo--, r.hi--;
	if (r.hi >= 0)
		k = alt(r.a + 1, r.ae - 1, s, again, &r);
	if (k < 0 && r.lo < 0)
		k = go_rest(s, &r.rest);
	return k;
}

static int seq(const char *p, const char *e, const char *s, next_fn then,
	       void *more)
{
	const char *a;
	int lo = 1, hi = 1, n, k;

	if (++steps > 40000)
		return -1;
	if (p >= e)
		return then(s, more);
	if (*p == '^')
		return s == text ? seq(p + 1, e, s, then, more) : -1;
	if (*p == '$')
		return !*s ? seq(p + 1, e, s, then, more) : -1;
	if (*p == '\\' && p[1] == 'b')
		return word_(*s) != (s > text && word_(s[-1])) ? seq(p + 2, e, s,
			then, more) : -1;
	if (*p == '*' || *p == '+' || *p == '?' || *p == ')') {
		wrong = 1;
		return -1;
	}
	a = p;
	p = atom_end(p, e);
	if (wrong)
		return -1;
	if (p < e && (*p == '*' || *p == '+' || *p == '?')) {
		lo = *p == '+', hi = *p == '?' ? 1 : 9999;
		if (*p++ == '?')
			lo = 0;
	}
	if (*a == '(') {
		struct rep r = { a, p[-1] == ')' && hi == 1 && lo == 1 ? p :
				 p - 1, lo + 1, hi + 1, { p, e, then, more }, 0 };

		if (lo == 1 && hi == 1)
			r.ae = p;
		return again(s, &r);
	}
	for (n = 0; n < hi && one(a, atom_end(a, e), s[n]); n++)
		;
	for (; n >= lo; n--) {
		k = seq(p, e, s + n, then, more);
		if (k >= 0)
			return k;
	}
	return -1;
}

static int alt(const char *p, const char *e, const char *s, next_fn then,
	       void *more)
{
	const char *a = p;
	int k;

	for (;; p = atom_end(p, e)) {
		if (wrong)
			return -1;
		if (p < e && *p != '|')
			continue;
		k = seq(a, p, s, then, more);
		if (k >= 0 || p >= e)
			return k;
		a = p + 1;
	}
}

static int end_(const char *s, void *more)
{
	(void)more;
	return (int)(s - text);
}

static void act(int k)
{
	redraw();
	if (k >= ID && k < ID + 2) on = k - ID;
	else if (k == '\t') on = !on;
	else if (k >= ID + 10 && k < ID + 16)
		strlcpy(pat, ready[k - ID - 10][1], sizeof(pat)), on = 0;
	else if (on)
		edit(text, sizeof(text), k);
	else
		edit(pat, sizeof(pat), k);
}

static void draw(void)
{
	static u8 mark[500];
	int i, k, x = 16, y, n = (int)strlen(pat), len = (int)strlen(text), at;

	memset(mark, 0, sizeof(mark));
	wrong = found = steps = 0;
	for (i = 0; n && i < len && !wrong; ) {
		k = alt(pat, pat + n, text + i, end_, 0);
		if (k <= i) {
			i++;
			continue;
		}
		found++;
		memset(mark + i, 1 + (found & 1), (unsigned)(k - i));
		i = k;
	}
	for (i = 0; i < 6; i++)
		x = chip(ID + 10 + i, x, 12, ready[i][0], !strcmp(pat,
							 ready[i][1]));
	field(ID, 16, 54, W - 32, pat, "A pattern", !on);
	rbox(16, 100, W - 32, H - 144, 12, C_FIELD);
	ring(16, 100, W - 32, H - 144, 12, on ? C_ACC : C_LINE, 1);
	zone(ID + 1, 16, 100, W - 32, H - 144);
	x = 28, y = 112;			/* a word at a time */
	for (i = 0; i < len; i = at) {
		char c[2] = { 0, 0 };
		int w = 0;

		for (at = i; at < len && (at == i || text[at - 1] != ' '); at++)
			c[0] = text[at], w += ox->text_w(c, F_MONO);
		if (x + w > W - 24 && x > 28)
			x = 28, y += 24;
		for (; i < at; i++) {
			c[0] = text[i];
			w = ox->text_w(c, F_MONO);
			if (x + w > W - 22)
				x = 28, y += 24;
			if (mark[i])
				box(x, y - 1, w, 21, mark[i] == 1 ? mix(C_FIELD,
				    0xffb02e, 150) : mix(C_FIELD, 0x3fb5f0,
				    140));
			ox->text(x, y, c, F_MONO, C_TEXT);
			x += w;
		}
	}
	if (on)
		box(x + 1, y, 2, 18, C_ACC);
	say(18, H - 32, F_BOLD, wrong ? 0xe0402f : C_TEXT2, wrong ?
	    "This pattern is not finished, or not one" : steps > 40000 ?
	    "This one takes too long" : found == 1 ? "Found once" :
	    "Found %d times", found);
}

APP("Patterns", 560, 400, 420, 300, .draw = draw, .act = act);
