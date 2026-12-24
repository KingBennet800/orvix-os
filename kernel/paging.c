/* Orvix OS - paging: what is where, and who may do what with it
 *
 * Every physical address the kernel may legitimately touch is mapped to the
 * same linear address, so no pointer has to change when CR0.PG goes on.
 * Everything outside that range faults.
 *
 * Within it, memory is one of two things. The kernel's code can be run and
 * not written; everything else can be written, or read, and not run. So
 * what arrives from a network or a disk stays data, whatever a mistake in
 * reading it might do. Store applications (proc.c) are the only memory
 * that anything but the kernel may touch, and only theirs.
 *
 * Refusing to run data takes a processor with NX, and page tables in the
 * larger format (PAE), where one entry covers 2 MiB. Without NX the older
 * format does, with 4 MiB pages, and code can still not be written. Without
 * those either there are 4 KiB pages for the low 16 MiB.
 */
#include "include/orvix.h"

#define PTE_PRESENT 0x001u
#define PTE_RW      0x002u
#define PTE_USER    0x004u
#define PTE_PCD     0x010u	/* cache disable */
#define PTE_PS      0x080u
#define PTE_PAT_PS  0x1000u	/* PAT bit, on a large page */

#define NX(on)      ((on) ? 1ull << 63 : 0)

#define FALLBACK_MB 16

/* 1024 entries of 4 bytes, or 2048 of 8 in four pages one after another. */
static u8  dir[4 * PAGE_SIZE] __attribute__((aligned(PAGE_SIZE)));
static u64 pdpt[4] __attribute__((aligned(32)));

static u32 mapped_bytes;
static int using_pse, nx;
static u32 shift = 22;			/* of what one directory entry covers */

extern u8 _text_end[], _rodata_end[], stack_guard[];

u32 paging_mapped(void)  { return mapped_bytes; }
int paging_pse(void)     { return using_pse; }
int paging_nx(void)      { return nx; }
u32 paging_page_mb(void) { return nx ? 2 : using_pse ? 4 : 0; }

static u32 ndir(void) { return nx ? 2048 : 1024; }
static u32 nent(void) { return nx ? 512 : 1024; }

static void put(void *t, u32 i, u64 v)
{
	if (nx)
		((volatile u64 *)t)[i] = v;
	else
		((volatile u32 *)t)[i] = (u32)v;
}

static u64 get(const void *t, u32 i)
{
	return nx ? ((const volatile u64 *)t)[i]
		  : ((const volatile u32 *)t)[i];
}

/* What a 4 KiB page of memory that is only the kernel's looks like. */
static u64 plain(u32 addr)
{
	return addr | PTE_PRESENT | PTE_RW | NX(nx);
}

static void flush_tlb(void)
{
	u32 cr3;

	__asm__ volatile("movl %%cr3, %0" : "=r"(cr3));
	__asm__ volatile("movl %0, %%cr3" :: "r"(cr3) : "memory");
}

int paging_is_mapped(u32 addr)
{
	u32 d = (u32)get(dir, addr >> shift);

	if (!(d & PTE_PRESENT))
		return 0;
	if (d & PTE_PS)
		return 1;
	return get((void *)(d & ~0xfffu), (addr >> 12) & (nent() - 1)) &
	       PTE_PRESENT;
}

/* The table of 4 KiB pages for `addr`. If one large page covers it, that
 * is taken apart first: the same memory, in 512 or 1024 pieces. */
static void *table_of(u32 addr)
{
	u32 at = addr >> shift, base = at << shift, i;
	u32 d = (u32)get(dir, at);
	void *t;

	if ((d & PTE_PRESENT) && !(d & PTE_PS))
		return (void *)(d & ~0xfffu);
	t = palloc();
	if (!t)
		return NULL;
	for (i = 0; i < nent(); i++)
		put(t, i, plain(base + i * PAGE_SIZE));
	/* What may be done is for each page to say, so this allows it all. */
	put(dir, at, (u32)t | PTE_PRESENT | PTE_RW | PTE_USER);
	return t;
}

int paging_set(u32 from, u32 to, int kind)
{
	u32 a;
	u64 v = 0;

	for (a = from & ~(PAGE_SIZE - 1); a < to; a += PAGE_SIZE) {
		void *t = table_of(a);

		if (!t)
			return 0;
		switch (kind) {
		case PG_KERNEL:    v = plain(a); break;
		case PG_CODE:      v = a | PTE_PRESENT; break;
		case PG_CONST:     v = a | PTE_PRESENT | NX(nx); break;
		case PG_NONE:      v = 0; break;
		case PG_APP_CODE:  v = a | PTE_PRESENT | PTE_USER; break;
		case PG_APP_CONST: v = a | PTE_PRESENT | PTE_USER | NX(nx);
				   break;
		case PG_APP_DATA:  v = plain(a) | PTE_USER; break;
		}
		put(t, (a >> 12) & (nent() - 1), v);
	}
	flush_tlb();
	return 1;
}

static void set_cr4(u32 bits)
{
	u32 cr4;

	__asm__ volatile("movl %%cr4, %0" : "=r"(cr4));
	__asm__ volatile("movl %0, %%cr4" :: "r"(cr4 | bits));
}

void paging_init(struct boot_info *bi)
{
	u32 limit = mem_limit(), cr0, i, n;

	/* Always cover at least the low 16 MiB: kernel, heap, VGA, BIOS. */
	if (limit < FALLBACK_MB * 1024u * 1024u)
		limit = FALLBACK_MB * 1024u * 1024u;

	nx = cpu_has_nx();
	using_pse = nx || cpu_has_pse();
	if (nx)
		shift = 21;
	if (!using_pse)
		limit = FALLBACK_MB * 1024u * 1024u;

	n = ((limit - 1) >> shift) + 1;
	for (i = 0; i < n; i++) {
		if (using_pse)
			put(dir, i, plain(i << shift) | PTE_PS);
		else if (!table_of(i << shift))
			panic("no memory for the page tables");
	}
	mapped_bytes = n << shift;

	/* The framebuffer sits wherever the firmware put it, which on
	 * real hardware is far above RAM -- 0xfd000000 is typical. It has
	 * to be in the directory before paging goes on, or the very first
	 * pixel faults. */
	if (bi && bi->fb_addr && using_pse) {
		u32 bytes = bi->fb_pitch * (u32)bi->fb_height;
		u32 last  = (bi->fb_addr + bytes - 1) >> shift;

		for (i = bi->fb_addr >> shift; i <= last && i < ndir(); i++)
			put(dir, i, plain(i << shift) | PTE_PS | PTE_PCD);
	}

	/* The kernel itself. Nothing lives at address zero, so a write there
	 * is always a mistake; reading there is one as well, but the BIOS
	 * keeps things nearby. The page below the stack is left out, so a
	 * stack that grows too far is caught before it does any harm. */
	if (!paging_set(0, 1, PG_CONST) ||
	    !paging_set(0x100000, (u32)_text_end, PG_CODE) ||
	    !paging_set((u32)_text_end, (u32)_rodata_end, PG_CONST) ||
	    !paging_set((u32)stack_guard, (u32)stack_guard + 1, PG_NONE))
		panic("no memory for the page tables");

	if (nx) {
		for (i = 0; i < 4; i++)
			pdpt[i] = (u32)(dir + i * PAGE_SIZE) | PTE_PRESENT;
		wrmsr(0xc0000080, rdmsr(0xc0000080) | (1u << 11)); /* NXE */
		set_cr4(1u << 5);			/* CR4.PAE */
		__asm__ volatile("movl %0, %%cr3" :: "r"(pdpt) : "memory");
	} else {
		if (using_pse)
			set_cr4(1u << 4);		/* CR4.PSE */
		__asm__ volatile("movl %0, %%cr3" :: "r"(dir) : "memory");
	}
	__asm__ volatile("movl %%cr0, %0" : "=r"(cr0));
	/* PG, and WP: "not to be written" goes for the kernel as well. */
	cr0 |= 0x80010000u;
	__asm__ volatile("movl %0, %%cr0" :: "r"(cr0) : "memory");

	/* The kernel never runs anything of an application's as its own, and
	 * applications need not know where its tables are. */
	set_cr4((cpu_has_smep() ? 1u << 20 : 0) |
		(cpu_has_umip() ? 1u << 11 : 0));
}

/* Map a device's registers after CR0.PG is already on.
 *
 * A BAR is almost always outside the range RAM covers, so without this
 * the first read of a controller's capability registers is a page
 * fault. Cached accesses to device registers are meaningless, so these
 * pages are marked cache-disabled. */
int paging_map_mmio(u32 phys, u32 size)
{
	u32 last, i;

	if (!size || !using_pse || phys + size - 1 < phys)
		return 0;	/* the 4 KiB fallback maps only low memory */
	last = (phys + size - 1) >> shift;
	for (i = phys >> shift; i <= last; i++)
		put(dir, i, plain(i << shift) | PTE_PS | PTE_PCD);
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
	u32 last, i;
	u64 pat;

	if (!size || !using_pse || phys + size - 1 < phys)
		return 0;
	if (!cpu_has_pat() || !cpu_has_msr())
		return 0;

	/* The reset value is WB WT UC- UC WB WT UC- UC, one byte each,
	 * entry zero in the lowest byte. Only entry 4 changes. */
	pat = rdmsr(0x277);
	pat &= ~(0xffull << 32);
	pat |=  (0x01ull << 32);		/* 0x01 == write-combining */
	wrmsr(0x277, pat);

	/* PAT index = PAT:PCD:PWT. Entry 4 is PAT set, the other two
	 * clear -- in particular PCD must come back off, or the index
	 * names entry 6 and the range stays uncached. */
	last = (phys + size - 1) >> shift;
	for (i = phys >> shift; i <= last; i++)
		put(dir, i, plain(i << shift) | PTE_PS | PTE_PAT_PS);
	flush_tlb();
	return 1;
}
