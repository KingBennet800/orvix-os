/* Orvix OS - PE32+ layout for the UEFI loader.
 *
 * Without a script, ld scatters the image over sixteen 4 KiB sections
 * and synthesises an import table; UEFI refuses to load an application
 * that imports anything, which comes back as a bare "Load Error".
 *
 * Everything writable and read-only is merged into one .data section:
 * PE has no notion of a BSS that the loader zeroes for us, so .bss has
 * to be carried in the file as zeros instead.
 */
OUTPUT_FORMAT(pei-x86-64)
ENTRY(efi_main)

/* Must match --image-base on the ld command line in the Makefile.
 *
 * The script has to place sections AT the image base, not at zero: a
 * PE section whose address is below the image base has a negative RVA,
 * which ld reports as "section below image base" and then works around
 * by quietly choosing its own base instead -- 0x100000000, above 4 GiB.
 * The firmware's answer to an image there is "Out of Resources", which
 * says nothing at all about what is actually wrong. */
IMAGE_BASE = 0x40000000;

SECTIONS
{
  . = IMAGE_BASE + SIZEOF_HEADERS;
  . = ALIGN(4096);

  .text : {
    *(.text)
    *(.text.*)
  }
  . = ALIGN(4096);

  .data : {
    *(.rodata)
    *(.rodata.*)
    *(.data)
    *(.data.*)
    *(.bss)
    *(.bss.*)
    *(COMMON)
  }
  . = ALIGN(4096);

  .reloc : {
    *(.reloc)
  }

  /DISCARD/ : {
    *(.idata)
    *(.idata.*)
    *(.note)
    *(.note.*)
    *(.comment)
    *(.eh_frame)
    *(.eh_frame.*)
    *(.rela.*)
  }
}
