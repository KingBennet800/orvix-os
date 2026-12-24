/* Orvix OS - WebP: the lossy kind (a frame of VP8), the lossless kind, and
 * the see-through part that can go with the first
 *
 * From RFC 6386 and RFC 9649. An animated one shows its first frame.
 */
#include "picture.h"

static u32 le16(const u8 *p) { return (u32)p[1] << 8 | p[0]; }
static u32 le24(const u8 *p) { return (u32)p[2] << 16 | le16(p); }
static u32 le32(const u8 *p) { return le16(p + 2) << 16 | le16(p); }


/* Straight out of the specifications. */
#pragma GCC diagnostic ignored "-Wmissing-braces"
static const u8 mode_prob[10][10][9] = {
	231,120,48,89,115,113,120,152,112,152,179,64,126,170,118,46,70,95,
	175,69,143,80,85,82,72,155,103,56,58,10,171,218,189,17,13,152,144,71,
	10,38,171,213,144,34,26,114,26,17,163,44,195,21,10,173,121,24,80,195,
	26,62,44,64,85,170,46,55,19,136,160,33,206,71,63,20,8,114,114,208,12,
	9,226,81,40,11,96,182,84,29,16,36,134,183,89,137,98,101,106,165,148,
	72,187,100,130,157,111,32,75,80,66,102,167,99,74,62,40,234,128,41,53,
	9,178,241,141,26,8,107,104,79,12,27,217,255,87,17,7,74,43,26,146,73,
	166,49,23,157,65,38,105,160,51,52,31,115,128,87,68,71,44,114,51,15,
	186,23,47,41,14,110,182,183,21,17,194,66,45,25,102,197,189,23,18,22,
	88,88,147,150,42,46,45,196,205,43,97,183,117,85,38,35,179,61,39,53,
	200,87,26,21,43,232,171,56,34,51,104,114,102,29,93,77,107,54,32,26,
	51,1,81,43,31,39,28,85,171,58,165,90,98,64,34,22,116,206,23,34,43,
	166,73,68,25,106,22,64,171,36,225,114,34,19,21,102,132,188,16,76,124,
	62,18,78,95,85,57,50,48,51,193,101,35,159,215,111,89,46,111,60,148,
	31,172,219,228,21,18,111,112,113,77,85,179,255,38,120,114,40,42,1,
	196,245,209,10,25,109,100,80,8,43,154,1,51,26,71,88,43,29,140,166,
	213,37,43,154,61,63,30,155,67,45,68,1,209,142,78,78,16,255,128,34,
	197,171,41,40,5,102,211,183,4,1,221,51,50,17,168,209,192,23,25,82,
	125,98,42,88,104,85,117,175,82,95,84,53,89,128,100,113,101,45,75,79,
	123,47,51,128,81,171,1,57,17,5,71,102,57,53,41,49,115,21,2,10,102,
	255,166,23,6,38,33,13,121,57,73,26,1,85,41,10,67,138,77,110,90,47,
	114,101,29,16,10,85,128,101,196,26,57,18,10,102,102,213,34,20,43,117,
	20,15,36,163,128,68,1,26,138,31,36,171,27,166,38,44,229,67,87,58,169,
	82,115,26,59,179,63,59,90,180,59,166,93,73,154,40,40,21,116,143,209,
	34,39,175,57,46,22,24,128,1,54,17,37,47,15,16,183,34,223,49,45,183,
	46,17,33,183,6,98,15,32,183,65,32,73,115,28,128,23,128,205,40,3,9,
	115,51,192,18,6,223,87,37,9,115,59,77,64,21,47,104,55,44,218,9,54,53,
	130,226,64,90,70,205,40,41,23,26,57,54,57,112,184,5,41,38,166,213,30,
	34,26,133,152,116,10,32,134,75,32,12,51,192,255,160,43,51,39,19,53,
	221,26,114,32,73,255,31,9,65,234,2,15,1,118,73,88,31,35,67,102,85,55,
	186,85,56,21,23,111,59,205,45,37,192,55,38,70,124,73,102,1,34,98,102,
	61,71,37,34,53,31,243,192,69,60,71,38,73,119,28,222,37,68,45,128,34,
	1,47,11,245,171,62,17,19,70,146,85,55,62,70,75,15,9,9,64,255,184,119,
	16,37,43,37,154,100,163,85,160,1,63,9,92,136,28,64,32,201,85,86,6,28,
	5,64,255,25,248,1,56,8,17,132,137,255,55,116,128,58,15,20,82,135,57,
	26,121,40,164,50,31,137,154,133,25,35,218,51,103,44,131,131,123,31,6,
	158,86,40,64,135,148,224,45,183,128,22,26,17,131,240,154,14,1,209,83,
	12,13,54,192,255,68,47,28,45,16,21,91,64,222,7,1,197,56,21,39,155,60,
	138,23,102,213,85,26,85,85,128,128,32,146,171,18,11,7,63,144,171,4,4,
	246,35,27,10,146,174,171,12,26,128,190,80,35,99,180,80,126,54,45,85,
	126,47,87,176,51,41,20,32,101,75,128,139,118,146,116,128,85,56,41,15,
	176,236,85,37,9,62,146,36,19,30,171,255,97,27,20,71,30,17,119,118,
	255,17,18,138,101,38,60,138,55,70,43,26,142,138,45,61,62,219,1,81,
	188,64,32,41,20,117,151,142,20,21,163,112,19,12,61,195,128,48,4,24,
};
static const u8 coef_update[4][8][3][11] = {
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,176,
	246,255,255,255,255,255,255,255,255,255,223,241,252,255,255,255,255,
	255,255,255,255,249,253,253,255,255,255,255,255,255,255,255,255,244,
	252,255,255,255,255,255,255,255,255,234,254,254,255,255,255,255,255,
	255,255,255,253,255,255,255,255,255,255,255,255,255,255,255,246,254,
	255,255,255,255,255,255,255,255,239,253,254,255,255,255,255,255,255,
	255,255,254,255,254,255,255,255,255,255,255,255,255,255,248,254,255,
	255,255,255,255,255,255,255,251,255,254,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,253,254,255,255,
	255,255,255,255,255,255,251,254,254,255,255,255,255,255,255,255,255,
	254,255,254,255,255,255,255,255,255,255,255,255,254,253,255,254,255,
	255,255,255,255,255,250,255,254,255,254,255,255,255,255,255,255,254,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,217,255,255,255,255,255,255,255,
	255,255,255,225,252,241,253,255,255,254,255,255,255,255,234,250,241,
	250,253,255,253,254,255,255,255,255,254,255,255,255,255,255,255,255,
	255,255,223,254,254,255,255,255,255,255,255,255,255,238,253,254,254,
	255,255,255,255,255,255,255,255,248,254,255,255,255,255,255,255,255,
	255,249,254,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,253,255,255,255,255,255,255,255,255,255,
	247,254,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,253,254,255,255,255,255,255,255,255,255,252,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,254,254,255,255,255,255,255,255,255,255,253,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,254,253,255,255,255,255,255,255,255,255,250,255,255,
	255,255,255,255,255,255,255,255,254,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,186,251,250,255,255,255,255,255,255,255,255,234,251,244,254,255,
	255,255,255,255,255,255,251,251,243,253,254,255,254,255,255,255,255,
	255,253,254,255,255,255,255,255,255,255,255,236,253,254,255,255,255,
	255,255,255,255,255,251,253,253,254,254,255,255,255,255,255,255,255,
	254,254,255,255,255,255,255,255,255,255,254,254,254,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,254,
	255,255,255,255,255,255,255,255,255,254,254,255,255,255,255,255,255,
	255,255,255,254,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,254,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,248,255,255,255,255,255,255,
	255,255,255,255,250,254,252,254,255,255,255,255,255,255,255,248,254,
	249,253,255,255,255,255,255,255,255,255,253,253,255,255,255,255,255,
	255,255,255,246,253,253,255,255,255,255,255,255,255,255,252,254,251,
	254,254,255,255,255,255,255,255,255,254,252,255,255,255,255,255,255,
	255,255,248,254,253,255,255,255,255,255,255,255,255,253,255,254,254,
	255,255,255,255,255,255,255,255,251,254,255,255,255,255,255,255,255,
	255,245,251,254,255,255,255,255,255,255,255,255,253,253,254,255,255,
	255,255,255,255,255,255,255,251,253,255,255,255,255,255,255,255,255,
	252,253,254,255,255,255,255,255,255,255,255,255,254,255,255,255,255,
	255,255,255,255,255,255,252,255,255,255,255,255,255,255,255,255,249,
	255,254,255,255,255,255,255,255,255,255,255,255,254,255,255,255,255,
	255,255,255,255,255,255,253,255,255,255,255,255,255,255,255,250,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,254,255,255,
	255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
	255,255,
};
static const u8 coef_first[4][8][3][11] = {
	128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,
	128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,253,
	136,254,255,228,219,128,128,128,128,128,189,129,242,255,227,213,255,
	219,128,128,128,106,126,227,252,214,209,255,255,128,128,128,1,98,248,
	255,236,226,255,255,128,128,128,181,133,238,254,221,234,255,154,128,
	128,128,78,134,202,247,198,180,255,219,128,128,128,1,185,249,255,243,
	255,128,128,128,128,128,184,150,247,255,236,224,128,128,128,128,128,
	77,110,216,255,236,230,128,128,128,128,128,1,101,251,255,241,255,128,
	128,128,128,128,170,139,241,252,236,209,255,255,128,128,128,37,116,
	196,243,228,255,255,255,128,128,128,1,204,254,255,245,255,128,128,
	128,128,128,207,160,250,255,238,128,128,128,128,128,128,102,103,231,
	255,211,171,128,128,128,128,128,1,152,252,255,240,255,128,128,128,
	128,128,177,135,243,255,234,225,128,128,128,128,128,80,129,211,255,
	194,224,128,128,128,128,128,1,1,255,128,128,128,128,128,128,128,128,
	246,1,255,128,128,128,128,128,128,128,128,255,128,128,128,128,128,
	128,128,128,128,128,198,35,237,223,193,187,162,160,145,155,62,131,45,
	198,221,172,176,220,157,252,221,1,68,47,146,208,149,167,221,162,255,
	223,128,1,149,241,255,221,224,255,255,128,128,128,184,141,234,253,
	222,220,255,199,128,128,128,81,99,181,242,176,190,249,202,255,255,
	128,1,129,232,253,214,197,242,196,255,255,128,99,121,210,250,201,198,
	255,202,128,128,128,23,91,163,242,170,187,247,210,255,255,128,1,200,
	246,255,234,255,128,128,128,128,128,109,178,241,255,231,245,255,255,
	128,128,128,44,130,201,253,205,192,255,255,128,128,128,1,132,239,251,
	219,209,255,165,128,128,128,94,136,225,251,218,190,255,255,128,128,
	128,22,100,174,245,186,161,255,199,128,128,128,1,182,249,255,232,235,
	128,128,128,128,128,124,143,241,255,227,234,128,128,128,128,128,35,
	77,181,251,193,211,255,205,128,128,128,1,157,247,255,236,231,255,255,
	128,128,128,121,141,235,255,225,227,255,255,128,128,128,45,99,188,
	251,195,217,255,224,128,128,128,1,1,251,255,213,255,128,128,128,128,
	128,203,1,248,255,255,128,128,128,128,128,128,137,1,177,255,224,255,
	128,128,128,128,128,253,9,248,251,207,208,255,192,128,128,128,175,13,
	224,243,193,185,249,198,255,255,128,73,17,171,221,161,179,236,167,
	255,234,128,1,95,247,253,212,183,255,255,128,128,128,239,90,244,250,
	211,209,255,255,128,128,128,155,77,195,248,188,195,255,255,128,128,
	128,1,24,239,251,218,219,255,205,128,128,128,201,51,219,255,196,186,
	128,128,128,128,128,69,46,190,239,201,218,255,228,128,128,128,1,191,
	251,255,255,128,128,128,128,128,128,223,165,249,255,213,255,128,128,
	128,128,128,141,124,248,255,255,128,128,128,128,128,128,1,16,248,255,
	255,128,128,128,128,128,128,190,36,230,255,236,255,128,128,128,128,
	128,149,1,255,128,128,128,128,128,128,128,128,1,226,255,128,128,128,
	128,128,128,128,128,247,192,255,128,128,128,128,128,128,128,128,240,
	128,255,128,128,128,128,128,128,128,128,1,134,252,255,255,128,128,
	128,128,128,128,213,62,250,255,255,128,128,128,128,128,128,55,93,255,
	128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,
	128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,128,
	128,128,128,128,128,128,128,202,24,213,235,186,191,220,160,240,175,
	255,126,38,182,232,169,184,228,174,255,187,128,61,46,138,219,151,178,
	240,170,255,216,128,1,112,230,250,199,191,247,159,255,255,128,166,
	109,228,252,211,215,255,174,128,128,128,39,77,162,232,172,180,245,
	178,255,255,128,1,52,220,246,198,199,249,220,255,255,128,124,74,191,
	243,183,193,250,221,255,255,128,24,71,130,219,154,170,243,182,255,
	255,128,1,182,225,249,219,240,255,224,128,128,128,149,150,226,252,
	216,205,255,171,128,128,128,28,108,170,242,183,194,254,223,255,255,
	128,1,81,230,252,204,203,255,192,128,128,128,123,102,209,247,188,196,
	255,233,128,128,128,20,95,153,243,164,173,255,203,128,128,128,1,222,
	248,255,216,213,128,128,128,128,128,168,175,246,252,235,205,255,255,
	128,128,128,47,116,215,255,211,212,255,255,128,128,128,1,121,236,253,
	212,214,255,255,128,128,128,141,84,213,252,201,202,255,219,128,128,
	128,42,80,160,240,162,185,255,205,128,128,128,1,1,255,128,128,128,
	128,128,128,128,128,244,1,255,128,128,128,128,128,128,128,128,238,1,
	255,128,128,128,128,128,128,128,128,
};
static const u8 dc_step[128] = {
	4,5,6,7,8,9,10,10,11,12,13,14,15,16,17,17,18,19,20,20,21,21,22,22,23,
	23,24,25,25,26,27,28,29,30,31,32,33,34,35,36,37,37,38,39,40,41,42,43,
	44,45,46,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,64,65,
	66,67,68,69,70,71,72,73,74,75,76,76,77,78,79,80,81,82,83,84,85,86,87,
	88,89,91,93,95,96,98,100,101,102,104,106,108,110,112,114,116,118,122,
	124,126,128,130,132,134,136,138,140,143,145,148,151,154,157,
};
static const u16 ac_step[128] = {
	4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,
	29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,
	52,53,54,55,56,57,58,60,62,64,66,68,70,72,74,76,78,80,82,84,86,88,90,
	92,94,96,98,100,102,104,106,108,110,112,114,116,119,122,125,128,131,
	134,137,140,143,146,149,152,155,158,161,164,167,170,173,177,181,185,
	189,193,197,201,205,209,213,217,221,225,229,234,239,245,249,254,259,
	264,269,274,279,284,
};
/* How far across plus 8, and how far up times 17. */
static const u8 near_by[120] = {
	25,9,26,24,42,10,43,41,27,23,44,40,59,11,60,58,28,22,61,57,45,39,76,
	12,77,75,29,21,62,56,78,74,46,38,93,79,73,63,55,13,94,92,30,20,95,91,
	47,37,80,72,96,90,64,54,110,14,111,109,31,19,112,108,48,36,97,89,81,
	71,113,107,65,53,127,15,128,126,98,88,32,18,114,106,82,70,129,125,49,
	35,130,124,66,52,115,105,99,87,16,131,123,83,69,33,50,116,104,67,132,
	122,100,86,84,133,121,117,103,101,134,120,118,135,
};

/* ------------------------------------------------------------------ *
 * What is in the file
 * ------------------------------------------------------------------ */
struct webp {
	int w, h, lossless;
	const u8 *img, *alph;
	u32 nimg, nalph;
};

static int webp_img(struct webp *w, const u8 *p, u32 n, int lossless)
{
	w->img = p;
	w->nimg = n;
	w->lossless = lossless;
	if (lossless) {
		u32 v;

		if (n < 6 || p[0] != 0x2f)
			return 0;
		v = le32(p + 1);
		w->w = (int)(v & 0x3fff) + 1;
		w->h = (int)(v >> 14 & 0x3fff) + 1;
		return v >> 29 == 0;
	}
	if (n < 11 || (p[0] & 1) || p[3] != 0x9d || p[4] != 1 || p[5] != 0x2a)
		return 0;
	w->w = (int)(le16(p + 6) & 0x3fff);
	w->h = (int)(le16(p + 8) & 0x3fff);
	return w->w && w->h;
}

static int webp_open(const u8 *s, u32 n, struct webp *w)
{
	u32 o = 12, end = n;

	memset(w, 0, sizeof(*w));
	if (n < 30 || memcmp(s, "RIFF", 4) || memcmp(s + 8, "WEBP", 4))
		return 0;
	while (o + 8 <= end) {
		const u8 *c = s + o;
		u32 len = le32(c + 4);

		o += 8;
		if (len > n - o)
			len = n - o;
		if (!memcmp(c, "ANMF", 4) && len > 24) {
			end = o + len;	/* the first frame has more of these */
			o += 16;
			continue;
		}
		if (!memcmp(c, "ALPH", 4)) {
			w->alph = s + o;
			w->nalph = len;
		} else if (!memcmp(c, "VP8 ", 4)) {
			return webp_img(w, s + o, len, 0);
		} else if (!memcmp(c, "VP8L", 4)) {
			return webp_img(w, s + o, len, 1);
		}
		o += len + (len & 1);
	}
	return 0;
}

/* ------------------------------------------------------------------ *
 * Lossless
 * ------------------------------------------------------------------ */
#define QUICK 8
struct hcode {
	u16 fast[1 << QUICK];		/* symbol << 4 | length */
	u16 count[16];
	u16 *sym;
	int one;			/* only one symbol: no bits at all */
};

struct hgroup { struct hcode c[5]; };	/* green, red, blue, alpha, how far */

struct ll {
	const u8 *p, *end;
	u32 v;
	int n, over;
	int bad;
};

static u32 lpeek(struct ll *b, int n)
{
	while (b->n < n) {
		if (b->p < b->end)
			b->v |= (u32)*b->p++ << b->n;
		else if (++b->over > 8)
			b->bad = 1;
		b->n += 8;
	}
	return b->v & ((1u << n) - 1);
}

static u32 lbits(struct ll *b, int n)
{
	u32 v;

	if (n > 16) {
		v = lbits(b, 16);
		return v | lbits(b, n - 16) << 16;
	}
	v = lpeek(b, n);
	b->v >>= n;
	b->n -= n;
	return v;
}

static int hmake(struct hcode *h, const u8 *len, int n)
{
	u16 at[16];
	u32 code = 0;
	int i, l, used = 0, last = 0, k;
	s32 left = 1;

	memset(h->count, 0, sizeof(h->count));
	memset(h->fast, 0, sizeof(h->fast));
	h->one = -1;
	for (i = 0; i < n; i++) {
		h->count[len[i]]++;
		if (len[i]) {
			used++;
			last = i;
		}
	}
	h->count[0] = 0;
	if (used <= 1) {
		h->one = last;
		return 1;
	}
	for (l = 1; l < 16; l++) {
		left = left * 2 - h->count[l];
		if (left < 0)
			return 0;
	}
	if (left)
		return 0;
	at[1] = 0;
	for (l = 1; l < 15; l++)
		at[l + 1] = (u16)(at[l] + h->count[l]);
	for (i = 0; i < n; i++)
		if (len[i])
			h->sym[at[len[i]]++] = (u16)i;
	for (l = 1, k = 0; l <= QUICK; l++, code <<= 1)
		for (i = 0; i < h->count[l]; i++, k++, code++) {
			u32 r = 0, b;

			for (b = 0; b < (u32)l; b++)
				r |= (code >> b & 1) << ((u32)l - 1 - b);
			for (; r < 1u << QUICK; r += 1u << l)
				h->fast[r] = (u16)(h->sym[k] << 4 | l);
		}
	return 1;
}

static int hget(struct ll *b, const struct hcode *h)
{
	u32 v, e;
	int l, code = 0, first = 0, ix = 0;

	if (h->one >= 0)
		return h->one;
	v = lpeek(b, 15);
	e = h->fast[v & ((1 << QUICK) - 1)];
	if (e) {
		b->v >>= e & 15;
		b->n -= (int)(e & 15);
		return (int)(e >> 4);
	}
	for (l = 1; l < 16; l++) {
		code |= (int)(v & 1);
		v >>= 1;
		if (code - h->count[l] < first) {
			b->v >>= l;
			b->n -= l;
			return h->sym[ix + code - first];
		}
		ix += h->count[l];
		first = (first + h->count[l]) << 1;
		code <<= 1;
	}
	b->bad = 1;
	return 0;
}

static int hread(struct ll *b, struct hcode *h, int n, u8 *len)
{
	static const u8 order[19] = { 17, 18, 0, 1, 2, 3, 4, 5, 16, 6, 7, 8,
				      9, 10, 11, 12, 13, 14, 15 };
	int i, k, max = n, prev = 8;
	struct hcode *c;
	u16 csym[19];
	u8 cl[19];

	memset(len, 0, (u32)n);
	if (lbits(b, 1)) {
		int two = (int)lbits(b, 1);

		i = (int)lbits(b, lbits(b, 1) ? 8 : 1);
		if (i < n)
			len[i] = 1;
		if (two) {
			i = (int)lbits(b, 8);
			if (i < n)
				len[i] = 1;
		}
		return hmake(h, len, n);
	}
	memset(cl, 0, sizeof(cl));
	k = 4 + (int)lbits(b, 4);
	for (i = 0; i < k; i++)
		cl[order[i]] = (u8)lbits(b, 3);
	if (lbits(b, 1)) {
		k = 2 + 2 * (int)lbits(b, 3);
		max = 2 + (int)lbits(b, k);
		if (max > n)
			return 0;
	}
	c = kmalloc(sizeof(*c));
	if (!c)
		return 0;
	c->sym = csym;
	if (!hmake(c, cl, 19)) {
		kfree(c);
		return 0;
	}
	for (i = 0; i < n && max-- > 0 && !b->bad; ) {
		int s = hget(b, c), rep, v;

		if (s < 16) {
			len[i++] = (u8)s;
			if (s)
				prev = s;
			continue;
		}
		v = s == 16 ? prev : 0;
		rep = s == 16 ? 3 + (int)lbits(b, 2) :
		      s == 17 ? 3 + (int)lbits(b, 3) : 11 + (int)lbits(b, 7);
		if (rep > n - i) {
			b->bad = 1;
			break;
		}
		while (rep--)
			len[i++] = (u8)v;
	}
	kfree(c);
	return !b->bad && hmake(h, len, n);
}

static u32 far_or_long(struct ll *b, int code)
{
	int x;

	if (code < 4)
		return (u32)code + 1;
	x = (code - 2) >> 1;
	return ((2u + (code & 1)) << x) + lbits(b, x) + 1;
}

/* An image as the format stores all of its images, the main one (`top`) and
 * those that only steer it. */
static u32 *ll_image(struct ll *b, int w, int h, int top)
{
	u32 size = (u32)w * (u32)h, i, k, cbits = 0, *px, *meta = NULL;
	u32 *cache = NULL, groups = 1, bytes, syms, at, msize = 0;
	int mbits = 0, mw = 0, green;
	struct hgroup *g = NULL, *cur;
	u16 *symroom;
	u8 *len = NULL;

	if (size > 1u << 28)
		return NULL;
	px = big_alloc(size * 4);
	if (!px)
		return NULL;
	memset(px, 0, size * 4);
	if (lbits(b, 1)) {
		cbits = lbits(b, 4);
		if (cbits < 1 || cbits > 11)
			goto bad;
		cache = kcalloc(1u << cbits, 4);
		if (!cache)
			goto bad;
	}
	if (top && lbits(b, 1)) {
		mbits = (int)lbits(b, 3) + 2;
		mw = (w + (1 << mbits) - 1) >> mbits;
		msize = (u32)mw * (u32)((h + (1 << mbits) - 1) >> mbits);
		meta = ll_image(b, mw, (int)(msize / (u32)mw), 0);
		if (!meta)
			goto bad;
		for (i = 0; i < msize; i++) {
			meta[i] = meta[i] >> 8 & 0xffff;
			if (meta[i] >= groups)
				groups = meta[i] + 1;
		}
	}
	green = 280 + (cbits ? 1 << cbits : 0);
	syms = (u32)green + 256 * 3 + 40;
	bytes = groups * (sizeof(struct hgroup) + syms * 2);
	len = kmalloc((u32)green);
	g = bytes < 1u << 27 ? big_alloc(bytes) : NULL;
	if (!g || !len)
		goto bad;
	symroom = (u16 *)(g + groups);
	for (i = 0; i < groups; i++) {
		static const u16 many[5] = { 0, 256, 256, 256, 40 };

		for (k = 0; k < 5; k++) {
			int n = k ? many[k] : green;

			g[i].c[k].sym = symroom;
			symroom += n;
			if (!hread(b, &g[i].c[k], n, len))
				goto bad;
		}
	}
	cur = g;
	for (at = 0; at < size && !b->bad; ) {
		int s;

		if (meta) {
			u32 x = at % (u32)w, y = at / (u32)w;

			cur = g + meta[(y >> mbits) * (u32)mw + (x >> mbits)];
		}
		do {
			u32 v;

			s = hget(b, &cur->c[0]);
			if (s >= 256 && s < 280) {
				u32 l = far_or_long(b, s - 256), d;

				d = far_or_long(b, hget(b, &cur->c[4]));
				if (d > 120) {
					d -= 120;
				} else {
					int q = near_by[d - 1];
					int e = q % 17 - 8 + q / 17 * w;

					d = e < 1 ? 1 : (u32)e;
				}
				if (d > at) {
					b->bad = 1;
					break;
				}
				if (l > size - at)
					l = size - at;
				for (; l; l--, at++) {
					v = px[at] = px[at - d];
					if (cache)
						cache[(0x1e35a7bdu * v) >>
						      (32 - cbits)] = v;
				}
				break;	/* may be in another square now */
			}
			if (s >= 280) {
				v = cache ? cache[s - 280] : 0;
			} else {
				v = (u32)s << 8;
				v |= (u32)hget(b, &cur->c[1]) << 16;
				v |= (u32)hget(b, &cur->c[2]);
				v |= (u32)hget(b, &cur->c[3]) << 24;
				if (cache)
					cache[(0x1e35a7bdu * v) >>
					      (32 - cbits)] = v;
			}
			px[at++] = v;
			if (!(at & 4095) && work_beat())
				b->bad = 1;
		} while (at < size && !b->bad &&
			 (!meta || at % (u32)w & ((1u << mbits) - 1)));
	}
	if (b->bad && !top)
		goto bad;
	goto out;
bad:
	b->bad = 1;
	big_free(px, size * 4);
	px = NULL;
out:
	kfree(cache);
	kfree(len);
	if (g)
		big_free(g, groups * (sizeof(struct hgroup) + syms * 2));
	if (meta)
		big_free(meta, msize * 4);
	return px;
}

static u32 add4(u32 a, u32 b)
{
	return (((a & 0xff00ff00) + (b & 0xff00ff00)) & 0xff00ff00) |
	       (((a & 0xff00ff) + (b & 0xff00ff)) & 0xff00ff);
}

static u32 mid(u32 a, u32 b)
{
	return (((a ^ b) & 0xfefefefe) >> 1) + (a & b);
}

static int gap(u32 a, u32 b)
{
	int s = 0, i;

	for (i = 0; i < 32; i += 8) {
		int d = (int)(a >> i & 255) - (int)(b >> i & 255);

		s += d < 0 ? -d : d;
	}
	return s;
}

static u32 lean(u32 a, u32 b, u32 c, int half)
{
	u32 v = 0;
	int i;

	for (i = 0; i < 32; i += 8) {
		int x = (int)(a >> i & 255), y = (int)(b >> i & 255);
		int z = (int)(c >> i & 255);

		if (half) {		/* a and b are averaged first */
			x = (x + y) >> 1;
			x += (x - z) / 2;
		} else {
			x = x + y - z;
		}
		v |= (u32)(x < 0 ? 0 : x > 255 ? 255 : x) << i;
	}
	return v;
}

static u32 guess(int mode, u32 l, u32 t, u32 tr, u32 tl)
{
	switch (mode) {
	case 1:  return l;
	case 2:  return t;
	case 3:  return tr;
	case 4:  return tl;
	case 5:  return mid(mid(l, tr), t);
	case 6:  return mid(l, tl);
	case 7:  return mid(l, t);
	case 8:  return mid(tl, t);
	case 9:  return mid(t, tr);
	case 10: return mid(mid(l, tl), mid(t, tr));
	case 11: return gap(t, tl) < gap(l, tl) ? l : t;
	case 12: return lean(l, t, tl, 0);
	case 13: return lean(l, t, tl, 1);
	}
	return 0xff000000;
}

static int tint(u32 t, u32 c) { return ((s8)t * (s8)c) >> 5; }

/* `n` bytes after the header, to w * h pixels of ARGB. */
static u32 *lossless(const u8 *p, u32 n, int w, int h)
{
	struct { int kind, bits, w; u32 *px; u32 size; } t[4];
	struct ll b;
	int nt = 0, seen = 0, iw = w, x, y;
	u32 *px = NULL;

	memset(&b, 0, sizeof(b));
	b.p = p;
	b.end = p + n;
	while (lbits(&b, 1) && !b.bad && nt < 4) {
		int kind = (int)lbits(&b, 2), tw = 0, th = 1;

		if (seen >> kind & 1)
			goto out;
		seen |= 1 << kind;
		t[nt].kind = kind;
		t[nt].bits = 0;
		t[nt].w = iw;
		t[nt].px = NULL;
		if (kind < 2) {
			t[nt].bits = (int)lbits(&b, 3) + 2;
			tw = (iw + (1 << t[nt].bits) - 1) >> t[nt].bits;
			th = (h + (1 << t[nt].bits) - 1) >> t[nt].bits;
		} else if (kind == 3) {
			tw = (int)lbits(&b, 8) + 1;
			t[nt].bits = tw <= 2 ? 3 : tw <= 4 ? 2 :
				     tw <= 16 ? 1 : 0;
			iw = (iw + (1 << t[nt].bits) - 1) >> t[nt].bits;
		}
		if (tw) {
			t[nt].size = (u32)tw * (u32)th;
			t[nt].px = ll_image(&b, tw, th, 0);
			if (!t[nt].px)
				goto out;
			if (kind == 3)
				for (x = 1; x < tw; x++)
					t[nt].px[x] = add4(t[nt].px[x],
							   t[nt].px[x - 1]);
		}
		nt++;
	}
	if (b.bad)
		goto out;
	px = ll_image(&b, iw, h, 1);
	if (!px)
		goto out;
	for (x = nt - 1; x >= 0; x--) {
		int k = t[x].bits, tw = t[x].w, i;
		u32 *q = px;

		if (t[x].kind == 2) {
			for (i = 0; i < tw * h; i++, q++)
				*q = add4(*q, (*q >> 8 & 255) * 0x10001);
		} else if (t[x].kind == 1) {
			int sw = (tw + (1 << k) - 1) >> k;

			for (y = 0; y < h; y++)
				for (i = 0; i < tw; i++, q++) {
					u32 e = t[x].px[(y >> k) * sw +
							(i >> k)];
					u32 v = *q, g = v >> 8 & 255, r;

					r = (v >> 16) + (u32)tint(e, g);
					r &= 255;
					v = (v & 0xff00ff00) | r << 16 |
					    ((v + (u32)tint(e >> 8, g) +
					      (u32)tint(e >> 16, r)) & 255);
					*q = v;
				}
		} else if (t[x].kind == 0) {
			int sw = (tw + (1 << k) - 1) >> k;

			for (y = 0; y < h; y++)
				for (i = 0; i < tw; i++, q++) {
					u32 v;

					if (!y)
						v = i ? q[-1] : 0xff000000;
					else if (!i)
						v = q[-tw];
					else
						v = guess((int)(t[x].px[
							(y >> k) * sw +
							(i >> k)] >> 8 & 15),
							q[-1], q[-tw],
							q[1 - tw],
							q[-tw - 1]);
					*q = add4(*q, v);
				}
		} else {
			int sw = (tw + (1 << k) - 1) >> k, per = 8 >> k;
			u32 *wide = px;

			if (k) {
				wide = big_alloc((u32)tw * (u32)h * 4);
				if (!wide) {
					big_free(px, (u32)sw * (u32)h * 4);
					px = NULL;
					goto out;
				}
			}
			for (y = h - 1; y >= 0; y--)
				for (i = tw - 1; i >= 0; i--) {
					u32 v = px[y * sw + (i >> k)] >> 8 &
						255;

					v = v >> ((i & ((1 << k) - 1)) * per)
					    & ((1u << per) - 1);
					wide[y * tw + i] = v < t[x].size ?
						t[x].px[v] : 0;
				}
			if (k) {
				big_free(px, (u32)sw * (u32)h * 4);
				px = wide;
			}
		}
	}
out:
	for (x = 0; x < nt; x++)
		if (t[x].px)
			big_free(t[x].px, t[x].size * 4);
	return px;
}

/* ------------------------------------------------------------------ *
 * Lossy
 * ------------------------------------------------------------------ */
struct bd {				/* bits that are worth less than one */
	const u8 *p, *end;
	u32 v, range;
	int n, over;
};

static void bd_init(struct bd *b, const u8 *p, u32 n)
{
	b->p = p;
	b->end = p + n;
	b->v = 0;
	b->n = -8;
	b->range = 255;
	b->over = 0;
}

static int bit(struct bd *b, u32 prob)
{
	u32 split, big;
	int one, s;

	while (b->n < 0) {
		b->v <<= 8;
		if (b->p < b->end)
			b->v |= *b->p++;
		else
			b->over++;
		b->n += 8;
	}
	split = 1 + (((b->range - 1) * prob) >> 8);
	big = split << b->n;
	one = b->v >= big;
	if (one) {
		b->range -= split;
		b->v -= big;
	} else {
		b->range = split;
	}
	s = __builtin_clz(b->range) - 24;
	b->range <<= s;
	b->n -= s;
	return one;
}

static int lit(struct bd *b, int n)
{
	int v = 0;

	while (n--)
		v = v << 1 | bit(b, 128);
	return v;
}

static int opt(struct bd *b, int n)	/* there or not, and with a sign */
{
	int v;

	if (!bit(b, 128))
		return 0;
	v = lit(b, n);
	return bit(b, 128) ? -v : v;
}

enum { B_DC, B_TM, B_VE, B_HE, B_LD, B_RD, B_VR, B_VL, B_HD, B_HU };
enum { M_DC, M_V, M_H, M_TM, M_B };

struct vp8 {
	struct bd h, part[8];
	int mw, mh, nparts;
	int segs, segmap, segabs, segq[4], segl[4];
	u8  segp[3];
	int simple, level, sharp, usedelta, refd[4], moded[4];
	int skips, pskip;
	int q[4][3][2];			/* y, y2, uv; dc, ac */
	u8  prob[4][8][3][11];
	u8  *y, *u, *v, *mem;		/* the first real pixel of each */
	u32 bytes;
	int ys, cs;
	u8  *top, left[9];		/* had coefficients: 4 y, 2 u, 2 v, y2 */
	u8  *topm, leftm[4];		/* the small blocks' modes */
	u8  *mb;			/* level and whether inside too */
	s16 c[25][16];
};

static int step(const u8 *dc, const u16 *ac, int q)
{
	q = q < 0 ? 0 : q > 127 ? 127 : q;
	return dc ? dc[q] : ac[q];
}

static int vp8_head(struct vp8 *d, const u8 *p, u32 n)
{
	struct bd *b = &d->h;
	u32 first = le24(p) >> 5, left;
	int i, j, k, l, q, dq[5];

	p += 10;
	n -= 10;
	if (first > n)
		return 0;
	bd_init(b, p, first);
	lit(b, 2);			/* colour space, and how to clamp */
	d->segs = lit(b, 1);
	if (d->segs) {
		int data;

		d->segmap = lit(b, 1);
		data = lit(b, 1);
		if (data) {
			d->segabs = lit(b, 1);
			for (i = 0; i < 4; i++)
				d->segq[i] = opt(b, 7);
			for (i = 0; i < 4; i++)
				d->segl[i] = opt(b, 6);
		}
		for (i = 0; i < 3; i++)
			d->segp[i] = d->segmap && lit(b, 1) ?
				     (u8)lit(b, 8) : 255;
	}
	d->simple = lit(b, 1);
	d->level = lit(b, 6);
	d->sharp = lit(b, 3);
	d->usedelta = lit(b, 1);
	if (d->usedelta && lit(b, 1)) {
		for (i = 0; i < 4; i++)
			d->refd[i] = opt(b, 6);
		for (i = 0; i < 4; i++)
			d->moded[i] = opt(b, 6);
	}
	d->nparts = 1 << lit(b, 2);
	q = lit(b, 7);
	for (i = 0; i < 5; i++)		/* y dc, y2 dc, y2 ac, uv dc, uv ac */
		dq[i] = opt(b, 4);
	for (i = 0; i < 4; i++) {
		int v = d->segs ? d->segq[i] + (d->segabs ? 0 : q) : q;

		d->q[i][0][0] = step(dc_step, NULL, v + dq[0]);
		d->q[i][0][1] = step(NULL, ac_step, v);
		d->q[i][1][0] = step(dc_step, NULL, v + dq[1]) * 2;
		d->q[i][1][1] = step(NULL, ac_step, v + dq[2]) * 155 / 100;
		if (d->q[i][1][1] < 8)
			d->q[i][1][1] = 8;
		d->q[i][2][0] = step(dc_step, NULL, v + dq[3]);
		if (d->q[i][2][0] > 132)
			d->q[i][2][0] = 132;
		d->q[i][2][1] = step(NULL, ac_step, v + dq[4]);
	}
	lit(b, 1);
	for (i = 0; i < 4; i++)
		for (j = 0; j < 8; j++)
			for (k = 0; k < 3; k++)
				for (l = 0; l < 11; l++)
					d->prob[i][j][k][l] =
						bit(b, coef_update[i][j][k][l])
						? (u8)lit(b, 8) :
						coef_first[i][j][k][l];
	d->skips = lit(b, 1);
	d->pskip = d->skips ? lit(b, 8) : 0;

	/* The rest, in a few parts so that several could be read at once. */
	left = n - first;
	p += first;
	if (left < 3u * (u32)(d->nparts - 1))
		return 0;
	left -= 3u * (u32)(d->nparts - 1);
	for (i = 0; i < d->nparts; i++) {
		const u8 *at = p + 3 * (d->nparts - 1);
		u32 size = i < d->nparts - 1 ? le24(p + 3 * i) : left;

		if (size > left)
			size = left;
		bd_init(&d->part[i], at + (n - first - 3u *
			(u32)(d->nparts - 1) - left), size);
		left -= size;
	}
	return 1;
}

static int coefs(struct bd *b, u8 (*prob)[3][11], int ctx, int n,
		 const int *q, s16 *out)
{
	static const u8 band[17] = { 0, 1, 2, 3, 6, 4, 5, 6, 6, 6, 6, 6, 6, 6,
				     6, 7, 0 };
	static const u8 zig[16] = { 0, 1, 4, 8, 5, 2, 3, 6, 9, 12, 13, 10, 7,
				    11, 14, 15 };
	static const u8 cat[4][12] = {
		{ 173, 148, 140, 0 }, { 176, 155, 140, 135, 0 },
		{ 180, 157, 141, 134, 130, 0 },
		{ 254, 254, 243, 230, 196, 177, 153, 140, 133, 130, 129, 0 } };
	const u8 *p = prob[band[n]][ctx];

	for (; n < 16; n++) {
		int v;

		if (!bit(b, p[0]))
			return n;
		while (!bit(b, p[1])) {
			if (++n == 16)
				return 16;
			p = prob[band[n]][0];
		}
		if (!bit(b, p[2])) {
			v = 1;
			p = prob[band[n + 1]][1];
		} else {
			if (!bit(b, p[3])) {
				v = !bit(b, p[4]) ? 2 : 3 + bit(b, p[5]);
			} else if (!bit(b, p[6])) {
				if (!bit(b, p[7])) {
					v = 5 + bit(b, 159);
				} else {
					v = 7 + 2 * bit(b, 165);
					v += bit(b, 145);
				}
			} else {
				int hi = bit(b, p[8]);
				int k = hi * 2 + bit(b, p[9 + hi]);
				const u8 *t;

				for (v = 0, t = cat[k]; *t; t++)
					v = v * 2 + bit(b, *t);
				v += 3 + (8 << k);
			}
			p = prob[band[n + 1]][2];
		}
		v *= q[n > 0];
		out[zig[n]] = (s16)(bit(b, 128) ? -v : v);
	}
	return 16;
}

static u8 clip(int v) { return (u8)(v < 0 ? 0 : v > 255 ? 255 : v); }

#define MULA(a) ((int)((s64)(a) * 20091 >> 16) + (a))
#define MULB(a) ((int)((s64)(a) * 35468 >> 16))

static void add_idct(const s16 *in, u8 *d, int st)
{
	int t[16], i;

	for (i = 0; i < 4; i++) {
		int a = in[i] + in[8 + i], b = in[i] - in[8 + i];
		int c = MULB(in[4 + i]) - MULA(in[12 + i]);
		int e = MULA(in[4 + i]) + MULB(in[12 + i]);

		t[i * 4] = a + e;
		t[i * 4 + 1] = b + c;
		t[i * 4 + 2] = b - c;
		t[i * 4 + 3] = a - e;
	}
	for (i = 0; i < 4; i++, d += st) {
		int dc = t[i] + 4, a = dc + t[8 + i], b = dc - t[8 + i];
		int c = MULB(t[4 + i]) - MULA(t[12 + i]);
		int e = MULA(t[4 + i]) + MULB(t[12 + i]);

		d[0] = clip(d[0] + ((a + e) >> 3));
		d[1] = clip(d[1] + ((b + c) >> 3));
		d[2] = clip(d[2] + ((b - c) >> 3));
		d[3] = clip(d[3] + ((a - e) >> 3));
	}
}

static void unwht(const s16 *in, s16 (*c)[16])
{
	int t[16], i;

	for (i = 0; i < 4; i++) {
		int a = in[i] + in[12 + i], b = in[4 + i] + in[8 + i];
		int e = in[4 + i] - in[8 + i], f = in[i] - in[12 + i];

		t[i] = a + b;
		t[8 + i] = a - b;
		t[4 + i] = f + e;
		t[12 + i] = f - e;
	}
	for (i = 0; i < 4; i++) {
		int *r = t + i * 4, dc = r[0] + 3, a = dc + r[3];
		int b = r[1] + r[2], e = r[1] - r[2], f = dc - r[3];

		c[i * 4][0] = (s16)((a + b) >> 3);
		c[i * 4 + 1][0] = (s16)((f + e) >> 3);
		c[i * 4 + 2][0] = (s16)((a - b) >> 3);
		c[i * 4 + 3][0] = (s16)((f - e) >> 3);
	}
}

/* A whole square: 16 across for the light, 8 for each colour. */
static void predict(u8 *d, int st, int n, int mode, int mx, int my)
{
	const u8 *a = d - st;
	int x, y, s = 0, k = 0;

	switch (mode) {
	case M_DC:
		if (my)
			for (x = 0; x < n; x++, k++)
				s += a[x];
		if (mx)
			for (y = 0; y < n; y++, k++)
				s += d[y * st - 1];
		s = k ? (s + k / 2) / k : 128;
		for (y = 0; y < n; y++)
			memset(d + y * st, s, (u32)n);
		break;
	case M_V:
		for (y = 0; y < n; y++)
			memcpy(d + y * st, a, (u32)n);
		break;
	case M_H:
		for (y = 0; y < n; y++)
			memset(d + y * st, d[y * st - 1], (u32)n);
		break;
	case M_TM:
		for (y = 0; y < n; y++)
			for (x = 0; x < n; x++)
				d[y * st + x] = clip(d[y * st - 1] + a[x] -
						     a[-1]);
		break;
	}
}

#define A2(a, b)    ((u8)(((a) + (b) + 1) >> 1))
#define A3(a, b, c) ((u8)(((a) + 2 * (b) + (c) + 2) >> 2))

static void small(u8 *d, int st, int mode, const u8 *right)
{
	u8 e[13], *t = e + 5;		/* up the left side, then along */
	int x, y, s;

#define P(x, y) d[(y) * st + (x)]
	for (y = 0; y < 4; y++)
		e[3 - y] = P(-1, y);
	for (x = -1; x < 4; x++)
		t[x] = P(x, -1);
	memcpy(t + 4, right, 4);
	switch (mode) {
	case B_DC:
		for (s = 4, x = 0; x < 4; x++)
			s += t[x] + e[x];
		for (y = 0; y < 4; y++)
			memset(d + y * st, s >> 3, 4);
		break;
	case B_TM:
		for (y = 0; y < 4; y++)
			for (x = 0; x < 4; x++)
				P(x, y) = clip(e[3 - y] + t[x] - t[-1]);
		break;
	case B_VE:
		for (y = 0; y < 4; y++)
			for (x = 0; x < 4; x++)
				P(x, y) = A3(t[x - 1], t[x], t[x + 1]);
		break;
	case B_HE:
		for (y = 0; y < 4; y++)
			memset(d + y * st, A3(e[4 - y], e[3 - y],
					      e[y == 3 ? 0 : 2 - y]), 4);
		break;
	case B_LD:
		for (y = 0; y < 4; y++)
			for (x = 0; x < 4; x++) {
				s = x + y;
				P(x, y) = A3(t[s], t[s + 1],
					     t[s == 6 ? 7 : s + 2]);
			}
		break;
	case B_RD:
		for (y = 0; y < 4; y++)
			for (x = 0; x < 4; x++) {
				s = 4 - y + x;
				P(x, y) = A3(e[s - 1], e[s], e[s + 1]);
			}
		break;
	case B_VR:
		P(0, 0) = P(1, 2) = A2(e[4], e[5]);
		P(1, 0) = P(2, 2) = A2(e[5], e[6]);
		P(2, 0) = P(3, 2) = A2(e[6], e[7]);
		P(3, 0) = A2(e[7], e[8]);
		P(0, 3) = A3(e[1], e[2], e[3]);
		P(0, 2) = A3(e[2], e[3], e[4]);
		P(0, 1) = P(1, 3) = A3(e[3], e[4], e[5]);
		P(1, 1) = P(2, 3) = A3(e[4], e[5], e[6]);
		P(2, 1) = P(3, 3) = A3(e[5], e[6], e[7]);
		P(3, 1) = A3(e[6], e[7], e[8]);
		break;
	case B_VL:
		P(0, 0) = A2(t[0], t[1]);
		P(1, 0) = P(0, 2) = A2(t[1], t[2]);
		P(2, 0) = P(1, 2) = A2(t[2], t[3]);
		P(3, 0) = P(2, 2) = A2(t[3], t[4]);
		P(0, 1) = A3(t[0], t[1], t[2]);
		P(1, 1) = P(0, 3) = A3(t[1], t[2], t[3]);
		P(2, 1) = P(1, 3) = A3(t[2], t[3], t[4]);
		P(3, 1) = P(2, 3) = A3(t[3], t[4], t[5]);
		P(3, 2) = A3(t[4], t[5], t[6]);
		P(3, 3) = A3(t[5], t[6], t[7]);
		break;
	case B_HD:
		P(0, 0) = P(2, 1) = A2(e[3], e[4]);
		P(0, 1) = P(2, 2) = A2(e[2], e[3]);
		P(0, 2) = P(2, 3) = A2(e[1], e[2]);
		P(0, 3) = A2(e[0], e[1]);
		P(3, 0) = A3(e[5], e[6], e[7]);
		P(2, 0) = A3(e[4], e[5], e[6]);
		P(1, 0) = P(3, 1) = A3(e[3], e[4], e[5]);
		P(1, 1) = P(3, 2) = A3(e[2], e[3], e[4]);
		P(1, 2) = P(3, 3) = A3(e[1], e[2], e[3]);
		P(1, 3) = A3(e[0], e[1], e[2]);
		break;
	case B_HU:
		P(0, 0) = A2(e[3], e[2]);
		P(2, 0) = P(0, 1) = A2(e[2], e[1]);
		P(2, 1) = P(0, 2) = A2(e[1], e[0]);
		P(1, 0) = A3(e[3], e[2], e[1]);
		P(3, 0) = P(1, 1) = A3(e[2], e[1], e[0]);
		P(3, 1) = P(1, 2) = A3(e[1], e[0], e[0]);
		P(3, 2) = P(2, 2) = P(0, 3) = P(1, 3) = P(2, 3) = P(3, 3) =
			e[0];
		break;
	}
#undef P
}

static void vp8_mb(struct vp8 *d, struct bd *r, int mx, int my)
{
	struct bd *b = &d->h;
	u8 *y = d->y + my * 16 * d->ys + mx * 16, *tm = d->topm + mx * 4;
	u8 *top = d->top + mx * 9, *left = d->left, modes[16];
	int seg = 0, skip = 0, mode, uv, i, j, k, has = 0, lv;

	if (d->segmap)
		seg = bit(b, d->segp[0]) ? 2 + bit(b, d->segp[2]) :
					   bit(b, d->segp[1]);
	if (d->skips)
		skip = bit(b, (u32)d->pskip);
	mode = !bit(b, 145) ? M_B : !bit(b, 156) ?
	       (bit(b, 163) ? M_V : M_DC) : bit(b, 128) ? M_TM : M_H;
	if (mode == M_B) {
		for (i = 0; i < 16; i++) {
			const u8 *p = mode_prob[tm[i & 3]][d->leftm[i >> 2]];

			k = !bit(b, p[0]) ? B_DC : !bit(b, p[1]) ? B_TM :
			    !bit(b, p[2]) ? B_VE : !bit(b, p[3]) ?
			    (!bit(b, p[4]) ? B_HE : bit(b, p[5]) ? B_VR :
			     B_RD) : !bit(b, p[6]) ? B_LD : !bit(b, p[7]) ?
			    B_VL : bit(b, p[8]) ? B_HU : B_HD;
			modes[i] = tm[i & 3] = d->leftm[i >> 2] = (u8)k;
		}
	} else {
		static const u8 as[] = { B_DC, B_VE, B_HE, B_TM };

		memset(tm, as[mode], 4);
		memset(d->leftm, as[mode], 4);
	}
	uv = !bit(b, 142) ? M_DC : !bit(b, 114) ? M_V : bit(b, 183) ? M_TM :
	     M_H;

	memset(d->c, 0, sizeof(d->c));
	if (skip) {
		memset(top, 0, 8);
		memset(left, 0, 8);
		if (mode != M_B)
			top[8] = left[8] = 0;
	} else {
		int first = 0, kind = 3;

		if (mode != M_B) {
			k = coefs(r, d->prob[1], top[8] + left[8], 0,
				  d->q[seg][1], d->c[24]) > 0;
			top[8] = left[8] = (u8)k;
			unwht(d->c[24], d->c);
			first = 1;
			kind = 0;
		}
		for (i = 0; i < 16; i++) {
			k = coefs(r, d->prob[kind], top[i & 3] + left[i >> 2],
				  first, d->q[seg][0], d->c[i]) > first;
			top[i & 3] = left[i >> 2] = (u8)k;
			has |= k | (d->c[i][0] != 0);
		}
		for (i = 0; i < 8; i++) {
			int o = 4 + (i >> 2) * 2;
			u8 *t = top + o + (i & 1), *l = left + o +
				(i >> 1 & 1);

			k = coefs(r, d->prob[2], *t + *l, 0, d->q[seg][2],
				  d->c[16 + i]) > 0;
			*t = *l = (u8)k;
			has |= k;
		}
	}

	if (mode == M_B) {
		const u8 *right = y - d->ys + 16;

		for (i = 0; i < 16; i++) {
			u8 *q = y + (i >> 2) * 4 * d->ys + (i & 3) * 4;

			small(q, d->ys, modes[i], (i & 3) == 3 ? right :
			      q - d->ys + 4);
			if (has)
				add_idct(d->c[i], q, d->ys);
		}
	} else {
		predict(y, d->ys, 16, mode, mx, my);
		for (i = 0; has && i < 16; i++)
			add_idct(d->c[i], y + (i >> 2) * 4 * d->ys +
				 (i & 3) * 4, d->ys);
	}
	for (j = 0; j < 2; j++) {
		u8 *q = (j ? d->v : d->u) + my * 8 * d->cs + mx * 8;

		predict(q, d->cs, 8, uv, mx, my);
		for (i = 0; has && i < 4; i++)
			add_idct(d->c[16 + j * 4 + i], q + (i >> 1) * 4 *
				 d->cs + (i & 1) * 4, d->cs);
	}
	lv = d->level;
	if (d->segs)
		lv = d->segl[seg] + (d->segabs ? 0 : lv);
	if (d->usedelta)
		lv += d->refd[0] + (mode == M_B ? d->moded[0] : 0);
	lv = lv < 0 ? 0 : lv > 63 ? 63 : lv;
	d->mb[my * d->mw + mx] = (u8)(lv | (mode == M_B || has ? 64 : 0));
}

static int size_of(int v) { return v < 0 ? -v : v; }
static int s7(int v) { return v < -128 ? -128 : v > 127 ? 127 : v; }
static int s4(int v) { return v < -16 ? -16 : v > 15 ? 15 : v; }

/* Smooth over one edge: `n` places `along` apart, looking `st` across. */
static void edge(u8 *q, int st, int along, int n, int lim, int in, int hev,
		 int kind)
{
	for (; n--; q += along) {
		int p1 = q[-2 * st], p0 = q[-st], q0 = q[0], q1 = q[st], a, b;
		int c, sharp;

		if (4 * size_of(p0 - q0) + size_of(p1 - q1) > 2 * lim + 1)
			continue;
		if (kind) {
			int p3 = q[-4 * st], p2 = q[-3 * st], q2 = q[2 * st];
			int q3 = q[3 * st];

			if (size_of(p3 - p2) > in || size_of(p2 - p1) > in ||
			    size_of(p1 - p0) > in || size_of(q3 - q2) > in ||
			    size_of(q2 - q1) > in || size_of(q1 - q0) > in)
				continue;
			sharp = size_of(p1 - p0) > hev ||
				size_of(q1 - q0) > hev;
			if (!sharp && kind == 2) {	/* between squares */
				a = s7(3 * (q0 - p0) + s7(p1 - q1));
				b = (27 * a + 63) >> 7;
				q[-st] = clip(p0 + b);
				q[0] = clip(q0 - b);
				b = (18 * a + 63) >> 7;
				q[-2 * st] = clip(p1 + b);
				q[st] = clip(q1 - b);
				b = (9 * a + 63) >> 7;
				q[-3 * st] = clip(p2 + b);
				q[2 * st] = clip(q2 - b);
				continue;
			}
			if (!sharp) {
				a = 3 * (q0 - p0);
				b = s4((a + 4) >> 3);
				c = s4((a + 3) >> 3);
				a = (b + 1) >> 1;
				q[-2 * st] = clip(p1 + a);
				q[-st] = clip(p0 + c);
				q[0] = clip(q0 - b);
				q[st] = clip(q1 - a);
				continue;
			}
		}
		a = 3 * (q0 - p0) + s7(p1 - q1);
		q[-st] = clip(p0 + s4((a + 3) >> 3));
		q[0] = clip(q0 - s4((a + 4) >> 3));
	}
}

static void smooth(struct vp8 *d)
{
	int mx, my, i, k;

	for (my = 0; my < d->mh && !work_beat(); my++)
		for (mx = 0; mx < d->mw; mx++) {
			int m = d->mb[my * d->mw + mx], lv = m & 63, in = lv;
			int hev = lv >= 40 ? 2 : lv >= 15, lim, all;
			u8 *y = d->y + my * 16 * d->ys + mx * 16;

			if (!lv)
				continue;
			if (d->sharp) {
				in >>= d->sharp > 4 ? 2 : 1;
				if (in > 9 - d->sharp)
					in = 9 - d->sharp;
			}
			if (in < 1)
				in = 1;
			lim = 2 * lv + in;
			all = !d->simple;
			if (mx)
				edge(y, 1, d->ys, 16, lim + 4, in, hev,
				     all * 2);
			for (i = 4; (m & 64) && i < 16; i += 4)
				edge(y + i, 1, d->ys, 16, lim, in, hev, all);
			if (my)
				edge(y, d->ys, 1, 16, lim + 4, in, hev,
				     all * 2);
			for (i = 4; (m & 64) && i < 16; i += 4)
				edge(y + i * d->ys, d->ys, 1, 16, lim, in,
				     hev, all);
			for (k = 0; all && k < 2; k++) {
				u8 *c = (k ? d->v : d->u) + my * 8 * d->cs +
					mx * 8;

				if (mx)
					edge(c, 1, d->cs, 8, lim + 4, in, hev,
					     2);
				if (m & 64)
					edge(c + 4, 1, d->cs, 8, lim, in, hev,
					     1);
				if (my)
					edge(c, d->cs, 1, 8, lim + 4, in, hev,
					     2);
				if (m & 64)
					edge(c + 4 * d->cs, d->cs, 1, 8, lim,
					     in, hev, 1);
			}
		}
}

static int chroma(const u8 *near, const u8 *far, int x, int last)
{
	int a = x >> 1, b = x & 1 ? a + 1 : a - 1;

	b = b < 0 ? 0 : b > last ? last : b;
	return (9 * near[a] + 3 * near[b] + 3 * far[a] + far[b] + 8) >> 4;
}

/* The see-through part: a byte for each pixel. */
static u8 *get_alpha(const struct webp *w)
{
	u32 size = (u32)w->w * (u32)w->h, i;
	int how, x, y;
	u8 *a;

	if (!w->nalph)
		return NULL;
	a = big_alloc(size);
	if (!a)
		return NULL;
	how = w->alph[0] & 3;
	if (how == 0) {
		memset(a, 255, size);
		memcpy(a, w->alph + 1, w->nalph - 1 < size ? w->nalph - 1 :
		       size);
	} else {
		u32 *px = how == 1 ? lossless(w->alph + 1, w->nalph - 1, w->w,
					      w->h) : NULL;

		if (!px) {
			big_free(a, size);
			return NULL;
		}
		for (i = 0; i < size; i++)
			a[i] = (u8)(px[i] >> 8);
		big_free(px, size * 4);
	}
	how = w->alph[0] >> 2 & 3;
	for (y = 0; how && y < w->h; y++) {
		u8 *r = a + (u32)y * (u32)w->w, *t = r - w->w;

		for (x = 0; x < w->w; x++) {
			int p;

			if (!y)
				p = x ? r[x - 1] : 0;
			else if (!x)
				p = t[0];
			else
				p = how == 1 ? r[x - 1] : how == 2 ? t[x] :
				    clip(r[x - 1] + t[x] - t[x - 1]);
			r[x] = (u8)(r[x] + p);
		}
	}
	return a;
}

static int lossy(const struct webp *w, struct pic_out *o)
{
	struct vp8 *d = kcalloc(1, sizeof(*d));
	u8 *alpha = NULL, *rgba = NULL;
	int mx, my, x, y, ok = 0, cw = (w->w + 1) / 2, ch = (w->h + 1) / 2;
	u32 ysize, csize;

	if (!d)
		return 0;
	d->mw = (w->w + 15) / 16;
	d->mh = (w->h + 15) / 16;
	d->ys = d->mw * 16 + 32;
	d->cs = d->mw * 8 + 16;
	ysize = (u32)d->ys * (u32)(d->mh * 16 + 1);
	csize = (u32)d->cs * (u32)(d->mh * 8 + 1);
	d->bytes = ysize + csize * 2;
	d->mem = big_alloc(d->bytes);
	d->top = kcalloc((u32)d->mw, 9);
	d->topm = kcalloc((u32)d->mw, 4);
	d->mb = big_alloc((u32)d->mw * (u32)d->mh);
	rgba = kmalloc((u32)w->w * 4);
	if (!d->mem || !d->top || !d->topm || !d->mb || !rgba ||
	    !vp8_head(d, w->img, w->nimg))
		goto out;
	/* 129 to the left of everything and 127 above it. */
	memset(d->mem, 129, d->bytes);
	d->y = d->mem + d->ys + 16;
	d->u = d->mem + ysize + d->cs + 8;
	d->v = d->u + csize;
	memset(d->mem, 127, (u32)d->ys);
	memset(d->mem + ysize, 127, (u32)d->cs);
	memset(d->mem + ysize + csize, 127, (u32)d->cs);
	for (my = 0; my < d->mh && !work_beat(); my++) {
		struct bd *r = &d->part[my & (d->nparts - 1)];
		u8 *last = d->y + (my * 16 - 1) * d->ys + d->mw * 16;

		if (my)
			memset(last, last[-1], 4);
		memset(d->left, 0, sizeof(d->left));
		memset(d->leftm, B_DC, 4);
		for (mx = 0; mx < d->mw; mx++)
			vp8_mb(d, r, mx, my);
		if (r->over > 8 || d->h.over > 8) {
			my++;
			break;
		}
	}
	y = my * 16;			/* how far it got */
	d->mh = my;
	smooth(d);
	alpha = get_alpha(w);
	for (my = 0; my < w->h && my < y; my++) {
		const u8 *l = d->y + my * d->ys;
		int near = my >> 1, far = my & 1 ? near + 1 : near - 1;
		const u8 *u = d->u + near * d->cs, *v = d->v + near * d->cs;

		far = far < 0 ? 0 : far >= ch ? ch - 1 : far;
		if (far * 2 >= y)
			far = near;
		for (x = 0; x < w->w; x++) {
			int k = l[x] * 19077 >> 8;
			int cu = chroma(u, d->u + far * d->cs, x, cw - 1);
			int cv = chroma(v, d->v + far * d->cs, x, cw - 1);

			rgba[x * 4] = clip((k + (cv * 26149 >> 8) - 14234) >>
					   6);
			rgba[x * 4 + 1] = clip((k - (cu * 6419 >> 8) -
						(cv * 13320 >> 8) + 8708) >>
					       6);
			rgba[x * 4 + 2] = clip((k + (cu * 33050 >> 8) -
						17685) >> 6);
			rgba[x * 4 + 3] = alpha ? alpha[(u32)my * (u32)w->w +
							(u32)x] : 255;
		}
		pic_row(o, rgba);
	}
	ok = 1;
out:
	if (alpha)
		big_free(alpha, (u32)w->w * (u32)w->h);
	if (d->mem)
		big_free(d->mem, d->bytes);
	if (d->mb)
		big_free(d->mb, (u32)((w->w + 15) / 16) *
			 (u32)((w->h + 15) / 16));
	kfree(d->top);
	kfree(d->topm);
	kfree(rgba);
	kfree(d);
	return ok;
}

int webp_size(const u8 *s, u32 n, u32 *w, u32 *h)
{
	struct webp p;

	if (!webp_open(s, n, &p))
		return 0;
	*w = (u32)p.w;
	*h = (u32)p.h;
	return 1;
}

int webp_decode(const u8 *s, u32 n, struct pic_out *o)
{
	struct webp w;
	u32 *px, size;
	u8 *rgba;
	int x, y, solid;

	if (!webp_open(s, n, &w))
		return 0;
	if (!w.lossless)
		return lossy(&w, o);
	px = lossless(w.img + 5, w.nimg - 5, w.w, w.h);
	if (!px)
		return 0;
	size = (u32)w.w * (u32)w.h * 4;
	solid = !(w.img[4] >> 4 & 1);
	rgba = kmalloc((u32)w.w * 4);
	for (y = 0; rgba && y < w.h; y++) {
		for (x = 0; x < w.w; x++) {
			u32 v = px[y * w.w + x];

			rgba[x * 4] = (u8)(v >> 16);
			rgba[x * 4 + 1] = (u8)(v >> 8);
			rgba[x * 4 + 2] = (u8)v;
			rgba[x * 4 + 3] = solid ? 255 : (u8)(v >> 24);
		}
		pic_row(o, rgba);
	}
	big_free(px, size);
	kfree(rgba);
	return 1;
}
