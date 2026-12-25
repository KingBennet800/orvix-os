/* Invaders, on 480 by 400. */
#include "kit.h"

#define SW 480
#define SH 400
static u8 alive[5][10], wall[4][6][10];
static int ox_, oy, dir, wait, frame, me, sx, sy, lives, score, level, over,
	   most, left, safe, bonus;
static struct { int x, y; } bomb[4];
static const ox_u16 shape[3][2][8] = {
 { { 0x018, 0x03c, 0x07e, 0x0db, 0x0ff, 0x024, 0x05a, 0x0a5 },
   { 0x018, 0x03c, 0x07e, 0x0db, 0x0ff, 0x05a, 0x081, 0x042 } },
 { { 0x104, 0x088, 0x1fc, 0x376, 0x7ff, 0x5fd, 0x505, 0x0d8 },
   { 0x104, 0x489, 0x5fd, 0x777, 0x7ff, 0x3fe, 0x104, 0x202 } },
 { { 0x0f0, 0x7fe, 0xfff, 0xe67, 0xfff, 0x198, 0x36c, 0xc03 },
   { 0x0f0, 0x7fe, 0xfff, 0xe67, 0xfff, 0x39c, 0x666, 0x30c } } };

static void wave(void)
{
	int i, r, c;

	memset(alive, 1, sizeof(alive));
	for (i = 0; i < 4; i++)
		for (r = 0; r < 6; r++)
			for (c = 0; c < 10; c++)
				wall[i][r][c] = !(r > 3 && c > 2 && c < 7) &&
						r + c > 0 && r + 9 - c > 0;
	left = 50;
	ox_ = 40;
	oy = 50 + MIN(level, 5) * 14;
	dir = 1;
	sy = 0;
	memset(bomb, 0, sizeof(bomb));
	bonus = -400;
}

static void start(void)
{
	lives = 3;
	score = level = over = 0;
	me = SW / 2;
	most = best(0);
	wave();
}

static void act(int k)
{
	if (over && (k == 'n' || k == ' '))
		start();
}

static int walls(int x, int y)
{
	int i = (x - 40) / 105, c = (x - 40 - i * 105) / 5, r = (y - 310) / 5;

	if (x < 40 || i > 3 || c > 9 || y < 310 || r > 5 || !wall[i][r][c])
		return 0;
	wall[i][r][c] = 0;
	if (c && r < 5) wall[i][r + 1][c - 1] = 0;
	if (c < 9) wall[i][r][c + 1] = 0;
	return 1;
}

static void die_(void)
{
	ox->beep(100, 350);
	if (!--lives)
		over = 1, most = best(score);
	safe = 70;
	memset(bomb, 0, sizeof(bomb));
}

static void every(void)
{
	int r, c, i, lo = 10, hi = -1, low = 0;

	if (over)
		return;
	redraw();
	if (safe)
		safe--;
	if (held(OX_LEFT) || held('a')) me -= 5;
	if (held(OX_RIGHT) || held('d')) me += 5;
	me = clamp(me, 16, SW - 16);
	if ((held(' ') || held(OX_UP)) && !sy && safe < 40)
		sx = me, sy = SH - 40, ox->beep(900, 25);
	if (++bonus > SW + 40)
		bonus = -800 - rnd(600);
	for (i = 0; i < 2 && sy; i++) {
		sy -= 5;
		if (sy < 12 || walls(sx, sy)) {
			sy = 0;
			break;
		}
		if (sy < 40 && absi(sx - bonus) < 16) {
			score += 150;
			bonus = -900;
			sy = 0;
			ox->beep(1200, 150);
			break;
		}
		c = (sx - ox_) / 32, r = (sy - oy) / 28;
		if (sx >= ox_ && sy >= oy && c < 10 && r < 5 && alive[r][c] &&
		    (sx - ox_) % 32 < 26 && (sy - oy) % 28 < 18) {
			alive[r][c] = 0;
			left--;
			sy = 0;
			score += (5 - r) * 10;
			ox->beep(420, 40);
		}
	}
	for (i = 0; i < 4; i++) {
		if (!bomb[i].y) {
			c = rnd(10);
			for (r = 4; r >= 0 && !alive[r][c]; r--)
				;
			if (r >= 0 && !rnd(60 - MIN(level * 5, 30))) {
				bomb[i].x = ox_ + c * 32 + 13;
				bomb[i].y = oy + r * 28 + 18;
			}
			continue;
		}
		bomb[i].y += 4;
		if (bomb[i].y > SH - 14 || walls(bomb[i].x, bomb[i].y))
			bomb[i].y = 0;
		else if (!safe && bomb[i].y > SH - 34 && absi(bomb[i].x - me) <
			 14)
			die_();
	}
	if (--wait > 0)
		return;
	wait = MAX(left * 3 / 5 - level, 1);
	frame ^= 1;
	for (r = 0; r < 5; r++)
		for (c = 0; c < 10; c++)
			if (alive[r][c])
				lo = MIN(lo, c), hi = MAX(hi, c),
				low = oy + r * 28 + 18;
	if (hi < 0) {
		level++;
		score += 100;
		wave();
		return;
	}
	if (dir > 0 ? ox_ + hi * 32 + 32 > SW - 8 : ox_ + lo * 32 < 10) {
		dir = -dir;
		oy += 10;
	} else {
		ox_ += dir * 6;
	}
	if (low > SH - 40) {
		over = 2;
		most = best(score);
	}
}

static void draw(void)
{
	static const u32 col[5] = { 0xf06a9a, 0x7db4ff, 0x7db4ff, 0x7dffb0,
				    0x7dffb0 };
	int r, c, i, y, x, p = MAX(PS(2), 1);

	stage(SW, SH, 0x06100c);
	for (r = 0; r < 5; r++)
		for (c = 0; c < 10; c++) {
			const ox_u16 *s = shape[(r + 1) / 2][frame];
			int w = r == 0 ? 8 : r < 3 ? 11 : 12;

			if (!alive[r][c])
				continue;
			x = PX(ox_ + c * 32) + PS(13) - w * p / 2;
			for (y = 0; y < 8; y++)
				for (i = 0; i < w; i++) {
					int k = i;

					while (i < w && s[y] >> (w - 1 - i) & 1)
						i++;
					if (i > k)
						box(x + k * p, PY(oy + r * 28) +
						    y * p, (i - k) * p, p,
						    col[r]);
				}
		}
	for (i = 0; i < 4; i++)
		for (r = 0; r < 6; r++)
			for (c = 0; c < 10; c++)
				if (wall[i][r][c])
					box(PX(40 + i * 105 + c * 5), PY(310 +
					    r * 5), PS(5) + 1, PS(5) + 1,
					    0x3fb56b);
	if (bonus > -20) {
		rbox(PX(bonus - 16), PY(26), PS(32), PS(10), PS(5), 0xe84d5b);
		rbox(PX(bonus - 8), PY(20), PS(16), PS(10), PS(5), 0xffa0a8);
	}
	if (safe / 5 % 2 == 0) {
		rbox(PX(me - 14), PY(SH - 30), PS(28), PS(12), 3, 0xffffff);
		rbox(PX(me - 3), PY(SH - 38), PS(6), PS(10), 2, 0xffffff);
	}
	if (sy)
		box(PX(sx) - 1, PY(sy), 3, PS(10), 0xffd34d);
	for (i = 0; i < 4; i++)
		if (bomb[i].y)
			box(PX(bomb[i].x) - 1, PY(bomb[i].y), 3, PS(9),
			    0xff7a50);
	box(PX(0), PY(SH - 12), PS(SW), 2, 0x3fb56b);
	say(PX(10), PY(2), F_BOLD, 0xffffff, "%d", score);
	mid(W / 2, PY(2), F_TEXT, 0x7a9a8a, "Best %d", most);
	rsay(PX(SW - 10), PY(2), F_BOLD, 0xffffff, "%d left", lives);
	if (over) {
		ox->format(kb, sizeof(kb), "%d points. The best is %d.", score,
			   most);
		ended(over == 2 ? "They have landed" : "That was the last one",
		      kb);
	}
}

APP("Invaders", 580, 490, 360, 300, 20, .hold = 1, .start = start,
    .draw = draw, .act = act, .every = every);
