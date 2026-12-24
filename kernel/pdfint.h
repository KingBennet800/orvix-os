/* Orvix OS - what the parts of the PDF reader share */
#ifndef _ORVIX_PDFINT_H
#define _ORVIX_PDFINT_H

#include "pdf.h"
#include "unpack.h"

/* Memory that is given back all at once. */
struct arena {
	struct chunk { struct chunk *next; u32 size, used; } *top;
	u32 total, max;
};
void *ar_get(struct arena *a, u32 n);		/* zeros, or NULL */
void  ar_free(struct arena *a);
void  ar_reset(struct arena *a);		/* keeps some to go on with */

enum { O_NULL, O_BOOL, O_NUM, O_STR, O_NAME, O_ARR, O_DICT, O_REF, O_STREAM,
       O_OP, O_END };

struct ob {
	u8  type, real;
	u16 gen;
	u32 n;				/* how long; pairs in a dictionary */
	union {
		struct { s32 i; fx f; };
		const u8 *s;		/* strings and names end in a 0 too */
		struct { struct ob *a; u32 off, len; u32 num; };
	};
};

struct xent { u32 a; u16 b; u8 kind, busy; struct ob *o; };

struct lex {
	struct pdf *p;
	struct arena *mem;
	const u8 *at, *end;
	int num, gen;			/* what to unscramble strings with */
	int refs, depth;
};

struct blob { const u8 *p; u32 n; struct grow g; };

struct pdf {
	const u8 *d;
	u32 n;
	struct arena mem;
	struct xent *x;
	u32 nx;
	struct ob trailer, root;
	int rebuilt;
	struct { u32 num; struct blob b; u32 n, first, used; } packs[6];
	u32 clock;
	struct ob *stack;		/* for lists while they are read */
	u32 nstack, cap;
	/* protection */
	int locked;			/* 0, or the version of the handler */
	u8  key[32];
	int keyn, aes, plain_meta;
	/* pages */
	u32 *page;
	int npages;
	struct fnt **fonts;		/* pdffont.c */
	int nfonts;
	u32 fontids;
	u8  *off;			/* objects of layers that are hidden */
};

extern const struct ob ob_nil;
int  lex_ob(struct lex *l, struct ob *o);	/* 0 at the end */
struct ob *ob_load(struct pdf *p, u32 num);
const struct ob *ob_real(struct pdf *p, const struct ob *o);
const struct ob *ob_raw(const struct ob *d, const char *key);
const struct ob *ob_get(struct pdf *p, const struct ob *d, const char *key);
const struct ob *ob_get2(struct pdf *p, const struct ob *d, const char *key,
			 const char *shorter);
const struct ob *ob_at(struct pdf *p, const struct ob *a, u32 i);
int  ob_is(const struct ob *o, const char *name);
int  ob_int(const struct ob *o, int other);
fx   ob_fx(const struct ob *o, fx other);
int  ob_nums(struct pdf *p, const struct ob *a, fx *v, int max);
static inline int ob_dict(const struct ob *o)
{
	return o->type == O_DICT || o->type == O_STREAM;
}

/* What is in a stream, unpacked. With `last` it stops before a picture
 * format and says which: one of these, with its settings in *parms. */
enum { F_NONE, F_DCT, F_FAX, F_JBIG2, F_JPX };
int  blob_open(struct pdf *p, const struct ob *s, struct blob *b, int *last,
	       const struct ob **parms);
/* The same for one written into a page. */
int  blob_unpack(struct pdf *p, const struct ob *dict, const u8 *d, u32 n,
		 struct blob *b, int *last, const struct ob **parms);
void blob_free(struct blob *b);
const struct ob *page_attr(struct pdf *p, const struct ob *page,
			   const char *key);

/* pdfcrypt.c */
void md5_of(const void *p, u32 n, u8 out[16]);
void rc4(const u8 *key, int keyn, u8 *p, u32 n);
/* Both in place. The first 16 bytes going in are the starting block; how
 * much there is afterwards comes back. */
u32  aes_cbc_open(const u8 *key, int keyn, u8 *p, u32 n);
void aes_cbc(const u8 *key, int keyn, const u8 *iv, u8 *p, u32 n, int open);
void pdf_hash6(const u8 *salt, u8 out[32]);	/* for an empty password */

/* pdffont.c */
struct fnt {
	const struct ob *key;		/* the dictionary it came from */
	int  kind;			/* 1 simple, 2 many-byte, 3 drawn */
	struct vfont vf, *use;		/* its own, or one of ours */
	struct blob file;
	int  ours, slant, heavy;	/* `ours` is a face + 1 */
	int  missing;			/* had to leave something out */
	u16  glyph[256];
	fx   width[256];		/* of an em; -1 not said */
	fx   dw, facewidth[256];
	const struct ob *w;		/* many-byte: the widths as written */
	u16  *cidgid;
	u32  ncidgid;
	struct cmap *cmap;		/* NULL: two bytes, as they are */
	struct cmap *uni;		/* code -> unicode */
	const struct ob *procs[256], *dict;	/* drawn */
	struct vmat fm;
	int  vertical;
	u32  id, clock;
	struct { u32 code; int glyph; fx width; } memo[256];
};
struct fnt *font_get(struct pdf *p, const struct ob *dict);
void fonts_tidy(struct pdf *p);	/* between pages */
void fonts_free(struct pdf *p);
struct vfont *font_face(const struct fnt *f, int *glyph);	/* NULL: none */
/* The next letter of a string: how many bytes, its code, its glyph, how wide
 * it is and how much wider to draw it. */
struct letter { u32 code; int bytes, glyph; fx width, stretch; };
int  font_next(struct pdf *p, struct fnt *f, const u8 *s, u32 n,
	       struct letter *l);

/* pdffunc.c */
struct func;
struct func *func_make(struct pdf *p, struct arena *m, const struct ob *o);
int  func_outs(const struct func *f);
void func_run(const struct func *f, const fx *in, int nin, fx *out, int max);

/* pdfpic.c: colours and pictures */
enum { CS_GRAY, CS_RGB, CS_CMYK, CS_LAB, CS_INDEX, CS_TINT, CS_PATTERN };
#define COMPS 32
struct cspace {
	int kind, n;
	struct cspace *base;
	int top;			/* the last colour in a table */
	const u8 *table;
	u32 ntable;
	struct func *tint;
	int none;			/* a colour that prints nothing */
	fx  white[3], range[4];
};
struct cspace *cs_make(struct pdf *p, struct arena *m, const struct ob *o,
		       const struct ob *res, int depth);
u32  cs_rgb(const struct cspace *c, const fx *v);
void cs_first(const struct cspace *c, fx *v);	/* what it starts as */

struct pic {
	u32 *px;			/* alpha multiplied in */
	int w, h;
	int sw, sh;			/* how big it was */
};
/* As it will fit in tw by th or smaller. `rgb` is for stencils. */
int  pic_load(struct pdf *p, struct arena *m, const struct ob *dict,
	      const u8 *inl, u32 ninl, const struct ob *res, int tw, int th,
	      u32 rgb, struct pic *out, int *missing);
void pic_drop(struct pic *c);

#endif
