/* Orvix OS - the Orvix Volume, a persistent filesystem
 *
 * Files used to live only in the kernel heap and vanish on reboot. This
 * is the layer that makes them real: a small FAT-style filesystem laid
 * down on the boot disk, past the end of the kernel image, which the
 * in-memory filesystem is loaded from at boot and written back to when
 * something changes.
 *
 * On-disk layout, all offsets relative to OV_BASE:
 *
 *   sector  0            superblock
 *   sectors 1..16        allocation table A, one u16 per block
 *   sectors 17..24       directory A, 64 entries of 64 bytes
 *   sectors 32..         data, in 4 KiB blocks
 *   after the data       allocation table B, then directory B
 *
 * The allocation table doubles as the free map: 0 is free, 0xffff ends a
 * chain, anything else is the next block of the file. One table rather
 * than a bitmap plus an extent list means there is a single structure to
 * keep consistent, which matters a lot more than packing density here.
 *
 * A save never touches anything the last save wrote. The files go into
 * blocks the current table marks free, the new table and directory go
 * into whichever of A and B is not in use, and then one write -- the
 * superblock, a single sector, which a disk either completes or does
 * not -- says which copy is current. Lose power at any point before
 * that and the machine comes back to the previous save, whole; lose it
 * after and it comes back to the new one.
 *
 * That is version 2. Version 1 had only A, overwrote the data in place
 * and called itself safe because the table was written last; it was not,
 * since the old table then described blocks that already held somebody
 * else's bytes. A version 1 volume mounts as it is and becomes version 2
 * the first time it is saved.
 */
#include "include/orvix.h"

#define OV_MAGIC    0x5856524f		/* "ORVX" */
#define OV_VERSION  2

/* Where the volume starts on the disk. Must match VOL_LBA in the
 * Makefile, which is what the partition table is built from: with the
 * two disagreeing, the volume writes itself straight over the EFI
 * system partition and the machine stops booting under UEFI the first
 * time a file is saved. */
#define OV_BASE     69632

#define OV_BSIZE    4096		/* bytes per block  */
#define OV_BSECS    (OV_BSIZE / 512)
#define OV_MAXBLK   4096		/* caps the table at 8 KiB */
#define OV_FAT_SECS 16
#define OV_DIR_SECS 8
#define OV_DATA_LBA 32			/* sectors into the volume */
#define OV_META_SECS (OV_FAT_SECS + OV_DIR_SECS)

#define OV_DIR_ENTRIES ((OV_DIR_SECS * 512) / 64)
#define OV_EOC      0xffff

struct ov_super {
	u32 magic;
	u32 version;
	u32 block_size;
	u32 blocks;			/* data blocks in the volume */
	u32 mounts;
	u32 writes;			/* times the volume was synced */
	u32 stamp;			/* packed date of the last sync */
	u32 slot;			/* which table is current: 0 A, 1 B */
	char label[32];
} __attribute__((packed));

struct ov_dirent {
	char name[FS_NAME_MAX];		/* 32 */
	u32  size;			/* 36 */
	u16  start;			/* 38 - first block, OV_EOC if empty */
	u16  flags;			/* 40 */
	u32  stamp;			/* 44 */
	u8   pad[20];			/* 64 */
} __attribute__((packed));

#define OVF_USED 0x0001

static int   mounted;
static u32   nblocks;
static u32   slot;			/* the copy on disk that is current */
static u16  *fat, *nfat;		/* what is on disk; what is being built */
static struct ov_dirent *dir, *ndir;	/* OV_DIR_ENTRIES each */
static u8   *blockbuf;
static char  label[32];
static u32   used_blocks;
static u32   n_mounts, n_syncs;
static u32   last_stamp;
static volatile int   fs_dirty;
static volatile u32   changes;		/* ever, for whoever shows files */
static volatile u32   dirty_at;		/* ms when it first went dirty */
static int   last_error;

/* The superblock is one sector on disk but only 64 bytes of struct, and
 * the disk always moves a whole sector -- so it is staged through a
 * sector-sized buffer. Reading straight into the struct overruns it. */
static u8    secbuf[512];

/* Dates are packed into a word so the superblock and directory stay
 * fixed-width: yyyyyyyyyyyymmmmddddd hhhhh mmmmmm. */
static u32 pack_now(void)
{
	struct rtc_time t;

	rtc_read(&t);
	return ((u32)t.year << 20) | ((u32)t.month << 16) | ((u32)t.day << 11) |
	       ((u32)t.hour << 6) | t.min;
}

void vol_unpack(u32 s, int *y, int *mo, int *d, int *h, int *mi)
{
	if (y)  *y  = (int)(s >> 20);
	if (mo) *mo = (int)((s >> 16) & 0x0f);
	if (d)  *d  = (int)((s >> 11) & 0x1f);
	if (h)  *h  = (int)((s >> 6) & 0x1f);
	if (mi) *mi = (int)(s & 0x3f);
}

/* ------------------------------------------------------------------ *
 * Geometry
 * ------------------------------------------------------------------ */
static u32 volume_blocks(void)
{
	u32 avail, n;

	if (ata_sectors() <= OV_BASE + OV_DATA_LBA + OV_META_SECS)
		return 0;
	avail = ata_sectors() - OV_BASE - OV_DATA_LBA - OV_META_SECS;
	n = avail / OV_BSECS;
	if (n > OV_MAXBLK)
		n = OV_MAXBLK;
	return n;
}

static u32 block_lba(u32 b)
{
	return OV_BASE + OV_DATA_LBA + b * OV_BSECS;
}

/* A is where version 1 kept its only copy; B follows the last block. */
static u32 meta_lba(u32 which)
{
	return which ? block_lba(nblocks) : OV_BASE + 1;
}

/* ------------------------------------------------------------------ *
 * Metadata I/O
 * ------------------------------------------------------------------ */
static int read_super(struct ov_super *sb)
{
	if (ata_read(OV_BASE, 1, secbuf) < 0)
		return -1;
	memcpy(sb, secbuf, sizeof(*sb));
	return 0;
}

static int read_meta(u32 which)
{
	if (ata_read(meta_lba(which), OV_FAT_SECS, fat) < 0)
		return -1;
	return ata_read(meta_lba(which) + OV_FAT_SECS, OV_DIR_SECS, dir);
}

/* Write nfat and ndir to the copy that is not in use, then make it the
 * current one. Until the superblock lands nothing has changed. */
static int commit_meta(void)
{
	struct ov_super sb;
	u32 to = slot ^ 1;
	u16 *f;
	struct ov_dirent *d;

	if (ata_write(meta_lba(to), OV_FAT_SECS, nfat) < 0)
		return -1;
	if (ata_write(meta_lba(to) + OV_FAT_SECS, OV_DIR_SECS, ndir) < 0)
		return -1;

	memset(&sb, 0, sizeof(sb));
	sb.magic      = OV_MAGIC;
	sb.version    = OV_VERSION;
	sb.block_size = OV_BSIZE;
	sb.blocks     = nblocks;
	sb.mounts     = n_mounts;
	sb.writes     = n_syncs;
	sb.stamp      = last_stamp;
	sb.slot       = to;
	strncpy(sb.label, label, sizeof(sb.label) - 1);
	memset(secbuf, 0, sizeof(secbuf));
	memcpy(secbuf, &sb, sizeof(sb));
	if (ata_write(OV_BASE, 1, secbuf) < 0)
		return -1;

	f = fat; fat = nfat; nfat = f;
	d = dir; dir = ndir; ndir = d;
	slot = to;
	return 0;
}

static int alloc_meta(void)
{
	if (fat)
		return 0;
	fat      = kmalloc(OV_FAT_SECS * 512);
	nfat     = kmalloc(OV_FAT_SECS * 512);
	dir      = kmalloc(OV_DIR_SECS * 512);
	ndir     = kmalloc(OV_DIR_SECS * 512);
	blockbuf = kmalloc(OV_BSIZE);
	if (!fat || !nfat || !dir || !ndir || !blockbuf)
		return -1;
	return 0;
}

static void recount(void)
{
	u32 i;

	used_blocks = 0;
	for (i = 0; i < nblocks; i++)
		if (fat[i])
			used_blocks++;
}

/* ------------------------------------------------------------------ *
 * Is this disk ours?
 *
 * The driver talks to the IDE ports, and on a real machine those lead to
 * whatever disk is bolted inside it -- which is not necessarily the one
 * the BIOS booted from. Boot Orvix off a USB stick on a laptop and the
 * first ATA disk is the laptop's own; laying a filesystem into the
 * middle of that would land squarely on somebody's EFI partition.
 *
 * So nothing is written to a disk unless sector 0 is an Orvix boot
 * sector: the signature the linker pins at offset 430, plus the usual
 * 0x55AA. A disk Orvix was never installed on is left alone, and the
 * machine runs with its files in RAM instead.
 * ------------------------------------------------------------------ */
#define OV_SIG     "ORVIX-VOLUME-1"
#define OV_SIG_OFF 430
#define OV_SIG_LEN 14

static int disk_is_ours(void)
{
	if (ata_read(0, 1, secbuf) < 0)
		return 0;
	if (secbuf[510] != 0x55 || secbuf[511] != 0xaa)
		return 0;
	return memcmp(secbuf + OV_SIG_OFF, OV_SIG, OV_SIG_LEN) == 0;
}

int vol_disk_is_ours(void)
{
	return ata_present() && alloc_meta() == 0 && disk_is_ours();
}

/* ------------------------------------------------------------------ *
 * Mount and format
 * ------------------------------------------------------------------ */
int vol_format(const char *name)
{
	if (!ata_present() || alloc_meta() < 0)
		return -1;
	if (!disk_is_ours()) {
		last_error = 3;
		return -1;
	}

	nblocks = volume_blocks();
	if (!nblocks)
		return -1;

	memset(nfat, 0, OV_FAT_SECS * 512);
	memset(ndir, 0, OV_DIR_SECS * 512);
	memset(label, 0, sizeof(label));
	strncpy(label, name && name[0] ? name : "Orvix", sizeof(label) - 1);
	n_syncs = 0;
	last_stamp = pack_now();
	used_blocks = 0;

	if (commit_meta() < 0) {
		last_error = 1;
		return -1;
	}
	last_error = 0;
	mounted = 1;
	fs_dirty = 0;
	return 0;
}

int vol_mount(void)
{
	struct ov_super sb;

	mounted = 0;
	if (!ata_present())
		return -1;
	if (alloc_meta() < 0)
		return -1;
	if (!volume_blocks())
		return -1;

	/* Before anything is read or written, make sure this is a disk
	 * Orvix was installed on. */
	if (!disk_is_ours()) {
		last_error = 3;
		return -1;
	}

	if (read_super(&sb) < 0) {
		last_error = 1;
		return -1;
	}

	/* A volume from a newer build. Its files are fine and this kernel
	 * cannot read them, so leave it alone rather than format it. */
	if (sb.magic == OV_MAGIC && sb.version > OV_VERSION) {
		last_error = 4;
		return -1;
	}

	/* Ours, but without room after it for the second table. No image
	 * Orvix has built is like that; formatting it is still not the
	 * answer. */
	if (sb.magic == OV_MAGIC && sb.version &&
	    sb.blocks > volume_blocks() && sb.blocks <= OV_MAXBLK) {
		last_error = 5;
		return -1;
	}

	if (sb.magic != OV_MAGIC || !sb.version ||
	    sb.block_size != OV_BSIZE || !sb.blocks ||
	    sb.blocks > OV_MAXBLK) {
		/* Nothing of ours here: a brand new image, or a stick that
		 * held something else. Lay down a fresh volume. */
		if (vol_format("Orvix") < 0)
			return -1;
		n_mounts = 1;
		return 1;		/* 1 => formatted, not restored */
	}

	nblocks    = sb.blocks;
	slot       = sb.version >= 2 ? (sb.slot & 1) : 0;
	if (read_meta(slot) < 0) {
		last_error = 1;
		return -1;
	}
	n_syncs    = sb.writes;
	n_mounts   = sb.mounts + 1;
	last_stamp = sb.stamp;
	strncpy(label, sb.label, sizeof(label) - 1);
	label[sizeof(label) - 1] = '\0';
	recount();
	mounted = 1;
	return 0;
}

/* ------------------------------------------------------------------ *
 * Loading the volume into memory
 * ------------------------------------------------------------------ */
static int read_chain(struct ov_dirent *e, char *out)
{
	u32 left = e->size;
	u16 b = e->start;
	char *p = out;

	while (left && b != OV_EOC && b < nblocks) {
		u32 take = left > OV_BSIZE ? OV_BSIZE : left;

		if (ata_read(block_lba(b), OV_BSECS, blockbuf) < 0)
			return -1;
		memcpy(p, blockbuf, take);
		p    += take;
		left -= take;
		b     = fat[b];
	}
	return left ? -1 : 0;
}

int vol_load(void)
{
	int i, n = 0;

	if (!mounted)
		return -1;

	for (i = 0; i < OV_DIR_ENTRIES; i++) {
		struct ov_dirent *e = &dir[i];
		char *buf;

		if (!(e->flags & OVF_USED) || !e->name[0])
			continue;
		buf = kmalloc(e->size + 1);
		if (!buf)
			continue;
		if (read_chain(e, buf) == 0) {
			buf[e->size] = '\0';
			if (fs_write(e->name, buf, e->size) >= 0)
				n++;
		}
		kfree(buf);
	}
	fs_dirty = 0;			/* loading is not a change */
	return n;
}

/* ------------------------------------------------------------------ *
 * Writing memory back to the volume
 * ------------------------------------------------------------------ */
int vol_sync(void)
{
	u32 next = 0, need = 0, avail = 0;
	int i, n = 0;

	if (!mounted)
		return -1;

	/* Everything has to fit beside the save that is already there.
	 * Find out first: a file that does not fit must fail the whole
	 * save, not quietly drop out of it. */
	for (i = 0; i < fs_count(); i++)
		need += (fs_at(i)->size + OV_BSIZE - 1) / OV_BSIZE;
	for (i = 0; i < (int)nblocks; i++)
		avail += !fat[i];
	if (need > avail || fs_count() > OV_DIR_ENTRIES) {
		last_error = 2;			/* volume full */
		return -1;
	}

	memset(nfat, 0, OV_FAT_SECS * 512);
	memset(ndir, 0, OV_DIR_SECS * 512);

	for (i = 0; i < fs_count(); i++) {
		struct fs_file *f = fs_at(i);
		struct ov_dirent *e = &ndir[n++];
		u32 left = f->size;
		u16 prev = OV_EOC;
		char *p = f->data;

		strncpy(e->name, f->name, FS_NAME_MAX - 1);
		e->size  = f->size;
		e->start = OV_EOC;
		e->flags = OVF_USED;
		e->stamp = pack_now();

		while (left) {
			u32 take = left > OV_BSIZE ? OV_BSIZE : left;
			u16 b;

			while (fat[next])	/* the last save owns these */
				next++;
			b = (u16)next++;

			memset(blockbuf, 0, OV_BSIZE);
			memcpy(blockbuf, p, take);
			if (ata_write(block_lba(b), OV_BSECS, blockbuf) < 0) {
				last_error = 1;
				return -1;
			}
			nfat[b] = OV_EOC;
			if (prev != OV_EOC)
				nfat[prev] = b;
			else
				e->start = b;
			prev  = b;
			p    += take;
			left -= take;
		}
	}

	n_syncs++;
	last_stamp = pack_now();
	if (commit_meta() < 0) {
		last_error = 1;
		return -1;
	}
	recount();
	last_error = 0;
	fs_dirty = 0;
	changes++;			/* "unsaved" is no longer so */
	return n;
}

/* Before the machine goes down: whatever has not been written yet, now,
 * without waiting for the lull. Returns 0 if there is nothing left to
 * lose, which includes there being no volume to lose it from. */
int vol_flush(void)
{
	if (!mounted || !fs_dirty)
		return 0;
	return vol_sync() < 0 ? -1 : 0;
}

/* ------------------------------------------------------------------ *
 * Dirty tracking
 *
 * The in-memory filesystem calls vol_touch() whenever a file changes.
 * Rather than write on every keystroke, the volume waits for a short
 * lull and then flushes, which is what vol_tick() is for: the desktop
 * and the shell both call it from their idle paths.
 * ------------------------------------------------------------------ */
#define OV_SETTLE_MS 1200

void vol_touch(void)
{
	if (!fs_dirty)
		dirty_at = timer_ms();
	fs_dirty = 1;
	changes++;
}

int vol_dirty(void)      { return fs_dirty; }
u32 vol_changes(void)    { return changes; }
int vol_mounted(void)    { return mounted; }
u32 vol_blocks(void)     { return nblocks; }
u32 vol_blocks_used(void) { return used_blocks; }
u32 vol_block_size(void) { return OV_BSIZE; }
u32 vol_base_lba(void)   { return OV_BASE; }
u32 vol_syncs(void)      { return n_syncs; }
u32 vol_mounts(void)     { return n_mounts; }
u32 vol_stamp(void)      { return last_stamp; }
int vol_max_files(void)  { return OV_DIR_ENTRIES; }
const char *vol_label(void) { return label[0] ? label : "unformatted"; }

u32 vol_total_kb(void) { return nblocks * (OV_BSIZE / 1024); }
u32 vol_used_kb(void)  { return used_blocks * (OV_BSIZE / 1024); }

const char *vol_status(void)
{
	if (!ata_present())
		return "no disk";
	if (last_error == 3)
		return "not an Orvix disk";
	if (last_error == 4)
		return "made by a newer Orvix";
	if (last_error == 5)
		return "larger than this disk";
	if (!mounted)
		return last_error == 1 ? "the disk did not answer" : "not mounted";
	if (last_error == 2)
		return "volume full";
	if (last_error == 1)
		return "write error";
	return fs_dirty ? "unsaved changes" : "saved";
}

/* Returns 1 if it wrote. Safe to call as often as you like. */
int vol_tick(void)
{
	if (!mounted || !fs_dirty)
		return 0;
	if (timer_ms() - dirty_at < OV_SETTLE_MS)
		return 0;
	if (vol_sync() >= 0)
		return 1;
	dirty_at = timer_ms();		/* still dirty: try again later */
	return 0;
}
