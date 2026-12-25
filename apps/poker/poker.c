/* Draw poker: jacks or better. */
#include "kit.h"

static u8 d[52];
static int keep[5], state, chips = 200, bet = 5, got = -1, top;
static const char *const name[9] = { "Royal flush", "Straight flush",
	"Four of a kind", "Full house", "Flush", "Straight",
	"Three of a kind", "Two pairs", "Jacks or better" };
static const short pays[9] = { 250, 50, 25, 9, 6, 4, 3, 2, 1 };

static int hand(void)
{
	int n[14] = { 0 }, i, k, flush = 1, run, two = 0, three = 0, four = 0,
	    high = 0;

	for (i = 0; i < 5; i++) {
		n[d[i] % 13]++;
		flush &= d[i] / 13 == d[0] / 13;
	}
	n[13] = n[0];
	for (i = 0; i < 13; i++) {
		two += n[i] == 2, three += n[i] == 3, four += n[i] == 4;
		high |= n[i] == 2 && (i > 9 || !i);
	}
	for (run = i = 0; i < 10; i++) {
		for (k = 0; k < 5 && n[i + k] == 1; k++)
			;
		if (k == 5)
			run = i + 1;
	}
	if (flush && run)
		return run == 10 ? 0 : 1;
	return four ? 2 : three && two ? 3 : flush ? 4 : run ? 5 : three ? 6 :
	       two == 2 ? 7 : high ? 8 : -1;
}

static void go(void)
{
	int i;

	if (!state) {
		if (chips < bet)
			chips = 200;
		chips -= bet;
		deck(d, 52);
		top = 5;
		memset(keep, 0, sizeof(keep));
		state = 1;
		got = hand();
		return;
	}
	for (i = 0; i < 5; i++)
		if (!keep[i])
			d[i] = d[top++];
	got = hand();
	if (got >= 0) {
		chips += bet * pays[got];
		ox->beep(660, 120);
	}
	state = 0;
	save("chips", &chips, sizeof(chips));
}

static void act(int k)
{
	redraw();
	if (k == '\n' || k == ' ')
		go();
	if (!state && (k == OX_UP || k == '+'))
		bet = MIN(bet + 5, 50);
	if (!state && (k == OX_DOWN || k == '-'))
		bet = MAX(bet - 5, 5);
	k -= k >= ID ? ID : '1';
	if (state && k >= 0 && k < 5)
		keep[k] = !keep[k];
}

static void draw(void)
{
	int i, cw = MIN((W - 72) / 5, (H - 260) * 5 / 7), ch = cw * 7 / 5,
	    x = W / 2 - (cw * 5 + 40) / 2, y = 180;

	for (i = 0; i < 9; i++) {
		int cx = 24 + i / 3 * ((W - 40) / 3), cy = 52 + i % 3 * 30;

		if (i == got)
			rbox(cx - 8, cy - 4, (W - 40) / 3 - 8, 27, 8, C_FILL);
		say(cx, cy, F_TEXT, i == got ? 0xffffff : C_TEXT2, "%s",
		    name[i]);
		rsay(cx + (W - 40) / 3 - 26, cy, F_BOLD, i == got ? 0xffffff :
		     C_TEXT, "%d", pays[i] * bet);
	}
	say(24, 16, F_BOLD, C_TEXT, "%d chips", chips);
	rsay(W - 24, 16, F_BOLD, C_TEXT, "Bet %d", bet);
	for (i = 0; i < 5; i++) {
		int cx = x + i * (cw + 10);

		card(cx, y, cw, ch, top ? d[i] : -1);
		if (state && keep[i]) {
			ring(cx, y, cw, ch, 7, 0xffb02e, 3);
			mid(cx + cw / 2, y + ch + 4, F_BOLD, C_ACCT, "Kept");
		}
		zone(ID + i, cx, y, cw, ch);
	}
	y = H - 50;
	btn('\n', W / 2 - 100, y, 200, 36, state ? "Change the rest" : "Deal",
	    1);
	if (!state) {
		btn('-', W / 2 - 150, y, 44, 36, "-", 0);
		btn('+', W / 2 + 106, y, 44, 36, "+", 0);
	}
}

static void start(void) { load("chips", &chips, sizeof(chips)); }

APP("Draw Poker", 560, 420, 480, 400, .start = start, .draw = draw,
    .act = act);
