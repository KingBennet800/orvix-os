/* Orvix OS - SVG: drawings as words
 *
 * Read into a little tree first, since things are often used before they
 * are explained, and then drawn at whatever size is asked for. Filters,
 * scripts and things that move are left out.
 */
#include "vec.h"
#include "picture.h"

/* ------------------------------------------------------------------ *
 * The tree
 * ------------------------------------------------------------------ */
struct str { const char *s; u32 n; };
struct attr { struct str k, v; };
struct node {
	struct str tag;			/* n is 0 for words between tags */
	struct attr *a;
	u32 na;
	struct str text;
	struct node *up, *kid, *last, *next;
};
struct rule {				/* "tag.class", "#id"... */
	struct str tag, cls, id, body;
	int rank;
};

struct chunk { struct chunk *next; u32 used, size; };
struct st;

#define RULES 512
#define DEEP  24

struct svg {
	struct chunk *mem;
	u32 total;
	struct node *root;
	struct rule *rule;
	int nrule;
	struct vcanvas cv;
	struct vpath path, tmp;
	int depth;
	u32 work;			/* shapes so far */
	u32 from;			/* vec_work at the start */
	const struct st *owner;		/* of the arrowhead being drawn */
	struct vpath *corner;		/* where a path's pieces meet */
	fx  vw, vh;			/* what a % is of */
};

static void *get(struct svg *g, u32 n)
{
	struct chunk *c = g->mem;
	u32 size;
	u8 *p;

	n = (n + 7) & ~7u;
	if (!c || c->size - c->used < n) {
		size = n > 16000 ? n : 16000;
		if (g->total + size > 16u << 20)
			return NULL;
		c = kmalloc(sizeof(*c) + size);
		if (!c)
			return NULL;
		c->next = g->mem;
		c->used = 0;
		c->size = size;
		g->mem = c;
		g->total += size;
	}
	p = (u8 *)(c + 1) + c->used;
	c->used += n;
	memset(p, 0, n);
	return p;
}

static int is(struct str s, const char *w)
{
	return s.n == strlen(w) && !memcmp(s.s, w, s.n);
}

static int same(struct str a, struct str b)
{
	return a.n == b.n && !memcmp(a.s, b.s, a.n);
}

static int blank(int c)
{
	return c == ' ' || c == '\n' || c == '\t' || c == '\r';
}

static struct str trim(struct str s)
{
	while (s.n && blank(s.s[0])) {
		s.s++;
		s.n--;
	}
	while (s.n && blank(s.s[s.n - 1]))
		s.n--;
	return s;
}

static int name_char(int c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' ||
	       (c >= '0' && c <= '9') || c == '_' || c == ':' || c == '.' ||
	       c >= 128;
}

static struct str bare(struct str s)	/* without "svg:" in front */
{
	u32 i;

	for (i = 0; i < s.n; i++)
		if (s.s[i] == ':')
			return (struct str){ s.s + i + 1, s.n - i - 1 };
	return s;
}

static const char *find(const char *p, const char *end, const char *what)
{
	u32 n = (u32)strlen(what);

	for (; (u32)(end - p) >= n; p++)
		if (*p == *what && !memcmp(p, what, n))
			return p;
	return NULL;
}

static void hang(struct node *up, struct node *n)
{
	n->up = up;
	if (up->last)
		up->last->next = n;
	else
		up->kid = n;
	up->last = n;
}

static int parse(struct svg *g, const char *p, const char *end)
{
	struct node *top = get(g, sizeof(*top)), *at = top, *n;
	struct attr a[64];
	const char *q;
	u32 count = 0;

	if (!top)
		return 0;
	while (p < end) {
		if (*p != '<') {
			for (q = p; p < end && *p != '<'; p++)
				;
			if (at != top) {
				n = get(g, sizeof(*n));
				if (!n)
					return 0;
				n->text = (struct str){ q, (u32)(p - q) };
				hang(at, n);
			}
			continue;
		}
		if (end - p > 4 && !memcmp(p, "<!--", 4)) {
			p = find(p, end, "-->");
			if (!p)
				break;
			p += 3;
			continue;
		}
		if (end - p > 9 && !memcmp(p, "<![CDATA[", 9)) {
			q = p + 9;
			p = find(q, end, "]]>");
			if (!p)
				break;
			n = get(g, sizeof(*n));
			if (!n)
				return 0;
			n->text = (struct str){ q, (u32)(p - q) };
			hang(at, n);
			p += 3;
			continue;
		}
		p++;
		if (p < end && (*p == '?' || *p == '!')) {
			int deep = 0;

			for (; p < end && (*p != '>' || deep); p++)
				deep += *p == '[' ? 1 : *p == ']' ? -1 : 0;
			p++;
			continue;
		}
		if (p < end && *p == '/') {
			while (p < end && *p != '>')
				p++;
			p++;
			if (at->up)
				at = at->up;
			continue;
		}
		for (q = p; p < end && name_char((u8)*p); p++)
			;
		if (p == q)
			continue;
		if (++count > 200000 || !(n = get(g, sizeof(*n))))
			return 0;
		n->tag = bare((struct str){ q, (u32)(p - q) });
		while (p < end && *p != '>') {
			struct str k, v = { "", 0 };
			char quote;

			if (!name_char((u8)*p)) {
				p++;
				continue;
			}
			for (q = p; p < end && name_char((u8)*p); p++)
				;
			k = (struct str){ q, (u32)(p - q) };
			while (p < end && blank(*p))
				p++;
			if (p < end && *p == '=') {
				p++;
				while (p < end && blank(*p))
					p++;
				if (p >= end)
					break;
				quote = *p;
				if (quote != '"' && quote != '\'')
					continue;
				for (q = ++p; p < end && *p != quote; p++)
					;
				v = (struct str){ q, (u32)(p - q) };
				p++;
			}
			if (k.n > 6 && !memcmp(k.s, "xlink:", 6))
				k = bare(k);
			if (n->na < 64) {
				a[n->na].k = k;
				a[n->na++].v = v;
			}
		}
		n->a = get(g, n->na * sizeof(a[0]) + 1);
		if (!n->a)
			return 0;
		memcpy(n->a, a, n->na * sizeof(a[0]));
		hang(at, n);
		if (!g->root && is(n->tag, "svg"))
			g->root = n;
		if (p > q && p < end && p[-1] != '/')
			at = n;
		p++;
	}
	return g->root != NULL;
}

/* ------------------------------------------------------------------ *
 * Style: in the tag, in a sheet, in words
 * ------------------------------------------------------------------ */
static struct str attr(const struct node *n, const char *k)
{
	u32 i;

	for (i = 0; i < n->na; i++)
		if (is(n->a[i].k, k))
			return n->a[i].v;
	return (struct str){ NULL, 0 };
}

/* "a: b; c: d" */
static struct str decl(struct str s, const char *k)
{
	struct str out = { NULL, 0 }, name;
	const char *p = s.s, *end = s.s + s.n, *q;

	while (p < end) {
		for (q = p; p < end && *p != ':' && *p != ';'; p++)
			;
		name = trim((struct str){ q, (u32)(p - q) });
		if (p < end && *p == ':') {
			int quote = 0;

			for (q = ++p; p < end && (*p != ';' || quote); p++)
				if (*p == '(')
					quote = 1;
				else if (*p == ')')
					quote = 0;
			if (is(name, k)) {
				out = trim((struct str){ q, (u32)(p - q) });
				if (out.n > 10 && !memcmp(out.s + out.n - 10,
							  "!important", 10)) {
					out.n -= 10;
					out = trim(out);
				}
			}
		}
		p++;
	}
	return out;
}

static int has_class(struct str list, struct str c)
{
	u32 i = 0, from;

	while (i < list.n) {
		while (i < list.n && blank(list.s[i]))
			i++;
		for (from = i; i < list.n && !blank(list.s[i]); i++)
			;
		if (i > from && same((struct str){ list.s + from, i - from },
				     c))
			return 1;
	}
	return 0;
}

static void sheet(struct svg *g, struct str s)
{
	const char *p = s.s, *end = s.s + s.n, *q, *b;

	while (p < end && g->nrule < RULES) {
		struct str sel, body;

		if (end - p > 1 && p[0] == '/' && p[1] == '*') {
			p = find(p, end, "*/");
			if (!p)
				return;
			p += 2;
			continue;
		}
		if (blank(*p)) {
			p++;
			continue;
		}
		for (q = p; p < end && *p != '{' && *p != ';'; p++)
			;
		if (p < end && *p == ';') {	/* @import and the like */
			p++;
			continue;
		}
		sel = (struct str){ q, (u32)(p - q) };
		for (b = ++p; p < end && *p != '}'; p++)
			;
		if (p > end)
			return;
		body = (struct str){ b, (u32)(p - b) };
		p++;
		/* One rule for each of "a, b, c"; what is "a b" is let be. */
		for (q = sel.s, b = q; ; q++) {
			struct str one, *to;
			struct rule *r = &g->rule[g->nrule];
			const char *z;
			int odd = 0;

			if (q < sel.s + sel.n && *q != ',')
				continue;
			one = trim((struct str){ b, (u32)(q - b) });
			b = q + 1;
			memset(r, 0, sizeof(*r));
			r->body = body;
			to = &r->tag;
			for (z = one.s; z < one.s + one.n; z++) {
				if (*z == '.' || *z == '#') {
					to = *z == '.' ? &r->cls : &r->id;
					odd |= to->n != 0;
					to->s = z + 1;
					to->n = 0;
				} else if (name_char((u8)*z) && *z != ':') {
					if (!to->n)
						to->s = z;
					to->n++;
				} else if (*z != '*') {
					odd = 1;
				}
			}
			r->rank = (r->id.n ? 4 : 0) + (r->cls.n ? 2 : 0) +
				  (r->tag.n ? 1 : 0);
			if (one.n && !odd && g->nrule < RULES - 1)
				g->nrule++;
			if (q >= sel.s + sel.n)
				break;
		}
	}
}

static struct str prop(struct svg *g, const struct node *n, const char *k)
{
	struct str v = decl(attr(n, "style"), k), cls, id;
	int i, best = 0;

	if (v.s)
		return v;
	if (g->nrule) {
		cls = attr(n, "class");
		id = attr(n, "id");
		for (i = 0; i < g->nrule; i++) {
			const struct rule *r = &g->rule[i];
			struct str t;

			if (r->rank < best || (r->tag.n && !same(r->tag,
								 n->tag)) ||
			    (r->id.n && !same(r->id, id)) ||
			    (r->cls.n && !has_class(cls, r->cls)))
				continue;
			t = decl(r->body, k);
			if (t.s) {
				v = t;
				best = r->rank;
			}
		}
		if (v.s)
			return v;
	}
	return trim(attr(n, k));
}

/* A few lines that use each other can ask for more than anybody would wait
 * for. This is a second or two of it. */
static int tired(struct svg *g)
{
	return ++g->work > 100000 || vec_work - g->from > 30000000 ||
	       work_beat();
}

static struct node *by_id(struct node *n, struct str id, int depth)
{
	struct node *k, *r;

	for (; n; n = n->next) {
		if (n->na && same(attr(n, "id"), id))
			return n;
		k = n->kid;
		r = k && depth < 200 ? by_id(k, id, depth + 1) : NULL;
		if (r)
			return r;
	}
	return NULL;
}

static struct node *target(struct svg *g, struct str s)	/* "#x", "url(#x)" */
{
	u32 i, j;

	for (i = 0; i < s.n && s.s[i] != '#'; i++)
		;
	for (j = ++i; j < s.n && s.s[j] != ')' && s.s[j] != '"' &&
	     s.s[j] != '\''; j++)
		;
	return i < s.n && j > i ?
	       by_id(g->root, (struct str){ s.s + i, j - i }, 0) : NULL;
}

/* ------------------------------------------------------------------ *
 * Numbers and colours
 * ------------------------------------------------------------------ */
struct nums { const char *p, *end; };

static int next(struct nums *s, fx *v)
{
	int n;

	while (s->p < s->end && (blank(*s->p) || *s->p == ','))
		s->p++;
	n = s->p < s->end ? fx_parse((const u8 *)s->p, (const u8 *)s->end,
				     v) : 0;
	s->p += n;
	*v = n ? fx_clamp(*v) : 0;
	return n;
}

static struct nums nums(struct str s)
{
	return (struct nums){ s.s, s.s + s.n };
}

/* A length; `of` is what a % is of, `em` how big the letters are. */
static fx length(struct str s, fx of, fx em, fx otherwise)
{
	struct nums k = nums(s);
	struct str u;
	fx v;

	if (!s.s || !next(&k, &v))
		return otherwise;
	u = trim((struct str){ k.p, (u32)(k.end - k.p) });
	if (is(u, "%"))
		return fx_mul(v, of) / 100;
	if (is(u, "pt"))
		return v * 4 / 3;
	if (is(u, "pc"))
		return v * 16;
	if (is(u, "mm"))
		return v * 960 / 254;
	if (is(u, "cm"))
		return v * 9600 / 254;
	if (is(u, "in"))
		return v * 96;
	if (is(u, "em") || is(u, "rem"))
		return fx_mul(v, em);
	if (is(u, "ex"))
		return fx_mul(v, em) / 2;
	return v;
}

struct cname { const char *name; u32 rgb; };
static const struct cname cnames[] = {
	{ "aliceblue", 0xf0f8ff }, { "antiquewhite", 0xfaebd7 },
	{ "aqua", 0x00ffff }, { "aquamarine", 0x7fffd4 },
	{ "azure", 0xf0ffff }, { "beige", 0xf5f5dc }, { "bisque", 0xffe4c4 },
	{ "black", 0x000000 }, { "blanchedalmond", 0xffebcd },
	{ "blue", 0x0000ff }, { "blueviolet", 0x8a2be2 },
	{ "brown", 0xa52a2a }, { "burlywood", 0xdeb887 },
	{ "cadetblue", 0x5f9ea0 }, { "chartreuse", 0x7fff00 },
	{ "chocolate", 0xd2691e }, { "coral", 0xff7f50 },
	{ "cornflowerblue", 0x6495ed }, { "cornsilk", 0xfff8dc },
	{ "crimson", 0xdc143c }, { "cyan", 0x00ffff },
	{ "darkblue", 0x00008b }, { "darkcyan", 0x008b8b },
	{ "darkgoldenrod", 0xb8860b }, { "darkgray", 0xa9a9a9 },
	{ "darkgreen", 0x006400 }, { "darkgrey", 0xa9a9a9 },
	{ "darkkhaki", 0xbdb76b }, { "darkmagenta", 0x8b008b },
	{ "darkolivegreen", 0x556b2f }, { "darkorange", 0xff8c00 },
	{ "darkorchid", 0x9932cc }, { "darkred", 0x8b0000 },
	{ "darksalmon", 0xe9967a }, { "darkseagreen", 0x8fbc8f },
	{ "darkslateblue", 0x483d8b }, { "darkslategray", 0x2f4f4f },
	{ "darkslategrey", 0x2f4f4f }, { "darkturquoise", 0x00ced1 },
	{ "darkviolet", 0x9400d3 }, { "deeppink", 0xff1493 },
	{ "deepskyblue", 0x00bfff }, { "dimgray", 0x696969 },
	{ "dimgrey", 0x696969 }, { "dodgerblue", 0x1e90ff },
	{ "firebrick", 0xb22222 }, { "floralwhite", 0xfffaf0 },
	{ "forestgreen", 0x228b22 }, { "fuchsia", 0xff00ff },
	{ "gainsboro", 0xdcdcdc }, { "ghostwhite", 0xf8f8ff },
	{ "gold", 0xffd700 }, { "goldenrod", 0xdaa520 }, { "gray", 0x808080 },
	{ "green", 0x008000 }, { "greenyellow", 0xadff2f },
	{ "grey", 0x808080 }, { "honeydew", 0xf0fff0 },
	{ "hotpink", 0xff69b4 }, { "indianred", 0xcd5c5c },
	{ "indigo", 0x4b0082 }, { "ivory", 0xfffff0 }, { "khaki", 0xf0e68c },
	{ "lavender", 0xe6e6fa }, { "lavenderblush", 0xfff0f5 },
	{ "lawngreen", 0x7cfc00 }, { "lemonchiffon", 0xfffacd },
	{ "lightblue", 0xadd8e6 }, { "lightcoral", 0xf08080 },
	{ "lightcyan", 0xe0ffff }, { "lightgoldenrodyellow", 0xfafad2 },
	{ "lightgray", 0xd3d3d3 }, { "lightgreen", 0x90ee90 },
	{ "lightgrey", 0xd3d3d3 }, { "lightpink", 0xffb6c1 },
	{ "lightsalmon", 0xffa07a }, { "lightseagreen", 0x20b2aa },
	{ "lightskyblue", 0x87cefa }, { "lightslategray", 0x778899 },
	{ "lightslategrey", 0x778899 }, { "lightsteelblue", 0xb0c4de },
	{ "lightyellow", 0xffffe0 }, { "lime", 0x00ff00 },
	{ "limegreen", 0x32cd32 }, { "linen", 0xfaf0e6 },
	{ "magenta", 0xff00ff }, { "maroon", 0x800000 },
	{ "mediumaquamarine", 0x66cdaa }, { "mediumblue", 0x0000cd },
	{ "mediumorchid", 0xba55d3 }, { "mediumpurple", 0x9370db },
	{ "mediumseagreen", 0x3cb371 }, { "mediumslateblue", 0x7b68ee },
	{ "mediumspringgreen", 0x00fa9a }, { "mediumturquoise", 0x48d1cc },
	{ "mediumvioletred", 0xc71585 }, { "midnightblue", 0x191970 },
	{ "mintcream", 0xf5fffa }, { "mistyrose", 0xffe4e1 },
	{ "moccasin", 0xffe4b5 }, { "navajowhite", 0xffdead },
	{ "navy", 0x000080 }, { "oldlace", 0xfdf5e6 }, { "olive", 0x808000 },
	{ "olivedrab", 0x6b8e23 }, { "orange", 0xffa500 },
	{ "orangered", 0xff4500 }, { "orchid", 0xda70d6 },
	{ "palegoldenrod", 0xeee8aa }, { "palegreen", 0x98fb98 },
	{ "paleturquoise", 0xafeeee }, { "palevioletred", 0xdb7093 },
	{ "papayawhip", 0xffefd5 }, { "peachpuff", 0xffdab9 },
	{ "peru", 0xcd853f }, { "pink", 0xffc0cb }, { "plum", 0xdda0dd },
	{ "powderblue", 0xb0e0e6 }, { "purple", 0x800080 },
	{ "rebeccapurple", 0x663399 }, { "red", 0xff0000 },
	{ "rosybrown", 0xbc8f8f }, { "royalblue", 0x4169e1 },
	{ "saddlebrown", 0x8b4513 }, { "salmon", 0xfa8072 },
	{ "sandybrown", 0xf4a460 }, { "seagreen", 0x2e8b57 },
	{ "seashell", 0xfff5ee }, { "sienna", 0xa0522d },
	{ "silver", 0xc0c0c0 }, { "skyblue", 0x87ceeb },
	{ "slateblue", 0x6a5acd }, { "slategray", 0x708090 },
	{ "slategrey", 0x708090 }, { "snow", 0xfffafa },
	{ "springgreen", 0x00ff7f }, { "steelblue", 0x4682b4 },
	{ "tan", 0xd2b48c }, { "teal", 0x008080 }, { "thistle", 0xd8bfd8 },
	{ "tomato", 0xff6347 }, { "turquoise", 0x40e0d0 },
	{ "violet", 0xee82ee }, { "wheat", 0xf5deb3 }, { "white", 0xffffff },
	{ "whitesmoke", 0xf5f5f5 }, { "yellow", 0xffff00 },
	{ "yellowgreen", 0x9acd32 }
};

static int hex(int c)
{
	return c >= '0' && c <= '9' ? c - '0' :
	       (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
}

static u32 part(fx v)
{
	return v <= 0 ? 0 : v >= FX1 ? 255 : (u32)((v * 255 + FX1 / 2) >>
						   FX_BITS);
}

/* 1 for a colour, with its alpha on top. */
static int colour(struct str s, u32 *out)
{
	u32 i, v = 0, a = 255;
	struct nums k;
	fx c[4] = { 0, 0, 0, FX1 };
	int hsl;

	s = trim(s);
	if (s.n >= 4 && s.s[0] == '#') {
		for (i = 1; i < s.n && i < 9; i++) {
			int h = hex(s.s[i]);

			if (h < 0)
				break;
			v = v << 4 | (u32)h;
		}
		i--;
		if (i == 8 || i == 4) {
			a = i == 8 ? v & 255 : (v & 15) * 17;
			v >>= i == 8 ? 8 : 4;
			i = i == 8 ? 6 : 3;
		}
		if (i == 3)
			v = (v >> 8 & 15) * 0x110000 | (v >> 4 & 15) * 0x1100 |
			    (v & 15) * 0x11;
		else if (i != 6)
			return 0;
		*out = a << 24 | v;
		return 1;
	}
	hsl = s.n > 4 && !memcmp(s.s, "hsl", 3);
	if (s.n > 4 && (!memcmp(s.s, "rgb", 3) || hsl)) {
		for (i = 3; i < s.n && s.s[i] != '('; i++)
			;
		k = (struct nums){ s.s + (i < s.n ? i + 1 : i), s.s + s.n };
		for (i = 0; i < 4; i++) {
			while (k.p < k.end && (*k.p == '/' || blank(*k.p) ||
					       *k.p == ','))
				k.p++;
			if (!next(&k, &c[i])) {
				if (i == 3)
					c[3] = FX1;
				break;
			}
			if (k.p < k.end && *k.p == '%') {
				k.p++;
				c[i] /= 100;
			} else if (i < 3 && !hsl) {
				c[i] /= 255;
			} else {
				while (k.p < k.end && name_char((u8)*k.p))
					k.p++;		/* deg */
			}
		}
		if (i < 3)
			return 0;
		if (hsl) {
			fx h = c[0] % FXI(360), q, w, l = c[2];

			q = fx_mul(c[1], l < FX1 / 2 ? l : FX1 - l);
			h = (h < 0 ? h + FXI(360) : h) / 30;
			for (i = 0; i < 3; i++) {
				w = (h + FXI(i == 0 ? 0 : i == 1 ? 8 : 4)) %
				    FXI(12);
				w = w - FXI(3) < FXI(9) - w ? w - FXI(3) :
				    FXI(9) - w;
				w = w > FX1 ? FX1 : w < -FX1 ? -FX1 : w;
				c[i] = l - fx_mul(q, w);
			}
		}
		*out = part(c[3]) << 24 | part(c[0]) << 16 | part(c[1]) << 8 |
		       part(c[2]);
		return 1;
	}
	for (i = 0; i < sizeof(cnames) / sizeof(cnames[0]); i++) {
		const char *q = cnames[i].name;
		u32 j;

		for (j = 0; j < s.n && q[j] && (s.s[j] | 32) == q[j]; j++)
			;
		if (j == s.n && !q[j]) {
			*out = 0xff000000 | cnames[i].rgb;
			return 1;
		}
	}
	if (is(s, "transparent")) {
		*out = 0;
		return 1;
	}
	return 0;
}

/* ------------------------------------------------------------------ *
 * What is handed down
 * ------------------------------------------------------------------ */
struct ink {
	int kind;			/* 0 none, 1 plain, 2 from elsewhere */
	u32 argb;
	const struct node *from;
};
struct st {
	struct vmat m;
	struct vclip *clip;
	struct ink fill, line;
	u32 cur;			/* currentColor */
	int fa, la, eo, hidden;
	struct vstroke s;
	fx  em;
	int face, bold, slant, anchor;	/* 0 start, 1 middle, 2 end */
};

static void ink_of(struct svg *g, struct str s, struct ink *k, u32 cur)
{
	u32 c;

	if (!s.s || is(s, "inherit"))
		return;
	k->from = NULL;
	if (is(s, "none")) {
		k->kind = 0;
		return;
	}
	if (is(s, "context-fill") || is(s, "context-stroke")) {
		if (g->owner)
			*k = s.n == 12 ? g->owner->fill : g->owner->line;
		return;
	}
	if (is(s, "currentColor") || is(s, "currentcolor")) {
		k->kind = 1;
		k->argb = cur;
		return;
	}
	if (s.n > 4 && !memcmp(s.s, "url(", 4)) {
		u32 i;

		k->from = target(g, s);
		k->kind = k->from ? 2 : 0;
		for (i = 0; i < s.n && s.s[i] != ')'; i++)
			;
		if (!k->from && i + 2 < s.n)	/* what to use instead */
			ink_of(g, trim((struct str){ s.s + i + 1,
						     s.n - i - 1 }), k, cur);
		return;
	}
	if (colour(s, &c)) {
		k->kind = 1;
		k->argb = c;
	}
}

static int alpha(struct str s, int otherwise)
{
	fx v;

	if (!s.s)
		return otherwise;
	v = length(s, FX1, FX1, FX1);
	return (int)part(v);
}

static int says(struct str s, const char *w)	/* anywhere, any case */
{
	u32 n = (u32)strlen(w), i, j;

	for (i = 0; i + n <= s.n; i++) {
		for (j = 0; j < n && (s.s[i + j] | 32) == w[j]; j++)
			;
		if (j == n)
			return 1;
	}
	return 0;
}

static void transform(struct str s, struct vmat *m)
{
	const char *p = s.s, *end = s.s + s.n, *q;

	while (p < end) {
		struct vmat t = vm_one, r;
		struct str w;
		struct nums k;
		fx v[6];
		int n = 0;

		while (p < end && !name_char((u8)*p))
			p++;
		for (q = p; p < end && name_char((u8)*p); p++)
			;
		w = (struct str){ q, (u32)(p - q) };
		while (p < end && *p != '(')
			p++;
		if (p >= end)
			return;
		for (q = ++p; p < end && *p != ')'; p++)
			;
		k = (struct nums){ q, p };
		while (n < 6 && next(&k, &v[n])) {
			while (k.p < k.end && name_char((u8)*k.p))
				k.p++;			/* px, deg */
			n++;
		}
		if (is(w, "matrix") && n == 6) {
			t = (struct vmat){ v[0], v[1], v[2], v[3], v[4],
					   v[5] };
		} else if (is(w, "translate") && n) {
			t.e = v[0];
			t.f = n > 1 ? v[1] : 0;
		} else if (is(w, "scale") && n) {
			t.a = v[0];
			t.d = n > 1 ? v[1] : v[0];
		} else if (is(w, "rotate") && n) {
			fx sn, cs;

			fx_sincos(v[0], &sn, &cs);
			t = (struct vmat){ cs, sn, -sn, cs, 0, 0 };
			if (n >= 3) {
				r = vm_one;
				r.e = -v[1];
				r.f = -v[2];
				t = vm_mul(&r, &t);
				t.e += v[1];
				t.f += v[2];
			}
		} else if ((is(w, "skewX") || is(w, "skewY")) && n) {
			fx sn, cs;

			fx_sincos(v[0], &sn, &cs);
			if (w.s[4] == 'X')
				t.c = fx_div(sn, cs);
			else
				t.b = fx_div(sn, cs);
		}
		*m = vm_mul(&t, m);
	}
}

static void style(struct svg *g, const struct node *n, struct st *s)
{
	struct str v;
	u32 c;

	v = prop(g, n, "font-size");
	if (v.s) {
		fx em = length(v, s->em, s->em, s->em);

		s->em = em > 0 && em < FXI(20000) ? em : s->em;
	}
	v = prop(g, n, "color");
	if (v.s && colour(v, &c))
		s->cur = c;
	ink_of(g, prop(g, n, "fill"), &s->fill, s->cur);
	ink_of(g, prop(g, n, "stroke"), &s->line, s->cur);
	s->fa = alpha(prop(g, n, "fill-opacity"), s->fa);
	s->la = alpha(prop(g, n, "stroke-opacity"), s->la);
	v = prop(g, n, "fill-rule");
	if (v.s)
		s->eo = is(v, "evenodd");
	v = prop(g, n, "stroke-width");
	s->s.width = length(v, (g->vw + g->vh) / 2, s->em, s->s.width);
	v = prop(g, n, "stroke-linecap");
	if (v.s)
		s->s.cap = is(v, "round") ? 1 : is(v, "square") ? 2 : 0;
	v = prop(g, n, "stroke-linejoin");
	if (v.s)
		s->s.join = is(v, "round") ? 1 : is(v, "bevel") ? 2 : 0;
	s->s.miter = length(prop(g, n, "stroke-miterlimit"), 0, 0,
			    s->s.miter);
	v = prop(g, n, "stroke-dasharray");
	if (v.s) {
		struct nums k = nums(v);
		fx sum = 0;
		int i;

		s->s.ndash = 0;
		while (s->s.ndash < 8 && next(&k, &s->s.dash[s->s.ndash])) {
			while (k.p < k.end && (name_char((u8)*k.p) ||
					       *k.p == '%') &&
			       (*k.p < '0' || *k.p > '9') && *k.p != '.' &&
			       *k.p != '-')
				k.p++;
			if (s->s.dash[s->s.ndash] < 0)
				s->s.dash[s->s.ndash] = 0;
			sum += s->s.dash[s->s.ndash++];
		}
		if (sum <= 0)
			s->s.ndash = 0;
		if ((s->s.ndash & 1) && s->s.ndash < 4) {
			for (i = 0; i < s->s.ndash; i++)
				s->s.dash[s->s.ndash + i] = s->s.dash[i];
			s->s.ndash *= 2;
		}
		s->s.ndash &= ~1;
	}
	s->s.phase = length(prop(g, n, "stroke-dashoffset"), 0, s->em,
			    s->s.phase);
	v = prop(g, n, "visibility");
	if (v.s)
		s->hidden = !is(v, "visible");
	v = prop(g, n, "font-family");
	if (v.s)
		s->face = says(v, "mono") || says(v, "courier") ||
			  says(v, "consol") || says(v, "menlo") ? 2 :
			  says(v, "sans") || says(v, "arial") ||
			  says(v, "helvetica") ? 0 :
			  says(v, "serif") || says(v, "times") ||
			  says(v, "georgia") || says(v, "roman") ? 1 : 0;
	v = prop(g, n, "font-weight");
	if (v.s)
		s->bold = is(v, "bold") || is(v, "bolder") ||
			  (v.n == 3 && v.s[0] >= '6' && v.s[0] <= '9');
	v = prop(g, n, "font-style");
	if (v.s)
		s->slant = !is(v, "normal");
	v = prop(g, n, "text-anchor");
	if (v.s)
		s->anchor = is(v, "middle") ? 1 : is(v, "end") ? 2 : 0;
}

/* ------------------------------------------------------------------ *
 * Shapes
 * ------------------------------------------------------------------ */
static void arc(struct vpath *p, const struct vmat *m, fx x1, fx y1, fx rx,
		fx ry, fx turn, int large, int sweep, fx x2, fx y2)
{
	fx sn, cs, u, v, l, k, cu, cv, a, b, t, step;
	fx dx = (x1 - x2) / 2, dy = (y1 - y2) / 2;
	struct vmat at;
	int i, n, z;

	rx = rx < 0 ? -rx : rx;
	ry = ry < 0 ? -ry : ry;
	if (rx < 16 || ry < 16) {
		vp_line(p, m, x2, y2);
		return;
	}
	if (!dx && !dy)
		return;
	/* Where the ellipse is a circle, one across: half the way from here to
	 * there is (u, v), which is `l` long, the sine of half the angle. For
	 * a flat piece of a large one it is tiny, so it is kept 2^z larger. */
	fx_sincos(turn, &sn, &cs);
	k = fx_mul(cs, dy) - fx_mul(sn, dx);
	dx = fx_mul(cs, dx) + fx_mul(sn, dy);
	dy = k;
	for (z = 0; z < 20; z++) {
		u = fx_div(dx * ((fx)1 << z), rx);
		v = fx_div(dy * ((fx)1 << z), ry);
		if (u >= FX1 || v >= FX1 || u <= -FX1 || v <= -FX1 ||
		    dx >= FX_MAX >> (z + 1) || dy >= FX_MAX >> (z + 1) ||
		    -dx >= FX_MAX >> (z + 1) ||
		    -dy >= FX_MAX >> (z + 1))
			break;
	}
	u = fx_div(dx * ((fx)1 << z), rx);
	v = fx_div(dy * ((fx)1 << z), ry);
	l = fx_sqrt(fx_mul(u, u) + fx_mul(v, v));
	if (!l) {
		vp_line(p, m, x2, y2);
		return;
	}
	u = fx_div(u, l);
	v = fx_div(v, l);
	l >>= z;
	if (l > FX1) {			/* too small to reach: just does */
		rx = fx_mul(rx, l);
		ry = fx_mul(ry, l);
		l = FX1;
	}
	k = fx_sqrt(FX1 - fx_mul(l, l));
	b = 2 * fx_atan2(l, k);
	if (large)
		b = FXI(360) - b;
	if (!sweep)
		b = -b;
	if (large == sweep)
		k = -k;
	cu = fx_mul(k, v);
	cv = -fx_mul(k, u);
	a = fx_atan2(fx_mul(v, l) - cv, fx_mul(u, l) - cu);
	at = (struct vmat){ fx_mul(rx, cs), fx_mul(rx, sn), -fx_mul(ry, sn),
			    fx_mul(ry, cs), 0, 0 };
	vm_pt(&at, cu, cv, &at.e, &at.f);
	at.e += (x1 + x2) / 2;
	at.f += (y1 + y2) / 2;
	n = (int)((b < 0 ? -b : b) / FXI(90)) + 1;
	step = b / n;
	fx_sincos(step / 4, &sn, &cs);
	t = fx_div(sn * 4 / 3, cs);
	fx_sincos(a, &sn, &cs);
	for (i = 1; i <= n; i++) {
		fx s2, c2, q[6];
		int j;

		fx_sincos(a + step * i, &s2, &c2);
		vm_pt(&at, cs - fx_mul(t, sn), sn + fx_mul(t, cs), &q[0],
		      &q[1]);
		vm_pt(&at, c2 + fx_mul(t, s2), s2 - fx_mul(t, c2), &q[2],
		      &q[3]);
		vm_pt(&at, c2, s2, &q[4], &q[5]);
		if (i == n) {
			q[4] = x2;
			q[5] = y2;
		}
		for (j = 0; j < 6; j++)
			q[j] = fx_clamp(q[j]);
		vp_curve(p, m, q[0], q[1], q[2], q[3], q[4], q[5]);
		sn = s2;
		cs = c2;
	}
}

/* In "a1 1 0 01.5.5" the two in the middle are one character each. */
static int flag(struct nums *s, int *v)
{
	while (s->p < s->end && (blank(*s->p) || *s->p == ','))
		s->p++;
	if (s->p >= s->end || (*s->p != '0' && *s->p != '1'))
		return 0;
	*v = *s->p++ == '1';
	return 1;
}

static void vp_at(struct vpath *c, const struct vmat *m, fx x, fx y,
		  int first)
{
	if (first)
		vp_move(c, m, x, y);
	else
		vp_line(c, m, x, y);
}

static void path_of(struct str d, struct vpath *p, const struct vmat *m,
		    struct vpath *corner)
{
	struct nums s = nums(d);
	fx x = 0, y = 0, sx = 0, sy = 0, hx = 0, hy = 0, v[7];
	int c = 0, was = 0, i, need, f1, f2;

	for (;; ) {
		int rel, up;

		if (corner && was)
			vp_at(corner, m, x, y, was == 'M');
		while (s.p < s.end && (blank(*s.p) || *s.p == ','))
			s.p++;
		if (s.p >= s.end)
			break;
		if ((*s.p | 32) >= 'a' && (*s.p | 32) <= 'z') {
			c = *s.p++;
		} else if (!c || (c | 32) == 'z') {
			break;
		} else if (c == 'M' || c == 'm') {
			c--;			/* more of them are lines */
		}
		rel = c >= 'a';
		up = c & ~32;
		if (up == 'Z') {
			vp_close(p);
			x = sx;
			y = sy;
			was = up;
			continue;
		}
		if (up == 'A') {
			if (!next(&s, &v[0]) || !next(&s, &v[1]) ||
			    !next(&s, &v[2]) || !flag(&s, &f1) ||
			    !flag(&s, &f2) || !next(&s, &v[3]) ||
			    !next(&s, &v[4]))
				break;
			if (rel) {
				v[3] += x;
				v[4] += y;
			}
			v[3] = fx_clamp(v[3]);
			v[4] = fx_clamp(v[4]);
			arc(p, m, x, y, v[0], v[1], v[2], f1, f2, v[3], v[4]);
			x = v[3];
			y = v[4];
			was = up;
			continue;
		}
		need = up == 'M' || up == 'L' || up == 'T' ? 2 :
		       up == 'H' || up == 'V' ? 1 : up == 'C' ? 6 :
		       up == 'S' || up == 'Q' ? 4 : 0;
		if (!need)
			break;
		for (i = 0; i < need; i++) {
			if (!next(&s, &v[i]))
				return;
			if (rel)
				v[i] += up == 'V' || (i & 1) ? y : x;
			v[i] = fx_clamp(v[i]);
		}
		/* A smooth one leaves the way the last one came in. */
		if (up == 'S' && was != 'C' && was != 'S') {
			hx = x;
			hy = y;
		}
		if (up == 'T' && was != 'Q' && was != 'T') {
			hx = x;
			hy = y;
		}
		switch (up) {
		case 'M':
			vp_move(p, m, v[0], v[1]);
			x = sx = v[0];
			y = sy = v[1];
			break;
		case 'H': v[1] = y;
			goto line;
		case 'V': v[1] = v[0];
			v[0] = x;
			/* fall through */
		case 'L':
line:
			vp_line(p, m, v[0], v[1]);
			x = v[0];
			y = v[1];
			break;
		case 'S':
			v[5] = v[3];
			v[4] = v[2];
			v[3] = v[1];
			v[2] = v[0];
			v[0] = hx;
			v[1] = hy;
			/* fall through */
		case 'C':
			vp_curve(p, m, v[0], v[1], v[2], v[3], v[4], v[5]);
			x = v[4];
			y = v[5];
			hx = fx_clamp(2 * x - v[2]);
			hy = fx_clamp(2 * y - v[3]);
			break;
		case 'T':
			v[2] = v[0];
			v[3] = v[1];
			v[0] = hx;
			v[1] = hy;
			/* fall through */
		case 'Q':
			vp_quad(p, m, v[0], v[1], v[2], v[3]);
			x = v[2];
			y = v[3];
			hx = fx_clamp(2 * x - v[0]);
			hy = fx_clamp(2 * y - v[1]);
			break;
		}
		was = up;
	}
}

static fx num(struct svg *g, const struct node *n, const char *k, fx of,
	      const struct st *s, fx otherwise)
{
	return length(attr(n, k), of, s ? s->em : FXI(16), otherwise);
}

static void draw(struct svg *g, const struct node *n, const struct st *up);
static int fit(const struct node *n, struct vmat *m, fx x, fx y, fx w, fx h,
	       fx *vw, fx *vh);
static int shape(struct svg *g, const struct node *n, const struct st *s,
		 struct vpath *p);

/* Arrowheads and the like: a little drawing at the corners of a path. */
static void mark_at(struct svg *g, const struct node *k, const struct st *s,
		    const struct vpt *was, const struct vpt *at,
		    const struct vpt *to, int first)
{
	struct str how = attr(k, "orient");
	struct st in = *s;
	const struct node *q;
	fx sn, cs, w, h, z, vw = g->vw, vh = g->vh, deg, b = 0;
	struct vmat t;
	struct nums x;

	if (tired(g))
		return;
	/* The corners are in pixels. The angle has to be where they are not
	 * squeezed, but nearly nobody does that. */
	if (says(how, "auto")) {
		if (was)
			b = fx_atan2(FXI(at->y - was->y) / 256,
				     FXI(at->x - was->x) / 256);
		deg = b;
		if (to) {
			deg = fx_atan2(FXI(to->y - at->y) / 256,
				       FXI(to->x - at->x) / 256);
			if (was) {
				z = deg - b;
				z += z > FXI(180) ? -FXI(360) :
				     z < -FXI(180) ? FXI(360) : 0;
				deg = b + z / 2;
			}
		}
		if (first && says(how, "reverse"))
			deg += FXI(180);
		b = 0;
	} else {
		deg = length(how, 0, 0, 0);
	}
	fx_sincos(deg, &sn, &cs);
	z = vm_scale(&s->m);
	if (!is(attr(k, "markerUnits"), "userSpaceOnUse"))
		z = fx_mul(z, s->s.width);
	in.m = (struct vmat){ fx_mul(cs, z), fx_mul(sn, z), -fx_mul(sn, z),
			      fx_mul(cs, z), FXI(at->x) / 256,
			      FXI(at->y) / 256 };
	w = num(g, k, "markerWidth", 0, s, FXI(3));
	h = num(g, k, "markerHeight", 0, s, FXI(3));
	t = in.m;
	if (w <= 0 || h <= 0 || !fit(k, &in.m, 0, 0, w, h, &g->vw, &g->vh))
		return;
	/* refX and refY are the point of it that goes on the corner. */
	x = nums(attr(k, "refX"));
	next(&x, &w);
	x = nums(attr(k, "refY"));
	next(&x, &h);
	vm_pt(&in.m, w, h, &w, &h);
	in.m.e += t.e - w;
	in.m.f += t.f - h;
	in.fill = (struct ink){ 1, 0xff000000, NULL };
	in.line.kind = 0;
	in.fa = in.la = 255;
	in.s.width = FX1;
	in.s.ndash = 0;
	g->owner = s;
	style(g, k, &in);
	g->depth += 4;
	for (q = k->kid; q; q = q->next)
		draw(g, q, &in);
	g->depth -= 4;
	g->owner = NULL;
	g->vw = vw;
	g->vh = vh;
}

static void marks(struct svg *g, const struct node *n, const struct st *s)
{
	static const char *const name[] = { "marker-start", "marker-mid",
					    "marker-end" };
	const struct node *k[3], *up;
	struct str all, v;
	struct vpath p, corner;
	struct st plain = *s;
	int i, some = 0;
	u32 j;

	if (g->depth > DEEP - 6 || s->hidden)
		return;
	for (i = 0; i < 3; i++) {
		k[i] = NULL;
		for (up = n; up && !k[i]; up = up->up) {	/* inherited */
			v = prop(g, up, name[i]);
			all = prop(g, up, "marker");
			if (!v.s)
				v = all;
			if (is(v, "none"))
				break;
			if (v.s)
				k[i] = target(g, v);
		}
		if (k[i] && !is(k[i]->tag, "marker"))
			k[i] = NULL;
		some |= k[i] != NULL;
	}
	if (!some)
		return;
	/* The path again, noting where the corners between curves are. */
	vp_init(&p);
	vp_init(&corner);
	g->corner = &corner;
	shape(g, n, &plain, &p);
	g->corner = NULL;
	for (j = 0; j < corner.n && !corner.bad; j++) {
		const struct vpt *a = j && !(corner.tag[j] & VP_START) ?
				      &corner.p[j - 1] : NULL;
		const struct vpt *b = j + 1 < corner.n &&
				      !(corner.tag[j + 1] & VP_START) ?
				      &corner.p[j + 1] : NULL;

		i = !j ? 0 : j + 1 == corner.n ? 2 : 1;
		if (k[i])
			mark_at(g, k[i], s, a, &corner.p[j], b, i == 0);
	}
	vp_free(&p);
	vp_free(&corner);
}

/* The outline of a shape. 0 for something that is not one. */
static int shape(struct svg *g, const struct node *n, const struct st *s,
		 struct vpath *p)
{
	const struct vmat *m = &s->m;
	fx x, y, w, h, rx, ry, d = (g->vw + g->vh) / 2;

	if (is(n->tag, "path")) {
		path_of(attr(n, "d"), p, m, g->corner);
	} else if (is(n->tag, "rect")) {
		x = num(g, n, "x", g->vw, s, 0);
		y = num(g, n, "y", g->vh, s, 0);
		w = length(prop(g, n, "width"), g->vw, s->em, 0);
		h = length(prop(g, n, "height"), g->vh, s->em,
			   0);
		rx = num(g, n, "rx", g->vw, s, -1);
		ry = num(g, n, "ry", g->vh, s, -1);
		if (w <= 0 || h <= 0)
			return 1;
		rx = rx < 0 ? ry : rx;
		ry = ry < 0 ? rx : ry;
		rx = rx > w / 2 ? w / 2 : rx;
		ry = ry > h / 2 ? h / 2 : ry;
		if (rx <= 0 || ry <= 0) {
			vp_rect(p, m, x, y, w, h);
			return 1;
		}
		vp_move(p, m, x + rx, y);
		vp_line(p, m, x + w - rx, y);
		arc(p, m, x + w - rx, y, rx, ry, 0, 0, 1, x + w, y + ry);
		vp_line(p, m, x + w, y + h - ry);
		arc(p, m, x + w, y + h - ry, rx, ry, 0, 0, 1, x + w - rx,
		    y + h);
		vp_line(p, m, x + rx, y + h);
		arc(p, m, x + rx, y + h, rx, ry, 0, 0, 1, x, y + h - ry);
		vp_line(p, m, x, y + ry);
		arc(p, m, x, y + ry, rx, ry, 0, 0, 1, x + rx, y);
		vp_close(p);
	} else if (is(n->tag, "circle") || is(n->tag, "ellipse")) {
		if (n->tag.s[0] == 'c') {
			rx = ry = num(g, n, "r", d, s, 0);
		} else {
			rx = num(g, n, "rx", g->vw, s, 0);
			ry = num(g, n, "ry", g->vh, s, 0);
		}
		if (rx > 0 && ry > 0)
			vp_ellipse(p, m, num(g, n, "cx", g->vw, s, 0),
				   num(g, n, "cy", g->vh, s, 0), rx, ry);
	} else if (is(n->tag, "line")) {
		x = num(g, n, "x1", g->vw, s, 0);
		y = num(g, n, "y1", g->vh, s, 0);
		w = num(g, n, "x2", g->vw, s, 0);
		h = num(g, n, "y2", g->vh, s, 0);
		vp_move(p, m, x, y);
		vp_line(p, m, w, h);
		if (g->corner) {
			vp_move(g->corner, m, x, y);
			vp_line(g->corner, m, w, h);
		}
	} else if (is(n->tag, "polyline") || is(n->tag, "polygon")) {
		struct nums k = nums(attr(n, "points"));
		int first = 1;

		while (next(&k, &x) && next(&k, &y)) {
			vp_at(p, m, x, y, first);
			if (g->corner)
				vp_at(g->corner, m, x, y, first);
			first = 0;
		}
		if (!first && n->tag.s[5] == 'o')
			vp_close(p);
	} else {
		return 0;
	}
	return 1;
}

/* ------------------------------------------------------------------ *
 * Paint
 * ------------------------------------------------------------------ */
/* An attribute of a gradient may be somewhere up its chain of links. */
static struct str far_attr(struct svg *g, const struct node *n, const char *k)
{
	int i;

	for (i = 0; n && i < 8; i++) {
		struct str v = attr(n, k);

		if (v.s)
			return v;
		n = target(g, attr(n, "href"));
	}
	return (struct str){ NULL, 0 };
}

static u32 faint(u32 argb, int a)	/* and with its alpha multiplied in */
{
	u32 k = ((argb >> 24) * (u32)a + 127) / 255, i, out = k;

	for (i = 0; i < 3; i++)
		out = out << 8 | ((argb >> (16 - i * 8) & 255) * k + 127) /
				 255;
	return out;
}

static int stops(struct svg *g, const struct node *n, u32 cur, u32 *lut)
{
	fx at[64], prev = 0;
	u32 c[64];
	int k = 0, i, j;
	const struct node *q;

	for (i = 0; n && i < 8; i++) {
		for (q = n->kid; q; q = q->next)
			if (is(q->tag, "stop"))
				break;
		if (q)
			break;
		n = target(g, attr(n, "href"));
	}
	if (!n)
		return 0;
	for (q = n->kid; q && k < 64; q = q->next) {
		struct str v;
		u32 rgb = 0xff000000;

		if (!is(q->tag, "stop"))
			continue;
		at[k] = length(attr(q, "offset"), FX1, FX1, 0);
		at[k] = at[k] < prev ? prev : at[k] > FX1 ? FX1 : at[k];
		prev = at[k];
		v = prop(g, q, "stop-color");
		if (is(v, "currentColor"))
			rgb = cur;
		else if (v.s)
			colour(v, &rgb);
		i = alpha(prop(g, q, "stop-opacity"), 255);
		c[k++] = ((rgb >> 24) * (u32)i + 127) / 255 << 24 |
			 (rgb & 0xffffff);
	}
	if (!k)
		return 0;
	for (i = 0, j = 0; i < 256; i++) {
		fx t = FXI(i) / 255;
		u32 v = 0, sh;

		while (j < k && at[j] <= t)
			j++;
		if (!j) {
			lut[i] = faint(c[0], 255);
		} else if (j == k) {
			lut[i] = faint(c[k - 1], 255);
		} else {
			u32 w = (u32)((t - at[j - 1]) * 256 /
				      (at[j] - at[j - 1]));

			for (sh = 0; sh < 32; sh += 8)
				v |= ((c[j - 1] >> sh & 255) * (256 - w) +
				      (c[j] >> sh & 255) * w) >> 8 << sh;
			lut[i] = faint(v, 255);
		}
	}
	return 1;
}

/* What to paint with, set up. `px` is something to let go of afterwards. */
static int paint_of(struct svg *g, const struct ink *k, const struct st *s,
		    const struct vpath *shape_px, struct vpaint *t, u32 *lut,
		    u32 **px, u32 *size)
{
	const struct node *n = k->from;
	struct vmat m = s->m, box = vm_one, inv;
	struct str v;
	int user;
	fx d;

	*px = NULL;
	memset(t, 0, sizeof(*t));
	t->alpha = 255;
	if (k->kind == 1) {
		t->rgb = k->argb & 0xffffff;
		t->alpha = (int)(k->argb >> 24);
		return 1;
	}
	if (k->kind != 2)
		return 0;
	user = is(far_attr(g, n, is(n->tag, "pattern") ? "patternUnits" :
			   "gradientUnits"), "userSpaceOnUse");
	if (!user) {
		/* As a part of the shape's own box, which is measured in
		 * pixels here; undone where it is not turned. */
		s32 b[4];
		fx x0, y0, x1, y1;

		if (!vm_inv(&s->m, &inv) || !vp_box(shape_px, b))
			return 0;
		if (!s->m.b && !s->m.c) {
			vm_pt(&inv, FXI(b[0]) / 256, FXI(b[1]) / 256, &x0,
			      &y0);
			vm_pt(&inv, FXI(b[2]) / 256, FXI(b[3]) / 256, &x1,
			      &y1);
		} else {		/* every point, back through it */
			u32 i;

			x0 = y0 = FX_MAX;
			x1 = y1 = -FX_MAX;
			for (i = 0; i < shape_px->n; i++) {
				fx x, y;

				vm_pt(&inv, FXI(shape_px->p[i].x) / 256,
				      FXI(shape_px->p[i].y) / 256, &x, &y);
				x0 = x < x0 ? x : x0;
				x1 = x > x1 ? x : x1;
				y0 = y < y0 ? y : y0;
				y1 = y > y1 ? y : y1;
			}
		}
		if (x1 < x0) { d = x0; x0 = x1; x1 = d; }
		if (y1 < y0) { d = y0; y0 = y1; y1 = d; }
		if (x1 - x0 < 16 || y1 - y0 < 16)
			return 0;
		box = (struct vmat){ x1 - x0, 0, 0, y1 - y0, x0, y0 };
	}
	if (is(n->tag, "pattern")) {
		struct vcanvas was = g->cv;
		struct st in = *s;
		fx x, y, w, h, sx, sy;
		int pw, ph;
		struct nums vb = nums(far_attr(g, n, "viewBox"));
		fx b[4];
		const struct node *q;

		x = length(far_attr(g, n, "x"), user ? g->vw : FX1, s->em, 0);
		y = length(far_attr(g, n, "y"), user ? g->vh : FX1, s->em, 0);
		w = length(far_attr(g, n, "width"), user ? g->vw : FX1, s->em,
			   0);
		h = length(far_attr(g, n, "height"), user ? g->vh : FX1,
			   s->em, 0);
		if (!user) {
			vm_pt(&box, x, y, &x, &y);
			w = fx_mul(w, box.a);
			h = fx_mul(h, box.d);
		}
		for (q = n; q && !q->kid && target(g, attr(q, "href")) &&
		     target(g, attr(q, "href")) != q; )
			q = target(g, attr(q, "href"));
		v = far_attr(g, n, "patternTransform");
		if (v.s)
			transform(v, &m);
		if (w <= 0 || h <= 0 || g->depth > DEEP - 4)
			return 0;
		sx = fx_sqrt(fx_mul(m.a, m.a) + fx_mul(m.b, m.b));
		sy = fx_sqrt(fx_mul(m.c, m.c) + fx_mul(m.d, m.d));
		pw = (int)((fx_mul(w, sx) + FX1 / 2) >> FX_BITS);
		ph = (int)((fx_mul(h, sy) + FX1 / 2) >> FX_BITS);
		pw = pw < 1 ? 1 : pw > 2000 ? 2000 : pw;
		ph = ph < 1 ? 1 : ph > 2000 ? 2000 : ph;
		*size = (u32)pw * (u32)ph * 4;
		*px = big_alloc(*size);
		if (!*px)
			return 0;
		memset(*px, 0, *size);
		in.m = (struct vmat){ fx_div(FXI(pw), w), 0, 0,
				      fx_div(FXI(ph), h), 0, 0 };
		inv = in.m;
		if (next(&vb, &b[0]) && next(&vb, &b[1]) && next(&vb, &b[2]) &&
		    next(&vb, &b[3]) && b[2] > 0 && b[3] > 0) {
			in.m = (struct vmat){ fx_div(FXI(pw), b[2]), 0, 0,
					      fx_div(FXI(ph), b[3]), 0, 0 };
			in.m.e = -fx_mul(b[0], in.m.a);
			in.m.f = -fx_mul(b[1], in.m.d);
		} else if (user) {
			in.m.e = -fx_mul(x, in.m.a);
			in.m.f = -fx_mul(y, in.m.d);
		}
		in.clip = vc_new(pw, ph);
		in.fill = (struct ink){ 1, 0xff000000, NULL };
		in.line = (struct ink){ 0, 0, NULL };
		in.fa = in.la = 255;
		g->cv = (struct vcanvas){ *px, pw, ph };
		{
			struct vpath a = g->path, c = g->tmp;

			vp_init(&g->path);
			vp_init(&g->tmp);
			g->depth += 2;
			for (q = q->kid; q; q = q->next)
				draw(g, q, &in);
			g->depth -= 2;
			vp_free(&g->path);
			vp_free(&g->tmp);
			g->path = a;
			g->tmp = c;
		}
		vc_drop(in.clip);
		g->cv = was;
		in.m = vm_one;
		in.m.e = -x;
		in.m.f = -y;
		in.m = vm_mul(&in.m, &inv);
		if (!vm_inv(&m, &inv))
			return 0;
		t->kind = VK_IMAGE;
		t->tile = 1;
		t->px = *px;
		t->pw = pw;
		t->ph = ph;
		t->inv = vm_mul(&inv, &in.m);
		return 1;
	}
	if (!stops(g, n, s->cur, lut))
		return 0;
	m = vm_mul(&box, &m);
	v = far_attr(g, n, "gradientTransform");
	if (v.s)
		transform(v, &m);
	if (!vm_inv(&m, &inv))
		return 0;
	t->lut = lut;
	t->before = t->after = 1;
	v = far_attr(g, n, "spreadMethod");
	t->spread = is(v, "reflect") ? 1 : is(v, "repeat") ? 2 : 0;
#define F(k, of, o) length(far_attr(g, n, k), user ? of : FX1, s->em, o)
	if (is(n->tag, "linearGradient")) {
		fx x1 = F("x1", g->vw, 0), y1 = F("y1", g->vh, 0);
		fx dx = F("x2", g->vw, user ? g->vw : FX1) - x1;
		fx dy = F("y2", g->vh, 0) - y1;
		struct vmat to = { 0, 0, 0, 0, 0, 0 };

		d = fx_sqrt(fx_mul(dx, dx) + fx_mul(dy, dy));
		if (d < 16) {		/* no way to go: all the last one */
			t->kind = VK_SOLID;
			t->rgb = lut[255] & 0xffffff;
			return 1;
		}
		dx = fx_div(dx, d);
		dy = fx_div(dy, d);
		to.a = fx_div(dx, d);
		to.c = fx_div(dy, d);
		to.e = -fx_div(fx_mul(x1, dx) + fx_mul(y1, dy), d);
		t->kind = VK_LINEAR;
		t->inv = vm_mul(&inv, &to);
		return 1;
	}
	if (is(n->tag, "radialGradient")) {
		fx cx = F("cx", g->vw, (user ? g->vw : FX1) / 2);
		fx cy = F("cy", g->vh, (user ? g->vh : FX1) / 2);
		fx r = F("r", (g->vw + g->vh) / 2, (user ? g->vw : FX1) / 2);
		fx x = F("fx", g->vw, cx), y = F("fy", g->vh, cy);
		struct vmat to = { 0, 0, 0, 0, 0, 0 };

		if (r < 16)
			return 0;
		d = r / 16;
		to.a = to.d = fx_div(FX1, d);
		to.e = -fx_div(x, d);
		to.f = -fx_div(y, d);
		t->kind = VK_RADIAL;
		t->inv = vm_mul(&inv, &to);
		t->x1 = fx_div(cx - x, d);
		t->y1 = fx_div(cy - y, d);
		t->r1 = FXI(16);
		return 1;
	}
#undef F
	return 0;
}

static void fill(struct svg *g, const struct ink *k, const struct st *s,
		 int a, struct vpath *p, const struct vpath *own, int eo)
{
	u32 *lut = k->kind == 2 ? kmalloc(256 * 4) : NULL, *px, size;
	struct vpaint t;

	if (k->kind && a && !s->hidden && (k->kind == 1 || lut)) {
		if (paint_of(g, k, s, own, &t, lut, &px, &size)) {
			t.alpha = (t.alpha * a + 127) / 255;
			vec_fill(&g->cv, s->clip, p, eo, &t);
		}
		if (k->kind == 2 && px)
			big_free(px, size);
	}
	kfree(lut);
}

static void both(struct svg *g, const struct st *s, struct vpath *p)
{
	fill(g, &s->fill, s, s->fa, p, p, s->eo);
	if (s->line.kind && s->la && s->s.width > 0) {
		struct vstroke k = s->s;
		fx z = vm_scale(&s->m);
		int i, a = s->la;

		k.width = fx_mul(k.width, z);
		if (k.width < FX1) {	/* fainter, then */
			a = (int)((a * k.width) >> FX_BITS);
			k.width = FX1;
		}
		for (i = 0; i < k.ndash; i++)
			k.dash[i] = fx_mul(k.dash[i], z);
		k.phase = fx_mul(k.phase, z);
		vp_clear(&g->tmp);
		vp_stroke(p, &k, &g->tmp);
		fill(g, &s->line, s, a, &g->tmp, p, 0);
	}
}

/* ------------------------------------------------------------------ *
 * Words
 * ------------------------------------------------------------------ */
static u32 letter(const char **pp, const char *end)
{
	const u8 *p = (const u8 *)*pp;
	u32 left = (u32)(end - *pp), c = *p, n = 1, i;

	if (c == '&') {
		static const struct { const char *w; u32 c; } e[] = {
			{ "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' },
			{ "&quot;", '"' }, { "&apos;", '\'' },
			{ "&nbsp;", 0xa0 } };

		for (i = 0; i < 6; i++)
			if (strlen(e[i].w) <= left &&
			    !memcmp(p, e[i].w, strlen(e[i].w))) {
				*pp += strlen(e[i].w);
				return e[i].c;
			}
		if (left > 3 && p[1] == '#') {
			int x = (p[2] | 32) == 'x';

			for (c = 0, i = x ? 3 : 2; i < left && i < 10 &&
			     p[i] != ';'; i++) {
				int h = hex(p[i]);

				if (h < 0)
					break;
				c = c * (x ? 16 : 10) + (u32)h;
			}
			*pp += i < left ? i + 1 : i;
			return c;
		}
	} else if (c >= 0xc2) {
		n = c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
		if (n > left) {
			*pp = end;
			return '?';
		}
		c &= 0x3f >> (n - 1);
		for (i = 1; i < n; i++)
			c = c << 6 | (p[i] & 0x3f);
	}
	*pp += n;
	return c;
}

struct pen {
	fx x, y;
	int space;			/* the last one was a blank */
	int only;			/* measure, do not draw */
	int stop;			/* a new place: measuring ends */
	int seen;
};

static void write_text(struct svg *g, const struct node *n,
		       const struct st *s, struct pen *w)
{
	const char *p = n->text.s, *end = p + n->text.n;
	struct vfont *f = vf_face(s->face == 2 ? FACE_MONO : s->face == 1 ?
				  (s->bold ? FACE_SERIF_BOLD : FACE_SERIF) :
				  (s->bold ? FACE_SANS_BOLD : FACE_SANS));

	vp_clear(&g->path);
	while (p < end && f) {
		struct vfont *q = f;
		u32 c = letter(&p, end);
		int gl;

		if (blank((int)c)) {
			if (w->space)
				continue;
			c = ' ';
		}
		w->space = c == ' ';
		gl = vf_unicode(q, c);
		if (!gl && vf_face(FACE_SERIF)) {
			gl = vf_unicode(vf_face(FACE_SERIF), c);
			if (gl)
				q = vf_face(FACE_SERIF);
		}
		if (!w->only) {
			struct vmat m = { s->em, 0, s->slant ? s->em / 5 : 0,
					  -s->em, w->x, w->y };

			m = vm_mul(&m, &s->m);
			vf_glyph(q, gl, &g->path, &m);
		}
		w->x += fx_mul(vf_advance(q, gl), s->em);
		w->seen = 1;
	}
	if (!w->only && g->path.n)
		both(g, s, &g->path);
	vp_clear(&g->path);
}

static void words(struct svg *g, const struct node *n, const struct st *up,
		  struct pen *w, int depth);

/* How long it is until the next one with a place of its own. */
static fx ahead(struct svg *g, const struct node *n, const struct st *s,
		const struct pen *w)
{
	struct pen t = *w;
	const struct node *k;

	t.only = 1;
	t.x = 0;
	t.stop = 0;
	t.seen = 0;
	for (k = n->kid; k && !t.stop; k = k->next)
		words(g, k, s, &t, 1);
	return t.x;
}

static void words(struct svg *g, const struct node *n, const struct st *up,
		  struct pen *w, int depth)
{
	struct st s = *up;
	const struct node *k;
	struct nums x, y;
	fx v;

	if (depth > 12 || w->stop)
		return;
	if (!n->tag.n) {
		write_text(g, n, up, w);
		return;
	}
	if (!is(n->tag, "text") && !is(n->tag, "tspan") && !is(n->tag, "a"))
		return;
	style(g, n, &s);
	if (is(prop(g, n, "display"), "none"))
		return;
	x = nums(attr(n, "x"));
	y = nums(attr(n, "y"));
	if (w->only && depth && attr(n, "x").s) {
		w->stop = 1;
		return;
	}
	if (next(&x, &v)) {
		w->x = length(attr(n, "x"), g->vw, s.em, v);
		w->space = 1;
	}
	if (next(&y, &v))
		w->y = length(attr(n, "y"), g->vh, s.em, v);
	w->x += num(g, n, "dx", g->vw, &s, 0);
	w->y += num(g, n, "dy", g->vh, &s, 0);
	if (s.anchor && !w->only && (!depth || attr(n, "x").s)) {
		v = ahead(g, n, &s, w);
		w->x -= s.anchor == 1 ? v / 2 : v;
	}
	for (k = n->kid; k && !w->stop; k = k->next)
		words(g, k, &s, w, depth + 1);
}

/* ------------------------------------------------------------------ *
 * Everything else
 * ------------------------------------------------------------------ */
/* Fit a drawing with its own measure into a box. */
static int fit(const struct node *n, struct vmat *m, fx x, fx y, fx w, fx h,
	       fx *vw, fx *vh)
{
	struct nums k = nums(attr(n, "viewBox"));
	struct str how = trim(attr(n, "preserveAspectRatio"));
	struct vmat t = vm_one;
	fx b[4], sx, sy;

	if (next(&k, &b[0]) && next(&k, &b[1]) && next(&k, &b[2]) &&
	    next(&k, &b[3])) {
		if (b[2] <= 0 || b[3] <= 0)
			return 0;
		sx = fx_div(w, b[2]);
		sy = fx_div(h, b[3]);
		if (!how.s || !how.n || !says(how, "none"))
			sx = sy = (sx < sy) != says(how, "slice") ? sx : sy;
		t.a = sx;
		t.d = sy;
		t.e = x - fx_mul(b[0], sx);
		t.f = y - fx_mul(b[1], sy);
		if (!says(how, "xmin"))
			t.e += (w - fx_mul(b[2], sx)) /
			       (says(how, "xmax") ? 1 : 2);
		if (!says(how, "ymin"))
			t.f += (h - fx_mul(b[3], sy)) /
			       (says(how, "ymax") ? 1 : 2);
		*vw = b[2];
		*vh = b[3];
	} else {
		t.e = x;
		t.f = y;
		*vw = w;
		*vh = h;
	}
	*m = vm_mul(&t, m);
	return 1;
}

static void picture(struct svg *g, const struct node *n, const struct st *s)
{
	struct str v = attr(n, "href");
	fx x = num(g, n, "x", g->vw, s, 0), y = num(g, n, "y", g->vh, s, 0);
	fx w = num(g, n, "width", g->vw, s, 0), k;
	fx h = num(g, n, "height", g->vh, s, 0);
	const char *p, *end = v.s + v.n;
	u32 got = 0, acc = 0, *px;
	int bits = 0, pw, ph, tw, th, a;
	struct vmat m;
	u8 *raw;

	p = v.s && v.n > 5 && !memcmp(v.s, "data:", 5) ?
	    find(v.s, end, "base64,") : NULL;
	if (!p || s->hidden)
		return;
	raw = big_alloc(v.n);
	if (!raw)
		return;
	for (p += 7; p < end; p++) {
		int c = *p, d = c >= 'A' && c <= 'Z' ? c - 'A' :
			c >= 'a' && c <= 'z' ? c - 'a' + 26 :
			c >= '0' && c <= '9' ? c - '0' + 52 :
			c == '+' || c == '-' ? 62 :
			c == '/' || c == '_' ? 63 : -1;

		if (d < 0)
			continue;
		acc = acc << 6 | (u32)d;
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			raw[got++] = (u8)(acc >> bits);
		}
	}
	if (is_svg(raw, got) || !pic_size(raw, got, &pw, &ph))
		goto out;
	if (w <= 0)
		w = FXI(pw);
	if (h <= 0)
		h = fx_mul(w, fx_div(FXI(ph), FXI(pw)));
	if (!says(attr(n, "preserveAspectRatio"), "none")) {
		k = fx_div(w, FXI(pw)) < fx_div(h, FXI(ph)) ?
		    fx_div(w, FXI(pw)) : fx_div(h, FXI(ph));
		x += (w - k * pw) / 2;
		y += (h - k * ph) / 2;
		w = k * pw;
		h = k * ph;
	}
	m = (struct vmat){ w, 0, 0, h, x, y };
	m = vm_mul(&m, &s->m);
	k = fx_sqrt(fx_mul(m.a, m.a) + fx_mul(m.b, m.b));
	tw = k > FXI(pw) ? pw : (int)(k >> FX_BITS) + 1;
	k = fx_sqrt(fx_mul(m.c, m.c) + fx_mul(m.d, m.d));
	th = k > FXI(ph) ? ph : (int)(k >> FX_BITS) + 1;
	tw = tw > pw ? pw : tw;
	th = th > ph ? ph : th;
	px = big_alloc((u32)tw * (u32)th * 4);
	if (!px)
		goto out;
	if (pic_decode(raw, got, px, tw, th, &a))
		vec_image(&g->cv, s->clip, &m, px, tw, th, 255, VB_NORMAL, 0);
	big_free(px, (u32)tw * (u32)th * 4);
out:
	big_free(raw, v.n);
}

/* The shapes in a <clipPath>, as one. */
static void outline(struct svg *g, const struct node *n, const struct st *up,
		    struct vpath *p, int depth, int *eo)
{
	const struct node *k;

	for (k = n->kid; k && depth < 6; k = k->next) {
		struct st s = *up;
		const struct node *q = k;
		struct str v;

		if (!k->tag.n || is(prop(g, k, "display"), "none"))
			continue;
		v = prop(g, k, "transform");
		if (v.s)
			transform(v, &s.m);
		if (is(k->tag, "use")) {
			struct vmat t = vm_one;

			t.e = num(g, k, "x", g->vw, &s, 0);
			t.f = num(g, k, "y", g->vh, &s, 0);
			s.m = vm_mul(&t, &s.m);
			q = target(g, attr(k, "href"));
			if (!q)
				continue;
			v = prop(g, q, "transform");
			if (v.s)
				transform(v, &s.m);
		}
		if (is(prop(g, q, "clip-rule"), "evenodd"))
			*eo = 1;
		if (!shape(g, q, &s, p))
			outline(g, q, &s, p, depth + 1, eo);
	}
}

static struct vclip *clip_to(struct svg *g, const struct node *c,
			     const struct st *s, const struct node *n)
{
	struct st in = *s;
	struct str v;
	struct vpath p;
	int eo = 0;

	if (is(attr(c, "clipPathUnits"), "objectBoundingBox")) {
		s32 b[4];
		struct vmat inv, t;
		fx x0, y0, x1, y1;

		vp_clear(&g->path);
		if (!shape(g, n, s, &g->path) || !vp_box(&g->path, b) ||
		    !vm_inv(&s->m, &inv))
			return s->clip;
		vm_pt(&inv, FXI(b[0]) / 256, FXI(b[1]) / 256, &x0, &y0);
		vm_pt(&inv, FXI(b[2]) / 256, FXI(b[3]) / 256, &x1, &y1);
		t = (struct vmat){ x1 - x0, 0, 0, y1 - y0, x0, y0 };
		in.m = vm_mul(&t, &in.m);
	}
	v = attr(c, "transform");
	if (v.s)
		transform(v, &in.m);
	vp_init(&p);
	outline(g, c, &in, &p, 0, &eo);
	in.clip = vc_and(s->clip, &p, eo);
	vp_free(&p);
	return in.clip;
}

/* As strong as something else drawn there is light. */
static void mask_by(struct svg *g, const struct node *k, const struct st *s,
		    u32 *px)
{
	u32 size = (u32)g->cv.w * (u32)g->cv.h, i, *m = big_alloc(size * 4);
	struct vcanvas was = g->cv;
	const struct node *q;
	struct st in = *s;
	int solid = is(prop(g, k, "mask-type"), "alpha");

	if (!m)
		return;
	memset(m, 0, size * 4);
	vec_work += size >> 3;		/* here and below */
	g->cv.px = m;
	in.fill = (struct ink){ 1, 0xff000000, NULL };
	in.line.kind = 0;
	in.fa = in.la = 255;
	style(g, k, &in);
	in.clip = vc_new(was.w, was.h);
	for (q = k->kid; q; q = q->next)
		draw(g, q, &in);
	vc_drop(in.clip);
	g->cv = was;
	for (i = 0; i < size; i++) {
		u32 c = m[i], a = solid ? c >> 24 :
			((c >> 16 & 255) * 54 + (c >> 8 & 255) * 183 +
			 (c & 255) * 19) >> 8, b, o = 0;

		if (a >= 255)
			continue;
		for (b = 0; b < 32; b += 8)
			o |= ((px[i] >> b & 255) * a + 127) / 255 << b;
		px[i] = o;
	}
	big_free(m, size * 4);
}

static int blend_of(struct str v)
{
	static const char *const name[] = {	/* as in vec.h */
		"multiply", "screen", "darken", "lighten", "overlay",
		"hard-light", "soft-light", "color-dodge", "color-burn",
		"difference", "exclusion", "hue", "saturation", "color",
		"luminosity" };
	u32 i;

	for (i = 0; v.s && i < sizeof(name) / sizeof(name[0]); i++)
		if (is(v, name[i]))
			return (int)i + 1;
	return VB_NORMAL;
}

static void draw(struct svg *g, const struct node *n, const struct st *up)
{
	const struct node *k, *mask = NULL, *clip;
	struct vcanvas was = g->cv;
	fx vw = g->vw, vh = g->vh;
	u32 size = (u32)was.w * (u32)was.h * 4, *px = NULL;
	struct st s;
	struct str v;
	int a, leaf, how;

	if (!n->tag.n || g->depth > DEEP || tired(g))
		return;
	if (is(n->tag, "defs") || is(n->tag, "symbol") ||
	    is(n->tag, "clipPath") || is(n->tag, "mask") ||
	    is(n->tag, "pattern") || is(n->tag, "style") ||
	    is(n->tag, "title") || is(n->tag, "desc") ||
	    is(n->tag, "metadata") || is(n->tag, "marker") ||
	    is(n->tag, "filter") || is(n->tag, "linearGradient") ||
	    is(n->tag, "radialGradient") || is(n->tag, "script") ||
	    is(n->tag, "foreignObject"))
		return;
	if (is(prop(g, n, "display"), "none"))
		return;
	s = *up;
	style(g, n, &s);
	v = prop(g, n, "transform");
	if (v.s && !is(n->tag, "svg"))
		transform(v, &s.m);
	a = alpha(prop(g, n, "opacity"), 255);
	if (!a)
		return;
	vc_hold(s.clip);
	v = prop(g, n, "clip-path");
	clip = v.s && !is(v, "none") ? target(g, v) : NULL;
	if (clip && is(clip->tag, "clipPath"))
		s.clip = clip_to(g, clip, &s, n);
	v = prop(g, n, "mask");
	mask = v.s && !is(v, "none") ? target(g, v) : NULL;
	if (mask && !is(mask->tag, "mask"))
		mask = NULL;
	how = blend_of(prop(g, n, "mix-blend-mode"));
	g->depth++;

	leaf = !n->kid || is(n->tag, "path") || is(n->tag, "rect") ||
	       is(n->tag, "circle");
	if (a < 255 && leaf && !mask && !how && (!s.fill.kind || !s.line.kind) &&
	    !is(n->tag, "use") && !is(n->tag, "image")) {
		s.fa = (s.fa * a + 127) / 255;	/* the same, but sooner */
		s.la = (s.la * a + 127) / 255;
		a = 255;
	}
	if ((a < 255 || mask || how) && g->total + size < 64u << 20) {
		px = big_alloc(size);
		if (px) {
			memset(px, 0, size);
			vec_work += size >> 5;		/* and putting it back */
			g->cv.px = px;
			g->total += size;
		}
	}
	vp_clear(&g->path);
	if (is(n->tag, "svg")) {
		fx x = 0, y = 0, w = vw, h = vh;

		if (n != g->root) {
			x = num(g, n, "x", vw, &s, 0);
			y = num(g, n, "y", vh, &s, 0);
			w = num(g, n, "width", vw, &s, vw);
			h = num(g, n, "height", vh, &s, vh);
			vp_rect(&g->path, &s.m, x, y, w, h);
			s.clip = vc_and(s.clip, &g->path, 0);
			vp_clear(&g->path);
		}
		if (w > 0 && h > 0 && fit(n, &s.m, x, y, w, h, &g->vw, &g->vh))
			for (k = n->kid; k; k = k->next)
				draw(g, k, &s);
	} else if (is(n->tag, "use")) {
		struct vmat t = vm_one;

		k = target(g, attr(n, "href"));
		t.e = num(g, n, "x", vw, &s, 0);
		t.f = num(g, n, "y", vh, &s, 0);
		s.m = vm_mul(&t, &s.m);
		if (k && is(k->tag, "symbol")) {
			style(g, k, &s);
			if (fit(k, &s.m, 0, 0, num(g, n, "width", vw, &s, vw),
				num(g, n, "height", vh, &s, vh), &g->vw,
				&g->vh))
				for (k = k->kid; k; k = k->next)
					draw(g, k, &s);
		} else if (k) {
			draw(g, k, &s);
		}
	} else if (is(n->tag, "text")) {
		struct pen w;

		memset(&w, 0, sizeof(w));
		w.space = 1;
		words(g, n, up, &w, 0);
	} else if (is(n->tag, "image")) {
		picture(g, n, &s);
	} else if (is(n->tag, "switch")) {
		for (k = n->kid; k; k = k->next)
			if (k->tag.n && !is(k->tag, "foreignObject"))
				break;
		if (k)
			draw(g, k, &s);
	} else if (shape(g, n, &s, &g->path)) {
		both(g, &s, &g->path);
		marks(g, n, &s);
	} else {				/* g, a and ones unheard of */
		for (k = n->kid; k; k = k->next)
			draw(g, k, &s);
	}
	g->vw = vw;
	g->vh = vh;
	g->cv = was;
	if (px) {
		if (mask)
			mask_by(g, mask, &s, px);
		vec_layer(&g->cv, up->clip, px, a, how);
		big_free(px, size);
		g->total -= size;
	}
	vc_drop(s.clip);
	g->depth--;
}

static void sheets(struct svg *g, const struct node *n, int depth)
{
	const struct node *k;

	for (; n; n = n->next) {
		if (is(n->tag, "style"))
			for (k = n->kid; k; k = k->next)
				sheet(g, k->text);
		else if (n->kid && depth < 100)
			sheets(g, n->kid, depth + 1);
	}
}

/* ------------------------------------------------------------------ *
 * From outside
 * ------------------------------------------------------------------ */
int is_svg(const u8 *d, u32 n)
{
	const char *p = (const char *)d, *end = p + (n > 65536 ? 65536 : n);

	if (n > 3 && d[0] == 0xef && d[1] == 0xbb && d[2] == 0xbf)
		p += 3;
	while (p < end) {
		if (blank(*p)) {
			p++;
		} else if (*p != '<') {
			return 0;
		} else if (end - p > 4 && !memcmp(p, "<!--", 4)) {
			p = find(p, end, "-->");
			if (!p)
				return 0;
			p += 3;
		} else if (end - p > 1 && (p[1] == '?' || p[1] == '!')) {
			int deep = 0;

			for (; p < end && (*p != '>' || deep); p++)
				deep += *p == '[' ? 1 : *p == ']' ? -1 : 0;
			p++;
		} else {
			return (end - p > 4 && !memcmp(p, "<svg", 4) &&
				!name_char((u8)p[4])) ||
			       (end - p > 8 && !memcmp(p, "<svg:svg", 8));
		}
	}
	return 0;
}

static void done(struct svg *g)
{
	while (g->mem) {
		struct chunk *c = g->mem;

		g->mem = c->next;
		kfree(c);
	}
	kfree(g->rule);
	kfree(g);
}

static struct svg *open_it(const u8 *d, u32 n)
{
	struct svg *g = is_svg(d, n) ? kcalloc(1, sizeof(*g)) : NULL;

	if (!g)
		return NULL;
	if (!parse(g, (const char *)d, (const char *)d + n)) {
		done(g);
		return NULL;
	}
	return g;
}

static void size_of(const struct svg *g, fx *w, fx *h)
{
	struct str sw = attr(g->root, "width"), sh = attr(g->root, "height");
	struct nums k = nums(attr(g->root, "viewBox"));
	fx b[4] = { 0, 0, 0, 0 };
	int i;

	for (i = 0; i < 4 && next(&k, &b[i]); i++)
		;
	if (i < 4 || b[2] <= 0 || b[3] <= 0)
		b[2] = b[3] = 0;
	/* A % is of a page there is none of here. */
	*w = sw.n && sw.s[sw.n - 1] == '%' ? 0 : length(sw, 0, FXI(16), 0);
	*h = sh.n && sh.s[sh.n - 1] == '%' ? 0 : length(sh, 0, FXI(16), 0);
	if (*w <= 0 && *h > 0 && b[2])
		*w = fx_mul(*h, fx_div(b[2], b[3]));
	if (*h <= 0 && *w > 0 && b[2])
		*h = fx_mul(*w, fx_div(b[3], b[2]));
	if (*w <= 0)
		*w = b[2] ? b[2] : FXI(300);
	if (*h <= 0)
		*h = b[2] ? b[3] : FXI(150);
}

int svg_size(const u8 *d, u32 n, int *w, int *h)
{
	struct svg *g = open_it(d, n);
	fx a, b;

	if (!g)
		return 0;
	size_of(g, &a, &b);
	done(g);
	*w = (int)((a + FX1 / 2) >> FX_BITS);
	*h = (int)((b + FX1 / 2) >> FX_BITS);
	*w = *w < 1 ? 1 : *w > 16000 ? 16000 : *w;
	*h = *h < 1 ? 1 : *h > 16000 ? 16000 : *h;
	return 1;
}

int svg_draw(const u8 *d, u32 n, u32 *px, int w, int h)
{
	struct svg *g = open_it(d, n);
	struct st s;

	memset(px, 0, (u32)w * (u32)h * 4);
	if (!g)
		return 0;
	g->rule = kcalloc(RULES, sizeof(*g->rule));
	if (g->rule)
		sheets(g, g->root, 0);
	g->from = vec_work;
	g->cv = (struct vcanvas){ px, w, h };
	vp_init(&g->path);
	vp_init(&g->tmp);
	memset(&s, 0, sizeof(s));
	size_of(g, &g->vw, &g->vh);
	s.m = vm_one;
	s.m.a = FXI(w) * FX1 / g->vw;
	s.m.d = FXI(h) * FX1 / g->vh;
	s.clip = vc_new(w, h);
	s.fill.kind = 1;
	s.fill.argb = s.cur = 0xff000000;
	s.fa = s.la = 255;
	s.s.width = FX1;
	s.s.miter = FXI(4);
	s.em = FXI(16);
	draw(g, g->root, &s);
	vc_drop(s.clip);
	vp_free(&g->path);
	vp_free(&g->tmp);
	done(g);
	return 1;
}
