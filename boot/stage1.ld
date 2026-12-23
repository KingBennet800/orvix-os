OUTPUT_FORMAT(binary)
ENTRY(_start)
SECTIONS
{
  . = 0x7C00;
  .text : { *(.text*) *(.rodata*) *(.data*) }
  ASSERT(. <= 0x7D94, "ORVIX: stage1 code reaches the slot table at 404")
  .slot 0x7D94 : { *(.slot) }
  ASSERT(. <= 0x7DAE, "ORVIX: slot table reaches the volume signature at 430")
  .volsig 0x7DAE : { *(.volsig) }
  ASSERT(. <= 0x7DBE, "ORVIX: volume signature overruns the partition table")
  .sig 0x7DFE : { SHORT(0xAA55) }
  /DISCARD/ : { *(.note*) *(.comment*) *(.eh_frame*) *(.bss*) }
}
