/* Orvix OS - long mode back out to 32-bit protected mode
 *
 * UEFI hands control to a 64-bit application with paging on. The kernel
 * is 32-bit and sets up its own paging, so the CPU has to be walked back
 * out the way it came in. Intel's order is not negotiable:
 *
 *   1. leave 64-bit mode for compatibility mode, by far-jumping to a
 *      code segment with L=0 and D=1
 *   2. turn paging off (CR0.PG), which is only legal once you are not
 *      in 64-bit mode
 *   3. clear EFER.LME, which is what actually leaves long mode
 *   4. clear CR4.PAE, so the kernel's own 4 MiB PSE pages work
 *
 * The whole blob is copied into low memory before it runs, because the
 * loader image may live above 4 GiB where 32-bit code cannot reach it.
 * Every reference inside it is therefore RIP-relative or computed at
 * run time: the code works wherever it is put.
 *
 * Entry: RDI = kernel entry point, RSI = &boot_info.
 *
 * That is the System V ABI, not the Microsoft one UEFI itself uses.
 * This file is compiled by the host gcc, whose default is System V;
 * only the calls that go *into* firmware carry the ms_abi attribute.
 * Reading RCX and RDX here instead looks right, assembles fine, and
 * leaves the kernel jumping into whatever happened to be in those
 * registers -- which cost an afternoon.
 */

	.section .text
	.globl enter_protected
	.globl enter_protected_end

	.code64
	.align 16
enter_protected:
	cli

	/* %edi already holds the entry point. Move the boot_info pointer
	 * to where the kernel looks for it, and do it before anything
	 * else touches a register. */
	movl	%esi, %ebx

	/* Point the GDT descriptor at our own table, wherever we landed. */
	leaq	gdt(%rip), %rax
	movq	%rax, gdt_base(%rip)
	lgdt	gdtr(%rip)

	/* Same for the far pointer: 32-bit offset, 16-bit selector. */
	leaq	compat32(%rip), %rax
	movl	%eax, far_off(%rip)

	ljmpl	*far_ptr(%rip)

	.code32
compat32:
	/* Compatibility mode: 32-bit, but still inside long mode with
	 * paging on. Reload the data segments from the new GDT first. */
	movw	$0x10, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %fs
	movw	%ax, %gs
	movw	%ax, %ss
	movl	$0x7c00, %esp

	/* Paging off. */
	movl	%cr0, %eax
	andl	$0x7fffffff, %eax
	movl	%eax, %cr0

	xorl	%eax, %eax
	movl	%eax, %cr3

	/* EFER.LME off - this is the instruction that leaves long mode. */
	movl	$0xc0000080, %ecx
	rdmsr
	andl	$0xfffffeff, %eax	/* bit 8 */
	wrmsr

	/* PAE off, so CR4.PSE and 4 MiB pages behave as the kernel
	 * expects when it enables paging for itself. */
	movl	%cr4, %eax
	andl	$0xffffffdf, %eax	/* bit 5 */
	movl	%eax, %cr4

	/* Plain 32-bit protected mode, flat segments, paging off: exactly
	 * what stage2 hands over. EAX = 0 marks an Orvix boot_info. */
	xorl	%eax, %eax
	jmp	*%edi

	.align 8
far_ptr:
far_off:
	.long	0			/* offset, filled in above */
	.word	0x08			/* 32-bit code selector      */

	.align 16
gdt:
	.quad	0x0000000000000000	/* null                      */
	.quad	0x00cf9a000000ffff	/* 0x08 code32, base 0, 4 GiB */
	.quad	0x00cf92000000ffff	/* 0x10 data32               */
gdt_end:

	.align 8
gdtr:
	.word	gdt_end - gdt - 1
gdt_base:
	.quad	0

enter_protected_end:
