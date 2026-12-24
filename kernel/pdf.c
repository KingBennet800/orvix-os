/* Orvix OS - reading PDF files
 *
 * A PDF is a heap of numbered objects with a table at the end that says
 * where each one starts. When the table is wrong, and it often is, the file
 * is searched from end to end instead and a new one made. Nothing is read
 * before it is asked for.
 */
#include "pdfint.h"
#include "picture.h"
#include "net.h"

const struct ob ob_nil;

/* ------------------------------------------------------------------ *
 * Memory
 * ------------------------------------------------------------------ */
void *ar_get(struct arena *a, u32 n)
{
	struct chunk *c = a->top;
	void *p;

	n = (n + 7) & ~7u;
	if (!c || n > c->size - c->used) {
		u32 size = n > 32000 ? n : 32000;

		if (n > a->max || a->total > a->max - n)
			return NULL;
		c = kmalloc(sizeof(*c) + size);
		if (!c)
			return NULL;
		c->size = size;
		c->used = 0;
		c->next = a->top;
		a->top = c;
		a->total += size;
	}
	p = (u8 *)(c + 1) + c->used;
	c->used += n;
	memset(p, 0, n);
	return p;
}

void ar_free(struct arena *a)
{
	while (a->top) {
		struct chunk *c = a->top;

		a->top = c->next;
		kfree(c);
	}
	a->total = 0;
}

void ar_reset(struct arena *a)
{
	struct chunk *c;

	while (a->top && a->top->next) {
		c = a->top;
		a->top = c->next;
		a->total -= c->size;
		kfree(c);
	}
	if (a->top)
		a->top->used = 0;
}

/* ------------------------------------------------------------------ *
 * Words and lists
 * ------------------------------------------------------------------ */
static int white(int c)
{
	return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' ||
	       !c;
}

static int ends_word(int c)
{
	return white(c) || c == '(' || c == ')' || c == '<' || c == '>' ||
	       c == '[' || c == ']' || c == '{' || c == '}' || c == '/' ||
	       c == '%';
}

static int hex1(int c)
{
	return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' &&
	       (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
}

static void skip_white(struct lex *l)
{
	while (l->at < l->end) {
		if (*l->at == '%')
			while (l->at < l->end && *l->at != '\n' &&
			       *l->at != '\r')
				l->at++;
		else if (white(*l->at))
			l->at++;
		else
			break;
	}
}

static int whole(const u8 **pp, const u8 *end, int *v)
{
	const u8 *p = *pp;
	u32 n = 0;

	if (p >= end || *p < '0' || *p > '9')
		return 0;
	for (; p < end && *p >= '0' && *p <= '9'; p++)
		n = n * 10 + (*p - '0');	/* may go round: see lex_num */
	*v = (int)n;
	*pp = p;
	return 1;
}

static void lex_num(struct lex *l, struct ob *o)
{
	const u8 *p = l->at, *q;
	int v, g;

	o->type = O_NUM;
	q = p + (*p == '-' || *p == '+');
	if (whole(&q, l->end, &v) && (q >= l->end || ends_word(*q))) {
		o->num = *p == '-' ? 0 - (u32)v : (u32)v;	/* as bits */
		if (v < 0 || q - p > 10)
			v = 2000000001;
		o->i = *p == '-' ? -v : v;
		o->f = fx_clamp(FXI(o->i));
		l->at = q;
		if (!l->refs || *p == '-' || *p == '+')
			return;
		/* "12 0 R" is somewhere else. */
		while (q < l->end && white(*q))
			q++;
		if (!whole(&q, l->end, &g))
			return;
		while (q < l->end && white(*q))
			q++;
		if (q < l->end && *q == 'R' &&
		    (q + 1 >= l->end || ends_word(q[1]))) {
			o->type = O_REF;
			o->num = (u32)v;
			o->gen = (u16)g;
			l->at = q + 1;
		}
		return;
	}
	v = 0;
	while (p + v < l->end && p[v] == '-')	/* some write "--5" */
		v++;
	if (v > 1)
		p += v - 1;
	v = fx_parse(p, l->end, &o->f);
	o->real = 1;
	o->i = (s32)(o->f >> FX_BITS);
	p += v ? v : 1;
	while (p < l->end && !ends_word(*p))	/* and "1.2.3" */
		p++;
	l->at = p;
}

static void unscramble(struct lex *l, u8 *s, u32 *n)
{
	struct pdf *p = l->p;
	u8 k[48], h[16];
	int len = p->keyn;

	if (p->locked < 5) {
		memcpy(k, p->key, (u32)len);
		k[len++] = (u8)l->num;
		k[len++] = (u8)(l->num >> 8);
		k[len++] = (u8)(l->num >> 16);
		k[len++] = (u8)l->gen;
		k[len++] = (u8)(l->gen >> 8);
		if (p->aes) {
			memcpy(k + len, "sAlT", 4);
			len += 4;
		}
		md5_of(k, (u32)len, h);
		len = p->keyn + 5 > 16 ? 16 : p->keyn + 5;
	} else {
		memcpy(k, p->key, 32);
		len = 32;
	}
	if (p->aes)
		*n = aes_cbc_open(p->locked < 5 ? h : k, len, s, *n);
	else
		rc4(h, len, s, *n);
}

static void lex_str(struct lex *l, struct ob *o)
{
	const u8 *p = l->at + 1, *q;
	int deep = 1;
	u8 *s;
	u32 n = 0;

	for (q = p; q < l->end; q++) {		/* no longer than this */
		if (*q == '\\')
			q++;
		else if (*q == '(')
			deep++;
		else if (*q == ')' && !--deep)
			break;
	}
	if (q > l->end)
		q = l->end;
	o->type = O_STR;
	s = ar_get(l->mem, (u32)(q - p) + 1);
	l->at = q < l->end ? q + 1 : l->end;
	if (!s) {
		o->type = O_NULL;
		return;
	}
	while (p < q) {
		int c = *p++, v, k;

		if (c == '\r') {
			c = '\n';
			if (p < q && *p == '\n')
				p++;
		} else if (c == '\\' && p < q) {
			c = *p++;
			switch (c) {
			case 'n': c = '\n'; break;
			case 'r': c = '\r'; break;
			case 't': c = '\t'; break;
			case 'b': c = '\b'; break;
			case 'f': c = '\f'; break;
			case '\r':
				if (p < q && *p == '\n')
					p++;
				continue;
			case '\n':
				continue;
			default:
				if (c < '0' || c > '7')
					break;
				v = c - '0';
				for (k = 0; k < 2 && p < q && *p >= '0' &&
				     *p <= '7'; k++)
					v = v * 8 + (*p++ - '0');
				c = v & 255;
			}
		}
		s[n++] = (u8)c;
	}
	if (l->p && l->p->locked && l->num)
		unscramble(l, s, &n);
	s[n] = 0;
	o->s = s;
	o->n = n;
}

static void lex_hex(struct lex *l, struct ob *o)
{
	const u8 *p = l->at + 1, *q = p;
	int hi = -1;
	u32 n = 0;
	u8 *s;

	while (q < l->end && *q != '>')
		q++;
	s = ar_get(l->mem, (u32)(q - p) / 2 + 2);
	l->at = q < l->end ? q + 1 : q;
	if (!s)
		return;
	for (; p < q; p++) {
		int v = hex1(*p);

		if (v < 0)
			continue;
		if (hi < 0) {
			hi = v;
		} else {
			s[n++] = (u8)(hi << 4 | v);
			hi = -1;
		}
	}
	if (hi >= 0)
		s[n++] = (u8)(hi << 4);
	if (l->p && l->p->locked && l->num)
		unscramble(l, s, &n);
	s[n] = 0;
	o->type = O_STR;
	o->s = s;
	o->n = n;
}

static void lex_name(struct lex *l, struct ob *o)
{
	const u8 *p = l->at + 1, *q = p;
	u8 *s;
	u32 n = 0;

	while (q < l->end && !ends_word(*q))
		q++;
	l->at = q;
	s = ar_get(l->mem, (u32)(q - p) + 1);
	if (!s)
		return;
	while (p < q) {
		if (*p == '#' && q - p > 2 && hex1(p[1]) >= 0 &&
		    hex1(p[2]) >= 0) {
			s[n++] = (u8)(hex1(p[1]) << 4 | hex1(p[2]));
			p += 3;
		} else {
			s[n++] = *p++;
		}
	}
	o->type = O_NAME;
	o->s = s;
	o->n = n;
}

static int push(struct pdf *p, const struct ob *o)
{
	if (p->nstack == p->cap) {
		u32 cap = p->cap ? p->cap * 2 : 256;
		struct ob *q;

		if (cap > 1u << 19)
			return 0;
		q = kmalloc(cap * sizeof(*q));
		if (!q)
			return 0;
		if (p->stack)
			memcpy(q, p->stack, p->nstack * sizeof(*q));
		kfree(p->stack);
		p->stack = q;
		p->cap = cap;
	}
	p->stack[p->nstack++] = *o;
	return 1;
}

int lex_ob(struct lex *l, struct ob *o)
{
	const u8 *p;
	int c;

	memset(o, 0, sizeof(*o));
	skip_white(l);
	if (l->at >= l->end)
		return 0;
	p = l->at;
	c = *p;
	if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.') {
		lex_num(l, o);
		return 1;
	}
	if (c == '(') {
		lex_str(l, o);
		return 1;
	}
	if (c == '/') {
		lex_name(l, o);
		return 1;
	}
	if (c == '<' && (p + 1 >= l->end || p[1] != '<')) {
		lex_hex(l, o);
		return 1;
	}
	if (c == '[' || c == '<') {
		u32 from = l->p->nstack, n;
		struct ob v;

		l->at += c == '[' ? 1 : 2;
		if (++l->depth > 60) {
			l->depth--;
			return 0;
		}
		while (lex_ob(l, &v)) {
			if (v.type == O_END) {
				if (v.i == (c == '[' ? ']' : '>'))
					break;
				continue;
			}
			if (v.type == O_OP) {
				/* The end is missing, and this is past it. */
				if (v.n >= 6 && !memcmp(v.s, "endobj", 6)) {
					l->at = v.s;
					break;
				}
				if (v.n != 4 || memcmp(v.s, "null", 4))
					continue;
				v = ob_nil;
			}
			if (!push(l->p, &v))
				break;
		}
		l->depth--;
		n = l->p->nstack - from;
		o->type = c == '[' ? O_ARR : O_DICT;
		if (c == '<')
			n &= ~1u;
		if (n) {
			o->a = ar_get(l->mem, n * sizeof(*o));
			if (o->a)
				memcpy(o->a, l->p->stack + from,
				       n * sizeof(*o));
			else
				n = 0;
		}
		o->n = c == '<' ? n / 2 : n;
		l->p->nstack = from;
		return 1;
	}
	if (c == ']' || c == ')' || c == '{' || c == '}' || c == '>') {
		l->at += c == '>' && p + 1 < l->end && p[1] == '>' ? 2 : 1;
		o->type = O_END;
		o->i = c;
		return 1;
	}
	while (l->at < l->end && !ends_word(*l->at))
		l->at++;
	o->type = O_OP;
	o->s = p;
	o->n = (u32)(l->at - p);
	if (o->n == 4 && !memcmp(p, "true", 4)) {
		o->type = O_BOOL;
		o->i = 1;
	} else if (o->n == 5 && !memcmp(p, "false", 5)) {
		o->type = O_BOOL;
		o->i = 0;
	}
	return 1;
}

/* ------------------------------------------------------------------ *
 * Asking
 * ------------------------------------------------------------------ */
const struct ob *ob_real(struct pdf *p, const struct ob *o)
{
	int i;

	for (i = 0; o->type == O_REF && i < 20; i++)
		o = ob_load(p, o->num);
	return o->type == O_REF ? &ob_nil : o;
}

int ob_is(const struct ob *o, const char *name)
{
	return (o->type == O_NAME || o->type == O_OP) &&
	       o->n == strlen(name) && !memcmp(o->s, name, o->n);
}

const struct ob *ob_raw(const struct ob *d, const char *key)
{
	u32 i;

	if (ob_dict(d))
		for (i = 0; i < d->n; i++)
			if (ob_is(&d->a[i * 2], key))
				return &d->a[i * 2 + 1];
	return &ob_nil;
}

const struct ob *ob_get(struct pdf *p, const struct ob *d, const char *key)
{
	return ob_real(p, ob_raw(d, key));
}

const struct ob *ob_get2(struct pdf *p, const struct ob *d, const char *key,
			 const char *shorter)
{
	const struct ob *o = ob_get(p, d, key);

	return o->type == O_NULL ? ob_get(p, d, shorter) : o;
}

const struct ob *ob_at(struct pdf *p, const struct ob *a, u32 i)
{
	return a->type == O_ARR && i < a->n ? ob_real(p, &a->a[i]) : &ob_nil;
}

int ob_int(const struct ob *o, int other)
{
	return o->type == O_NUM ? o->i : other;
}

fx ob_fx(const struct ob *o, fx other)
{
	return o->type == O_NUM ? o->f : other;
}

int ob_nums(struct pdf *p, const struct ob *a, fx *v, int max)
{
	int i;

	if (a->type != O_ARR)
		return 0;
	for (i = 0; i < max && (u32)i < a->n; i++)
		v[i] = ob_fx(ob_at(p, a, (u32)i), 0);
	return i;
}

/* ------------------------------------------------------------------ *
 * Streams
 * ------------------------------------------------------------------ */
void blob_free(struct blob *b)
{
	gr_free(&b->g);
	b->p = NULL;
	b->n = 0;
}

static void unpredict(struct pdf *p, const struct ob *parm, struct grow *g)
{
	int how = ob_int(ob_get(p, parm, "Predictor"), 1);
	int colors = ob_int(ob_get(p, parm, "Colors"), 1);
	int bits = ob_int(ob_get(p, parm, "BitsPerComponent"), 8);
	int cols = ob_int(ob_get(p, parm, "Columns"), 1);
	u32 bpp, row, i, y, n = 0;

	if (how < 2 || colors < 1 || colors > 32 || bits < 1 || bits > 16 ||
	    cols < 1 || cols > 1 << 20)
		return;
	bpp = (u32)(colors * bits + 7) / 8;
	row = ((u32)cols * (u32)(colors * bits) + 7) / 8;
	if (how == 2) {
		if (bits != 8)
			return;
		for (y = 0; y + row <= g->n; y += row)
			for (i = bpp; i < row; i++)
				g->p[y + i] = (u8)(g->p[y + i] +
						   g->p[y + i - bpp]);
		return;
	}
	for (y = 0; y < g->n; y += row + 1) {
		int f = g->p[y];
		u8 *d = g->p + n, *up = n >= row ? d - row : NULL;
		u32 k = g->n - y - 1 < row ? g->n - y - 1 : row;

		memmove(d, g->p + y + 1, k);
		for (i = 0; i < k; i++) {
			int a = i >= bpp ? d[i - bpp] : 0, b = up ? up[i] : 0;
			int c = up && i >= bpp ? up[i - bpp] : 0, v = 0;

			switch (f) {
			case 1: v = a; break;
			case 2: v = b; break;
			case 3: v = (a + b) / 2; break;
			case 4: {
				int pa = b - c, pb = a - c, pc = pa + pb;

				pa = pa < 0 ? -pa : pa;
				pb = pb < 0 ? -pb : pb;
				pc = pc < 0 ? -pc : pc;
				v = pa <= pb && pa <= pc ? a : pb <= pc ? b :
				    c;
			}
			}
			d[i] = (u8)(d[i] + v);
		}
		n += k;
	}
	g->n = n;
}

static u32 out_max(void)		/* for one stream, unpacked */
{
	u32 kb = mem_free_kb() / 3;

	return kb > 65536 ? 65536u << 10 : kb < 512 ? 512u << 10 : kb << 10;
}

static int filters(struct pdf *p, const struct ob *dict, const u8 *d, u32 n,
		   struct blob *b, int *last, const struct ob **parms)
{
	const struct ob *f = ob_get2(p, dict, "Filter", "F");
	const struct ob *dp = ob_get2(p, dict, "DecodeParms", "DP");
	u32 i, count = f->type == O_ARR ? f->n : f->type == O_NAME;

	if (last)
		*last = F_NONE;
	b->p = d;
	b->n = n;
	for (i = 0; i < count && i < 8; i++) {
		const struct ob *k = f->type == O_ARR ? ob_at(p, f, i) : f;
		const struct ob *q = dp->type == O_ARR ? ob_at(p, dp, i) : dp;
		struct grow g;
		int pic = 0;

		gr_init(&g, out_max());
		if (ob_is(k, "FlateDecode") || ob_is(k, "Fl")) {
			un_flate(b->p, b->n, &g);
			unpredict(p, q, &g);
		} else if (ob_is(k, "LZWDecode") || ob_is(k, "LZW")) {
			un_lzw(b->p, b->n, &g,
			       ob_int(ob_get(p, q, "EarlyChange"), 1) != 0);
			unpredict(p, q, &g);
		} else if (ob_is(k, "ASCII85Decode") || ob_is(k, "A85")) {
			const u8 *s = b->p;
			u32 m = b->n;

			if (m > 2 && s[0] == '<' && s[1] == '~') {
				s += 2;
				m -= 2;
			}
			un_ascii85(s, m, &g);
		} else if (ob_is(k, "ASCIIHexDecode") || ob_is(k, "AHx")) {
			un_hex(b->p, b->n, &g);
		} else if (ob_is(k, "RunLengthDecode") || ob_is(k, "RL")) {
			un_runs(b->p, b->n, &g);
		} else if (ob_is(k, "DCTDecode") || ob_is(k, "DCT")) {
			pic = F_DCT;
		} else if (ob_is(k, "CCITTFaxDecode") || ob_is(k, "CCF")) {
			pic = F_FAX;
		} else if (ob_is(k, "JBIG2Decode")) {
			pic = F_JBIG2;
		} else if (ob_is(k, "JPXDecode")) {
			pic = F_JPX;
		} else {
			continue;	/* Crypt, or nothing anybody knows */
		}
		if (pic) {
			if (!last) {
				blob_free(b);
				return 0;
			}
			*last = pic;
			*parms = q;
			return 1;
		}
		blob_free(b);
		b->g = g;
		b->p = g.p;
		b->n = g.n;
		if (!g.p)
			return 0;
	}
	return 1;
}

/* All of it, even when the page is not wanted any more: some of what comes
 * out is kept for the next one, and half of it would be kept as well. */
int blob_unpack(struct pdf *p, const struct ob *dict, const u8 *d, u32 n,
		struct blob *b, int *last, const struct ob **parms)
{
	int ok;

	work_whole++;
	ok = filters(p, dict, d, n, b, last, parms);
	work_whole--;
	return ok;
}

int blob_open(struct pdf *p, const struct ob *s, struct blob *b, int *last,
	      const struct ob **parms)
{
	struct blob raw;
	int ok, clear;

	memset(b, 0, sizeof(*b));
	if (s->type != O_STREAM || s->off > p->n || s->len > p->n - s->off)
		return 0;
	clear = !p->locked || ob_is(ob_get(p, s, "Type"), "XRef") ||
		(p->plain_meta && ob_is(ob_get(p, s, "Type"), "Metadata"));
	if (clear)
		return blob_unpack(p, s, p->d + s->off, s->len, b, last,
				   parms);
	memset(&raw, 0, sizeof(raw));
	gr_init(&raw.g, s->len + 1);
	if (!gr_put(&raw.g, p->d + s->off, s->len))
		return 0;
	{
		struct lex l;

		memset(&l, 0, sizeof(l));
		l.p = p;
		l.num = (int)s->num;
		l.gen = s->gen;
		unscramble(&l, raw.g.p, &raw.g.n);
	}
	ok = blob_unpack(p, s, raw.g.p, raw.g.n, b, last, parms);
	if (ok && !b->g.p) {		/* it still points at this */
		b->g = raw.g;
		return 1;
	}
	gr_free(&raw.g);
	return ok;
}

/* ------------------------------------------------------------------ *
 * Objects
 * ------------------------------------------------------------------ */
static const u8 *look(const u8 *p, const u8 *end, const char *what)
{
	u32 n = (u32)strlen(what);

	for (; end - p >= (int)n; p++)
		if (*p == (u8)what[0] && !memcmp(p, what, n))
			return p;
	return NULL;
}

/* An object at `off`: "12 0 obj ...". Its number, or -1. */
static int read_ob(struct pdf *p, u32 off, struct ob *o)
{
	struct lex l;
	struct ob a, b, c;
	const u8 *q;
	int len;

	memset(&l, 0, sizeof(l));
	l.p = p;
	l.mem = &p->mem;
	if (off >= p->n)
		return -1;
	l.at = p->d + off;
	l.end = p->d + p->n;
	if (!lex_ob(&l, &a) || a.type != O_NUM || !lex_ob(&l, &b) ||
	    b.type != O_NUM || !lex_ob(&l, &c) || c.type != O_OP || c.n < 3 ||
	    memcmp(c.s, "obj", 3))
		return -1;
	l.at = c.s + 3;			/* sometimes stuck to what follows */
	l.num = a.i;
	l.gen = b.i;
	l.refs = 1;
	if (!lex_ob(&l, o))
		return -1;
	if (o->type == O_OP || o->type == O_END) {
		*o = ob_nil;
		return a.i;
	}
	if (o->type != O_DICT)
		return a.i;
	skip_white(&l);
	if (l.end - l.at < 8 || memcmp(l.at, "stream", 6))
		return a.i;
	q = l.at + 6;
	if (*q == ' ')
		q++;
	if (*q == '\r')
		q++;
	if (q < l.end && *q == '\n')
		q++;
	o->type = O_STREAM;
	o->off = (u32)(q - p->d);
	o->num = (u32)a.i;
	o->gen = (u16)b.i;
	len = ob_int(ob_get(p, o, "Length"), -1);
	if (len >= 0 && len <= l.end - q) {
		const u8 *e = q + len, *to = l.end - e > 32 ? e + 32 : l.end;

		if (look(e, to, "endstream") || look(e, to, "endobj")) {
			o->len = (u32)len;
			return a.i;
		}
	}
	{				/* it lied */
		const u8 *e = look(q, l.end, "endstream");

		if (!e)
			e = look(q, l.end, "endobj");
		if (!e)
			e = l.end;
		if (e > q && e[-1] == '\n')
			e--;
		if (e > q && e[-1] == '\r')
			e--;
		o->len = (u32)(e - q);
	}
	return a.i;
}

static void rebuild(struct pdf *p);

/* Number `ix` in a stream that holds many. */
static int packed_ob(struct pdf *p, u32 pack, u32 num, struct ob *o)
{
	const struct ob *s;
	struct lex l;
	struct ob a, b;
	int i, at = 0;
	u32 k;

	for (i = 0; i < 6; i++) {
		if (p->packs[i].num == pack && p->packs[i].b.p)
			break;
		if (p->packs[i].used < p->packs[at].used)
			at = i;
	}
	if (i == 6) {
		struct blob t;

		s = ob_load(p, pack);
		if (!blob_open(p, s, &t, NULL, NULL))
			return 0;
		i = at;
		blob_free(&p->packs[i].b);
		p->packs[i].b = t;
		p->packs[i].num = pack;
		p->packs[i].n = (u32)ob_int(ob_get(p, s, "N"), 0);
		p->packs[i].first = (u32)ob_int(ob_get(p, s, "First"), 0);
	}
	p->packs[i].used = ++p->clock;
	memset(&l, 0, sizeof(l));
	l.p = p;
	l.mem = &p->mem;
	l.at = p->packs[i].b.p;
	l.end = l.at + p->packs[i].b.n;
	for (k = 0; k < p->packs[i].n; k++) {
		if (!lex_ob(&l, &a) || !lex_ob(&l, &b) || a.type != O_NUM ||
		    b.type != O_NUM)
			return 0;
		if ((u32)a.i == num) {
			u32 off = p->packs[i].first + (u32)b.i;

			if (off >= p->packs[i].b.n)
				return 0;
			l.at = p->packs[i].b.p + off;
			l.refs = 1;
			return lex_ob(&l, o) && o->type != O_OP &&
			       o->type != O_END;
		}
	}
	return 0;
}

struct ob *ob_load(struct pdf *p, u32 num)
{
	struct xent *x;
	struct ob o, *keep;
	int ok;

	if (num >= p->nx)
		return (struct ob *)&ob_nil;
	x = &p->x[num];
	if (x->o)
		return x->o;
	if (!x->kind || x->busy)
		return (struct ob *)&ob_nil;
	x->busy = 1;
	memset(&o, 0, sizeof(o));
	if (x->kind == 1) {
		ok = read_ob(p, x->a, &o) == (int)num;
		if (!ok && !p->rebuilt) {
			rebuild(p);
			if (num >= p->nx)
				return (struct ob *)&ob_nil;
			x = &p->x[num];
			if (x->o)
				return x->o;
			memset(&o, 0, sizeof(o));
			ok = x->kind == 1 ? read_ob(p, x->a, &o) == (int)num :
			     x->kind == 2 && packed_ob(p, x->a, num, &o);
		}
	} else {
		ok = packed_ob(p, x->a, num, &o);
	}
	x = &p->x[num];
	x->busy = 0;
	if (!ok)
		return (struct ob *)&ob_nil;
	keep = ar_get(&p->mem, sizeof(*keep));
	if (!keep)
		return (struct ob *)&ob_nil;
	*keep = o;
	x->o = keep;
	return keep;
}

/* ------------------------------------------------------------------ *
 * The table
 * ------------------------------------------------------------------ */
static int xroom(struct pdf *p, u32 n)
{
	struct xent *x;
	u32 cap;

	if (n <= p->nx)
		return 1;
	if (n > 1u << 21)
		return 0;
	/* Not many more than there is file for. */
	if (n > p->n / 4 + 4096)
		return 0;
	cap = n + n / 2 + 64;
	x = big_alloc(cap * (u32)sizeof(*x));
	if (!x)
		return 0;
	memset(x, 0, cap * (u32)sizeof(*x));
	if (p->x) {
		memcpy(x, p->x, p->nx * sizeof(*x));
		big_free(p->x, p->nx * (u32)sizeof(*x));
	}
	p->x = x;
	p->nx = cap;
	return 1;
}

static void xput(struct pdf *p, u32 num, int kind, u32 a, u32 b)
{
	if (!xroom(p, num + 1) || p->x[num].kind || p->x[num].busy == 2)
		return;
	if (!kind) {			/* let go of, by a later version */
		p->x[num].busy = 2;
		return;
	}
	p->x[num].kind = (u8)kind;
	p->x[num].a = a;
	p->x[num].b = (u16)b;
}

static int xref_stream(struct pdf *p, u32 off, struct ob *t)
{
	struct blob b;
	fx w[3], ix[400];
	int n, i, k, wn;
	const u8 *q;

	if (read_ob(p, off, t) < 0 || t->type != O_STREAM ||
	    ob_nums(p, ob_get(p, t, "W"), w, 3) != 3 ||
	    !blob_open(p, t, &b, NULL, NULL))
		return 0;
	wn = 0;
	for (i = 0; i < 3; i++) {
		if (w[i] < 0 || w[i] > FXI(8)) {
			blob_free(&b);
			return 0;
		}
		w[i] >>= FX_BITS;
		wn += (int)w[i];
	}
	n = ob_nums(p, ob_get(p, t, "Index"), ix, 400);
	if (n < 2) {
		ix[0] = 0;
		ix[1] = FXI(ob_int(ob_get(p, t, "Size"), 0));
		n = 2;
	}
	q = b.p;
	for (i = 0; wn && i + 1 < n; i += 2) {
		u32 num = (u32)(ix[i] >> FX_BITS);

		for (k = 0; k < (int)(ix[i + 1] >> FX_BITS); k++) {
			u32 v[3] = { 1, 0, 0 };
			int j, m;

			if (b.p + b.n - q < wn)
				break;
			for (j = 0; j < 3; j++) {
				if (w[j])
					v[j] = 0;
				for (m = 0; m < (int)w[j]; m++)
					v[j] = v[j] << 8 | *q++;
			}
			if (v[0] <= 2)
				xput(p, num + (u32)k, (int)v[0], v[1], v[2]);
		}
	}
	blob_free(&b);
	return 1;
}

static int xref_table(struct pdf *p, u32 off, struct ob *t)
{
	struct lex l;
	struct ob a, b, c;

	memset(&l, 0, sizeof(l));
	l.p = p;
	l.mem = &p->mem;
	l.at = p->d + off;
	l.end = p->d + p->n;
	while (l.at < l.end && white(*l.at))
		l.at++;
	if (l.end - l.at < 5 || memcmp(l.at, "xref", 4))
		return xref_stream(p, off, t);
	l.at += 4;
	for (;;) {
		int i, first, count;

		if (!lex_ob(&l, &a))
			return 0;
		if (a.type == O_OP)
			break;
		if (a.type != O_NUM || !lex_ob(&l, &b) || b.type != O_NUM)
			return 0;
		first = a.i;
		count = b.i;
		for (i = 0; i < count; i++) {
			const u8 *was = l.at;

			if (!lex_ob(&l, &a))
				return 0;
			if (a.type != O_NUM) {	/* fewer than it said */
				l.at = was;
				break;
			}
			if (!lex_ob(&l, &b) || !lex_ob(&l, &c) ||
			    b.type != O_NUM || c.type != O_OP)
				return 0;
			/* One that begins at 1 and should at 0. */
			if (!i && first == 1 && c.s[0] == 'f' &&
			    b.i == 65535)
				first = 0;
			if (first >= 0)
				xput(p, (u32)(first + i), c.s[0] == 'n' && a.i,
				     (u32)a.i, (u32)b.i);
		}
	}
	if (a.n < 7 || memcmp(a.s, "trailer", 7))
		return 0;
	l.at = a.s + 7;
	l.refs = 1;
	return lex_ob(&l, t) && t->type == O_DICT;
}

static int load_table(struct pdf *p)
{
	const u8 *q = NULL, *s, *from;
	struct ob t;
	int off, i, extra;

	from = p->d + (p->n > 2048 ? p->n - 2048 : 0);
	for (s = from; (s = look(s, p->d + p->n, "startxref")) != NULL; s++)
		q = s;
	if (!q)
		return 0;
	for (q += 9; q < p->d + p->n && white(*q); q++)
		;
	if (!whole(&q, p->d + p->n, &off))
		return 0;
	for (i = 0; i < 1000 && off > 0 && (u32)off < p->n; i++) {
		memset(&t, 0, sizeof(t));
		if (!xref_table(p, (u32)off, &t))
			return i > 0;
		if (!i)
			p->trailer = t;
		extra = ob_int(ob_raw(&t, "XRefStm"), 0);
		if (extra > 0 && (u32)extra < p->n) {
			struct ob u;

			memset(&u, 0, sizeof(u));
			xref_stream(p, (u32)extra, &u);
		}
		if (off == ob_int(ob_raw(&t, "Prev"), 0))
			break;
		off = ob_int(ob_raw(&t, "Prev"), 0);
	}
	return i > 0;
}

/* From one end to the other, looking for "12 0 obj". */
static void rebuild(struct pdf *p)
{
	const u8 *s = p->d, *end = p->d + p->n, *q;
	struct lex l;
	struct ob t;
	u32 i, had = p->nx;

	p->rebuilt = 1;
	for (i = 0; i < p->nx; i++)
		if (!p->x[i].o && p->x[i].busy != 1)
			memset(&p->x[i], 0, sizeof(p->x[i]));
	for (; (q = look(s, end, "obj")) != NULL; s = q + 3) {
		const u8 *g = q, *e;
		int num, gen;

		if (q > p->d + 2 && q[-1] == 'd')	/* endobj */
			continue;
		while (g > p->d && white(g[-1]))
			g--;
		e = g;
		while (g > p->d && g[-1] >= '0' && g[-1] <= '9')
			g--;
		if (g == e || !whole(&g, end, &gen))
			continue;
		g = e;
		while (g > p->d && g[-1] >= '0' && g[-1] <= '9')
			g--;
		if (g == p->d || !white(g[-1]))
			continue;
		while (g > p->d && white(g[-1]))
			g--;
		e = g;
		while (g > p->d && g[-1] >= '0' && g[-1] <= '9')
			g--;
		if (g == e)
			continue;
		e = g;
		if (!whole(&g, end, &num) || num > 1 << 21 ||
		    !xroom(p, (u32)num + 1))
			continue;
		if (p->x[num].o && (u32)num < had)
			continue;
		p->x[num].kind = 1;	/* the last one counts */
		p->x[num].a = (u32)(e - p->d);
		p->x[num].b = (u16)gen;
		p->x[num].busy = 0;
	}
	/* The ones that are packed inside others. */
	for (i = 1; i < p->nx; i++) {
		const struct ob *o;
		const u8 *a, *z;
		struct blob b;
		u32 k, n;

		if (p->x[i].kind != 1 || p->x[i].a >= p->n)
			continue;
		a = p->d + p->x[i].a;
		z = end - a > 400 ? a + 400 : end;
		if (!look(a, z, "ObjStm")) {
			if (look(a, z, "/XRef") && look(a, z, "/Root")) {
				memset(&t, 0, sizeof(t));
				if (read_ob(p, p->x[i].a, &t) >= 0 &&
				    ob_raw(&t, "Root")->type == O_REF)
					p->trailer = t;
			}
			continue;
		}
		o = ob_load(p, i);
		if (!ob_is(ob_get(p, o, "Type"), "ObjStm") || p->locked ||
		    !blob_open(p, o, &b, NULL, NULL))
			continue;
		n = (u32)ob_int(ob_get(p, o, "N"), 0);
		memset(&l, 0, sizeof(l));
		l.p = p;
		l.mem = &p->mem;
		l.at = b.p;
		l.end = b.p + b.n;
		for (k = 0; k < n; k++) {
			struct ob v, w;

			if (!lex_ob(&l, &v) || !lex_ob(&l, &w) ||
			    v.type != O_NUM || w.type != O_NUM || v.i < 0 ||
			    !xroom(p, (u32)v.i + 1))
				break;
			if (!p->x[v.i].kind && !p->x[v.i].o) {
				p->x[v.i].kind = 2;
				p->x[v.i].a = i;
				p->x[v.i].b = (u16)k;
			}
		}
		blob_free(&b);
	}
	for (s = p->d; (q = look(s, end, "trailer")) != NULL; s = q + 7) {
		memset(&l, 0, sizeof(l));
		l.p = p;
		l.mem = &p->mem;
		l.at = q + 7;
		l.end = end;
		l.refs = 1;
		if (lex_ob(&l, &t) && t.type == O_DICT &&
		    (ob_raw(&t, "Root")->type == O_REF ||
		     p->trailer.type != O_DICT))
			p->trailer = t;
	}
	if (ob_get(p, &p->trailer, "Root")->type == O_DICT)
		return;
	for (i = 1; i < p->nx; i++)
		if (p->x[i].kind &&
		    ob_is(ob_get(p, ob_load(p, i), "Type"), "Catalog"))
			p->root = *ob_load(p, i);
}

/* ------------------------------------------------------------------ *
 * Protection, for when the password is no password
 * ------------------------------------------------------------------ */
static const u8 padding[32] = {
	0x28, 0xbf, 0x4e, 0x5e, 0x4e, 0x75, 0x8a, 0x41, 0x64, 0x00, 0x4e,
	0x56, 0xff, 0xfa, 0x01, 0x08, 0x2e, 0x2e, 0x00, 0xb6, 0xd0, 0x68,
	0x3e, 0x80, 0x2f, 0x0c, 0xa9, 0xfe, 0x64, 0x53, 0x69, 0x7a };

static int unlock(struct pdf *p, const struct ob *e)
{
	const struct ob *o = ob_get(p, e, "O"), *u = ob_get(p, e, "U"), *id;
	const struct ob *cf;
	int v = ob_int(ob_get(p, e, "V"), 0), r = ob_int(ob_get(p, e, "R"), 0);
	int len = ob_int(ob_get(p, e, "Length"), 40) / 8, i;
	u32 perm = ob_get(p, e, "P")->num;
	u8 buf[128], h[32], t[32];

	if (!ob_is(ob_get(p, e, "Filter"), "Standard") ||
	    o->type != O_STR || u->type != O_STR || o->n < 32 || u->n < 32)
		return 0;
	if (len < 5 || len > 32)
		len = 5;
	if (v >= 4) {
		cf = ob_get(p, ob_get(p, e, "CF"), "StdCF");
		p->aes = !ob_is(ob_get(p, cf, "CFM"), "V2");
		if (ob_is(ob_get(p, e, "StmF"), "Identity"))
			return 1;
		len = 16;
	} else if (v == 1) {
		len = 5;
	}
	p->plain_meta = ob_get(p, e, "EncryptMetadata")->type == O_BOOL &&
			!ob_get(p, e, "EncryptMetadata")->i;
	if (v >= 5) {
		const struct ob *ue = ob_get(p, e, "UE");

		if (u->n < 48 || ue->type != O_STR || ue->n < 32)
			return 0;
		if (r >= 6)
			pdf_hash6(u->s + 32, h);
		else
			sha_of(32, u->s + 32, 8, h);
		if (memcmp(h, u->s, 32))
			return 0;
		if (r >= 6)
			pdf_hash6(u->s + 40, h);
		else
			sha_of(32, u->s + 40, 8, h);
		memset(t, 0, 16);
		memcpy(p->key, ue->s, 32);
		aes_cbc(h, 32, t, p->key, 32, 1);
		p->keyn = 32;
		p->locked = 5;
		return 1;
	}
	memcpy(buf, padding, 32);
	memcpy(buf + 32, o->s, 32);
	for (i = 0; i < 4; i++)
		buf[64 + i] = (u8)(perm >> (i * 8));
	id = ob_at(p, ob_get(p, &p->trailer, "ID"), 0);
	i = id->type == O_STR ? (id->n > 32 ? 32 : (int)id->n) : 0;
	if (i)
		memcpy(buf + 68, id->s, (u32)i);
	i += 68;
	if (r >= 4 && p->plain_meta) {
		memset(buf + i, 255, 4);
		i += 4;
	}
	md5_of(buf, (u32)i, h);
	if (len > 16)
		len = 16;
	for (i = 0; r >= 3 && i < 50; i++)
		md5_of(h, (u32)len, h);
	memcpy(p->key, h, (u32)len);
	p->keyn = len;
	/* Is it right? */
	if (r == 2) {
		memcpy(t, padding, 32);
		rc4(h, len, t, 32);
		if (memcmp(t, u->s, 32))
			return 0;
	} else {
		memcpy(buf, padding, 32);
		if (id->type == O_STR && id->n <= 64)
			memcpy(buf + 32, id->s, id->n);
		md5_of(buf, 32 + (id->type == O_STR && id->n <= 64 ?
				  id->n : 0), t);
		for (i = 0; i < 20; i++) {
			u8 k[16];
			int j;

			for (j = 0; j < len; j++)
				k[j] = h[j] ^ (u8)i;
			rc4(k, len, t, 16);
		}
		if (memcmp(t, u->s, 16))
			return 0;
	}
	p->locked = v;
	return 1;
}

/* ------------------------------------------------------------------ *
 * Pages
 * ------------------------------------------------------------------ */
#define PAGES_MAX 20000

static void walk(struct pdf *p, const struct ob *ref, int depth, u32 *budget)
{
	const struct ob *o = ob_real(p, ref), *kids;
	u32 i;

	if (!ob_dict(o) || depth > 40 || !*budget)
		return;
	--*budget;
	kids = ob_get(p, o, "Kids");
	if (kids->type == O_ARR && !ob_is(ob_get(p, o, "Type"), "Page")) {
		for (i = 0; i < kids->n; i++)
			walk(p, &kids->a[i], depth + 1, budget);
		return;
	}
	if (ref->type == O_REF && p->npages < PAGES_MAX)
		p->page[p->npages++] = ref->num;
}

const struct ob *page_attr(struct pdf *p, const struct ob *page,
			   const char *key)
{
	int i;

	for (i = 0; i < 40 && ob_dict(page); i++) {
		const struct ob *o = ob_get(p, page, key);

		if (o->type != O_NULL)
			return o;
		page = ob_get(p, page, "Parent");
	}
	return &ob_nil;
}

static void find_hidden(struct pdf *p)
{
	const struct ob *d = ob_get(p, ob_get(p, &p->root, "OCProperties"),
				    "D"), *a = ob_get(p, d, "OFF");
	u32 i;

	if (ob_is(ob_get(p, d, "BaseState"), "OFF")) {
		a = ob_get(p, ob_get(p, &p->root, "OCProperties"), "OCGs");
		d = ob_get(p, d, "ON");
	} else {
		d = &ob_nil;
	}
	if (a->type != O_ARR || !a->n)
		return;
	p->off = kcalloc(p->nx, 1);
	for (i = 0; p->off && i < a->n; i++)
		if (a->a[i].type == O_REF && a->a[i].num < p->nx)
			p->off[a->a[i].num] = 1;
	for (i = 0; p->off && d->type == O_ARR && i < d->n; i++)
		if (d->a[i].type == O_REF && d->a[i].num < p->nx)
			p->off[d->a[i].num] = 0;
}

static void find_pages(struct pdf *p)
{
	const struct ob *r = ob_get(p, &p->trailer, "Root");
	u32 budget = PAGES_MAX * 2;

	if (r->type == O_DICT)
		p->root = *r;
	p->npages = 0;
	walk(p, ob_raw(&p->root, "Pages"), 0, &budget);
}

int is_pdf(const u8 *d, u32 n)
{
	return n > 60 && look(d, d + (n > 1024 ? 1024 : n), "%PDF-") != NULL;
}

struct pdf *pdf_open(const u8 *d, u32 n, int *why)
{
	const u8 *s = n > 60 ? look(d, d + (n > 1024 ? 1024 : n), "%PDF-") :
		      NULL;
	const struct ob *e;
	struct pdf *p;
	u32 i;

	*why = PDF_NOT;
	if (!s)
		return NULL;
	*why = PDF_NOROOM;
	p = kcalloc(1, sizeof(*p));
	if (!p)
		return NULL;
	p->d = s;
	p->n = n - (u32)(s - d);
	p->mem.max = 24u << 20;
	p->page = big_alloc(PAGES_MAX * 4);
	if (!p->page)
		goto no;
	if (!load_table(p) || !ob_dict(&p->trailer))
		rebuild(p);
	e = ob_get(p, &p->trailer, "Encrypt");
	if (ob_dict(e)) {
		*why = PDF_LOCKED;
		if (!unlock(p, e))
			goto no;
		/* Read before the key was known. */
		for (i = 0; i < p->nx; i++)
			if (p->x[i].o != e)
				p->x[i].o = NULL;
	}
	find_pages(p);
	if (!p->npages && !p->rebuilt) {
		rebuild(p);
		find_pages(p);
	}
	if (!p->npages) {		/* any page at all */
		for (i = 1; i < p->nx && p->npages < PAGES_MAX; i++)
			if (p->x[i].kind && ob_is(ob_get(p, ob_load(p, i),
							 "Type"), "Page"))
				p->page[p->npages++] = i;
	}
	*why = PDF_BROKEN;
	if (!p->npages)
		goto no;
	find_hidden(p);
	*why = PDF_OK;
	return p;
no:
	pdf_close(p);
	return NULL;
}

void pdf_close(struct pdf *p)
{
	int i;

	if (!p)
		return;
	fonts_free(p);
	for (i = 0; i < 6; i++)
		blob_free(&p->packs[i].b);
	if (p->x)
		big_free(p->x, p->nx * (u32)sizeof(*p->x));
	if (p->page)
		big_free(p->page, PAGES_MAX * 4);
	kfree(p->stack);
	kfree(p->off);
	ar_free(&p->mem);
	kfree(p);
}

int pdf_full(const struct pdf *p)
{
	return (int)(p->mem.total / (p->mem.max / 100));
}

int pdf_pages(const struct pdf *p) { return p->npages; }

void pdf_title(struct pdf *p, char *out, u32 cap)
{
	const struct ob *t = ob_get(p, ob_get(p, &p->trailer, "Info"),
				    "Title");
	u32 i = 0, n = 0;
	int wide = 0;

	out[0] = 0;
	if (t->type != O_STR)
		return;
	if (t->n >= 2 && t->s[0] == 0xfe && t->s[1] == 0xff) {
		wide = 1;
		i = 2;
	} else if (t->n >= 3 && !memcmp(t->s, "\xef\xbb\xbf", 3)) {
		i = 3;
		wide = -1;
	}
	while (i < t->n && n + 4 < cap) {
		u32 c = t->s[i++];

		if (wide > 0)
			c = c << 8 | (i < t->n ? t->s[i++] : 0);
		if (c < 32)
			c = ' ';
		if (c < 128 || wide < 0) {
			out[n++] = (char)c;
		} else if (c < 0x800) {
			out[n++] = (char)(0xc0 | c >> 6);
			out[n++] = (char)(0x80 | (c & 63));
		} else {
			out[n++] = (char)(0xe0 | c >> 12);
			out[n++] = (char)(0x80 | (c >> 6 & 63));
			out[n++] = (char)(0x80 | (c & 63));
		}
	}
	out[n] = 0;
}
