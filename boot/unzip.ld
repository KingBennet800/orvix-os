/* Linked for BASE, given on the command line: past the kernel's .bss. The
 * stream goes right after the code, and what needs no storing after that. */
ENTRY(_unzip)
SECTIONS
{
  . = BASE;
  .text : { *(.text.first) *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); }
  stream = .;
  . = BASE + 0x100000;
  .bss : { *(.bss*) *(COMMON) }
  /DISCARD/ : { *(.note*) *(.comment*) *(.eh_frame*) }
}
