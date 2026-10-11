OUTPUT_FORMAT(binary)
ENTRY(_stage2)
SECTIONS
{
  . = 0x8000;
  .text : { *(.text*) *(.rodata*) *(.data*) }
  ASSERT(. <= 0x8000 + 31*512, "ORVIX: stage2 exceeds its 31-sector reservation")
  /DISCARD/ : { *(.note*) *(.comment*) *(.eh_frame*) *(.bss*) }
}
