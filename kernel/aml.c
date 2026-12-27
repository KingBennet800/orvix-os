/* Orvix OS - a reader for ACPI's tables
 *
 * A laptop says how full its battery is through a program in its firmware's
 * tables, in a byte code called AML, that knows where that particular model
 * keeps it. This runs as much of AML as such programs use.
 *
 * The program is the manufacturer's and Orvix has never seen it, so it is
 * kept on a short lead. It has its own memory, which is put back as it was
 * after each question; it can take only so many steps, so much stack and so
 * much time; and what it may touch outside is decided by the four functions
 * in aml.h, not here. Whatever goes wrong ends the question and nothing
 * else: `bad` is set, everything returns, and there is no answer.
 */
#include "aml.h"

enum {	T_NONE, T_INT, T_STR, T_BUF, T_PKG,
	T_NODE,				/* something with a name */
	T_SLOT,				/* a value somewhere: a variable, or a
					 * place in a package */
	T_BYTE,				/* a place in a buffer or a string */
	T_PATH };			/* a name nobody has looked up yet */

struct blob { u32 n; u8 d[]; };
struct pack;
struct node;
struct val {
	u8  t, arg;			/* arg: T_SLOT of an argument */
	u32 at;				/* T_BYTE */
	struct node *scope;		/* T_PATH: seen from there */
	union {
		u64 i;
		struct blob *b;
		struct pack *p;
		struct node *n;
		struct val *v;
		const u8 *s;
	};
};
struct pack { u32 n; struct val e[]; };

enum {	K_SCOPE, K_DEVICE, K_NAME, K_METHOD, K_REGION, K_FIELD, K_INDEX,
	K_BANK, K_PART, K_ALIAS, K_OTHER };

struct node {
	struct node *up, *next;		/* `next` in its place in the table */
	struct node *older;		/* made just before this */
	u32 name;
	u8  kind, args, space, access;
	union {
		struct val v;			/* K_NAME */
		struct { const u8 *p, *end; } code;	/* and a region's */
		struct {			/* fields of every sort */
			struct node *in, *data;	/* region, or index and data */
			struct blob *b;		/* K_PART */
			u32 bit, bits, bank;
		} f;
		struct { u64 at; u32 n; } r;	/* a region, once known */
		struct node *to;		/* K_ALIAS */
	};
};

struct frame {
	struct node *scope;
	struct val loc[8], arg[7], ret;
};

#define PLACES 1024
#ifndef STACK
#define STACK  30000			/* bytes of it */
#endif
#define STEPS  400000
#define TIME   3000			/* ms */

static struct {
	u8  *mem, *kept;
	u32 room, used, keep;		/* `keep` of it stays */
	struct node *place[PLACES], *was[PLACES];
	struct node *newest, root;
	const u8 *p, *end;		/* where it is reading */
	int  bad, narrow, steps, loading;
	u32  since;
	const u8 *floor;		/* of the stack */
	const char *why;
	struct node *bat[4], *ac, *ec[4];
	int  nbat, nec;
} A;

static struct val term(struct frame *f);
static const u8 *length(void);
static struct val target(struct frame *f);
static struct val value(struct val v);
static void terms(struct frame *f, const u8 *end, int *flow);
static struct val call(struct node *n, const struct val *arg);

static const struct val none;

/* It calls itself a lot, so what is seldom needed is not put on the stack
 * each time. */
#define APART __attribute__((noinline))

#ifdef AML_TEST
void aml_failed(const char *why, const u8 *at);
#endif

static void fail(const char *why)
{
	if (!A.bad) {
		A.why = why;
#ifdef AML_TEST
		aml_failed(why, A.p);
#endif
	}
	A.bad = 1;
}

/* ------------------------------------------------------------------ *
 * Its memory
 * ------------------------------------------------------------------ */
static void *get(u32 n)
{
	void *p = A.mem + A.used;

	n = (n + 7) & ~7u;
	if (n > A.room - A.used) {
		fail("not enough memory");
		return NULL;
	}
	A.used += n;
	memset(p, 0, n);
	return p;
}

static struct val num(u64 i)
{
	struct val v = none;

	v.t = T_INT;
	v.i = A.narrow ? (u32)i : i;
	return v;
}

static struct val blob(int t, const void *from, u32 n)
{
	struct val v = none;

	if (n > 0x10000) {
		fail("a buffer is too big");
		return v;
	}
	/* One more, so that a string always has an end. */
	v.b = get((u32)sizeof(struct blob) + n + 1);
	if (!v.b)
		return none;
	v.t = (u8)t;
	v.b->n = n;
	if (from)
		memcpy(v.b->d, from, n);
	return v;
}

static struct val pack(u32 n)
{
	struct val v = none;

	if (n > 4096) {
		fail("a package is too big");
		return v;
	}
	v.p = get((u32)(sizeof(struct pack) + n * sizeof(struct val)));
	if (!v.p)
		return none;
	v.t = T_PKG;
	v.p->n = n;
	return v;
}

static int deep(void)
{
	if ((const u8 *)__builtin_frame_address(0) < A.floor)
		fail("it goes too deep");
	return A.bad;
}

static APART struct val copy(struct val v)
{
	struct val c;
	u32 i;

	if (v.t == T_STR || v.t == T_BUF)
		return blob(v.t, v.b->d, v.b->n);
	if (v.t != T_PKG || deep())
		return v;
	c = pack(v.p->n);
	for (i = 0; i < v.p->n && !A.bad; i++)
		c.p->e[i] = copy(v.p->e[i]);
	return c;
}

/* ------------------------------------------------------------------ *
 * Names
 * ------------------------------------------------------------------ */
#define NAME4(a, b, c, d) ((u32)(a) | (u32)(b) << 8 | (u32)(c) << 16 | \
			   (u32)(d) << 24)

static u32 read4(const u8 *p) { return NAME4(p[0], p[1], p[2], p[3]); }

static u32 place(const struct node *up, u32 name)
{
	u32 h = (u32)(up - (const struct node *)NULL) * 31u ^ name * 2654435761u;

	return (h ^ h >> 11 ^ h >> 22) % PLACES;
}

static struct node *child(struct node *up, u32 name)
{
	struct node *n = A.place[place(up, name)];

	while (n && (n->up != up || n->name != name))
		n = n->next;
	return n;
}

static struct node *make(struct node *up, u32 name, int kind)
{
	struct node *n = get(sizeof(*n));
	u32 h = place(up, name);

	if (!n)
		return NULL;
	n->up = up;
	n->name = name;
	n->kind = (u8)kind;
	n->next = A.place[h];
	A.place[h] = n;
	n->older = A.newest;
	A.newest = n;
	return n;
}

/* Those made since `mark` go again: they were only a method's. */
static void unmake(struct node *mark)
{
	while (A.newest != mark && A.newest) {
		struct node *n = A.newest;
		struct node **at = &A.place[place(n->up, n->name)];

		while (*at && *at != n)
			at = &(*at)->next;
		if (*at)
			*at = n->next;
		A.newest = n->older;
	}
}

static int more(u32 n)
{
	if (A.p > A.end || n > (u32)(A.end - A.p))
		fail("it ends in the middle");
	return !A.bad;
}

static u32 byte(void) { return more(1) ? *A.p++ : 0; }

static u64 little(int n)
{
	u64 v = 0;
	int i;

	for (i = 0; i < n; i++)
		v |= (u64)byte() << (i * 8);
	return v;
}

static int is_name(int c)
{
	return (c >= 'A' && c <= 'Z') || c == '_' || c == '\\' || c == '^' ||
	       c == 0x2e || c == 0x2f;
}

struct path { struct node *from; int whole, n; const u8 *s; };

static struct path path(struct node *scope)
{
	struct path h = { scope, 0, 1, NULL };

	if (more(1) && *A.p == '\\') {
		h.from = &A.root;
		h.whole = 1;
		A.p++;
	}
	while (more(1) && *A.p == '^') {
		if (h.from->up)
			h.from = h.from->up;
		h.whole = 1;
		A.p++;
	}
	if (!more(1))
		return h;
	if (*A.p == 0x2e) {
		h.n = 2;
		A.p++;
	} else if (*A.p == 0x2f) {
		A.p++;
		h.n = (int)byte();
	} else if (*A.p == 0) {
		h.n = 0;
		A.p++;
	}
	h.s = A.p;
	if (more((u32)h.n * 4))
		A.p += h.n * 4;
	return h;
}

static struct node *real(struct node *n)
{
	int i;

	for (i = 0; n && n->kind == K_ALIAS && i < 8; i++)
		n = n->to;
	return n;
}

/* What the path leads to, or NULL. With `last`, all but its last part. */
static struct node *follow(const struct path *h, int last)
{
	struct node *n = h->from;
	int i, to = h->n - last;

	if (h->n == 1 && !h->whole && !last) {
		for (; n; n = n->up) {		/* anywhere further out */
			struct node *c = child(n, read4(h->s));

			if (c)
				return real(c);
		}
		return NULL;
	}
	for (i = 0; n && i < to; i++) {
		struct node *c = child(n, read4(h->s + i * 4));

		/* "A.B" may begin further out as well */
		if (!c && !i && !h->whole)
			for (n = n->up; n && !c; n = n->up)
				c = child(n, read4(h->s));
		n = real(c);
	}
	return n;
}

/* A new thing, by the path that comes next. */
static struct node *declare(struct frame *f, int kind)
{
	struct path h = path(f->scope);
	struct node *up, *n;
	u32 name;

	if (A.bad)
		return NULL;
	if (!h.n) {
		if (kind != K_SCOPE)
			fail("something has no name");
		return h.from;
	}
	up = follow(&h, 1);
	name = read4(h.s + (h.n - 1) * 4);
	if (!up) {
		if (A.loading)
			return NULL;	/* of something this has not got */
		fail("a name leads nowhere");
		return NULL;
	}
	n = child(up, name);
	if (kind == K_SCOPE) {
		if (!n && !h.whole && h.n == 1)
			n = follow(&h, 0);
		return n ? real(n) : NULL;
	}
	if (n && A.loading && kind != K_NAME && kind != K_METHOD)
		return real(n);			/* it is there already */
	return make(up, name, kind);
}

static struct node *lookup(const char *s)
{
	struct node *n = &A.root;

	while (n && *s) {
		char c[4] = { '_', '_', '_', '_' };
		int i;

		while (*s == '\\' || *s == '.')
			s++;
		for (i = 0; *s && *s != '.'; s++)
			if (i < 4)
				c[i++] = *s;
		n = real(child(n, NAME4(c[0], c[1], c[2], c[3])));
	}
	return n;
}

/* ------------------------------------------------------------------ *
 * Regions, and the fields in them
 * ------------------------------------------------------------------ */
static u64 integer(struct val v);

static int region(struct node *n)
{
	const u8 *p = A.p, *end = A.end;
	struct frame *f;
	u64 at, len;

	if (n->args)			/* known since the last time */
		return !A.bad;
	f = get(sizeof(*f));
	if (!f)
		return 0;
	f->scope = n->up;
	A.p = n->code.p;
	A.end = n->code.end;
	at = integer(term(f));
	len = integer(term(f));
	A.p = p;
	A.end = end;
	n->r.at = at;
	n->r.n = (u32)len;
	n->args = 1;
	return !A.bad;
}

/* PCI registers are given from the device the region is in. */
static APART u64 pci_base(struct node *n)
{
	struct node *way[8], *c;
	u32 bus = 0;
	int k = 0, i;
	u64 at = 0;

	for (n = n->up; n && k < 8; n = n->up) {
		if (n->kind != K_DEVICE)
			continue;
		if (child(n, NAME4('_', 'B', 'B', 'N')) ||
		    child(n, NAME4('_', 'C', 'I', 'D')))
			break;			/* the host */
		if (child(n, NAME4('_', 'A', 'D', 'R')))
			way[k++] = n;
	}
	for (i = k - 1; i >= 0; i--) {
		u32 adr, v;

		c = child(way[i], NAME4('_', 'A', 'D', 'R'));
		adr = (u32)integer(value((struct val){ .t = T_NODE, .n = c }));
		at = (u64)bus << 20 | (adr >> 16 & 31) << 15 |
		     (adr & 7) << 12;
		if (!i)
			break;
		if (!aml_in(AML_PCI, at + 0x19, 1, &v)) {
			fail("a PCI bridge does not answer");
			break;
		}
		bus = v;
	}
	return at;
}

/* `bytes` of a region, in or out. */
static u32 access(struct node *n, u32 at, int bytes, int out, u32 v)
{
	int space;
	u64 where;

	if (!n || n->kind != K_REGION || !region(n)) {
		fail("a field is in nothing");
		return 0;
	}
	if (at + (u32)bytes > n->r.n || at + (u32)bytes < at) {
		fail("a field ends outside its region");
		return 0;
	}
	where = n->r.at + at;
	switch (n->space) {
	case 0: space = AML_MEMORY; break;
	case 1: space = AML_PORTS; break;
	case 2: space = AML_PCI; where += pci_base(n); break;
	case 3: space = AML_EC; break;
	case 5: space = AML_CMOS; break;
	default:
		fail("it uses a bus that Orvix does not know");
		return 0;
	}
	if (A.bad)
		return 0;
	if (!(out ? aml_out(space, where, bytes, v) :
	      aml_in(space, where, bytes, &v)))
		fail(out ? "it wants to write where it may not" :
			   "it asked, and nothing answered");
	return v;
}

/* How many bits are read at a time. */
static int unit(const struct node *n)
{
	int k = n->access & 15;

	return k == 2 ? 16 : k == 3 ? 32 : k == 4 ? 32 : 8;
}

static void field_write(struct node *n, struct val v);
static struct val field_read(struct node *n);

static u32 piece(struct node *n, u32 at, int out, u32 v)
{
	int bytes = unit(n) / 8;

	if (n->kind == K_INDEX) {
		field_write(n->f.in, num(at));
		if (out)
			field_write(n->f.data, num(v));
		else
			v = (u32)integer(field_read(n->f.data));
		return v;
	}
	/* A last piece that reaches over the end is read narrower. */
	if (n->f.in && n->f.in->kind == K_REGION && region(n->f.in) &&
	    at + (u32)bytes > n->f.in->r.n && at < n->f.in->r.n) {
		u32 x = 0, i;

		for (i = 0; at + i < n->f.in->r.n; i++)
			x |= access(n->f.in, at + i, 1, out, v >> (i * 8))
			     << (i * 8);
		return x;
	}
	return access(n->f.in, at, bytes, out, v);
}

static struct node *bank_of(struct node *n)
{
	if (n->kind == K_BANK)
		field_write(n->f.data, num(n->f.bank));
	return n;
}

static APART struct val field_read(struct node *n)
{
	int u = unit(n);
	u32 bits = n->f.bits, i, at, from;
	struct val v;
	u8 *d;

	if (deep())
		return none;
	v = blob(T_BUF, NULL, (bits + 7) / 8);
	if (A.bad)
		return none;
	d = v.b->d;
	if (n->kind == K_PART) {
		for (i = 0; i < bits; i++) {
			u32 k = n->f.bit + i;

			if (n->f.b->d[k / 8] >> (k & 7) & 1)
				d[i / 8] |= (u8)(1 << (i & 7));
		}
	} else {
		bank_of(n);
		from = n->f.bit;
		for (at = from / (u32)u; at * (u32)u < from + bits && !A.bad;
		     at++) {
			u32 got = piece(n, at * (u32)u / 8, 0, 0);

			for (i = 0; i < (u32)u; i++) {
				u32 k = at * (u32)u + i;

				if (k >= from && k < from + bits &&
				    (got >> i & 1))
					d[(k - from) / 8] |=
						(u8)(1 << ((k - from) & 7));
			}
		}
	}
	if (bits > (A.narrow ? 32 : 64))
		return v;
	{
		u64 x = 0;

		for (i = 0; i < v.b->n; i++)
			x |= (u64)d[i] << (i * 8);
		return num(x);
	}
}

static APART void field_write(struct node *n, struct val v)
{
	u8 d[8];
	const u8 *s = d;
	u32 have = 64, i, at, bits, from;
	int u;

	if (!n || (n->kind != K_FIELD && n->kind != K_INDEX &&
		   n->kind != K_BANK && n->kind != K_PART)) {
		fail("this cannot be written to");
		return;
	}
	if (deep())
		return;
	v = value(v);
	if (v.t == T_BUF || v.t == T_STR) {
		s = v.b->d;
		have = v.b->n * 8;
	} else {
		u64 x = integer(v);

		for (i = 0; i < 8; i++)
			d[i] = (u8)(x >> (i * 8));
	}
	u = unit(n);
	bits = n->f.bits;
	from = n->f.bit;
#define BIT(k) ((k) < have ? s[(k) / 8] >> ((k) & 7) & 1 : 0)
	if (n->kind == K_PART) {
		for (i = 0; i < bits; i++) {
			u32 k = from + i;

			n->f.b->d[k / 8] &= (u8)~(1 << (k & 7));
			n->f.b->d[k / 8] |= (u8)(BIT(i) << (k & 7));
		}
		return;
	}
	bank_of(n);
	for (at = from / (u32)u; at * (u32)u < from + bits && !A.bad; at++) {
		u32 a = at * (u32)u, x = 0;
		int part = a < from || a + (u32)u > from + bits;
		int rule = n->access >> 5 & 3;

		if (part && !rule)
			x = piece(n, a / 8, 0, 0);
		else if (part && rule == 1)
			x = ~0u;
		for (i = 0; i < (u32)u; i++)
			if (a + i >= from && a + i < from + bits) {
				x &= ~(1u << i);
				x |= (u32)BIT(a + i - from) << i;
			}
		if (!A.bad)
			piece(n, a / 8, 1, x);
	}
#undef BIT
}

/* A list of fields. `like` is what each of them begins as. */
static void fields(struct frame *f, const u8 *end, struct node like)
{
	u32 bit = 0;

	while (A.p < end && !A.bad) {
		u32 name, bits;
		const u8 *p;
		int k;

		if (*A.p == 1) {		/* how it is accessed, now */
			A.p++;
			like.access = (u8)((like.access & 0xf0) |
					   (byte() & 15));
			byte();
			continue;
		}
		if (*A.p == 2 || *A.p == 3) {
			if (*A.p == 3) {
				A.p += 4;
				continue;
			}
			A.p++;			/* and what connects it */
			if (more(1) && *A.p == 0x11) {
				A.p++;
				A.p = length();
			} else {
				path(f->scope);
			}
			continue;
		}
		name = 0;
		if (*A.p) {
			if (!more(4))
				return;
			name = read4(A.p);
			A.p += 4;
		} else {
			A.p++;
		}
		/* A length, written as that of a package is */
		p = A.p;
		if (!more(1) || !more((u32)(*p >> 6) + 1))
			return;
		k = *p >> 6;
		bits = k ? *p & 15u : *p & 63u;
		if (k)
			bits |= (u32)p[1] << 4;
		if (k > 1)
			bits |= (u32)p[2] << 12;
		if (k > 2)
			bits |= (u32)p[3] << 20;
		A.p += k + 1;
		if (name) {
			struct node *n = make(f->scope, name, like.kind);

			if (!n)
				return;
			n->access = like.access;
			n->f = like.f;
			n->f.bit = bit;
			n->f.bits = bits;
		}
		bit += bits;
	}
}

/* ------------------------------------------------------------------ *
 * Values, one as another
 * ------------------------------------------------------------------ */
static struct val of_node(struct node *n)
{
	n = real(n);
	switch (n->kind) {
	case K_NAME:   return n->v;
	case K_METHOD: return call(n, NULL);
	case K_FIELD:
	case K_INDEX:
	case K_BANK:
	case K_PART:   return field_read(n);
	default:       return (struct val){ .t = T_NODE, .n = n };
	}
}

/* What a reference leads to, as far as there is anything. */
static struct val value(struct val v)
{
	int i;

	for (i = 0; i < 16 && !A.bad; i++) {
		if (v.t == T_SLOT) {
			v = *v.v;
		} else if (v.t == T_BYTE) {
			return num(v.b->d[v.at]);
		} else if (v.t == T_NODE) {
			struct val w = of_node(v.n);

			if (w.t == T_NODE && w.n == real(v.n))
				return w;	/* a device, say */
			v = w;
		} else if (v.t == T_PATH) {
			const u8 *p = A.p, *end = A.end;
			struct path h;

			A.p = v.s;
			A.end = v.s + 1024;	/* it was whole before */
			h = path(v.scope);
			A.p = p;
			A.end = end;
			v = (struct val){ .t = T_NODE, .n = follow(&h, 0) };
			if (!v.n) {
				fail("a name leads nowhere");
				return none;
			}
		} else {
			return v;
		}
	}
	return none;
}

static u64 digits(const u8 *s, u32 n, int hex)
{
	u64 v = 0;
	u32 i = 0;

	if (n > 1 && s[0] == '0' && (s[1] | 32) == 'x') {
		i = 2;
		hex = 1;
	}
	for (; i < n; i++) {
		int c = s[i] | 32;

		if (c >= '0' && c <= '9')
			c -= '0';
		else if (hex && c >= 'a' && c <= 'f')
			c -= 'a' - 10;
		else
			break;
		v = v * (hex ? 16 : 10) + (u64)c;
	}
	return v;
}

static u64 integer(struct val v)
{
	u64 x = 0;
	u32 i;

	v = value(v);
	switch (v.t) {
	case T_NONE:			/* never set: others say 0 as well */
	case T_INT:
		return v.i;
	case T_STR:
		return num(digits(v.b->d, v.b->n, 1)).i;
	case T_BUF:
		for (i = 0; i < v.b->n && i < (A.narrow ? 4 : 8); i++)
			x |= (u64)v.b->d[i] << (i * 8);
		return x;
	}
	fail("this is not a number");
	return 0;
}

static APART struct val buffer(struct val v)
{
	u8 d[8];
	u64 x;
	int i;

	v = value(v);
	if (v.t == T_BUF)
		return v;
	if (v.t == T_STR)		/* with its end, unless it is empty */
		return blob(T_BUF, v.b->d, v.b->n ? v.b->n + 1 : 0);
	x = integer(v);
	for (i = 0; i < 8; i++)
		d[i] = (u8)(x >> (i * 8));
	return blob(T_BUF, d, A.narrow ? 4 : 8);
}

static APART struct val string(struct val v, int how)	/* 0 as is, 16, 10 */
{
	char b[24];
	struct val s;
	u32 i, k = 0;

	v = value(v);
	if (v.t == T_STR)
		return v;
	if (v.t == T_BUF) {
		s = blob(T_STR, NULL, v.b->n * 5);
		for (i = 0; i < v.b->n && !A.bad; i++) {
			snprintf(b, sizeof(b), how == 10 ? "%u" : how == 16 ?
				 "0x%02X" : "%02X", v.b->d[i]);
			if (i)
				s.b->d[k++] = how ? ',' : ' ';
			memcpy(s.b->d + k, b, strlen(b));
			k += (u32)strlen(b);
		}
		if (!A.bad)
			s.b->n = k;
		return s;
	}
	{
		u64 x = integer(v);
		int n = 20, at;

		b[n] = '\0';
		if (how == 10) {
			do {
				b[--n] = (char)('0' + (int)(x % 10));
				x /= 10;
			} while (x);
		} else {
			for (at = 0; at < (A.narrow ? 8 : 16); at++) {
				b[--n] = "0123456789ABCDEF"[x & 15];
				x >>= 4;
			}
		}
		return blob(T_STR, b + n, (u32)(20 - n));
	}
}

static void store(struct val to, struct val v)
{
	struct val *old;
	struct node *n;

	if (A.bad || to.t == T_NONE)
		return;
	if (v.t == T_SLOT || v.t == T_NODE || v.t == T_BYTE)
		;				/* that is what it is */
	else
		v = value(v);
	if (to.t == T_BYTE) {
		to.b->d[to.at] = (u8)integer(v);
		return;
	}
	if (to.t == T_SLOT) {
		old = to.v;
		if (to.arg && (old->t == T_NODE || old->t == T_SLOT ||
			       old->t == T_BYTE)) {
			struct val at = *old;	/* through the argument */

			at.arg = 0;
			store(at, v);
			return;
		}
		*old = copy(v);
		return;
	}
	if (to.t != T_NODE) {
		fail("there is nowhere to put this");
		return;
	}
	n = real(to.n);
	if (n->kind != K_NAME) {
		field_write(n, v);
		return;
	}
	v = value(v);
	switch (n->v.t) {			/* it stays what it is */
	case T_INT:
		n->v = num(integer(v));
		break;
	case T_STR:
		n->v = copy(string(v, 0));
		break;
	case T_BUF:
		v = buffer(v);
		if (A.bad)
			break;
		if (!n->v.b->n) {
			n->v = copy(v);
			break;
		}
		{
			u32 k = v.b->n < n->v.b->n ? v.b->n : n->v.b->n;

			memcpy(n->v.b->d, v.b->d, k);
			memset(n->v.b->d + k, 0, n->v.b->n - k);
		}
		break;
	default:
		n->v = copy(v);
	}
}

/* ------------------------------------------------------------------ *
 * What it says to do
 * ------------------------------------------------------------------ */
enum { GO, BREAK, AGAIN, RETURN };

/* The length of what comes, counted from its own first byte. */
static const u8 *length(void)
{
	const u8 *from = A.p;
	u32 b = byte(), n = b & 63, k = b >> 6, i;

	if (k)
		n = b & 15;
	for (i = 0; i < k; i++)
		n |= byte() << (4 + i * 8);
	if (A.bad || n > (u32)(A.end - from) || from + n < A.p) {
		fail("a part is longer than the whole");
		return A.p;
	}
	return from + n;
}

static struct val builtin(const struct val *arg)
{
	struct val s = value(arg[0]);

	/* _OSI: firmware leaves things out for what it has not heard of. */
	return num(s.t == T_STR && !strncmp((char *)s.b->d, "Windows ", 8) ?
		   ~0ull : 0);
}

static struct val call(struct node *n, const struct val *arg)
{
	struct frame *f;
	const u8 *p = A.p, *end = A.end;
	struct node *mark = A.newest;
	int i, flow = GO;
	struct val r;

	if (deep())
		return none;
	if (!n->code.p)
		return builtin(arg);
	f = get(sizeof(*f));
	if (!f)
		return none;
	f->scope = n;
	for (i = 0; i < n->args && i < 7; i++)
		if (arg)
			f->arg[i] = arg[i];
	A.p = n->code.p;
	A.end = n->code.end;
	terms(f, A.end, &flow);
	unmake(mark);
	A.p = p;
	A.end = end;
	/* What it returns may be a variable of its own. */
	r = f->ret;
	return flow == RETURN ? r : num(0);
}

/* What is asked of it comes after its name. */
static APART struct val invoke(struct frame *f, struct node *n)
{
	struct val arg[7];
	int i;

	for (i = 0; i < 7; i++)
		arg[i] = i < n->args && !A.bad ? term(f) : none;
	return A.bad ? none : call(n, arg);
}

static struct val slot(struct val *v, int arg)
{
	return (struct val){ .t = T_SLOT, .arg = (u8)arg, .v = v };
}

/* A reference to a place in something. */
static APART struct val index_of(struct frame *f)
{
	struct val in = value(term(f)), r = none;
	u32 i = (u32)integer(term(f));
	struct val to = target(f);

	if (A.bad)
		return none;
	if (in.t == T_PKG && i < in.p->n)
		r = slot(&in.p->e[i], 0);
	else if ((in.t == T_BUF || in.t == T_STR) && i < in.b->n)
		r = (struct val){ .t = T_BYTE, .at = i, .b = in.b };
	else
		fail("a place outside of what it is in");
	store(to, r);
	return r;
}

/* Where something is to go. Nothing, if it is not wanted. */
static struct val target(struct frame *f)
{
	int c;

	if (!more(1) || deep())
		return none;
	c = *A.p;
	if (c == 0) {
		A.p++;
		return none;
	}
	if (c >= 0x60 && c <= 0x67) {
		A.p++;
		return slot(&f->loc[c - 0x60], 0);
	}
	if (c >= 0x68 && c <= 0x6e) {
		A.p++;
		return slot(&f->arg[c - 0x68], 1);
	}
	if (c == 0x5b && more(2) && A.p[1] == 0x31) {
		A.p += 2;			/* a debugger, if there is */
		return none;
	}
	if (is_name(c)) {
		struct path h = path(f->scope);
		struct node *n = A.bad ? NULL : follow(&h, 0);

		if (!n) {
			fail("a name leads nowhere");
			return none;
		}
		if (n->kind == K_METHOD)	/* that says where */
			return invoke(f, n);
		return (struct val){ .t = T_NODE, .n = n };
	}
	if (c == 0x88) {
		A.p++;
		return index_of(f);
	}
	if (c == 0x83) {			/* DerefOf: one step */
		struct val v;

		A.p++;
		v = term(f);
		if (v.t == T_SLOT && !v.arg &&
		    (v.v->t == T_NODE || v.v->t == T_SLOT || v.v->t == T_BYTE))
			return *v.v;
		return v;
	}
	return term(f);
}

/* Create...Field: a name for some bits of a buffer. */
static APART void part(struct frame *f, int bits)
{
	struct val in = value(term(f));
	u32 at = (u32)integer(term(f));
	struct node *n;

	if (bits > 1)
		at *= 8;
	if (!bits)				/* CreateField: both in bits */
		bits = (int)integer(term(f));
	n = declare(f, K_PART);
	if (A.bad || !n)
		return;
	if (in.t != T_BUF || bits <= 0 || at + (u32)bits > in.b->n * 8 ||
	    at + (u32)bits < at) {
		fail("a field outside of its buffer");
		return;
	}
	n->f.b = in.b;
	n->f.bit = at;
	n->f.bits = (u32)bits;
}

static APART struct val package(struct frame *f, int counted)
{
	const u8 *end = length(), *was = A.end;
	u32 n = counted ? byte() : (u32)integer(term(f)), i;
	struct val v = pack(n);

	A.end = end;
	for (i = 0; i < n && A.p < end && !A.bad; i++) {
		if (is_name(*A.p)) {
			v.p->e[i].t = T_PATH;
			v.p->e[i].s = A.p;
			v.p->e[i].scope = f->scope;
			path(f->scope);
		} else {
			v.p->e[i] = copy(term(f));
		}
	}
	A.end = was;
	A.p = end;
	return v;
}

static APART int compare(struct val a, struct val b)
{
	u32 n;
	int c;

	a = value(a);
	b = value(b);
	if (a.t == T_STR || a.t == T_BUF) {
		b = a.t == T_STR ? string(b, 0) : buffer(b);
		if (A.bad)
			return 0;
		n = a.b->n < b.b->n ? a.b->n : b.b->n;
		c = memcmp(a.b->d, b.b->d, n);
		return c ? c : a.b->n < b.b->n ? -1 : a.b->n > b.b->n;
	}
	{
		u64 x = integer(a), y = integer(b);

		return x < y ? -1 : x > y;
	}
}

static APART struct val concat(struct val a, struct val b)
{
	struct val v;

	a = value(a);
	if (a.t == T_STR) {
		b = string(b, 0);
	} else {
		a = buffer(a);
		b = buffer(b);
	}
	if (A.bad)
		return none;
	v = blob(a.t, NULL, a.b->n + b.b->n);
	if (A.bad)
		return none;
	memcpy(v.b->d, a.b->d, a.b->n);
	memcpy(v.b->d + a.b->n, b.b->d, b.b->n);
	return v;
}

static int match(int how, u64 a, u64 b)
{
	switch (how) {
	case 0: return 1;
	case 1: return a == b;
	case 2: return a <= b;
	case 3: return a < b;
	case 4: return a >= b;
	default: return a > b;
	}
}

static u64 sum(int c, u64 a, u64 b)
{
	switch (c) {
	case 0x72: return a + b;
	case 0x74: return a - b;
	case 0x77: return a * b;
	case 0x79: return b < 64 ? a << b : 0;
	case 0x7a: return b < 64 ? a >> b : 0;
	case 0x7b: return a & b;
	case 0x7c: return ~(a & b);
	case 0x7d: return a | b;
	case 0x7e: return ~(a | b);
	case 0x7f: return a ^ b;
	}
	if (!b)
		fail("it divides by zero");
	return b ? a % b : 0;			/* 0x85 */
}

/* Those that begin with 0x5b. */
static APART struct val extended(struct frame *f)
{
	const u8 *end;
	struct node *n, like;
	struct val v, w;
	int c = (int)byte();

	switch (c) {
	case 0x01:				/* Mutex */
		declare(f, K_OTHER);
		byte();
		return none;
	case 0x02:				/* Event */
		declare(f, K_OTHER);
		return none;
	case 0x12:				/* CondRefOf */
		if (more(1) && is_name(*A.p)) {
			struct path h = path(f->scope);

			n = A.bad ? NULL : follow(&h, 0);
			v = (struct val){ .t = n ? T_NODE : T_NONE, .n = n };
		} else {
			v = target(f);
		}
		w = target(f);
		if (v.t != T_NONE)
			store(w, v);
		return num(v.t != T_NONE ? ~0ull : 0);
	case 0x13: {				/* CreateField */
		part(f, 0);
		return none;
	}
	case 0x21:				/* Stall */
	case 0x22: {				/* Sleep */
		u64 t = integer(term(f));

		if (c == 0x22)
			t = t > 100 ? 100000 : t * 1000;
		aml_wait(t > 100000 ? 100000 : (u32)t);
		return none;
	}
	case 0x23:				/* Acquire: nobody else is here */
		target(f);
		little(2);
		return num(0);
	case 0x24:				/* Signal, Reset, Release */
	case 0x26:
	case 0x27:
		target(f);
		return none;
	case 0x25:				/* Wait */
		target(f);
		term(f);
		return num(0);
	case 0x28:				/* FromBCD, ToBCD */
	case 0x29: {
		u64 x = integer(term(f)), r = 0, m = 1;
		int in = c == 0x28 ? 16 : 10, out = 26 - in;

		for (; x; x /= (u32)in, m *= (u32)out)
			r += x % (u32)in * m;
		v = num(r);
		store(target(f), v);
		return v;
	}
	case 0x30:
		return num(2);			/* Revision */
	case 0x31:
		return num(0);			/* Debug */
	case 0x33:				/* Timer, in 100 ns */
		return num((u64)aml_ms() * 10000);
	case 0x80:				/* OperationRegion */
		n = declare(f, K_REGION);
		c = (int)byte();
		end = A.p;
		{
			/* Only stepped over for now: what it needs may not
			 * be there yet. */
			struct val skipped[2];
			int was = A.loading;

			if (!was || !n) {
				skipped[0] = term(f);
				skipped[1] = term(f);
				if (n && !A.bad) {
					n->r.at = integer(skipped[0]);
					n->r.n = (u32)integer(skipped[1]);
					n->args = 1;
					n->space = (u8)c;
				}
				return none;
			}
			n->space = (u8)c;
			n->args = 0;
			A.loading = 2;		/* do nothing, just read */
			term(f);
			term(f);
			A.loading = was;
			n->code.p = end;
			n->code.end = A.p;
		}
		return none;
	case 0x81:				/* Field */
	case 0x86:				/* IndexField */
	case 0x87:				/* BankField */
		end = length();
		memset(&like, 0, sizeof(like));
		like.kind = c == 0x81 ? K_FIELD : c == 0x86 ? K_INDEX : K_BANK;
		{
			struct path h = path(f->scope);

			like.f.in = A.bad ? NULL : follow(&h, 0);
			if (c != 0x81 && !A.bad) {
				h = path(f->scope);
				like.f.data = A.bad ? NULL : follow(&h, 0);
			}
		}
		if (c == 0x87)
			like.f.bank = (u32)integer(term(f));
		like.access = (u8)byte();
		if (!A.bad && (!like.f.in || (c != 0x81 && !like.f.data))) {
			if (!A.loading)
				fail("fields of nothing");
		} else {
			fields(f, end, like);
		}
		if (!A.bad)
			A.p = end;
		return none;
	case 0x82:				/* Device */
	case 0x83:				/* Processor */
	case 0x84:				/* PowerResource */
	case 0x85: {				/* ThermalZone */
		struct node *was = f->scope;
		const u8 *old = A.end;
		int flow = GO;

		end = length();
		n = declare(f, c == 0x82 ? K_DEVICE : K_OTHER);
		if (c == 0x83)
			little(6);
		else if (c == 0x84)
			little(3);
		if (n && !A.bad) {
			f->scope = n;
			A.end = end;
			terms(f, end, &flow);
			f->scope = was;
			A.end = old;
		}
		if (!A.bad)
			A.p = end;
		return none;
	}
	case 0x88:				/* DataTableRegion */
		declare(f, K_OTHER);
		term(f);
		term(f);
		term(f);
		return none;
	}
	fail("an instruction Orvix does not know");
	return none;
}

/* Numbers, and what comes of them */
static APART struct val sums(struct frame *f, int c)
{
	struct val v, w;
	u64 a, b;
	u32 i, k;

	switch (c) {
	case 0x72: case 0x74: case 0x77: case 0x79: case 0x7a: case 0x7b:
	case 0x7c: case 0x7d: case 0x7e: case 0x7f: case 0x85:
		a = integer(term(f));
		b = integer(term(f));
		v = num(sum(c, a, b));
		store(target(f), v);
		return v;
	case 0x78:				/* Divide */
		a = integer(term(f));
		b = integer(term(f));
		w = target(f);
		if (!b)
			fail("it divides by zero");
		store(w, num(b ? a % b : 0));
		v = num(b ? a / b : 0);
		store(target(f), v);
		return v;
	case 0x75:				/* Increment, Decrement */
	case 0x76:
		w = target(f);
		v = num(integer(w) + (c == 0x75 ? 1 : ~0ull));
		store(w, v);
		return v;
	case 0x80:				/* Not */
		v = num(~integer(term(f)));
		store(target(f), v);
		return v;
	case 0x81:				/* FindSetLeftBit, Right */
	case 0x82:
		a = integer(term(f));
		k = 0;
		for (i = 0; i < 64; i++)
			if (a >> i & 1) {
				k = i + 1;
				if (c == 0x82)
					break;
			}
		v = num(k);
		store(target(f), v);
		return v;
	}
	return none;
}

/* True or not */
static APART struct val logic(struct frame *f, int c)
{
	struct val v, w;
	u64 a, b;
	u32 k;

	switch (c) {
	case 0x90: a = integer(term(f)); b = integer(term(f));
		   return num(a && b ? ~0ull : 0);
	case 0x91: a = integer(term(f)); b = integer(term(f));
		   return num(a || b ? ~0ull : 0);
	case 0x92: return num(integer(term(f)) ? 0 : ~0ull);
	case 0x93: case 0x94: case 0x95:
		v = term(f);
		w = term(f);
		c -= 0x94;			/* -1 equal, 0 more, 1 less */
		k = (u32)(compare(v, w) + 1);	/* 0 less, 1 equal, 2 more */
		return num(k == (c < 0 ? 1u : c ? 0u : 2u) ? ~0ull : 0);
	}
	return none;
}

/* One thing out of others */
static APART struct val convert(struct frame *f, int c)
{
	struct val v, w;
	u64 a, b;
	u32 i;

	switch (c) {
	case 0x73:				/* Concatenate */
	case 0x84:				/* ... resources: the same with
						 * one end instead of two */
		v = term(f);
		w = term(f);
		if (c == 0x84) {
			v = copy(buffer(v));
			if (!A.bad && v.b->n >= 2)
				v.b->n -= 2;
		}
		v = concat(v, w);
		store(target(f), v);
		return v;
	case 0x96:				/* ToBuffer */
		v = copy(buffer(term(f)));
		store(target(f), v);
		return v;
	case 0x97:				/* ToDecimalString, ToHex... */
	case 0x98:
		v = copy(string(term(f), c == 0x97 ? 10 : 16));
		store(target(f), v);
		return v;
	case 0x99:				/* ToInteger */
		v = value(term(f));
		v = num(v.t == T_STR ? digits(v.b->d, v.b->n, 0) : integer(v));
		store(target(f), v);
		return v;
	case 0x9c:				/* ToString */
		v = buffer(term(f));
		a = integer(term(f));
		for (i = 0; !A.bad && i < v.b->n && i < a && v.b->d[i]; i++)
			;
		v = A.bad ? none : blob(T_STR, v.b->d, i);
		store(target(f), v);
		return v;
	case 0x9e:				/* Mid */
		v = value(term(f));
		if (v.t != T_STR && v.t != T_BUF)
			v = buffer(v);
		a = integer(term(f));
		b = integer(term(f));
		if (A.bad)
			return none;
		if (a > v.b->n)
			a = v.b->n;
		if (b > v.b->n - a)
			b = v.b->n - a;
		v = blob(v.t, v.b->d + a, (u32)b);
		store(target(f), v);
		return v;
	}
	return none;
}

/* What something is, and where in it */
static APART struct val about(struct frame *f, int c)
{
	struct val v;
	u64 a, b;
	u32 i;

	switch (c) {
	case 0x8e:				/* ObjectType */
		if (A.p < A.end && is_name(*A.p)) {
			struct path h = path(f->scope);
			struct node *n = A.bad ? NULL : follow(&h, 0);

			if (!n || n->kind != K_NAME)
				return num(!n ? 0 : n->kind == K_DEVICE ? 6 :
					   n->kind == K_METHOD ? 8 :
					   n->kind == K_REGION ? 10 :
					   n->kind == K_PART ? 14 :
					   n->kind >= K_FIELD &&
					   n->kind <= K_BANK ? 5 : 0);
			v = n->v;
		} else {
			v = value(target(f));
		}
		return num(v.t <= T_PKG ? v.t : v.t == T_NODE ? 6 : 0);
	case 0x89: {				/* Match */
		struct val in = value(term(f));
		int one = (int)byte(), two;

		a = integer(term(f));
		two = (int)byte();
		b = integer(term(f));
		i = (u32)integer(term(f));
		if (in.t != T_PKG)
			fail("this is not a package");
		for (; !A.bad && i < in.p->n; i++) {
			struct val e = value(in.p->e[i]);

			if (e.t == T_INT && match(one, e.i, a) &&
			    match(two, e.i, b))
				return num(i);
		}
		return num(~0ull);
	}
	}
	return none;
}

static struct val term(struct frame *f)
{
	struct val v, w;
	const u8 *end, *old;
	u32 i, k;
	int c;

	if (deep() || !more(1))
		return none;
	if (++A.steps > STEPS || (!(A.steps & 63) && (s32)(aml_ms() - A.since) > TIME)) {
		fail("it takes too long");
		return none;
	}
	c = *A.p;
	if (is_name(c)) {
		struct path h = path(f->scope);
		struct node *n = A.bad ? NULL : follow(&h, 0);

		if (A.loading == 2) {
			for (i = 0; n && n->kind == K_METHOD && i < n->args &&
			     !A.bad; i++)
				term(f);
			return num(0);
		}
		if (!n) {
			fail("a name leads nowhere");
			return none;
		}
		if (n->kind != K_METHOD)
			return of_node(n);
		return invoke(f, n);
	}
	A.p++;
	if (c >= 0x60 && c <= 0x67)
		return f->loc[c - 0x60];
	if (c >= 0x68 && c <= 0x6e)
		return f->arg[c - 0x68];
	switch (c) {
	case 0x00: return num(0);
	case 0x01: return num(1);
	case 0xff: return num(~0ull);
	case 0x0a: return num(little(1));
	case 0x0b: return num(little(2));
	case 0x0c: return num(little(4));
	case 0x0e: return num(little(8));
	case 0x0d:				/* a string */
		for (old = A.p; more(1) && *A.p; A.p++)
			;
		v = blob(T_STR, old, (u32)(A.p - old));
		byte();
		return v;
	case 0x11:				/* Buffer */
		end = length();
		i = (u32)integer(term(f));
		k = A.bad ? 0 : (u32)(end - A.p);
		v = blob(T_BUF, NULL, i > k ? i : k);
		if (A.bad)
			return none;
		memcpy(v.b->d, A.p, k);
		A.p = end;
		return v;
	case 0x12: return package(f, 1);
	case 0x13: return package(f, 0);
	case 0x5b: return extended(f);

	case 0x70:				/* Store */
	case 0x9d:				/* CopyObject */
		v = term(f);
		w = target(f);
		if (c == 0x9d && w.t == T_NODE && real(w.n)->kind == K_NAME)
			real(w.n)->v = copy(value(v));
		else
			store(w, v);
		return v;
	case 0x71:				/* RefOf */
		return target(f);
	case 0x83:				/* DerefOf */
		v = term(f);
		if (v.t == T_STR) {
			struct node *n = lookup((char *)v.b->d);

			if (!n)
				fail("a name leads nowhere");
			return n ? of_node(n) : none;
		}
		if (v.t == T_SLOT) {
			v = *v.v;
			return v.t == T_PATH ? value(v) : v;
		}
		return value(v);
	case 0x88: return index_of(f);
	case 0x86:				/* Notify */
		target(f);
		term(f);
		return none;
	case 0x87:				/* SizeOf */
		v = value(target(f));
		if (v.t == T_PKG)
			return num(v.p->n);
		if (v.t != T_STR && v.t != T_BUF)
			fail("this has no size");
		return num(A.bad ? 0 : v.b->n);
	case 0x8a: part(f, 32); return none;
	case 0x8b: part(f, 16); return none;
	case 0x8c: part(f, 8); return none;
	case 0x8d: part(f, 1); return none;
	case 0x8f: part(f, 64); return none;
	}
	if ((c >= 0x72 && c <= 0x7f && c != 0x73) || (c >= 0x80 && c <= 0x82) ||
	    c == 0x85)
		return sums(f, c);
	if (c >= 0x90 && c <= 0x95)
		return logic(f, c);
	if (c == 0x73 || c == 0x84 || (c >= 0x96 && c <= 0x99) || c == 0x9c ||
	    c == 0x9e)
		return convert(f, c);
	if (c == 0x89 || c == 0x8e)
		return about(f, c);
	A.p--;
	fail("an instruction Orvix does not know");
	return none;
}

/* Something in a table was of no use, for want of another table perhaps, or
 * of a device. The rest may well be: it goes on after the innermost part. */
static void forgive(const u8 *body)
{
	if (!A.bad || !A.loading || !body || A.steps > STEPS ||
	    A.used + 65536 > A.room)
		return;
	A.bad = 0;
	A.p = body;
}

/* One after the other, up to `end`. */
static void terms(struct frame *f, const u8 *end, int *flow)
{
	struct node *n, *was, *to;
	const u8 *body, *old, *from;
	struct val v;
	int c;

	while (A.p < end && !A.bad && *flow == GO) {
		if (deep())
			return;
		body = NULL;
		old = A.end;
		was = f->scope;
		from = A.p;
		c = *A.p;
		switch (c) {
		case 0x06: {				/* Alias */
			struct path h;

			A.p++;
			h = path(f->scope);
			to = A.bad ? NULL : follow(&h, 0);
			n = declare(f, K_ALIAS);
			if (n && to)
				n->to = to;
			else if (n)
				n->kind = K_OTHER;
			break;
		}
		case 0x08:				/* Name */
			A.p++;
			n = declare(f, K_NAME);
			v = more(1) && is_name(*A.p) ? target(f) : term(f);
			if (n && !A.bad)
				n->v = v;
			break;
		case 0x10:				/* Scope */
			A.p++;
			body = length();
			n = declare(f, K_SCOPE);
			if (n && !A.bad) {
				f->scope = n;
				A.end = body;
				terms(f, body, flow);
				f->scope = was;
				A.end = old;
			}
			if (!A.bad)
				A.p = body;
			break;
		case 0x14:				/* Method */
			A.p++;
			body = length();
			n = declare(f, K_METHOD);
			c = (int)byte();
			if (n && !A.bad) {
				n->args = (u8)(c & 7);
				n->code.p = A.p;
				n->code.end = body;
			}
			if (!A.bad)
				A.p = body;
			break;
		case 0x15:				/* External */
			A.p++;
			path(f->scope);
			little(2);
			break;
		case 0xa0:				/* If, and Else */
			A.p++;
			body = length();
			A.end = body;
			c = integer(term(f)) != 0;
			if (c)
				terms(f, body, flow);
			A.end = old;
			if (A.bad)
				break;
			A.p = body;
			while (A.p < end && *A.p == 0xa1) {
				A.p++;
				body = length();
				A.end = body;
				if (!c && !A.bad)
					terms(f, body, flow);
				A.end = old;
				if (A.bad)
					break;
				A.p = body;
			}
			break;
		case 0xa2:				/* While */
			A.p++;
			body = length();
			from = A.p;
			A.end = body;
			while (!A.bad && *flow == GO) {
				A.p = from;
				if (!integer(term(f)))
					break;
				terms(f, body, flow);
				if (*flow == AGAIN)
					*flow = GO;
			}
			A.end = old;
			if (*flow == BREAK)
				*flow = GO;
			if (!A.bad)
				A.p = body;
			break;
		case 0x9f: *flow = AGAIN; break;	/* Continue */
		case 0xa5: *flow = BREAK; break;
		case 0xa4:				/* Return */
			A.p++;
			f->ret = term(f);
			*flow = RETURN;
			break;
		case 0xa3:				/* Noop, BreakPoint */
		case 0xcc:
			A.p++;
			break;
		case 0x5b:			/* a device, or fields */
			if (more(3) && A.p[1] >= 0x81 && A.p[1] <= 0x87) {
				A.p += 2;
				body = length();
				A.p = from;
			}
			term(f);
			break;
		default:
			term(f);
		}
		if (A.bad) {
			forgive(body);
			A.end = old;
			f->scope = was;
		}
	}
}

/* ------------------------------------------------------------------ *
 * Asking it something
 * ------------------------------------------------------------------ */
static void begin(void)
{
	static const u8 nothing[1];

	A.bad = A.steps = 0;
	A.why = "";
	A.since = aml_ms();
	A.floor = (const u8 *)__builtin_frame_address(0) - STACK;
	A.p = A.end = nothing;
}

/* All as it was when everything had been read. */
static void put_back(void)
{
	if (!A.kept)
		return;
	memcpy(A.mem, A.kept, A.keep);
	memcpy(A.place, A.was, sizeof(A.place));
	A.newest = NULL;		/* those there are now stay */
	A.used = A.keep;
}

int aml_open(u32 room)
{
	struct node *n;
	static const char *const own[] = { "_SB_", "_GPE", "_PR_", "_SI_",
					   "_TZ_" };
	u32 i;

	memset(&A, 0, sizeof(A));
	A.mem = big_alloc(room);
	if (!A.mem)
		return 0;
	A.room = room;
	begin();
	A.root.kind = K_SCOPE;
	for (i = 0; i < 5; i++)
		make(&A.root, read4((const u8 *)own[i]),
		     i ? K_OTHER : K_DEVICE);
	make(&A.root, NAME4('_', 'G', 'L', '_'), K_OTHER);
	n = make(&A.root, NAME4('_', 'O', 'S', 'I'), K_METHOD);
	n->args = 1;				/* and no code: builtin() */
	n = make(&A.root, NAME4('_', 'O', 'S', '_'), K_NAME);
	n->v = blob(T_STR, "Microsoft Windows NT", 20);
	n = make(&A.root, NAME4('_', 'R', 'E', 'V'), K_NAME);
	n->v = num(2);
	return !A.bad;
}

void aml_close(void)
{
	if (A.kept)
		big_free(A.kept, A.keep);
	if (A.mem)
		big_free(A.mem, A.room);
	A.mem = A.kept = NULL;
	A.nbat = A.nec = 0;
}

u32 aml_used(void) { return A.used; }
const char *aml_why(void) { return A.why; }

int aml_table(const u8 *t)
{
	u32 n = read4(t + 4);
	struct frame *f;
	int flow = GO;

	begin();
	A.since += 3000;		/* reading may take longer */
	A.steps = -4 * STEPS;
	f = get(sizeof(*f));
	if (!f || n < 36)
		return 0;
	if (!memcmp(t, "DSDT", 4))
		A.narrow = t[8] < 2;
	f->scope = &A.root;
	A.p = t + 36;
	A.end = t + n;
	A.loading = 1;
	terms(f, A.end, &flow);
	A.loading = 0;
	return !A.bad;
}

static int is_hid(struct node *dev, u32 eisa, const char *name)
{
	struct node *n = child(dev, NAME4('_', 'H', 'I', 'D'));
	struct val v;

	if (!n || n->kind != K_NAME)
		return 0;
	v = n->v;
	return (v.t == T_INT && v.i == eisa) ||
	       (v.t == T_STR && !strcmp((char *)v.b->d, name));
}

static int room_for_ec(void);

int aml_ready(void)
{
	struct node *n, *r, *all = A.newest;
	struct val arg[7];
	int i, k;

	begin();
	for (n = A.newest; n; n = n->older) {
		if (n->kind != K_DEVICE)
			continue;
		if (is_hid(n, 0x0a0cd041, "PNP0C0A") && A.nbat < 4)
			A.bat[A.nbat++] = n;
		else if (is_hid(n, 0x090cd041, "PNP0C09") && A.nec < 4)
			A.ec[A.nec++] = n;
		else if (is_hid(n, 0, "ACPI0003"))
			A.ac = n;
	}
	if (!A.nbat)
		return 0;
	/* What firmware wants to do before anything else, as far as the
	 * batteries depend on it: to find out which Windows this is. */
	for (i = 0; i < A.nbat + A.nec; i++) {
		struct node *way[16];

		n = i < A.nbat ? A.bat[i] : A.ec[i - A.nbat];
		for (k = 0; n && k < 16; n = n->up)
			way[k++] = n;
		while (k-- > 0) {
			n = child(way[k], NAME4('_', 'I', 'N', 'I'));
			if (!n || n->kind != K_METHOD || n->space ||
			    !room_for_ec())
				continue;
			n->space = 1;			/* once is enough */
			begin();
			call(n, NULL);
		}
	}
	/* It may be waiting to hear that its controller can be used. */
	memset(arg, 0, sizeof(arg));
	arg[0] = num(3);
	arg[1] = num(1);
	for (n = all; n && room_for_ec(); n = n->older) {
		if (n->name != NAME4('_', 'R', 'E', 'G') ||
		    n->kind != K_METHOD || n->args != 2)
			continue;
		/* Of the controller itself, or of whoever sees into it */
		for (k = 0; k < A.nec && n->up != A.ec[k]; k++)
			;
		for (r = all; r && k == A.nec; r = r->older)
			if (r->kind == K_REGION && r->space == 3 &&
			    r->up == n->up)
				break;
		if (!r)
			continue;
		begin();
		call(n, arg);
	}
	A.keep = A.used;
	A.kept = big_alloc(A.keep);
	if (!A.kept)
		return 0;
	memcpy(A.kept, A.mem, A.keep);
	memcpy(A.was, A.place, sizeof(A.was));
	A.newest = NULL;
	return A.nbat;
}

static int room_for_ec(void) { return A.room - A.used > 65536; }

/* A method or a value of a device. T_NONE without an error: it has none. */
static struct val ask(struct node *dev, u32 name)
{
	struct node *n = child(dev, name);

	begin();
	return n ? value((struct val){ .t = T_NODE, .n = n }) : none;
}

static int entry(struct val v, u32 i)
{
	struct val e;

	if (v.t != T_PKG || i >= v.p->n || v.p->e[i].t == T_NONE)
		return -1;
	e = value(v.p->e[i]);
	if (A.bad || (e.t != T_INT && e.t != T_BUF && e.t != T_STR))
		return -1;
	return integer(e) > 0x7ffffffe ? -1 : (int)integer(e);
}

/* The ports of a controller, out of the list of what it uses. */
static int ports_of(struct node *ec, u16 *data, u16 *cmd)
{
	struct val v;
	u32 i, k = 0;
	u16 got[2];

	/* One set of tables is made to do for several models, and may tell
	 * of a controller that this one does not have. */
	v = ask(ec, NAME4('_', 'S', 'T', 'A'));
	if (A.bad || (v.t != T_NONE && !(integer(v) & 1)))
		return 0;
	v = ask(ec, NAME4('_', 'C', 'R', 'S'));
	if (A.bad || v.t != T_BUF)
		return 0;
	for (i = 0; i + 1 < v.b->n && k < 2; ) {
		const u8 *d = v.b->d + i;
		u32 len = d[0] & 0x80 ? 3u + d[1] + (i + 2 < v.b->n ?
						     d[2] * 256u : 0) :
			  1u + (d[0] & 7);

		if (i + len > v.b->n || (d[0] & 0xf8) == 0x78)
			break;
		if (d[0] == 0x47)			/* IO */
			got[k++] = (u16)(d[2] | d[3] << 8);
		else if (d[0] == 0x4b)			/* FixedIO */
			got[k++] = (u16)(d[1] | d[2] << 8);
		i += len;
	}
	if (k < 2)
		return 0;
	*data = got[0];
	*cmd = got[1];
	return 1;
}

int aml_ec_ports(u16 *data, u16 *cmd)
{
	int i;

	put_back();
	for (i = 0; i < A.nec; i++)
		if (ports_of(A.ec[i], data, cmd))
			return 1;
	return 0;
}

int aml_battery(int i, struct aml_battery *b)
{
	struct node *d = i < A.nbat ? A.bat[i] : NULL;
	struct val v;
	int state, x;

	memset(b, 0, sizeof(*b));
	if (!d)
		return 0;
	put_back();
	v = ask(d, NAME4('_', 'S', 'T', 'A'));
	if (A.bad)
		return 0;
	if (v.t != T_NONE && !(integer(v) & 16))
		return 1;			/* it is not in */
	x = 1;
	v = child(d, NAME4('_', 'B', 'I', 'X')) ?
	    ask(d, NAME4('_', 'B', 'I', 'X')) : none;
	if (A.bad || v.t != T_PKG || entry(v, 3) <= 0) {
		x = 0;
		v = ask(d, NAME4('_', 'B', 'I', 'F'));
	}
	if (v.t != T_PKG)
		fail("it says nothing about itself");
	if (A.bad)
		return 0;
	b->milliwatts = entry(v, (u32)x) == 0;
	b->full = entry(v, (u32)x + 2);
	if (b->full <= 0)			/* then what it was made for */
		b->full = entry(v, (u32)x + 1);
	v = ask(d, NAME4('_', 'B', 'S', 'T'));
	if (v.t != T_PKG)
		fail("it does not say how it is");
	if (A.bad)
		return 0;
	state = entry(v, 0);
	b->here = 1;
	b->discharging = state > 0 && state & 1;
	b->charging = state > 0 && !(state & 1) && state & 2;
	b->rate = entry(v, 1);
	b->left = entry(v, 2);
	return !A.bad;
}

int aml_mains(void)
{
	struct val v;
	u64 is;

	if (!A.ac)
		return -1;
	put_back();
	v = ask(A.ac, NAME4('_', 'P', 'S', 'R'));
	if (A.bad || v.t == T_NONE)
		return -1;
	is = integer(v);
	return A.bad ? -1 : is != 0;
}

static int words(struct val v, char *out, int size)
{
	int n = 0;
	u32 i;

	if (v.t == T_PATH || v.t == T_NODE || v.t == T_SLOT || v.t == T_BYTE)
		return snprintf(out, (size_t)size, "ref");
	if (v.t == T_INT)
		return snprintf(out, (size_t)size, "%08x%08x",
				(u32)(v.i >> 32), (u32)v.i);
	if (v.t == T_STR)
		return snprintf(out, (size_t)size, "\"%s\"", v.b->d);
	if (v.t == T_BUF)
		return snprintf(out, (size_t)size, "buffer %u", v.b->n);
	if (v.t != T_PKG)
		return snprintf(out, (size_t)size, "none");
	n = snprintf(out, (size_t)size, "{");
	for (i = 0; i < v.p->n && n < size - 90; i++) {
		n += words(v.p->e[i], out + n, size - n);
		n += snprintf(out + n, (size_t)(size - n), " ");
	}
	return n + snprintf(out + n, (size_t)(size - n), "}");
}

int aml_ask(const char *name, char *out, int size)
{
	struct node *n;
	struct val v;

	begin();
	n = lookup(name);
	if (!n)
		return 0;
	v = value((struct val){ .t = T_NODE, .n = n });
	if (A.bad)
		return 0;
	words(v, out, size);
	return 1;
}
