/*
 * Orvix OS - Stage 1 boot sector (MBR)
 *
 * The BIOS loads this single 512-byte sector at 0x7C00 with DL = boot drive.
 * Our only job: pull stage 2 off the disk and jump to it.
 *
 * Stage 2 is placed at linear 0x8000 (segment 0, offset 0x8000) so that every
 * symbol inside it is already a linear address -- that makes lgdt painless.
 */

	.code16
	.section .text
	.globl _start

#ifndef STAGE2_SECTORS
#define STAGE2_SECTORS 8
#endif

#define STAGE2_LBA	1
#define STAGE2_OFF	0x8000

_start:
	cli
	cld
	xorw	%ax, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %ss
	movw	$0x7000, %sp		/* stack just below this sector */
	sti

	/* BIOS hands us the drive we were booted from. Keep it. */
	movb	%dl, boot_drive

	movw	$msg_boot, %si
	call	puts16

	/* Prefer INT 13h extensions (LBA). Fall back to CHS if absent.
	 * Build with FORCE_CHS=1 to exercise the fallback deliberately. */
#ifdef FORCE_CHS
	jmp	use_chs
#endif
	movb	$0x41, %ah
	movw	$0x55aa, %bx
	movb	boot_drive, %dl
	int	$0x13
	jc	use_chs
	cmpw	$0xaa55, %bx
	jne	use_chs

	/* ---- LBA read ---- */
	movw	$dap, %si
	movb	$0x42, %ah
	movb	boot_drive, %dl
	int	$0x13
	jc	disk_error
	jmp	launch

	/* ---- CHS fallback ----
	 * Ask the BIOS for the geometry, then convert the LBA -> C/H/S.
	 * Stage 2 is a few sectors that never straddle a track, in either
	 * slot, so a single read suffices.
	 */
use_chs:
	movb	$0x08, %ah
	movb	boot_drive, %dl
	xorw	%di, %di		/* some BIOSes need ES:DI = 0 */
	movw	%di, %es
	int	$0x13
	jc	disk_error

	andb	$0x3f, %cl		/* CL[5:0] = sectors per track */
	movb	%cl, %al
	movb	%al, spt
	movb	%dh, %al
	incb	%al			/* DH = max head index */
	movb	%al, heads

	xorw	%ax, %ax
	movw	%ax, %es

	/* sector = (LBA % spt) + 1 ; temp = LBA / spt
	 * head   = temp % heads   ; cyl  = temp / heads   */
	movl	stage2_lba, %eax
	xorl	%edx, %edx
	movzbl	spt, %ebx
	divl	%ebx
	incw	%dx
	movb	%dl, %cl		/* CL[5:0] = sector */
	xorl	%edx, %edx
	movzbl	heads, %ebx
	divl	%ebx
	movb	%dl, %dh		/* DH = head */
	movb	%al, %ch		/* CH = cylinder, low 8 bits */
	shlb	$6, %ah
	orb	%ah, %cl		/* CL[7:6] = and the high two */

	movw	$STAGE2_OFF, %bx
	movb	$0x02, %ah
	movb	$STAGE2_SECTORS, %al
	movb	boot_drive, %dl
	int	$0x13
	jc	disk_error

launch:
	movb	boot_drive, %dl
	ljmp	$0x0000, $STAGE2_OFF

disk_error:
	movw	$msg_err, %si
	call	puts16
halt:
	hlt
	jmp	halt

/* Print a NUL-terminated string at DS:SI via BIOS teletype. */
puts16:
	pushw	%ax
	pushw	%bx
1:	lodsb
	testb	%al, %al
	jz	2f
	movb	$0x0e, %ah
	movw	$0x0007, %bx
	int	$0x10
	jmp	1b
2:	popw	%bx
	popw	%ax
	ret

boot_drive:	.byte 0x80
spt:		.byte 18
heads:		.byte 2

msg_boot:	.asciz "Orvix: loading...\r\n"
msg_err:	.asciz "Orvix: disk error\r\n"

/* Slots.
 *
 * There are two places on the disk for the system, so that an update can
 * be written while the one in use stays whole. This says which is started:
 * by where its stage 2 is, with the kernel 31 sectors after that. Changing
 * from one to the other is writing this one sector, which a disk does
 * entirely or not at all. The linker pins it at offset 404, for the kernel
 * (update.c) and stage 2 to find.
 *
 * `trial` is set by an update that has yet to show that it works. Stage 2
 * then puts the previous sector 0 back before anything else, so that the
 * next start is the old system again unless the new one gets far enough to
 * say otherwise.
 */
	.section .slot, "a"
	.ascii	"SLT1"
trial:		.byte 0
	.byte	0, 0, 0
dap:
	.byte	0x10			/* packet size */
	.byte	0
	.word	STAGE2_SECTORS		/* sectors to read */
	.word	STAGE2_OFF		/* target offset */
	.word	0x0000			/* target segment */
stage2_lba:
	.quad	STAGE2_LBA		/* starting LBA */

/* Volume interlock.
 *
 * The kernel's disk driver talks to the IDE ports directly, and on a real
 * machine those lead to whatever disk is bolted inside it -- not
 * necessarily the one this sector was read from. Writing a filesystem
 * onto a stranger's disk would destroy whatever is 2 MiB into it, which
 * on most machines is somebody's EFI partition.
 *
 * So the kernel will only mount or format a disk whose sector 0 carries
 * this signature, which is to say: a disk Orvix was installed on. The
 * linker pins it at offset 430, in the dead space between the end of the
 * code and the partition table at 446.
 */
	.section .volsig, "a"
	.ascii "ORVIX-VOLUME-1"
	.byte 0, 0
