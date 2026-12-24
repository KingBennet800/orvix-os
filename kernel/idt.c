/* Orvix OS - Interrupt Descriptor Table, 8259 PIC remap, fault reporting */
#include "include/orvix.h"
#include "proc.h"

struct idt_entry {
	u16 base_low;
	u16 sel;
	u8  zero;
	u8  flags;
	u16 base_high;
} __attribute__((packed));

struct idt_ptr {
	u16 limit;
	u32 base;
} __attribute__((packed));

static struct idt_entry idt[256];
static struct idt_ptr   idtp;

extern void idt_flush(struct idt_ptr *p);

/* stubs from isr.S */
extern void isr0(void),  isr1(void),  isr2(void),  isr3(void);
extern void isr4(void),  isr5(void),  isr6(void),  isr7(void);
extern void isr8(void),  isr9(void),  isr10(void), isr11(void);
extern void isr12(void), isr13(void), isr14(void), isr15(void);
extern void isr16(void), isr17(void), isr18(void), isr19(void);
extern void isr20(void), isr21(void), isr22(void), isr23(void);
extern void isr24(void), isr25(void), isr26(void), isr27(void);
extern void isr28(void), isr29(void), isr30(void), isr31(void);
extern void sys_entry(void);
extern void irq0(void),  irq1(void),  irq2(void),  irq3(void);
extern void irq4(void),  irq5(void),  irq6(void),  irq7(void);
extern void irq8(void),  irq9(void),  irq10(void), irq11(void);
extern void irq12(void), irq13(void), irq14(void), irq15(void);

static void *const isr_table[32] = {
	isr0,  isr1,  isr2,  isr3,  isr4,  isr5,  isr6,  isr7,
	isr8,  isr9,  isr10, isr11, isr12, isr13, isr14, isr15,
	isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23,
	isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31
};

static void *const irq_table[16] = {
	irq0,  irq1,  irq2,  irq3,  irq4,  irq5,  irq6,  irq7,
	irq8,  irq9,  irq10, irq11, irq12, irq13, irq14, irq15
};

static irq_handler_t handlers[16];

static const char *const fault_name[32] = {
	"Divide by zero", "Debug", "Non-maskable interrupt", "Breakpoint",
	"Overflow", "Bound range exceeded", "Invalid opcode",
	"Device not available", "Double fault", "Coprocessor overrun",
	"Invalid TSS", "Segment not present", "Stack-segment fault",
	"General protection fault", "Page fault", "Reserved",
	"x87 FPU error", "Alignment check", "Machine check",
	"SIMD floating-point exception", "Virtualisation exception",
	"Control protection exception", "Reserved", "Reserved",
	"Reserved", "Reserved", "Reserved", "Reserved",
	"Hypervisor injection", "VMM communication", "Security exception",
	"Reserved"
};

static void set_gate(int n, void *handler, u16 sel, u8 flags)
{
	u32 base = (u32)handler;

	idt[n].base_low  = (u16)(base & 0xffff);
	idt[n].base_high = (u16)((base >> 16) & 0xffff);
	idt[n].sel       = sel;
	idt[n].zero      = 0;
	idt[n].flags     = flags;
}

/* ------------------------------------------------------------------ *
 * 8259A: move the IRQ lines off vectors 0x08-0x0F (which collide with
 * CPU exceptions) and onto 0x20-0x2F.
 * ------------------------------------------------------------------ */
#define PIC1      0x20
#define PIC1_DATA 0x21
#define PIC2      0xa0
#define PIC2_DATA 0xa1

static void pic_remap(void)
{
	u8 mask1 = inb(PIC1_DATA);
	u8 mask2 = inb(PIC2_DATA);

	outb(PIC1, 0x11);  io_wait();		/* ICW1: init + ICW4   */
	outb(PIC2, 0x11);  io_wait();
	outb(PIC1_DATA, 0x20); io_wait();	/* ICW2: vector offset */
	outb(PIC2_DATA, 0x28); io_wait();
	outb(PIC1_DATA, 0x04); io_wait();	/* ICW3: slave on IR2  */
	outb(PIC2_DATA, 0x02); io_wait();
	outb(PIC1_DATA, 0x01); io_wait();	/* ICW4: 8086 mode     */
	outb(PIC2_DATA, 0x01); io_wait();

	(void)mask1; (void)mask2;
	outb(PIC1_DATA, 0xfb);			/* only cascade open   */
	outb(PIC2_DATA, 0xff);
}

static void pic_unmask(int irq)
{
	u16 port = (irq < 8) ? PIC1_DATA : PIC2_DATA;
	u8  bit  = (u8)(1u << (irq & 7));

	outb(port, (u8)(inb(port) & ~bit));
}

static void pic_mask(int irq)
{
	u16 port = (irq < 8) ? PIC1_DATA : PIC2_DATA;
	u8  bit  = (u8)(1u << (irq & 7));

	outb(port, (u8)(inb(port) | bit));
}

void irq_install(int irq, irq_handler_t h)
{
	if (irq < 0 || irq > 15)
		return;
	handlers[irq] = h;
	pic_unmask(irq);
	if (irq >= 8)
		pic_unmask(2);		/* keep the cascade line open */
}

void irq_uninstall(int irq)
{
	if (irq < 0 || irq > 15)
		return;
	handlers[irq] = NULL;
	pic_mask(irq);
}

/* ------------------------------------------------------------------ *
 * Dispatchers (called from isr.S)
 * ------------------------------------------------------------------ */
void irq_dispatch(struct regs *r)
{
	int irq = (int)r->int_no - 32;

	if (r->int_no == 0x80) {
		proc_syscall(r);
		return;
	}

	if (irq >= 0 && irq < 16 && handlers[irq])
		handlers[irq](r);

	if (irq >= 8)
		outb(PIC2, 0x20);	/* EOI to the slave  */
	outb(PIC1, 0x20);		/* EOI to the master */
	if ((r->cs & 3) == 3)
		proc_tick();
}

void fault_handler(struct regs *r)
{
	u32 cr2 = 0;
	const char *name;

	if (r->int_no == 14)
		__asm__ volatile("movl %%cr2, %0" : "=r"(cr2));

	/* An application may do itself harm and nothing else. What the
	 * hardware has to say (NMI, machine check) is not its doing. */
	if ((r->cs & 3) == 3 && r->int_no != 2 && r->int_no != 8 &&
	    r->int_no != 18)
		proc_fault(r, fault_name[r->int_no & 31]);

	name = (r->int_no < 32) ? fault_name[r->int_no] : "Unknown";

	console_panic_mode();
	console_set_color(VGA_WHITE, VGA_RED);
	kprintf("\n*** ORVIX FAULT: %s (int %u, err 0x%x) ***\n",
		name, r->int_no, r->err_code);
	kprintf("  eax=%p ebx=%p ecx=%p edx=%p\n",
		(void *)r->eax, (void *)r->ebx, (void *)r->ecx, (void *)r->edx);
	kprintf("  esi=%p edi=%p ebp=%p esp=%p\n",
		(void *)r->esi, (void *)r->edi, (void *)r->ebp, (void *)&r->eip);
	kprintf("  eip=%p  cs=0x%x  eflags=%p  ds=0x%x\n",
		(void *)r->eip, r->cs & 0xffff, (void *)r->eflags,
		r->ds & 0xffff);
	if (r->int_no == 14)
		kprintf("  faulting address cr2=%p  (%s, %s, %s)\n",
			(void *)cr2,
			(r->err_code & 1) ? "protection" : "not present",
			(r->err_code & 2) ? "write" : "read",
			(r->err_code & 4) ? "user" : "kernel");

	panic("unhandled CPU exception %u", r->int_no);
}

void double_fault_report(u32 eip, u32 esp)
{
	console_panic_mode();
	console_set_color(VGA_WHITE, VGA_RED);
	kprintf("\n*** ORVIX FAULT: Double fault ***\n  eip=%p esp=%p\n",
		(void *)eip, (void *)esp);
	panic("the kernel ran out of stack, or its stack is damaged");
}

void idt_init(void)
{
	int i;

	memset(idt, 0, sizeof(idt));
	pic_remap();

	for (i = 0; i < 32; i++)
		set_gate(i, isr_table[i], 0x08, 0x8e);
	set_gate(8, 0, SEL_DOUBLE, 0x85);	/* a task of its own */
	for (i = 0; i < 16; i++)
		set_gate(32 + i, irq_table[i], 0x08, 0x8e);

	set_gate(0x80, sys_entry, 0x08, 0xee);	/* ring 3 may */

	idtp.limit = (u16)(sizeof(idt) - 1);
	idtp.base  = (u32)&idt;
	idt_flush(&idtp);
}
