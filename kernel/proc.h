/* Orvix OS - store applications, each sealed off (proc.c) */
#ifndef _ORVIX_PROC_H
#define _ORVIX_PROC_H

#include "include/orvix.h"

/* What there is to run, already checked: see opk.c. */
struct prog {
	const u8 *image, *rel;
	u32 size, bss, entry, nrel;	/* rel: where to add the address */
	u32 code, fixed;		/* where its code and constants end */
	u32 heap;
	const char *name, *title;
};

const char *proc_start(const struct prog *p, int id);
void proc_poll(void);			/* a turn for each that wants one */
int  proc_busy(void);
void proc_finish(void);			/* let the closed ones finish, now */
int  proc_count(void);

/* isr.S and idt.c: from ring 3. */
struct regs;
void proc_syscall(struct regs *r);
void proc_tick(void);			/* after an interrupt */
void proc_fault(struct regs *r, const char *what);

#endif
