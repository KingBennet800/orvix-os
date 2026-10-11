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

#define GDT_ENTRIES 5

static struct gdt_entry gdt[GDT_ENTRIES];
static struct gdt_ptr   gdtp;

extern void gdt_flush(struct gdt_ptr *p);

static void set_gate(int i, u32 base, u32 limit, u8 access, u8 gran)
{
	gdt[i].base_low    = (u16)(base & 0xffff);
	gdt[i].base_mid    = (u8)((base >> 16) & 0xff);
	gdt[i].base_high   = (u8)((base >> 24) & 0xff);
	gdt[i].limit_low   = (u16)(limit & 0xffff);
	gdt[i].granularity = (u8)(((limit >> 16) & 0x0f) | (gran & 0xf0));
	gdt[i].access      = access;
}

void gdt_init(void)
{
	set_gate(0, 0, 0, 0, 0);
	set_gate(1, 0, 0xfffff, 0x9a, 0xc0);	/* ring 0 code */
	set_gate(2, 0, 0xfffff, 0x92, 0xc0);	/* ring 0 data */
	set_gate(3, 0, 0xfffff, 0xfa, 0xc0);	/* ring 3 code */
	set_gate(4, 0, 0xfffff, 0xf2, 0xc0);	/* ring 3 data */

	gdtp.limit = (u16)(sizeof(gdt) - 1);
	gdtp.base  = (u32)&gdt;
	gdt_flush(&gdtp);
}
