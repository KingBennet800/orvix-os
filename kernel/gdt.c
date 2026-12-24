/* Orvix OS - Global Descriptor Table
 *
 * stage2 installed a throwaway GDT in low memory that will be overwritten
 * once the heap grows, so the kernel publishes its own permanent copy.
 */
#include "include/orvix.h"

struct gdt_entry {
	u16 limit_low;
	u16 base_low;
	u8  base_mid;
	u8  access;
	u8  granularity;
	u8  base_high;
} __attribute__((packed));

struct gdt_ptr {
	u16 limit;
	u32 base;
} __attribute__((packed));

#define GDT_ENTRIES 7

struct tss {
	u32 back, esp0, ss0, esp1, ss1, esp2, ss2, cr3, eip, eflags;
	u32 eax, ecx, edx, ebx, esp, ebp, esi, edi;
	u32 es, cs, ss, ds, fs, gs, ldt;
	u16 trap, iomap;
} __attribute__((packed));

/* One for the way in from ring 3, which needs to know what stack to use.
 * One that a double fault switches to, because what goes wrong then is
 * mostly the stack itself. */
static struct tss tss, tss2;
static u8 stack2[8192] __attribute__((aligned(16)));

static struct gdt_entry gdt[GDT_ENTRIES];
static struct gdt_ptr   gdtp;

extern void gdt_flush(struct gdt_ptr *p);
extern void tss_load(void);

static void set_gate(int i, u32 base, u32 limit, u8 access, u8 gran)
{
	gdt[i].base_low    = (u16)(base & 0xffff);
	gdt[i].base_mid    = (u8)((base >> 16) & 0xff);
	gdt[i].base_high   = (u8)((base >> 24) & 0xff);
	gdt[i].limit_low   = (u16)(limit & 0xffff);
	gdt[i].granularity = (u8)(((limit >> 16) & 0x0f) | (gran & 0xf0));
	gdt[i].access      = access;
}

void gdt_stack(u32 top) { tss.esp0 = top; }

static __attribute__((noreturn)) void double_fault(void)
{
	double_fault_report(tss.eip, tss.esp);
	for (;;)
		hlt();
}

/* Once paging is on: the second one brings its own idea of where the page
 * tables are. */
void gdt_double_fault(void)
{
	__asm__ volatile("movl %%cr3, %0" : "=r"(tss2.cr3));
}

void gdt_init(void)
{
	set_gate(0, 0, 0, 0, 0);
	set_gate(1, 0, 0xfffff, 0x9a, 0xc0);	/* ring 0 code */
	set_gate(2, 0, 0xfffff, 0x92, 0xc0);	/* ring 0 data */
	set_gate(3, 0, 0xfffff, 0xfa, 0xc0);	/* ring 3 code */
	set_gate(4, 0, 0xfffff, 0xf2, 0xc0);	/* ring 3 data */

	/* An I/O map that is past the end allows no ports at all. */
	tss.ss0 = tss2.ss0 = tss2.ss = SEL_DATA;
	tss.iomap = tss2.iomap = sizeof(tss);
	tss2.esp = tss2.esp0 = (u32)stack2 + sizeof(stack2) - 16;
	tss2.eip = (u32)double_fault;
	tss2.eflags = 2;
	tss2.cs = SEL_CODE;
	tss2.ds = tss2.es = tss2.fs = tss2.gs = SEL_DATA;
	set_gate(5, (u32)&tss, sizeof(tss) - 1, 0x89, 0);
	set_gate(6, (u32)&tss2, sizeof(tss2) - 1, 0x89, 0);

	gdtp.limit = (u16)(sizeof(gdt) - 1);
	gdtp.base  = (u32)&gdt;
	gdt_flush(&gdtp);
	tss_load();
}
