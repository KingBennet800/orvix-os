/* The moon. */
#include "kit.h"

#define MONTH 42524				/* minutes from new to new */
static int off, south;
static u32 px[200 * 200];
static int made = -1;

/* Minutes since a new moon, at noon of a day. */
static int age(int day)
{
	i64 t = (i64)(day - day_no(2000, 1, 6)) * 1440 + 720 - (18 * 60 + 14);

	/* 29.530588 days are 42524.05 minutes */
	t = t * 100 % (i64)4252405;
	if (t < 0)
		t += 4252405;
	return (int)(t / 100);
}

static int lit(int a)				/* in percent */
{
	return (16384 - cs(a * 1024 / MONTH)) * 100 / 32768;
}

static const char *phase(int a)
{
	static const char *const n[8] = { "New moon", "Waxing crescent",
		"First quarter", "Waxing gibbous", "Full moon", "Waning gibbous",
		"Last quarter", "Waning crescent" };
	int k = a * 8 / MONTH, e = 1100;

	if (a < e || a > MONTH - e) return n[0];
	if (absi(a - MONTH / 4) < e) return n[2];
	if (absi(a - MONTH / 2) < e) return n[4];
	if (absi(a - MONTH * 3 / 4) < e) return n[6];
	return n[k / 2 * 2 + 1];
}

static int dark(int x, int y)			/* the seas, roughly */
{
	static const short sea[11][3] = { { -38, -30, 26 }, { 18, -36, 17 }, { 34,
		-14, 17 }, { 52, 4, 14 }, { 62, -28, 9 }, { -58, 6, 26 }, { -20,
		34, 16 }, { -46, 38, 11 }, { 40, 20, 9 }, { -4, -8, 8 }, { -20,
		-62, 9 } };
	int i, d = 0;

	for (i = 0; i < 11; i++) {
		int ex = x - sea[i][0], ey = y - sea[i][1], r = sea[i][2],
		    q = r * r - (ex * ex + ey * ey);

		if (q > 0)
			d = MAX(d, MIN(q * 300 / (r * r), 100));
	}
	if ((x + 10) * (x + 10) + (y - 72) * (y - 72) < 14)
		d = -40;
	if ((x + 26) * (x + 26) + (y + 6) * (y + 6) < 12)
		d = -50;
	return d;
}

static void paint(int a)
{
	int x, y, k = a * 1024 / MONTH, c = cs(k);

	for (y = 0; y < 200; y++)
		for (x = 0; x < 200; x++) {
			int ex = x - 100, ey = y - 100, r2 = ex * ex + ey * ey,
			    w, edge, on, v, sx, sy;

			if (r2 > 97 * 97) {
				px[y * 200 + x] = 0x070914;
				continue;
			}
			w = (int)root((u32)(97 * 97 - ey * ey));
			edge = w * c / 16384;
			on = k < 512 ? ex - edge : -edge - ex;
			on = clamp(on * 40 + 60, 0, 256);
			sx = south ? -ex : ex, sy = south ? -ey : ey;
			v = 235 - r2 / 170 - dark(sx, sy);
			v = 30 + v * on / 280;
			px[y * 200 + x] = RGB(clamp(v, 0, 255), clamp(v * 97 / 100,
				0, 255), clamp(v * 88 / 100 + 6, 0, 255));
		}
	made = a;
}

static void act(int k)
{
	redraw();
	if (k == OX_LEFT) off--;
	if (k == OX_RIGHT) off++;
	if (k == OX_UP) off -= 7;
	if (k == OX_DOWN) off += 7;
	if (k == 't') off = 0;
	if (k == 's') south = !south, made = -1;
	if (k >= ID && k < ID + 60) off = k - ID - 14 + off / 29 * 29;
}

static void draw(void)
{
	int a = age(today() + off), i, y, m, dd, s = MIN(W / 2 - 20, H - 170), x,
	    day = today() + off, full, new_, w = (W - 24) / 15;

	if (a != made)
		paint(a);
	box(0, 0, W, H, 0x070914);
	for (i = 0; i < 50; i++)
		box((i * 7919) % MAX(W, 1), (i * 104729) % MAX(H, 1), 1 + i % 2, 1
		    + i % 2, 0x5a6080);
	ox->image(14, 14, s, s, px, 200, 200);
	x = s + 36;
	day_of(day, &y, &m, &dd);
	say(x, 30, F_TEXT, 0x9aa4c8, "%s, %s %d", off ? day_name[weekday(day)] :
	    "Tonight", month_name[m], dd);
	say(x, 54, F_TITLE, 0xf2ecd2, "%s", phase(a));
	say(x, 92, F_TEXT, 0xd0d4e8, "%d%% of it is lit", lit(a));
	say(x, 114, F_TEXT, 0xd0d4e8, "%d days old", a / 1440);
	full = (MONTH / 2 - a + MONTH) % MONTH / 1440;
	new_ = (MONTH - a) / 1440;
	day_of(day + full + ((MONTH / 2 - a + MONTH) % MONTH % 1440 > 720), &y,
	       &m, &dd);
	say(x, 146, F_TEXT, 0x9aa4c8, "Full on %s %d", month_name[m], dd);
	day_of(day + new_ + ((MONTH - a) % 1440 > 720), &y, &m, &dd);
	say(x, 168, F_TEXT, 0x9aa4c8, "New on %s %d", month_name[m], dd);
	x = chip(OX_LEFT, x, 204, "<", 0);
	x = chip(OX_RIGHT, x, 204, ">", 0);
	x = chip('t', x, 204, "Today", !off);
	chip('s', x, 204, "South", south);
	for (i = 0; i < 30; i++) {		/* a month of them */
		int dn = today() + off / 29 * 29 + i - 14, q = age(dn), cx = 12 +
			(i % 15) * w + w / 2, cy = H - 116 + i / 15 * 58, r = 12,
		    k, ph = q * 1024 / MONTH, c = cs(ph);

		disc(cx, cy, r, 0x2a2f48);
		for (k = -r; k <= r; k++) {
			int hw = (int)root((u32)(r * r - k * k)), e = hw * c /
				16384;

			if (ph < 512)
				box(cx + e, cy + k, hw - e, 1, 0xf2ecd2);
			else
				box(cx - hw, cy + k, hw - e, 1, 0xf2ecd2);
		}
		if (dn == day)
			ring(cx - 17, cy - 17, 34, 34, 17, 0xffb04a, 2);
		day_of(dn, &y, &m, &dd);
		mid(cx, cy + 17, F_TEXT, 0x8a92b4, "%d", dd);
		zone(ID + i, cx - w / 2, cy - 20, w, 56);
	}
}

APP("Moon", 580, 440, 520, 400, .draw = draw, .act = act);
