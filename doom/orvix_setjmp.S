/* Orvix OS - setjmp/longjmp for the Doom port
 *
 * Doom calls exit() for a missing WAD, a fatal error and the player
 * choosing Quit alike. None of those should stop the machine, so the
 * launcher arms one of these and exit() unwinds to it.
 *
 * Only the callee-saved registers need storing: by the C ABI the caller
 * has already spilled anything else it cared about.
 *
 *   jmp_buf = { ebx, esi, edi, ebp, esp, eip }
 */
	.text
	.globl setjmp
	.type  setjmp, @function
setjmp:
	movl	4(%esp), %eax
	movl	%ebx,  0(%eax)
	movl	%esi,  4(%eax)
	movl	%edi,  8(%eax)
	movl	%ebp, 12(%eax)
	leal	4(%esp), %ecx		/* esp as it will be after ret */
	movl	%ecx, 16(%eax)
	movl	(%esp), %ecx		/* the return address */
	movl	%ecx, 20(%eax)
	xorl	%eax, %eax
	ret
	.size setjmp, . - setjmp

	.globl longjmp
	.type  longjmp, @function
longjmp:
	movl	4(%esp), %eax		/* env */
	movl	8(%esp), %edx		/* val */
	testl	%edx, %edx
	jnz	1f
	incl	%edx			/* longjmp(env, 0) returns 1 */
1:
	movl	 0(%eax), %ebx
	movl	 4(%eax), %esi
	movl	 8(%eax), %edi
	movl	12(%eax), %ebp
	movl	16(%eax), %esp
	movl	20(%eax), %ecx
	movl	%edx, %eax
	jmp	*%ecx
	.size longjmp, . - longjmp

	.section .note.GNU-stack,"",@progbits
