/* Orvix OS - the App Store: what there is, getting it, and running it
 *
 * The applications are in the same place on GitHub as updates are, and
 * which ones there are is not asked of anybody: storelist.c is part of
 * Orvix and has the SHA-256 of each. A file is fetched, and if it is not
 * exactly the one on the list it is thrown away. It is compared again every
 * time it is opened, so one that was changed on the disk does not run
 * either. There is no other way in: not from a file, not from a web page,
 * not from the terminal.
 *
 * Installed ones are in .apps/, each in the file it came in. That it is
 * there, and right, is all there is to being installed.
 */
#include "gui.h"
#include "net.h"
#include "store.h"
#include "notes.h"

#define DIR ".apps"
#define SETTLED (25 * 1000u)		/* before looking after old ones */

static u8 state[STORE_MAX], wanted[STORE_MAX];
static int  then_open = -1;		/* once it has come */
static const char *trouble[STORE_MAX];
static int  getting = -1;
static struct http *h;
static u8  *data;
static u32  began;

#ifdef LIMITED
/* What it would fetch is in the demo as well, for a school or an office that
 * keeps GitHub out. */
extern const u8 *const store_built_in[];
#endif

static int total(void)
{
	return store_count < STORE_MAX ? store_count : STORE_MAX;
}

static char *path_of(int i, char *out)
{
	snprintf(out, FS_NAME_MAX, DIR "/%s.opk", store_apps[i].name);
	return out;
}

/* The one place where it is decided whether something may run. */
static int right(int i, const void *d, u32 n)
{
	u8 sum[32];

	if (n != store_apps[i].bytes)
		return 0;
	sha_of(32, d, n, sum);
	return !memcmp(sum, store_apps[i].sha, 32);
}

static int look(int i)
{
	char path[FS_NAME_MAX];
	struct fs_file *f = fs_find(path_of(i, path));

	return !f ? APP_ABSENT : right(i, f->data, f->size) ? APP_HERE
							     : APP_OLD;
}

static void now_is(int i, int s)
{
	int on = state[i] == APP_HERE || state[i] == APP_OLD;
	int was = on;
	const char *c = store_apps[i].category;

	state[i] = (u8)s;
	on = s == APP_HERE || s == APP_OLD;
	if (on && !was)
		rail_add(APP_COUNT + i, store_apps[i].title,
			 !strcmp(c, "games") ? 1 : !strcmp(c, "system") ? 2 : 0);
	else if (was && !on && s != APP_GETTING)
		rail_drop(APP_COUNT + i);
	gui_invalidate();
}

int store_state(int i)
{
	return i == getting || wanted[i] ? APP_GETTING : state[i];
}

const char *store_trouble(int i) { return trouble[i]; }

int store_percent(int i)
{
	if (i != getting || !h)
		return 0;
	return (int)(h->len * 100 / store_apps[i].bytes);
}

int store_find(const char *name)
{
	int i;

	for (i = 0; i < total(); i++)
		if (!strcasecmp(store_apps[i].name, name) ||
		    !strcasecmp(store_apps[i].title, name))
			return i;
	return -1;
}

int store_by_app(int id)
{
	return id >= APP_COUNT && id < APP_COUNT + total() ? id - APP_COUNT
							   : -1;
}

int store_have(void)
{
	int i, n = 0;

	for (i = 0; i < total(); i++)
		n += state[i] == APP_HERE || state[i] == APP_OLD;
	return n;
}

/* ------------------------------------------------------------------ *
 * Getting one
 * ------------------------------------------------------------------ */
static void finished(const char *bad)
{
	int i = getting;

	if (h) {
		http_stop(h);
		kfree(h);
		h = NULL;
	}
	if (data)
		big_free(data, store_apps[i].bytes + 1);
	data = NULL;
	getting = -1;
	trouble[i] = bad;
	now_is(i, look(i));
	serial_puts("[orvix] store: ");
	serial_puts(store_apps[i].name);
	serial_puts(bad ? ": " : " is installed\n");
	if (bad) {
		serial_puts(bad);
		serial_putc('\n');
	}
	if (then_open == i) {
		then_open = -1;
		if (bad)
			app_store();
		else
			store_open(i);
	} else if (!win_front() || strcmp(win_front()->title, "App Store")) {
		char open[48];

		snprintf(open, sizeof(open), ":%s", bad ? "App Store" :
			 store_apps[i].title);
		gui_notice(store_apps[i].title, bad ? bad : "It is installed",
			   NOTE_PLAIN, open);
	}
}

void store_run(int i)
{
	if (i < 0 || i >= total())
		return;
	if (state[i] == APP_HERE) {
		store_open(i);
		return;
	}
	then_open = i;
	store_get(i);
}

static void keep(int i, const void *d, u32 n)
{
	char path[FS_NAME_MAX];

	if (!right(i, d, n))
		finished("What arrived is not the application Orvix expects, "
			 "so it was thrown away.");
	else if (fs_write(path_of(i, path), d, n) < 0)
		finished("There is no room for it on the volume.");
	else
		finished(NULL);
}

#ifdef LIMITED
static void keep_own(int i)
{
	if (store_built_in[i])
		keep(i, store_built_in[i], store_apps[i].bytes);
	else
		finished("The demo could not fetch it. Is GitHub reachable "
			 "from where you are?");
}
#endif

static void begin(int i)
{
	getting = i;
	wanted[i] = 0;
	trouble[i] = NULL;
	began = timer_ms();
	gui_invalidate();
#ifdef LIMITED
	if (net_state() != NET_UP)
		return;		/* a moment, so that it can be seen */
#endif
	{
		char url[URL_MAX];

		h = kmalloc(sizeof(*h));
		data = big_alloc(store_apps[i].bytes + 1);
		if (!h || !data) {
			finished("There is not enough memory to get it.");
			return;
		}
		snprintf(url, sizeof(url), "%s%s-%s.opk",
			 store_place, store_apps[i].name, store_apps[i].version);
		http_start(h, url, NULL, data, store_apps[i].bytes + 1);
	}
}

static void fetching(void)
{
	static char why[112];
	static int shown;
	int r, pc;

#ifdef LIMITED
	if (!h) {
		if (timer_ms() - began >= 350)
			keep_own(getting);
		return;
	}
#endif
	r = http_poll(h);
	pc = store_percent(getting);

	if (r == HTTP_BUSY) {
		if (pc != shown) {
			shown = pc;
			gui_invalidate();
		}
		return;
	}
#ifdef LIMITED
	if (r == HTTP_FAILED || h->status != 200)
		keep_own(getting);
	else			/* the page has seen to the connection */
		keep(getting, data, h->len);
	return;
#endif
	if (r == HTTP_FAILED) {
		strzcpy(why, h->error, sizeof(why));
		finished(why);
	} else if (!h->secure) {
		finished("It did not come over a secure connection.");
	} else if (h->status != 200) {
		snprintf(why, sizeof(why), h->status == 404 ?
			 "It is not in the store yet. Try again later." :
			 "The store answered %d.", h->status);
		finished(why);
	} else {
		keep(getting, data, h->len);
	}
}

void store_get(int i)
{
	if (i < 0 || i >= total() || i == getting || state[i] == APP_HERE)
		return;
	trouble[i] = NULL;
	wanted[i] = 1;
	gui_invalidate();
}

void store_poll(void)
{
	static int cared;
	int i;

	if (getting >= 0) {
		fetching();
		return;
	}
	for (i = 0; i < total(); i++)
		if (wanted[i]) {
			begin(i);
			return;
		}
	/* A new Orvix has a new list. What is installed follows by itself,
	 * unless updating by itself has been turned off. */
	if (!cared && timer_ms() > SETTLED && net_state() == NET_UP) {
		cared = 1;
		for (i = 0; i < total() && !cfg(S_UPDATE); i++)
			wanted[i] = state[i] == APP_OLD;
	}
}

/* ------------------------------------------------------------------ *
 * Having one
 * ------------------------------------------------------------------ */
void store_remove(int i)
{
	char path[FS_NAME_MAX];
	struct window *w;

	if (i < 0 || i >= total() || i == getting)
		return;
	w = app_window(APP_COUNT + i);
	if (w)
		win_close(w);
	fs_delete(path_of(i, path));
	wanted[i] = 0;
	trouble[i] = NULL;
	now_is(i, APP_ABSENT);
}

int store_open(int i)
{
	char path[FS_NAME_MAX];
	struct window *w;
	struct fs_file *f;
	const char *bad;

	if (i < 0 || i >= total())
		return 0;
	w = app_window(APP_COUNT + i);
	if (w) {
		win_focus(w);
		return 1;
	}
	f = fs_find(path_of(i, path));
	if (!f || !right(i, f->data, f->size)) {
		/* From before an update, or not what it was. */
		now_is(i, look(i));
		store_get(i);
		app_store();
		return 0;
	}
	bad = opk_run((const u8 *)f->data, f->size, &store_apps[i],
		      APP_COUNT + i);
	if (bad)
		app_alert(store_apps[i].title, "It could not be started.",
			  bad);
	return !bad;
}

void store_init(void)
{
	int i;

	for (i = 0; i < total(); i++) {
#ifdef LIMITED
		char path[FS_NAME_MAX];

		if ((!strcmp(store_apps[i].name, "blocks") ||
		     !strcmp(store_apps[i].name, "colors")) &&
		    store_built_in[i] && !fs_find(path_of(i, path)))
			fs_write(path, (const char *)store_built_in[i],
				 store_apps[i].bytes);
#endif
		now_is(i, look(i));
	}
}
