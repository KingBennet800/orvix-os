/* Capitals. */
#include "kit.h"

static const struct { const char *land, *city; } c[] = {
	/* Europe, 40 */
	{"Albania","Tirana"},{"Austria","Vienna"},{"Belgium","Brussels"},
	{"Bulgaria","Sofia"},{"Croatia","Zagreb"},{"Cyprus","Nicosia"},
	{"Czechia","Prague"},{"Denmark","Copenhagen"},{"Estonia","Tallinn"},
	{"Finland","Helsinki"},{"France","Paris"},{"Germany","Berlin"},
	{"Greece","Athens"},{"Hungary","Budapest"},{"Iceland","Reykjavik"},
	{"Ireland","Dublin"},{"Italy","Rome"},{"Latvia","Riga"},
	{"Lithuania","Vilnius"},{"Luxembourg","Luxembourg City"},
	{"Malta","Valletta"},{"Moldova","Chisinau"},{"Montenegro","Podgorica"},
	{"Netherlands","Amsterdam"},{"North Macedonia","Skopje"},
	{"Norway","Oslo"},{"Poland","Warsaw"},{"Portugal","Lisbon"},
	{"Romania","Bucharest"},{"Russia","Moscow"},{"Serbia","Belgrade"},
	{"Slovakia","Bratislava"},{"Slovenia","Ljubljana"},{"Spain","Madrid"},
	{"Sweden","Stockholm"},{"Switzerland","Bern"},{"Turkey","Ankara"},
	{"Ukraine","Kyiv"},{"United Kingdom","London"},{"Belarus","Minsk"},
	/* Asia and Oceania, 32 */
	{"Afghanistan","Kabul"},{"Armenia","Yerevan"},{"Australia","Canberra"},
	{"Azerbaijan","Baku"},{"Bangladesh","Dhaka"},{"Bhutan","Thimphu"},
	{"Cambodia","Phnom Penh"},{"China","Beijing"},{"Georgia","Tbilisi"},
	{"India","New Delhi"},{"Indonesia","Jakarta"},{"Iran","Tehran"},
	{"Iraq","Baghdad"},{"Japan","Tokyo"},{"Jordan","Amman"},
	{"Kazakhstan","Astana"},{"Kuwait","Kuwait City"},{"Laos","Vientiane"},
	{"Lebanon","Beirut"},{"Malaysia","Kuala Lumpur"},
	{"Mongolia","Ulaanbaatar"},{"Nepal","Kathmandu"},
	{"New Zealand","Wellington"},{"Oman","Muscat"},{"Pakistan","Islamabad"},
	{"Philippines","Manila"},{"Qatar","Doha"},{"Saudi Arabia","Riyadh"},
	{"South Korea","Seoul"},{"Thailand","Bangkok"},{"Uzbekistan","Tashkent"},
	{"Vietnam","Hanoi"},
	/* Africa, 27 */
	{"Algeria","Algiers"},{"Angola","Luanda"},{"Botswana","Gaborone"},
	{"Cameroon","Yaounde"},{"Chad","N'Djamena"},{"Egypt","Cairo"},
	{"Ethiopia","Addis Ababa"},{"Ghana","Accra"},{"Kenya","Nairobi"},
	{"Libya","Tripoli"},{"Madagascar","Antananarivo"},{"Mali","Bamako"},
	{"Morocco","Rabat"},{"Mozambique","Maputo"},{"Namibia","Windhoek"},
	{"Niger","Niamey"},{"Nigeria","Abuja"},{"Rwanda","Kigali"},
	{"Senegal","Dakar"},{"Somalia","Mogadishu"},{"Sudan","Khartoum"},
	{"Togo","Lome"},{"Tunisia","Tunis"},{"Uganda","Kampala"},
	{"Zambia","Lusaka"},{"Zimbabwe","Harare"},{"Sierra Leone","Freetown"},
	/* The Americas, 21 */
	{"Argentina","Buenos Aires"},{"Bahamas","Nassau"},{"Brazil","Brasilia"},
	{"Canada","Ottawa"},{"Chile","Santiago"},{"Colombia","Bogota"},
	{"Costa Rica","San Jose"},{"Cuba","Havana"},
	{"Dominican Republic","Santo Domingo"},{"Ecuador","Quito"},
	{"El Salvador","San Salvador"},{"Guatemala","Guatemala City"},
	{"Haiti","Port-au-Prince"},{"Honduras","Tegucigalpa"},
	{"Jamaica","Kingston"},{"Mexico","Mexico City"},{"Nicaragua","Managua"},
	{"Peru","Lima"},{"United States","Washington"},{"Uruguay","Montevideo"},
	{"Venezuela","Caracas"} };
static const short from[6] = { 0, 40, 72, 99, 120, 0 };
static const char *const pn[5] = { "Europe", "Asia and Oceania", "Africa",
				   "Americas", "All" };
static u8 miss[120];
static int part = 4, way, now, pick[4], told = -1, wait, right, all, row, most;

static void ask(void)
{
	int a = part < 4 ? from[part] : 0, b = part < 4 ? from[part + 1] : 120, i,
	    k, t, was = now;

	for (t = 0; t < 40; t++) {		/* what was wrong, more often */
		now = a + rnd(b - a);
		if (now != was && (miss[now] || rnd(3) == 0 || t > 30))
			break;
	}
	for (i = 0; i < 4; i++) {
		pick[i] = a + rnd(b - a);
		for (k = 0; k < i; k++)
			if (pick[k] == pick[i])
				break;
		if (k < i || pick[i] == now)
			i--;
	}
	pick[rnd(4)] = now;
	told = -1;
	redraw();
}

static void start(void) { most = best(0); ask(); }

static void act(int k)
{
	redraw();
	if (k >= ID + 10 && k < ID + 15) { part = k - ID - 10; ask(); return; }
	if (k == 'w') { way = !way; ask(); return; }
	if (k >= '1' && k <= '4') k = ID + k - '1';
	k -= ID;
	if (k < 0 || k > 3 || told >= 0)
		return;
	told = k;
	all++;
	if (pick[k] == now) {
		right++, row++;
		miss[now] = miss[now] ? miss[now] - 1 : 0;
		most = best(row);
		ox->beep(780, 60);
		wait = 14;
	} else {
		row = 0;
		miss[now] = 2;
		ox->beep(200, 140);
		wait = 44;
	}
}

static void every(void)
{
	if (told >= 0 && !--wait)
		ask();
}

static void draw(void)
{
	int i, x = 14;

	for (i = 0; i < 5; i++)
		x = chip(ID + 10 + i, x, 11, pn[i], part == i);
	chip('w', W - 78, 11, "Turn", way);
	mid(W / 2, 72, F_TEXT, C_TEXT2, way ? "is the capital of" :
	    "The capital of");
	mid(W / 2, way ? 46 : 96, F_TITLE, C_TEXT, "%s", way ? c[now].city :
	    c[now].land);
	for (i = 0; i < 4; i++) {
		int w = (W - 44) / 2, h = MIN((H - 210) / 2, 90), bx = 16 + (i &
			1) * (w + 12), y = 144 + (i >> 1) * (h + 12), hit = told
			>= 0 && pick[i] == now, no = told == i && !hit;
		u32 back = hit ? 0x3fae5a : no ? 0xe0402f : C_CHIP;

		rbox(bx, y, w, h, 14, back);
		mid(bx + w / 2, y + h / 2 - 11, F_BOLD, hit || no ? 0xffffff :
		    C_TEXT, "%s", way ? c[pick[i]].land : c[pick[i]].city);
		zone(ID + i, bx, y, w, h);
	}
	mid(W / 2, H - 34, F_TEXT, C_TEXT2, "%d of %d right   %d in a row   "
	    "Best %d", right, all, row, most);
}

APP("Capitals", 580, 400, 500, 340, 50, .start = start, .draw = draw,
    .act = act, .every = every);
