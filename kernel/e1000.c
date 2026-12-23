/* Orvix OS - Intel gigabit Ethernet
 *
 * The 8254x family and its PCI Express descendants, which is what QEMU,
 * VirtualBox and VMware pretend to have and what a great many real boards
 * did have. They all still understand the original descriptor format, a
 * 16-byte record in a ring saying where a frame is and how long, so one
 * short driver covers them.
 *
 * Nothing here uses interrupts. The event loop comes round a hundred
 * times a second and empties the ring; the ring is long enough to hold
 * what a gigabit link and a 64 KiB TCP window can put in it meanwhile.
 */
#include "net.h"

#define R_CTRL   0x0000
#define R_STATUS 0x0008
#define R_ICR    0x00c0
#define R_IMC    0x00d8
#define R_RCTL   0x0100
#define R_TCTL   0x0400
#define R_TIPG   0x0410
#define R_RDBAL  0x2800
#define R_RDBAH  0x2804
#define R_RDLEN  0x2808
#define R_RDH    0x2810
#define R_RDT    0x2818
#define R_TDBAL  0x3800
#define R_TDBAH  0x3804
#define R_TDLEN  0x3808
#define R_TDH    0x3810
#define R_TDT    0x3818
#define R_TXDCTL 0x3828
#define R_MTA    0x5200
#define R_RAL    0x5400
#define R_RAH    0x5404

#define NRX 128
#define NTX 32
#define FRAME 2048

struct rx_desc { u32 addr, addr_hi; u16 len, csum; u8 status, err; u16 vlan; };
struct tx_desc { u32 addr, addr_hi; u16 len; u8 cso, cmd, status, css; u16 vlan; };

#define RX_DONE 0x01
#define RX_EOP  0x02
#define TX_CMD  0x0b			/* end of packet, add the CRC, report */
#define TX_DONE 0x01

/* `pcie` parts want one more bit set before they transmit. Only the
 * three QEMU can pretend to be have been tried; the others are the same
 * device as far as this driver uses it. */
static const struct { u16 id; u8 pcie; const char *name; } models[] = {
	{ 0x100e, 0, "Intel 82540EM" },		/* QEMU, VirtualBox */
	{ 0x100f, 0, "Intel 82545EM" },		/* VMware */
	{ 0x1004, 0, "Intel 82543GC" },
	{ 0x1008, 0, "Intel 82544EI" },
	{ 0x100c, 0, "Intel 82544GC" },
	{ 0x1010, 0, "Intel 82546EB" },
	{ 0x1019, 0, "Intel 82547EI" },
	{ 0x1026, 0, "Intel 82545GM" },
	{ 0x1076, 0, "Intel 82541GI" },
	{ 0x107c, 0, "Intel 82541PI" },
	{ 0x105e, 1, "Intel 82571EB" },
	{ 0x107d, 1, "Intel 82572EI" },
	{ 0x108b, 1, "Intel 82573V" },
	{ 0x109a, 1, "Intel 82573L" },
	{ 0x10d3, 1, "Intel 82574L" },		/* QEMU's e1000e */
	{ 0x150c, 1, "Intel 82583V" },
};

static volatile u8 *regs;
static struct rx_desc *rx;
static struct tx_desc *tx;
static u8 *rxbuf, *txbuf;
static u32 rx_at, tx_at;
static u8 mac[6];
static const char *name = "";
static char status[80] = "not looked for yet";

static u32 rd(u32 r) { return *(volatile u32 *)(regs + r); }
static void wr(u32 r, u32 v) { *(volatile u32 *)(regs + r) = v; }

const u8   *e1000_mac(void)    { return mac; }
const char *e1000_name(void)   { return name; }
const char *e1000_status(void) { return status; }
int e1000_link(void) { return regs && (rd(R_STATUS) & 2); }

int e1000_init(void)
{
	struct pci_dev *d = NULL;
	u32 size, i, ral, rah;
	int pcie = 0, from = 0, other = 0;

	while (!d) {
		struct pci_dev *p = pci_find_class(0x02, 0x00, -1, from);

		if (!p)
			break;
		from = (int)(p - pci_at(0)) + 1;
		for (i = 0; i < sizeof(models) / sizeof(models[0]); i++) {
			if (p->vendor == 0x8086 && p->device == models[i].id) {
				d = p;
				pcie = models[i].pcie;
				name = models[i].name;
			}
		}
		if (!d)
			other = (int)(p - pci_at(0)) + 1;
	}
	if (!d) {
		if (other)
			snprintf(status, sizeof(status),
				 "no driver for this card (%04x:%04x)",
				 pci_at(other - 1)->vendor,
				 pci_at(other - 1)->device);
		else
			strcpy(status, "no Ethernet card");
		return 0;
	}

	size = d->bar_size[0] ? d->bar_size[0] : 0x20000;
	if (!d->bar[0] || (d->bar_is_64[0] &&
			   pci_read32(d->bus, d->dev, d->fn, 0x14))) {
		if (!pci_rebase_bar(d, 0, size)) {
			strcpy(status, "the card is out of a 32-bit "
				       "kernel's reach");
			return 0;
		}
	}
	pci_enable(d);
	if (!paging_map_mmio(d->bar[0], size)) {
		strcpy(status, "could not map the card's registers");
		return 0;
	}
	rx = palloc_contig(1);
	tx = palloc_contig(1);
	rxbuf = palloc_contig(NRX * FRAME / PAGE_SIZE);
	txbuf = palloc_contig(NTX * FRAME / PAGE_SIZE);
	if (!rx || !tx || !rxbuf || !txbuf) {
		strcpy(status, "not enough memory");
		return 0;
	}
	regs = (volatile u8 *)d->bar[0];

	/* Quiet, reset, and quiet again: the reset turns interrupts back
	 * on in some parts, and nothing here would ever answer one. */
	wr(R_IMC, 0xffffffffu);
	wr(R_RCTL, 0);
	wr(R_TCTL, 0);
	sleep_ms(20);
	wr(R_CTRL, rd(R_CTRL) | (1u << 26));
	sleep_ms(20);
	for (i = 0; i < 20 && (rd(R_CTRL) & (1u << 26)); i++)
		sleep_ms(10);
	if (rd(R_CTRL) & (1u << 26)) {
		strcpy(status, "the card would not reset");
		regs = NULL;
		return 0;
	}
	wr(R_IMC, 0xffffffffu);
	rd(R_ICR);

	/* Link up, speed worked out by itself. */
	wr(R_CTRL, (rd(R_CTRL) | (1u << 6) | (1u << 5)) &
		   ~((1u << 3) | (1u << 7) | (1u << 31)));

	/* The reset reloaded the address from the card's own memory. */
	ral = rd(R_RAL);
	rah = rd(R_RAH);
	for (i = 0; i < 4; i++)
		mac[i] = (u8)(ral >> (i * 8));
	mac[4] = (u8)rah;
	mac[5] = (u8)(rah >> 8);
	if ((!ral && !(rah & 0xffff)) || (mac[0] & 1)) {
		strcpy(status, "the card does not know its own address");
		regs = NULL;
		return 0;
	}
	wr(R_RAH, rah | 0x80000000u);
	for (i = 0; i < 128; i++)
		wr(R_MTA + i * 4, 0);

	memset(rx, 0, PAGE_SIZE);
	memset(tx, 0, PAGE_SIZE);
	for (i = 0; i < NRX; i++)
		rx[i].addr = (u32)rxbuf + i * FRAME;
	for (i = 0; i < NTX; i++) {
		tx[i].addr = (u32)txbuf + i * FRAME;
		tx[i].status = TX_DONE;
	}
	rx_at = tx_at = 0;

	wr(R_RDBAL, (u32)rx);
	wr(R_RDBAH, 0);
	wr(R_RDLEN, NRX * 16);
	wr(R_RDH, 0);
	wr(R_RDT, NRX - 1);
	/* On, broadcasts too, 2 KiB buffers, drop the CRC. */
	wr(R_RCTL, (1u << 1) | (1u << 15) | (1u << 26));

	wr(R_TDBAL, (u32)tx);
	wr(R_TDBAH, 0);
	wr(R_TDLEN, NTX * 16);
	wr(R_TDH, 0);
	wr(R_TDT, 0);
	if (pcie)
		wr(R_TXDCTL, rd(R_TXDCTL) | (1u << 22));
	wr(R_TIPG, 0x0060200a);
	wr(R_TCTL, (1u << 1) | (1u << 3) | (0x10u << 4) | (0x40u << 12));

	snprintf(status, sizeof(status),
		 "%s, %02x:%02x:%02x:%02x:%02x:%02x", name, mac[0], mac[1],
		 mac[2], mac[3], mac[4], mac[5]);
	return 1;
}

int e1000_send(const void *frame, u32 n)
{
	struct tx_desc *d;

	if (!regs || n > 1514)
		return 0;
	d = &tx[tx_at];
	if (!(*(volatile u8 *)&d->status & TX_DONE))
		return 0;			/* full: it will be sent again */
	memcpy(txbuf + tx_at * FRAME, frame, n);
	if (n < 60) {				/* the shortest there may be */
		memset(txbuf + tx_at * FRAME + n, 0, 60 - n);
		n = 60;
	}
	d->len = (u16)n;
	d->cso = d->css = 0;
	d->vlan = 0;
	d->status = 0;
	d->cmd = TX_CMD;
	tx_at = (tx_at + 1) % NTX;
	__asm__ volatile("" ::: "memory");
	wr(R_TDT, tx_at);
	return 1;
}

int e1000_poll(void (*fn)(const u8 *, u32))
{
	int n = 0;

	if (!regs)
		return 0;
	while (n < NRX && (*(volatile u8 *)&rx[rx_at].status & RX_DONE)) {
		struct rx_desc *d = &rx[rx_at];

		__asm__ volatile("" ::: "memory");
		/* A frame in two pieces is longer than any we asked for. */
		if ((d->status & RX_EOP) && !d->err && d->len >= 14)
			fn(rxbuf + rx_at * FRAME, d->len);
		d->status = 0;
		__asm__ volatile("" ::: "memory");
		wr(R_RDT, rx_at);
		rx_at = (rx_at + 1) % NRX;
		n++;
	}
	return n;
}
