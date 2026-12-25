/* QR codes: bytes, level M, versions 1 to 6. */
#include "kit.h"

static char text[110] = "https://orvix.bennettholland.com";
static u8 m[41][41], fixed[41][41];		/* dark; and not for data */
static int n;
static u8 gexp[512], glog[256];

static const struct { u8 all, ec, blocks; } ver[7] = { { 0, 0, 0 }, { 26, 10, 1 },
	{ 44, 16, 1 }, { 70, 26, 1 }, { 100, 18, 2 }, { 134, 24, 2 }, { 172, 16,
	4 } };

static void set(int r, int c, int v)
{
	if (r >= 0 && c >= 0 && r < n && c < n)
		m[r][c] = (u8)v, fixed[r][c] = 1;
}

static int masked(int k, int r, int c)
{
	switch (k) {
	case 0: return (r + c) % 2 == 0;
	case 1: return r % 2 == 0;
	case 2: return c % 3 == 0;
	case 3: return (r + c) % 3 == 0;
	case 4: return (r / 2 + c / 3) % 2 == 0;
	case 5: return r * c % 2 + r * c % 3 == 0;
	case 6: return (r * c % 2 + r * c % 3) % 2 == 0;
	default: return ((r + c) % 2 + r * c % 3) % 2 == 0;
	}
}

static int ugly(void)				/* how hard to read */
{
	int r, c, k, bad = 0, dark = 0;

	for (r = 0; r < n; r++)
		for (k = 0; k < 2; k++) {
			int run = 0, last = -1;

			for (c = 0; c < n; c++) {
				int v = k ? m[c][r] : m[r][c];

				run = v == last ? run + 1 : 1;
				last = v;
				bad += run == 5 ? 3 : run > 5;
				if (!k)
					dark += v;
			}
		}
	for (r = 0; r < n - 1; r++)
		for (c = 0; c < n - 1; c++)
			if (m[r][c] == m[r + 1][c] && m[r][c] == m[r][c + 1] &&
			    m[r][c] == m[r + 1][c + 1])
				bad += 3;
	return bad + absi(dark * 20 / (n * n) - 10) * 10;
}

static void format(int mask)
{
	int d = 0 << 3 | mask, v = d << 10, i;	/* 00 is level M */

	for (i = 14; i > 9; i--)
		if (v >> i & 1)
			v ^= 0x537 << (i - 10);
	v = (d << 10 | v) ^ 0x5412;
	for (i = 0; i < 15; i++) {
		int b = v >> i & 1;

		if (i < 6) set(i, 8, b);
		else if (i < 8) set(i + 1, 8, b);
		else set(n - 15 + i, 8, b);
		if (i < 8) set(8, n - 1 - i, b);
		else if (i < 9) set(8, 7, b);
		else set(8, 14 - i, b);
	}
	set(n - 8, 8, 1);
}

static void make(void)
{
	u8 data[180], out[180], ec[4][30], gen[31];
	int len = (int)strlen(text), v, i, k, b, total, each, bit = 0, r, c, up,
	    best_ = 1 << 30, pick = 0;

	for (i = 0, k = 1; i < 255; i++) {
		gexp[i] = gexp[i + 255] = (u8)k;
		glog[k] = (u8)i;
		k <<= 1;
		if (k > 255)
			k ^= 0x11d;
	}
	for (v = 1; v < 6; v++)
		if (len + 2 <= ver[v].all - ver[v].ec * ver[v].blocks)
			break;
	total = ver[v].all - ver[v].ec * ver[v].blocks;
	len = MIN(len, total - 2);
	n = 17 + v * 4;
	memset(data, 0, sizeof(data));
	data[0] = (u8)(0x40 | len >> 4);
	data[1] = (u8)(len << 4);
	for (i = 0; i < len; i++) {
		data[i + 1] |= (u8)((u8)text[i] >> 4);
		data[i + 2] = (u8)(text[i] << 4);
	}
	for (i = len + 2; i < total; i++)
		data[i] = (i - len) & 1 ? 0x11 : 0xec;
	/* The check bytes: what is left over, by a polynomial. */
	memset(gen, 0, sizeof(gen));
	gen[0] = 1;
	for (i = 0; i < ver[v].ec; i++)
		for (k = i + 1; k > 0; k--)
			gen[k] ^= gen[k - 1] ? gexp[glog[gen[k - 1]] + i] : 0;
	each = total / ver[v].blocks;
	for (b = 0; b < ver[v].blocks; b++) {
		u8 t[160];

		memset(t, 0, sizeof(t));
		memcpy(t, data + b * each, (unsigned)each);
		for (i = 0; i < each; i++)
			if (t[i]) {
				int q = glog[t[i]];

				for (k = 0; k <= ver[v].ec; k++)
					if (gen[k])
						t[i + k] ^= gexp[glog[gen[k]] +
								 q];
			}
		memcpy(ec[b], t + each, ver[v].ec);
	}
	for (k = i = 0; i < each; i++)
		for (b = 0; b < ver[v].blocks; b++)
			out[k++] = data[b * each + i];
	for (i = 0; i < ver[v].ec; i++)
		for (b = 0; b < ver[v].blocks; b++)
			out[k++] = ec[b][i];
	/* What every one has. */
	memset(m, 0, sizeof(m));
	memset(fixed, 0, sizeof(fixed));
	for (k = 0; k < 3; k++)
		for (r = -1; r < 8; r++)
			for (c = -1; c < 8; c++) {
				int e = MAX(absi(r - 3), absi(c - 3));

				set((k == 1 ? n - 7 : 0) + r, (k == 2 ? n - 7 :
				    0) + c, e != 2 && e != 4);
			}
	for (i = 8; i < n - 8; i++)
		set(6, i, !(i & 1)), set(i, 6, !(i & 1));
	if (v > 1)
		for (r = -2; r < 3; r++)
			for (c = -2; c < 3; c++)
				set(n - 7 + r, n - 7 + c, MAX(absi(r), absi(c)) !=
				    1);
	format(0);
	for (c = n - 1, up = 1; c > 0; c -= 2, up = !up) {
		if (c == 6)
			c--;
		for (i = 0; i < n; i++)
			for (k = 0; k < 2; k++) {
				r = up ? n - 1 - i : i;
				if (fixed[r][c - k])
					continue;
				if (bit < ver[v].all * 8)
					m[r][c - k] = out[bit / 8] >> (7 - bit %
							8) & 1;
				bit++;
			}
	}
	for (k = 0; k < 9; k++) {		/* the easiest to read */
		int use = k < 8 ? k : pick;

		for (r = 0; r < n; r++)
			for (c = 0; c < n; c++)
				if (!fixed[r][c])
					m[r][c] ^= (u8)masked(use, r, c);
		format(use);
		if (k == 8)
			break;
		i = ugly();
		if (i < best_)
			best_ = i, pick = k;
		for (r = 0; r < n; r++)
			for (c = 0; c < n; c++)
				if (!fixed[r][c])
					m[r][c] ^= (u8)masked(use, r, c);
	}
	redraw();
}

static void start(void)
{
	load("text", text, sizeof(text));
	text[sizeof(text) - 1] = 0;
	make();
}

static void picture(void)			/* 8 dots each, black and white */
{
	static u8 f[62 + 49 * 8 * 52];
	int s = (n + 8) * 8, row = (s + 31) / 32 * 4, all = 62 + row * s, x, y;

	memset(f, 0, sizeof(f));
	f[0] = 'B', f[1] = 'M';
	f[2] = (u8)all, f[3] = (u8)(all >> 8);
	f[10] = 62, f[14] = 40;
	f[18] = f[22] = (u8)s, f[19] = f[23] = (u8)(s >> 8);
	f[26] = 1, f[28] = 1;
	f[58] = f[59] = f[60] = 255;		/* 1 is white */
	for (y = 0; y < s; y++)
		for (x = 0; x < s; x++) {
			int r = y / 8 - 4, c = x / 8 - 4;

			if (r < 0 || c < 0 || r >= n || c >= n || !m[r][c])
				f[62 + (s - 1 - y) * row + x / 8] |= (u8)(128 >>
									  x % 8);
		}
	ox->notice(ox->write("qr.bmp", f, all) == all ?
		   "It is in Files, Apps, QR: qr.bmp" :
		   "There is no room for it.");
}

static void act(int k)
{
	if (k == ID) picture();
	else if (k == ID + 1) text[0] = 0, make();
	else if (edit(text, 107, k)) make();
	save("text", text, sizeof(text));
}

static void draw(void)
{
	int s = MIN(W - 40, H - 110) / (n + 8), a = s * (n + 8), x = (W - a) / 2,
	    r, c, y = 12 + (H - 110 - a) / 2;

	rbox(x, y, a, a, 12, 0xffffff);
	for (r = 0; r < n; r++)
		for (c = 0; c < n; c++) {
			int from = c;

			while (c < n && m[r][c])
				c++;
			if (c > from)
				box(x + (from + 4) * s, y + (r + 4) * s, (c -
				    from) * s, s, 0x000000);
		}
	field(0, 16, H - 88, W - 32, text, "A link, or some words", 1);
	r = chip(ID, 16, H - 44, "Save the picture", 0);
	chip(ID + 1, r, H - 44, "Clear", 0);
	rsay(W - 18, H - 38, F_TEXT, C_TEXT2, "%d of 106", (int)strlen(text));
}

APP("QR", 420, 520, 320, 360, .start = start, .draw = draw, .act = act);
