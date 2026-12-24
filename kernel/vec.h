/* Orvix OS - drawing shapes: what a page of PDF or an SVG is made of
 *
 * The kernel does not touch the floating point unit, so numbers here are
 * whole ones that count in 2^-20ths. */
#ifndef _ORVIX_VEC_H
#define _ORVIX_VEC_H

#include "include/orvix.h"

typedef s64 fx;
#define FX_BITS 20
#define FX1     ((fx)1 << FX_BITS)
#define FX_MAX  (((fx)1 << 41) - 1)
#define FXI(n)  ((fx)(n) * FX1)

fx  fx_mul(fx a, fx b);
fx  fx_div(fx a, fx b);
fx  fx_sqrt(fx a);
fx  fx_clamp(fx a);
fx  fx_log2(fx x);
fx  fx_exp2(fx y);
fx  fx_pow(fx x, fx y);
void fx_sincos(fx degrees, fx *s, fx *c);
fx  fx_atan2(fx y, fx x);		/* degrees */
u32 isqrt64(u64 v);
/* A number as people write it. How many characters it took, 0 for none. */
int fx_parse(const u8 *p, const u8 *end, fx *out);

struct vmat { fx a, b, c, d, e, f; };	/* x' = a x + c y + e, and so on */
extern const struct vmat vm_one;
struct vmat vm_mul(const struct vmat *first, const struct vmat *then);
int         vm_inv(const struct vmat *m, struct vmat *out);
void        vm_pt(const struct vmat *m, fx x, fx y, fx *ox, fx *oy);
fx          vm_scale(const struct vmat *m);	/* how much bigger, about */

/* A path, flattened into the canvas's pixels as it is made. Points count in
 * 256ths of a pixel. */
struct vpt { s32 x, y; };
struct vpath {
	struct vpt *p;
	u8  *tag;			/* VP_* */
	u32  n, cap, start;
	int  open, bad;
	fx   cx, cy, sx, sy;		/* the pen, before the matrix */
};
#define VP_START  1
#define VP_CLOSED 2			/* on the first point of one */

void vp_init(struct vpath *p);
void vp_free(struct vpath *p);
void vp_clear(struct vpath *p);
void vp_move(struct vpath *p, const struct vmat *m, fx x, fx y);
void vp_line(struct vpath *p, const struct vmat *m, fx x, fx y);
void vp_curve(struct vpath *p, const struct vmat *m, fx x1, fx y1, fx x2,
	      fx y2, fx x, fx y);
void vp_quad(struct vpath *p, const struct vmat *m, fx x1, fx y1, fx x, fx y);
void vp_close(struct vpath *p);
void vp_rect(struct vpath *p, const struct vmat *m, fx x, fx y, fx w, fx h);
void vp_ellipse(struct vpath *p, const struct vmat *m, fx cx, fx cy, fx rx,
		fx ry);
int  vp_box(const struct vpath *p, s32 box[4]);

struct vstroke {
	fx  width;			/* in pixels */
	int cap, join;			/* 0 butt/miter, 1 round, 2 square/bevel */
	fx  miter;
	fx  dash[8];			/* in pixels */
	int ndash;
	fx  phase;
};
/* The outline of the line drawn along `p`; fill it without `evenodd`. */
void vp_stroke(const struct vpath *p, const struct vstroke *s,
	       struct vpath *out);

/* What may be drawn on. Shared, because every saved state has one. */
struct vclip {
	int refs;
	int x0, y0, x1, y1;
	int w;				/* of the mask, which starts at x0,y0 */
	u8 *mask;			/* NULL: all of the box */
	u32 bytes;
};
struct vclip *vc_new(int w, int h);
struct vclip *vc_hold(struct vclip *c);
void          vc_drop(struct vclip *c);
/* A new one with only what is in both; lets go of the old one. */
struct vclip *vc_and(struct vclip *c, struct vpath *p, int evenodd);
struct vclip *vc_both(const struct vclip *a, const struct vclip *b);

enum { VB_NORMAL, VB_MULTIPLY, VB_SCREEN, VB_DARKEN, VB_LIGHTEN, VB_OVERLAY,
       VB_HARD, VB_SOFT, VB_DODGE, VB_BURN, VB_DIFFERENCE, VB_EXCLUSION,
       VB_HUE, VB_SATURATION, VB_COLOR, VB_LUMINOSITY };
enum { VK_SOLID, VK_LINEAR, VK_RADIAL, VK_IMAGE };

struct vpaint {
	int kind, blend;
	u32 rgb;
	int alpha;			/* 0..255 */
	struct vmat inv;		/* pixel -> gradient or picture */
	/* gradients */
	const u32 *lut;			/* 256 colours, alpha multiplied in */
	fx  x0, y0, r0, x1, y1, r1;
	int before, after;		/* goes on past its ends */
	int spread;			/* 0 stays, 1 there and back, 2 again */
	/* pictures: alpha << 24 | rgb with the alpha multiplied in */
	const u32 *px;
	int pw, ph, tile, hard;
};

struct vcanvas {
	u32 *px;			/* alpha multiplied in */
	int  w, h;
};

int  vec_fill(struct vcanvas *cv, struct vclip *clip, struct vpath *p,
	      int evenodd, const struct vpaint *paint);
int  vec_cover(struct vpath *p, u8 *out, int x0, int y0, int w, int h);
void vec_mask(struct vcanvas *cv, const struct vclip *c, const u8 *m, int x0,
	      int y0, int w, int h, u32 rgb, int alpha, int blend);
/* How much painting there has been: rows, each with its width in 32s. */
extern u32 vec_work;
void vec_layer(struct vcanvas *cv, const struct vclip *c, const u32 *px,
	       int alpha, int blend);
/* A picture in the unit square of `m`, the right way up if `m` is. */
void vec_image(struct vcanvas *cv, struct vclip *clip, const struct vmat *m,
	       const u32 *px, int pw, int ph, int alpha, int blend, int hard);

/* ------------------------------------------------------------------ *
 * glyph.c: letters as outlines
 * ------------------------------------------------------------------ */
struct vfont {
	int  kind;			/* VF_* */
	const u8 *d;
	u32  n;
	int  upem, nglyph;
	/* TrueType */
	u32  glyf, nglyf, loca, nloca, hmtx, nhmtx, cmap, ncmap, post, npost;
	int  longloca, nhm;
	/* CFF, in the same units as the above */
	const u8 *cs, *gsub, *lsub;	/* indexes */
	const u8 *end;
	u32  cn;
	u32  charset, encoding, fdselect, fdarray;
	int  cid, topm;			/* topm: has a matrix of its own */
	struct vmat fm;			/* the font matrix, times upem */
	/* Type 1, unscrambled */
	u8  *t1;
	u32  t1n;
	struct t1name { const u8 *name; const u8 *code; u16 nname, ncode; }
	    *t1g;
	const u8 **t1s;			/* subroutines */
	u16 *t1sn;
	int  nt1s;
	const u8 *t1enc[256];
	u8   t1encn[256];
};
enum { VF_NONE, VF_TRUETYPE, VF_CFF, VF_TYPE1 };

int  vf_open(struct vfont *f, const u8 *d, u32 n);
void vf_close(struct vfont *f);
/* Add glyph `g` to `p`; `m` is for an em of 1. */
int  vf_glyph(struct vfont *f, int g, struct vpath *p, const struct vmat *m);
int  vf_unicode(struct vfont *f, u32 u);	/* 0 if it has none */
int  vf_code(struct vfont *f, int platform, int enc, u32 code);
int  vf_named(struct vfont *f, const char *name, int len);
int  vf_builtin(struct vfont *f, int code);	/* its own encoding */
int  vf_cid(struct vfont *f, u32 cid);
fx   vf_advance(struct vfont *f, int g);	/* of an em; TrueType only */

/* glyphs.c, made by tools/mkglyphs.py: the faces for when a file does not
 * bring its own, and what the letters are called. */
enum { FACE_SANS, FACE_SANS_BOLD, FACE_SERIF, FACE_SERIF_BOLD, FACE_MONO,
       FACES };
struct vfont *vf_face(int which);		/* NULL if there is no room */
void vf_faces_free(void);	/* nobody may still be using one */
extern const u8  *const face_gz[FACES];
extern const u32 face_gz_n[FACES], face_n[FACES];
extern const char glyph_names[];		/* one after another */
#define STD_STRINGS 391
extern const u16 glyph_name_uni[];		/* what each one means */
extern const u16 glyph_name_count;
extern const u8  enc_standard[256];		/* a standard string */
extern const u16 enc_mac[128];			/* unicode, from 128 on */
extern const u16 enc_symbol[223];		/* unicode, 32 on */
extern const u16 enc_win[32];			/* unicode, 128 to 159 */
const char *std_string(int sid);
u32 name_unicode(const char *s, int len);	/* 0 for one nobody knows */

#endif
