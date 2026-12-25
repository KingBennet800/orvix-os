/* Pads. */
#include "kit.h"

static int lit[9], beat, step;
static u32 due;
static const char *const name[9] = { "Crash", "Bell", "Clap", "Low tom",
	"Mid tom", "High tom", "Kick", "Snare", "Hat" };
static const char *const style[5] = { "Play along", "Rock", "Disco", "Slow",
				      "Break" };
/* by sixteenths: kick, snare, hat */
static const ox_u16 pat[4][3] = { { 0x0501, 0x1010, 0x5555 },
	{ 0x1111, 0x1010, 0x4444 }, { 0x0101, 0x1010, 0x1111 },
	{ 0x0c05, 0x9290, 0x5555 } };
static const int gap[4] = { 125, 118, 190, 105 };

static void hit(int i)
{
	switch (i) {
	case 0: play(60, NOISE, 120, 900); play(90, HAT, 90, 700); break;
	case 1: play(81, SQUARE, 60, 180); play(88, SQUARE, 45, 160); break;
	case 2: play(60, NOISE, 150, 120); break;
	case 3: play(43, SINE, 220, 320); break;
	case 4: play(48, SINE, 220, 280); break;
	case 5: play(54, SINE, 210, 240); break;
	case 6: play(36, KICK, 240, 260); break;
	case 7: play(60, SNARE, 190, 190); break;
	case 8: play(60, HAT, 110, 60); break;
	}
	lit[i] = 10;
	redraw();
}

static void act(int k)
{
	static const u8 pad[9] = { 6, 7, 8, 3, 4, 5, 0, 1, 2 };

	if (k >= '1' && k <= '9')
		hit(pad[k - '1']);
	if (k == ' ')
		hit(6);
	if (k == 'b') {
		beat = (beat + 1) % 5;
		step = 0;
		due = ox->ms();
		redraw();
	}
}

static void down(int x, int y)
{
	int c = (x - 12) * 3 / MAX(W - 24, 1), r = (y - 54) * 3 / MAX(H - 66, 1);

	if (x > 12 && y > 54 && c < 3 && r < 3)
		hit(r * 3 + c);
}

static void every(void)
{
	int i;

	for (i = 0; i < 9; i++)
		if (lit[i])
			lit[i]--, redraw();
	if (beat && (int)(ox->ms() - due) >= 0) {
		due += (u32)gap[beat - 1];
		for (i = 0; i < 3; i++)
			if (pat[beat - 1][i] >> step & 1)
				hit(6 + i);
		step = (step + 1) % 16;
	}
	sing();
}

static void draw(void)
{
	int i, w = (W - 24) / 3, h = (H - 66) / 3;

	chip('b', 14, 11, style[beat], beat > 0);
	rsay(W - 16, 17, F_TEXT, C_TEXT2, "1 to 9, and Space");
	for (i = 0; i < 9; i++) {
		int x = 12 + i % 3 * w + 5, y = 54 + i / 3 * h + 5, d = lit[i] /
			3;
		u32 c = hsv(i * 40 + 8, 175, 225);

		rbox(x, y, w - 10, h - 10, 16, mix(c, 0, 90));
		rbox(x + d, y + d, w - 10 - 2 * d, h - 14 - 2 * d, 15, lit[i] ?
		     mix(c, 0xffffff, lit[i] * 14) : c);
		say(x + 14, y + h - 42, F_BOLD, 0x1c1c24, "%s", name[i]);
	}
}

APP("Drums", 520, 480, 340, 320, 15, .draw = draw, .act = act,
    .every = every, .down = down);
