/*
 * Orvix OS - the kernel on the disk is packed; this is what unpacks it
 *
 * There are 2016 sectors for a kernel in each of the two places for one,
 * and disks that are out there cannot be laid out anew. So what is stored
 * is the first 512 bytes of the kernel as they are, then this, then the
 * whole kernel as a zlib stream (tools/mkkernel.py). Every loader does what
 * it always did: puts it all at 1 MiB and jumps there.
 *
 * The first instruction of the kernel jumps to 1 MiB + 512, where the real
 * one starts and where this is instead. It moves itself and the stream up
 * past the end of the kernel's .bss, unpacks to 1 MiB, and jumps to the
 * same place again. Those first 512 bytes being the same in both is also
 * what kernel/update.c goes by to know the disk it was started from.
 */
	.set KERNEL_BASE, 0x100000

	.section .text.first, "ax"
	.globl _unzip
_unzip:
	cli
	/* From where it was put to where it was linked for, last byte
	 * first, since the two may overlap. */
	std
	movl	$KERNEL_BASE + 512, %esi
	movl	$_unzip, %edi
	movl	KERNEL_BASE + 512 + (size - _unzip), %ecx
	leal	-4(%esi,%ecx), %esi
	leal	-4(%edi,%ecx), %edi
	shrl	$2, %ecx
	rep	movsl
	cld
	movl	$1f, %ecx
	jmp	*%ecx
1:
	/* Below this is the kernel's .bss, which it has yet to clear. */
	movl	$_unzip, %esp
	pushl	%eax			/* what the loader said */
	pushl	%ebx
	call	unzip
	popl	%ebx
	popl	%eax
	movl	$KERNEL_BASE + 512, %ecx
	jmp	*%ecx

	/* Filled in by tools/mkkernel.py. */
	.align	4
	.ascii	"PACK"
	.globl	size
size:	.long	0			/* from _unzip to the end, whole words */
	.globl	stream_len, stream_out, stream_sum
stream_len: .long 0
stream_out: .long 0
stream_sum: .long 0			/* Adler-32 of what comes out */
