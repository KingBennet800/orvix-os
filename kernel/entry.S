/*
 * Orvix OS - kernel entry
 *
 * Reached in 32-bit protected mode with a flat GDT already loaded.
 * Two possible callers:
 *   - Orvix stage2: EAX = 0,          EBX = &boot_info
 *   - Multiboot 1 : EAX = 0x2BADB002, EBX = &multiboot_info
 */

	.set MB_MAGIC,  0x1BADB002
	.set MB_FLAGS,  0x00000003		/* page align + meminfo */
	.set MB_CHECK,  -(MB_MAGIC + MB_FLAGS)

/* The first bytes of the image, because the first bytes of the image are
 * where both of Orvix's own loaders jump.
 *
 * They jump to a flat address -- 1 MiB -- not to an ELF entry point,
 * because by then the kernel is a flat binary with no headers left to
 * read. Without this jump, execution starts on the Multiboot header
 * below and runs it as code. That is not as harmless as it sounds: the
 * checksum word begins 0xFB, which decodes as STI, so the kernel came up
 * with interrupts enabled before it had an IDT, and the `cli` at the top
 * of _kstart was stepped over entirely. It survived only because the PIC
 * is masked until a driver asks for a line -- and the moment the
 * keyboard driver unmasked IRQ1, a scancode the firmware had left
 * behind was delivered and typed itself at the prompt.
 *
 * Multiboot only requires the header to be 4-byte aligned within the
 * first 8 KiB, not to be at offset zero, so a GRUB boot is unaffected --
 * and that path enters at the ELF entry point anyway. */
	.section .multiboot, "a"
	.align 4
	jmp	_kstart
	.align 4
	.long	MB_MAGIC
	.long	MB_FLAGS
	.long	MB_CHECK

	.section .bss
	.align 4096
	.globl stack_guard
stack_guard:
	.skip 4096				/* left out by paging.c */
	.globl kernel_stack_bottom
	.globl kernel_stack_top
kernel_stack_bottom:
	.skip 65536				/* 64 KiB kernel stack */
kernel_stack_top:

	/* At 1 MiB + 512 exactly, and nothing between the jump above and
	 * here that changes: see boot/unzip.S. */
	.section .text.start, "ax"
	.globl _kstart
	.type _kstart, @function
_kstart:
	cli
	cld

	/* The stack lives in .bss, so .bss must be zeroed before we use it.
	 * rep stosl needs no stack; park EAX in EBP across the clear. */
	movl	%eax, %ebp
	xorl	%eax, %eax
	movl	$_bss_start, %edi
	movl	$_bss_end, %ecx
	subl	%edi, %ecx
	addl	$3, %ecx
	shrl	$2, %ecx
	rep	stosl
	movl	%ebp, %eax

	movl	$kernel_stack_top, %esp
	xorl	%ebp, %ebp

	/* kmain(magic, info) */
	pushl	%ebx
	pushl	%eax
	call	kmain

	addl	$8, %esp
.Lhang:
	cli
	hlt
	jmp	.Lhang
	.size _kstart, . - _kstart

	.section .text

/* ------------------------------------------------------------------ *
 * Load a new GDT and reload every selector.
 * ------------------------------------------------------------------ */
	.globl gdt_flush
	.type gdt_flush, @function
gdt_flush:
	movl	4(%esp), %eax
	lgdt	(%eax)
	movw	$0x10, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %fs
	movw	%ax, %gs
	movw	%ax, %ss
	ljmp	$0x08, $.Lflushed
.Lflushed:
	ret
	.size gdt_flush, . - gdt_flush

	.globl tss_load
	.type tss_load, @function
tss_load:
	movw	$0x28, %ax
	ltr	%ax
	ret
	.size tss_load, . - tss_load

	.globl idt_flush
	.type idt_flush, @function
idt_flush:
	movl	4(%esp), %eax
	lidt	(%eax)
	ret
	.size idt_flush, . - idt_flush
