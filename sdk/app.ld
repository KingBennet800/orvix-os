/* A program is one block that can go anywhere: linked at 0, with a list
 * of the places that have to be told where it went. */
ENTRY(ox_main)
SECTIONS
{
	. = 0;
	.text   : { *(.text .text.*) }
	.rodata : { *(.rodata .rodata.*) }
	.data   : { *(.data .data.*) }
	. = ALIGN(16);
	image_end = .;
	.bss    : { *(.bss .bss.*) *(COMMON) }
	. = ALIGN(16);
	bss_end = .;
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
