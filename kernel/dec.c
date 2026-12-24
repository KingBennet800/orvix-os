/* Orvix OS - decimal numbers
 *
 * The kernel is built without floating point, and money and measurements
 * are written in tens anyway: 0.1 here is a tenth and not nearly one. The
 * Calculator and Sheet count with these. Twelve digits are kept, which is
 * what a desk calculator shows, and the last one is rounded.
 */
#include "dec.h"

#define TOP  1000000000000ll		/* 10^12, one past the largest m */
#define HALF 1000000			/* 10^6 */
#define E_MAX 99

static s64 ten(int n)
{
	s64 v = 1;

	while (n-- > 0)
		v *= 10;
	return v;
}

/* Any 64-bit m into the shape above. */
static struct dec norm(s64 m, int e)
{
	struct dec d = { 0, 0, 0 };
	int neg = m < 0, k = 0;

	if (neg)
		m = -m;
	while (k < 7 && m / ten(k) >= TOP)
		k++;
	if (k) {
		/* In one go: rounding digit by digit rounds twice. */
		m = (m + ten(k) / 2) / ten(k);
		e += k;
	}
	while (m && m % 10 == 0) {
		m /= 10;
		e++;
	}
	if (!m)
		return d;
	d.m = neg ? -m : m;
	d.e = e;
	if (e > E_MAX) {
		d.bad = 1;
	} else if (e < -E_MAX) {
		d.m = 0;
		d.e = 0;
	}
	return d;
}

static struct dec broken(void)
{
	struct dec d = { 0, 0, 1 };

	return d;
}

struct dec dec_int(int v)
{
	return norm(v, 0);
}

struct dec dec_add(struct dec a, struct dec b)
{
	s64 am, bm;
	int k;

	if (a.bad || b.bad)
		return broken();
	if (!a.m)
		return b;
	if (!b.m)
		return a;
	if (a.e < b.e) {
		struct dec t = a;

		a = b;
		b = t;
	}
	/* Bring the larger power down to the smaller one as far as 64 bits
	 * go; what is still between them then is past the last digit. */
	am = a.m;
	bm = b.m;
	k = a.e - b.e;
	while (k && am < TOP * 100000 && am > -TOP * 100000) {
		am *= 10;
		k--;
	}
	bm = k > 13 ? 0 : bm / ten(k);
	return norm(am + bm, b.e + k);
}

struct dec dec_sub(struct dec a, struct dec b)
{
	b.m = -b.m;
	return dec_add(a, b);
}

struct dec dec_mul(struct dec a, struct dec b)
{
	int neg = (a.m < 0) != (b.m < 0), e = a.e + b.e, j;
	u64 x, y, mid, hi, lo;

	if (a.bad || b.bad)
		return broken();
	x = (u64)(a.m < 0 ? -a.m : a.m);
	y = (u64)(b.m < 0 ? -b.m : b.m);
	/* Twenty-four digits, in two halves of twelve. */
	mid = (x / HALF) * (y % HALF) + (x % HALF) * (y / HALF);
	lo = (x % HALF) * (y % HALF) + (mid % HALF) * HALF;
	hi = (x / HALF) * (y / HALF) + mid / HALF + lo / TOP;
	lo %= TOP;
	if (hi) {
		/* Seventeen of them are plenty to round from. */
		for (j = 12; j > 5 && hi * (u64)ten(j) >= 100000 * (u64)TOP;)
			j--;
		while (j && hi >= (u64)ten(17 - j))
			j--;
		lo = hi * (u64)ten(j) + lo / (u64)ten(12 - j);
		e += 12 - j;
	}
	return norm(neg ? -(s64)lo : (s64)lo, e);
}

struct dec dec_div(struct dec a, struct dec b)
{
	int neg = (a.m < 0) != (b.m < 0), e = a.e - b.e;
	u64 x, y, q, r;

	if (a.bad || b.bad || !b.m)
		return broken();
	x = (u64)(a.m < 0 ? -a.m : a.m);
	y = (u64)(b.m < 0 ? -b.m : b.m);
	/* By hand, a digit at a time, until there are enough. */
	q = x / y;
	r = x % y;
	while (r && q < 1000 * (u64)TOP) {
		r *= 10;
		q = q * 10 + r / y;
		r %= y;
		e--;
	}
	/* Something is left over: never exactly half. */
	return norm((neg ? -1 : 1) * (s64)(q * 10 + (r != 0)), e - 1);
}

struct dec dec_round(struct dec a, int places)
{
	int k = -a.e - places;
	s64 m = a.m < 0 ? -a.m : a.m;

	if (a.bad || k <= 0)
		return a;
	m = k > 13 ? 0 : (m + ten(k) / 2) / ten(k);
	return norm(a.m < 0 ? -m : m, -places);
}

int dec_cmp(struct dec a, struct dec b)
{
	struct dec d = dec_sub(a, b);

	return d.m < 0 ? -1 : d.m > 0;
}

const char *dec_parse(const char *s, struct dec *out)
{
	const char *p = s;
	s64 m = 0;
	int e = 0, n = 0, dot = 0;

	for (; (*p >= '0' && *p <= '9') || (*p == '.' && !dot); p++) {
		if (*p == '.') {
			dot = 1;
			continue;
		}
		n++;
		if (m < TOP * 10000) {
			m = m * 10 + (*p - '0');
			e -= dot;
		} else {
			e += !dot;	/* too small a digit to matter */
		}
	}
	if (!n) {
		*out = dec_int(0);
		return s;
	}
	*out = norm(m, e);
	return p;
}

void dec_text(struct dec a, char *out)
{
	char d[24];
	s64 m;
	int n = 0, i, at;

	if (a.bad) {
		strcpy(out, "Error");
		return;
	}
	/* Twelve places after the point are as good as it gets, unless the
	 * number is so small that nothing would be left of it. */
	if (a.e < -12 && a.m) {
		struct dec r = dec_round(a, 12);

		if (r.m >= 100000 || r.m <= -100000)
			a = r;
	}
	m = a.m < 0 ? -a.m : a.m;
	if (a.m < 0)
		*out++ = '-';
	do
		d[n++] = (char)('0' + (int)(m % 10));
	while ((m /= 10) != 0);
	at = n + a.e;			/* digits before the point */

	if (at > 15 || (a.e < -12 && at <= 0)) {	/* 1.5e20 */
		*out++ = d[n - 1];
		if (n > 1)
			*out++ = '.';
		for (i = n - 2; i >= 0; i--)
			*out++ = d[i];
		snprintf(out, 8, "e%d", at - 1);
		return;
	}
	if (at <= 0) {
		*out++ = '0';
		*out++ = '.';
		for (i = at; i < 0; i++)
			*out++ = '0';
	}
	for (i = n - 1; i >= 0; i--) {
		*out++ = d[i];
		if (n - i == at && i)
			*out++ = '.';
	}
	for (i = 0; i < a.e; i++)
		*out++ = '0';
	*out = '\0';
}

void dec_fit(struct dec a, char *out, int room)
{
	int places;

	dec_text(a, out);
	for (places = 11; (int)strlen(out) > room && places >= 0; places--)
		dec_text(dec_round(a, places), out);
	if ((int)strlen(out) > room) {
		for (places = 0; places < room && places < DEC_TEXT - 1;)
			out[places++] = '#';
		out[places] = '\0';
	}
}
