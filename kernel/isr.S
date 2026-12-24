/*
 * Orvix OS - interrupt stubs
 *
 * Every vector funnels into a common trampoline that builds a `struct regs`
 * on the stack and hands a pointer to the C dispatcher.
 */

	.section .text

/* Exceptions that do NOT push an error code: we push a zero to keep the
 * stack frame uniform. */
.macro ISR_NOERR num
	.globl isr\num
isr\num:
	cli
	pushl	$0
	pushl	$\num
	jmp	isr_common
.endm

/* Exceptions where the CPU already pushed an error code. */
.macro ISR_ERR num
	.globl isr\num
isr\num:
	cli
	pushl	$\num
	jmp	isr_common
.endm

.macro IRQ num, vec
	.globl irq\num
irq\num:
	cli
	pushl	$0
	pushl	$\vec
	jmp	irq_common
.endm

	ISR_NOERR 0		/* divide by zero            */
	ISR_NOERR 1		/* debug                     */
	ISR_NOERR 2		/* NMI                       */
	ISR_NOERR 3		/* breakpoint                */
	ISR_NOERR 4		/* overflow                  */
	ISR_NOERR 5		/* bound range exceeded      */
	ISR_NOERR 6		/* invalid opcode            */
	ISR_NOERR 7		/* device not available      */
	ISR_ERR   8		/* double fault              */
	ISR_NOERR 9		/* coprocessor seg overrun   */
	ISR_ERR   10		/* invalid TSS               */
	ISR_ERR   11		/* segment not present       */
	ISR_ERR   12		/* stack-segment fault       */
	ISR_ERR   13		/* general protection fault  */
	ISR_ERR   14		/* page fault                */
	ISR_NOERR 15		/* reserved                  */
	ISR_NOERR 16		/* x87 FPU error             */
	ISR_ERR   17		/* alignment check           */
	ISR_NOERR 18		/* machine check             */
	ISR_NOERR 19		/* SIMD FP exception         */
	ISR_NOERR 20		/* virtualisation            */
	ISR_ERR   21		/* control protection        */
	ISR_NOERR 22
	ISR_NOERR 23
	ISR_NOERR 24
	ISR_NOERR 25
	ISR_NOERR 26
	ISR_NOERR 27
	ISR_NOERR 28
	ISR_ERR   29
	ISR_ERR   30
	ISR_NOERR 31

	IRQ 0,  32
	IRQ 1,  33
	IRQ 2,  34
	IRQ 3,  35
	IRQ 4,  36
	IRQ 5,  37
	IRQ 6,  38
	IRQ 7,  39
	IRQ 8,  40
	IRQ 9,  41
	IRQ 10, 42
	IRQ 11, 43
	IRQ 12, 44
	IRQ 13, 45
	IRQ 14, 46
	IRQ 15, 47

	/* int 0x80: a store application wants something. */
	.globl sys_entry
sys_entry:
	cli
	pushl	$0
	pushl	$0x80
	jmp	irq_common

	.globl isr_common
	.type isr_common, @function
isr_common:
	pusha
	cld
	movw	%ds, %ax
	pushl	%eax
	movw	$0x10, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %fs
	movw	%ax, %gs

	movl	%esp, %eax
	pushl	%eax			/* &regs */
	call	fault_handler
	addl	$4, %esp

	popl	%eax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %fs
	movw	%ax, %gs
	popa
	addl	$8, %esp		/* drop int_no + err_code */
	iret
	.size isr_common, . - isr_common

	.globl irq_common
	.type irq_common, @function
irq_common:
	pusha
	cld
	movw	%ds, %ax
	pushl	%eax
	movw	$0x10, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %fs
	movw	%ax, %gs

	movl	%esp, %eax
	pushl	%eax
	call	irq_dispatch
	addl	$4, %esp

	popl	%eax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %fs
	movw	%ax, %gs
	popa
	addl	$8, %esp
	iret
	.size irq_common, . - irq_common
