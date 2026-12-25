/* Twenty-one, with six decks. */
#include "kit.h"

static u8 us[12], them[12];
static int nu, nt, bet = 20, chips = 500, state, wait;	/* 0 bet 1 play 2 his */
static const char *said = "Place your bet";

static int worth(const u8 *h, int n)
{
	int i, v = 0, ace = 0;

	for (i = 0; i < n; i++) {
		int r = h[i] % 13;

		v += r > 8 ? 10 : r + 1;
		ace |= !r;
	}
	return ace && v < 12 ? v + 10 : v;
}

static void pay(int back, const char *what)
{
	chips += back;
	said = what;
	state = 0;
	if (chips < 10) {
		chips = 500;
		said = "That was all of it. Here are 500 more";
	}
	bet = MIN(bet, chips);
	save("chips", &chips, sizeof(chips));
}

static void deal(void)
{
	chips -= bet;
	nu = nt = 0;
	us[nu++] = (u8)rnd(52);
	them[nt++] = (u8)rnd(52);
	us[nu++] = (u8)rnd(52);
	them[nt++] = (u8)rnd(52);
	state = 1;
	said = "Another card, or stay?";
	if (worth(us, 2) == 21) {
		if (worth(them, 2) == 21)
			pay(bet, "Both have 21 at once");
		else
			pay(bet * 5 / 2, "Twenty-one at once! It pays more");
	}
}

static void every(void)
{
	int a, b;

	if (state != 2 || --wait)
		return;
	redraw();
	a = worth(us, nu);
	b = worth(them, nt);
	if (b < 17) {
		them[nt++] = (u8)rnd(52);
		wait = 9;
	} else if (b > 21)
		pay(bet * 2, "Orvix went over. You win");
	else if (a > b)
		pay(bet * 2, "You win");
	else if (a == b)
		pay(bet, "The same. You get your bet back");
	else
		pay(0, "Orvix wins");
}

static void act(int k)
{
	redraw();
	if (state == 0) {
		if (k == OX_UP || k == '+')
			bet = MIN(bet + 10, chips);
		else if (k == OX_DOWN || k == '-')
			bet = MAX(bet - 10, 10);
		else if (k == 'n' || k == '\n' || k == ' ')
			deal();
		return;
	}
	if (state != 1)
		return;
	if (k == 'd' && nu == 2 && chips >= bet) {
		chips -= bet;
		bet *= 2;
		us[nu++] = (u8)rnd(52);
		state = 2;
	} else if (k == 'h') {
		us[nu++] = (u8)rnd(52);
	} else if (k == 's') {
		state = 2;
	}
	if (worth(us, nu) > 21)
		pay(0, "Over 21. The bet is gone");
	else if (nu > 9)
		state = 2;
	wait = 9;
}

static void hand(const u8 *h, int n, int y, int hide)
{
	int cw = 76, step = MIN(cw + 8, (W - 60 - cw) / MAX(n - 1, 1)), i,
	    x = W / 2 - (step * (n - 1) + cw) / 2;

	for (i = 0; i < n; i++)
		card(x + i * step, y, cw, 106, hide && i ? -1 : h[i]);
}

static void draw(void)
{
	int y = H - 56, m = H / 2 - 8;

	say(18, 14, F_BOLD, C_TEXT, "%d chips", chips);
	rsay(W - 18, 14, F_BOLD, C_TEXT, "Bet %d", bet);
	if (nu) {
		hand(them, nt, m - 152, state == 1);
		hand(us, nu, m + 36, 0);
		if (state != 1)
			mid(W / 2, m - 180, F_TEXT, C_TEXT2, "Orvix has %d",
			    worth(them, nt));
		mid(W / 2, m + 148, F_TEXT, C_TEXT2, "You have %d",
		    worth(us, nu));
	}
	mid(W / 2, m - 28, F_TITLE, C_TEXT, "%s", said);
	if (!state) {
		btn('-', W / 2 - 150, y, 44, 36, "-", 0);
		btn('n', W / 2 - 100, y, 200, 36, "Deal", OX_BTN_PRIMARY);
		btn('+', W / 2 + 106, y, 44, 36, "+", 0);
	} else {
		btn(state == 1 ? 'h' : 0, W / 2 - 170, y, 108, 36, "Hit", 1);
		btn(state == 1 ? 's' : 0, W / 2 - 54, y, 108, 36, "Stay", 0);
		btn(state == 1 && nu == 2 && chips >= bet ? 'd' : 0,
		    W / 2 + 62, y, 108, 36, "Double", 0);
	}
}

static void start(void) { load("chips", &chips, sizeof(chips)); }

APP("Twenty-One", 560, 500, 440, 470, 60, .start = start, .draw = draw,
    .act = act, .every = every);
