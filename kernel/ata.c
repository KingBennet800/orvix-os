/* Orvix OS - ATA (IDE) disk driver, polled PIO
 *
 * This is the lowest layer of persistence: 512-byte sectors on the drive
 * the machine booted from. It is deliberately the dullest possible
 * implementation -- no DMA, no interrupts, no queueing -- because the
 * volume above it only touches the disk when something actually changed,
 * and correctness matters far more here than throughput.
 *
 * Addressing is 28-bit LBA, which tops out at 128 GiB. That is reached
 * through the "LBA28" register layout: the low 24 bits go in the three
 * sector registers and the top 4 ride in the low nibble of the drive
 * register, which is why writing that register also selects the drive.
 */
#include "include/orvix.h"

/* Primary bus. The secondary (0x170) is probed only as a fallback. */
#define IO_BASE_PRI  0x1f0
#define IO_BASE_SEC  0x170
#define CTL_PRI      0x3f6
#define CTL_SEC      0x376

/* Offsets from the I/O base. */
#define R_DATA    0
#define R_ERROR   1
#define R_FEATURES 1
#define R_COUNT   2
#define R_LBA0    3
#define R_LBA1    4
#define R_LBA2    5
#define R_DRIVE   6
#define R_STATUS  7
#define R_CMD     7

/* Status bits. */
#define ST_ERR  0x01
#define ST_DRQ  0x08
#define ST_SRV  0x10
#define ST_DF   0x20
#define ST_RDY  0x40
#define ST_BSY  0x80

#define CMD_READ    0x20
#define CMD_WRITE   0x30
#define CMD_FLUSH   0xe7
#define CMD_IDENTIFY 0xec

static u16 io_base, ctl_base;
static int present;
static int drive_sel;			/* 0 master, 1 slave */
static u32 capacity;			/* sectors */
static char model[44];
static u32 n_reads, n_writes, n_errors;

/* A status read has a 400 ns settle requirement after a command write.
 * Reading the alternate status register four times is the traditional
 * way to spend that time without needing a calibrated delay. */
static void settle(void)
{
	inb(ctl_base);
	inb(ctl_base);
	inb(ctl_base);
	inb(ctl_base);
}

/* How long to wait for a drive, in seconds. The specification allows a
 * cache flush thirty, and a disk that has to spin up first, or a cheap
 * one with a full cache, really can take several. Asking whether a drive
 * exists at all is different: there may be nothing there to answer. */
#define WAIT_PROBE 3
#define WAIT_WORK  30

/* Wait until the drive is not busy.
 *
 * This used to give up after a fixed number of status reads, which is a
 * length of time nobody chose: under a second on some machines, and
 * giving up on a flush at boot meant deciding there was no volume and
 * quietly keeping every file in memory. The PIT is not running yet when
 * the disk is first used, so the seconds come from the CMOS clock. The
 * loop count is only there in case that has stopped. */
static int wait_ready(int want_drq, int seconds)
{
	int last = -1, ticks = 0;
	u32 spins;

	for (spins = 0; spins < 0x40000000; spins++) {
		u8 st = inb(io_base + R_STATUS);

		if (st == 0xff)			/* floating bus: no drive */
			return -1;
		if (!(st & ST_BSY)) {
			if (st & (ST_ERR | ST_DF))
				return -1;
			if (!want_drq || (st & ST_DRQ))
				return 0;
		}
		if ((spins & 0xfff) == 0xfff) {
			int now = rtc_second();

			if (now >= 0 && now != last) {
				last = now;
				/* The first change is only part of one. */
				if (++ticks > seconds + 1)
					return -1;
			}
		}
	}
	return -1;
}

static void select_drive(u32 lba)
{
	outb(io_base + R_DRIVE,
	     (u8)(0xe0 | (drive_sel << 4) | ((lba >> 24) & 0x0f)));
}

/* IDENTIFY strings arrive as 16-bit words with the bytes swapped. */
static void copy_id_string(char *dst, const u16 *id, int word, int words)
{
	int i;

	for (i = 0; i < words; i++) {
		dst[i * 2]     = (char)(id[word + i] >> 8);
		dst[i * 2 + 1] = (char)(id[word + i] & 0xff);
	}
	dst[words * 2] = '\0';
	for (i = words * 2 - 1; i >= 0; i--) {	/* trim trailing spaces */
		if (dst[i] != ' ')
			break;
		dst[i] = '\0';
	}
}

static int identify(u16 base, u16 ctl, int slave)
{
	u16 id[256];
	int i;

	io_base   = base;
	ctl_base  = ctl;
	drive_sel = slave;

	outb(io_base + R_DRIVE, (u8)(0xa0 | (slave << 4)));
	outb(io_base + R_COUNT, 0);
	outb(io_base + R_LBA0, 0);
	outb(io_base + R_LBA1, 0);
	outb(io_base + R_LBA2, 0);
	outb(io_base + R_CMD, CMD_IDENTIFY);
	settle();

	if (inb(io_base + R_STATUS) == 0)
		return 0;			/* nothing there at all */

	/* A non-zero LBA1/LBA2 after IDENTIFY means an ATAPI device
	 * answered with its signature instead. We cannot write to those,
	 * so treat them as absent. */
	if (wait_ready(1, WAIT_PROBE) < 0)
		return 0;
	if (inb(io_base + R_LBA1) || inb(io_base + R_LBA2))
		return 0;

	for (i = 0; i < 256; i++)
		id[i] = inw(io_base + R_DATA);

	capacity = ((u32)id[61] << 16) | id[60];	/* LBA28 capacity */
	if (!capacity)
		return 0;

	copy_id_string(model, id, 27, 20);
	return 1;
}

int ata_init(void)
{
	/* Order matters: the disk we booted from is almost always the
	 * primary master, and mounting the wrong drive would be worse
	 * than finding none. */
	if (identify(IO_BASE_PRI, CTL_PRI, 0) ||
	    identify(IO_BASE_PRI, CTL_PRI, 1) ||
	    identify(IO_BASE_SEC, CTL_SEC, 0) ||
	    identify(IO_BASE_SEC, CTL_SEC, 1)) {
		present = 1;
		return 1;
	}
	present = 0;
	model[0] = '\0';
	capacity = 0;
	return 0;
}

int         ata_present(void) { return present; }
u32         ata_sectors(void) { return capacity; }
const char *ata_model(void)   { return model[0] ? model : "none"; }
u32         ata_reads(void)   { return n_reads; }
u32         ata_writes(void)  { return n_writes; }
u32         ata_errors(void)  { return n_errors; }

/* One command per sector run of at most 255, repeated for longer runs.
 * Sector count 0 means 256 on real hardware, so it is never sent. */
static int xfer(u32 lba, u32 count, void *buf, int write)
{
	u8 *p = buf;

	if (!present)
		return -1;
	if (!count)
		return 0;
	if (lba + count > capacity)
		return -1;

	while (count) {
		u32 chunk = count > 255 ? 255 : count;
		u32 s;

		select_drive(lba);
		outb(io_base + R_FEATURES, 0);
		outb(io_base + R_COUNT, (u8)chunk);
		outb(io_base + R_LBA0, (u8)(lba & 0xff));
		outb(io_base + R_LBA1, (u8)((lba >> 8) & 0xff));
		outb(io_base + R_LBA2, (u8)((lba >> 16) & 0xff));
		outb(io_base + R_CMD, write ? CMD_WRITE : CMD_READ);

		for (s = 0; s < chunk; s++) {
			int i;

			settle();
			if (wait_ready(1, WAIT_WORK) < 0) {
				n_errors++;
				return -1;
			}
			if (write) {
				for (i = 0; i < 256; i++) {
					u16 w = (u16)(p[0] | (p[1] << 8));

					outw(io_base + R_DATA, w);
					p += 2;
				}
			} else {
				for (i = 0; i < 256; i++) {
					u16 w = inw(io_base + R_DATA);

					p[0] = (u8)(w & 0xff);
					p[1] = (u8)(w >> 8);
					p += 2;
				}
			}
		}

		if (write) {
			/* Without an explicit cache flush the drive may
			 * acknowledge a write it has not committed, and a
			 * reset or power loss loses it silently. */
			outb(io_base + R_CMD, CMD_FLUSH);
			settle();
			if (wait_ready(0, WAIT_WORK) < 0) {
				n_errors++;
				return -1;
			}
			n_writes += chunk;
		} else {
			n_reads += chunk;
		}

		lba   += chunk;
		count -= chunk;
	}
	return 0;
}

int ata_read(u32 lba, u32 count, void *buf)
{
	return xfer(lba, count, buf, 0);
}

int ata_write(u32 lba, u32 count, const void *buf)
{
	return xfer(lba, count, (void *)buf, 1);
}
