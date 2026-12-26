/* Orvix OS - updating itself */
#ifndef ORVIX_UPDATE_H
#define ORVIX_UPDATE_H

#include "include/orvix.h"

void        update_init(void);		/* once the volume is loaded */
void        update_settle(void);	/* it works: no going back by itself */
void        update_poll(void);		/* often; never waits */
void        update_check(int install);	/* now, whatever the setting is */
int         update_busy(void);
int         update_pending(void);	/* worth a dot on the rail */
const char *update_line(void);		/* how things stand, in a line */
const char *update_note(void);		/* what the new one brings */
int         update_percent(void);	/* 0 to 100, or -1 */
int         update_from(const char *url);	/* and remember it */
const char *update_address(void);
u32 update_first(void);			/* the sector its first place starts at */
int         update_back(void);		/* 0, or -1: there is none */
void        app_updates(void);		/* the window */

#endif
