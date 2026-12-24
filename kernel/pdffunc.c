/* Orvix OS - the little functions in a PDF: from a number or a few to a
 * colour, usually. Tables, curves, several in a row, or a program. */
#include "pdfint.h"

#define OUTS 32

struct func {
	int kind, nin, nout, count;	/* count: how many run side by side */
	fx  dom[16], range[OUTS * 2];
	int nrange;
	/* 0: a table */
	const u8 *data;
	u32 ndata;
	int size[8], bits;
	fx  enc[16], dec[OUTS * 2];
	/* 2: a curve */
	fx  c0[OUTS], c1[OUTS], n;
	/* 3, and an array of functions */
	struct func **sub;
	int nsub;
	fx  *bounds;
	/* 4: a program */
	struct op { u8 what; u8 pad[3]; s32 to; fx v; } *code;
	int ncode;
};

static const char *const words[] = {
	"abs", "add", "and", "atan", "bitshift", "ceiling", "copy", "cos",
	"cvi", "cvr", "div", "dup", "eq", "exch", "exp", "false", "floor",
	"ge", "gt", "idiv", "index", "le", "ln", "log", "lt", "mod", "mul",
	"ne", "neg", "not", "or", "pop", "roll", "round", "sin", "sqrt",
	"sub", "true", "truncate", "xor" };
enum { W_ABS, W_ADD, W_AND, W_ATAN, W_SHIFT, W_CEIL, W_COPY, W_COS, W_CVI,
       W_CVR, W_DIV, W_DUP, W_EQ, W_EXCH, W_EXP, W_FALSE, W_FLOOR, W_GE, W_GT,
       W_IDIV, W_INDEX, W_LE, W_LN, W_LOG, W_LT, W_MOD, W_MUL, W_NE, W_NEG,
       W_NOT, W_OR, W_POP, W_ROLL, W_ROUND, W_SIN, W_SQRT, W_SUB, W_TRUE,
       W_TRUNC, W_XOR, W_NUM, W_JUMP, W_JFALSE };

#define NWORDS ((int)(sizeof(words) / sizeof(words[0])))
#define CODE_MAX 2000

static int compile(struct lex *l, struct func *f, int depth)
{
	struct ob o;
	int from1 = -1, from2 = -1, end1 = 0;

	if (depth > 20)
		return 0;
	while (lex_ob(l, &o)) {
		struct op *q = &f->code[f->ncode];
		int i;

		if (f->ncode >= CODE_MAX - 3)
			return 0;
		if (o.type == O_END && o.i == '}')
			return 1;
		if (o.type == O_END && o.i == '{') {
			/* A jump over it goes in front, to be filled in when
			 * it is known whether this is an if or an ifelse. */
			q->what = W_JUMP;
			from2 = from1;
			from1 = f->ncode++;
			q->to = f->ncode;
			if (!compile(l, f, depth + 1))
				return 0;
			if (from2 >= 0)
				end1 = from1;
			continue;
		}
		if (o.type == O_NUM) {
			q->what = W_NUM;
			q->v = o.f;
			f->ncode++;
			continue;
		}
		if (o.type == O_BOOL) {
			q->what = W_NUM;
			q->v = o.i ? FX1 : 0;
			f->ncode++;
			continue;
		}
		if (o.type != O_OP)
			return 0;
		if (ob_is(&o, "if")) {
			if (from1 < 0)
				return 0;
			f->code[from1].what = W_JFALSE;
			f->code[from1].to = f->ncode;
			from1 = from2 = -1;
			continue;
		}
		if (ob_is(&o, "ifelse")) {
			if (from2 < 0)
				return 0;
			/* False goes past the second's own jump, and that
			 * jump is where the first one comes out. */
			f->code[from2].what = W_JFALSE;
			f->code[from2].to = end1 + 1;
			f->code[from1].to = f->ncode;
			from1 = from2 = -1;
			continue;
		}
		for (i = 0; i < NWORDS; i++)
			if (ob_is(&o, words[i]))
				break;
		if (i == NWORDS)
			return 0;
		q->what = (u8)i;
		f->ncode++;
	}
	return 0;
}

static fx whole_part(fx v) { return v & ~(FX1 - 1); }

static void run_code(const struct func *f, const fx *in, int nin, fx *out)
{
	fx s[64], a, b;
	int n = 0, i, k, pc;

	for (i = 0; i < nin && i < 16; i++)
		s[n++] = in[i];
	for (pc = 0; pc < f->ncode; pc++) {
		const struct op *q = &f->code[pc];

		if (n > 60)
			break;
		if (q->what == W_NUM) {
			s[n++] = q->v;
			continue;
		}
		if (q->what == W_TRUE || q->what == W_FALSE) {
			s[n++] = q->what == W_TRUE ? FX1 : 0;
			continue;
		}
		if (q->what == W_JUMP) {
			pc = q->to - 1;		/* only ever forwards */
			continue;
		}
		if (n < 1)
			break;
		a = s[n - 1];
		switch (q->what) {
		case W_JFALSE:
			n--;
			if (!a)
				pc = q->to - 1;
			continue;
		case W_ABS: s[n - 1] = a < 0 ? -a : a; continue;
		case W_CEIL: s[n - 1] = -whole_part(-a); continue;
		case W_FLOOR: s[n - 1] = whole_part(a); continue;
		case W_ROUND: s[n - 1] = whole_part(a + FX1 / 2); continue;
		case W_CVI: case W_TRUNC:
			s[n - 1] = a < 0 ? -whole_part(-a) : whole_part(a);
			continue;
		case W_CVR: continue;
		case W_COS: fx_sincos(a, &b, &s[n - 1]); continue;
		case W_SIN: fx_sincos(a, &s[n - 1], &b); continue;
		case W_DUP: s[n++] = a; continue;
		case W_NEG: s[n - 1] = -a; continue;
		case W_NOT:
			s[n - 1] = a == 0 || a == FX1 ? FX1 - a :
				   FXI(~(a >> FX_BITS));
			continue;
		case W_SQRT: s[n - 1] = fx_sqrt(a); continue;
		case W_LN:
			s[n - 1] = fx_mul(fx_log2(a), 726817);
			continue;
		case W_LOG:
			s[n - 1] = fx_mul(fx_log2(a), 315653);
			continue;
		case W_POP: n--; continue;
		case W_COPY:
			k = (int)(a >> FX_BITS);
			n--;
			if (k < 0 || k > n || n + k > 60)
				goto out;
			for (i = 0; i < k; i++, n++)
				s[n] = s[n - k];
			continue;
		case W_INDEX:
			k = (int)(a >> FX_BITS);
			if (k < 0 || k > n - 2)
				goto out;
			s[n - 1] = s[n - 2 - k];
			continue;
		}
		if (n < 2)
			break;
		b = a;
		a = s[n - 2];
		if (q->what == W_ROLL) {
			int j = (int)(b >> FX_BITS);
			fx t[64];

			k = (int)(a >> FX_BITS);
			n -= 2;
			if (k < 0 || k > n)
				break;
			if (!k)
				continue;
			j = ((j % k) + k) % k;
			memcpy(t, s + n - k, (u32)k * sizeof(fx));
			for (i = 0; i < k; i++)
				s[n - k + (i + j) % k] = t[i];
			continue;
		}
		if (q->what == W_EXCH) {
			s[n - 2] = b;
			s[n - 1] = a;
			continue;
		}
		n--;
		switch (q->what) {
		case W_ADD: a = fx_clamp(a + b); break;
		case W_SUB: a = fx_clamp(a - b); break;
		case W_MUL: a = fx_mul(a, b); break;
		case W_DIV: a = fx_div(a, b); break;
		case W_IDIV:
			b >>= FX_BITS;
			a = b ? FXI((s32)(a >> FX_BITS) / (s32)b) : 0;
			break;
		case W_MOD:
			b >>= FX_BITS;
			a = b ? FXI((s32)(a >> FX_BITS) % (s32)b) : 0;
			break;
		case W_ATAN:
			a = fx_atan2(a, b);
			if (a < 0)
				a += FXI(360);
			break;
		case W_EXP: a = fx_pow(a, b); break;
		case W_AND: a &= b; break;
		case W_OR: a |= b; break;
		case W_XOR: a ^= b; break;
		case W_SHIFT:
			k = (int)(b >> FX_BITS);
			i = (int)(a >> FX_BITS);
			a = k > 31 || k < -31 ? 0 : k >= 0 ?
			    fx_clamp(FXI((s32)((u32)i << k))) : FXI(i >> -k);
			break;
		case W_EQ: a = a == b ? FX1 : 0; break;
		case W_NE: a = a != b ? FX1 : 0; break;
		case W_GT: a = a > b ? FX1 : 0; break;
		case W_GE: a = a >= b ? FX1 : 0; break;
		case W_LT: a = a < b ? FX1 : 0; break;
		case W_LE: a = a <= b ? FX1 : 0; break;
		}
		s[n - 1] = a;
	}
out:
	for (i = 0; i < f->nout; i++)
		out[i] = n - f->nout + i >= 0 ? s[n - f->nout + i] : 0;
}

static u32 sample(const struct func *f, u32 at)
{
	u32 bit = at * (u32)f->bits, v = 0;
	int i;

	if (f->bits >= 8) {
		for (i = 0; i < f->bits; i += 8)
			v = v << 8 | (bit / 8 + (u32)i / 8 < f->ndata ?
				      f->data[bit / 8 + (u32)i / 8] : 0);
		return f->bits > 16 ? v >> (f->bits - 16) : v;
	}
	v = bit / 8 < f->ndata ? f->data[bit / 8] : 0;
	return v >> (8 - f->bits - (int)(bit & 7)) & ((1u << f->bits) - 1);
}

static fx slide(fx v, fx a, fx b, fx c, fx d)
{
	return a == b ? c : c + fx_mul(fx_div(v - a, b - a), d - c);
}

static void run_table(const struct func *f, const fx *in, fx *out)
{
	fx frac[8], top = f->bits > 16 ? FXI(65535) :
			  FXI((1u << f->bits) - 1);
	u32 at[8];
	int i, k, c;

	for (i = 0; i < f->nin; i++) {
		fx x = slide(in[i], f->dom[i * 2], f->dom[i * 2 + 1],
			     f->enc[i * 2], f->enc[i * 2 + 1]);

		if (x < 0)
			x = 0;
		if (x > FXI(f->size[i] - 1))
			x = FXI(f->size[i] - 1);
		at[i] = (u32)(x >> FX_BITS);
		frac[i] = x & (FX1 - 1);
	}
	for (c = 0; c < f->nout; c++) {
		fx sum = 0;

		for (k = 0; k < 1 << f->nin; k++) {
			fx w = FX1;
			u32 ix = 0, step = 1;

			for (i = 0; i < f->nin && w; i++) {
				int up = k >> i & 1;

				w = fx_mul(w, up ? frac[i] : FX1 - frac[i]);
				ix += (at[i] + (u32)up) * step;
				step *= (u32)f->size[i];
			}
			if (w)
				sum += fx_mul(w, FXI(sample(f, ix *
					      (u32)f->nout + (u32)c)));
		}
		out[c] = slide(sum, 0, top, f->dec[c * 2], f->dec[c * 2 + 1]);
	}
}

void func_run(const struct func *f, const fx *in, int nin, fx *out, int max)
{
	fx x[16], y[OUTS];
	int i, k;

	memset(y, 0, sizeof(y));
	if (f->kind == 9) {
		for (i = 0; i < f->nsub && i < OUTS; i++)
			func_run(f->sub[i], in, nin, &y[i], 1);
		goto out;
	}
	for (i = 0; i < f->nin; i++) {
		x[i] = i < nin ? in[i] : 0;
		if (x[i] < f->dom[i * 2])
			x[i] = f->dom[i * 2];
		if (x[i] > f->dom[i * 2 + 1])
			x[i] = f->dom[i * 2 + 1];
	}
	switch (f->kind) {
	case 0:
		run_table(f, x, y);
		break;
	case 2:
		x[0] = fx_pow(x[0], f->n);
		for (i = 0; i < f->nout; i++)
			y[i] = f->c0[i] + fx_mul(x[0], f->c1[i] - f->c0[i]);
		break;
	case 3: {
		fx lo, hi;

		for (k = 0; k < f->nsub - 1 && x[0] >= f->bounds[k]; k++)
			;
		lo = k ? f->bounds[k - 1] : f->dom[0];
		hi = k < f->nsub - 1 ? f->bounds[k] : f->dom[1];
		x[0] = slide(x[0], lo, hi, f->bounds[f->nsub + k * 2],
			     f->bounds[f->nsub + k * 2 + 1]);
		func_run(f->sub[k], x, 1, y, OUTS);
		break;
	}
	case 4:
		run_code(f, x, f->nin, y);
		break;
	}
	for (i = 0; i < f->nrange && i < f->nout; i++) {
		if (y[i] < f->range[i * 2])
			y[i] = f->range[i * 2];
		if (y[i] > f->range[i * 2 + 1])
			y[i] = f->range[i * 2 + 1];
	}
out:
	for (i = 0; i < max; i++)
		out[i] = i < OUTS ? y[i] : 0;
}

int func_outs(const struct func *f) { return f->nout; }

static struct func *make(struct pdf *p, struct arena *m, const struct ob *o,
			 int depth)
{
	struct func *f;
	struct blob b;
	fx v[16];
	int i;
	u32 n;

	if (depth > 6 || (o->type != O_ARR && !ob_dict(o)))
		return NULL;
	f = ar_get(m, sizeof(*f));
	if (!f)
		return NULL;
	if (o->type == O_ARR) {
		f->kind = 9;
		f->nsub = f->nout = o->n > OUTS ? OUTS : (int)o->n;
		f->sub = ar_get(m, (u32)f->nsub * sizeof(*f->sub) + 1);
		for (i = 0; f->sub && i < f->nsub; i++)
			if (!(f->sub[i] = make(p, m, ob_at(p, o, (u32)i),
					       depth + 1)))
				return NULL;
		return f->sub && f->nsub ? f : NULL;
	}
	f->kind = ob_int(ob_get(p, o, "FunctionType"), -1);
	f->nin = ob_nums(p, ob_get(p, o, "Domain"), f->dom, 16) / 2;
	f->nrange = ob_nums(p, ob_get(p, o, "Range"), f->range, OUTS * 2) / 2;
	f->nout = f->nrange;
	if (f->nin < 1) {
		f->nin = 1;
		f->dom[1] = FX1;
	}
	switch (f->kind) {
	case 0:
		if (f->nin > 4 || !f->nout ||
		    ob_nums(p, ob_get(p, o, "Size"), v, 8) < f->nin)
			return NULL;
		f->bits = ob_int(ob_get(p, o, "BitsPerSample"), 8);
		if (f->bits != 1 && f->bits != 2 && f->bits != 4 &&
		    f->bits != 8 && f->bits != 16 && f->bits != 24 &&
		    f->bits != 32)
			return NULL;
		for (i = 0; i < f->nin; i++) {
			f->size[i] = (int)(v[i] >> FX_BITS);
			if (f->size[i] < 1 || f->size[i] > 4096)
				return NULL;
			f->enc[i * 2 + 1] = FXI(f->size[i] - 1);
		}
		ob_nums(p, ob_get(p, o, "Encode"), f->enc, f->nin * 2);
		memcpy(f->dec, f->range, sizeof(f->dec));
		ob_nums(p, ob_get(p, o, "Decode"), f->dec, f->nout * 2);
		if (!blob_open(p, o, &b, NULL, NULL))
			return NULL;
		f->data = ar_get(m, b.n + 1);
		if (f->data)
			memcpy((u8 *)f->data, b.p, b.n);
		f->ndata = f->data ? b.n : 0;
		blob_free(&b);
		return f;
	case 2:
		f->c1[0] = FX1;
		f->nout = 1;
		i = ob_nums(p, ob_get(p, o, "C0"), f->c0, OUTS);
		if (i > f->nout)
			f->nout = i;
		i = ob_nums(p, ob_get(p, o, "C1"), f->c1, OUTS);
		if (i > f->nout)
			f->nout = i;
		f->n = ob_fx(ob_get(p, o, "N"), FX1);
		return f;
	case 3: {
		const struct ob *s = ob_get(p, o, "Functions");

		if (s->type != O_ARR || !s->n || s->n > 2000)
			return NULL;
		f->nsub = (int)s->n;
		f->sub = ar_get(m, s->n * sizeof(*f->sub));
		f->bounds = ar_get(m, s->n * 3 * sizeof(fx));
		if (!f->sub || !f->bounds)
			return NULL;
		for (i = 0; i < f->nsub; i++) {
			f->sub[i] = make(p, m, ob_at(p, s, (u32)i), depth + 1);
			if (!f->sub[i])
				return NULL;
			f->bounds[f->nsub + i * 2 + 1] = FX1;
		}
		ob_nums(p, ob_get(p, o, "Bounds"), f->bounds, f->nsub - 1);
		ob_nums(p, ob_get(p, o, "Encode"), f->bounds + f->nsub,
			f->nsub * 2);
		if (!f->nout)
			f->nout = f->sub[0]->nout;
		return f;
	}
	case 4: {
		struct lex l;
		struct ob t;
		struct op *code;

		if (!f->nout || !blob_open(p, o, &b, NULL, NULL))
			return NULL;
		code = f->code = kcalloc(CODE_MAX, sizeof(*code));
		memset(&l, 0, sizeof(l));
		l.p = p;
		l.mem = m;
		l.at = b.p;
		l.end = b.p + b.n;
		i = code && lex_ob(&l, &t) && t.type == O_END && t.i == '{' &&
		    compile(&l, f, 0);
		n = (u32)f->ncode * sizeof(*code);
		f->code = i ? ar_get(m, n + 1) : NULL;
		if (f->code)
			memcpy(f->code, code, n);
		kfree(code);
		blob_free(&b);
		return f->code ? f : NULL;
	}
	}
	return NULL;
}

struct func *func_make(struct pdf *p, struct arena *m, const struct ob *o)
{
	return make(p, m, o, 0);
}
