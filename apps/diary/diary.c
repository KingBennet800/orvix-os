/* A diary. With a word, the pages are run through a cipher made of it:
 * ChaCha20, whose key is the word stirred many times over. */
#include "kit.h"

#define ROOM 1500
static char text[ROOM + 1], pass[24], typed[24];
static int day, locked, asking, seen[31], shown_month = -1;
static u32 key[8];
static int first = 1 << 30;			/* the oldest page there is */

struct page { char mark[4]; u32 nonce[3]; u32 check; char t[ROOM + 1]; };
static struct page pg;

#define ROL(v, n) ((v) << (n) | (v) >> (32 - (n)))
#define QR(a, b, c, d) a += b, d = ROL(d ^ a, 16), c += d, b = ROL(b ^ c, 12), \
		       a += b, d = ROL(d ^ a, 8), c += d, b = ROL(b ^ c, 7)

static void block(const u32 *k, const u32 *nonce, u32 n, u32 *out)
{
	u32 s[16] = { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574 }, x[16];
	int i;

	for (i = 0; i < 8; i++) s[4 + i] = k[i];
	s[12] = n, s[13] = nonce[0], s[14] = nonce[1], s[15] = nonce[2];
	memcpy(x, s, sizeof(x));
	for (i = 0; i < 10; i++) {
		QR(x[0], x[4], x[8], x[12]); QR(x[1], x[5], x[9], x[13]);
		QR(x[2], x[6], x[10], x[14]); QR(x[3], x[7], x[11], x[15]);
		QR(x[0], x[5], x[10], x[15]); QR(x[1], x[6], x[11], x[12]);
		QR(x[2], x[7], x[8], x[13]); QR(x[3], x[4], x[9], x[14]);
	}
	for (i = 0; i < 16; i++) out[i] = x[i] + s[i];
}

static void make_key(const char *w)
{
	static const u32 none[3] = { 0, 0, 0 };
	u32 o[16];
	int i;

	memset(key, 0, sizeof(key));
	for (i = 0; w[i]; i++)
		key[i / 4 % 8] ^= (u32)(u8)w[i] << i % 4 * 8;
	key[7] ^= (u32)i << 24;
	for (i = 0; i < 60000; i++) {		/* slow on purpose */
		block(key, none, (u32)i, o);
		memcpy(key, o, sizeof(key));
	}
}

static void stir(struct page *p)
{
	u32 o[16];
	char *t = (char *)&p->check;
	int i, n = (int)sizeof(p->t) + 4;

	for (i = 0; i < n; i++) {
		if (i % 64 == 0)
			block(key, p->nonce, (u32)(i / 64), o);
		t[i] ^= ((char *)o)[i % 64];
	}
}

static u32 sum(const char *t)
{
	u32 v = 5381;

	while (*t) v = v * 33 ^ (u8)*t++;
	return v;
}

static char *name(int n)
{
	static char t[24];
	int y, m, dd;

	day_of(n, &y, &m, &dd);
	ox->format(t, sizeof(t), "%d-%02d-%02d", y, m, dd);
	return t;
}

/* Is there a page, and can it be read? 0 none, 1 yes, -1 not with this word */
static int get(int n)
{
	memset(&pg, 0, sizeof(pg));
	if (!load(name(n), &pg, sizeof(pg)))
		return 0;
	if (pg.mark[0] == 'L')
		stir(&pg);
	pg.t[ROOM] = 0;
	return pg.check == sum(pg.t) ? 1 : -1;
}

static void put(void)
{
	int i;

	if (!*text) {
		ox->remove(name(day));
	} else {
		memset(&pg, 0, sizeof(pg));
		strlcpy(pg.t, text, sizeof(pg.t));
		pg.check = sum(pg.t);
		pg.mark[0] = 'P';
		if (*pass) {
			pg.mark[0] = 'L';
			for (i = 0; i < 3; i++) pg.nonce[i] = ox->random();
			stir(&pg);
		}
		save(name(day), &pg, sizeof(pg));
		if (day < first) {
			first = day;
			save("first", &first, sizeof(first));
		}
	}
	shown_month = -1;
}

static void turn(int to)
{
	if (to > today())
		return;
	day = to;
	text[0] = 0;
	if (get(day) == 1)
		strlcpy(text, pg.t, sizeof(text));
	redraw();
}

static void start(void)
{
	char t[8];

	day = today();
	load("first", &first, sizeof(first));
	locked = load("locked", t, 1);
	if (!locked)
		turn(day);
}

static void unlock(void)
{
	make_key(typed);
	memset(&pg, 0, sizeof(pg));
	load("lock", &pg, sizeof(pg));
	stir(&pg);
	pg.t[ROOM] = 0;
	if (pg.check == sum(pg.t) && !strcmp(pg.t, "orvix")) {
		strlcpy(pass, typed, sizeof(pass));
		locked = 0;
		turn(day);
	} else {
		ox->beep(180, 200);
		ox->notice("That is not the word.");
	}
	typed[0] = 0;
	redraw();
}

/* Every page once more, with the new word or with none. */
static void lock_with(const char *w)
{
	static struct page old;
	u32 was[8], next[8];
	int n, i;

	memcpy(was, key, sizeof(was));
	if (*w) make_key(w);
	memcpy(next, key, sizeof(next));
	/* The word goes first: a page that is not locked yet can be read
	 * with a lock on the rest, and not the other way round. */
	if (*w) {
		memset(&pg, 0, sizeof(pg));
		pg.mark[0] = 'L';
		strlcpy(pg.t, "orvix", sizeof(pg.t));
		pg.check = sum(pg.t);
		for (i = 0; i < 3; i++) pg.nonce[i] = ox->random();
		stir(&pg);
		save("lock", &pg, sizeof(pg));
		save("locked", "1", 1);
	}
	for (n = first; n <= today(); n++) {
		memcpy(key, was, sizeof(key));
		if (get(n) != 1)
			continue;
		old = pg;
		old.mark[0] = *w ? 'L' : 'P';
		old.check = sum(old.t);
		if (*w) {
			memcpy(key, next, sizeof(key));
			for (i = 0; i < 3; i++) old.nonce[i] = ox->random();
			stir(&old);
		}
		save(name(n), &old, sizeof(old));
	}
	memcpy(key, next, sizeof(key));
	strlcpy(pass, w, sizeof(pass));
	if (*w) {
		ox->notice("The diary is locked with that word.");
	} else {
		ox->remove("lock");
		ox->remove("locked");
		ox->notice("The lock is off.");
	}
}

static void act(int k)
{
	int n = (int)strlen(text);

	redraw();
	if (locked || asking) {
		if (k == '\n' || k == ID + 40) {
			if (locked) unlock();
			else if (*typed) lock_with(typed), typed[0] = 0, asking =
					 0;
		} else if (k == ID + 41 || k == 27) asking = 0, typed[0] = 0;
		else edit(typed, 22, k);
		return;
	}
	if (k == OX_UP || k == ID + 32) turn(day - 1);
	else if (k == OX_DOWN || k == ID + 33) turn(day + 1);
	else if (k >= ID && k < ID + 31) {
		int y, m, dd;

		day_of(day, &y, &m, &dd);
		turn(day_no(y, m, k - ID + 1));
	} else if (k == ID + 34) {
		if (*pass) lock_with("");
		else asking = 1;
	} else if (k == '\n' && n < ROOM - 1) {
		text[n] = '\n', text[n + 1] = 0;
		put();
	} else if (edit(text, ROOM, k)) put();
}

static void draw(void)
{
	int y, m, dd, i, x, w = W - 236, cy, lines = 0;
	char *s, *e;

	if (locked || asking) {
		mid(W / 2, H / 2 - 100, F_TITLE, C_TEXT, locked ?
		    "This diary is locked" : "Lock it with a word");
		mid(W / 2, H / 2 - 66, F_TEXT, C_TEXT2, locked ?
		    "What is the word?" : "Longer is better. If you forget it, "
		    "the pages are gone.");
		for (i = 0; typed[i]; i++)
			kb[i] = '*';
		kb[i] = 0;
		{
			char t[24];

			strlcpy(t, kb, sizeof(t));
			field(0, W / 2 - 140, H / 2 - 30, 280, t, "", 1);
		}
		btn(ID + 40, W / 2 - (locked ? 60 : 130), H / 2 + 24, 120, 36,
		    locked ? "Open" : "Lock", 1);
		if (!locked)
			btn(ID + 41, W / 2 + 10, H / 2 + 24, 120, 36, "Not now",
			    0);
		return;
	}
	day_of(day, &y, &m, &dd);
	if (shown_month != y * 12 + m) {
		shown_month = y * 12 + m;
		for (i = 0; i < 31; i++)
			seen[i] = i < month_len(y, m) && get(day_no(y, m, i + 1));
	}
	say(18, 14, F_BOLD, C_TEXT, "%s %d", month_name[m], y);
	for (i = 0; i < 7; i++)
		mid(30 + i * 28, 46, F_TEXT, C_TEXT3, "%c", day_name[i][0]);
	for (i = 1; i <= month_len(y, m); i++) {
		int at = i - 1 + weekday(day_no(y, m, 1));

		x = 30 + at % 7 * 28, cy = 82 + at / 7 * 30;
		if (i == dd)
			disc(x, cy, 14, C_FILL);
		else if (seen[i - 1])
			disc(x, cy, 14, C_CHIP);
		mid(x, cy - 10, seen[i - 1] ? F_BOLD : F_TEXT, i == dd ? 0xffffff
		    : day_no(y, m, i) > today() ? C_LINE : C_TEXT, "%d", i);
		zone(ID + i - 1, x - 14, cy - 14, 28, 28);
	}
	btn(ID + 34, 16, H - 50, 196, 34, *pass ? "Take the lock off" :
	    "Lock it with a word", 0);
	rbox(228, 12, W - 240, H - 24, 14, C_FIELD);
	say(246, 24, F_TITLE, C_TEXT, "%s, %s %d", day_name[weekday(day)],
	    month_name[m], dd);
	x = W - 88;
	chip(ID + 32, x, 22, "<", 0);
	chip(day < today() ? ID + 33 : 0, x + 36, 22, ">", 0);
	for (i = 0; 84 + i * 25 < H - 24; i++)
		box(246, 86 + i * 25, W - 276, 1, C_LINE);
	cy = 64;
	if (!*text)
		say(246, cy, F_TEXT, C_TEXT3, "Dear diary...");
	for (s = text; ; s = e + 1) {		/* a line at a time */
		static char l[ROOM + 2];
		int n = 0, sp = -1;

		for (e = s; *e && *e != '\n'; e++) {
			l[n++] = *e, l[n] = 0;
			if (*e == ' ')
				sp = n;
			if (ox->text_w(l, F_TEXT) > w - 42) {
				if (sp > 0) e -= n - sp, l[sp] = 0;
				else l[n - 1] = 0, e--;
				if (*e != ' ') e--;
				break;
			}
		}
		if (cy < H - 40)
			ox->text(246, cy, l[0] && n ? l : "", F_TEXT, C_TEXT);
		if (!*e || e[1] == 0) {
			if (*e == '\n') cy += 25, n = 0;
			if (*text)
				box(247 + (n ? ox->text_w(l, F_TEXT) : 0), cy, 2,
				    19, C_ACC);
			break;
		}
		cy += 25;
		if (++lines > 60)
			break;
	}
}

APP("Diary", 720, 440, 560, 330, .start = start, .draw = draw, .act = act);
