/* Orvix OS - the disk, whichever that is
 *
 * Files are kept on one disk: the one Orvix was started from. That is on
 * the IDE ports (ata.c) or it is a USB stick (usbdisk.c), and nobody but
 * this file has to know which.
 *
 * Nothing is written to a disk without the mark that a disk with Orvix on
 * it has in its first sector. If there are two of those, what the loader
 * said about where it started from decides.
 */
#include "include/orvix.h"

#define MARK     "ORVIX-VOLUME-1"
#define MARK_OFF 430
#define MARK_LEN 14

static int usb;

int disk_has_mark(const u8 *sector0)
{
	return sector0[510] == 0x55 && sector0[511] == 0xaa &&
	       memcmp(sector0 + MARK_OFF, MARK, MARK_LEN) == 0;
}

/* Once both drivers have looked. */
int disk_init(void)
{
	static u8 sec[512];
	int ata = ata_present() && ata_read(0, 1, sec) == 0 &&
		  disk_has_mark(sec);
	u32 size = g_boot->loader == BOOT_BIOS ? g_boot->disk_sectors : 0;

	usb = 0;
	if (!ata)
		usb = usbdisk_pick(size) || usbdisk_pick(0);
	else if (g_boot->disk_kind == DISK_USB)
		usb = usbdisk_pick(0);
	else if (size && size != ata_sectors())
		usb = usbdisk_pick(size);
	return disk_present();
}

/* It has been pulled out, or put back: see vol.c. */
int disk_lost(void)  { return usb && !usbdisk_here(); }
int disk_again(void) { return usb && usbdisk_pick(usbdisk_sectors()); }

int disk_usb(void)     { return usb; }
int disk_present(void) { return usb ? usbdisk_here() : ata_present(); }
u32 disk_sectors(void) { return usb ? usbdisk_sectors() : ata_sectors(); }
u32 disk_reads(void)   { return usb ? usbdisk_reads() : ata_reads(); }
u32 disk_writes(void)  { return usb ? usbdisk_writes() : ata_writes(); }
u32 disk_errors(void)  { return usb ? usbdisk_errors() : ata_errors(); }

const char *disk_model(void)
{
	return usb ? usbdisk_model() : ata_model();
}

int disk_read(u32 lba, u32 count, void *buf)
{
	return usb ? usbdisk_read(lba, count, buf) : ata_read(lba, count, buf);
}

int disk_write(u32 lba, u32 count, const void *buf)
{
	return usb ? usbdisk_write(lba, count, buf)
		   : ata_write(lba, count, buf);
}

/* Until this comes back, what was written may be on its way still. Not so
 * with ata.c, which never leaves before it is there. */
int disk_flush(void) { return usb ? usbdisk_flush() : 0; }
