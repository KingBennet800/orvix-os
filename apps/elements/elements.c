/* The periodic table. */
#include "kit.h"

static const struct { char s[3]; const char *name; ox_u16 m; u8 k; } e[118] = {
	/* m is the weight in tenths; k the kind */
	{"H","Hydrogen",10,0},{"He","Helium",40,9},{"Li","Lithium",69,1},
	{"Be","Beryllium",90,2},{"B","Boron",108,6},{"C","Carbon",120,0},
	{"N","Nitrogen",140,0},{"O","Oxygen",160,0},{"F","Fluorine",190,8},
	{"Ne","Neon",202,9},{"Na","Sodium",230,1},{"Mg","Magnesium",243,2},
	{"Al","Aluminum",270,5},{"Si","Silicon",281,6},{"P","Phosphorus",310,0},
	{"S","Sulfur",321,0},{"Cl","Chlorine",355,8},{"Ar","Argon",399,9},
	{"K","Potassium",391,1},{"Ca","Calcium",401,2},{"Sc","Scandium",450,4},
	{"Ti","Titanium",479,4},{"V","Vanadium",509,4},{"Cr","Chromium",520,4},
	{"Mn","Manganese",549,4},{"Fe","Iron",558,4},{"Co","Cobalt",589,4},
	{"Ni","Nickel",587,4},{"Cu","Copper",635,4},{"Zn","Zinc",654,4},
	{"Ga","Gallium",697,5},{"Ge","Germanium",726,6},{"As","Arsenic",749,6},
	{"Se","Selenium",790,0},{"Br","Bromine",799,8},{"Kr","Krypton",838,9},
	{"Rb","Rubidium",855,1},{"Sr","Strontium",876,2},{"Y","Yttrium",889,4},
	{"Zr","Zirconium",912,4},{"Nb","Niobium",929,4},
	{"Mo","Molybdenum",960,4},{"Tc","Technetium",980,4},
	{"Ru","Ruthenium",1011,4},{"Rh","Rhodium",1029,4},
	{"Pd","Palladium",1064,4},{"Ag","Silver",1079,4},{"Cd","Cadmium",1124,4},
	{"In","Indium",1148,5},{"Sn","Tin",1187,5},{"Sb","Antimony",1218,6},
	{"Te","Tellurium",1276,6},{"I","Iodine",1269,8},{"Xe","Xenon",1313,9},
	{"Cs","Cesium",1329,1},{"Ba","Barium",1373,2},{"La","Lanthanum",1389,3},
	{"Ce","Cerium",1401,3},{"Pr","Praseodymium",1409,3},
	{"Nd","Neodymium",1442,3},{"Pm","Promethium",1450,3},
	{"Sm","Samarium",1504,3},{"Eu","Europium",1520,3},
	{"Gd","Gadolinium",1573,3},{"Tb","Terbium",1589,3},
	{"Dy","Dysprosium",1625,3},{"Ho","Holmium",1649,3},{"Er","Erbium",1673,3},
	{"Tm","Thulium",1689,3},{"Yb","Ytterbium",1730,3},
	{"Lu","Lutetium",1750,3},{"Hf","Hafnium",1785,4},{"Ta","Tantalum",1809,4},
	{"W","Tungsten",1838,4},{"Re","Rhenium",1862,4},{"Os","Osmium",1902,4},
	{"Ir","Iridium",1922,4},{"Pt","Platinum",1951,4},{"Au","Gold",1970,4},
	{"Hg","Mercury",2006,4},{"Tl","Thallium",2044,5},{"Pb","Lead",2072,5},
	{"Bi","Bismuth",2090,5},{"Po","Polonium",2090,5},{"At","Astatine",2100,8},
	{"Rn","Radon",2220,9},{"Fr","Francium",2230,1},{"Ra","Radium",2260,2},
	{"Ac","Actinium",2270,7},{"Th","Thorium",2320,7},
	{"Pa","Protactinium",2310,7},{"U","Uranium",2380,7},
	{"Np","Neptunium",2370,7},{"Pu","Plutonium",2440,7},
	{"Am","Americium",2430,7},{"Cm","Curium",2470,7},
	{"Bk","Berkelium",2470,7},{"Cf","Californium",2510,7},
	{"Es","Einsteinium",2520,7},{"Fm","Fermium",2570,7},
	{"Md","Mendelevium",2580,7},{"No","Nobelium",2590,7},
	{"Lr","Lawrencium",2620,7},{"Rf","Rutherfordium",2670,4},
	{"Db","Dubnium",2680,4},{"Sg","Seaborgium",2690,4},
	{"Bh","Bohrium",2700,4},{"Hs","Hassium",2690,4},
	{"Mt","Meitnerium",2780,10},{"Ds","Darmstadtium",2810,10},
	{"Rg","Roentgenium",2820,10},{"Cn","Copernicium",2850,4},
	{"Nh","Nihonium",2860,10},{"Fl","Flerovium",2890,10},
	{"Mc","Moscovium",2900,10},{"Lv","Livermorium",2930,10},
	{"Ts","Tennessine",2940,10},{"Og","Oganesson",2940,10} };
static const char *const kind[11] = { "Nonmetal", "Alkali metal",
	"Alkaline earth metal", "Lanthanide", "Transition metal", "Other metal",
	"Metalloid", "Actinide", "Halogen", "Noble gas", "Not known for sure" };
static const u32 col[11] = { 0x4fae6a, 0xe0584a, 0xe8923a, 0xc06ad0, 0x4a86d8,
	0x5aa8b0, 0x9a9a3a, 0xe05a9a, 0x3ab0c8, 0x7a6ae0, 0x9a9aa4 };
static char text[16];
static int sel = 25, quiz = -1, told, right, wait;

static void place(int i, int *c, int *r)
{
	int z = i + 1;

	if (z == 1) { *c = 0, *r = 0; return; }
	if (z == 2) { *c = 17, *r = 0; return; }
	if (z >= 57 && z <= 71) { *c = z - 57 + 2, *r = 7; return; }
	if (z >= 89 && z <= 103) { *c = z - 89 + 2, *r = 8; return; }
	if (z <= 10) { z -= 3, *r = 1, *c = z < 2 ? z : z + 10; return; }
	if (z <= 18) { z -= 11, *r = 2, *c = z < 2 ? z : z + 10; return; }
	if (z <= 36) { *r = 3, *c = z - 19; return; }
	if (z <= 54) { *r = 4, *c = z - 37; return; }
	if (z <= 86) { *r = 5, *c = z < 57 ? z - 55 : z - 69; return; }
	*r = 6, *c = z < 89 ? z - 87 : z - 101;
}

static int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int begins(const char *a, const char *b)
{
	for (; *b; a++, b++)
		if (low(*a) != low(*b))
			return 0;
	return 1;
}

static void ask(void)
{
	quiz = rnd(right < 6 ? 38 : right < 15 ? 86 : 118);
	told = 0;
}

static void act(int k)
{
	int i;

	redraw();
	if (k == ID + 200) {
		quiz = quiz < 0 ? 0 : -1;
		right = 0;
		if (quiz >= 0) ask();
		return;
	}
	if (k >= ID && k < ID + 118) {
		i = k - ID;
		if (quiz < 0) {
			sel = i;
			text[0] = 0;
		} else if (!told) {
			sel = i;
			told = i == quiz ? 1 : 2;
			right = i == quiz ? right + 1 : 0;
			wait = i == quiz ? 12 : 40;
			ox->beep(i == quiz ? 760 : 200, 90);
		}
		return;
	}
	if (quiz >= 0)
		return;
	if (k == OX_LEFT) sel = MAX(sel - 1, 0);
	if (k == OX_RIGHT) sel = MIN(sel + 1, 117);
	if (!edit(text, 14, k) || !*text)
		return;
	for (i = 117; i >= 0; i--)
		if (begins(e[i].name, text))
			sel = i;
	for (i = 0; i < 118; i++)
		if (begins(e[i].s, text) && strlen(text) == strlen(e[i].s))
			sel = i;
}

static void every(void)
{
	if (quiz >= 0 && told && !--wait)
		ask(), redraw();
}

static void move(int x, int y)
{
	(void)x; (void)y;
	if (quiz < 0)
		redraw();
}

static void draw(void)
{
	int s = MIN((W - 24) / 18, (H - 70) / 10), x0 = (W - 18 * s) / 2, y0 = 56,
	    i, c, r, show = sel, x;

	for (i = 0; i < 118; i++) {
		place(i, &c, &r);
		x = x0 + c * s, r = y0 + r * s + (r > 6 ? s / 3 : 0);
		if (quiz < 0 && !*text && mx >= x && mx < x + s && my >= r && my <
		    r + s)
			show = i;
	}
	for (i = 0; i < 118; i++) {
		u32 q = col[e[i].k];

		place(i, &c, &r);
		x = x0 + c * s, r = y0 + r * s + (r > 6 ? s / 3 : 0);
		if (quiz >= 0)
			q = told && i == quiz ? 0x3fb56b : told == 2 && i == sel ?
			    0xe0402f : mix(q, C_BACK, 90);
		rbox(x + 1, r + 1, s - 2, s - 2, 5, q);
		if (quiz < 0 || told)
			mid(x + s / 2, r + s / 2 - 10, F_BOLD, 0xffffff, "%s",
			    e[i].s);
		if (i == show && quiz < 0)
			ring(x - 1, r - 1, s + 2, s + 2, 6, C_TEXT, 3);
		zone(ID + i, x, r, s, s);
	}
	chip(ID + 200, W - 70, 11, quiz < 0 ? "Quiz" : "Stop", quiz >= 0);
	if (quiz >= 0) {
		mid(W / 2 - 20, 14, F_TITLE, C_TEXT, "Where is %s (%s)?",
		    e[quiz].name, e[quiz].s);
		say(16, 17, F_TEXT, C_TEXT2, "%d in a row", right);
		return;
	}
	field(0, 14, 10, 170, text, "Find", 1);
	/* The free place above the middle. */
	x = x0 + 2 * s + 12;
	rbox(x, y0, s * 2 - 4, s * 2 + 10, 10, col[e[show].k]);
	say(x + 8, y0 + 4, F_TEXT, 0xffffff, "%d", show + 1);
	mid(x + s - 2, y0 + s - 10, F_TITLE, 0xffffff, "%s", e[show].s);
	say(x + s * 2 + 8, y0, F_TITLE, C_TEXT, "%s", e[show].name);
	say(x + s * 2 + 8, y0 + 32, F_TEXT, C_TEXT2, "%s, %d.%d", kind[e[show].k],
	    e[show].m / 10, e[show].m % 10);
}

APP("Elements", 760, 460, 560, 350, 50, .draw = draw, .act = act,
    .every = every, .move = move);
