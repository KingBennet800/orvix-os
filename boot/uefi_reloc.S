/* Orvix OS - a dummy base relocation block for the UEFI loader.
 *
 * The loader is built -fpic, so every reference inside it is
 * RIP-relative and the image genuinely needs no relocations. The
 * trouble is that a PE32+ image with no .reloc section at all is taken
 * by some firmware -- and by `ld` when it decides which characteristics
 * to stamp on the file -- to be a fixed-address image, which a UEFI
 * application is not allowed to be. The usual result is a bare "Load
 * Error" with nothing else to go on.
 *
 * So the image carries one relocation block containing a single entry
 * of type 0, IMAGE_REL_BASED_ABSOLUTE, which the specification defines
 * as a no-op used for exactly this padding purpose. The firmware walks
 * it, does nothing, and treats the image as relocatable.
 */
	.section .reloc, "a"
	.balign 4

	/* Page RVA. Any valid RVA will do, since the one entry below is
	 * a no-op; the first page of the image is the obvious choice. */
	.long	0
	/* Size of this whole block, header included: 4 + 4 + 2, rounded
	 * up to the 4-byte alignment the format requires. */
	.long	12
	/* One entry: the top four bits are the type (0 == ABSOLUTE), the
	 * low twelve are an offset within the page. */
	.word	0
	/* Padding to the declared size. */
	.word	0
