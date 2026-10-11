/* Orvix OS - identity-mapped paging
 *
 * Every physical address the kernel may legitimately touch is mapped to the
 * same linear address, so no pointer has to change when CR0.PG goes on. What
 * changes is that everything *outside* that range now faults instead of
 * silently reading the void, which is what makes the page-fault handler and
 * the CR2 report in fault_handler() meaningful.
 *
 * With PSE (every CPU since the Pentium) a single 4 KiB page directory of
 * 4 MiB pages covers up to 4 GiB. Without it we fall back to 4 KiB pages and
 * map only the low 16 MiB.
 */
#include "include/orvix.h"

#define PTE_PRESENT 0x001
#define PTE_RW      0x002
#define PTE_PS      0x080
#define PTE_PCD     0x010	/* cache disable */
#define PTE_PAT_PS  0x1000	/* PAT bit, on a 4 MiB page */

#define PDE_COUNT   1024
#define FALLBACK_MB 16
#define FALLBACK_PT (FALLBACK_MB / 4)

static u32 page_dir[PDE_COUNT] __attribute__((aligned(PAGE_SIZE)));
static u32 page_tab[FALLBACK_PT][1024] __attribute__((aligned(PAGE_SIZE)));

static u32 mapped_bytes;
static int using_pse;

u32  paging_mapped(void) { return mapped_bytes; }
int  paging_pse(void)    { return using_pse; }

int paging_is_mapped(u32 addr)
{
	u32 pdi = addr >> 22;
	u32 pde = page_dir[pdi];

	if (!(pde & PTE_PRESENT))
		return 0;
	if (pde & PTE_PS)
		return 1;
	return (((u32 *)(pde & ~0xfffu))[(addr >> 12) & 0x3ff] & PTE_PRESENT) != 0;
}

void paging_init(struct boot_info *bi)
{
	u32 limit = mem_limit();
	u32 cr0, cr4;
	u32 i;

	/* Always cover at least the low 16 MiB: kernel, heap, VGA, BIOS. */
	if (limit < FALLBACK_MB * 1024u * 1024u)
		limit = FALLBACK_MB * 1024u * 1024u;

	using_pse = cpu_has_pse();

	if (using_pse) {
		u32 pages = (limit + 0x3fffffu) >> 22;	/* round up to 4 MiB */

		if (pages > PDE_COUNT)
			pages = PDE_COUNT;
		for (i = 0; i < pages; i++)
			page_dir[i] = (i << 22) | PTE_PRESENT | PTE_RW | PTE_PS;
		mapped_bytes = pages << 22;

		__asm__ volatile("movl %%cr4, %0" : "=r"(cr4));
		cr4 |= (1u << 4);			/* CR4.PSE */
		__asm__ volatile("movl %0, %%cr4" :: "r"(cr4));
	} else {
		u32 t, e;

		for (t = 0; t < FALLBACK_PT; t++) {
			for (e = 0; e < 1024; e++)
				page_tab[t][e] = ((t << 22) | (e << 12))
						 | PTE_PRESENT | PTE_RW;
			page_dir[t] = (u32)&page_tab[t] | PTE_PRESENT | PTE_RW;
		}
		mapped_bytes = FALLBACK_PT << 22;
	}

	/* The framebuffer sits wherever the firmware put it, which on
	 * real hardware is far above RAM -- 0xfd000000 is typical. It has
	 * to be in the directory before paging goes on, or the very first
	 * pixel faults. */
	if (bi && bi->fb_addr && using_pse) {
		u32 bytes = bi->fb_pitch * (u32)bi->fb_height;
		u32 first = bi->fb_addr >> 22;
		u32 last  = (bi->fb_addr + bytes - 1) >> 22;

		for (i = first; i <= last && i < PDE_COUNT; i++)
			page_dir[i] = (i << 22) | PTE_PRESENT | PTE_RW
				    | PTE_PS | PTE_PCD;
	}

	__asm__ volatile("movl %0, %%cr3" :: "r"(&page_dir[0]) : "memory");
	__asm__ volatile("movl %%cr0, %0" : "=r"(cr0));
	cr0 |= 0x80000000u;				/* CR0.PG */
	__asm__ volatile("movl %0, %%cr0" :: "r"(cr0) : "memory");
}

static void flush_tlb(void)
{
	u32 cr3;

	__asm__ volatile("movl %%cr3, %0" : "=r"(cr3));
	__asm__ volatile("movl %0, %%cr3" :: "r"(cr3) : "memory");
}

/* Map a device's registers after CR0.PG is already on.
 *
 * A BAR is almost always outside the range RAM covers, so without this
 * the first read of a controller's capability registers is a page
 * fault. Cached accesses to device registers are meaningless, so these
 * pages are marked cache-disabled. */
int paging_map_mmio(u32 phys, u32 size)
{
	u32 first, last, i;

	if (!size)
		return 0;
	if (!using_pse)
		return 0;	/* the 4 KiB fallback maps only low memory */

	first = phys >> 22;
	last  = (phys + size - 1) >> 22;
	if (last >= PDE_COUNT)
		return 0;

	for (i = first; i <= last; i++)
		page_dir[i] = (i << 22) | PTE_PRESENT | PTE_RW | PTE_PS
			    | PTE_PCD;
	flush_tlb();
	return 1;
}

/* Ask for write-combining over a range, for the framebuffer.
 *
 * Every pixel the compositor pushes crosses the bus, and uncached
 * stores cross it one at a time. Write-combining lets the CPU gather
 * them into full cache-line bursts, which is worth several times the
 * throughput on a real card.
 *
 * PAT entry 4 is reprogrammed to WC and selected on these pages by the
 * PS-page PAT bit, bit 12. Entry 4 is chosen because entries 0 to 3 are
 * what everything else in the system already relies on. */
int paging_write_combine(u32 phys, u32 size)
{
	u32 first, last, i;
	u64 pat;

	if (!size || !using_pse)
		return 0;
	if (!cpu_has_pat() || !cpu_has_msr())
		return 0;

	/* The reset value is WB WT UC- UC WB WT UC- UC, one byte each,
	 * entry zero in the lowest byte. Only entry 4 changes. */
	pat = rdmsr(0x277);
	pat &= ~(0xffull << 32);
	pat |=  (0x01ull << 32);		/* 0x01 == write-combining */
	wrmsr(0x277, pat);

	first = phys >> 22;
	last  = (phys + size - 1) >> 22;
	if (last >= PDE_COUNT)
		return 0;

	for (i = first; i <= last; i++) {
		u32 e = (i << 22) | PTE_PRESENT | PTE_RW | PTE_PS;

		/* PAT index = PAT:PCD:PWT. Entry 4 is PAT set, the other
		 * two clear -- in particular PCD must come back off, or
		 * the index names entry 6 and the range stays uncached. */
		e |= PTE_PAT_PS;
		page_dir[i] = e;
	}
	flush_tlb();
	return 1;
}
