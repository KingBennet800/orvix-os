/* Bubbles in rows, every second one moved by half. */
#include "kit.h"

#define C 12
#define R 15
#define D 32				/* across, on a stage of 400 by 520 */
#define ROWY(r) ((r) * 28 + 16)
#define B(i) (((u8 *)b)[i])
#define SW 400
#define SH 520
static u8 b[R][C];
static int odd, aim, x, y, dx, dy, now, next, fly, shots, score, over, most;
static struct { int x, y, dy, k; } drop[40];
static const u32 col[7] = { 0, 0xf0566a, 0x4a90f0, 0xf6c33a, 0x46bf6a,
			    0xa868f0, 0xf08a3d };

static int cx_(int r, int c) { return c * D + 16 + ((r + odd) & 1 ? 16 : 0) + 0; }

static int pick(void)
{
	int i, k, n = 0;
	u8 have[7] = { 0 }, l[7];

	for (i = 0; i < R * C; i++)
		have[B(i)] = 1;
	for (k = 1; k < 7; k++)
		if (have[k])
			l[n++] = (u8)k;
	return n ? l[rnd(n)] : 1 + rnd(5);
}

static void start(void)
{
	int r, c;

	memset(b, 0, sizeof(b));
	memset(drop, 0, sizeof(drop));
	odd = 0;
	for (r = 0; r < 7; r++)
		for (c = 0; c < C; c++)
			b[r][c] = (u8)(rnd(3) && c ? b[r][c - 1] : 1 + rnd(5));
	aim = 768;
	score = shots = over = fly = 0;
	now = pick(), next = pick();
	most = best(0);
}

static int beside(int r, int c, int i, int *r2, int *c2)
{
	int in = (r + odd) & 1;
	static const signed char dr[6] = { 0, 0, -1, -1, 1, 1 };

	*r2 = r + dr[i];
	*c2 = i < 2 ? c + (i ? 1 : -1) : c + (i & 1 ? 1 : 0) - !in;
	return *r2 >= 0 && *c2 >= 0 && *r2 < R && *c2 < C && b[*r2][*c2];
}

static int reach(int r, int c, int same, u8 *in)
{
	u8 q[R * C];
	int a = 0, z = 1, i, r2, c2;

	if (in[r * C + c] || !b[r][c])
		return 0;
	q[0] = (u8)(r * C + c);
	in[q[0]] = 1;
	while (a < z)
		for (r = q[a] / C, c = q[a++] % C, i = 0; i < 6; i++)
			if (beside(r, c, i, &r2, &c2) && !in[r2 * C + c2] &&
			    (!same || b[r2][c2] == same)) {
				in[r2 * C + c2] = 1;
				q[z++] = (u8)(r2 * C + c2);
			}
	return z;
}

static void let_go(int i)
{
	int k;

	for (k = 0; k < LEN(drop); k++)
		if (!drop[k].k) {
			drop[k].x = cx_(i / C, i % C);
			drop[k].y = ROWY(i / C);
			drop[k].dy = -rnd(5);
			drop[k].k = B(i);
			break;
		}
	B(i) = 0;
}

static void land(void)
{
	u8 in[R * C];
	int r = clamp((y / 256 - 2) / 28, 0, R - 1), c, i, n, left = 0;

	c = (x / 256 - ((r + odd) & 1 ? 16 : 0)) / D;
	c = clamp(c, 0, C - 1);
	for (i = 0; b[r][c] && i < C; i++)	/* taken? next to it, then */
		c = (c + 1) % C;
	fly = 0;
	b[r][c] = (u8)now;
	memset(in, 0, sizeof(in));
	n = reach(r, c, now, in);
	if (n >= 3) {
		score += n * 10;
		ox->beep(600 + n * 30, 60);
		for (i = 0; i < R * C; i++)
			if (in[i])
				let_go(i);
		memset(in, 0, sizeof(in));
		for (i = 0; i < C; i++)
			reach(0, i, 0, in);
		for (i = 0; i < R * C; i++)
			if (B(i) && !in[i])
				let_go(i), score += 20;
	} else {
		ox->beep(260, 30);
	}
	if (++shots % 7 == 0) {
		memmove(b[1], b[0], (R - 1) * C);
		odd ^= 1;
		for (i = 0; i < C; i++)
			B(i) = (u8)(1 + rnd(5));
	}
	for (i = 0; i < R * C; i++)
		left += B(i) > 0;
	now = next, next = pick();
	for (i = 0; i < C; i++)
		if (b[R - 1][i])
			over = 1;
	if (!left)
		over = 2, score += 500;
	if (over)
		most = best(score);
}

static void shoot(void)
{
	if (fly || over)
		return;
	x = SW / 2 << 8, y = (SH - 30) << 8;
	dx = cs(aim) * 9 / 64, dy = sn(aim) * 9 / 64;
	fly = 1;
}

static void act(int k)
{
	redraw();
	if (over && (k == 'n' || k == ' '))
		start();
	else if (k == ' ' || k == OX_UP)
		shoot();
}

static void move(int mx_, int my_)
{
	int ax = UX(mx_) - SW / 2, ay = UY(my_) - (SH - 30);

	if (ay < -4)
		aim = clamp((angle(ay, ax) + TURN) % TURN, 540, 996);
	redraw();
}

static void down(int mx_, int my_)
{
	move(mx_, my_);
	shoot();
}

static void every(void)
{
	int i, s, r, c;

	for (i = 0; i < LEN(drop); i++)
		if (drop[i].k) {
			drop[i].y += drop[i].dy++;
			if (drop[i].y > SH + 20)
				drop[i].k = 0;
			redraw();
		}
	if (held(OX_LEFT)) aim = MAX(aim - 6, 540), redraw();
	if (held(OX_RIGHT)) aim = MIN(aim + 6, 996), redraw();
	for (s = 0; s < 5 && fly; s++) {
		x += dx, y += dy;
		if (x < 16 << 8 || x > (SW - 16) << 8)
			dx = x < 16 << 8 ? absi(dx) : -absi(dx);
		if (y < 18 << 8) {
			land();
			break;
		}
		for (r = 0; r < R && fly; r++)
			for (c = 0; c < C; c++) {
				int ex = cx_(r, c) - x / 256,
				    ey = ROWY(r) - y / 256;

				if (b[r][c] && ex * ex + ey * ey < 27 * 27) {
					land();
					break;
				}
			}
	}
	if (fly)
		redraw();
}

static void ball(int bx, int by, int k)
{
	disc(PX(bx), PY(by), PS(15), col[k]);
	disc(PX(bx - 5), PY(by - 5), PS(4), mix(col[k], 0xffffff, 150));
}

static void draw(void)
{
	int r, c, i;

	stage(SW, SH, C_BACK);
	rbox(PX(0), PY(0), PS(SW), PS(SH), 8, C_FIELD);
	box(PX(0), PY(ROWY(R - 1) - 14), PS(SW), 2, C_LINE);
	for (r = 0; r < R; r++)
		for (c = 0; c < C; c++)
			if (b[r][c])
				ball(cx_(r, c), ROWY(r), b[r][c]);
	for (i = 0; i < LEN(drop); i++)
		if (drop[i].k)
			ball(drop[i].x, drop[i].y, drop[i].k);
	for (i = 2; i < 12 && !fly; i++)
		disc(PX(SW / 2 + cs(aim) * i / 1024), PY(SH - 30 + sn(aim) * i /
		     1024), 2, C_TEXT3);
	if (fly)
		ball(x / 256, y / 256, now);
	else
		ball(SW / 2, SH - 30, now);
	disc(PX(SW / 2 - 60), PY(SH - 22), PS(9), col[next]);
	say(PX(12), PY(SH - 32), F_BOLD, C_TEXT, "%d", score);
	rsay(PX(SW - 12), PY(SH - 32), F_TEXT, C_TEXT2, "Best %d", most);
	if (over) {
		ox->format(kb, sizeof(kb), "%d points. The best is %d.", score,
			   most);
		ended(over == 2 ? "All of them" : "Down to the line", kb);
	}
}

APP("Bubbles", 420, 545, 300, 390, 20, .hold = 1, .start = start,
    .draw = draw, .act = act, .every = every, .down = down, .move = move);
