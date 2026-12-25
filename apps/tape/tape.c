/* Eight instructions: < > + - . , [ ] */
#include "kit.h"

static char prog[400], out[200];
static u8 cell[300];
static int ip, at, run, steps, speed = 1, ended_;
static const char *const ready[4][2] = { { "Hello",
	"++++++++[>++++[>++>+++>+++>+<<<<-]>+>+>->>+[<]<-]>>.>---.+++++++..+++."
	">>.<-.<.+++.------.--------.>>+." }, { "Add", "+++++>+++[<+>-]<"
	"++++++++++++++++++++++++++++++++++++++++++++++++." }, { "Letters",
	"++++++++[>++++++++<-]>+>+++++[<<+++++>>-]<<+[>.+<-]" }, { "Squares",
	"++++[>+++++<-]>[<+++++>-]+<+[>[>+>+<<-]++>>[<<+>>-]>>>[-]++>[-]+>>>+[["
	"-]++++++>>>]<<<[[<++++++++<++>>-]+<.<[>----<-]<]<<[>>>>>[>>>[-]"
	"+++++++++<[>-<-]+++++++++>[-[<->-]+[<<<]]<[>+<-]>]<<-]<<-]" } };

static void again(void)
{
	memset(cell, 0, sizeof(cell));
	out[0] = 0;
	ip = at = steps = ended_ = 0;
	redraw();
}

static void start(void)
{
	if (!load("program", prog, sizeof(prog)))
		strlcpy(prog, ready[0][1], sizeof(prog));
	prog[sizeof(prog) - 1] = 0;
	again();
}

static void step(void)
{
	int c = prog[ip], d = 0, n;

	if (!c) {
		run = 0, ended_ = 1;
		return;
	}
	steps++;
	switch (c) {
	case '>': at = MIN(at + 1, 299); break;
	case '<': at = MAX(at - 1, 0); break;
	case '+': cell[at]++; break;
	case '-': cell[at]--; break;
	case '.':
		n = (int)strlen(out);
		if (n > 190)
			memmove(out, out + 100, (unsigned)(n - 99)), n -= 100;
		out[n] = (char)(cell[at] == '\n' ? ' ' : cell[at] < 32 ||
				cell[at] > 126 ? '?' : cell[at]);
		out[n + 1] = 0;
		break;
	case '[':
		if (cell[at])
			break;
		do {
			d += (prog[ip] == '[') - (prog[ip] == ']');
		} while (d && prog[++ip]);
		if (!prog[ip])
			ip--;
		break;
	case ']':
		if (!cell[at])
			break;
		do {
			d += (prog[ip] == ']') - (prog[ip] == '[');
		} while (d && --ip >= 0);
		ip = MAX(ip, 0);
		break;
	}
	ip++;
	redraw();
}

static void act(int k)
{
	int n = (int)strlen(prog);

	redraw();
	if (k == ID) { if (ended_) again(); run = !run; }
	else if (k == ID + 1) { run = 0; if (ended_) again(); step(); }
	else if (k == ID + 2) { run = 0; again(); }
	else if (k == ID + 3) speed = (speed + 1) % 4;
	else if (k == ID + 4) { prog[0] = 0; run = 0; again(); }
	else if (k >= ID + 10 && k < ID + 14) {
		strlcpy(prog, ready[k - ID - 10][1], sizeof(prog));
		again();
		run = 1;
	} else if (k == ' ') act(ID);
	else if (k == '\b' && n) { prog[n - 1] = 0; run = 0; again(); }
	else if (n < 398 && (k == '<' || k == '>' || k == '+' || k == '-' || k ==
		 '.' || k == '[' || k == ']')) {
		prog[n] = (char)k, prog[n + 1] = 0;
		run = 0;
		again();
	} else
		return;
	save("program", prog, sizeof(prog));
}

static void every(void)
{
	static const int by[4] = { 1, 1, 30, 4000 };
	static int beat;
	int i;

	if (!run || (speed == 0 && ++beat % 6))
		return;
	for (i = 0; i < by[speed] && run; i++)
		step();
}

static void draw(void)
{
	static const char *const sn_[4] = { "Slow", "Steady", "Fast", "At once" };
	int i, x = 14, n = (W - 28) / 48, from = clamp(at - n / 2, 0, 300 - n),
	    y, cw = ox->text_w("+", F_MONO), cols;

	x = chip(ID, x, 11, run ? "Stop" : "Run", run);
	x = chip(ID + 1, x, 11, "Step", 0);
	x = chip(ID + 2, x, 11, "Again", 0);
	x = chip(ID + 3, x, 11, sn_[speed], 0) + 12;
	for (i = 0; i < 4; i++)
		x = chip(ID + 10 + i, x, 11, ready[i][0], !strcmp(prog,
							  ready[i][1]));
	chip(ID + 4, x, 11, "Clear", 0);
	for (i = 0; i < n; i++) {
		int c = from + i, x0 = 14 + i * 48;

		rbox(x0, 82, 46, 46, 8, c == at ? C_FILL : cell[c] ? C_CHIP :
		     C_FIELD);
		mid(x0 + 23, 95, F_BOLD, c == at ? 0xffffff : cell[c] ? C_TEXT :
		    C_TEXT3, "%d", cell[c]);
		mid(x0 + 23, 130, F_TEXT, C_TEXT3, cell[c] > 32 && cell[c] < 127 ?
		    "%c" : " ", cell[c]);
	}
	x = 14 + (at - from) * 48 + 23;
	tri(x, 78, x - 9, 64, x + 9, 64, C_ACC);
	rbox(14, 160, W - 28, H - 280, 12, C_FIELD);
	cols = (W - 56) / cw;
	for (i = 0; prog[i]; i++) {
		char s[2] = { prog[i], 0 };

		x = 28 + i % cols * cw, y = 172 + i / cols * 22;
		if (y > H - 144)
			break;
		if (i == ip)
			box(x - 1, y - 1, cw + 2, 22, C_FILL);
		ox->text(x, y, s, F_MONO, i == ip ? 0xffffff : prog[i] == '[' ||
			 prog[i] == ']' ? C_ACCT : C_TEXT);
	}
	if (!prog[0])
		say(28, 172, F_TEXT, C_TEXT3, "Type a program:  < > + - . [ ]");
	say(18, H - 110, F_TEXT, C_TEXT2, "It printed");
	rsay(W - 18, H - 110, F_TEXT, C_TEXT2, "%d steps", steps);
	rbox(14, H - 84, W - 28, 70, 12, 0x16161e);
	para(28, H - 74, W - 56, out, F_MONO, 0x8af0b0);
}

APP("Tape", 680, 460, 670, 400, 25, .start = start, .draw = draw, .act = act,
    .every = every);
