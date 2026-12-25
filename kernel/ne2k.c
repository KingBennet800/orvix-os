/* Orvix OS - NE2000 Ethernet, and which card there is
 *
 * The card everybody copied. This is for the ones on the PCI bus, such as
 * Realtek's 8029: ten megabits, and what v86 has, the PC in a web page that
 * the demo on Orvix's website runs in.
 *
 * It has 16 KB of its own memory, in pages of 256 bytes, and all that goes in
 * or out of it goes through one port, two bytes at a time. Six pages hold the
 * frame that is being sent. The rest are a ring that frames are put into, each
 * with four bytes in front: how it went, which page the next one is at, and
 * how long it is. As with the other card, nothing here uses interrupts.
 */
#include "net.h"

#define CR     0x00			/* page 0 of the registers */
#define PSTART 0x01
#define PSTOP  0x02
#define BNRY   0x03			/* read up to here */
#define TPSR   0x04
#define TBCR0  0x05
#define TBCR1  0x06
#define ISR    0x07
#define RSAR0  0x08
#define RSAR1  0x09
#define RBCR0  0x0a
#define RBCR1  0x0b
#define RCR    0x0c
#define TCR    0x0d
#define DCR    0x0e
#define IMR    0x0f
#define PAR0   0x01			/* page 1 */
#define CURR   0x07			/* written up to here */
#define MAR0   0x08
#define DATA   0x10
#define RESET  0x1f

#define STOP   0x21
#define START  0x22
#define SEND   0x26
#define READ   0x0a
#define WRITE  0x12
#define PAGE1  0x40

#define TX_AT  0x40			/* pages */
#define RX_AT  0x46
#define RX_END 0x80

static const struct { u16 vendor, device; const char *name; } models[] = {
	{ 0x10ec, 0x8029, "Realtek 8029" },	/* QEMU, v86 */
	{ 0x1050, 0x0940, "Winbond 89C940" },
	{ 0x11f6, 0x1401, "Compex RL2000" },
	{ 0x8e2e, 0x3000, "KTI ET32P2" },
	{ 0x4a14, 0x5000, "NetVin NV5000" },
};

static u16 io;				/* 0: there is none */
static u8  mac[6], next;
static char status[80];

static void wr(int r, u8 v) { outb((u16)(io + r), v); }
static u8   rd(int r)       { return inb((u16)(io + r)); }

/* Says what will come through the data port. */
static void remote(u8 how, u32 at, u32 n)
{
	wr(CR, START);
	wr(RBCR0, (u8)n);
	wr(RBCR1, (u8)(n >> 8));
	wr(RSAR0, (u8)at);
	wr(RSAR1, (u8)(at >> 8));
	wr(CR, how);
}

static void take(u32 at, u8 *p, u32 n)
{
	u32 i;

	remote(READ, at, (n + 1) & ~1u);
	for (i = 0; i < n; i += 2) {
		u16 v = inw((u16)(io + DATA));

		p[i] = (u8)v;
		if (i + 1 < n)
			p[i + 1] = (u8)(v >> 8);
	}
	wr(ISR, 0x40);
}

/* Empties the ring and starts from the beginning of it. */
static void begin(void)
{
	int i;

	wr(CR, STOP);
	sleep_ms(2);
	wr(DCR, 0x49);			/* two bytes at a time */
	wr(RBCR0, 0);
	wr(RBCR1, 0);
	wr(RCR, 0x20);			/* take nothing yet */
	wr(TCR, 0x02);			/* and send nothing */
	wr(TPSR, TX_AT);
	wr(PSTART, RX_AT);
	wr(PSTOP, RX_END);
	wr(BNRY, RX_AT);
	wr(ISR, 0xff);
	wr(IMR, 0);
	wr(CR, STOP | PAGE1);
	for (i = 0; i < 6; i++)
		wr(PAR0 + i, mac[i]);
	for (i = 0; i < 8; i++)
		wr(MAR0 + i, 0);
	next = RX_AT + 1;
	wr(CURR, next);
	wr(CR, START);
	wr(TCR, 0);
	wr(RCR, 0x04);			/* what is for us, and for everybody */
}

static int ne2k_init(void)
{
	struct pci_dev *p, *d = NULL;
	const char *name = "";
	u8 prom[12];
	u32 i;
	int from = 0;

	while (!d && (p = pci_find_class(0x02, 0x00, -1, from))) {
		from = (int)(p - pci_at(0)) + 1;
		for (i = 0; i < sizeof(models) / sizeof(models[0]); i++)
			if (p->vendor == models[i].vendor &&
			    p->device == models[i].device) {
				d = p;
				name = models[i].name;
			}
	}
	if (!d)
		return 0;
	io = (u16)(pci_read32(d->bus, d->dev, d->fn, 0x10) & 0xffe0);
	if (!io) {
		strcpy(status, "the network card has no address");
		return 1;
	}
	pci_enable(d);
	/* The enable above is for memory and mastering; this one listens at
	 * ports. */
	pci_write32(d->bus, d->dev, d->fn, 0x04,
		    pci_read32(d->bus, d->dev, d->fn, 0x04) | 1);

	wr(RESET, rd(RESET));
	sleep_ms(5);
	wr(ISR, 0xff);
	wr(CR, STOP);
	wr(DCR, 0x49);
	take(0, prom, sizeof(prom));	/* every byte is there twice */
	for (i = 0; i < 6; i++)
		mac[i] = prom[i * 2];
	if ((mac[0] & 1) || !(mac[0] | mac[1] | mac[2] | mac[3] | mac[4] |
			      mac[5])) {
		strcpy(status, "the card does not know its own address");
		io = 0;
		return 1;
	}
	begin();
	snprintf(status, sizeof(status), "%s, %02x:%02x:%02x:%02x:%02x:%02x",
		 name, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
	return 1;
}

static int ne2k_send(const u8 *p, u32 n)
{
	u32 i, len = n < 60 ? 60 : n;

	if (n > 1514 || (rd(CR) & 0x04))	/* still on the last one */
		return 0;
	remote(WRITE, TX_AT << 8, (len + 1) & ~1u);
	for (i = 0; i < len; i += 2)
		outw((u16)(io + DATA), (u16)((i < n ? p[i] : 0) |
					     (i + 1 < n ? p[i + 1] : 0) << 8));
	wr(ISR, 0x40);
	wr(CR, START);
	wr(TPSR, TX_AT);
	wr(TBCR0, (u8)len);
	wr(TBCR1, (u8)(len >> 8));
	wr(CR, SEND);
	return 1;
}

static int ne2k_poll(void (*fn)(const u8 *, u32))
{
	static u8 frame[1520];
	int n;

	if (rd(ISR) & 0x10) {		/* it was full, and is lost */
		begin();
		return 0;
	}
	for (n = 0; n < 64; n++) {
		u8 head[4], curr;
		u32 at = (u32)next << 8, len, first;

		wr(CR, START | PAGE1);
		curr = rd(CURR);
		wr(CR, START);
		if (curr == next)
			break;
		take(at, head, 4);
		len = head[2] | (u32)head[3] << 8;
		if (head[1] < RX_AT || head[1] >= RX_END || len < 18 ||
		    len > sizeof(frame) + 4) {
			begin();	/* nonsense: there is no telling where
					 * the next one is */
			break;
		}
		len -= 4;		/* the four at the front */
		if (len > 1514)
			len = 1514;
		first = (RX_END << 8) - at - 4;
		if (first > len)
			first = len;
		take(at + 4, frame, first);
		if (len > first)
			take(RX_AT << 8, frame + first, len - first);
		next = head[1];
		wr(BNRY, next == RX_AT ? RX_END - 1 : next - 1);
		if (head[0] & 1)
			fn(frame, len);
	}
	return n;
}

/* ------------------------------------------------------------------ *
 * Whichever there is
 * ------------------------------------------------------------------ */
static int which;			/* 1 Intel, 2 this one */

int nic_init(void)
{
	if (e1000_init())
		which = 1;
	else if (ne2k_init())
		which = 2;
	return which == 1 || (which == 2 && io);
}

int nic_link(void)
{
	return which == 1 ? e1000_link() : which == 2 && io;
}

const u8 *nic_mac(void) { return which == 2 ? mac : e1000_mac(); }

const char *nic_status(void)
{
	return which == 2 ? status : e1000_status();
}

int nic_send(const void *frame, u32 n)
{
	return which == 1 ? e1000_send(frame, n) :
	       which == 2 && io ? ne2k_send(frame, n) : 0;
}

int nic_poll(void (*fn)(const u8 *, u32))
{
	return which == 1 ? e1000_poll(fn) :
	       which == 2 && io ? ne2k_poll(fn) : 0;
}
