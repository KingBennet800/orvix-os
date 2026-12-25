/* Orvix OS - the App Store (store.c, storewin.c, storelist.c) */
#ifndef _ORVIX_STORE_H
#define _ORVIX_STORE_H

#include "include/orvix.h"

#define STORE_MAX 200			/* with Orvix's own, less than 255 */

struct store_app {
	const char *name, *version, *title, *category, *summary, *about;
	u8  shelf;			/* of store_shelf */
	u32 bytes;
	u8  sha[32];
	const char *icon;		/* SVG */
};

/* storelist.c, made by tools/mkpkg.py: what may be installed. */
extern const struct store_app store_apps[];
extern const int store_count;
extern const char *const store_shelf[];
extern const int store_shelves;
extern const char store_place[];	/* where they are fetched from */

enum { APP_ABSENT, APP_GETTING, APP_OLD, APP_HERE };

void        store_init(void);		/* once the files are there */
void        store_poll(void);
int         store_state(int i);
int         store_percent(int i);	/* while getting it */
const char *store_trouble(int i);	/* why it did not come, or NULL */
void        store_get(int i);
void        store_remove(int i);
int         store_open(int i);
void        store_run(int i);		/* get it if need be, and open it */
int         store_find(const char *name);
int         store_by_app(int id);	/* from an APP_* number, or -1 */
int         store_have(void);		/* how many are installed */

void app_store(void);			/* the window */

/* opk.c: NULL if it was started, or why not. */
const char *opk_run(const u8 *d, u32 n, const struct store_app *a, int id);

#endif
