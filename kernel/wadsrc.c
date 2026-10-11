/* Orvix OS - where the Doom WAD lives on this machine
 *
 * The two ways Orvix boots do not agree on what a disk is, so there are
 * two sources and the rest of the port is told about neither:
 *
 *   Booted from a hard disk, the WAD sits in its own region past the
 *   volume's maximum extent -- see tools/mkwad.py -- and is read a
 *   block at a time with ata_read(). It is deliberately not a file: at
 *   4 MiB it would dominate a 16 MiB volume that gets rewritten in full
 *   on every sync, and nothing ever writes to it.
 *
 *   Booted from a USB stick there is no ATA disk at all, because Orvix
 *   has no USB mass storage. The UEFI loader reads the WAD off the ESP
 *   into memory before ExitBootServices and hands over the address.
 *
 * Both carry the same 512-byte header, so a stale boot_info field or a
 * region that was never written cannot be mistaken for game data.
 */
#include "include/orvix.h"

#define WAD_LBA    104448		/* must match WAD_LBA in the Makefile */
#define WAD_MAGIC  "ORVIXWAD"

/* Mirrors the header tools/mkwad.py writes. Offsets are spelled out
 * because the two halves are in different languages and nothing checks
 * them for us: magic 0, version 8, length 12, crc 16, name 32. */
struct wad_head {
	char magic[8];		/*  0 */
	u32  version;		/*  8 */
	u32  length;		/* 12 */
	u32  crc32;		/* 16 */
	u32  reserved[3];	/* 20 */
	char name[24];		/* 32 */
};

static int   present;
static u32   length;
static u32   crc;
static char  name[24];
static const u8 *mem;			/* non-NULL => the memory source */
static const char *source = "none";

/* ------------------------------------------------------------------ *
 * Block cache
 *
 * Doom reads the WAD in a great many small pieces -- the directory is
 * 1264 entries of 16 bytes, and every texture and sprite is a separate
 * seek -- so going to the disk for each one is hopeless. Direct-mapped
 * is enough: the access pattern is scattered rather than adversarial,
 * and a miss costs one 4 KiB read.
 * ------------------------------------------------------------------ */
#define CACHE_BLOCKS 48
#define CACHE_BSIZE  4096
#define CACHE_BSECS  (CACHE_BSIZE / 512)

static u8  *cache;
static u32  cache_tag[CACHE_BLOCKS];	/* block index + 1, 0 == empty */
static u32  hits, misses;

static const u8 *block_of(u32 blk)
{
	u32 slot = blk % CACHE_BLOCKS;
	u8 *line = cache + slot * CACHE_BSIZE;

	if (cache_tag[slot] == blk + 1) {
		hits++;
		return line;
	}
	misses++;
	if (ata_read(WAD_LBA + 1 + blk * CACHE_BSECS, CACHE_BSECS, line) < 0) {
		cache_tag[slot] = 0;
		return NULL;
	}
	cache_tag[slot] = blk + 1;
	return line;
}

/* ------------------------------------------------------------------ *
 * Probing
 * ------------------------------------------------------------------ */
static int header_ok(const struct wad_head *h, u32 limit)
{
	/* Caught once already: the name landed at the wrong offset
	 * because the C struct and the Python writer disagreed. */
	_Static_assert(__builtin_offsetof(struct wad_head, name) == 32,
		       "header layout must match tools/mkwad.py");

	if (memcmp(h->magic, WAD_MAGIC, 8) != 0)
		return 0;
	if (h->version != 1)
		return 0;
	if (h->length < 1024 || h->length > limit)
		return 0;
	return 1;
}

static void adopt(const struct wad_head *h)
{
	length = h->length;
	crc    = h->crc32;
	memcpy(name, h->name, sizeof(name) - 1);
	name[sizeof(name) - 1] = '\0';
	present = 1;
}

void wad_init(const struct boot_info *bi)
{
	static u8 sec[512];
	const struct wad_head *h;

	present = 0;
	mem = NULL;
	source = "none";

	/* The loader's copy wins: a machine that booted from a stick has
	 * this and nothing else, and a machine that booted from a disk
	 * gets the same bytes either way. */
	if (bi && bi->wad_addr && bi->wad_size) {
		h = (const struct wad_head *)(u32)bi->wad_addr;
		if (header_ok(h, bi->wad_size) && h->length <= bi->wad_size) {
			adopt(h);
			mem = (const u8 *)h + 512;	/* the header is
							 * one sector, on
							 * disk and in
							 * memory alike */
			source = "memory, from the EFI system partition";
			return;
		}
	}

	if (!ata_present())
		return;
	if (ata_sectors() <= WAD_LBA + 1)
		return;
	if (ata_read(WAD_LBA, 1, sec) < 0)
		return;

	h = (const struct wad_head *)sec;
	/* Whatever is left of the disk bounds the length: a corrupt
	 * header must not send the reader off the end. */
	if (!header_ok(h, (ata_sectors() - WAD_LBA - 1) * 512))
		return;

	cache = kmalloc(CACHE_BLOCKS * CACHE_BSIZE);
	if (!cache)
		return;
	memset(cache_tag, 0, sizeof(cache_tag));

	adopt(h);
	source = "the disk region past the volume";
}

/* ------------------------------------------------------------------ *
 * Reading
 * ------------------------------------------------------------------ */
int wad_read(u32 off, void *dst, u32 len)
{
	u8 *out = dst;

	if (!present)
		return -1;
	if (off > length || len > length - off)
		return -1;		/* unsigned-safe: no off+len overflow */

	if (mem) {
		memcpy(out, mem + off, len);
		return 0;
	}

	while (len) {
		u32 blk  = off / CACHE_BSIZE;
		u32 skip = off % CACHE_BSIZE;
		u32 take = CACHE_BSIZE - skip;
		const u8 *line;

		if (take > len)
			take = len;
		line = block_of(blk);
		if (!line)
			return -1;
		memcpy(out, line + skip, take);
		out += take;
		off += take;
		len -= take;
	}
	return 0;
}

int         wad_present(void) { return present; }
u32         wad_size(void)    { return length; }
u32         wad_crc(void)     { return crc; }
const char *wad_name(void)    { return present ? name : "none"; }
const char *wad_source(void)  { return source; }
u32         wad_hits(void)    { return hits; }
u32         wad_misses(void)  { return misses; }
