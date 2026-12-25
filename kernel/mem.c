/* Orvix OS - physical frame allocator + kernel heap
 *
 * Layout above 1 MiB:
 *
 *   0x100000  kernel image (.text .rodata .data .bss)
 *   _kernel_end
 *             frame bitmap          (1 bit per 4 KiB of RAM)
 *             kernel heap           (kmalloc arena)
 *             ... remaining frames handed out by palloc()
 */
#include "include/orvix.h"

extern u8 _kernel_start[];
extern u8 _kernel_end[];

#define HEAP_WANT (4u * 1024 * 1024)
#define HEAP_MIN  (256u * 1024)

static u32 *bitmap;
static u32  bitmap_words;
static u32  total_frames;
static u32  usable_frames;
static u32  used_frames;
static u32  total_ram_kb;

static struct e820_entry *mmap;
static u32 mmap_count;

static u32 heap_start, heap_size;
static u32 ram_limit;

static inline void frame_set(u32 f)
{
	if (f < total_frames && !(bitmap[f >> 5] & (1u << (f & 31)))) {
		bitmap[f >> 5] |= (1u << (f & 31));
		used_frames++;
	}
}

static inline void frame_clear(u32 f)
{
	if (f < total_frames && (bitmap[f >> 5] & (1u << (f & 31)))) {
		bitmap[f >> 5] &= ~(1u << (f & 31));
		used_frames--;
	}
}

static inline int frame_test(u32 f)
{
	if (f >= total_frames)
		return 1;
	return (bitmap[f >> 5] >> (f & 31)) & 1;
}

static u32 clamp32(u64 v)
{
	return (v > 0xfffff000ull) ? 0xfffff000u : (u32)v;
}

/* ------------------------------------------------------------------ *
 * Heap: first-fit list with splitting and forward coalescing
 * ------------------------------------------------------------------ */
#define BLOCK_MAGIC 0x484b4c42		/* "BLKH" */

struct block {
	u32           magic;
	u32           size;		/* payload bytes */
	struct block *next;
	u32           free;
};

static struct block *heap_head;
static u32 heap_bytes_used;

static void heap_init(void)
{
	heap_head = (struct block *)heap_start;
	heap_head->magic = BLOCK_MAGIC;
	heap_head->size  = heap_size - sizeof(struct block);
	heap_head->next  = NULL;
	heap_head->free  = 1;
	heap_bytes_used  = 0;
}

void *kmalloc(size_t n)
{
	struct block *b;

	if (n == 0 || n > heap_size)	/* so rounding it up is safe */
		return NULL;
	n = (n + 7) & ~7u;		/* 8-byte alignment */

	for (b = heap_head; b; b = b->next) {
		if (!b->free || b->size < n)
			continue;

		/* split when the leftover can host a header plus something */
		if (b->size >= n + sizeof(struct block) + 16) {
			struct block *rest =
				(struct block *)((u8 *)b + sizeof(struct block) + n);

			rest->magic = BLOCK_MAGIC;
			rest->size  = b->size - n - sizeof(struct block);
			rest->next  = b->next;
			rest->free  = 1;
			b->size = n;
			b->next = rest;
		}
		b->free = 0;
		heap_bytes_used += b->size + sizeof(struct block);
		return (u8 *)b + sizeof(struct block);
	}
	return NULL;
}

void *kcalloc(size_t n, size_t sz)
{
	void *p;

	if (sz && n > 0xffffffffu / sz)
		return NULL;
	p = kmalloc(n * sz);
	if (p)
		memset(p, 0, n * sz);
	return p;
}

void kfree(void *p)
{
	struct block *b, *c;

	if (!p)
		return;
	b = (struct block *)((u8 *)p - sizeof(struct block));
	if (b->magic != BLOCK_MAGIC) {
		kprintf("kfree: bad pointer %p\n", p);
		return;
	}
	if (b->free)
		return;
	b->free = 1;
	heap_bytes_used -= b->size + sizeof(struct block);

	/* merge every free run, front to back */
	for (c = heap_head; c && c->next; ) {
		/* Something wrote past the end of its memory. Going on would
		 * be to let it decide what happens next. */
		if (c->next->magic != BLOCK_MAGIC)
			panic("the heap is damaged after %p", (void *)(c + 1));
		if (c->free && c->next->free) {
			c->size += c->next->size + sizeof(struct block);
			c->next  = c->next->next;
		} else {
			c = c->next;
		}
	}
}

/* The payload size of a live allocation. The heap already records it;
 * realloc() in the Doom libc needs to read it back, and guessing is
 * how you get a short copy. */
size_t ksize(const void *p)
{
	const struct block *b;

	if (!p)
		return 0;
	b = (const struct block *)((const u8 *)p - sizeof(struct block));
	if (b->magic != BLOCK_MAGIC || b->free)
		return 0;
	return b->size;
}

u32 heap_used(void)  { return heap_bytes_used; }
u32 heap_total(void) { return heap_size; }

/* ------------------------------------------------------------------ *
 * Frames
 * ------------------------------------------------------------------ */
void *palloc(void)
{
	u32 f;

	for (f = 0; f < total_frames; f++) {
		if (!frame_test(f)) {
			frame_set(f);
			return (void *)(f * PAGE_SIZE);
		}
	}
	return NULL;
}

/* A run of frames that is contiguous in physical memory.
 *
 * Needed wherever hardware reads the memory itself and has no idea that
 * frames are handed out one at a time: the framebuffer's back buffer,
 * and every xHCI and EHCI ring and descriptor table. A device given a
 * base address walks forward from it, so the pages behind that address
 * have to be adjacent in physical memory, not merely adjacent in a page
 * table.
 *
 * First fit over the bitmap. Nothing here ever frees a contiguous run,
 * so there is no fragmentation to be clever about. */
void *palloc_contig(u32 frames)
{
	u32 f, k;

	if (!frames)
		return NULL;
	if (frames == 1)
		return palloc();

	for (f = 0; f + frames <= total_frames; f++) {
		for (k = 0; k < frames; k++)
			if (frame_test(f + k))
				break;
		if (k < frames) {
			f += k;			/* skip the whole blocked run */
			continue;
		}
		for (k = 0; k < frames; k++)
			frame_set(f + k);
		return (void *)(f * PAGE_SIZE);
	}
	return NULL;
}

void pfree(void *p)
{
	frame_clear((u32)p / PAGE_SIZE);
}

void pfree_contig(void *p, u32 frames)
{
	while (frames--)
		pfree((u8 *)p + frames * PAGE_SIZE);
}

void *big_alloc(u32 bytes)
{
	return palloc_contig((bytes + PAGE_SIZE - 1) / PAGE_SIZE);
}

void big_free(void *p, u32 bytes)
{
	pfree_contig(p, (bytes + PAGE_SIZE - 1) / PAGE_SIZE);
}

u32 mem_total_kb(void) { return total_ram_kb; }
u32 mem_limit(void)    { return ram_limit; }
u32 mem_used_kb(void)  { return used_frames * (PAGE_SIZE / 1024); }

u32 mem_free_kb(void)
{
	u32 free_frames = (usable_frames > used_frames)
			? (usable_frames - used_frames) : 0;
	return free_frames * (PAGE_SIZE / 1024);
}

void mem_dump_map(void)
{
	static const char *const kind[] = {
		"?", "usable", "reserved", "ACPI reclaim", "ACPI NVS", "bad"
	};
	u32 i;

	kprintf("  %-18s %-18s %s\n", "BASE", "LENGTH", "TYPE");
	for (i = 0; i < mmap_count; i++) {
		struct e820_entry *e = &mmap[i];
		const char *t = (e->type <= 5) ? kind[e->type] : "?";

		kprintf("  0x%08x%08x 0x%08x%08x %s\n",
			(u32)(e->base >> 32), (u32)e->base,
			(u32)(e->length >> 32), (u32)e->length, t);
	}
}

void mem_init(struct boot_info *bi)
{
	u32 i;
	u32 highest = 0;
	u64 total_bytes = 0;
	u32 kend, bitmap_bytes, region_end = 0;

	mmap       = (struct e820_entry *)bi->mmap_addr;
	mmap_count = bi->mmap_count;

	/* How much RAM is there, and where does it top out? */
	for (i = 0; i < mmap_count; i++) {
		struct e820_entry *e = &mmap[i];
		u32 end;

		if (e->type != E820_USABLE)
			continue;
		total_bytes += e->length;
		end = clamp32(e->base + e->length);
		if (end > highest)
			highest = end;
	}

	if (highest < 0x200000) {	/* nothing sane reported: assume 16 MiB */
		highest = 0x1000000;
		total_bytes = highest;
	}

	total_ram_kb = (u32)(total_bytes / 1024);
	ram_limit    = highest;
	total_frames = highest / PAGE_SIZE;
	bitmap_words = (total_frames + 31) / 32;
	bitmap_bytes = bitmap_words * 4;

	/* Park the bitmap immediately after the kernel image. */
	kend   = ((u32)_kernel_end + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
	bitmap = (u32 *)kend;

	/* Everything is used until proven otherwise. */
	memset(bitmap, 0xff, bitmap_bytes);
	used_frames   = total_frames;
	usable_frames = 0;

	for (i = 0; i < mmap_count; i++) {
		struct e820_entry *e = &mmap[i];
		u32 b, end, f;

		if (e->type != E820_USABLE)
			continue;
		b   = clamp32(e->base);
		end = clamp32(e->base + e->length);
		b   = (b + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
		end = end & ~(PAGE_SIZE - 1);
		for (f = b / PAGE_SIZE; f < end / PAGE_SIZE; f++) {
			if (frame_test(f))
				usable_frames++;
			frame_clear(f);
		}
		/* remember the end of the region holding the kernel */
		if (clamp32(e->base) <= 0x100000 && end > 0x100000)
			region_end = end;
	}

	/* Reclaim nothing below 1 MiB: BIOS, IVT, video and our own stages. */
	for (i = 0; i < 0x100000 / PAGE_SIZE; i++)
		frame_set(i);

	/* The kernel image plus the bitmap itself are off limits. */
	for (i = (u32)_kernel_start / PAGE_SIZE;
	     i < (kend + bitmap_bytes + PAGE_SIZE - 1) / PAGE_SIZE; i++)
		frame_set(i);

	/* Carve the heap out of the region the kernel lives in. */
	heap_start = (kend + bitmap_bytes + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
	if (!region_end || region_end <= heap_start + HEAP_MIN)
		region_end = highest;

	heap_size = HEAP_WANT;
	if (heap_start + heap_size > region_end - PAGE_SIZE) {
		if (region_end > heap_start + PAGE_SIZE)
			heap_size = (region_end - PAGE_SIZE - heap_start);
		else
			heap_size = HEAP_MIN;
	}
	heap_size &= ~(PAGE_SIZE - 1);
	if (heap_size < HEAP_MIN)
		heap_size = HEAP_MIN;

	for (i = heap_start / PAGE_SIZE;
	     i < (heap_start + heap_size) / PAGE_SIZE; i++)
		frame_set(i);

	heap_init();
}
