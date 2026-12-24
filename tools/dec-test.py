#!/usr/bin/env python3
"""The numbers in the Calculator and Sheet, against Python's own decimals.

Compiles kernel/dec.c for this computer with the address and undefined
behaviour sanitizers and asks both for a lot of sums, some chosen for being
awkward and the rest at random. Needs gcc-multilib.
"""
import os
import random
import subprocess
import sys
import tempfile
from decimal import Context, Decimal, ROUND_HALF_UP

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GREEN, RED, OFF = "\033[32m", "\033[31m", "\033[0m"
TWELVE = Context(prec=12, rounding=ROUND_HALF_UP)
LOTS = Context(prec=60, rounding=ROUND_HALF_UP)

HARNESS = r"""
#include "dec.h"
int scanf(const char *, ...);
int printf(const char *, ...);
int sprintf(char *, const char *, ...);
#define snprintf(o, n, ...) sprintf(o, __VA_ARGS__)
#include "dec.c"
int main(void)
{
	char op, a[80], b[80], t[DEC_TEXT];
	struct dec x, y, r;
	while (scanf(" %c %79s %79s", &op, a, b) == 3) {
		int na = a[0] == '-', nb = b[0] == '-';
		dec_parse(a + na, &x);
		dec_parse(b + nb, &y);
		if (na) x.m = -x.m;
		if (nb) y.m = -y.m;
		if (op == 'f') { dec_fit(x, t, (int)y.m); printf("%s\n", t); continue; }
		if (op == 'c') { printf("%d\n", dec_cmp(x, y)); continue; }
		r = op == '+' ? dec_add(x, y) : op == '-' ? dec_sub(x, y) :
		    op == '*' ? dec_mul(x, y) : op == '/' ? dec_div(x, y) :
		    dec_round(x, (int)y.m);
		dec_text(r, t);
		printf("%s %lld %d %d\n", t, r.m, r.e, r.bad);
	}
	return 0;
}
"""


def number(rnd):
    n = rnd.choice((1, 2, 3, 5, 6, 7, 11, 12))
    s = str(rnd.randrange(10 ** n))
    if rnd.random() < .6:
        k = rnd.randrange(len(s) + 1)
        s = s[:k] + "." + s[k:]
        if s == ".":
            s = "0"
    return ("-" if rnd.random() < .3 else "") + s


def main():
    rnd = random.Random(7)
    asks = [("+", "0.1", "0.2"), ("/", "1", "3"), ("/", "2", "3"),
            ("*", "999999999999", "999999999999"), ("/", "5", "2"),
            ("-", "0.3", "0.1"), ("*", "19.99", "3"), ("/", "7", "0"),
            ("+", "999999999999", "1"), ("+", "999999999999", "0.5"),
            ("-", "1000000000000", "0.1"), ("*", "0.000001", "0.000001"),
            ("/", "1", "999999999999"), ("-", "5", "5"), ("*", "-4", "0"),
            ("+", "123456789012", "0.00000000001"), ("r", "2.5", "0"),
            ("r", "-2.5", "0"), ("r", "0.005", "2"), ("r", "9.99", "1"),
            ("c", "0.10", "0.1"), ("c", "-1", "1"), ("c", "3", "2.999")]
    fits = [("3.14159", 4, "3.14"), ("1234.5", 4, "1235"), ("12345", 3, "###"),
            ("-0.001", 4, "0"), ("7", 1, "7"), ("0.5", 3, "0.5")]
    asks += [("f", a, str(b)) for a, b, _ in fits]
    fixed = len(asks)
    asks += [(rnd.choice("++--**//cr"), number(rnd), number(rnd))
             for _ in range(60000)]
    asks = [(o, a, str(rnd.randrange(9)) if o == "r" and i >= fixed else b)
            for i, (o, a, b) in enumerate(asks)]
    with tempfile.TemporaryDirectory() as tmp:
        src, exe = os.path.join(tmp, "t.c"), os.path.join(tmp, "t")
        with open(src, "w") as f:
            f.write(HARNESS)
        subprocess.run(
            ["gcc", "-m32", "-g", "-O1", "-w", "-fno-builtin",
             "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-I" + os.path.join(ROOT, "kernel"),
             "-I" + os.path.join(ROOT, "kernel/include"), src, "-o", exe],
            check=True)
        r = subprocess.run([exe], input="".join("%s %s %s\n" % q for q in asks),
                           capture_output=True, text=True)
    got = r.stdout.split("\n")[:-1]
    wrong, kinds = [], {}
    if r.returncode or len(got) != len(asks):
        wrong.append(f"stopped after {len(got)}: {r.stderr[-1500:]}")
    fit = {(a, str(b)): w for a, b, w in fits}
    for (o, a, b), g in zip(asks, got):
        kinds[o] = kinds.get(o, 0) + 1
        x, y = Decimal(a), Decimal(b)
        if o == "f":
            ok = g == fit[a, b]
        elif o == "c":
            ok = int(g) == (x > y) - (x < y)
        else:
            t, m, e, bad = g.split()
            if o == "/" and not y:
                ok = bad == "1" and t == "Error"
            else:
                w = (LOTS.add(x, y) if o == "+" else LOTS.subtract(x, y)
                     if o == "-" else LOTS.multiply(x, y) if o == "*" else
                     LOTS.divide(x, y) if o == "/" else
                     x.quantize(Decimal(1).scaleb(-int(b)), ROUND_HALF_UP))
                w = TWELVE.plus(w)
                v = Decimal(int(m)).scaleb(int(e))
                # What is written is the number itself, or that to twelve
                # places when it has more.
                ok = v == w and bad == "0" and len(t) < 21 and \
                    abs(Decimal(t) - v) <= Decimal("5e-13")
        if not ok:
            wrong.append(f"{a} {o} {b} came to {g}")
    names = {"+": "adding", "-": "taking away", "*": "multiplying",
             "/": "dividing", "r": "rounding", "c": "comparing",
             "f": "fitting into a cell"}
    for o, n in names.items():
        bad = [w for w in wrong if f" {o} " in w]
        print("  %s%s%s %s (%d)%s" % (RED if bad else GREEN,
              "FAIL" if bad else "pass", OFF, n, kinds.get(o, 0),
              "".join("\n       " + b for b in bad[:4])))
    if wrong and not any(f" {o} " in w for w in wrong for o in names):
        print(wrong[0])
    print("DONE" if not wrong else f"{RED}FAILURES: {len(wrong)}{OFF}")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
