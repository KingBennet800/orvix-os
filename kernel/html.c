/* Orvix OS - web pages
 *
 * HTML goes in, a list of boxes comes out. In between is a tree, because
 * a table cannot be laid out until all of it has been seen. There is no
 * CSS and no JavaScript: a page is set in the desktop's own type and
 * colours from what its tags say it is, which is what tags are for.
 *
 * All of this reads things written by strangers. Everything is allocated
 * from one block that is thrown away with the page, and when the block is
 * full the page ends there.
 */
#include "gui.h"
#include "html.h"

#define DEPTH_MAX 90
#define COLS_MAX  24
#define NEST_MAX  6			/* tables in tables */
#define NBSP      '\001'

enum {
	T_NONE, T_TEXT, T_A, T_ABBR, T_ADDRESS, T_ARTICLE, T_ASIDE, T_B, T_BASE,
	T_BIG, T_BLOCKQUOTE, T_BODY, T_BR, T_BUTTON, T_CANVAS, T_CAPTION,
	T_CENTER, T_CITE, T_CODE, T_COL, T_DD, T_DETAILS, T_DIALOG, T_DIV,
	T_DL, T_DT, T_EM, T_EMBED, T_FIELDSET, T_FIGCAPTION, T_FIGURE,
	T_FOOTER, T_FORM, T_FRAME, T_H1, T_H2, T_H3, T_H4, T_H5, T_H6, T_HEAD,
	T_HEADER, T_HR, T_HTML, T_IFRAME, T_IMG, T_INPUT, T_KBD, T_LEGEND,
	T_LI, T_LINK, T_MAIN, T_MATH, T_MENU, T_META, T_NAV, T_OL, T_OPTGROUP,
	T_OPTION, T_P, T_PARAM, T_PRE, T_SAMP, T_SCRIPT, T_SECTION, T_SELECT,
	T_SMALL, T_SOURCE, T_STRONG, T_STYLE, T_SUMMARY, T_SVG, T_TABLE,
	T_TBODY, T_TD, T_TEMPLATE, T_TEXTAREA, T_TFOOT, T_TH, T_THEAD,
	T_TITLE, T_TR, T_TRACK, T_TT, T_U, T_UL, T_WBR
};

#define F_BLOCK 1
#define F_VOID  2
#define F_SKIP  4			/* nothing inside is for reading */
#define F_GONE  8			/* the tag itself means nothing here */

static const struct { const char *name; u8 tag, flags; } tags[] = {
	{ "a", T_A, 0 }, { "abbr", T_ABBR, 0 }, { "address", T_ADDRESS, 1 },
	{ "article", T_ARTICLE, 1 }, { "aside", T_ASIDE, 1 }, { "b", T_B, 0 },
	{ "base", T_BASE, 2 }, { "big", T_BIG, 0 },
	{ "blockquote", T_BLOCKQUOTE, 1 }, { "body", T_BODY, 8 },
	{ "br", T_BR, 2 }, { "button", T_BUTTON, 0 },
	{ "canvas", T_CANVAS, 4 }, { "caption", T_CAPTION, 1 },
	{ "center", T_CENTER, 1 }, { "code", T_CODE, 0 }, { "col", T_COL, 2 },
	{ "dd", T_DD, 1 }, { "details", T_DETAILS, 1 },
	{ "dialog", T_DIALOG, 1 }, { "div", T_DIV, 1 }, { "dl", T_DL, 1 },
	{ "dt", T_DT, 1 }, { "embed", T_EMBED, 2 },
	{ "fieldset", T_FIELDSET, 1 }, { "figcaption", T_FIGCAPTION, 1 },
	{ "figure", T_FIGURE, 1 }, { "footer", T_FOOTER, 1 },
	{ "form", T_FORM, 1 }, { "frame", T_FRAME, 2 }, { "h1", T_H1, 1 },
	{ "h2", T_H2, 1 }, { "h3", T_H3, 1 }, { "h4", T_H4, 1 },
	{ "h5", T_H5, 1 }, { "h6", T_H6, 1 }, { "head", T_HEAD, 8 },
	{ "header", T_HEADER, 1 }, { "hr", T_HR, 3 }, { "html", T_HTML, 8 },
	{ "iframe", T_IFRAME, 4 }, { "img", T_IMG, 2 }, { "input", T_INPUT, 2 },
	{ "kbd", T_KBD, 0 }, { "legend", T_LEGEND, 1 }, { "li", T_LI, 1 },
	{ "link", T_LINK, 2 }, { "main", T_MAIN, 1 }, { "math", T_MATH, 4 },
	{ "menu", T_MENU, 1 }, { "meta", T_META, 2 }, { "nav", T_NAV, 1 },
	{ "ol", T_OL, 1 }, { "optgroup", T_OPTGROUP, 0 },
	{ "option", T_OPTION, 0 }, { "p", T_P, 1 }, { "param", T_PARAM, 2 },
	{ "pre", T_PRE, 1 }, { "samp", T_SAMP, 0 }, { "script", T_SCRIPT, 4 },
	{ "section", T_SECTION, 1 }, { "select", T_SELECT, 0 },
	{ "small", T_SMALL, 0 }, { "source", T_SOURCE, 2 },
	{ "strong", T_STRONG, 0 }, { "style", T_STYLE, 4 },
	{ "summary", T_SUMMARY, 1 }, { "svg", T_SVG, 4 },
	{ "table", T_TABLE, 1 }, { "tbody", T_TBODY, 1 }, { "td", T_TD, 1 },
	{ "template", T_TEMPLATE, 4 }, { "textarea", T_TEXTAREA, 4 },
	{ "tfoot", T_TFOOT, 1 }, { "th", T_TH, 1 }, { "thead", T_THEAD, 1 },
	{ "title", T_TITLE, 4 }, { "tr", T_TR, 1 }, { "track", T_TRACK, 2 },
	{ "tt", T_TT, 0 }, { "u", T_U, 0 }, { "ul", T_UL, 1 },
	{ "wbr", T_WBR, 2 },
};
#define NTAGS ((int)(sizeof(tags) / sizeof(tags[0])))

static char low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static int space(char c)
{
	return c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == '\f';
}

static void *take(struct doc *d, u32 n)
{
	void *p;

	n = (n + 3) & ~3u;
	if (d->full || n > d->cap - d->used) {
		d->full = 1;
		return NULL;
	}
	p = d->mem + d->used;
	d->used += n;
	memset(p, 0, n);
	return p;
}

/* ------------------------------------------------------------------ *
 * Characters
 *
 * The desktop's fonts have the letters of ASCII. A page may have any
 * there are, so what has a near equivalent becomes that.
 * ------------------------------------------------------------------ */
static const char latin1[] =		/* 0xC0 to 0xFF */
	"AAAAAA\2CEEEEIIIIDNOOOOOxOUUUUY\2\2"
	"aaaaaa\2ceeeeiiiidnooooo/ouuuuy\2y";
static const char latin_a[] =		/* 0x100 to 0x17F */
	"AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLl"
	"NnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";

static const struct { u16 cp; const char *s; } near[] = {
	{ 0xA2, "c" }, { 0xA3, "GBP" }, { 0xA5, "JPY" }, { 0xA6, "|" },
	{ 0xA7, "S." }, { 0xA9, "(c)" }, { 0xAA, "a" }, { 0xAB, "\"" },
	{ 0xAC, "not " }, { 0xAD, "" }, { 0xAE, "(R)" }, { 0xB0, " deg" },
	{ 0xB1, "+/-" }, { 0xB2, "^2" }, { 0xB3, "^3" }, { 0xB4, "'" },
	{ 0xB5, "u" }, { 0xB6, "P." }, { 0xB7, "-" }, { 0xB9, "^1" },
	{ 0xBA, "o" }, { 0xBB, "\"" }, { 0xBC, "1/4" }, { 0xBD, "1/2" },
	{ 0xBE, "3/4" }, { 0xBF, "?" }, { 0xC6, "AE" }, { 0xDE, "Th" },
	{ 0xDF, "ss" }, { 0xE6, "ae" }, { 0xFE, "th" }, { 0x152, "OE" },
	{ 0x153, "oe" }, { 0x192, "f" }, { 0x2BC, "'" }, { 0x2C6, "^" },
	{ 0x2DC, "~" }, { 0x3BC, "u" }, { 0x3C0, "pi" }, { 0x200B, "" },
	{ 0x200C, "" }, { 0x200D, "" }, { 0x200E, "" }, { 0x200F, "" },
	{ 0x2010, "-" }, { 0x2011, "-" }, { 0x2012, "-" }, { 0x2013, "-" },
	{ 0x2014, "--" }, { 0x2015, "--" }, { 0x2018, "'" }, { 0x2019, "'" },
	{ 0x201A, "," }, { 0x201B, "'" }, { 0x201C, "\"" }, { 0x201D, "\"" },
	{ 0x201E, "\"" }, { 0x2020, "+" }, { 0x2021, "++" }, { 0x2022, "-" },
	{ 0x2026, "..." }, { 0x202F, "\1" }, { 0x2030, "o/oo" },
	{ 0x2032, "'" }, { 0x2033, "\"" }, { 0x2039, "<" }, { 0x203A, ">" },
	{ 0x2044, "/" }, { 0x2060, "" }, { 0x20AC, "EUR" }, { 0x2116, "No." },
	{ 0x2122, "(TM)" }, { 0x2190, "<-" }, { 0x2191, "^" },
	{ 0x2192, "->" }, { 0x2193, "v" }, { 0x2194, "<->" }, { 0x21D2, "=>" },
	{ 0x2212, "-" }, { 0x2215, "/" }, { 0x221E, "infinity" },
	{ 0x2248, "~" }, { 0x2260, "!=" }, { 0x2264, "<=" }, { 0x2265, ">=" },
	{ 0x22C5, "-" }, { 0x25A0, "*" }, { 0x25AA, "*" }, { 0x25B2, "^" },
	{ 0x25B6, ">" }, { 0x25B8, ">" }, { 0x25BA, ">" }, { 0x25BC, "v" },
	{ 0x25BE, "v" }, { 0x25CB, "o" }, { 0x25CF, "*" }, { 0x2605, "*" },
	{ 0x2606, "*" }, { 0x2713, "+" }, { 0x2714, "+" }, { 0x2715, "x" },
	{ 0x2716, "x" }, { 0x2717, "x" }, { 0x00D7, "x" }, { 0xFE0E, "" },
	{ 0xFE0F, "" }, { 0xFEFF, "" },
};

static const u16 cp1252[32] = {
	0x20AC, 0xFFFD, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021,
	0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0xFFFD, 0x17D, 0xFFFD,
	0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
	0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0xFFFD, 0x17E, 0x178,
};

/* What to write for a character, or NULL if there is nothing. */
static const char *spell(u32 cp, char *one)
{
	u32 i;

	one[1] = '\0';
	if (cp >= 0x80 && cp < 0xA0)
		cp = cp1252[cp - 0x80];
	if (cp == '\n' || cp == '\t' || (cp >= ' ' && cp < 127)) {
		one[0] = (char)cp;
		return one;
	}
	if (cp < ' ')
		return "";
	if (cp == 0xA0) {
		one[0] = NBSP;
		return one;
	}
	if (cp >= 0x2000 && cp <= 0x200A)
		return " ";
	for (i = 0; i < sizeof(near) / sizeof(near[0]); i++)
		if (near[i].cp == cp)
			return near[i].s;
	one[0] = 0;
	if (cp >= 0xC0 && cp < 0x100)
		one[0] = latin1[cp - 0xC0];
	else if (cp >= 0x100 && cp < 0x100 + sizeof(latin_a) - 1)
		one[0] = latin_a[cp - 0x100];
	else if (cp >= 0x300 && cp < 0x370)	/* accents on their own */
		return "";
	else if (cp >= 0xFF01 && cp <= 0xFF5E)	/* wide ASCII */
		one[0] = (char)(cp - 0xFF01 + '!');
	return one[0] > ' ' ? one : NULL;
}

/* UTF-8 in letters that the fonts have. Empty if that is hardly any of it. */
void text_plain(char *out, int size, const char *s)
{
	int n = 0, had = 0, lost = 0;
	char one[2];

	while (*s && n < size - 1) {
		u32 c = (u8)*s++;
		int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
		const char *t;

		if (more)
			c &= 0x3fu >> more;
		for (; more && (*s & 0xc0) == 0x80; more--)
			c = c << 6 | (*s++ & 0x3f);
		t = more ? NULL : spell(c, one);
		if (!t) {
			lost++;
			t = "?";
		}
		for (; *t && n < size - 1; t++, had++)
			out[n++] = *t == NBSP || *t == '\1' || *t == '\n' ||
				   *t == '\t' ? ' ' : *t;
	}
	out[lost * 3 > had ? 0 : n] = '\0';
}

static const struct { const char *name; u16 cp; } ents[] = {
	{ "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' },
	{ "apos", '\'' }, { "nbsp", 0xA0 }, { "copy", 0xA9 }, { "reg", 0xAE },
	{ "trade", 0x2122 }, { "hellip", 0x2026 }, { "mdash", 0x2014 },
	{ "ndash", 0x2013 }, { "lsquo", 0x2018 }, { "rsquo", 0x2019 },
	{ "sbquo", 0x201A }, { "ldquo", 0x201C }, { "rdquo", 0x201D },
	{ "bdquo", 0x201E }, { "laquo", 0xAB }, { "raquo", 0xBB },
	{ "lsaquo", 0x2039 }, { "rsaquo", 0x203A }, { "bull", 0x2022 },
	{ "middot", 0xB7 }, { "sdot", 0x22C5 }, { "euro", 0x20AC },
	{ "pound", 0xA3 }, { "yen", 0xA5 }, { "cent", 0xA2 }, { "sect", 0xA7 },
	{ "para", 0xB6 }, { "deg", 0xB0 }, { "plusmn", 0xB1 },
	{ "times", 0xD7 }, { "divide", '/' }, { "frac12", 0xBD },
	{ "frac14", 0xBC }, { "frac34", 0xBE }, { "sup1", 0xB9 },
	{ "sup2", 0xB2 }, { "sup3", 0xB3 }, { "micro", 0xB5 }, { "shy", 0xAD },
	{ "larr", 0x2190 }, { "rarr", 0x2192 }, { "uarr", 0x2191 },
	{ "darr", 0x2193 }, { "harr", 0x2194 }, { "rArr", 0x21D2 },
	{ "minus", 0x2212 }, { "infin", 0x221E }, { "asymp", 0x2248 },
	{ "ne", 0x2260 }, { "le", 0x2264 }, { "ge", 0x2265 }, { "pi", 0x3C0 },
	{ "szlig", 0xDF }, { "aelig", 0xE6 }, { "AElig", 0xC6 },
	{ "oelig", 0x153 }, { "OElig", 0x152 }, { "oslash", 'o' },
	{ "Oslash", 'O' }, { "eth", 'd' }, { "thorn", 0xFE }, { "ensp", ' ' },
	{ "emsp", ' ' }, { "thinsp", ' ' }, { "zwnj", 0x200B },
	{ "zwj", 0x200B }, { "zwsp", 0x200B }, { "iexcl", '!' },
	{ "iquest", '?' }, { "brvbar", '|' }, { "dagger", 0x2020 },
	{ "check", 0x2713 }, { "star", 0x2605 }, { "num", '#' },
	{ "lpar", '(' }, { "rpar", ')' }, { "colon", ':' }, { "comma", ',' },
	{ "period", '.' }, { "sol", '/' }, { "lbrack", '[' },
	{ "rbrack", ']' }, { "lowbar", '_' }, { "vert", '|' },
	{ "nearr", '^' }, { "hyphen", '-' }, { "NewLine", '\n' },
	{ "Tab", '\t' },
};

/* &name; or &#number; at p, which is on the '&'. Returns how long it was,
 * or 0 if it is just an ampersand. */
static u32 entity(const char *p, const char *end, u32 *cp)
{
	static const char *const marks[] = {
		"acute", "grave", "circ", "uml", "tilde", "cedil", "ring",
		"caron"
	};
	const char *s = p + 1;
	char name[12];
	u32 i, n = 0, v = 0;

	if (s < end && *s == '#') {
		int hex = s + 1 < end && low(s[1]) == 'x';

		s += hex ? 2 : 1;
		for (; s < end && n < 8; s++, n++) {
			char c = low(*s);

			if (c >= '0' && c <= '9')
				v = v * (hex ? 16 : 10) + (u32)(c - '0');
			else if (hex && c >= 'a' && c <= 'f')
				v = v * 16 + (u32)(c - 'a' + 10);
			else
				break;
		}
		if (!n)
			return 0;
		*cp = v;
	} else {
		while (s < end && n < sizeof(name) - 1 &&
		       ((low(*s) >= 'a' && low(*s) <= 'z') ||
			(*s >= '0' && *s <= '9')))
			name[n++] = *s++;
		name[n] = '\0';
		for (i = 0; i < sizeof(ents) / sizeof(ents[0]); i++)
			if (!strcmp(ents[i].name, name)) {
				*cp = ents[i].cp;
				goto found;
			}
		for (i = 0; n > 3 && i < 8; i++)
			if (!strcmp(marks[i], name + 1)) {
				*cp = (u8)name[0];
				goto found;
			}
		return 0;
	}
found:
	if (s < end && *s == ';')
		s++;
	return (u32)(s - p);
}

/* The character at *p, and move past it. */
static u32 next_char(struct doc *d, const char **p, const char *end)
{
	const u8 *s = (const u8 *)*p;
	u32 c = *s, n = 0, i, cp;

	if (c == '&' && !d->plain) {
		n = entity(*p, end, &cp);
		*p += n ? n : 1;
		return n ? cp : '&';
	}
	if (c >= 0x80 && !d->latin1) {
		n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC2 ? 1 : 0;
		cp = c & (0x3Fu >> n);
		if (n && s + n < (const u8 *)end) {
			for (i = 1; i <= n && (s[i] & 0xC0) == 0x80; i++)
				cp = (cp << 6) | (s[i] & 0x3F);
			if (i > n) {
				*p += n + 1;
				return cp;
			}
		}
	}
	(*p)++;
	return c;
}

/* Text from p to end into `out`, or, with no `out`, into the page. */
static u32 decode(struct doc *d, const char *p, const char *end, char *out,
		  u32 size, int pre)
{
	u32 n = 0;
	char one[2];
	int odd = 0;

	while (p < end) {
		u32 cp = next_char(d, &p, end);
		const char *s = spell(cp, one);

		if (!s) {		/* one mark for a run of them */
			d->odd++;
			if (odd)
				continue;
			odd = 1;
			s = "?";
		} else {
			odd = 0;
		}
		for (; *s; s++) {
			char c = *s;

			if (!pre && space(c)) {
				c = ' ';
				if (n && out[n - 1] == ' ')
					continue;
			}
			if (n + 1 >= size)
				goto done;
			out[n++] = c;
		}
	}
done:
	out[n] = '\0';
	return n;
}

/* ------------------------------------------------------------------ *
 * Tags
 * ------------------------------------------------------------------ */

/* An attribute of the tag at n->s. The value goes to `out` decoded;
 * without one the answer only says whether it is there. */
int doc_attr(const struct node *n, const char *name, char *out, int size)
{
	const char *p = n->s, *end = p + n->n;
	struct doc d;

	if (out)
		out[0] = '\0';
	if (n->tag == T_TEXT || !p)
		return 0;
	while (p < end && !space(*p) && *p != '/')
		p++;				/* the tag's name */
	while (p < end) {
		const char *a, *v = NULL, *ve = NULL, *q = name;
		int same;

		while (p < end && (space(*p) || *p == '/'))
			p++;
		a = p;
		while (p < end && !space(*p) && *p != '=' && *p != '/')
			p++;
		if (p == a) {
			p++;
			continue;
		}
		for (same = 1; a < p; a++)
			if (!*q || low(*a) != *q++) {
				same = 0;
				break;
			}
		same = same && !*q;
		while (p < end && space(*p))
			p++;
		if (p < end && *p == '=') {
			p++;
			while (p < end && space(*p))
				p++;
			if (p < end && (*p == '"' || *p == '\'')) {
				char c = *p++;

				v = p;
				while (p < end && *p != c)
					p++;
				ve = p;
				if (p < end)
					p++;
			} else {
				v = p;
				while (p < end && !space(*p))
					p++;
				ve = p;
			}
		}
		if (same) {
			if (out && v) {
				memset(&d, 0, sizeof(d));
				decode(&d, v, ve, out, (u32)size, 1);
			}
			return 1;
		}
	}
	return 0;
}

static int attr_num(const struct node *n, const char *name, int def, int max)
{
	char b[16];
	int v;

	if (!doc_attr(n, name, b, sizeof(b)) || b[0] < '0' || b[0] > '9')
		return def;
	b[7] = '\0';
	v = atoi(b);
	return v > max ? max : v;
}

static int attr_is(const struct node *n, const char *name, const char *v)
{
	char b[32];

	return doc_attr(n, name, b, sizeof(b)) && !strcasecmp(b, v);
}

static int hidden(const struct node *n)
{
	char b[160];
	const char *p;

	if (doc_attr(n, "hidden", NULL, 0))
		return 1;
	if (n->tag == T_DIALOG && !doc_attr(n, "open", NULL, 0))
		return 1;
	if (!doc_attr(n, "style", b, sizeof(b)))
		return 0;
	p = strstr_ci(b, "display:");
	if (!p)
		return 0;
	for (p += 8; *p == ' '; p++)
		;
	return !strncmp(p, "none", 4);
}

static int flags_of(int tag)
{
	int i;

	for (i = 0; i < NTAGS; i++)
		if (tags[i].tag == tag)
			return tags[i].flags;
	return 0;
}

static struct node *add(struct doc *d, int tag)
{
	struct node *n = take(d, sizeof(*n));

	if (!n)
		return NULL;
	n->tag = (u8)tag;
	n->up = d->cur;
	if (d->cur->last)
		d->cur->last->next = n;
	else
		d->cur->first = n;
	d->cur->last = n;
	return n;
}

static void add_text(struct doc *d, const char *p, const char *end, int pre)
{
	struct node *n;
	const char *q;
	u32 room, len;

	if (!pre) {
		for (q = p; q < end && space(*q); q++)
			;
		/* The space between two tags only counts in a line. */
		if (q == end && (!d->cur->last ||
				 (flags_of(d->cur->last->tag) & F_BLOCK)))
			return;
	}
	if (p == end)
		return;
	n = add(d, T_TEXT);
	if (!n)
		return;
	n->s = "";
	room = d->cap - d->used;
	/* "&frac12;" and friends never come out longer than they went in,
	 * except for a two byte character that is spelt with up to five. */
	len = (u32)(end - p) * 3 + 8;
	if (len > room)
		len = room;
	if (len < 8) {
		d->full = 1;
		return;
	}
	n->s = (char *)d->mem + d->used;
	n->n = decode(d, p, end, (char *)d->mem + d->used, len, pre);
	d->used += (n->n + 4) & ~3u;
}

/* Close the nearest open `a` or `b`, but look no further than a `stop`. */
static void shut(struct doc *d, int a, int b, int stop, int stop2)
{
	struct node *n;

	for (n = d->cur; n != d->root; n = n->up) {
		if (n->tag == a || n->tag == b) {
			d->cur = n->up;
			return;
		}
		if (n->tag == stop || n->tag == stop2)
			return;
	}
}

static int tableish(int t)
{
	return t == T_TABLE || t == T_TR || t == T_TD || t == T_TH ||
	       t == T_TBODY || t == T_THEAD || t == T_TFOOT || t == T_CAPTION;
}

static void make_foc(struct doc *d, struct node *n)
{
	if (d->nfoc >= 60000)
		return;
	n->foc = (u16)++d->nfoc;
	if (d->last_foc)
		d->last_foc->next_foc = n;
	else
		d->focs = n;
	d->last_foc = n;
}

static void make_field(struct doc *d, struct node *n)
{
	struct field *f = take(d, sizeof(*f));
	char type[16];

	if (!f)
		return;
	f->node = n;
	f->form = d->form;
	f->kind = FLD_TEXT;
	if (n->tag == T_INPUT) {
		doc_attr(n, "type", type, sizeof(type));
		if (!strcasecmp(type, "hidden"))
			f->kind = FLD_HIDDEN;
		else if (!strcasecmp(type, "password"))
			f->kind = FLD_PASSWORD;
		else if (!strcasecmp(type, "checkbox"))
			f->kind = FLD_CHECK;
		else if (!strcasecmp(type, "radio"))
			f->kind = FLD_RADIO;
		else if (!strcasecmp(type, "submit") ||
			 !strcasecmp(type, "image"))
			f->kind = FLD_SUBMIT;
		else if (!strcasecmp(type, "button") ||
			 !strcasecmp(type, "reset") ||
			 !strcasecmp(type, "file"))
			f->kind = FLD_OTHER;
		doc_attr(n, "value", f->value, FIELD_MAX);
		f->on = (u8)doc_attr(n, "checked", NULL, 0);
	} else if (n->tag == T_BUTTON) {
		f->kind = attr_is(n, "type", "button") ||
			  attr_is(n, "type", "reset") ? FLD_OTHER : FLD_SUBMIT;
		doc_attr(n, "value", f->value, FIELD_MAX);
	} else if (n->tag == T_SELECT) {
		f->kind = FLD_SELECT;
	}
	f->disabled = (u8)doc_attr(n, "disabled", NULL, 0);
	f->was_on = f->on;
	n->field = f;
	if (d->last_field)
		d->last_field->next = f;
	else
		d->fields = f;
	d->last_field = f;
	if (f->kind != FLD_HIDDEN && !f->disabled)
		make_foc(d, n);
}

static struct node *option(struct node *sel, int i)
{
	struct node *n = sel->first;

	/* Options may sit in groups, one level down. */
	while (n) {
		if (n->tag == T_OPTION && !i--)
			return n;
		if (n->tag == T_OPTGROUP && n->first)
			n = n->first;
		else if (n->next)
			n = n->next;
		else if (n->up != sel && n->up->next)
			n = n->up->next;
		else
			return NULL;
	}
	return NULL;
}

/* "</name" from p on, or the end. */
static const char *find_end(const char *p, const char *end, const char *name)
{
	for (; p < end; p++) {
		const char *q = p + 2, *m = name;

		if (p[0] != '<' || p + 1 >= end || p[1] != '/')
			continue;
		while (*m && q < end && low(*q) == *m) {
			q++;
			m++;
		}
		if (!*m && (q == end || space(*q) || *q == '>' || *q == '/'))
			return p;
	}
	return end;
}

static const char *past_tag(const char *p, const char *end)
{
	char quote = 0;
	const char *q;

	/* Quotes can have a '>' in them. If one is never closed, the first
	 * '>' will have to do. */
	for (q = p; q < end; q++) {
		if (quote) {
			if (*q == quote)
				quote = 0;
		} else if ((*q == '"' || *q == '\'') && q > p && q[-1] == '=') {
			quote = *q;
		} else if (*q == '>') {
			return q;
		}
	}
	for (q = p; q < end && *q != '>'; q++)
		;
	return q;
}

/* An opening tag; s..e is what is between < and >. Returns where to go
 * on, which is past the contents for those that are not read. */
static const char *open_tag(struct doc *d, int i, const char *s,
			    const char *e, const char *end)
{
	int tag = tags[i].tag, fl = tags[i].flags, depth = 0;
	const char *on = e < end ? e + 1 : end, *stop;
	struct node tmp, *n, *u;

	memset(&tmp, 0, sizeof(tmp));
	tmp.tag = (u8)tag;
	tmp.s = s;
	tmp.n = (u32)(e - s);

	if (fl & F_GONE)
		return on;
	if (tag == T_BASE) {
		if (!d->base[0])
			doc_attr(&tmp, "href", d->base, sizeof(d->base));
		return on;
	}
	if ((fl & F_SKIP) && e > s && e[-1] == '/' &&
	    (tag == T_SVG || tag == T_MATH))
		return on;
	if (fl & F_SKIP) {
		stop = find_end(on, end, tags[i].name);
		if (tag == T_TITLE && !d->title[0]) {
			decode(d, on, stop, d->title, sizeof(d->title), 0);
			d->odd = 0;
		} else if (tag == T_TEXTAREA) {
			n = add(d, tag);
			if (n) {
				n->s = s;
				n->n = tmp.n;
				make_field(d, n);
			}
			if (n && n->field) {
				if (on < stop && *on == '\n')
					on++;
				decode(d, on, stop, n->field->value, FIELD_MAX,
				       1);
			}
		} else if (tag == T_IFRAME) {
			n = add(d, tag);
			if (n) {
				n->s = s;
				n->n = tmp.n;
				if (doc_attr(n, "src", NULL, 0))
					make_foc(d, n);
			}
		}
		if (stop == end)
			return end;
		for (; stop < end && *stop != '>'; stop++)
			;
		return stop < end ? stop + 1 : end;
	}

	switch (tag) {
	case T_LI:
		shut(d, T_LI, T_LI, T_UL, T_OL);
		break;
	case T_DT:
	case T_DD:
		shut(d, T_DT, T_DD, T_DL, T_DL);
		break;
	case T_TD:
	case T_TH:
		shut(d, T_TD, T_TH, T_TR, T_TABLE);
		break;
	case T_TR:
		shut(d, T_TR, T_TR, T_TABLE, T_TABLE);
		break;
	case T_TBODY:
	case T_THEAD:
	case T_TFOOT:
		shut(d, T_TR, T_TR, T_TABLE, T_TABLE);
		shut(d, T_TBODY, T_THEAD, T_TABLE, T_TFOOT);
		if (d->cur->tag == T_TFOOT)
			d->cur = d->cur->up;
		break;
	case T_OPTION:
	case T_OPTGROUP:
		shut(d, T_OPTION, T_OPTION, T_SELECT, T_SELECT);
		if (tag == T_OPTGROUP)
			shut(d, T_OPTGROUP, T_OPTGROUP, T_SELECT, T_SELECT);
		break;
	case T_A:
		shut(d, T_A, T_A, T_TD, T_TABLE);
		break;
	default:
		if (fl & F_BLOCK)
			shut(d, T_P, T_P, T_TD, T_TABLE);
	}

	n = add(d, tag);
	if (!n)
		return on;
	n->s = s;
	n->n = tmp.n;
	if (tag == T_FORM)
		d->form = n;
	/* A button that sends no form is there for a script to find, and
	 * there are no scripts. Its words may still be worth reading. */
	if (tag == T_INPUT || tag == T_SELECT ||
	    (tag == T_BUTTON && d->form && !attr_is(n, "type", "button")))
		make_field(d, n);
	if (tag == T_A && doc_attr(n, "href", NULL, 0))
		make_foc(d, n);
	if (fl & F_VOID)
		return on;
	for (u = d->cur; u; u = u->up)
		depth++;
	if (depth < DEPTH_MAX)
		d->cur = n;
	return on;
}

static void close_tag(struct doc *d, int tag)
{
	struct node *n;

	if (tag == T_FORM)
		d->form = NULL;
	for (n = d->cur; n != d->root; n = n->up) {
		if (n->tag == tag) {
			d->cur = n->up;
			return;
		}
		if (tableish(n->tag) && !tableish(tag))
			return;
		if (n->tag == T_TABLE)
			return;
	}
}

static void find_charset(struct doc *d, const char *src, u32 len,
			 const char *charset)
{
	char b[16] = "";
	u32 i, k = 0;

	if (charset && charset[0]) {
		strzcpy(b, charset, sizeof(b));
	} else {
		if (len > 2048)
			len = 2048;
		for (i = 0; i + 8 < len; i++) {
			if (low(src[i]) != 'c' ||
			    low(src[i + 1]) != 'h' || low(src[i + 2]) != 'a' ||
			    low(src[i + 3]) != 'r' || low(src[i + 4]) != 's' ||
			    low(src[i + 5]) != 'e' || low(src[i + 6]) != 't' ||
			    src[i + 7] != '=')
				continue;
			for (i += 8; i < len && k < sizeof(b) - 1; i++) {
				if (src[i] == '"' || src[i] == '\'') {
					if (k)
						break;
					continue;
				}
				if (space(src[i]) || src[i] == '>')
					break;
				b[k++] = low(src[i]);
			}
			b[k] = '\0';
			break;
		}
	}
	d->latin1 = !strncmp(b, "iso-8859", 8) || !strncmp(b, "windows-", 8) ||
		    !strcmp(b, "latin1");
}

/* All the words inside `n`, up to a buttonful. */
static u32 words_in(const struct node *n, char *out, u32 k, u32 size)
{
	char b[60];
	u32 i;

	for (; n; n = n->next) {
		const char *s = n->tag == T_TEXT ? n->s : NULL;

		if (n->tag == T_IMG && doc_attr(n, "alt", b, sizeof(b)))
			s = b;
		for (i = 0; s && s[i] && k < size - 1; i++) {
			char c = s[i] == NBSP || space(s[i]) ? ' ' : s[i];

			if (c != ' ' || (k && out[k - 1] != ' '))
				out[k++] = c;
		}
		if (n->tag != T_TEXT)
			k = words_in(n->first, out, k, size);
	}
	return k;
}

static void settle(struct doc *d)
{
	struct field *f;
	struct node *o;
	int i;

	for (f = d->fields; f; f = f->next) {
		if (f->node->tag == T_BUTTON) {
			char b[48], *t;
			u32 k = words_in(f->node->first, b, 0, sizeof(b));

			while (k && b[k - 1] == ' ')
				k--;
			b[k] = '\0';
			if (!k)
				doc_attr(f->node, "aria-label", b, sizeof(b));
			t = take(d, strlen(b) + 1);
			if (t)
				f->label = strcpy(t, b);
		}
		if (f->kind != FLD_SELECT)
			continue;
		for (i = 0; i < 1000 && (o = option(f->node, i)); i++)
			if (doc_attr(o, "selected", NULL, 0))
				f->pick = (s16)i;
		f->was_pick = f->pick;
	}
}

void doc_parse(struct doc *d, void *mem, u32 cap, const char *src, u32 len,
	       int plain, const char *charset)
{
	const char *p = src, *end = src + len, *q;

	memset(d, 0, sizeof(*d));
	d->mem = mem;
	d->cap = cap & ~3u;		/* everything in it is in fours */
	d->root = d->cur = take(d, sizeof(struct node));
	find_charset(d, src, plain ? 0 : len, charset);
	if (plain) {
		d->root->tag = T_PRE;
		d->plain = 1;
		/* In pieces, so that one that is too long still shows. */
		while (p < end && !d->full) {
			q = end - p > 4096 ? p + 4096 : end;
			while (q < end && q > p && q[-1] != '\n')
				q--;
			if (q == p)
				q = end - p > 4096 ? p + 4096 : end;
			add_text(d, p, q, 1);
			p = q;
		}
		d->mark = d->used;
		return;
	}

	while (p < end && !d->full) {
		int i, shutting = 0, pre = 0;
		struct node *u;
		u32 k;

		for (q = p; q < end; q++)
			if (*q == '<' && q + 1 < end &&
			    ((low(q[1]) >= 'a' && low(q[1]) <= 'z') ||
			     q[1] == '/' || q[1] == '!' || q[1] == '?'))
				break;
		if (q > p) {
			for (u = d->cur; u; u = u->up)
				if (u->tag == T_PRE)
					pre = 1;
			/* The line end right after <pre> is not part of it. */
			if (pre && d->cur->tag == T_PRE && !d->cur->first &&
			    *p == '\n')
				p++;
			add_text(d, p, q, pre);
		}
		p = q;
		if (p >= end)
			break;

		if (end - p >= 4 && !memcmp(p, "<!--", 4)) {
			for (p += 4; p < end; p++)
				if (*p == '>' && p[-1] == '-' && p[-2] == '-')
					break;
			p = p < end ? p + 1 : end;
			continue;
		}
		p++;
		if (*p == '!' || *p == '?') {
			while (p < end && *p != '>')
				p++;
			p = p < end ? p + 1 : end;
			continue;
		}
		if (*p == '/') {
			shutting = 1;
			p++;
		}
		q = past_tag(p, end);
		for (i = 0; i < NTAGS; i++) {
			const char *m = tags[i].name;

			for (k = 0; m[k] && p + k < q && low(p[k]) == m[k]; k++)
				;
			if (!m[k] && (p + k == q || space(p[k]) ||
				      p[k] == '/'))
				break;
		}
		if (i == NTAGS)			/* span and the rest */
			p = q < end ? q + 1 : end;
		else if (shutting) {
			close_tag(d, tags[i].tag);
			p = q < end ? q + 1 : end;
		} else {
			p = open_tag(d, i, p, q, end);
		}
	}
	settle(d);
	d->mark = d->used;
}

/* ------------------------------------------------------------------ *
 * Layout
 * ------------------------------------------------------------------ */
enum { B_TEXT, B_RULE, B_DOT, B_BAR, B_SHADE, B_IMG, B_FIELD, B_PIC };
enum { INK_TEXT, INK_DIM, INK_LINK };

struct style {
	u8  font, ink, under, pre, right;	/* right: 1 centre, 2 right */
	u16 foc;
};

struct flow {				/* a column being filled */
	struct doc *d;
	int x0, x1, y;
	int cx;				/* where the line has got to */
	int first;			/* box the line begins with */
	int up, down;			/* above and below its baseline */
	int gap;			/* space owed before what is next */
	int any;			/* something is in the column */
	int sp;				/* a word space is owed */
	int right;
	int lists, nest;
};

#define FIELD_H 28

static int font_up(int f) { return fb_font_ascent(f); }

/* How far something stands above the line it is on. Small things sit in
 * the middle of the letters, and pictures stand on the line. */
static int box_up(int kind, int font, int h)
{
	return kind == B_TEXT ? font_up(font) :
	       kind == B_PIC && h > 30 ? h : h / 2 + 5;
}

static struct box *new_box(struct flow *f, int kind)
{
	struct doc *d = f->d;
	struct box *b;

	if (d->nbox >= d->maxbox) {
		d->full = 1;
		return NULL;
	}
	b = &d->box[d->nbox++];
	memset(b, 0, sizeof(*b));
	b->kind = (u8)kind;
	return b;
}

static void pay_gap(struct flow *f)
{
	if (f->any)
		f->y += f->gap;
	f->gap = 0;
	f->any = 1;
}

static void owe(struct flow *f, int n)
{
	if (n > f->gap)
		f->gap = n;
}

/* Finish the line: put everything in it on one baseline. */
static void end_line(struct flow *f)
{
	struct doc *d = f->d;
	int i, dx = 0;

	f->sp = 0;
	if (f->first == d->nbox) {
		f->cx = f->x0;
		return;
	}
	if (f->right && f->cx < f->x1)
		dx = (f->x1 - f->cx) / (f->right == 1 ? 2 : 1);
	for (i = f->first; i < d->nbox; i++) {
		struct box *b = &d->box[i];
		int up = box_up(b->kind, b->font, b->h);

		b->x += dx;
		b->y = f->y + f->up - up;
	}
	f->y += f->up + f->down;
	f->first = d->nbox;
	f->up = f->down = 0;
	f->cx = f->x0;
}

/* Between two faces it is the narrower one's space that looks right. */
static int space_w(const struct style *st)
{
	return fb_char_wf(' ', st->font == FONT_MONO && !st->pre ? FONT_UI :
			  st->font);
}

static struct box *in_line(struct flow *f, int kind, int w, int h,
			   const struct style *st)
{
	struct box *b;
	int up = box_up(kind, st->font, h);
	int sp = f->sp && f->cx > f->x0 ? space_w(st) : 0;

	if (f->cx > f->x0 && f->cx + sp + w > f->x1) {
		end_line(f);
		sp = 0;
	}
	if (f->first == f->d->nbox) {
		pay_gap(f);
		f->right = st->right;
	}
	b = new_box(f, kind);
	if (!b)
		return NULL;
	b->x = f->cx + sp;
	b->w = (s16)w;
	b->h = (s16)h;
	b->font = st->font;
	b->ink = st->ink;
	b->under = st->under;
	b->foc = st->foc;
	f->cx = b->x + w;
	f->sp = 0;
	if (up > f->up)
		f->up = up;
	if (h - up > f->down)
		f->down = h - up;
	return b;
}

static int word_w(const char *s, u32 n, int font)
{
	int w = 0;

	while (n--)
		w += fb_char_wf(*s == NBSP ? ' ' : *s, font), s++;
	return w;
}

/* A word, or a piece of preformatted line. */
static void put_word(struct flow *f, const char *s, u32 n,
		     const struct style *st)
{
	struct doc *d = f->d;
	int w = word_w(s, n, st->font), sp, h = fb_font_line(st->font);
	struct box *b;

	while (n > 200 || (w > f->x1 - f->x0 && n > 1)) {
		u32 k = 0;			/* too long for any line */
		int pw = 0, room = f->x1 - f->cx -
				   (f->sp ? space_w(st) : 0);

		if (f->cx > f->x0 && room < 60) {
			end_line(f);
			room = f->x1 - f->x0;
		}
		while (k < n && k < 200) {
			int cw = word_w(s + k, 1, st->font);

			if (pw + cw > room && k)
				break;
			pw += cw;
			k++;
		}
		b = in_line(f, B_TEXT, pw, h, st);
		if (!b)
			return;
		b->s = s;
		b->n = (u16)k;
		s += k;
		n -= k;
		w = word_w(s, n, st->font);
		if (n)
			end_line(f);
	}
	if (!n)
		return;
	/* Straight on from the box before, if it is the same text. */
	b = d->nbox > f->first ? &d->box[d->nbox - 1] : NULL;
	sp = f->sp ? fb_char_wf(' ', st->font) : 0;
	if (b && b->kind == B_TEXT && b->s + b->n + (f->sp ? 1 : 0) == s &&
	    b->font == st->font && b->ink == st->ink && b->foc == st->foc &&
	    b->n + n < 240 && f->cx + sp + w <= f->x1) {
		b->n = (u16)(b->n + n + (f->sp ? 1 : 0));
		b->w = (s16)(b->w + sp + w);
		f->cx += sp + w;
		f->sp = 0;
		return;
	}
	b = in_line(f, B_TEXT, w, h, st);
	if (b) {
		b->s = s;
		b->n = (u16)n;
	}
}

static void put_text(struct flow *f, const char *s, u32 n,
		     const struct style *st)
{
	u32 i = 0, k;

	if (st->pre) {
		while (i < n) {
			for (k = i; k < n && s[k] != '\n' && s[k] != '\t'; k++)
				;
			if (k > i)
				put_word(f, s + i, k - i, st);
			if (k < n && s[k] == '\t') {
				int t = fb_char_wf(' ', st->font) * 8;

				f->cx = f->x0 + ((f->cx - f->x0) / t + 1) * t;
			} else if (k < n) {
				if (f->first == f->d->nbox) {
					pay_gap(f);
					f->y += fb_font_line(st->font);
				}
				end_line(f);
			}
			i = k + 1;
		}
		return;
	}
	while (i < n) {
		if (s[i] == ' ') {
			f->sp = f->cx > f->x0;
			i++;
			continue;
		}
		for (k = i; k < n && s[k] != ' '; k++)
			;
		put_word(f, s + i, k - i, st);
		i = k;
	}
}

static void put_string(struct flow *f, const char *s, const struct style *st)
{
	u32 n = strlen(s);
	char *t = take(f->d, n + 1);

	/* Boxes are at the other end of the block, so this cannot move
	 * them, only meet them. */
	if (!t || (u8 *)(t + n) >= (u8 *)&f->d->box[f->d->nbox])
		return;
	memcpy(t, s, n + 1);
	put_text(f, t, n, st);
}

static const char *button_label(const struct field *fl, char *b, int size)
{
	const struct node *n = fl->node;

	if (n->tag == T_BUTTON)
		return fl->label && fl->label[0] ? fl->label : "Button";
	if (fl->value[0])
		return fl->value;
	if (doc_attr(n, "alt", b, size) && b[0])
		return b;
	return is_reset(fl) ? "Reset" : attr_is(n, "type", "file") ?
	       "No files from here" : "Submit";
}

static const char *option_text(const struct field *fl, int i, char *b,
			       int size)
{
	struct node *o = option(fl->node, i);
	const char *s;

	strzcpy(b, "", (size_t)size);
	if (o && o->first && o->first->tag == T_TEXT) {
		s = o->first->s;
		while (*s == ' ')
			s++;
		strzcpy(b, s, (size_t)size);
		for (i = (int)strlen(b); i && b[i - 1] == ' '; )
			b[--i] = '\0';
	} else if (o) {
		doc_attr(o, "label", b, size);
	}
	return b;
}

static void field_size(const struct field *fl, int *w, int *h)
{
	char b[96];
	int i, m = 40;

	*h = FIELD_H;
	switch (fl->kind) {
	case FLD_CHECK:
	case FLD_RADIO:
		*w = *h = 18;
		break;
	case FLD_SELECT:
		for (i = 0; i < 400 && option(fl->node, i); i++) {
			int t = fb_text_wf(option_text(fl, i, b, sizeof(b)),
					   FONT_UI);
			if (t > m)
				m = t;
		}
		*w = (m > 300 ? 300 : m) + 36;
		break;
	case FLD_SUBMIT:
	case FLD_OTHER:
		*w = fb_text_wf(button_label(fl, b, sizeof(b)),
				FONT_UI_BOLD) + 28;
		break;
	default:
		i = fl->node->tag == T_TEXTAREA ? 40 :
		    attr_num(fl->node, "size", 20, 60);
		*w = (i < 3 ? 3 : i) * 8 + 20;
	}
}

static int next_style(const struct node *n, struct style *st)
{
	char b[12];

	switch (n->tag) {
	case T_H1:
	case T_H2:
		st->font = FONT_TITLE;
		break;
	case T_H3: case T_H4: case T_H5: case T_H6:
	case T_B: case T_STRONG: case T_TH: case T_DT: case T_LEGEND:
	case T_SUMMARY:
		if (st->font == FONT_UI)
			st->font = FONT_UI_BOLD;
		break;
	case T_PRE:
		st->pre = 1;
		/* fall through */
	case T_CODE: case T_KBD: case T_SAMP: case T_TT:
		st->font = FONT_MONO;
		break;
	case T_SMALL: case T_FIGCAPTION: case T_CAPTION:
		if (st->ink == INK_TEXT)
			st->ink = INK_DIM;
		break;
	case T_CENTER:
		st->right = 1;
		break;
	case T_U:
		st->under = 1;
		break;
	case T_A:
	case T_IFRAME:
		if (n->foc) {
			st->ink = INK_LINK;
			st->under = 1;
			st->foc = n->foc;
		}
		break;
	case T_TABLE:
		st->right = 0;
		break;
	}
	if (flags_of(n->tag) & F_BLOCK && n->tag != T_TABLE &&
	    n->tag != T_HR && doc_attr(n, "align", b, sizeof(b)))
		st->right = !strcasecmp(b, "center") ? 1 :
			    !strcasecmp(b, "right") ? 2 : 0;
	return 1;
}

/* Images are not shown, so this is what is said instead. */
static int img_label(const struct node *n, char *b, int size)
{
	const struct node *u;

	if (doc_attr(n, "alt", b, size))
		return b[0] && b[0] != ' ';
	for (u = n->up; u; u = u->up)
		if (u->tag == T_A && u->foc && u->first == u->last) {
			strcpy(b, "image");
			return 1;
		}
	return 0;
}

static int spacer(const struct node *n)
{
	return attr_num(n, "height", 99, 99) <= 2 ?
	       attr_num(n, "width", 0, 400) : 0;
}

/* ---- pictures ------------------------------------------------------- */
#define PIC_H_MAX 1400

/* width="300", "300px" or "50%", of `whole`. 0 for not said. */
static int attr_len(const struct node *n, const char *name, int whole)
{
	char b[16];
	int v = 0, i;

	if (!doc_attr(n, name, b, sizeof(b)))
		return 0;
	for (i = 0; b[i] >= '0' && b[i] <= '9'; i++)
		if (v < 100000)
			v = v * 10 + b[i] - '0';
	while (b[i] && b[i] != '%')
		i++;
	return b[i] ? whole * (v > 100 ? 100 : v) / 100 : v;
}

int doc_pic_box(const struct node *n, int maxw, int *w, int *h)
{
	const struct pic *p = n->pic;
	int aw, ah;

	if (!p || p->state == PIC_BAD || maxw < 1)
		return 0;
	aw = attr_len(n, "width", maxw);
	ah = attr_len(n, "height", 0);
	if (aw > 20000)
		aw = 20000;
	if (ah > 20000)
		ah = 20000;
	if (p->nw && p->nh) {
		if (!aw && !ah) {
			aw = p->nw;
			ah = p->nh;
		} else if (!ah) {
			ah = aw * p->nh / p->nw;
		} else if (!aw) {
			aw = ah * p->nw / p->nh;
		}
	}
	if (!aw || !ah)
		return 0;
	if (aw > 100000)
		aw = 100000;
	if (ah > 100000)
		ah = 100000;
	if (aw > maxw) {
		ah = ah * maxw / aw;
		aw = maxw;
	}
	if (ah > PIC_H_MAX) {
		aw = aw * PIC_H_MAX / ah;
		ah = PIC_H_MAX;
	}
	*w = aw < 1 ? 1 : aw;
	*h = ah < 1 ? 1 : ah;
	return 1;
}

static int usable(char *s, int size)
{
	return s[0] && (int)strlen(s) < size - 1 && strstr_ci(s, "data:") != s;
}

int doc_pic_src(const struct node *n, char *out, int size)
{
	/* The later ones are what pages use that mean to fill in src with
	 * a script when the reader gets there. */
	static const char *const name[] = { "src", "data-src",
		"data-lazy-src", "data-original", "srcset", "data-srcset" };
	int i;
	char *p;

	for (i = 0; i < 6; i++) {
		if (!doc_attr(n, name[i], out, size))
			continue;
		if (i >= 4) {			/* the first of a list */
			for (p = out; *p == ' ' || *p == '\n'; p++)
				;
			memmove(out, p, strlen(p) + 1);
			for (p = out; *p && *p != ' ' && *p != ','; p++)
				;
			*p = '\0';
		}
		if (usable(out, size))
			return 1;
	}
	out[0] = '\0';
	return 0;
}

static struct node *after(struct node *n)
{
	if (n->first)
		return n->first;
	while (n && !n->next)
		n = n->up;
	return n ? n->next : NULL;
}

void doc_pics(struct doc *d, void (*fn)(struct node *n))
{
	struct node *n;

	for (n = d->root->first; n; n = after(n))
		if (n->tag == T_IMG && !spacer(n) &&
		    attr_num(n, "width", 99, 99) > 2)
			fn(n);
}

/* ---- tables -------------------------------------------------------- */
struct wid { int cur, min, max; };

static void measure(const struct node *n, struct style st, struct wid *m,
		    int in, int nest);

static struct node *next_row(const struct node *t, struct node *r)
{
	struct node *n = r ? r->next : t->first, *g;

	g = r && r->up != t ? r->up : NULL;
	for (;;) {
		if (!n && g) {
			n = g->next;
			g = NULL;
		}
		if (!n)
			return NULL;
		if (n->tag == T_TR)
			return n;
		if (!g && (n->tag == T_TBODY || n->tag == T_THEAD ||
			   n->tag == T_TFOOT) && n->first) {
			g = n;
			n = n->first;
			continue;
		}
		n = n->next;
	}
}

static struct node *next_cell(const struct node *r, struct node *c)
{
	for (c = c ? c->next : r->first; c; c = c->next)
		if ((c->tag == T_TD || c->tag == T_TH) && !hidden(c))
			return c;
	return NULL;
}

struct cols {
	int n, pad;
	s16 min[COLS_MAX], max[COLS_MAX];
};

static void table_cols(struct node *t, struct style st, struct cols *c,
		       int nest)
{
	u8 busy[COLS_MAX];
	struct node *r, *k;
	int i, col;

	memset(c, 0, sizeof(*c));
	memset(busy, 0, sizeof(busy));
	t->data_table = attr_num(t, "border", 0, 9) > 0;
	for (r = next_row(t, NULL); r; r = next_row(t, r))
		for (k = next_cell(r, NULL); k; k = next_cell(r, k))
			if (k->tag == T_TH)
				t->data_table = 1;
	c->pad = t->data_table ? 8 : 3;
	next_style(t, &st);
	for (r = next_row(t, NULL); r; r = next_row(t, r)) {
		col = 0;
		for (k = next_cell(r, NULL); k; k = next_cell(r, k)) {
			int span = attr_num(k, "colspan", 1, COLS_MAX);
			int rows = attr_num(k, "rowspan", 1, 200);
			int min = 0, max = 0;

			while (col < COLS_MAX && busy[col])
				col++;
			if (col >= COLS_MAX)
				break;
			if (span < 1)
				span = 1;
			if (col + span > COLS_MAX)
				span = COLS_MAX - col;
			if (!k->maxw) {
				struct wid m = { 0, 0, 0 };
				struct style cs = st;

				next_style(k, &cs);
				measure(k->first, cs, &m, 0, nest + 1);
				k->minw = (s16)(m.min > 8000 ? 8000 : m.min + 1);
				k->maxw = (s16)(m.max > 8000 ? 8000 : m.max + 1);
			}
			min = k->minw - 1 + c->pad * 2;
			max = k->maxw - 1 + c->pad * 2;
			for (i = col; i < col + span; i++) {
				min -= c->min[i];
				max -= c->max[i];
			}
			/* What is over goes in equal parts. */
			for (i = 0; i < span; i++) {
				if (min > 0)
					c->min[col + i] = (s16)(c->min[col + i]
						+ (min + i) / span);
				if (max > 0)
					c->max[col + i] = (s16)(c->max[col + i]
						+ (max + i) / span);
				if (c->max[col + i] < c->min[col + i])
					c->max[col + i] = c->min[col + i];
				if (rows > 1)
					busy[col + i] = (u8)rows;
			}
			col += span;
			if (col > c->n)
				c->n = col;
		}
		for (i = 0; i < COLS_MAX; i++)
			if (busy[i])
				busy[i]--;
	}
}

static void widen(struct wid *m, int w, int in)
{
	if (w + in > m->min)
		m->min = w + in;
	m->cur += w;
	if (m->cur + in > m->max)
		m->max = m->cur + in;
}

static void measure(const struct node *n, struct style st, struct wid *m,
		    int in, int nest)
{
	char b[96];

	for (; n; n = n->next) {
		struct style s2 = st;
		int block = flags_of(n->tag) & F_BLOCK, w, h, in2 = in;
		u32 i, k;

		if (n->tag != T_TEXT && hidden(n))
			continue;
		if (n->tag == T_TEXT) {
			for (i = 0; i < n->n; i = k + 1) {
				char e = st.pre ? '\n' : ' ';

				for (k = i; k < n->n && n->s[k] != e; k++)
					;
				w = word_w(n->s + i, k - i, st.font);
				if (st.pre) {
					m->cur = 0;
					widen(m, w > 240 ? 240 : w, in);
					m->cur = w;
					if (w + in > m->max)
						m->max = w + in;
				} else if (k > i) {
					widen(m, w > 400 ? 400 : w, in);
				}
				if (!st.pre && k < n->n)
					m->cur += fb_char_wf(' ', st.font);
			}
			continue;
		}
		if (block || n->tag == T_BR)
			m->cur = 0;
		if (n->tag == T_IMG) {
			if (!spacer(n) && doc_pic_box(n, 800, &w, &h)) {
				/* It can be squeezed, but not to nothing. */
				if ((w < 140 ? w : 140) + in > m->min)
					m->min = (w < 140 ? w : 140) + in;
				m->cur += w;
				if (m->cur + in > m->max)
					m->max = m->cur + in;
			} else if (img_label(n, b, sizeof(b)))
				widen(m, fb_text_wf(b, FONT_UI) > 160 ? 160 :
				      fb_text_wf(b, FONT_UI) + 14, in);
			else if (spacer(n))
				widen(m, spacer(n), in);
			continue;
		}
		if (n->field) {
			if (n->field->kind != FLD_HIDDEN) {
				field_size(n->field, &w, &h);
				widen(m, w + 6, in);
			}
			continue;
		}
		if (n->tag == T_TABLE && nest < NEST_MAX) {
			struct cols c;
			int min = 0, max = 0, j;

			table_cols((struct node *)n, st, &c, nest);
			for (j = 0; j < c.n; j++) {
				min += c.min[j];
				max += c.max[j];
			}
			if (min + in > m->min) m->min = min + in;
			if (max + in > m->max) m->max = max + in;
			continue;
		}
		next_style(n, &s2);
		if (n->tag == T_UL || n->tag == T_OL || n->tag == T_DD ||
		    n->tag == T_BLOCKQUOTE || n->tag == T_FIELDSET)
			in2 += 24;
		measure(n->first, s2, m, in2, nest);
		if (block)
			m->cur = 0;
	}
}

static void walk(struct flow *f, struct node *n, struct style st);

static void put_table(struct flow *f, struct node *t, struct style st)
{
	struct cols c;
	s16 at[COLS_MAX + 1];
	u8 busy[COLS_MAX];
	int owed[COLS_MAX];		/* how far down a tall cell goes */
	int i, col, min = 0, max = 0, avail = f->x1 - f->x0, x0 = f->x0, tw;
	struct node *r, *k;
	char b[12];

	table_cols(t, st, &c, f->nest);
	if (!c.n)
		return;
	for (i = 0; i < c.n; i++) {
		min += c.min[i];
		max += c.max[i];
	}
	tw = max;
	if (doc_attr(t, "width", b, sizeof(b)) && b[0] && strchr(b, '%')) {
		i = atoi(b);
		if (i > 0 && i <= 100 && avail * i / 100 > tw)
			tw = avail * i / 100;
	}
	if (tw > avail)
		tw = avail;
	at[0] = 0;
	for (i = 0, col = 0; i < c.n; i++) {
		int w;

		if (tw >= max)			/* room to spare */
			w = c.max[i] + (max ? (tw - max) * c.max[i] / max : 0);
		else if (tw > min && max > min)
			w = c.min[i] + (c.max[i] - c.min[i]) * (tw - min) /
				       (max - min);
		else				/* not even enough */
			w = min ? c.min[i] * tw / min : 0;
		if (w < c.pad * 2 + 4)
			w = c.pad * 2 + 4;
		col += w;
		at[i + 1] = (s16)(col > 16000 ? 16000 : col);
	}
	if (st.right || doc_attr(t, "align", b, sizeof(b)))
		if (st.right == 1 || !strcasecmp(b, "center"))
			x0 += avail > at[c.n] ? (avail - at[c.n]) / 2 : 0;

	next_style(t, &st);
	pay_gap(f);
	memset(busy, 0, sizeof(busy));
	memset(owed, 0, sizeof(owed));
	for (r = next_row(t, NULL); r; r = next_row(t, r)) {
		int bottom = f->y, vpad = t->data_table ? 5 : 1;
		int last = !next_row(t, r);
		struct style rs = st;

		if (hidden(r))
			continue;
		if (r->up->tag == T_THEAD && rs.font == FONT_UI)
			rs.font = FONT_UI_BOLD;
		next_style(r, &rs);
		r->y = f->y;
		col = 0;
		for (k = next_cell(r, NULL); k; k = next_cell(r, k)) {
			int span = attr_num(k, "colspan", 1, COLS_MAX);
			int rows = attr_num(k, "rowspan", 1, 200);
			struct flow g = *f;
			struct style cs = rs;

			while (col < c.n && busy[col])
				col++;
			if (col >= c.n)
				break;
			if (span < 1)
				span = 1;
			if (col + span > c.n)
				span = c.n - col;
			next_style(k, &cs);
			g.x0 = x0 + at[col] + c.pad;
			g.x1 = x0 + at[col + span] - c.pad;
			g.cx = g.x0;
			g.y = f->y + vpad;
			g.first = f->d->nbox;
			g.gap = g.any = g.sp = g.up = g.down = g.lists = 0;
			g.nest = f->nest + 1;
			k->y = f->y;
			walk(&g, k->first, cs);
			end_line(&g);
			g.y += vpad;
			for (i = col; i < col + span; i++) {
				owed[i] = 0;
				if (rows > 1) {
					busy[i] = (u8)rows;
					owed[i] = g.y;
				}
			}
			if (rows <= 1 && g.y > bottom)
				bottom = g.y;
			col += span;
		}
		for (i = 0; i < c.n; i++) {
			if (busy[i])
				busy[i]--;
			if ((!busy[i] || last) && owed[i] > bottom)
				bottom = owed[i];
		}
		f->y = bottom;
		if (t->data_table && !last) {
			struct box *bx = new_box(f, B_RULE);

			if (bx) {
				bx->x = x0;
				bx->y = f->y;
				bx->w = at[c.n];
				bx->h = 1;
			}
			f->y++;
		}
	}
	f->first = f->d->nbox;
	f->cx = f->x0;
}

/* ---- everything else ----------------------------------------------- */
static int space_around(int tag)
{
	switch (tag) {
	case T_H1: case T_H2:
		return 16;
	case T_H3: case T_H4: case T_H5: case T_H6:
		return 12;
	case T_P: case T_BLOCKQUOTE: case T_PRE: case T_UL: case T_OL:
	case T_DL: case T_TABLE: case T_FIGURE: case T_HR: case T_MENU:
	case T_FIELDSET:
		return 10;
	default:
		return 0;
	}
}

static void walk(struct flow *f, struct node *n, struct style st)
{
	struct doc *d = f->d;
	int num = 1, was = 0;
	char b[96];

	if (n && n->up && n->up->tag == T_OL)
		num = attr_num(n->up, "start", 1, 100000);
	for (; n && !d->full; was = n->tag, n = n->next) {
		struct style s2 = st;
		int fl, x0 = f->x0, w, h, bar = -1, gap;
		struct box *bx;

		n->y = f->y + (f->any ? f->gap : 0);
		if (n->tag == T_TEXT) {
			put_text(f, n->s, n->n, &st);
			continue;
		}
		if (hidden(n))
			continue;
		fl = flags_of(n->tag);
		next_style(n, &s2);
		/* Links with nothing between them had CSS to keep them
		 * apart. */
		if (n->tag == T_A && was == T_A && !st.pre)
			f->sp = f->cx > f->x0;
		if (!(fl & F_BLOCK)) {
			switch (n->tag) {
			case T_BR:
				if (f->first == d->nbox) {
					pay_gap(f);
					f->y += fb_font_line(st.font);
				}
				end_line(f);
				continue;
			case T_IMG:
				if (n->pic) {
					n->pic->y = n->y;
					n->pic->laid = 1;
				}
				if (!spacer(n) && doc_pic_box(n, f->x1 - f->x0,
							      &w, &h)) {
					bx = in_line(f, B_PIC, w, h, &s2);
					if (bx)
						bx->s = (const char *)n->pic;
					continue;
				}
				if (img_label(n, b, sizeof(b))) {
					char *t;

					w = fb_text_wf(b, FONT_UI) + 14;
					if (w > f->x1 - f->x0)
						w = f->x1 - f->x0;
					t = take(d, strlen(b) + 1);
					if (!t)
						continue;
					strcpy(t, b);
					s2.font = FONT_UI;
					bx = in_line(f, B_IMG, w, UI_LINE + 4,
						     &s2);
					if (bx) {
						bx->s = t;
						bx->n = (u16)strlen(t);
					}
				} else if (spacer(n)) {
					in_line(f, B_IMG, spacer(n), 1, &s2);
				}
				continue;
			case T_IFRAME:
				if (n->foc)
					put_string(f, "[another page is shown "
						   "here]", &s2);
				continue;
			case T_BUTTON:
				if (!n->field)
					break;
				/* fall through */
			case T_SELECT:
			case T_INPUT:
			case T_TEXTAREA:
				if (!n->field || n->field->kind == FLD_HIDDEN)
					continue;
				field_size(n->field, &w, &h);
				if (w > f->x1 - f->x0)
					w = f->x1 - f->x0;
				s2.foc = n->foc;
				s2.font = FONT_UI;
				bx = in_line(f, B_FIELD, w, h, &s2);
				if (bx)
					bx->s = (const char *)n->field;
				f->cx += 4;
				f->sp = 1;
				continue;
			}
			walk(f, n->first, s2);
			continue;
		}

		end_line(f);
		gap = space_around(n->tag);
		if (f->lists && (n->tag == T_UL || n->tag == T_OL))
			gap = 0;
		owe(f, gap);
		n->y = f->y + (f->any ? f->gap : 0);
		switch (n->tag) {
		case T_HR:
			pay_gap(f);
			bx = new_box(f, B_RULE);
			if (bx) {
				bx->x = f->x0;
				bx->y = f->y;
				bx->w = (s16)(f->x1 - f->x0);
				bx->h = 1;
			}
			f->y++;
			f->first = d->nbox;
			break;
		case T_TABLE: {
			struct node *k;

			/* What is loose in the table goes above it. */
			for (k = n->first; k; k = k->next)
				if (k->tag == T_CAPTION) {
					struct style cs = s2;

					next_style(k, &cs);
					walk(f, k->first, cs);
					end_line(f);
					owe(f, 4);
				}
			if (f->nest < NEST_MAX) {
				/* Not s2: where the table goes is up to the
				 * alignment around it, not in it. */
				put_table(f, n, st);
				break;
			}
			walk(f, n->first, s2);
			break;
		}
		case T_LI:
			owe(f, 2);
			pay_gap(f);
			n->y = f->y;
			if (n->up->tag == T_OL) {
				struct flow g = *f;

				num = attr_num(n, "value", num, 100000);
				snprintf(b, sizeof(b), "%d.", num++);
				g.x0 = f->x0 - 40;
				g.x1 = f->x0 - 6;
				g.cx = g.x0;
				s2.right = 2;
				put_string(&g, b, &s2);
				end_line(&g);
				s2.right = st.right;
			} else {
				bx = new_box(f, B_DOT);
				if (bx) {
					bx->x = f->x0 - 14;
					bx->y = f->y + UI_LINE / 2 - 1;
					bx->w = bx->h = 5;
					bx->ink = (u8)(f->lists > 1);
				}
			}
			f->first = d->nbox;
			f->gap = 0;
			f->any = 0;	/* so a <p> starts beside the dot */
			walk(f, n->first, s2);
			end_line(f);
			if (!f->any)
				f->y += UI_LINE;
			f->any = 1;
			break;
		case T_BLOCKQUOTE:
		case T_PRE:
			pay_gap(f);
			bar = d->nbox;
			bx = new_box(f, n->tag == T_PRE ? B_SHADE : B_BAR);
			if (bx) {
				bx->x = f->x0;
				bx->y = f->y;
				bx->w = (s16)(n->tag == T_PRE ?
					      f->x1 - f->x0 : 3);
			}
			f->first = d->nbox;
			f->any = 0;
			w = f->x1;
			if (n->tag == T_PRE) {
				f->x0 += 10;
				f->x1 -= 10;
				f->y += 8;
			} else {
				f->x0 += 18;
			}
			f->cx = f->x0;
			walk(f, n->first, s2);
			end_line(f);
			f->x1 = w;
			if (n->tag == T_PRE)
				f->y += 8;
			if (bx)
				d->box[bar].h = (s16)(f->y - bx->y > 32000 ?
						      32000 : f->y - bx->y);
			f->any = 1;
			break;
		default:
			if (n->tag == T_UL || n->tag == T_OL ||
			    n->tag == T_MENU || n->tag == T_DD)
				if (f->x1 - f->x0 > 120)
					f->x0 += f->lists || n->tag == T_DD ||
						 n->tag != T_OL ? 24 : 30;
			if (n->tag == T_UL || n->tag == T_OL)
				f->lists++;
			f->cx = f->x0;
			walk(f, n->first, s2);
			end_line(f);
			if (n->tag == T_UL || n->tag == T_OL)
				f->lists--;
		}
		f->x0 = x0;
		f->cx = x0;
		owe(f, n->tag == T_H1 || n->tag == T_H2 ? 8 :
		       gap > 10 ? 6 : gap);
	}
}

void doc_layout(struct doc *d, int width)
{
	struct flow f;
	struct style st = { FONT_UI, INK_TEXT, 0, 0, 0, 0 };
	struct node *n;
	u32 at = (d->cap - (d->cap - d->mark) * 7 / 8) & ~3u;

	/* Boxes have the top of the block, and the few strings that layout
	 * makes up itself go in between. */
	d->used = d->mark;
	d->full = 0;
	d->box = (struct box *)(d->mem + at);
	d->maxbox = (int)((d->cap - at) / sizeof(struct box));
	d->nbox = 0;
	/* Cells may have pictures in them now that they had not before. */
	for (n = d->root; n; n = after(n))
		n->maxw = 0;
	memset(&f, 0, sizeof(f));
	f.d = d;
	f.x1 = width < 120 ? 120 : width;
	if (d->root->tag == T_PRE)
		next_style(d->root, &st);
	walk(&f, d->root->first, st);
	end_line(&f);
	d->height = f.y;
}

/* ------------------------------------------------------------------ *
 * Drawing
 * ------------------------------------------------------------------ */
static void draw_field(const struct field *fl, int x, int y, int w, int h,
		       int at, int hover, int typing)
{
	char b[FIELD_MAX];
	const char *s;
	int i, n, tw;

	switch (fl->kind) {
	case FLD_CHECK:
	case FLD_RADIO:
		fb_round_rect_aa(x, y, w, h, fl->kind == FLD_RADIO ? h / 2 : 4,
				 fl->on ? C_FILL : C_FIELD, 255);
		fb_round_frame_aa(x, y, w, h, fl->kind == FLD_RADIO ? h / 2 : 4,
				  at ? C_ACCENT : fl->on ? C_FILL : C_TEXT_3,
				  255, at ? 2 : 1);
		if (fl->on && fl->kind == FLD_RADIO)
			fb_circle(x + w / 2, y + h / 2, 3, C_WHITE, 255);
		else if (fl->on) {
			fb_line(x + 4, y + 9, x + 8, y + 13, 2, C_WHITE, 255);
			fb_line(x + 8, y + 13, x + 14, y + 5, 2, C_WHITE, 255);
		}
		return;
	case FLD_SUBMIT:
	case FLD_OTHER:
		ui_button(x, y, w, h, button_label(fl, b, sizeof(b)),
			  0, !fl->disabled, at ? BTN_PRIMARY : BTN_NORMAL);
		return;
	}
	(void)hover;
	fb_round_rect_aa(x, y, w, h, 6, C_FIELD, 255);
	fb_round_frame_aa(x, y, w, h, 6, at ? C_ACCENT : C_SEP, 255,
			  at ? 2 : 1);
	if (fl->kind == FLD_SELECT) {
		ui_text_fit(x + 10, y + (h - UI_LINE) / 2, w - 32,
			    option_text(fl, fl->pick, b, sizeof(b)), FONT_UI,
			    C_TEXT);
		fb_line(x + w - 18, y + h / 2 - 2, x + w - 14, y + h / 2 + 2,
			2, C_TEXT_2, 255);
		fb_line(x + w - 14, y + h / 2 + 2, x + w - 10, y + h / 2 - 2,
			2, C_TEXT_2, 255);
		return;
	}
	strzcpy(b, fl->value, sizeof(b));
	for (i = 0; b[i]; i++)
		if (fl->kind == FLD_PASSWORD)
			b[i] = '*';
		else if (b[i] == '\n' || b[i] == NBSP)
			b[i] = ' ';
	n = i;
	s = b;
	if (!n && !typing) {
		doc_attr(fl->node, "placeholder", b, sizeof(b));
		ui_text_fit(x + 10, y + (h - UI_LINE) / 2, w - 16, b, FONT_UI,
			    C_TEXT_3);
		return;
	}
	/* The end is where the typing is, so that is the part to show. */
	while (typing && *s && fb_text_wf(s, FONT_UI) > w - 22)
		s++;
	ui_text_fit(x + 10, y + (h - UI_LINE) / 2, w - 16, s, FONT_UI, C_TEXT);
	tw = fb_text_wf(s, FONT_UI);
	if (typing)
		fb_fill(x + 11 + tw, y + 6, 2, h - 12, C_ACCENT);
}

static int bright(u32 c)
{
	return (int)((c >> 16 & 255) * 3 + (c >> 8 & 255) * 6 + (c & 255));
}

static void draw_pic(const struct pic *p, int x, int y, int w, int h, int at,
		     int hover)
{
	int pw = w, ph = h;

	if (p->state != PIC_READY) {
		if (w > 8 && h > 8)
			fb_round_rect_aa(x, y, w, h, 4, C_FIELD, 255);
	} else {
		/* Whole and undistorted in the room the page gave it. */
		if (p->nw * h > p->nh * w)
			ph = p->nh * w / p->nw;
		else
			pw = p->nw * h / p->nh;
		if (pw * 33 >= w * 32)
			pw = w;
		if (ph * 33 >= h * 32)
			ph = h;
		if (pw < 1)
			pw = 1;
		if (ph < 1)
			ph = 1;
		x += (w - pw) / 2;
		y += (h - ph) / 2;
		/* Pictures with holes in are drawn for white pages, and
		 * black on black is no picture at all. */
		if (p->alpha && bright(C_WIN) < 1280)
			fb_round_rect_aa(x, y, pw, ph, 4, RGB(0xec, 0xec, 0xec),
					 255);
		fb_image(x, y, pw, ph, p->px, p->pw, p->ph);
	}
	if (at || hover)
		fb_round_frame_aa(x - 2, y - 2, pw + 4, ph + 4, 4, C_ACCENT,
				  at ? 255 : 130, 2);
}

void doc_draw(struct doc *d, int x, int y, int h, int scroll, int at,
	      int hover, int typing)
{
	char b[256];
	int i, j;

	for (i = 0; i < d->nbox; i++) {
		const struct box *k = &d->box[i];
		int bx = x + k->x, by = y + k->y - scroll, on;
		u32 ink;

		if (by + k->h < y - 4 || by > y + h + 4)
			continue;
		on = k->foc && k->foc == at;
		ink = k->ink == INK_LINK ? C_ACCENT_T :
		      k->ink == INK_DIM ? C_TEXT_2 : C_TEXT;
		switch (k->kind) {
		case B_RULE:
			fb_fill(bx, by, k->w, 1, C_SEP);
			break;
		case B_DOT:
			if (k->ink)
				fb_round_frame_aa(bx, by, 5, 5, 2, C_TEXT_3,
						  255, 1);
			else
				fb_round_rect_aa(bx, by, 5, 5, 2, C_TEXT_3,
						 255);
			break;
		case B_BAR:
			fb_fill(bx, by, k->w, k->h, C_ACCENT);
			break;
		case B_SHADE:
			fb_round_rect_aa(bx, by, k->w, k->h, 8, C_FIELD, 255);
			break;
		case B_FIELD:
			draw_field((const struct field *)k->s, bx, by, k->w,
				   k->h, on, k->foc == hover,
				   on && typing);
			break;
		case B_PIC:
			draw_pic((const struct pic *)k->s, bx, by, k->w, k->h,
				 on, k->foc && k->foc == hover);
			break;
		case B_IMG:
			if (!k->n)
				break;
			fb_round_frame_aa(bx, by, k->w, k->h, 5,
					  on ? C_ACCENT : C_SEP, 255,
					  on ? 2 : 1);
			ui_text_fit(bx + 7, by + 2, k->w - 10, k->s, FONT_UI,
				    k->foc ? C_ACCENT_T : C_TEXT_2);
			break;
		default:
			for (j = 0; j < k->n; j++)
				b[j] = k->s[j] == NBSP ? ' ' : k->s[j];
			b[j] = '\0';
			if (on) {
				/* No wider than it must be: a full stop may
				 * be the very next thing. */
				fb_round_rect_aa(bx - 1, by - 1, k->w + 2,
						 k->h + 2, 3, C_FILL, 255);
				ink = C_WHITE;
			}
			fb_text_f(bx, by, b, k->font, ink);
			if (k->under)
				fb_fill_alpha(bx, by + font_up(k->font) + 2,
					      k->w, 1, ink,
					      k->foc && k->foc == hover ? 255 :
					      110);
		}
	}
}

int doc_hit(struct doc *d, int x, int y)
{
	int i;

	for (i = 0; i < d->nbox; i++) {
		const struct box *b = &d->box[i];

		if (b->foc && x >= b->x - 2 && x < b->x + b->w + 2 &&
		    y >= b->y - 1 && y < b->y + b->h + 1)
			return b->foc;
	}
	return 0;
}

struct node *doc_foc(struct doc *d, int foc)
{
	struct node *n;

	for (n = d->focs; n; n = n->next_foc)
		if (n->foc == foc)
			return n;
	return NULL;
}

int doc_foc_box(struct doc *d, int foc, int *y, int *h)
{
	int i;

	for (i = 0; i < d->nbox; i++)
		if (d->box[i].foc == foc) {
			*y = d->box[i].y;
			*h = d->box[i].h;
			return 1;
		}
	return 0;
}

const char *doc_mark(struct doc *d, int scroll, int *off)
{
	int i;

	for (i = 0; i < d->nbox; i++) {
		const struct box *b = &d->box[i];

		/* What layout wrote for itself will not be there again. */
		if (b->kind != B_TEXT || b->y < scroll ||
		    (const u8 *)b->s < d->mem ||
		    (const u8 *)b->s >= d->mem + d->mark)
			continue;
		*off = b->y - scroll;
		return b->s;
	}
	return NULL;
}

int doc_find(struct doc *d, const char *mark)
{
	int i;

	for (i = 0; i < d->nbox; i++) {
		const struct box *b = &d->box[i];

		if (b->kind == B_TEXT && mark >= b->s && mark < b->s + b->n)
			return b->y;
	}
	return -1;
}

int doc_anchor(struct doc *d, const char *id)
{
	struct node *n = d->root->first;
	char b[128];

	while (n) {
		if (n->tag != T_TEXT &&
		    ((doc_attr(n, "id", b, sizeof(b)) && !strcmp(b, id)) ||
		     (n->tag == T_A && doc_attr(n, "name", b, sizeof(b)) &&
		      !strcmp(b, id))))
			return n->y;
		if (n->first) {
			n = n->first;
			continue;
		}
		while (n && !n->next)
			n = n->up;
		if (n)
			n = n->next;
	}
	return strcasecmp(id, "top") ? -1 : 0;
}

/* ------------------------------------------------------------------ *
 * Forms
 * ------------------------------------------------------------------ */
int is_reset(const struct field *f) { return attr_is(f->node, "type", "reset"); }

void doc_pick(struct doc *d, struct field *f, int by)
{
	struct field *g;
	char a[64], b[64];

	if (f->kind == FLD_CHECK) {
		f->on = !f->on;
	} else if (f->kind == FLD_RADIO) {
		doc_attr(f->node, "name", a, sizeof(a));
		for (g = d->fields; g; g = g->next)
			if (g->kind == FLD_RADIO && g->form == f->form) {
				doc_attr(g->node, "name", b, sizeof(b));
				if (!strcmp(a, b))
					g->on = 0;
			}
		f->on = 1;
	} else if (f->kind == FLD_SELECT) {
		int i = f->pick + by;

		if (i >= 0 && option(f->node, i))
			f->pick = (s16)i;
		else if (by > 0)
			f->pick = 0;
	}
}

void doc_reset(struct doc *d, struct field *by)
{
	struct field *f;

	for (f = d->fields; f; f = f->next) {
		if (f->form != by->form)
			continue;
		f->on = f->was_on;
		f->pick = f->was_pick;
		if (f->kind == FLD_TEXT || f->kind == FLD_PASSWORD)
			if (!doc_attr(f->node, "value", f->value, FIELD_MAX))
				f->value[0] = '\0';
	}
}

static int put_enc(char *out, int size, int n, const char *s)
{
	static const char hex[] = "0123456789ABCDEF";

	for (; *s; s++) {
		char c = *s == NBSP ? ' ' : *s;

		if (n + 4 >= size)
			return -1;
		if ((low(c) >= 'a' && low(c) <= 'z') || (c >= '0' && c <= '9') ||
		    c == '-' || c == '_' || c == '.' || c == '*') {
			out[n++] = c;
		} else if (c == ' ') {
			out[n++] = '+';
		} else {
			out[n++] = '%';
			out[n++] = hex[(u8)c >> 4];
			out[n++] = hex[(u8)c & 15];
		}
	}
	out[n] = '\0';
	return n;
}

int doc_submit(struct doc *d, struct field *by, char *action, int asize,
	       char *out, int size)
{
	struct field *f;
	char name[96], v[FIELD_MAX];
	int n = 0;

	action[0] = out[0] = '\0';
	if (!by->form)
		return 0;
	doc_attr(by->form, "action", action, asize);
	if (by->kind == FLD_SUBMIT &&
	    doc_attr(by->node, "formaction", v, sizeof(v)))
		strzcpy(action, v, (size_t)asize);
	for (f = d->fields; f; f = f->next) {
		if (f->form != by->form || f->disabled ||
		    !doc_attr(f->node, "name", name, sizeof(name)) || !name[0])
			continue;
		strcpy(v, f->value);
		switch (f->kind) {
		case FLD_CHECK:
		case FLD_RADIO:
			if (!f->on)
				continue;
			if (!doc_attr(f->node, "value", NULL, 0))
				strcpy(v, "on");
			break;
		case FLD_SELECT: {
			struct node *o = option(f->node, f->pick);

			if (!o)
				continue;
			if (!doc_attr(o, "value", v, sizeof(v)))
				option_text(f, f->pick, v, sizeof(v));
			break;
		}
		case FLD_SUBMIT:
			if (f != by)
				continue;
			break;
		case FLD_OTHER:
			continue;
		}
		if (n)
			out[n++] = '&';
		n = put_enc(out, size, n, name);
		if (n < 0 || n + 2 >= size)
			return 0;
		out[n++] = '=';
		n = put_enc(out, size, n, v);
		if (n < 0)
			return 0;
	}
	return attr_is(by->form, "method", "post") ? 2 : 1;
}
