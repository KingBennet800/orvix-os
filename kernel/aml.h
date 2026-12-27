/* Orvix OS - what a laptop's firmware says about itself (aml.c) */
#ifndef AML_H
#define AML_H

#include "include/orvix.h"

/* The world outside, which the tables ask for by numbers. Each returns 0 if
 * that is not to be had, and then the whole question has no answer. */
enum { AML_MEMORY, AML_PORTS, AML_PCI, AML_EC, AML_CMOS };
int  aml_in(int space, u64 at, int bytes, u32 *v);
int  aml_out(int space, u64 at, int bytes, u32 v);
void aml_wait(u32 us);
u32  aml_ms(void);

struct aml_battery {
	int here;
	int charging, discharging;	/* neither: full, or held there */
	int milliwatts;			/* 1: the next ones are in mW and mWh,
					 * 0: in mA and mAh */
	int full, left, rate;		/* -1: it does not know */
};

int  aml_open(u32 room);		/* memory for all of it */
void aml_close(void);
int  aml_table(const u8 *table);	/* DSDT first, then the SSDTs */
int  aml_ready(void);			/* how many batteries there may be */
int  aml_ec_ports(u16 *data, u16 *cmd);	/* 0: it did not say */
int  aml_battery(int i, struct aml_battery *b);	/* 0: no answer */
int  aml_mains(void);			/* plugged in; -1: it did not say */
const char *aml_why(void);		/* there was no answer */
u32  aml_used(void);

/* For the test: the value of anything by its path, as text */
int  aml_ask(const char *path, char *out, int size);

#endif
