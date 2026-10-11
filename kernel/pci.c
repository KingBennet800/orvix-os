/* Orvix OS - PCI configuration space
 *
 * Everything past the PS/2 ports is found through PCI: the USB host
 * controllers, the disk controller, the display. This is the oldest and
 * simplest way in -- configuration mechanism 1, a pair of I/O ports --
 * which needs no ACPI tables and works on every PC since 1995.
 *
 * Write a (bus, device, function, offset) address to 0xCF8, read or
 * write the data at 0xCFC. The top bit of the address enables the
 * cycle; the low two bits of the offset must be zero because the
 * hardware addresses dwords.
 */
#include "include/orvix.h"

#define CFG_ADDR 0xcf8
#define CFG_DATA 0xcfc

#define MAX_DEVS 48

static struct pci_dev devs[MAX_DEVS];
static int ndevs;

static u32 cfg_address(u8 bus, u8 dev, u8 fn, u8 off)
{
	return 0x80000000u | ((u32)bus << 16) | ((u32)dev << 11) |
	       ((u32)fn << 8) | (off & 0xfcu);
}

u32 pci_read32(u8 bus, u8 dev, u8 fn, u8 off)
{
	outl(CFG_ADDR, cfg_address(bus, dev, fn, off));
	return inl(CFG_DATA);
}

u16 pci_read16(u8 bus, u8 dev, u8 fn, u8 off)
{
	return (u16)(pci_read32(bus, dev, fn, off) >> ((off & 2) * 8));
}

u8 pci_read8(u8 bus, u8 dev, u8 fn, u8 off)
{
	return (u8)(pci_read32(bus, dev, fn, off) >> ((off & 3) * 8));
}

void pci_write32(u8 bus, u8 dev, u8 fn, u8 off, u32 v)
{
	outl(CFG_ADDR, cfg_address(bus, dev, fn, off));
	outl(CFG_DATA, v);
}

void pci_write16(u8 bus, u8 dev, u8 fn, u8 off, u16 v)
{
	u32 old = pci_read32(bus, dev, fn, off);
	int shift = (off & 2) * 8;

	old &= ~(0xffffu << shift);
	pci_write32(bus, dev, fn, off, old | ((u32)v << shift));
}

/* ------------------------------------------------------------------ *
 * Enumeration
 * ------------------------------------------------------------------ */
static void read_bars(struct pci_dev *d)
{
	int i;

	/* A BAR's size is found by writing all ones and reading back which
	 * bits stayed clear: the device only implements the high ones.
	 * The original value has to go back afterwards, and the device's
	 * decoders are switched off first so that a half-written BAR is
	 * never live on the bus. */
	u16 cmd = pci_read16(d->bus, d->dev, d->fn, 0x04);

	pci_write16(d->bus, d->dev, d->fn, 0x04, (u16)(cmd & ~0x03u));

	for (i = 0; i < 6; i++) {
		u8  off = (u8)(0x10 + i * 4);
		u32 orig, probe, mask;
		int is_io, is_64;

		orig = pci_read32(d->bus, d->dev, d->fn, off);
		if (!orig)
			continue;

		is_io = orig & 1;
		is_64 = !is_io && ((orig >> 1) & 3) == 2;
		mask  = is_io ? ~0x3u : ~0xfu;

		pci_write32(d->bus, d->dev, d->fn, off, 0xffffffffu);
		probe = pci_read32(d->bus, d->dev, d->fn, off);
		pci_write32(d->bus, d->dev, d->fn, off, orig);

		if (probe && probe != 0xffffffffu) {
			d->bar[i]       = orig & mask;
			d->bar_size[i]  = (~(probe & mask)) + 1;
			d->bar_is_io[i] = (u8)is_io;
			d->bar_is_64[i] = (u8)is_64;
		}

		/* The upper half of a 64-bit BAR is not a BAR of its own. */
		if (is_64)
			i++;
	}

	pci_write16(d->bus, d->dev, d->fn, 0x04, cmd);
}

static void add_function(u8 bus, u8 dev, u8 fn, u32 id)
{
	struct pci_dev *d;
	u32 class;

	if (ndevs >= MAX_DEVS)
		return;

	d = &devs[ndevs];
	memset(d, 0, sizeof(*d));
	d->bus = bus;
	d->dev = dev;
	d->fn  = fn;
	d->vendor = (u16)(id & 0xffff);
	d->device = (u16)(id >> 16);

	class = pci_read32(bus, dev, fn, 0x08);
	d->revision  = (u8)(class & 0xff);
	d->prog_if   = (u8)((class >> 8) & 0xff);
	d->subclass  = (u8)((class >> 16) & 0xff);
	d->class     = (u8)((class >> 24) & 0xff);
	d->header    = (u8)(pci_read32(bus, dev, fn, 0x0c) >> 16) & 0x7f;
	d->irq       = pci_read8(bus, dev, fn, 0x3c);

	if (d->header == 0)
		read_bars(d);

	ndevs++;
}

void pci_init(void)
{
	u32 bus, dev, fn;

	ndevs = 0;

	/* A brute-force scan of all 256 buses. Recursing through bridges
	 * is tidier but needs the bridges configured; every machine this
	 * runs on answers a blind scan just as well, and it is 8192
	 * config reads, which take microseconds. */
	for (bus = 0; bus < 256; bus++) {
		for (dev = 0; dev < 32; dev++) {
			u32 id = pci_read32((u8)bus, (u8)dev, 0, 0);
			int multi;

			if ((id & 0xffff) == 0xffff)
				continue;

			add_function((u8)bus, (u8)dev, 0, id);
			multi = pci_read8((u8)bus, (u8)dev, 0, 0x0e) & 0x80;
			if (!multi)
				continue;

			for (fn = 1; fn < 8; fn++) {
				id = pci_read32((u8)bus, (u8)dev, (u8)fn, 0);
				if ((id & 0xffff) == 0xffff)
					continue;
				add_function((u8)bus, (u8)dev, (u8)fn, id);
			}
		}
	}
}

int pci_count(void) { return ndevs; }

struct pci_dev *pci_at(int i)
{
	return (i >= 0 && i < ndevs) ? &devs[i] : NULL;
}

struct pci_dev *pci_find_class(u8 class, u8 subclass, int prog_if, int from)
{
	int i;

	for (i = from < 0 ? 0 : from; i < ndevs; i++) {
		if (devs[i].class != class || devs[i].subclass != subclass)
			continue;
		if (prog_if >= 0 && devs[i].prog_if != (u8)prog_if)
			continue;
		return &devs[i];
	}
	return NULL;
}

/* Bus mastering is off at reset on many chipsets, and a controller that
 * cannot write to memory looks exactly like a controller that is broken. */
void pci_enable(struct pci_dev *d)
{
	u16 cmd = pci_read16(d->bus, d->dev, d->fn, 0x04);

	cmd |= 0x0006;			/* memory space + bus master */
	cmd &= (u16)~0x0400u;		/* clear INTx disable */
	pci_write16(d->bus, d->dev, d->fn, 0x04, cmd);
}

/* ------------------------------------------------------------------ *
 * Moving a BAR into 32-bit reach
 *
 * 64-bit firmware puts 64-bit BARs wherever it likes, and "wherever it
 * likes" on a UEFI machine is routinely tens of gigabytes up: OVMF
 * parks the xHCI controller at 0xC000000000. A 32-bit kernel cannot
 * address that, cannot map it, and cannot drive the device.
 *
 * The firmware has handed the machine over by the time this runs, so
 * the assignment is ours to change. The only hard part is choosing an
 * address that is not already something else, which means avoiding
 * RAM, the framebuffer, every other device's BAR, and the fixed region
 * at the top where the interrupt controllers live.
 * ------------------------------------------------------------------ */
#define MMIO_TOP  0xfebf0000u		/* below the IOAPIC at 0xfec00000 */
#define MMIO_STEP 0x00010000u		/* 64 KiB granularity             */

static int range_is_free(u32 base, u32 size)
{
	u32 end = base + size;
	int i, b;

	if (base < 0xc0000000u || end > MMIO_TOP || end < base)
		return 0;

	/* Never on top of RAM. */
	if (base < mem_limit())
		return 0;

	/* Nor on top of the framebuffer the kernel is drawing into. */
	if (g_boot && g_boot->fb_addr) {
		u32 fb = g_boot->fb_addr;
		u32 fb_end = fb + (u32)g_boot->fb_pitch *
				  (u32)g_boot->fb_height;

		if (base < fb_end && fb < end)
			return 0;
	}

	for (i = 0; i < ndevs; i++) {
		for (b = 0; b < 6; b++) {
			u32 obase = devs[i].bar[b];
			u32 osize = devs[i].bar_size[b];

			if (!obase || devs[i].bar_is_io[b])
				continue;
			if (!osize)
				osize = MMIO_STEP;
			if (base < obase + osize && obase < end)
				return 0;
		}
	}
	return 1;
}

u32 pci_alloc_mmio(u32 size)
{
	u32 base;

	if (size < MMIO_STEP)
		size = MMIO_STEP;
	/* Round the size up to a power of two: a BAR can only be placed
	 * on a multiple of its own size. */
	while (size & (size - 1))
		size += size & (~size + 1);

	for (base = (MMIO_TOP - size) & ~(size - 1);
	     base >= 0xc0000000u; base -= size) {
		if (range_is_free(base, size))
			return base;
	}
	return 0;
}

/* Returns the new address, or 0 if nowhere would fit. */
u32 pci_rebase_bar(struct pci_dev *d, int bar, u32 size)
{
	u8  off = (u8)(0x10 + bar * 4);
	u32 addr = pci_alloc_mmio(size);
	u16 cmd;

	if (!addr)
		return 0;

	cmd = pci_read16(d->bus, d->dev, d->fn, 0x04);
	pci_write16(d->bus, d->dev, d->fn, 0x04, (u16)(cmd & ~0x03u));

	pci_write32(d->bus, d->dev, d->fn, off,
		    addr | (pci_read32(d->bus, d->dev, d->fn, off) & 0xfu));
	if (d->bar_is_64[bar])
		pci_write32(d->bus, d->dev, d->fn, (u8)(off + 4), 0);

	pci_write16(d->bus, d->dev, d->fn, 0x04, cmd);

	/* Read it back. A BAR that did not take the write leaves the
	 * caller mapping an address the chipset never decodes, where
	 * every register reads 0xffffffff -- which surfaces much later
	 * as "the controller would not reset" and says nothing useful. */
	if ((pci_read32(d->bus, d->dev, d->fn, off) & ~0xfu) != addr)
		return 0;

	d->bar[bar] = addr;
	return addr;
}

/* ------------------------------------------------------------------ *
 * Naming, for the benefit of `lspci` and the About window
 * ------------------------------------------------------------------ */
const char *pci_class_name(u8 class, u8 subclass, u8 prog_if)
{
	switch (class) {
	case 0x00: return "unclassified";
	case 0x01:
		switch (subclass) {
		case 0x00: return "SCSI controller";
		case 0x01: return "IDE controller";
		case 0x06: return "SATA controller";
		case 0x08: return "NVMe controller";
		default:   return "storage controller";
		}
	case 0x02: return "network controller";
	case 0x03: return subclass == 0 ? "VGA display" : "display controller";
	case 0x04: return "multimedia controller";
	case 0x05: return "memory controller";
	case 0x06:
		switch (subclass) {
		case 0x00: return "host bridge";
		case 0x01: return "ISA bridge";
		case 0x04: return "PCI-to-PCI bridge";
		default:   return "bridge";
		}
	case 0x07: return "serial controller";
	case 0x08: return "system peripheral";
	case 0x09: return "input controller";
	case 0x0c:
		if (subclass == 0x03) {
			switch (prog_if) {
			case 0x00: return "USB UHCI controller";
			case 0x10: return "USB OHCI controller";
			case 0x20: return "USB EHCI controller";
			case 0x30: return "USB xHCI controller";
			default:   return "USB controller";
			}
		}
		return "serial bus controller";
	case 0x0d: return "wireless controller";
	default:   return "device";
	}
}

/* Just the handful likely to turn up; anything else prints its number. */
const char *pci_vendor_name(u16 vendor)
{
	switch (vendor) {
	case 0x8086: return "Intel";
	case 0x1022: return "AMD";
	case 0x1002: return "AMD/ATI";
	case 0x10de: return "NVIDIA";
	case 0x1234: return "QEMU";
	case 0x1af4: return "Red Hat/virtio";
	case 0x1b36: return "Red Hat";
	case 0x10ec: return "Realtek";
	case 0x1106: return "VIA";
	case 0x15ad: return "VMware";
	case 0x80ee: return "VirtualBox";
	case 0x1033: return "NEC";
	case 0x1912: return "Renesas";
	case 0x1b21: return "ASMedia";
	default:     return NULL;
	}
}
