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
 *   sectors 17..24       until version 3, directory A
 *   sectors 32..         data, in 4 KiB blocks
 *   after the data       allocation table B, then what was directory B
 *
 * The allocation table doubles as the free map: 0 is free, 0xffff ends a
 * chain, anything else is the next block of the file. One table rather
 * than a bitmap plus an extent list means there is a single structure to
 * keep consistent, which matters a lot more than packing density here.
 *
 * The directory is a chain of blocks like any file, and the superblock
 * says where that begins. So there can be as many files as there is room
 * for, and a name can be a path: folders are entries with nothing in them.
 *
 * A save never touches anything the last save wrote. A file that has not
 * changed stays where it is, in both. One that has goes into blocks the
 * current table marks free, and so does the new directory; the new table
 * goes into whichever of A and B is not in use; and then one write -- the
 * superblock, a single sector, which a disk either completes or does
 * not -- says which copy is current. Lose power at any point before
 * that and the machine comes back to the previous save, whole; lose it
 * after and it comes back to the new one.
 *
 * That is version 3. Version 2 had room for a directory of 64 entries of
 * 64 bytes behind each table, and no folders. Version 1 had only A,
 * overwrote the data in place and called itself safe because the table was
 * written last; it was not, since the old table then described blocks that
 * already held somebody else's bytes. Either mounts as it is and becomes
 * version 3 the first time it is saved.
 *
 * Except while an update is on trial. If that goes wrong the machine goes
 * back to an Orvix that may know nothing of version 3, so until it has
 * gone right (vol_settled()) a volume is saved as version 2, or not yet.
 */
#include "include/orvix.h"

#define OV_MAGIC    0x5856524f		/* "ORVX" */
#define OV_VERSION  3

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

#define OV_OLD_FILES ((OV_DIR_SECS * 512) / 64)	/* before version 3 */
#define OV_PER_BLOCK (OV_BSIZE / 256)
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
	u32 dir_start;			/* version 3: its first block */
	u32 files;			/* and how many entries it has */
} __attribute__((packed));

struct ov_entry {
	char name[112];			/* the whole path */
	char from[112];			/* 224 - where it was, if in Trash */
	u32  size;			/* 228 */
	u16  start;			/* 230 - first block, OV_EOC if empty */
	u16  flags;			/* 232 */
	u32  stamp;			/* 236 */
	u8   pad[20];			/* 256 */
} __attribute__((packed));

_Static_assert(sizeof(struct ov_entry) == 256 && FS_NAME_MAX == 112,
	       "the layout on the disk");

struct ov_dirent {			/* before version 3 */
	char name[32];			/* 32 */
	u32  size;			/* 36 */
	u16  start;			/* 38 - first block, OV_EOC if empty */
	u16  flags;			/* 40 */
	u32  stamp;			/* 44 */
	u8   pad[20];			/* 64 */
} __attribute__((packed));

#define OVF_USED 0x0001
#define OVF_DIR  0x0002

static int   mounted;
static u32   version;			/* of what is on the disk */
static int   held;			/* no newer than 2, until settled */
static u32   dir_start, dir_files;
static u32   nblocks;
static u32   slot;			/* the copy on disk that is current */
static u16  *fat, *nfat;		/* what is on disk; what is being built */
static struct ov_dirent *dir, *ndir;	/* OV_OLD_FILES each */
static u8   *blockbuf, *dirbuf;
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

	if (disk_sectors() <= OV_BASE + OV_DATA_LBA + OV_META_SECS)
		return 0;
	avail = disk_sectors() - OV_BASE - OV_DATA_LBA - OV_META_SECS;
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
	if (disk_read(OV_BASE, 1, secbuf) < 0)
		return -1;
	memcpy(sb, secbuf, sizeof(*sb));
	return 0;
}

static int read_meta(u32 which)
{
	if (disk_read(meta_lba(which), OV_FAT_SECS, fat) < 0)
		return -1;
	if (version >= 3)
		return 0;
	return disk_read(meta_lba(which) + OV_FAT_SECS, OV_DIR_SECS, dir);
}

/* Write nfat, and for version 2 ndir, to the copy that is not in use, then
 * make it the current one. Until the superblock lands nothing has changed. */
static int commit_meta(u32 v, u32 start, u32 files)
{
	struct ov_super sb;
	u32 to = slot ^ 1;
	u16 *f;
	struct ov_dirent *d;

	if (disk_write(meta_lba(to), OV_FAT_SECS, nfat) < 0)
		return -1;
	if (v < 3 &&
	    disk_write(meta_lba(to) + OV_FAT_SECS, OV_DIR_SECS, ndir) < 0)
		return -1;

	memset(&sb, 0, sizeof(sb));
	sb.magic      = OV_MAGIC;
	sb.version    = v;
	sb.block_size = OV_BSIZE;
	sb.blocks     = nblocks;
	sb.mounts     = n_mounts;
	sb.writes     = n_syncs;
	sb.stamp      = last_stamp;
	sb.slot       = to;
	strncpy(sb.label, label, sizeof(sb.label) - 1);
	if (v >= 3) {
		sb.dir_start = start;
		sb.files     = files;
	}
	memset(secbuf, 0, sizeof(secbuf));
	memcpy(secbuf, &sb, sizeof(sb));
	/* All of the rest first: this one says that it is there. */
	if (disk_flush() < 0 || disk_write(OV_BASE, 1, secbuf) < 0 ||
	    disk_flush() < 0)
		return -1;

	f = fat; fat = nfat; nfat = f;
	d = dir; dir = ndir; ndir = d;
	slot = to;
	version = v;
	dir_start = start;
	dir_files = files;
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
	dirbuf   = kmalloc(OV_BSIZE);
	if (!fat || !nfat || !dir || !ndir || !blockbuf || !dirbuf)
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
 * The disk drivers find whatever is there, and on a real machine that is
 * also the disk bolted inside it, and whatever other sticks are plugged
 * in. Laying a filesystem into the middle of one of those would land
 * squarely on somebody's EFI partition, or their photos.
 *
 * So nothing is written to a disk unless sector 0 is an Orvix boot
 * sector: the mark the linker pins at offset 430, plus the usual 0x55AA
 * (disk.c). A disk Orvix was never installed on is left alone, and the
 * machine runs with its files in RAM instead.
 * ------------------------------------------------------------------ */
#define OV_LIMIT 104448			/* where it ends at the latest */
#define OV_FIRST 67584			/* what update.c has before it */
#define PART_OURS 0xda

/* Whoever writes orvix.iso to a stick may go on and put a partition of
 * their own behind it. Then there is no room for a volume. */
static int in_the_way(const u8 *sector0)
{
	int i;

	for (i = 0; i < 4; i++) {
		const u8 *e = sector0 + 446 + i * 16;
		u32 at, n;

		memcpy(&at, e + 8, 4);
		memcpy(&n, e + 12, 4);
		if (e[4] && e[4] != PART_OURS && n && at < OV_LIMIT &&
		    (at >= OV_FIRST || n > OV_FIRST - at))
			return 1;
	}
	return 0;
}

static int disk_is_ours(void)
{
	return disk_read(0, 1, secbuf) == 0 && disk_has_mark(secbuf) &&
	       !in_the_way(secbuf);
}

int vol_disk_is_ours(void)
{
	return disk_present() && alloc_meta() == 0 && disk_is_ours();
}

static void forget_places(void)
{
	int i;

	for (i = 0; i < fs_count(); i++)
		fs_at(i)->saved = 0;
}

/* ------------------------------------------------------------------ *
 * Mount and format
 * ------------------------------------------------------------------ */
int vol_format(const char *name)
{
	if (!disk_present() || alloc_meta() < 0)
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

	if (commit_meta(held ? 2 : 3, OV_EOC, 0) < 0) {
		last_error = 1;
		return -1;
	}
	last_error = 0;
	mounted = 1;
	/* None of what is in memory is on there now. */
	forget_places();
	fs_dirty = 0;
	return 0;
}

int vol_mount(void)
{
	struct ov_super sb;

	mounted = 0;
	if (!disk_present())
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
	version    = sb.version;
	dir_start  = sb.dir_start;
	dir_files  = sb.files;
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
static int read_chain(u32 size, u32 b, char *out)
{
	u32 left = size;
	char *p = out;

	while (left && b < nblocks) {
		u32 take = left > OV_BSIZE ? OV_BSIZE : left;

		if (!fat[b] || disk_read(block_lba(b), OV_BSECS, blockbuf) < 0)
			return -1;
		memcpy(p, blockbuf, take);
		p    += take;
		left -= take;
		b     = fat[b];
	}
	return left ? -1 : 0;
}

/* One entry into memory. Names were once anything at all, slashes too, so
 * one that would not do now is made to. */
static int load_one(const char *name, const char *from, u32 size, u32 start,
		    u32 flags, u32 stamp)
{
	char path[FS_NAME_MAX];
	struct fs_file *f;
	char *buf;
	int i, ok;

	strzcpy(path, name, sizeof(path));
	if (flags & OVF_DIR) {
		if (fs_mkdir(path) || !path[0])
			return 0;
		fs_from(path, from);
		return 1;
	}
	if (size > nblocks * OV_BSIZE)
		return 0;
	buf = big_alloc(size + 1);
	if (!buf)
		return 0;
	ok = read_chain(size, start, buf) == 0;
	if (ok) {
		buf[size] = '\0';
		if (fs_write(path, buf, size) < 0) {
			for (i = 0; path[i]; i++)
				if (path[i] == '/' || (u8)path[i] < ' ')
					path[i] = '-';
			if (path[0] == '.' && (!path[1] || path[1] == '.'))
				path[0] = '-';
			fs_free_name(path);
			ok = fs_write(path, buf, size) >= 0;
		}
	}
	big_free(buf, size + 1);
	f = ok ? fs_find(path) : NULL;
	if (!f)
		return 0;
	fs_from(path, from);
	f->start = size ? (u16)start : OV_EOC;
	f->stamp = stamp;
	f->saved = 1;
	return 1;
}

/* Everything on the disk, and nothing else: what was in memory goes. */
int vol_load(void)
{
	u32 i, b = dir_start;
	int n = 0, bad = 0;

	if (!mounted)
		return -1;
	changes++;
	fs_clear();
	for (i = 0; version < 3 && i < OV_OLD_FILES; i++) {
		struct ov_dirent *e = &dir[i];
		char name[33];

		if (!(e->flags & OVF_USED) || !e->name[0])
			continue;
		memcpy(name, e->name, 32);
		name[32] = '\0';
		if (load_one(name, "", e->size, e->start, 0, e->stamp))
			n++;
		else
			bad = 1;
	}
	for (i = 0; version >= 3 && i < dir_files; i++) {
		struct ov_entry *e = (struct ov_entry *)dirbuf +
				     i % OV_PER_BLOCK;

		if (i % OV_PER_BLOCK == 0) {
			if (b >= nblocks || !fat[b] ||
			    disk_read(block_lba(b), OV_BSECS, dirbuf) < 0) {
				bad = 1;
				break;
			}
			b = fat[b];
		}
		if (!(e->flags & OVF_USED))
			continue;
		if (!load_one(e->name, e->from, e->size, e->start, e->flags,
			      e->stamp))
			bad = 1;
		else if (!(e->flags & OVF_DIR))
			n++;
	}
	/* If not all of it got here, the next save would be of what did,
	 * and the rest would be gone for good. So there is none. */
	if (bad) {
		last_error = 6;
		mounted = 0;
	}
	fs_dirty = 0;			/* loading is not a change */
	return n;
}

/* ------------------------------------------------------------------ *
 * Writing memory back to the volume
 * ------------------------------------------------------------------ */

/* Does it need what only version 3 can do? */
static int needs_three(void)
{
	int i, n = fs_count();

	for (i = 0; i < n; i++) {
		const struct fs_file *f = fs_at(i);

		if (f->dir || f->from[0] || strlen(f->name) > 31)
			return 1;
	}
	return n > OV_OLD_FILES;
}

static u32 blocks_for(u32 bytes)
{
	return (bytes + OV_BSIZE - 1) / OV_BSIZE;
}

/* The next block that the last save does not own, made the end of a chain.
 * There is one: that has been counted. */
static u32 next;

static u16 new_block(u16 *first, u16 prev)
{
	u16 b;

	while (fat[next])
		next++;
	b = (u16)next++;
	nfat[b] = OV_EOC;
	if (prev != OV_EOC)
		nfat[prev] = b;
	else
		*first = b;
	return b;
}

static int save_file(struct fs_file *f)
{
	u32 left = f->size;
	u16 b = OV_EOC;
	char *p = f->data;

	f->next_start = OV_EOC;
	if (f->saved) {
		f->next_start = b = f->start;
		for (left = blocks_for(f->size); left; left--, b = fat[b])
			nfat[b] = left > 1 ? fat[b] : OV_EOC;
		return 0;
	}
	f->stamp = pack_now();
	while (left) {
		u32 take = left > OV_BSIZE ? OV_BSIZE : left;

		b = new_block(&f->next_start, b);
		memset(blockbuf, 0, OV_BSIZE);
		memcpy(blockbuf, p, take);
		if (disk_write(block_lba(b), OV_BSECS, blockbuf) < 0)
			return -1;
		p    += take;
		left -= take;
	}
	return 0;
}

static int save_dir(u16 *start)
{
	struct ov_entry *e = (struct ov_entry *)dirbuf;
	int i, k, n = fs_count();
	u16 b = OV_EOC;

	*start = OV_EOC;
	for (i = 0; i < n; i += OV_PER_BLOCK) {
		memset(dirbuf, 0, OV_BSIZE);
		for (k = 0; k < OV_PER_BLOCK && i + k < n; k++) {
			struct fs_file *f = fs_at(i + k);

			strncpy(e[k].name, f->name, FS_NAME_MAX - 1);
			strncpy(e[k].from, f->from, FS_NAME_MAX - 1);
			e[k].size  = f->size;
			e[k].start = f->next_start;
			e[k].flags = OVF_USED | (f->dir ? OVF_DIR : 0);
			e[k].stamp = f->stamp;
		}
		b = new_block(start, b);
		if (disk_write(block_lba(b), OV_BSECS, dirbuf) < 0)
			return -1;
	}
	return 0;
}

static void old_dir(void)
{
	int i;

	memset(ndir, 0, OV_DIR_SECS * 512);
	for (i = 0; i < fs_count(); i++) {
		struct fs_file *f = fs_at(i);

		strncpy(ndir[i].name, f->name, 31);
		ndir[i].size  = f->size;
		ndir[i].start = f->next_start;
		ndir[i].flags = OVF_USED;
		ndir[i].stamp = f->stamp;
	}
}

int vol_sync(void)
{
	u32 need = 0, avail = 0, v = 3, i, was = last_stamp;
	u32 saves = n_syncs;
	int k, n = fs_count(), files = 0, bad = 0;
	u16 start = OV_EOC;

	if (!mounted || disk_lost())
		return -1;
	if (held && version < 3) {
		if (needs_three())
			return -1;		/* it can wait that long */
		v = 2;
	}

	/* What is new has to fit beside the save that is already there.
	 * Find out first: a file that does not fit must fail the whole
	 * save, not quietly drop out of it. */
	for (k = 0; k < n; k++)
		if (!fs_at(k)->saved && !fs_at(k)->dir)
			need += blocks_for(fs_at(k)->size);
	if (v == 3)
		need += blocks_for((u32)n * sizeof(struct ov_entry));
	for (i = 0; i < nblocks; i++)
		avail += !fat[i];
	if (need > avail) {
		last_error = 2;			/* volume full */
		return -1;
	}

	memset(nfat, 0, OV_FAT_SECS * 512);
	next = 0;
	for (k = 0; k < n && !bad; k++) {
		bad = save_file(fs_at(k));
		files += !fs_at(k)->dir;
	}
	if (!bad && v == 3)
		bad = save_dir(&start);
	else if (!bad)
		old_dir();
	if (!bad) {
		n_syncs++;
		last_stamp = pack_now();
		bad = commit_meta(v, start, (u32)n);
	}
	if (bad) {
		if (n_syncs != saves)
			n_syncs--;
		last_stamp = was;
		last_error = 1;
		return -1;
	}
	for (k = 0; k < n; k++) {
		fs_at(k)->start = fs_at(k)->next_start;
		fs_at(k)->saved = 1;
	}
	recount();
	last_error = 0;
	fs_dirty = 0;
	changes++;			/* "unsaved" is no longer so */
	return files;
}

/* While `on`, what is on the disk stays something the Orvix before this one
 * can read. */
void vol_hold(int on)
{
	held = on;
}

/* Is there something in memory that waits for that? */
int vol_waits(void)
{
	return mounted && fs_dirty && held && version < 3 && needs_three();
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
int vol_max_files(void)  { return FS_MAX_FILES; }
int vol_version(void)    { return (int)version; }
const char *vol_label(void) { return label[0] ? label : "unformatted"; }

u32 vol_total_kb(void) { return nblocks * (OV_BSIZE / 1024); }
u32 vol_used_kb(void)  { return used_blocks * (OV_BSIZE / 1024); }

/* ------------------------------------------------------------------ *
 * A stick can be pulled out
 *
 * Everything is in memory, so nothing stops. When it is back, saving goes
 * on, unless what is on it is no longer what was last saved there: it has
 * been in another machine, and that one's files are as good as these.
 * ------------------------------------------------------------------ */
static int same_as_before(void)
{
	struct ov_super sb;

	if (!disk_is_ours() || read_super(&sb) < 0 ||
	    sb.magic != OV_MAGIC || sb.blocks != nblocks ||
	    sb.block_size != OV_BSIZE)
		return 0;
	if (sb.writes == n_syncs && (sb.slot & 1) == slot)
		return 1;
	if (sb.writes != n_syncs + 1 || (sb.slot & 1) == slot ||
	    sb.version > OV_VERSION || last_error != 1)
		return 0;
	/* It went out in the middle of a save, just as that was done. So
	 * that is what is on it, and everything here goes on it anew. */
	version = sb.version;
	if (read_meta(sb.slot & 1) < 0)
		return 0;
	slot       = sb.slot & 1;
	dir_start  = sb.dir_start;
	dir_files  = sb.files;
	n_syncs    = sb.writes;
	last_stamp = sb.stamp;
	recount();
	forget_places();
	vol_touch();
	return 1;
}

/* 1 while there is a stick missing. */
int vol_away(void)
{
	if (!mounted || !disk_lost())
		return 0;
	if (!disk_again())
		return 1;
	if (same_as_before()) {
		last_error = 0;
		serial_puts("[orvix] the stick is back, and saving goes on\n");
	} else {
		last_error = 7;
		mounted = 0;
		serial_puts("[orvix] the stick is back, but not as it was\n");
	}
	changes++;
	return 0;
}

const char *vol_status(void)
{
	if (last_error == 7)
		return "the stick was changed elsewhere";
	if (disk_lost())
		return "the USB stick is not in";
	if (!disk_present())
		return "no disk";
	if (last_error == 3)
		return "not an Orvix disk";
	if (last_error == 4)
		return "made by a newer Orvix";
	if (last_error == 5)
		return "larger than this disk";
	if (last_error == 6)
		return "not all of it could be read";
	if (!mounted)
		return last_error == 1 ? "the disk did not answer" : "not mounted";
	if (last_error == 2)
		return "volume full";
	if (last_error == 1)
		return disk_usb() && usbdisk_locked() ?
		       "the stick is write-protected" : "write error";
	return fs_dirty ? "unsaved changes" : "saved";
}

/* Returns 1 if it wrote. Safe to call as often as you like. */
int vol_tick(void)
{
	if (vol_away() || !mounted || !fs_dirty)
		return 0;
	if (timer_ms() - dirty_at < OV_SETTLE_MS)
		return 0;
	if (vol_sync() >= 0)
		return 1;
	dirty_at = timer_ms();		/* still dirty: try again later */
	return 0;
}
