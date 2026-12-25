/* The game data, exactly as id Software gave it out: see SHAREWARE.txt. */
	.section .rodata.doom1_wad, "a"
	.globl	doom1_wad, doom1_wad_end
	.balign	4
doom1_wad:
	.incbin	"doom1.wad"
doom1_wad_end:
	.section .note.GNU-stack, "", @progbits
