/* Orvix OS - kernel image layout. Loaded flat at 1 MiB. */
ENTRY(_kstart)

SECTIONS
{
  . = 0x00100000;
  _kernel_start = .;

  .text ALIGN(16) :
  {
    *(.multiboot)
    . = 512;
    *(.text.start)
    *(.text)
    *(.text.*)
    . = ALIGN(4096);
    _text_end = .;		/* whole pages, for paging.c */
  }

  .rodata ALIGN(16) :
  {
    *(.rodata)
    *(.rodata.*)
    . = ALIGN(4096);
    _rodata_end = .;
  }

  .data ALIGN(16) :
  {
    *(.data)
    *(.data.*)
  }

  _data_end = .;

  .bss ALIGN(16) :
  {
    _bss_start = .;
    *(COMMON)
    *(.bss)
    *(.bss.*)
    . = ALIGN(16);
    _bss_end = .;
  }

  _kernel_end = .;

  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
