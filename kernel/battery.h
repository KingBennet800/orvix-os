/* Orvix OS - a laptop's battery (battery.c) */
#ifndef BATTERY_H
#define BATTERY_H

#include "include/orvix.h"

void battery_poll(void);	/* often; looks every so many seconds */
void battery_look(void);	/* sooner than that */
int  battery_percent(void);	/* -1: there is none, or it does not say */
int  battery_charging(void);	/* or full, but plugged in */
const char *battery_says(void);	/* "80%, about 2 h 10 min left"; "" if none */
void battery_print(void);	/* for the shell */

#endif
