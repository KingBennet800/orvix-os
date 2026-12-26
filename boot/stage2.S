/*
 * Orvix OS - Stage 2 loader
 *
 * Linked at (and loaded to) linear 0x8000 with CS=DS=ES=0, so every label is
 * already a linear address.
 *
 * Responsibilities:
 *   1. Collect the BIOS E820 physical memory map          -> 0x1000
 *   2. Publish a boot-info block for the kernel           -> 0x0500
 *   3. Open the A20 gate and enter unreal mode
 *   4. Read the kernel image off the boot disk, by way of 0x10000,
 *      straight to 1 MiB
 *   5. Pick and set a VESA linear-framebuffer mode
 *   6. Install a flat GDT, enter 32-bit protected mode and jump to it
 */

	.code16
	.section .text
	.globl _stage2

#ifndef KERNEL_SECTORS
#define KERNEL_SECTORS 64
#endif

#define KERNEL_OFF	31		/* from stage 2 to the kernel    */
#define SECTOR0		0x7c00		/* stage 1, still where it was   */
#define SLOT_SIG	(SECTOR0 + 404)	/* see the end of stage1.S       */
#define SLOT_TRIAL	(SECTOR0 + 408)
#define SLOT_LBA	(SECTOR0 + 420)
#define SLT1		0x31544c53	/* "SLT1" */
#define PREV_LBA	67584		/* the previous sector 0         */
#define LOAD_SEG	0x1000		/* kernel staging area = 0x10000 */
#define KERNEL_BASE	0x100000	/* final home: 1 MiB            */
#define BOOTINFO	0x0500
#define MMAP_BUF	0x1000
#define MMAP_MAX	48
#define FONT_BUF	0x2000		/* 8x16 VGA ROM font, 4096 bytes */
#define VBE_INFO	0x3000		/* VbeInfoBlock,   512 bytes     */
#define MODE_INFO	0x3200		/* ModeInfoBlock,  256 bytes     */
#define MODELIST	0x3400		/* local copy of the mode list   */

/* boot_info field offsets -- must match struct boot_info in orvix.h */
#define BI_FB_ADDR	(BOOTINFO + 20)
#define BI_FB_PITCH	(BOOTINFO + 24)
#define BI_FB_W		(BOOTINFO + 28)
#define BI_FB_H		(BOOTINFO + 30)
#define BI_FB_BPP	(BOOTINFO + 32)
#define BI_FB_RPOS	(BOOTINFO + 33)
#define BI_FB_RSZ	(BOOTINFO + 34)
#define BI_FB_GPOS	(BOOTINFO + 35)
#define BI_FB_GSZ	(BOOTINFO + 36)
#define BI_FB_BPOS	(BOOTINFO + 37)
#define BI_FB_BSZ	(BOOTINFO + 38)
#define BI_FONT		(BOOTINFO + 40)
#define BI_SLOT		(BOOTINFO + 56)
#define BI_TRIAL	(BOOTINFO + 60)
#define BI_DISK		(BOOTINFO + 64)
#define DISK_INFO	0x3400		/* what the BIOS says of the disk */

_stage2:
	cli
	cld
	xorw	%ax, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %ss
	movw	$0x7000, %sp
	movb	%dl, boot_drive
	sti

	movw	$msg_stage2, %si
	call	puts16

/* ------------------------------------------------------------------ *
 * Probe for INT 13h extensions once, remember the answer.
 * ------------------------------------------------------------------ */
#ifdef FORCE_CHS
	jmp	1f
#endif
	movb	$0x41, %ah
	movw	$0x55aa, %bx
	movb	boot_drive, %dl
	int	$0x13
	jc	1f
	cmpw	$0xaa55, %bx
	jne	1f
	movb	$1, have_ext
	jmp	geom_done
1:
	/* No LBA. Grab CHS geometry for the fallback path. */
	movb	$0x08, %ah
	movb	boot_drive, %dl
	xorw	%di, %di
	movw	%di, %es
	int	$0x13
	jc	geom_done
	andb	$0x3f, %cl
	movb	%cl, spt
	movb	%dh, %al
	incb	%al
	movb	%al, heads
	xorw	%ax, %ax
	movw	%ax, %es
geom_done:

/* ------------------------------------------------------------------ *
 * Which slot this is, and whether it is on trial
 *
 * On trial, sector 0 and the one it replaced change places here. If this
 * system does not come up, the next start is the one that did.
 * ------------------------------------------------------------------ */
	cmpl	$SLT1, SLOT_SIG
	jne	slot_done
	movl	SLOT_LBA, %eax
	movl	%eax, slot_lba
	cmpb	$0, SLOT_TRIAL
	je	slot_done
	cmpb	$0, have_ext
	je	slot_done

	movl	$PREV_LBA, cur_lba
	movw	$LOAD_SEG, cur_seg
	movb	$1, chunk_cnt
	call	read_chunk
	jc	slot_done
	movw	$LOAD_SEG, %ax		/* is it really one? */
	movw	%ax, %es
	cmpl	$SLT1, %es:404
	jne	1f
	cmpw	$0xaa55, %es:510
	jne	1f
	cmpb	$0, %es:408
1:	movw	$0, %ax			/* leaves the flags alone */
	movw	%ax, %es
	jne	slot_done

	movl	$0, cur_lba		/* cur_seg still has it */
	call	write_sector
	jc	slot_done
	movl	$PREV_LBA, cur_lba
	movw	$(SECTOR0 >> 4), cur_seg
	call	write_sector
	jc	slot_done
	movb	$1, swapped
slot_done:

/* ------------------------------------------------------------------ *
 * E820 memory map
 * ------------------------------------------------------------------ */
	/* zero the destination so short (20-byte) replies leave no garbage */
	movw	$MMAP_BUF, %di
	movw	$(MMAP_MAX*24/2), %cx
	xorw	%ax, %ax
	rep	stosw

	movw	$MMAP_BUF, %di
	xorl	%ebx, %ebx
	xorw	%bp, %bp
e820_loop:
	movl	$0x0000e820, %eax
	movl	$0x534d4150, %edx
	movl	$24, %ecx
	int	$0x15
	jc	e820_done
	cmpl	$0x534d4150, %eax
	jne	e820_done
	jcxz	e820_next		/* zero-length reply: skip  */
	cmpl	$0, 8(%di)		/* length low  dword        */
	jne	1f
	cmpl	$0, 12(%di)		/* length high dword        */
	je	e820_next		/* zero-size region: skip   */
1:
	addw	$24, %di
	incw	%bp
	cmpw	$MMAP_MAX, %bp
	jae	e820_done
e820_next:
	testl	%ebx, %ebx
	jnz	e820_loop
e820_done:
	movw	%bp, mmap_count

/* ------------------------------------------------------------------ *
 * Publish the boot-info block at 0x500
 * ------------------------------------------------------------------ */
	movw	$BOOTINFO, %di
	movl	$0x5856524f, %eax	/* "ORVX" */
	stosl
	movzwl	mmap_count, %eax
	stosl
	movl	$MMAP_BUF, %eax
	stosl
	movl	$KERNEL_SECTORS, %eax
	stosl
	movzbl	boot_drive, %eax
	stosl
	xorl	%eax, %eax		/* fb_addr .. unused = 0, and
					 * zero is BOOT_BIOS */
	movw	$9, %cx
	rep	stosl
	movl	slot_lba, %eax
	stosl
	movzbl	swapped, %eax
	stosl
	xorl	%eax, %eax
	stosl
	stosl

	/* How long the disk is, by which the kernel knows it from another
	 * (disk.c). A floppy does not say, and neither does an old BIOS. */
	cmpb	$0, have_ext
	je	1f
	movw	$DISK_INFO, %si
	movw	$26, (%si)
	movw	$0, 2(%si)
	movb	$0x48, %ah
	movb	boot_drive, %dl
	int	$0x13
	jc	1f
	movl	DISK_INFO+16, %eax
	movl	%eax, BI_DISK
1:

/* ------------------------------------------------------------------ *
 * A20, then unreal mode.
 *
 * Both have to happen before the kernel is read, because the kernel no
 * longer fits below the VGA hole. A20 opens addresses above 1 MiB;
 * unreal mode is what lets real-mode code write to them.
 * ------------------------------------------------------------------ */
	call	a20_enable
	call	unreal_enter

/* ------------------------------------------------------------------ *
 * Load the kernel, 16 KiB at a time, straight to 1 MiB.
 *
 * Each chunk is read by the BIOS into a small staging buffer at 0x10000
 * -- INT 13h can only write to a real-mode segment -- and then copied up
 * to its final place with a 32-bit move through FS, whose 4 GiB limit
 * survives from unreal_enter.
 *
 * The staging buffer is reused for every chunk and is 16 KiB, so it
 * never approaches the VGA hole at 0xA0000. Loading the whole kernel to
 * 0x10000 and relocating afterwards was simpler and worked right up
 * until the kernel passed 576 KiB -- at which point the tail of it was
 * written into video memory and silently lost, and the symptom was a
 * kernel whose .data read as zeros from one particular address upward.
 *
 * One chunk never crosses a 64 KiB boundary, which keeps every BIOS
 * happy.
 * ------------------------------------------------------------------ */
	movl	slot_lba, %eax
	addl	$KERNEL_OFF, %eax
	movl	%eax, cur_lba
	movw	$LOAD_SEG, cur_seg	/* fixed: the staging buffer */
	movl	$KERNEL_BASE, kernel_dst
	movw	$KERNEL_SECTORS, %cx
	movw	%cx, remaining

	movw	$msg_kernel, %si
	call	puts16

load_loop:
	movw	remaining, %cx
	testw	%cx, %cx
	jz	load_done
	cmpw	$32, %cx
	jbe	1f
	movw	$32, %cx
1:
	movb	%cl, chunk_cnt
	call	read_chunk
	jc	disk_error

	call	copy_chunk_up

	/* advance LBA, destination and remaining count */
	movzbl	chunk_cnt, %eax
	addl	%eax, cur_lba
	shll	$9, %eax		/* sectors * 512 */
	addl	%eax, kernel_dst
	movzbw	chunk_cnt, %ax
	subw	%ax, remaining

	movb	$'.', %al
	call	putc16
	jmp	load_loop
load_done:
	movw	$msg_ok, %si
	call	puts16

/* ------------------------------------------------------------------ *
 * Copy the 8x16 VGA ROM font somewhere the kernel can reach it. Once we
 * switch to a graphics mode there is no text renderer left, so the kernel
 * draws its own glyphs using this.
 * ------------------------------------------------------------------ */
	movb	$'F', %al
	call	putc16
	call	grab_font
	movb	$'G', %al
	call	putc16

/* A20 and unreal mode were done before the kernel was read; see above. */

/* ------------------------------------------------------------------ *
 * VESA graphics mode. Done last: after this the BIOS teletype is useless,
 * so every message above still reaches a text screen. If anything fails we
 * simply stay in text mode and the kernel boots its text console.
 * ------------------------------------------------------------------ */
#ifndef NO_VBE
	call	vbe_setup
#endif
	movb	$'V', %al
	call	putc16

/* ------------------------------------------------------------------ *
 * Into protected mode
 * ------------------------------------------------------------------ */
	movw	$msg_pmode, %si
	call	puts16

	cli
	movb	$0xff, %al		/* mask every IRQ; kernel re-arms */
	outb	%al, $0xa1
	outb	%al, $0x21

	lgdt	gdt_desc

	movl	%cr0, %eax
	orl	$1, %eax		/* CR0.PE */
	movl	%eax, %cr0

	ljmpl	$0x08, $pm_entry

disk_error:
	movw	$msg_derr, %si
	call	puts16
hang16:
	hlt
	jmp	hang16

/* ------------------------------------------------------------------ *
 * read_chunk: read chunk_cnt sectors from cur_lba into cur_seg:0000
 * Returns CF set on failure. Retries three times with a controller reset.
 * ------------------------------------------------------------------ */
read_chunk:
	pushaw
	movw	$3, %si			/* retry counter */
rc_try:
	cmpb	$0, have_ext
	je	rc_chs

	/* --- LBA path --- */
	movb	$0x10, dap_size
	movb	$0, dap_zero
	movzbw	chunk_cnt, %ax
	movw	%ax, dap_count
	movw	$0, dap_off
	movw	cur_seg, %ax
	movw	%ax, dap_seg
	movl	cur_lba, %eax
	movl	%eax, dap_lba
	movl	$0, dap_lba+4
	jmp	rc_lba_do		/* rc_lba_do loads SI itself */

rc_chs:
	/* --- CHS path: one sector at a time --- */
	movzbw	chunk_cnt, %cx
	movw	%cx, chs_left
	movl	cur_lba, %eax
	movl	%eax, chs_lba
	movw	cur_seg, %ax
	movw	%ax, chs_seg
rc_chs_loop:
	cmpw	$0, chs_left
	je	rc_ok
	movl	chs_lba, %eax
	xorl	%edx, %edx
	movzbl	spt, %ebx
	divl	%ebx			/* eax = lba/spt, edx = lba%spt */
	incw	%dx
	movb	%dl, %cl		/* CL = sector number */
	xorl	%edx, %edx
	movzbl	heads, %ebx
	divl	%ebx			/* eax = cyl, edx = head */
	movb	%dl, %dh		/* DH = head */
	movb	%al, %ch		/* CH = cylinder low */
	shrw	$8, %ax
	andb	$3, %al
	shlb	$6, %al
	orb	%al, %cl		/* CL[7:6] = cylinder high */

	movw	chs_seg, %ax
	movw	%ax, %es
	xorw	%bx, %bx
	movb	$0x02, %ah
	movb	$1, %al
	movb	boot_drive, %dl
	int	$0x13
	jc	rc_fail
	xorw	%ax, %ax
	movw	%ax, %es

	addl	$1, chs_lba
	addw	$32, chs_seg
	decw	chs_left
	jmp	rc_chs_loop

rc_lba_do:
	movw	$dap_size, %si
	movb	$0x42, %ah
	movb	boot_drive, %dl
	int	$0x13
	jc	rc_fail
rc_ok:
	popaw
	clc
	ret
rc_fail:
	xorw	%ax, %ax
	movw	%ax, %es
	movb	$0x00, %ah		/* reset disk system */
	movb	boot_drive, %dl
	int	$0x13
	decw	%si
	jnz	rc_try
	popaw
	stc
	ret

/* write_sector: one sector from cur_seg:0000 to cur_lba. CF on failure. */
write_sector:
	pushaw
	movb	$0x10, dap_size
	movb	$0, dap_zero
	movw	$1, dap_count
	movw	$0, dap_off
	movw	cur_seg, %ax
	movw	%ax, dap_seg
	movl	cur_lba, %eax
	movl	%eax, dap_lba
	movl	$0, dap_lba+4
	movw	$dap_size, %si
	movw	$0x4300, %ax
	movb	boot_drive, %dl
	int	$0x13
	popaw
	ret

/* ------------------------------------------------------------------ *
 * Unreal mode
 *
 * Protected mode is entered for just long enough to load FS with a
 * descriptor whose limit is 4 GiB, then left again. Returning to real
 * mode does not reload the segment descriptor caches, so FS keeps that
 * limit -- and `fs:` addressing in real-mode code can then reach any
 * address up to 4 GiB with a 32-bit offset.
 *
 * Interrupts stay off throughout: an interrupt taken in the middle
 * would reload segments from the real-mode interrupt vector table and
 * undo the whole point of it.
 *
 * This sits down here with the other helpers rather than inline above,
 * because anything placed in the straight-line boot path is also fallen
 * into -- and falling into this one leaves the CPU in protected mode
 * with real-mode code after it.
 * ------------------------------------------------------------------ */
unreal_enter:
	pushw	%ds
	pushal
	cli

	lgdt	gdt_desc

	movl	%cr0, %eax
	orl	$1, %eax		/* CR0.PE on  */
	movl	%eax, %cr0

	/* No far jump: nothing here executes from a new code segment, so
	 * CS is left exactly as it is and only FS is reloaded. */
	movw	$0x10, %bx
	movw	%bx, %fs

	movl	%cr0, %eax
	andl	$0xfffffffe, %eax	/* CR0.PE off */
	movl	%eax, %cr0

	popal
	popw	%ds
	sti
	ret

/* ------------------------------------------------------------------ *
 * copy_chunk_up: staging buffer -> kernel_dst, chunk_cnt sectors.
 *
 * FS still carries the 4 GiB limit unreal_enter left in it, so the
 * destination can be anywhere; the source is the 16 KiB staging buffer
 * in low memory, addressed the same way.
 * ------------------------------------------------------------------ */
copy_chunk_up:
	pushal
	cld

	movl	$(LOAD_SEG*16), %esi
	movl	kernel_dst, %edi
	movzbl	chunk_cnt, %ecx
	shll	$7, %ecx		/* sectors * 512 / 4 = dwords */

	/* addr32 on both operands: the 32-bit offsets are what reach past
	 * a real-mode segment, and `fs` overrides the segment on each. */
1:
	movl	%fs:(%esi), %eax
	movl	%eax, %fs:(%edi)
	addl	$4, %esi
	addl	$4, %edi
	loop	1b

	popal
	ret

/* ------------------------------------------------------------------ *
 * A20
 * ------------------------------------------------------------------ */
a20_enable:
	call	a20_check
	jnz	a20_done

	/* 1. ask the BIOS */
	movw	$0x2401, %ax
	int	$0x15
	call	a20_check
	jnz	a20_done

	/* 2. keyboard controller command 0xDF */
	call	kbd_wait_in
	movb	$0xad, %al		/* disable keyboard */
	outb	%al, $0x64
	call	kbd_wait_in
	movb	$0xd0, %al		/* read output port */
	outb	%al, $0x64
	call	kbd_wait_out
	inb	$0x60, %al
	movb	%al, %ah
	call	kbd_wait_in
	movb	$0xd1, %al		/* write output port */
	outb	%al, $0x64
	call	kbd_wait_in
	movb	%ah, %al
	orb	$2, %al
	outb	%al, $0x60
	call	kbd_wait_in
	movb	$0xae, %al		/* re-enable keyboard */
	outb	%al, $0x64
	call	kbd_wait_in
	call	a20_check
	jnz	a20_done

	/* 3. Fast A20 via System Control Port A */
	inb	$0x92, %al
	testb	$2, %al
	jnz	1f
	orb	$2, %al
	andb	$0xfe, %al		/* never set bit 0: that resets */
	outb	%al, $0x92
1:
	call	a20_check
	jnz	a20_done

	movw	$msg_a20, %si
	call	puts16
a20_done:
	ret

/* Z flag clear => A20 is on. Compares 0x0000:0x0500 with 0xFFFF:0x0510. */
a20_check:
	pushw	%ds
	pushw	%es
	pushw	%ax
	pushw	%bx
	xorw	%ax, %ax
	movw	%ax, %ds
	movw	$0xffff, %ax
	movw	%ax, %es
	movw	$0x0500, %bx
	movb	%ds:(%bx), %al
	movb	%al, a20_save
	movw	$0x0510, %bx
	movb	%es:(%bx), %al
	movb	%al, a20_save+1

	movw	$0x0500, %bx
	movb	$0x00, %ds:(%bx)
	movw	$0x0510, %bx
	movb	$0xff, %es:(%bx)
	movw	$0x0500, %bx
	movb	%ds:(%bx), %al		/* 0xFF here => address wrapped */

	movb	a20_save, %ah
	movw	$0x0500, %bx
	movb	%ah, %ds:(%bx)
	movb	a20_save+1, %ah
	movw	$0x0510, %bx
	movb	%ah, %es:(%bx)

	cmpb	$0xff, %al		/* equal => wrap => A20 off => ZF=1 */
	popw	%bx
	popw	%ax
	popw	%es
	popw	%ds
	ret

kbd_wait_in:				/* wait until input buffer empty */
	inb	$0x64, %al
	testb	$2, %al
	jnz	kbd_wait_in
	ret
kbd_wait_out:				/* wait until output buffer full */
	inb	$0x64, %al
	testb	$1, %al
	jz	kbd_wait_out
	ret

/* ------------------------------------------------------------------ *
 * 16-bit console helpers
 * ------------------------------------------------------------------ */
putc16:
	pushw	%ax
	pushw	%bx
	movb	$0x0e, %ah
	movw	$0x0007, %bx
	int	$0x10
	popw	%bx
	popw	%ax
	ret

puts16:
	pushw	%ax
1:	lodsb
	testb	%al, %al
	jz	2f
	call	putc16
	jmp	1b
2:	popw	%ax
	ret

/* ------------------------------------------------------------------ *
 * grab_font: INT 10h/1130h returns ES:BP -> the 8x16 character generator.
 * ------------------------------------------------------------------ */
grab_font:
	pushaw
	pushw	%ds
	pushw	%es
	movw	$0x1130, %ax
	movb	$0x06, %bh
	int	$0x10
	movw	%es, %dx		/* font segment */
	movw	%bp, %si
	movw	%dx, %ds
	xorw	%ax, %ax
	movw	%ax, %es
	movw	$FONT_BUF, %di
	movw	$4096, %cx
	rep	movsb
	popw	%es
	popw	%ds
	popaw
	movl	$FONT_BUF, BI_FONT
	ret

/* ------------------------------------------------------------------ *
 * vbe_setup: find the best linear-framebuffer mode we like and select it.
 * ------------------------------------------------------------------ */
vbe_setup:
	pushaw

	/* --- VbeInfoBlock --- */
	movw	$VBE_INFO, %di
	movl	$0x32454256, (%di)	/* ask for VBE 2 information */
	movw	$0x4f00, %ax
	int	$0x10
	cmpw	$0x004f, %ax
	jne	vbe_done
	cmpl	$0x41534556, VBE_INFO	/* "VESA" */
	jne	vbe_done

	/* --- copy the mode list somewhere addressable with DS = 0 --- */
	movw	VBE_INFO+16, %ax	/* mode list segment */
	movw	VBE_INFO+14, %si	/* mode list offset  */
	movw	%ax, %ds
	xorw	%ax, %ax
	movw	%ax, %es
	movw	$MODELIST, %di
	movw	$256, %cx
vbe_copy:
	lodsw
	stosw
	cmpw	$0xffff, %ax
	je	vbe_copied
	loop	vbe_copy
	movw	$0xffff, %ax		/* force a terminator */
	stosw
vbe_copied:
	xorw	%ax, %ax
	movw	%ax, %ds

	/* --- how many pixels this machine can afford ---
	 *
	 * The kernel composites into a 32-bit back buffer the same size
	 * as the screen, so a mode costs four bytes of real memory per
	 * pixel on top of everything else. A sixth of RAM for the back
	 * buffer leaves the rest of the system comfortable; on a 64 MB
	 * machine that is still well over 1920x1080.
	 *
	 * INT 15h AX=E801 reports extended memory in two parts: CX is
	 * kilobytes between 1 MB and 16 MB, DX is 64 KB blocks above
	 * that. Some BIOSes answer in AX/BX instead, which is why both
	 * pairs are checked.
	 */
	xorl	%eax, %eax
	xorl	%ebx, %ebx
	xorl	%ecx, %ecx
	xorl	%edx, %edx
	movw	$0xe801, %ax
	int	$0x15
	jc	vbe_mem_default
	testw	%cx, %cx		/* some BIOSes use AX/BX */
	jnz	1f
	movw	%ax, %cx
	movw	%bx, %dx
1:
	movzwl	%cx, %eax		/* KB from 1 MB to 16 MB */
	movzwl	%dx, %ebx
	shll	$6, %ebx		/* 64 KB blocks -> KB */
	addl	%ebx, %eax
	addl	$1024, %eax		/* the first megabyte */
	testl	%eax, %eax
	jnz	vbe_mem_have
vbe_mem_default:
	movl	$65536, %eax		/* no answer: assume 64 MB */
vbe_mem_have:
	/* budget_px = KB / 6 * 1024 / 4 = KB / 6 * 256 */
	movl	$6, %ebx
	xorl	%edx, %edx
	divl	%ebx
	shll	$8, %eax
	cmpl	$4096000, %eax		/* 2560x1600: past this a software
					 * compositor cannot keep up */
	jbe	1f
	movl	$4096000, %eax
1:
	cmpl	$786432, %eax		/* 1024x768 is always allowed */
	jae	2f
	movl	$786432, %eax
2:
	movl	%eax, budget_px

	/* --- pick the largest mode that fits --- */
	movl	$0, best_px
	movb	$0, best_bpp
	movw	$0xffff, best_mode
	movw	$MODELIST, %si

vbe_mode:
	movw	(%si), %cx
	addw	$2, %si
	cmpw	$0xffff, %cx
	je	vbe_scanned
	movw	%cx, cur_mode

	pushw	%si
	movw	$MODE_INFO, %di
	movw	$0x4f01, %ax
	int	$0x10
	popw	%si
	cmpw	$0x004f, %ax
	jne	vbe_mode

	/* supported (bit 0), graphics (bit 4), linear framebuffer (bit 7) */
	movw	MODE_INFO+0, %ax
	andw	$0x0091, %ax
	cmpw	$0x0091, %ax
	jne	vbe_mode
	cmpb	$6, MODE_INFO+0x1b	/* direct colour memory model */
	jne	vbe_mode

	/* 32 bits a pixel is the kernel's own layout and always wins. 24
	 * has to be repacked on its way to the screen, but it is a
	 * desktop: older cards, and QEMU's Cirrus, offer nothing else at
	 * a usable size. Once a 32-bit mode has been seen the 24-bit ones
	 * are not looked at. */
	movb	MODE_INFO+0x19, %al
	cmpb	$32, %al
	je	1f
	cmpb	$24, %al
	jne	vbe_mode
	cmpb	$32, best_bpp
	je	vbe_mode
1:

	movw	MODE_INFO+0x12, %ax	/* width  */
	cmpw	$640, %ax
	jb	vbe_mode
	movw	MODE_INFO+0x14, %ax	/* height */
	cmpw	$480, %ax
	jb	vbe_mode

	/* Aspect ratio, as width*100/height. Mode lists carry shapes no
	 * monitor ever had -- 2048x2048 is a common one -- and picking
	 * purely on area chooses those over every real widescreen mode.
	 * 125 to 240 is everything from 5:4 to 21:9. */
	movzwl	MODE_INFO+0x12, %eax
	movl	$100, %ebx
	mull	%ebx
	movzwl	MODE_INFO+0x14, %ebx
	xorl	%edx, %edx
	divl	%ebx
	cmpl	$125, %eax
	jb	vbe_mode
	cmpl	$240, %eax
	ja	vbe_mode

	/* px = width * height */
	movzwl	MODE_INFO+0x12, %eax
	movzwl	MODE_INFO+0x14, %ebx
	mull	%ebx
	cmpl	budget_px, %eax
	ja	vbe_mode		/* more than we can back */
	movb	MODE_INFO+0x19, %bl
	cmpb	best_bpp, %bl
	jne	1f			/* the first, or 32 after 24 */
	cmpl	best_px, %eax
	jbe	vbe_mode		/* not an improvement */
1:
	movb	%bl, best_bpp
	movl	%eax, best_px
	movw	cur_mode, %ax
	movw	%ax, best_mode
	jmp	vbe_mode

vbe_scanned:
	cmpw	$0xffff, best_mode
	je	vbe_done		/* nothing usable: stay in text mode */

	/* Re-read the chosen mode: MODE_INFO holds whichever one the
	 * scan looked at last, and the geometry handed to the kernel
	 * below is read straight out of it. */
	movw	best_mode, %cx
	movw	%cx, cur_mode
	movw	$MODE_INFO, %di
	movw	$0x4f01, %ax
	int	$0x10
	cmpw	$0x004f, %ax
	jne	vbe_done

vbe_found:
	movw	cur_mode, %bx
	orw	$0x4000, %bx		/* use the linear framebuffer */
	movw	$0x4f02, %ax
	int	$0x10
	cmpw	$0x004f, %ax
	jne	vbe_done

	/* --- hand the geometry to the kernel --- */
	movl	MODE_INFO+0x28, %eax	/* PhysBasePtr */
	movl	%eax, BI_FB_ADDR
	movzwl	MODE_INFO+0x10, %eax	/* BytesPerScanLine */
	movl	%eax, BI_FB_PITCH
	movw	MODE_INFO+0x12, %ax
	movw	%ax, BI_FB_W
	movw	MODE_INFO+0x14, %ax
	movw	%ax, BI_FB_H
	movb	MODE_INFO+0x19, %al
	movb	%al, BI_FB_BPP
	movb	MODE_INFO+0x20, %al	/* RedFieldPosition  */
	movb	%al, BI_FB_RPOS
	movb	MODE_INFO+0x1f, %al	/* RedMaskSize       */
	movb	%al, BI_FB_RSZ
	movb	MODE_INFO+0x22, %al
	movb	%al, BI_FB_GPOS
	movb	MODE_INFO+0x21, %al
	movb	%al, BI_FB_GSZ
	movb	MODE_INFO+0x24, %al
	movb	%al, BI_FB_BPOS
	movb	MODE_INFO+0x23, %al
	movb	%al, BI_FB_BSZ

vbe_done:
	xorw	%ax, %ax
	movw	%ax, %ds
	movw	%ax, %es
	popaw
	ret

/* Working state for the mode scan. */
budget_px:	.long 0
best_px:	.long 0
best_bpp:	.byte 0
best_mode:	.word 0xffff

cur_mode:	.word 0

/* ------------------------------------------------------------------ *
 * 32-bit protected mode
 * ------------------------------------------------------------------ */
	.code32
pm_entry:
	movw	$0x10, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %fs
	movw	%ax, %gs
	movw	%ax, %ss
	movl	$0x00090000, %esp

	/* The kernel is already at 1 MiB: the load loop put each chunk
	 * there as it was read, through unreal mode. */

	xorl	%eax, %eax		/* eax = 0  -> "not multiboot"      */
	movl	$BOOTINFO, %ebx		/* ebx = our own boot-info pointer  */
	movl	$KERNEL_BASE, %ecx
	jmp	*%ecx

/* ------------------------------------------------------------------ *
 * Flat GDT: 0x08 = ring-0 code, 0x10 = ring-0 data
 * ------------------------------------------------------------------ */
	.align 16
gdt_start:
	.quad	0
	/* code: base 0, limit 4 GiB, exec/read, 32-bit, page granular */
	.word	0xffff, 0x0000
	.byte	0x00, 0x9a, 0xcf, 0x00
	/* data: base 0, limit 4 GiB, read/write */
	.word	0xffff, 0x0000
	.byte	0x00, 0x92, 0xcf, 0x00
gdt_end:
gdt_desc:
	.word	gdt_end - gdt_start - 1
	.long	gdt_start

/* ------------------------------------------------------------------ *
 * Data
 * ------------------------------------------------------------------ */
	.align 4
dap_size:	.byte 0x10
dap_zero:	.byte 0
dap_count:	.word 0
dap_off:	.word 0
dap_seg:	.word 0
dap_lba:	.quad 0

cur_lba:	.long 0
chs_lba:	.long 0
cur_seg:	.word 0
chs_seg:	.word 0
chs_left:	.word 0
remaining:	.word 0
mmap_count:	.word 0
kernel_dst:	.long 0		/* where the next chunk goes, at 1 MiB up */
chunk_cnt:	.byte 0
have_ext:	.byte 0
swapped:	.byte 0
	.align 4
slot_lba:	.long 1
boot_drive:	.byte 0x80
spt:		.byte 18
heads:		.byte 2
a20_save:	.byte 0, 0

msg_stage2:	.asciz "Orvix stage2 ok\r\n"
msg_kernel:	.asciz "Reading kernel "
msg_ok:		.asciz " done\r\n"
msg_a20:	.asciz "WARN: A20 may be closed\r\n"
msg_pmode:	.asciz "Entering protected mode\r\n"
msg_derr:	.asciz "\r\nFATAL: disk read failed\r\n"
