/* See kit.h. */
#include "kit.h"

const struct ox_api *ox;
int W, H, mx, my, GX, GY, GS, KX, KY, KS = 256;
char kb[256];

/* ------------------------------------------------------------------ *
 * What gcc wants for 64 bits, and there is no libgcc for
 * ------------------------------------------------------------------ */
static u64 udiv(u64 a, u64 b, u64 *rest)
{
	u64 q = 0, r = 0;
	int i = 63;

	if (!b)
		b = 1;
	if (!(a >> 32) && !(b >> 32)) {
		*rest = (u32)a % (u32)b;
		return (u32)a / (u32)b;
	}
	if (!(b >> 32)) {		/* twice what the machine can */
		u32 hi = (u32)(a >> 32), lo = (u32)a, d = (u32)b, qh, ql, m;

		qh = hi / d;
		m = hi % d;
		__asm__("divl %4" : "=a"(ql), "=d"(m)
			: "0"(lo), "1"(m), "rm"(d));
		*rest = m;
		return (u64)qh << 32 | ql;
	}
	for (; i >= 0; i--) {
		r = r << 1 | (a >> i & 1);
		if (r >= b) {
			r -= b;
			q |= 1ull << i;
		}
	}
	*rest = r;
	return q;
}

u64 __udivdi3(u64 a, u64 b) { u64 r; return udiv(a, b, &r); }
u64 __umoddi3(u64 a, u64 b) { u64 r; udiv(a, b, &r); return r; }
u64 __udivmoddi4(u64 a, u64 b, u64 *left)
{
	u64 r, q = udiv(a, b, &r);

	if (left)
		*left = r;
	return q;
}

i64 __divdi3(i64 a, i64 b)
{
	u64 r, q = udiv(a < 0 ? -(u64)a : (u64)a, b < 0 ? -(u64)b : (u64)b, &r);

	return (a < 0) != (b < 0) ? -(i64)q : (i64)q;
}

i64 __moddi3(i64 a, i64 b)
{
	u64 r;

	udiv(a < 0 ? -(u64)a : (u64)a, b < 0 ? -(u64)b : (u64)b, &r);
	return a < 0 ? -(i64)r : (i64)r;
}
i64 __divmoddi4(i64 a, i64 b, i64 *left)
{
	i64 q = __divdi3(a, b);

	*left = a - q * b;
	return q;
}

/* ------------------------------------------------------------------ *
 * Numbers
 * ------------------------------------------------------------------ */
int rnd(int n)               { return n > 1 ? (int)(ox->random() % (u32)n) : 0; }
int absi(int v)              { return v < 0 ? -v : v; }
int clamp(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
int sgn(int v)               { return (v > 0) - (v < 0); }

int sn(int a)
{
	static const short q[65] = { 0, 402, 804, 1205, 1606, 2006, 2404, 2801,
	3196, 3590, 3981, 4370, 4756, 5139, 5520, 5897, 6270, 6639, 7005, 7366,
	7723, 8076, 8423, 8765, 9102, 9434, 9760, 10080, 10394, 10702, 11003,
	11297, 11585, 11866, 12140, 12406, 12665, 12916, 13160, 13395, 13623,
	13842, 14053, 14256, 14449, 14635, 14811, 14978, 15137, 15286, 15426,
	15557, 15679, 15791, 15893, 15986, 16069, 16143, 16207, 16261, 16305,
	16340, 16364, 16379, 16384 };
	int h, i, v;

	a &= 1023;
	h = a & 511;
	if (h > 256)
		h = 512 - h;
	i = h >> 2;
	v = i == 64 ? q[64] : q[i] + (q[i + 1] - q[i]) * (h & 3) / 4;
	return a & 512 ? -v : v;
}

int cs(int a) { return sn(a + 256); }

int angle(int y, int x)
{
	int ax = absi(x), ay = absi(y), t, a;

	if (!ax && !ay)
		return 0;
	while (ax > 100000 || ay > 100000)
		ax >>= 1, ay >>= 1;
	t = ax > ay ? ay * 1024 / ax : ax * 1024 / ay;
	/* atan t is near enough t * (45 + 15.6 * (1 - t)) degrees */
	a = t * (128 * 1024 + 44 * (1024 - t)) / 1024 / 1024;
	if (ay > ax)
		a = 256 - a;
	if (x < 0)
		a = 512 - a;
	return (y < 0 ? 1024 - a : a) & 1023;
}

u32 root(u32 v)
{
	u32 r = 0, b = 1u << 30;

	while (b > v)
		b >>= 2;
	for (; b; b >>= 2)
		if (v >= r + b) {
			v -= r + b;
			r = (r >> 1) + b;
		} else {
			r >>= 1;
		}
	return r;
}

/* ---- with a point ---- */
#define BAD(a) ((a) >= FX_BAD || (a) <= -FX_BAD)

fx fmul(fx a, fx b)
{
	u64 x = a < 0 ? -(u64)a : (u64)a, y = b < 0 ? -(u64)b : (u64)b, r, m;
	u64 xh = x >> 32, xl = (u32)x, yh = y >> 32, yl = (u32)y;

	if (BAD(a) || BAD(b))
		return FX_BAD;
	m = xh * yl + xl * yh;
	if (xh * yh >> 21 || m >> 53)
		return FX_BAD;
	r = (xl * yl >> 24) + (m << 8) + (xh * yh << 40);
	if (r >= (u64)FX_BAD)
		return FX_BAD;
	return (a < 0) != (b < 0) ? -(fx)r : (fx)r;
}

fx fdiv(fx a, fx b)
{
	u64 x = a < 0 ? -(u64)a : (u64)a, y = b < 0 ? -(u64)b : (u64)b, q, r;
	int i;

	if (BAD(a) || BAD(b) || !b)
		return FX_BAD;
	q = udiv(x, y, &r);
	if (q >> 37)
		return FX_BAD;
	for (i = 0; i < 24; i++) {
		r <<= 1;
		q <<= 1;
		if (r >= y) {
			r -= y;
			q |= 1;
		}
	}
	return (a < 0) != (b < 0) ? -(fx)q : (fx)q;
}

fx froot(fx a)
{
	fx g, n;
	int i;

	if (a < 0 || BAD(a))
		return FX_BAD;
	if (!a)
		return 0;
	for (g = FX(1); fmul(g, g) < a && g < FX(1 << 20); g <<= 1)
		;
	for (i = 0; i < 40; i++) {
		n = (g + fdiv(a, g)) / 2;
		if (n == g || n - g == 1)
			break;
		g = n;
	}
	return g;
}

fx fsin(fx a)
{
	fx s, t, x2;
	int i;

	if (BAD(a))
		return FX_BAD;
	a %= 2 * FX_PI;
	if (a > FX_PI)
		a -= 2 * FX_PI;
	if (a < -FX_PI)
		a += 2 * FX_PI;
	if (a > FX_PI / 2)
		a = FX_PI - a;
	if (a < -FX_PI / 2)
		a = -FX_PI - a;
	s = t = a;
	x2 = fmul(a, a);
	for (i = 2; i < 16; i += 2) {
		t = -fmul(t, x2) / (i * (i + 1));
		s += t;
	}
	return s;
}

fx fcos(fx a) { return BAD(a) ? FX_BAD : fsin(a % (2 * FX_PI) + FX_PI / 2); }

fx fatan(fx a)
{
	fx s, t, x2;
	int i, k;

	if (BAD(a))
		return FX_BAD;
	if (a < 0)
		return -fatan(-a);
	if (a > FX(1))
		return FX_PI / 2 - fatan(fdiv(FX(1), a));
	for (k = 0; k < 3; k++)		/* halve it until it is small */
		a = fdiv(a, FX(1) + froot(FX(1) + fmul(a, a)));
	s = t = a;
	x2 = fmul(a, a);
	for (i = 3; i < 15; i += 2) {
		t = -fmul(t, x2);
		s += t / i;
	}
	return s * 8;
}

#define LN2 11629080LL

fx fln(fx a)
{
	fx y, t, s, y2;
	int k = 0, i;

	if (a <= 0 || BAD(a))
		return FX_BAD;
	while (a >= FX(3) / 2)
		a >>= 1, k++;
	while (a < FX(3) / 4)
		a <<= 1, k--;
	y = fdiv(a - FX(1), a + FX(1));
	y2 = fmul(y, y);
	for (s = t = y, i = 3; i < 21; i += 2) {
		t = fmul(t, y2);
		s += t / i;
	}
	return s * 2 + k * LN2;
}

fx fexp(fx a)
{
	fx s = FX(1), t = FX(1);
	int k, i;

	if (BAD(a) || a > FX(25))
		return FX_BAD;
	if (a < FX(-18))
		return 0;
	k = (int)(a / LN2);
	a -= k * LN2;
	for (i = 1; i < 16; i++) {
		t = fmul(t, a) / i;
		s += t;
	}
	return k >= 0 ? s << k : s >> -k;
}

fx fpow(fx a, fx b)
{
	int n = (int)(b >> 24), i, m = absi(n);
	fx r = FX(1), x = a;

	if (BAD(a) || BAD(b))
		return FX_BAD;
	if (!(b & 0xffffff) && m <= 4096) {
		for (i = m; i; i >>= 1) {
			if (i & 1)
				r = fmul(r, x);
			if (i > 1)
				x = fmul(x, x);
		}
		return n < 0 ? fdiv(FX(1), r) : r;
	}
	return a ? fexp(fmul(b, fln(a))) : 0;
}

fx fread(const char *s, const char **end)
{
	fx v = 0;
	i64 part = 0, by = 1;
	int minus = *s == '-';

	for (s += minus; *s >= '0' && *s <= '9'; s++)
		v = v < FX(1) << 32 ? v * 10 + FX(*s - '0') : v;
	if (*s == '.')
		for (s++; *s >= '0' && *s <= '9'; s++)
			if (by < 1000000000) {
				part = part * 10 + *s - '0';
				by *= 10;
			}
	v += (part << 24) / by;
	if (end)
		*end = s;
	return minus ? -v : v;
}

static char *next(void)
{
	static char b[8][40];
	static int at;

	return b[at = (at + 1) & 7];
}

static char *whole(char *b, u64 v)	/* with commas; from the end back */
{
	int n = 0;

	do {
		if (n && n % 3 == 0)
			*--b = ',';
		*--b = (char)('0' + (int)(v % 10));
		v /= 10;
		n++;
	} while (v);
	return b;
}

char *fstr(fx v, int places)
{
	char *b = next(), *e = b + 28, *s;
	int minus = v < 0, i, n = 0;
	u64 x = minus ? -(u64)v : (u64)v, ten = 1, part;

	if (BAD(v)) {
		memcpy(b, "no number", 10);
		return b;
	}
	for (i = 0; i < places; i++)
		ten *= 10;
	part = ((x & 0xffffff) * ten * 2 + 0x1000000) >> 25;
	x >>= 24;
	if (part >= ten) {
		part -= ten;
		x++;
	}
	s = whole(e, x);
	if (minus && (x || part))
		*--s = '-';
	for (i = places; i--; part /= 10) {
		int d = (int)(part % 10);

		if (d && !n)
			n = i + 1;
		e[1 + i] = (char)('0' + d);
	}
	*e = '.';
	e[n ? n + 1 : 0] = 0;
	return s;
}

char *money(i64 c)
{
	char *b = next(), *e = b + 34, *s;
	u64 x = c < 0 ? -(u64)c : (u64)c;

	e[3] = 0;
	e[2] = (char)('0' + (int)(x % 10));
	e[1] = (char)('0' + (int)(x / 10 % 10));
	e[0] = '.';
	s = whole(e, x / 100);
	if (c < 0)
		*--s = '-';
	return s;
}

/* ------------------------------------------------------------------ *
 * Days
 * ------------------------------------------------------------------ */
const char *const month_name[13] = { "", "January", "February", "March",
	"April", "May", "June", "July", "August", "September", "October",
	"November", "December" };
const char *const day_name[7] = { "Monday", "Tuesday", "Wednesday",
	"Thursday", "Friday", "Saturday", "Sunday" };

int day_no(int y, int m, int d)
{
	if (m < 3)
		y--, m += 12;
	return 365 * y + y / 4 - y / 100 + y / 400 + (153 * (m - 3) + 2) / 5 +
	       d - 1;
}

void day_of(int n, int *y, int *m, int *d)
{
	int e = n / 146097, r = n % 146097, c, q, a;

	c = MIN(r / 36524, 3);
	r -= c * 36524;
	q = r / 1461;
	r -= q * 1461;
	a = MIN(r / 365, 3);
	r -= a * 365;
	*y = e * 400 + c * 100 + q * 4 + a;
	*m = (5 * r + 2) / 153;
	*d = r - (153 * *m + 2) / 5 + 1;
	*m += 3;
	if (*m > 12)
		*m -= 12, ++*y;
}

int weekday(int n) { return (n + 2) % 7; }

int month_len(int y, int m)
{
	return m == 2 ? 28 + ((y % 4 == 0 && y % 100) || y % 400 == 0) :
	       30 + (m + (m > 7)) % 2;
}

int today(void)
{
	struct ox_time t;

	ox->clock(&t);
	return day_no(t.year, clamp(t.month, 1, 12), clamp(t.day, 1, 31));
}

/* ------------------------------------------------------------------ *
 * Keeping things
 * ------------------------------------------------------------------ */
int load(const char *name, void *to, int size)
{
	u8 *b = ox->alloc(size + 1);
	int n = b ? ox->read(name, b, size + 1) : -1;

	if (n == size)
		memcpy(to, b, (unsigned)size);
	ox->free(b);
	return n == size;
}

void save(const char *name, const void *from, int size)
{
	ox->write(name, from, size);
}

int best(int score)
{
	static int most, known;

	if (!known)
		known = load("best", &most, sizeof(most)) + 1;
	if (score > most) {
		most = score;
		save("best", &most, sizeof(most));
	}
	return most;
}

/* ------------------------------------------------------------------ *
 * Drawing
 * ------------------------------------------------------------------ */
int para(int x, int y, int w, const char *s, int font, u32 c)
{
	char b[200];
	int at = y, high = ox->text_h(font) + 3;

	while (*s) {
		int n = 0, fit = 0;

		while (s[n] && s[n] != '\n' && n < (int)sizeof(b) - 1) {
			b[n] = s[n];
			b[++n] = 0;
			if (s[n] && s[n] != ' ' && s[n] != '\n')
				continue;
			if (ox->text_w(b, font) > w && fit)
				break;
			fit = n;
		}
		if (!fit && s[0] != '\n')
			fit = n;
		b[fit] = 0;
		if (fit)
			ox->text(x, at, b, font, c);
		at += high;
		s += fit;
		if (*s == '\n')
			s++;
		else
			while (*s == ' ')
				s++;
	}
	return at - y;
}

void poly(const int *p, int n, u32 c)
{
	int lo = p[1], hi = p[1], i, j, y, x[16], k;

	for (i = 1; i < n; i++) {
		lo = MIN(lo, p[i * 2 + 1]);
		hi = MAX(hi, p[i * 2 + 1]);
	}
	for (y = MAX(lo, 0); y < hi && y < H; y++) {
		for (i = k = 0; i < n && k < 16; i++) {
			const int *a = p + i * 2, *b = p + (i + 1) % n * 2;

			if ((a[1] <= y) == (b[1] <= y))
				continue;
			x[k++] = a[0] + (b[0] - a[0]) * (2 * (y - a[1]) + 1) /
				 (2 * (b[1] - a[1]));
		}
		for (i = 1; i < k; i++)
			for (j = i; j && x[j] < x[j - 1]; j--) {
				int t = x[j];

				x[j] = x[j - 1];
				x[j - 1] = t;
			}
		for (i = 0; i + 1 < k; i += 2)
			if (x[i + 1] > x[i])
				box(x[i], y, x[i + 1] - x[i], 1, c);
	}
	/* The edges once more, because lines are smooth. */
	for (i = 0; i < n; i++)
		line(p[i * 2], p[i * 2 + 1], p[(i + 1) % n * 2],
		     p[(i + 1) % n * 2 + 1], 1, c);
}

void tri(int a, int b, int c, int d, int e, int f, u32 k)
{
	const int p[6] = { a, b, c, d, e, f };

	poly(p, 3, k);
}

u32 mix(u32 a, u32 b, int t)
{
	u32 s = (u32)(256 - t), v = (u32)t;

	return (((a & 0xff00ff) * s + (b & 0xff00ff) * v) >> 8 & 0xff00ff) |
	       (((a & 0xff00) * s + (b & 0xff00) * v) >> 8 & 0xff00);
}

u32 hsv(int h, int s, int v)
{
	int f, p, q, t;

	h = (h % 360 + 360) % 360;
	f = h % 60;
	p = v * (255 - s) / 255;
	q = v * (255 - s * f / 60) / 255;
	t = v * (255 - s * (60 - f) / 60) / 255;
	switch (h / 60) {
	case 0:  return RGB(v, t, p);
	case 1:  return RGB(q, v, p);
	case 2:  return RGB(p, v, t);
	case 3:  return RGB(p, q, v);
	case 4:  return RGB(t, p, v);
	default: return RGB(v, p, q);
	}
}

u32 ink_on(u32 c)
{
	return (c >> 16) * 30 + (c >> 8 & 255) * 59 + (c & 255) * 11 > 14500 ?
	       0x16161c : 0xffffff;
}

/* ------------------------------------------------------------------ *
 * Things to press
 * ------------------------------------------------------------------ */
static struct { int id, x, y, w, h, s, n; } spot[640];
static int spots;

void zone(int id, int x, int y, int w, int h)
{
	if (spots < LEN(spot))
		spot[spots++] = (typeof(spot[0])){ id, x, y, w, h, 0, 0 };
}

void btn(int id, int x, int y, int w, int h, const char *s, int style)
{
	ox->button(x, y, w, h, s, style, id != 0);
	if (id)
		zone(id, x, y, w, h);
}

int chip(int id, int x, int y, const char *s, int on)
{
	int w = ox->text_w(s, F_TEXT) + 26;

	btn(id, x, y, w, 30, s, on ? OX_BTN_PRIMARY : OX_BTN_NORMAL);
	return x + w + 6;
}

void grid(int id, int cols, int rows, int top, int bottom)
{
	GS = MIN((W - 32) / cols, (bottom - top) / rows);
	if (GS < 4)
		GS = 4;
	GX = (W - GS * cols) / 2;
	GY = top + (bottom - top - GS * rows) / 2;
	if (id && spots < LEN(spot))
		spot[spots++] = (typeof(spot[0])){ id, GX, GY, GS * cols,
						   GS * rows, GS, cols };
}

void stage(int w, int h, u32 back)
{
	KS = MIN(W * 256 / w, H * 256 / h);
	KX = (W - w * KS / 256) / 2;
	KY = (H - h * KS / 256) / 2;
	box(0, 0, W, H, back);
}

static int found(int x, int y)
{
	int i;

	for (i = spots; i--; )
		if (x >= spot[i].x && x < spot[i].x + spot[i].w &&
		    y >= spot[i].y && y < spot[i].y + spot[i].h)
			return spot[i].s ? spot[i].id + (y - spot[i].y) /
			       spot[i].s * spot[i].n + (x - spot[i].x) /
			       spot[i].s : spot[i].id;
	return 0;
}

void ended(const char *title, const char *sub)
{
	int w = MAX(ox->text_w(title, F_TITLE), ox->text_w(sub, F_TEXT)) + 56;
	int x, y = H / 2 - 66;

	w = MAX(w, 200);
	x = (W - w) / 2;
	spots = 0;			/* nothing under it works */
	zone(' ', 0, 0, W, H);
	abox(x - 1, y + 3, w + 2, 134, 17, 0, 60);
	rbox(x, y, w, 132, 16, C_BACK);
	ring(x, y, w, 132, 16, C_LINE, 1);
	ox->text(W / 2 - ox->text_w(title, F_TITLE) / 2, y + 18, title, F_TITLE,
		 C_TEXT);
	ox->text(W / 2 - ox->text_w(sub, F_TEXT) / 2, y + 50, sub, F_TEXT,
		 C_TEXT2);
	btn('n', W / 2 - 60, y + 84, 120, 32, "Play again", OX_BTN_PRIMARY);
}

void strlcpy(char *to, const char *from, int room)
{
	int i;

	for (i = 0; i < room - 1 && from[i]; i++)
		to[i] = from[i];
	to[i] = 0;
}

void strlcat(char *to, const char *from, int room)
{
	int n = (int)strlen(to);

	strlcpy(to + n, from, room - n);
}

int edit(char *s, int room, int k)
{
	int n = (int)strlen(s);

	if (k == '\b' && n)
		s[n - 1] = 0;
	else if (k >= ' ' && k < 127 && n < room - 1)
		s[n] = (char)k, s[n + 1] = 0;
	else
		return k == '\b';
	redraw();
	return 1;
}

void field(int id, int x, int y, int w, const char *s, const char *empty,
	   int on)
{
	int tw;

	while (*s && ox->text_w(s, F_TEXT) > w - 28)	/* the end of it */
		s++;
	tw = ox->text_w(s, F_TEXT);
	rbox(x, y, w, 34, 10, C_FIELD);
	ring(x, y, w, 34, 10, on ? C_ACC : C_LINE, 1);
	ox->text(x + 12, y + 8, *s ? s : empty, F_TEXT, *s ? C_TEXT : C_TEXT3);
	if (on)
		box(x + 13 + tw, y + 8, 2, 18, C_ACC);
	if (id)
		zone(id, x, y, w, 34);
}

/* ------------------------------------------------------------------ *
 * Cards and dice
 * ------------------------------------------------------------------ */
void suit(int x, int y, int z, int s, u32 c)
{
	int r = z / 4;

	switch (s) {
	case 0:				/* spades */
		disc(x - r, y + r / 2, r, c);
		disc(x + r, y + r / 2, r, c);
		tri(x, y - z / 2, x - r * 2 + 1, y + r / 3, x + r * 2 - 1,
		    y + r / 3, c);
		tri(x, y, x - r, y + z / 2, x + r, y + z / 2, c);
		break;
	case 1:				/* hearts */
		disc(x - r, y - r / 2, r, c);
		disc(x + r, y - r / 2, r, c);
		tri(x - r * 2 + 1, y - r / 4, x + r * 2 - 1, y - r / 4, x,
		    y + z / 2, c);
		break;
	case 2:				/* clubs */
		disc(x, y - r, r, c);
		disc(x - r, y + r / 2, r, c);
		disc(x + r, y + r / 2, r, c);
		tri(x, y - r, x - r, y + z / 2, x + r, y + z / 2, c);
		break;
	default:			/* diamonds */
		tri(x, y - z / 2, x - z * 3 / 8, y, x + z * 3 / 8, y, c);
		tri(x, y + z / 2, x - z * 3 / 8, y, x + z * 3 / 8, y, c);
	}
}

void card(int x, int y, int w, int h, int c)
{
	static const char *const rank[13] = { "A", "2", "3", "4", "5", "6",
		"7", "8", "9", "10", "J", "Q", "K" };
	u32 ink = c >= 0 && c / 13 % 2 ? 0xc8283c : 0x1c1c24;
	int i;

	if (c == -2) {
		abox(x, y, w, h, 7, 0x808088, 40);
		ring(x, y, w, h, 7, C_LINE, 1);
		return;
	}
	rbox(x, y, w, h, 7, c < 0 ? C_FILL : 0xfdfdfb);
	ring(x, y, w, h, 7, c < 0 ? 0xffffff : 0xb8b8c0, 1);
	if (c < 0) {
		for (i = 0; i < 3; i++)	/* the mark of Orvix */
			abox(x + w / 2 - w / 4, y + h / 2 - 8 + i * 7,
			     i == 1 ? w / 4 : w / 2, 3, 1, 0xffffff, 200);
		return;
	}
	ox->text(x + 5, y + 3, rank[c % 13], F_BOLD, ink);
	i = ox->text_w(rank[c % 13], F_BOLD);
	suit(x + 5 + i + 10, y + 14, 14, c / 13, ink);
	suit(x + w / 2, y + h * 5 / 8, MIN(w, h) / 2, c / 13, ink);
}

void shuffle(u8 *a, int n)
{
	while (n > 1) {
		int k = rnd(n--);
		u8 t = a[n];

		a[n] = a[k];
		a[k] = t;
	}
}

void deck(u8 *a, int n)
{
	int i;

	for (i = 0; i < n; i++)
		a[i] = (u8)i;
	shuffle(a, n);
}

void die(int x, int y, int s, int n, int on)
{
	int a = s / 4, m = s / 2, b = s - a, r = MAX(s / 11, 2);
	u32 c = on ? 0xffffff : 0x26262e;

	rbox(x, y, s, s, s / 5, on ? C_FILL : 0xfafafa);
	ring(x, y, s, s, s / 5, on ? C_FILL : 0xb8b8c0, 1);
	if (n & 1)
		disc(x + m, y + m, r, c);
	if (n > 1) {
		disc(x + a, y + b, r, c);
		disc(x + b, y + a, r, c);
	}
	if (n > 3) {
		disc(x + a, y + a, r, c);
		disc(x + b, y + b, r, c);
	}
	if (n == 6) {
		disc(x + a, y + m, r, c);
		disc(x + b, y + m, r, c);
	}
}

/* ------------------------------------------------------------------ *
 * Sound
 * ------------------------------------------------------------------ */
#define RATE 22050
#define AHEAD 1500

static struct voice {
	int kind, left, all, loud;
	u32 at, step;			/* 16 bits of the turn on top */
	int low;
} voice[12];
static u32 dust = 0x1234567;

void play_hz(int hz, int kind, int loud, int ms)
{
	struct voice *v = voice, *q;

	for (q = voice; q < voice + LEN(voice); q++) {
		if (!q->left) {
			v = q;
			break;
		}
		if (q->left < v->left)
			v = q;
	}
	v->kind = kind;
	v->loud = loud;
	v->all = v->left = ms * RATE / 1000 + 1;
	v->at = 0;
	v->step = (u32)((u64)(u32)hz * 4294967296ull / (RATE * 1000ull));
	v->low = 0;
}

void play(int note, int kind, int loud, int ms)
{
	static const int top[12] = { 8372018, 8869844, 9397273, 9956063,
		10548082, 11175303, 11839822, 12543854, 13289750, 14080000,
		14917240, 15804266 };	/* thousandths of a Hz, from C9 */
	int o;

	note = clamp(note, 0, 119);
	o = 9 - note / 12;
	play_hz(top[note % 12] >> o, kind, loud, ms);
}

void hush(void) { memset(voice, 0, sizeof(voice)); }

int singing(void)
{
	int i, n = 0;

	for (i = 0; i < LEN(voice); i++)
		n += voice[i].left > 0;
	return n;
}

static int one(struct voice *v)
{
	int p = (int)(v->at >> 16), s, gone = v->all - v->left, e;

	v->at += v->step;
	switch (v->kind) {
	case SINE:     s = sn(p >> 6) * 2; break;
	case TRIANGLE: s = (p < 32768 ? p : 65535 - p) * 2 - 32768; break;
	case SQUARE:   s = p < 32768 ? 15000 : -15000; break;
	case SAW:      s = (p - 32768) / 2; break;
	case PLUCK:    s = sn(p >> 6) + sn(p >> 5) / 2 + sn(p * 3 >> 6) / 4;
		       break;
	case KICK:
		v->step -= v->step >> 11;
		s = sn(p >> 6) * 2;
		break;
	default:
		dust ^= dust << 13;
		dust ^= dust >> 17;
		dust ^= dust << 5;
		s = (int)(dust & 0xffff) - 32768;
		if (v->kind == HAT) {
			e = s;
			s = (s - v->low) / 2;
			v->low = e;
		} else if (v->kind == NOISE) {
			v->low += (s - v->low) / 8;
			s = v->low;
		} else {		/* a snare has a note in it */
			s = s / 2 + sn(p >> 6);
		}
	}
	e = v->kind == SINE || v->kind == TRIANGLE || v->kind == SQUARE ||
	    v->kind == SAW || v->kind == NOISE ?
	    MIN(256, v->left / 6) :	/* holds, and then lets go */
	    (int)((u32)(v->left >> 3) * 256 / (u32)((v->all >> 3) + 1));
	if (v->kind >= PLUCK && v->kind != NOISE)
		e = e * e >> 8;
	if (gone < 64)			/* no click at the start */
		e = e * gone >> 6;
	v->left--;
	return s / 256 * e * v->loud >> 8;
}

void sing(void)
{
	static short b[2 * 512];
	int wait = ox->sound(b, 0, RATE), i, k, n;

	if (wait < 0)
		return;
	while (wait < AHEAD && singing()) {
		n = MIN(512, AHEAD - wait);
		for (i = 0; i < n; i++) {
			int s = 0;

			for (k = 0; k < LEN(voice); k++)
				if (voice[k].left)
					s += one(&voice[k]);
			b[i * 2] = b[i * 2 + 1] = (short)clamp(s, -32000,
							       32000);
		}
		ox->sound(b, n, RATE);
		wait += n;
	}
}

/* ------------------------------------------------------------------ *
 * Between Orvix and the application
 * ------------------------------------------------------------------ */
static u8 is_held[0x130];

int held(int k) { return k >= 0 && k < 0x130 && is_held[k]; }

static void k_draw(void)
{
	ox->size(&W, &H);
	spots = 0;
	kit.draw();
}

static void k_act(int k)
{
	ox->size(&W, &H);
	kit.act(k);
}

static void k_press(int k, int down)
{
	if (!k) {
		memset(is_held, 0, sizeof(is_held));
		return;
	}
	if (k < 0x130)
		is_held[k] = (u8)down;
	if (down && kit.act)
		k_act(k);
}

static void k_click(int x, int y, int down, int twice)
{
	int id;

	(void)twice;
	ox->size(&W, &H);
	mx = x;
	my = y;
	if (!down) {
		if (kit.up)
			kit.up(x, y);
		return;
	}
	id = found(x, y);
	if (id && kit.act)
		kit.act(id);
	else if (kit.down)
		kit.down(x, y);
}

static void k_drag(int x, int y)
{
	mx = x;
	my = y;
	if (kit.move)
		kit.move(x, y);
}

static void k_tick(void)
{
	ox->size(&W, &H);
	kit.every();
}

void ox_main(const struct ox_api *api)
{
	static struct ox_app app;

	ox = api;
	W = kit.w;
	H = kit.h;
	app.title = kit.title;
	app.w = kit.w;
	app.h = kit.h;
	app.min_w = kit.min_w ? kit.min_w : kit.w * 3 / 4;
	app.min_h = kit.min_h ? kit.min_h : kit.h * 3 / 4;
	app.tick_ms = kit.tick;
	app.draw = k_draw;
	app.click = k_click;
	app.drag = k_drag;
	app.tick = kit.every ? k_tick : 0;
	app.wheel = kit.wheel;
	app.closed = kit.closed;
	if (kit.hold)
		app.press = k_press;
	else if (kit.act)
		app.key = k_act;
	if (kit.start)
		kit.start();
	ox->open(&app);
}
