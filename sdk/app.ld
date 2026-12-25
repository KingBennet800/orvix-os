/* An application is one block that can go anywhere: linked at 0, with a
 * list of the places that have to be told where it went. Its code, what
 * never changes and what does each have pages of their own, because each
 * may have different things done with it. */
ENTRY(ox_event)
SECTIONS
{
	. = 0;
	.text   : { *(.text .text.*) }
	. = ALIGN(4096);
	code_end = .;
	.rodata : { *(.rodata .rodata.*) }
	. = ALIGN(4096);
	const_end = .;
	.data   : { *(.data .data.*) }
	. = ALIGN(16);
	image_end = .;
	.bss    : { *(.bss .bss.*) *(COMMON) }
	. = ALIGN(16);
	bss_end = .;
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
