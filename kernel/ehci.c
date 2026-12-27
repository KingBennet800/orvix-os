/* Orvix OS - EHCI host controller driver (USB 2.0)
 *
 * xHCI covers machines built since about 2012. This covers the rest, and
 * it also covers a case the xHCI driver cannot: on a great many Intel
 * chipsets the USB 2.0 ports are behind an EHCI controller with a Rate
 * Matching Hub soldered inside it, so even a modern-looking machine can
 * have its keyboard on this driver rather than the other one.
 *
 * EHCI is schedule-driven rather than ring-driven. The driver builds two
 * linked structures in memory and tells the controller where they are;
 * the controller then walks them forever on its own:
 *
 *   async schedule    a circular list of queue heads, walked whenever
 *                     there is nothing periodic to do. Control and bulk
 *                     transfers live here.
 *   periodic schedule a 1024-entry frame list, one entry per millisecond
 *                     frame, each pointing at a chain of queue heads.
 *                     The controller walks the entry for the current
 *                     frame once per millisecond, which is exactly what
 *                     an interrupt endpoint wants.
 *
 * A queue head holds the endpoint's identity and a transfer overlay; the
 * actual work is a chain of qTDs hung off it, and the controller copies
 * the next qTD into the overlay as it goes.
 *
 * Two things make this harder than it looks:
 *
 *   EHCI only speaks high speed. A low- or full-speed device plugged
 *   into a root port is not this controller's problem at all -- the port
 *   is handed to a companion controller. If that is a UHCI one, uhci.c
 *   takes it from there; Orvix does not drive the OHCI kind. But a low- or full-speed device behind a high-speed hub
 *   IS this controller's problem, and reaching it needs split
 *   transactions: the transfer is addressed to the hub, with the start
 *   and complete phases scheduled into particular microframes.
 *
 *   The firmware is still driving the controller when we arrive. BIOS
 *   legacy USB support owns it so that a USB keyboard works in the boot
 *   menu, and it has to be asked to let go through a PCI capability
 *   before any register write will stick.
 *
 * Interrupts are not used: ehci_poll() is called from the desktop's main
 * loop, same as the xHCI driver, because a keyboard at 125 Hz does not
 * need an interrupt and an interrupt handler that touches the schedule
 * would need locking against the loop that builds it.
 */
#include <stdarg.h>
#include "include/orvix.h"

/* ---- capability registers (offsets from the BAR) ---- */
#define CAP_CAPLENGTH   0x00
#define CAP_HCIVERSION  0x02
#define CAP_HCSPARAMS   0x04
#define CAP_HCCPARAMS   0x08

/* ---- operational registers (offsets from BAR + CAPLENGTH) ---- */
#define OP_USBCMD       0x00
#define OP_USBSTS       0x04
#define OP_USBINTR      0x08
#define OP_FRINDEX      0x0c
#define OP_CTRLDSSEG    0x10
#define OP_PERIODICBASE 0x14
#define OP_ASYNCBASE    0x18
#define OP_CONFIGFLAG   0x40
#define OP_PORTSC       0x44

#define CMD_RS          (1u << 0)
#define CMD_HCRESET     (1u << 1)
#define CMD_PSE         (1u << 4)	/* periodic schedule enable */
#define CMD_ASE         (1u << 5)	/* async schedule enable    */
#define CMD_IAAD        (1u << 6)

#define STS_HALTED      (1u << 12)
#define STS_ASS         (1u << 15)	/* the async list is running */

#define PORT_CCS        (1u << 0)	/* something is connected    */
#define PORT_CSC        (1u << 1)
#define PORT_PED        (1u << 2)	/* port enabled (high speed) */
#define PORT_PEDC       (1u << 3)
#define PORT_OCC        (1u << 5)
#define PORT_RESET      (1u << 8)
#define PORT_LS_SHIFT   10
#define PORT_POWER      (1u << 12)
#define PORT_OWNER      (1u << 13)	/* 1 => a companion owns it  */
/* Writing a 1 to a change bit clears it, so the bits that must never be
 * written back by accident are masked out of every read-modify-write. */
#define PORT_RWC        (PORT_CSC | PORT_PEDC | PORT_OCC)

/* ---- qTD and queue head ---- */
#define PTR_TERMINATE   1u
#define PTR_TYPE_QH     (1u << 1)

#define TD_STS_ACTIVE   0x80
#define TD_STS_HALTED   0x40
#define TD_STS_ERRMASK  0x7c	/* buffer, babble, transaction, missed */

#define TD_PID_OUT      (0u << 8)
#define TD_PID_IN       (1u << 8)
#define TD_PID_SETUP    (2u << 8)
#define TD_CERR         (3u << 10)
#define TD_IOC          (1u << 15)
#define TD_BYTES(n)     (((u32)(n) & 0x7fff) << 16)
#define TD_TOGGLE       (1u << 31)

struct qtd {
	u32 next;
	u32 alt;
	u32 token;
	u32 buf[5];
	u32 ext[5];
	u32 pad[3];			/* to 64 bytes, keeping 32-byte
					 * alignment for whatever follows */
};

struct qh {
	u32 link;
	u32 chars;
	u32 caps;
	u32 cur;
	/* the transfer overlay: the controller writes the running qTD here */
	u32 next;
	u32 alt;
	u32 token;
	u32 buf[5];
	u32 ext[5];
	u32 pad[7];			/* to 96 bytes */
};

/* chars */
#define QH_ADDR(a)      ((u32)(a) & 0x7f)
#define QH_EP(e)        (((u32)(e) & 0xf) << 8)
#define QH_EPS_FULL     (0u << 12)
#define QH_EPS_LOW      (1u << 12)
#define QH_EPS_HIGH     (2u << 12)
#define QH_DTC          (1u << 14)	/* take the toggle from the qTD */
#define QH_HEAD         (1u << 15)
#define QH_MAXP(m)      (((u32)(m) & 0x7ff) << 16)
#define QH_CONTROL      (1u << 27)	/* control EP below high speed  */
#define QH_RL(n)        (((u32)(n) & 0xf) << 28)
/* caps */
#define QH_SMASK(m)     ((u32)(m) & 0xff)
#define QH_CMASK(m)     (((u32)(m) & 0xff) << 8)
#define QH_HUB_PORT(p)  (((u32)(p) & 0x7f) << 16)
#define QH_HUB_ADDR(a)  (((u32)(a) & 0x7f) << 23)
#define QH_MULT(m)      (((u32)(m) & 3) << 30)

/* ---- USB standard requests ---- */
#define REQ_GET_STATUS      0
#define REQ_CLEAR_FEATURE   1
#define REQ_SET_FEATURE     3
#define REQ_SET_ADDRESS     5
#define REQ_GET_DESCRIPTOR  6
#define REQ_SET_CONFIG      9
#define REQ_SET_INTERFACE   11
#define REQ_SET_PROTOCOL    0x0b	/* HID class */

#define DESC_DEVICE     1
#define DESC_CONFIG     2
#define DESC_STRING     3
#define DESC_HUB        0x29

/* hub class features */
#define HF_PORT_RESET       4
#define HF_PORT_POWER       8
#define HF_C_PORT_CONNECTION 16
#define HF_C_PORT_ENABLE    17
#define HF_C_PORT_RESET     20

struct setup {
	u8  type;
	u8  req;
	u16 value;
	u16 index;
	u16 length;
} __attribute__((packed));

/* ------------------------------------------------------------------ *
 * Driver state
 * ------------------------------------------------------------------ */
#define MAX_DEV     8
#define HID_BASE    12		/* after the slots of xhci.c */
#define MAX_PORTS   16
#define EHCI_DATA   256		/* the largest report this accepts */

/* How many interrupt transfers are kept in flight per device.
 *
 * One at a time does not work. A boot keyboard reports the set of keys
 * currently held, so every report is a state the driver has to see --
 * miss one and the keystroke it described never happened. With a single
 * transfer armed, every report that arrives between a completion and
 * the driver noticing it is dropped on the floor, and the window is
 * however long the desktop takes to composite a frame. Typing quickly
 * lost roughly a third of the characters.
 *
 * Eight transfers, each into its own slot, cover eight poll intervals
 * -- comfortably longer than any frame. */
#define EHCI_QUEUE  8
#define EHCI_SLOT   64		/* bytes per queued report */

enum { SPEED_FULL, SPEED_LOW, SPEED_HIGH };

struct ehc;

struct device {
	struct ehc *e;
	int used;
	int addr;
	int speed;
	int ep0_max;
	int proto;			/* 1 keyboard, 2 mouse, 0 unknown */
	int boot;			/* and has the boot protocol */
	int ep_in;
	int ep_max;
	int interval_ms;
	int hub_addr, hub_port;		/* 0 when on a root port */
	struct qh  *qh;			/* its interrupt queue head */
	struct qtd *td;			/* EHCI_QUEUE of them, in a ring */
	u8  *data;			/* EHCI_QUEUE slots of EHCI_SLOT */
	int  consume;			/* the next one to harvest */
	u32  reports;
	u32  errors;
	char name[48];
	int  port;			/* the root port it is on, or behind */
	/* a stick: two bulk pipes instead */
	int  stick;
	struct usb_bulk pipe;
	u32  toggle[2];			/* out, in: TD_TOGGLE or 0 */
};

/* One of these to a controller. Intel's chipsets before 2012 have two, each
 * with half of the machine's ports. */
#define MAX_EHC   3
#define MAX_HUBS  4

struct ehc {
	u8  *cap;			/* capability registers */
	u8  *op;			/* operational registers */
	int  nports;
	int  next_addr;
	struct pci_dev *pdev;
	u32 *framelist;			/* 1024 entries */
	struct qh *async;		/* the reclamation head */
	struct qh *ctrl_qh;		/* one queue head for all control */
	struct qtd *ctrl_td;		/* three qTDs: setup, data, status */
	u8  *ctrl_buf;
	struct qh *bulk_qh;		/* and one for the sticks */
	struct qtd *bulk_td;		/* three qTDs, and one that is none */
	char port_note[MAX_PORTS][48];
};

static struct ehc es[MAX_EHC];
static struct ehc *E = es;		/* whichever is being worked with */
static int  ne;				/* how many of them run */
static int  ndevices, unwanted;

struct hub {
	struct device d;
	int ports, next;
};
static struct hub hubs[MAX_HUBS];
static int  nhubs;
static struct device devs[MAX_DEV];
static char last_error[96] = "not probed";

static void say(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(last_error, sizeof(last_error), fmt, ap);
	va_end(ap);
}

static inline u32 rd32(const u8 *base, u32 off)
{
	return *(volatile u32 *)(base + off);
}

static inline void wr32(u8 *base, u32 off, u32 v)
{
	*(volatile u32 *)(base + off) = v;
}

static inline u16 rd16(const u8 *base, u32 off)
{
	return *(volatile u16 *)(base + off);
}

static u32 portsc(int p) { return rd32(E->op, OP_PORTSC + (u32)p * 4); }

static void portsc_write(int p, u32 v)
{
	wr32(E->op, OP_PORTSC + (u32)p * 4, v);
}

/* ------------------------------------------------------------------ *
 * Taking the controller from the firmware
 *
 * BIOS legacy USB support is still driving this controller when we get
 * here -- that is how a USB keyboard works in the boot menu -- and until
 * it lets go, writes to the operational registers either do nothing or
 * are undone behind our back. The handshake is in PCI config space, at a
 * capability whose offset the controller itself reports.
 * ------------------------------------------------------------------ */
#define LEGSUP_HC_BIOS  (1u << 16)	/* the firmware owns it */
#define LEGSUP_HC_OS    (1u << 24)	/* we are asking for it */

static void take_from_bios(u32 hcc)
{
	u8 eecp = (u8)((hcc >> 8) & 0xff);
	int guard;

	while (eecp >= 0x40) {
		u32 cap0 = pci_read32(E->pdev->bus, E->pdev->dev, E->pdev->fn, eecp);

		if ((cap0 & 0xff) != 1) {		/* 1 == USBLEGSUP */
			eecp = (u8)((cap0 >> 8) & 0xff);
			continue;
		}

		if (!(cap0 & LEGSUP_HC_BIOS))
			return;				/* already ours */

		pci_write32(E->pdev->bus, E->pdev->dev, E->pdev->fn, eecp,
			    cap0 | LEGSUP_HC_OS);

		/* The firmware clears its own bit when it has finished
		 * tidying up; until then the controller is still being
		 * driven by someone else. */
		for (guard = 0; guard < 1000; guard++) {
			u32 now = pci_read32(E->pdev->bus, E->pdev->dev, E->pdev->fn,
					     eecp);

			if (!(now & LEGSUP_HC_BIOS))
				return;
			sleep_ms(1);
		}
		return;
	}
}

/* ------------------------------------------------------------------ *
 * Schedule plumbing
 * ------------------------------------------------------------------ */
static void *dma_alloc(u32 bytes)
{
	u32 frames = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;
	void *p = palloc_contig(frames);

	if (p)
		memset(p, 0, frames * PAGE_SIZE);
	return p;
}

static void qtd_init(struct qtd *t, u32 token, u32 phys, int len)
{
	int i;

	memset(t, 0, sizeof(*t));
	t->next = PTR_TERMINATE;
	t->alt  = PTR_TERMINATE;
	t->token = token;

	/* A transfer may straddle pages; the controller follows buf[] one
	 * 4 KiB page at a time, so every page it will touch has to be
	 * listed. The first entry carries the offset within its page. */
	t->buf[0] = phys;
	for (i = 1; i < 5 && (int)(i * PAGE_SIZE) < len + (int)(phys & 0xfff);
	     i++)
		t->buf[i] = (phys & ~0xfffu) + (u32)i * PAGE_SIZE;
}

static int qtd_wait(struct qtd *t, u32 ms)
{
	u32 deadline = timer_ms() + ms;

	for (;;) {
		u32 tok = t->token;

		if (!(tok & TD_STS_ACTIVE)) {
			if (tok & (TD_STS_HALTED | TD_STS_ERRMASK))
				return -1;
			return 0;
		}
		if ((s32)(timer_ms() - deadline) >= 0)
			return -2;
	}
}

/* ------------------------------------------------------------------ *
 * Control transfers
 *
 * One queue head, reused: enumeration is strictly sequential and nothing
 * else in the driver issues control transfers, so there is never more
 * than one in flight.
 * ------------------------------------------------------------------ */
static void ctrl_setup_qh(int addr, int speed, int max,
			  int hub_addr, int hub_port)
{
	u32 chars = QH_ADDR(addr) | QH_EP(0) | QH_DTC | QH_HEAD |
		    QH_MAXP(max) | QH_RL(15);
	u32 caps  = QH_MULT(1);

	chars |= (speed == SPEED_HIGH) ? QH_EPS_HIGH
	       : (speed == SPEED_LOW)  ? QH_EPS_LOW : QH_EPS_FULL;

	/* A control endpoint below high speed is reached by split
	 * transaction, and the controller has to be told which hub and
	 * which of its ports to split to. */
	if (speed != SPEED_HIGH) {
		chars |= QH_CONTROL;
		caps  |= QH_HUB_ADDR(hub_addr) | QH_HUB_PORT(hub_port) |
			 QH_CMASK(0x1c);
	}

	memset(E->ctrl_qh, 0, sizeof(*E->ctrl_qh));
	E->ctrl_qh->link  = (u32)E->ctrl_qh | PTR_TYPE_QH;	/* a ring of one */
	E->ctrl_qh->chars = chars;
	E->ctrl_qh->caps  = caps;
	E->ctrl_qh->cur   = 0;
	E->ctrl_qh->next  = PTR_TERMINATE;
	E->ctrl_qh->alt   = PTR_TERMINATE;
	E->ctrl_qh->token = 0;
}

/* The list may only be started or stopped once it has done what it was
 * told the last time, which takes it up to a millisecond. */
static void async_wait(void)
{
	u32 t0 = timer_ms();

	while (!(rd32(E->op, OP_USBCMD) & CMD_ASE) !=
	       !(rd32(E->op, OP_USBSTS) & STS_ASS) && timer_ms() - t0 < 50)
		;
}

static void async_start(struct qh *q)
{
	async_wait();
	wr32(E->op, OP_ASYNCBASE, (u32)q);
	wr32(E->op, OP_USBCMD, rd32(E->op, OP_USBCMD) | CMD_ASE | CMD_RS);
}

static void async_stop(void)
{
	async_wait();
	wr32(E->op, OP_USBCMD, rd32(E->op, OP_USBCMD) & ~CMD_ASE);
	async_wait();
}

static int control(int addr, int speed, int max, int hub_addr, int hub_port,
		   u8 type, u8 req, u16 value, u16 index, void *data, int len)
{
	struct setup *s = (struct setup *)E->ctrl_buf;
	u8 *payload = E->ctrl_buf + 64;
	int in = (type & 0x80) != 0;
	int n = 0, rc;

	if (len > EHCI_DATA)
		return -1;

	s->type   = type;
	s->req    = req;
	s->value  = value;
	s->index  = index;
	s->length = (u16)len;

	if (len && !in)
		memcpy(payload, data, (size_t)len);

	ctrl_setup_qh(addr, speed, max, hub_addr, hub_port);

	/* SETUP always goes out with DATA0; the data stage starts at
	 * DATA1 and the status stage is DATA1 as well. */
	qtd_init(&E->ctrl_td[n], TD_PID_SETUP | TD_CERR | TD_STS_ACTIVE |
		 TD_BYTES(8), (u32)E->ctrl_buf, 8);
	n++;

	if (len) {
		qtd_init(&E->ctrl_td[n], (in ? TD_PID_IN : TD_PID_OUT) |
			 TD_CERR | TD_STS_ACTIVE | TD_BYTES(len) | TD_TOGGLE,
			 (u32)payload, len);
		E->ctrl_td[n - 1].next = (u32)&E->ctrl_td[n];
		n++;
	}

	/* The status stage runs the opposite direction to the data stage,
	 * and is what actually tells us the device accepted the request. */
	qtd_init(&E->ctrl_td[n], (in ? TD_PID_OUT : TD_PID_IN) | TD_CERR |
		 TD_STS_ACTIVE | TD_IOC | TD_TOGGLE, 0, 0);
	E->ctrl_td[n - 1].next = (u32)&E->ctrl_td[n];
	n++;

	E->ctrl_qh->next = (u32)&E->ctrl_td[0];

	async_start(E->ctrl_qh);

	rc = qtd_wait(&E->ctrl_td[n - 1], 1000);

	/* Unhook before returning: the controller walks the async list
	 * forever, and a qTD chain left behind would be retried. */
	async_stop();
	E->ctrl_qh->next = PTR_TERMINATE;

	if (rc < 0)
		return rc;
	if (len && in)
		memcpy(data, payload, (size_t)len);
	return 0;
}

/* The same, for something that has an address. */
static int ask(struct device *d, u8 type, u8 req, u16 value, u16 index,
	       void *data, int len)
{
	E = d->e;
	return control(d->addr, d->speed, d->ep0_max, d->hub_addr,
		       d->hub_port, type, req, value, index, data, len);
}

/* ------------------------------------------------------------------ *
 * Sticks
 *
 * A bulk transfer is a queue head of its own on the async list, there for
 * as long as the transfer is. It keeps count of the toggle itself, and
 * that is what has to be remembered from one to the next.
 * ------------------------------------------------------------------ */
#define BULK_TD 16384u			/* one qTD's worth, wherever it starts */

static int stick_control(void *dev, u8 type, u8 req, u16 value, u16 index,
			 void *data, int len)
{
	return ask(dev, type, req, value, index, data, len);
}

static void stick_unhalt(void *dev, int in)
{
	((struct device *)dev)->toggle[in] = 0;
}

static int stick_bulk(void *dev, int in, void *buf, u32 len, u32 ms)
{
	struct device *d = dev;
	struct qh *q;
	u32 at, got = 0, t0;
	int n = 0, i, rc = 0;

	E = d->e;
	q = E->bulk_qh;
	if (!len || len > 3 * BULK_TD)
		return -1;
	memset(q, 0, sizeof(*q));
	q->link  = (u32)q | PTR_TYPE_QH;
	q->chars = QH_ADDR(d->addr) | QH_EP(in ? d->pipe.in : d->pipe.out) |
		   QH_HEAD | QH_MAXP(in ? d->pipe.in_max : d->pipe.out_max) |
		   (d->speed == SPEED_HIGH ? QH_EPS_HIGH | QH_RL(8)
					   : QH_EPS_FULL);
	q->caps  = QH_MULT(1) | (d->speed == SPEED_HIGH ? 0 :
		   QH_HUB_ADDR(d->hub_addr) | QH_HUB_PORT(d->hub_port));

	/* If less comes than was asked for, what follows is not for this
	 * transfer: a qTD that is not active, where the queue stops. */
	qtd_init(&E->bulk_td[3], 0, 0, 0);
	for (at = 0; at < len; at += BULK_TD, n++) {
		u32 k = len - at < BULK_TD ? len - at : BULK_TD;

		qtd_init(&E->bulk_td[n], (in ? TD_PID_IN : TD_PID_OUT) |
			 TD_CERR | TD_STS_ACTIVE | TD_BYTES(k),
			 (u32)buf + at, (int)k);
		E->bulk_td[n].alt = (u32)&E->bulk_td[3];
		if (n)
			E->bulk_td[n - 1].next = (u32)&E->bulk_td[n];
	}
	q->next  = (u32)&E->bulk_td[0];
	q->alt   = PTR_TERMINATE;
	q->token = d->toggle[in];
	async_start(q);

	t0 = timer_ms();
	for (i = 0; i < n && !rc; ) {
		u32 tok = E->bulk_td[i].token;
		u32 k = len - (u32)i * BULK_TD, left = (tok >> 16) & 0x7fff;

		if (tok & TD_STS_ACTIVE) {
			if (timer_ms() - t0 >= ms)
				rc = -1;
			continue;
		}
		/* No more tries left means that nothing answered. */
		if (tok & TD_STS_HALTED) {
			rc = (tok & TD_CERR) && !(tok & 0x30) ? USB_HALTED : -1;
			continue;
		}
		if (k > BULK_TD)
			k = BULK_TD;
		got += k - left;
		if (left)
			break;
		i++;
	}
	async_stop();
	d->toggle[in] = q->token & TD_TOGGLE;
	if (rc) {
		d->errors++;
		return rc;
	}
	d->reports++;
	return (int)got;
}

/* A hub on the root port would have to be asked, which is what is done
 * about once in three seconds. */
static int stick_gone(void *dev)
{
	struct device *d = dev;

	E = d->e;
	return (portsc(d->port) & (PORT_CCS | PORT_CSC)) != PORT_CCS;
}

static const struct usb_host stick_host = {
	stick_control, stick_bulk, stick_unhalt, stick_gone
};

/* ------------------------------------------------------------------ *
 * The periodic schedule
 * ------------------------------------------------------------------ */
static void periodic_add(struct qh *q, int interval_ms)
{
	int step = 1, i;

	/* Frame-list granularity is one millisecond, so a device asking
	 * for 8 ms is polled every 8th frame. Anything faster than 1 ms
	 * is simply every frame. */
	while (step * 2 <= interval_ms && step < 256)
		step *= 2;

	for (i = 0; i < 1024; i += step) {
		/* Chain, never overwrite.
		 *
		 * This used to assign the whole frame list, which silently
		 * unlinked every interrupt endpoint set up before it -- so
		 * plugging in a mouse stopped the keyboard. */
		q->link = E->framelist[i];
		E->framelist[i] = (u32)q | PTR_TYPE_QH;
	}
}

/* Put one slot back in service. The qTD stays linked into the ring the
 * whole time; only its token and buffer pointers are rewritten, so the
 * controller never sees a half-built chain. */
static void interrupt_rearm(struct device *d, int slot)
{
	u32 token = TD_PID_IN | TD_CERR | TD_STS_ACTIVE | TD_IOC |
		    TD_BYTES(d->ep_max);
	struct qtd *t = &d->td[slot];
	u32 next = (u32)&d->td[(slot + 1) % EHCI_QUEUE];

	qtd_init(t, token, (u32)(d->data + slot * EHCI_SLOT), d->ep_max);
	t->next = next;
	t->alt  = next;
}

/* Build the ring and hand it to the queue head. */
static void interrupt_arm(struct device *d)
{
	int i;

	for (i = 0; i < EHCI_QUEUE; i++)
		interrupt_rearm(d, i);
	d->consume = 0;

	d->qh->next  = (u32)&d->td[0];
	d->qh->alt   = PTR_TERMINATE;
	/* Clearing the overlay's status is what makes the controller pick
	 * the ring up rather than resume whatever it last finished. */
	d->qh->token = 0;
	d->qh->cur   = 0;
}

static int interrupt_open(struct device *d)
{
	u32 chars, caps;

	d->qh = dma_alloc(sizeof(struct qh));
	d->td = dma_alloc(sizeof(struct qtd) * EHCI_QUEUE);
	d->data = dma_alloc(EHCI_SLOT * EHCI_QUEUE);
	if (!d->qh || !d->td || !d->data)
		return -1;

	chars = QH_ADDR(d->addr) | QH_EP(d->ep_in & 0xf) | QH_DTC |
		QH_MAXP(d->ep_max);
	chars |= (d->speed == SPEED_HIGH) ? QH_EPS_HIGH
	       : (d->speed == SPEED_LOW)  ? QH_EPS_LOW : QH_EPS_FULL;

	caps = QH_MULT(1) | QH_SMASK(0x01);
	if (d->speed != SPEED_HIGH) {
		/* Split transaction: start in microframe 0, look for the
		 * completion in 2, 3 and 4. The hub needs a microframe to
		 * do the transfer at the slow device's own speed, so the
		 * complete-split mask must not include the one the
		 * start-split went out in. */
		caps |= QH_HUB_ADDR(d->hub_addr) | QH_HUB_PORT(d->hub_port) |
			QH_CMASK(0x1c);
	}

	memset(d->qh, 0, sizeof(*d->qh));
	d->qh->link  = PTR_TERMINATE;
	d->qh->chars = chars;
	d->qh->caps  = caps;
	d->qh->next  = PTR_TERMINATE;
	d->qh->alt   = PTR_TERMINATE;

	interrupt_arm(d);
	periodic_add(d->qh, d->interval_ms);

	wr32(E->op, OP_USBCMD, rd32(E->op, OP_USBCMD) | CMD_PSE | CMD_RS);
	return 0;
}

/* ------------------------------------------------------------------ *
 * Enumeration
 * ------------------------------------------------------------------ */
static struct device *dev_alloc(void)
{
	int i;

	for (i = 0; i < MAX_DEV; i++)
		if (!devs[i].used)
			return &devs[i];
	return NULL;
}

/* Walk a configuration descriptor for the first HID interrupt IN
 * endpoint, and note which boot protocol the interface claims. */
static int parse_config(struct device *d, const u8 *cfg, int len)
{
	int i = 0, in_hid = 0, iface = -1;

	d->proto = 0;
	d->ep_in = 0;

	while (i + 2 <= len) {
		int dl = cfg[i];
		int dt = cfg[i + 1];

		if (dl < 2 || i + dl > len)
			break;

		if (dt == 4 && dl >= 9) {		/* interface */
			in_hid = (cfg[i + 5] == 0x03);	/* class HID    */
			iface  = cfg[i + 2];
			/* Boot protocol: 1 keyboard, 2 mouse. Subclass 1
			 * is what says the fixed report layout applies. */
			d->boot = cfg[i + 6] == 1;
			if (in_hid && d->boot)
				d->proto = cfg[i + 7];
			else if (in_hid)
				d->proto = 0;
		} else if (dt == 5 && dl >= 7 && in_hid) {	/* endpoint */
			u8 addr = cfg[i + 2];
			u8 attr = cfg[i + 3];

			if ((addr & 0x80) && (attr & 3) == 3) {
				d->ep_in = addr & 0xf;
				d->ep_max = cfg[i + 4] | (cfg[i + 5] << 8);
				d->interval_ms = cfg[i + 6];
				if (d->speed == SPEED_HIGH) {
					/* High speed states the interval
					 * as 2^(n-1) microframes. */
					int n = cfg[i + 6];
					int uf = 1;

					while (n > 1 && uf < 256) {
						uf *= 2;
						n--;
					}
					d->interval_ms = uf / 8;
				}
				if (d->interval_ms < 1)
					d->interval_ms = 1;
				if (d->ep_max > EHCI_SLOT)
					d->ep_max = EHCI_SLOT;
				return iface;
			}
		}
		i += dl;
	}
	return in_hid ? iface : -1;
}

/* It has an address: find out what it is and set it going. 0 if it is, 1
 * if it is fine but nothing Orvix has a use for, -1 if it is not. */
static int configure(struct device *d, const char *where)
{
	u8 cfg[EHCI_DATA];
	int total, iface;

	/* The configuration descriptor's first nine bytes say how long
	 * the whole thing is; everything interesting is in the rest. */
	if (ask(d, 0x80, REQ_GET_DESCRIPTOR, (DESC_CONFIG << 8), 0, cfg, 9) < 0)
		return -1;
	total = cfg[2] | (cfg[3] << 8);
	if (total > (int)sizeof(cfg))
		total = (int)sizeof(cfg);
	if (ask(d, 0x80, REQ_GET_DESCRIPTOR, (DESC_CONFIG << 8), 0, cfg,
		total) < 0)
		return -1;

	iface = parse_config(d, cfg, total);
	if (!d->ep_in) {
		d->stick = usbdisk_find(cfg, total, &d->pipe);
		if (!d->stick) {
			unwanted++;
			return 1;
		}
	}
	if (ask(d, 0x00, REQ_SET_CONFIG, cfg[5], 0, NULL, 0) < 0) {
		say("described itself, but would not configure");
		return -1;
	}
	if (d->stick) {
		d->used = 1;
		ndevices++;
		snprintf(d->name, sizeof(d->name), "%s stick",
			 d->speed == SPEED_HIGH ? "high-speed" : "full-speed");
		kprintf("    %s on %s\n", d->name, where);
		usbdisk_attach(&stick_host, d, &d->pipe);
		return 0;
	}
	usbhid_forget(HID_BASE + (int)(d - devs));

	/* Boot protocol, not report protocol: it is the whole reason this
	 * driver does not have to parse a report descriptor. */
	if (iface >= 0)
		ask(d, 0x21, REQ_SET_PROTOCOL, 0, (u16)iface, NULL, 0);

	/* A tablet has none, and has to say what its reports look like. */
	if (iface >= 0 && !d->boot) {
		u8 rd[128];

		memset(rd, 0, sizeof(rd));
		if (ask(d, 0x81, REQ_GET_DESCRIPTOR, 0x22 << 8, (u16)iface,
			rd, sizeof(rd)) >= 0)
			d->proto = usbhid_describe(HID_BASE + (int)(d - devs),
						   rd, sizeof(rd));
	}

	if (interrupt_open(d) < 0) {
		say("out of memory for the interrupt endpoint");
		return -1;
	}

	d->used = 1;
	ndevices++;
	snprintf(d->name, sizeof(d->name), "%s %s",
		 d->speed == SPEED_HIGH ? "high-speed"
		 : d->speed == SPEED_LOW ? "low-speed" : "full-speed",
		 d->proto == 1 ? "keyboard" : d->proto == 2 ? "mouse"
		 : d->proto == HID_TABLET ? "tablet" : "HID device");
	kprintf("    %s on %s\n", d->name, where);
	return 0;
}

static int setup_device(struct device *d, const char *where)
{
	u8 desc[18];
	int addr = E->next_addr;

	/* Address 0 at the smallest packet size every device must
	 * support. The real maximum comes out of the descriptor, and for
	 * a low-speed device it is 8 -- asking for 64 from one of those
	 * gets no answer at all. */
	d->addr = 0;
	d->ep0_max = 8;

	if (control(0, d->speed, 8, d->hub_addr, d->hub_port,
		    0x80, REQ_GET_DESCRIPTOR, (DESC_DEVICE << 8), 0,
		    desc, 8) < 0) {
		say("device would not describe itself");
		return -1;
	}
	d->ep0_max = desc[7] ? desc[7] : 8;

	/* SET_ADDRESS is sent to address 0, because the device only
	 * starts answering on the new one after the request completes.
	 * Sending it to the new address asks a device that does not exist
	 * yet. */
	if (control(0, d->speed, d->ep0_max, d->hub_addr, d->hub_port,
		    0x00, REQ_SET_ADDRESS, (u16)addr, 0, NULL, 0) < 0) {
		say("device would not take an address");
		return -1;
	}
	sleep_ms(4);				/* the spec's recovery time */
	d->addr = addr;
	E->next_addr++;

	if (control(d->addr, d->speed, d->ep0_max, d->hub_addr, d->hub_port,
		    0x80, REQ_GET_DESCRIPTOR, (DESC_DEVICE << 8), 0,
		    desc, 18) < 0) {
		say("addressed, but it would not describe itself");
		return -1;
	}

	return configure(d, where);
}

/* ---- hubs ----
 *
 * Mostly this means the Rate Matching Hub inside an Intel chipset's EHCI
 * controller: its root ports report high speed and a hub, and every
 * actual keyboard and mouse is one level further down.
 */
static void hub_port(struct device *hub, int p)
{
	u8 st[4];
	struct device *d;
	int speed, guard;
	u16 status;
	char where[32];

	if (ask(hub, 0xa3, REQ_GET_STATUS, 0, (u16)p, st, 4) < 0) {
		kprintf("    hub port %d: status read failed\n", p);
		return;
	}
	status = (u16)(st[0] | (st[1] << 8));
	if (st[2] & 1)
		ask(hub, 0x23, REQ_CLEAR_FEATURE, HF_C_PORT_CONNECTION,
		    (u16)p, NULL, 0);
	if (!(status & 0x0001))			/* nothing connected */
		return;

	ask(hub, 0x23, REQ_SET_FEATURE, HF_PORT_RESET, (u16)p, NULL, 0);
	for (guard = 0; guard < 50; guard++) {
		sleep_ms(10);
		if (ask(hub, 0xa3, REQ_GET_STATUS, 0, (u16)p, st, 4) < 0)
			break;
		status = (u16)(st[0] | (st[1] << 8));
		if ((status & 0x0012) == 0x0002)	/* enabled, and done */
			break;
	}
	ask(hub, 0x23, REQ_CLEAR_FEATURE, HF_C_PORT_RESET, (u16)p, NULL, 0);
	sleep_ms(20);

	if (!(status & 0x0002)) {
		kprintf("    hub port %d: reset, status %04x, not enabled\n",
			p, status);
		return;
	}

	/* Bit 9 is low speed, bit 10 is high speed, neither is full
	 * speed. */
	speed = (status & 0x0200) ? SPEED_LOW
	      : (status & 0x0400) ? SPEED_HIGH : SPEED_FULL;
	kprintf("    hub port %d: status %04x, %s speed\n", p, status,
		speed == SPEED_HIGH ? "high"
		: speed == SPEED_LOW ? "low" : "full");

	d = dev_alloc();
	if (!d)
		return;
	memset(d, 0, sizeof(*d));
	d->e = E;
	d->speed = speed;
	d->port = hub->port;
	/* Split transactions are addressed to the hub this device hangs
	 * off, not to the device. A device behind a hub that is itself
	 * behind a hub would need the outer hub's address here; Orvix goes
	 * one level down, which is where every built-in keyboard actually
	 * is. */
	d->hub_addr = hub->addr;
	d->hub_port = p;

	snprintf(where, sizeof(where), "hub port %d", p);
	if (setup_device(d, where))
		memset(d, 0, sizeof(*d));
}

static void enumerate_hub(struct device *hub)
{
	u8 hd[8];
	int ports, p;

	if (ask(hub, 0xa0, REQ_GET_DESCRIPTOR, (DESC_HUB << 8), 0, hd, 8) < 0)
		return;
	ports = hd[2];
	if (ports > 15)
		ports = 15;

	/* Power first: a bus-powered hub brings its ports up only when
	 * asked, and an unpowered port reports nothing connected no
	 * matter what is plugged into it. */
	for (p = 1; p <= ports; p++)
		ask(hub, 0x23, REQ_SET_FEATURE, HF_PORT_POWER, (u16)p, NULL,
		    0);
	sleep_ms(100);				/* power-on settling */

	for (p = 1; p <= ports; p++)
		hub_port(hub, p);
	if (nhubs < MAX_HUBS && ports) {
		hubs[nhubs].d = *hub;
		hubs[nhubs].ports = ports;
		hubs[nhubs++].next = 1;
	}
}

/* Is this a hub rather than something we can read reports from? */
static int probe_is_hub(struct device *d)
{
	u8 desc[18];

	if (control(d->addr, d->speed, d->ep0_max, d->hub_addr, d->hub_port,
		    0x80, REQ_GET_DESCRIPTOR, (DESC_DEVICE << 8), 0,
		    desc, 18) < 0)
		return 0;
	return desc[4] == 0x09;			/* class 9 == hub */
}

static int enumerate_root_port(int p)
{
	u32 sc = portsc(p);
	struct device *d;
	int guard;

	E->port_note[p][0] = '\0';
	if (sc & PORT_CSC)
		portsc_write(p, (sc & ~PORT_RWC) | PORT_CSC);
	if (!(sc & PORT_CCS))
		return 0;

	if (sc & PORT_OWNER) {
		strzcpy(E->port_note[p], "not high speed, released to a companion",
			sizeof(E->port_note[p]));
		return 0;
	}

	/* Reset, which is also how the port decides whether the device on
	 * it is high speed: a high-speed device chirps during reset and
	 * the controller enables the port. One that does not gets handed
	 * to a companion controller instead. */
	portsc_write(p, (sc & ~(PORT_RWC | (u32)PORT_PED)) | PORT_RESET);
	sleep_ms(50);
	sc = portsc(p);
	portsc_write(p, sc & ~(PORT_RWC | (u32)PORT_RESET));

	for (guard = 0; guard < 50; guard++) {
		sleep_ms(2);
		sc = portsc(p);
		if (!(sc & PORT_RESET))
			break;
	}

	if (sc & PORT_OWNER) {
		strzcpy(E->port_note[p], "not high speed, released to a companion",
			sizeof(E->port_note[p]));
		return 0;
	}
	if (!(sc & PORT_PED)) {
		/* Not high speed, then. If there is a companion to take it,
		 * it is the companion's from here on. */
		portsc_write(p, (sc & ~PORT_RWC) | PORT_OWNER);
		sleep_ms(5);
		strzcpy(E->port_note[p], portsc(p) & PORT_OWNER ?
			"not high speed, released to a companion" :
			"connected, but the port would not enable",
			sizeof(E->port_note[p]));
		return 0;
	}

	d = dev_alloc();
	if (!d)
		return 0;
	memset(d, 0, sizeof(*d));
	d->e = E;
	d->port = p;
	d->speed = SPEED_HIGH;			/* enabled => high speed */
	d->hub_addr = 0;
	d->hub_port = 0;

	/* Address it first, because the only way to find out whether it
	 * is a hub is to ask it. */
	{
		u8 desc[8];
		int addr = E->next_addr;

		d->addr = 0;
		d->ep0_max = 64;
		if (control(0, d->speed, 64, 0, 0, 0x80, REQ_GET_DESCRIPTOR,
			    (DESC_DEVICE << 8), 0, desc, 8) < 0) {
			snprintf(E->port_note[p], sizeof(E->port_note[p]),
				 "enabled, but it would not describe itself");
			memset(d, 0, sizeof(*d));
			return 0;
		}
		d->ep0_max = desc[7] ? desc[7] : 64;

		if (control(0, d->speed, d->ep0_max, 0, 0, 0x00,
			    REQ_SET_ADDRESS, (u16)addr, 0, NULL, 0) < 0) {
			snprintf(E->port_note[p], sizeof(E->port_note[p]),
				 "described itself, but would not take an "
				 "address");
			memset(d, 0, sizeof(*d));
			return 0;
		}
		sleep_ms(4);
		d->addr = addr;
		E->next_addr++;
	}

	if (probe_is_hub(d)) {
		snprintf(E->port_note[p], sizeof(E->port_note[p]),
			 "high-speed hub at address %d", d->addr);
		kprintf("    high-speed hub on port %d\n", p);
		/* The hub keeps its address but is not a reporting device,
		 * so it is not counted in ndevices, and its place in devs[]
		 * is for the first thing that is found behind it. */
		{
			struct device h = *d;

			memset(d, 0, sizeof(*d));
			enumerate_hub(&h);
		}
		return 1;
	}

	{
		char where[24];
		int rc;

		snprintf(where, sizeof(where), "port %d", p);
		rc = configure(d, where);
		strzcpy(E->port_note[p], rc < 0 ? "found, but it would not "
			"work" : rc ? "nothing Orvix has a use for" : d->name,
			sizeof(E->port_note[p]));
		if (rc)
			memset(d, 0, sizeof(*d));
		return !rc;
	}
}

int ehci_enumerate(void)
{
	int i, p, found = 0;

	for (i = 0; i < ne; i++) {
		E = &es[i];
		for (p = 0; p < E->nports; p++)
			found += enumerate_root_port(p);
	}
	return found;
}

/* ------------------------------------------------------------------ *
 * Things coming and going while Orvix runs
 * ------------------------------------------------------------------ */

/* Whatever was on a root port, and behind the hub on it: or, with a hub
 * port, only that. */
static void unplugged(int port, int hub_addr, int hub_port)
{
	int i;

	for (i = 0; i < MAX_DEV; i++) {
		struct device *d = &devs[i];

		if (!d->used || d->e != E || d->port != port ||
		    (hub_addr && (d->hub_addr != hub_addr ||
				  d->hub_port != hub_port)))
			continue;
		if (d->stick) {
			usbdisk_detach(d);
			memset(d, 0, sizeof(*d));
		} else {
			/* Its queue stays in the list, doing nothing. That
			 * is a page or three, and not worth the risk of
			 * taking it from under the controller. */
			d->qh->next = PTR_TERMINATE;
			d->qh->token = 0;
			usbhid_forget(HID_BASE + i);
			memset(d, 0, sizeof(*d));
		}
		ndevices--;
	}
	if (hub_addr)
		return;
	E->port_note[port][0] = '\0';
	for (i = 0; i < nhubs; i++)
		if (hubs[i].d.e == E && hubs[i].d.port == port)
			hubs[i--] = hubs[--nhubs];
}

/* A root port says so itself. A hub has to be asked, and that is a port at
 * a time, so as not to hold anybody up. */
static void look_again(void)
{
	static int turn;
	int i, p;

	for (i = 0; i < ne; i++) {
		E = &es[i];
		for (p = 0; p < E->nports; p++) {
			if (!(portsc(p) & PORT_CSC))
				continue;
			unplugged(p, 0, 0);
			sleep_ms(100);		/* it may still be moving */
			enumerate_root_port(p);
		}
	}
	if (nhubs) {
		struct hub *h = &hubs[turn++ % nhubs];
		u8 st[4];

		p = h->next;
		h->next = p % h->ports + 1;
		if (ask(&h->d, 0xa3, REQ_GET_STATUS, 0, (u16)p, st, 4) < 0 ||
		    !(st[2] & 1))
			return;
		unplugged(h->d.port, h->d.addr, p);
		sleep_ms(100);
		hub_port(&h->d, p);
	}
}

/* ------------------------------------------------------------------ *
 * Bring-up
 * ------------------------------------------------------------------ */
static int bring_up(struct pci_dev *d)
{
	u32 bar, hcs, hcc;
	int guard, i;

	E->pdev = d;
	E->next_addr = 1;
	pci_enable(E->pdev);

	bar = E->pdev->bar[0];
	if (E->pdev->bar_is_io[0]) {
		say("EHCI BAR0 is an I/O port range, which is not valid");
		return 0;
	}
	if (!bar) {
		bar = pci_rebase_bar(E->pdev, 0, E->pdev->bar_size[0]
				     ? E->pdev->bar_size[0] : 0x1000);
		if (!bar) {
			say("the EHCI registers have no address and none "
			    "could be assigned");
			return 0;
		}
	}
	if (!paging_map_mmio(bar, E->pdev->bar_size[0] ? E->pdev->bar_size[0]
						    : 0x1000)) {
		say("could not map the EHCI registers");
		return 0;
	}

	E->cap = (u8 *)bar;
	hcc = rd32(E->cap, CAP_HCCPARAMS);

	/* Before anything else: ask the firmware to let go. Every write
	 * below is pointless until it has. */
	take_from_bios(hcc);

	E->op  = E->cap + *(volatile u8 *)(E->cap + CAP_CAPLENGTH);
	hcs = rd32(E->cap, CAP_HCSPARAMS);
	E->nports = (int)(hcs & 0xf);
	if (E->nports > MAX_PORTS)
		E->nports = MAX_PORTS;

	/* Stop it, then reset it. Resetting a running controller is
	 * undefined, and this one has been running since the firmware
	 * started it. */
	wr32(E->op, OP_USBCMD, rd32(E->op, OP_USBCMD) & ~CMD_RS);
	for (guard = 0; guard < 100; guard++) {
		if (rd32(E->op, OP_USBSTS) & STS_HALTED)
			break;
		sleep_ms(1);
	}

	wr32(E->op, OP_USBCMD, CMD_HCRESET);
	for (guard = 0; guard < 250; guard++) {
		if (!(rd32(E->op, OP_USBCMD) & CMD_HCRESET))
			break;
		sleep_ms(1);
	}
	if (rd32(E->op, OP_USBCMD) & CMD_HCRESET) {
		say("controller did not finish reset");
		return 0;
	}

	E->framelist = dma_alloc(1024 * 4);
	E->async     = dma_alloc(sizeof(struct qh));
	E->ctrl_qh   = dma_alloc(sizeof(struct qh));
	E->ctrl_td   = dma_alloc(sizeof(struct qtd) * 4);
	E->ctrl_buf  = dma_alloc(64 + EHCI_DATA);
	E->bulk_qh   = dma_alloc(sizeof(struct qh));
	E->bulk_td   = dma_alloc(sizeof(struct qtd) * 4);
	if (!E->framelist || !E->async || !E->ctrl_qh || !E->ctrl_td || !E->ctrl_buf ||
	    !E->bulk_qh || !E->bulk_td) {
		say("out of memory setting up the controller");
		return 0;
	}
	for (i = 0; i < 1024; i++)
		E->framelist[i] = PTR_TERMINATE;

	/* An idle async list still has to be a valid ring, or the
	 * controller walks off into whatever happens to be at zero. */
	memset(E->async, 0, sizeof(*E->async));
	E->async->link  = (u32)E->async | PTR_TYPE_QH;
	E->async->chars = QH_HEAD;
	E->async->next  = PTR_TERMINATE;
	E->async->alt   = PTR_TERMINATE;

	wr32(E->op, OP_CTRLDSSEG, 0);		/* everything is below 4 GiB */
	wr32(E->op, OP_PERIODICBASE, (u32)E->framelist);
	wr32(E->op, OP_ASYNCBASE, (u32)E->async);
	wr32(E->op, OP_USBINTR, 0);		/* polled, not interrupt-driven */
	wr32(E->op, OP_USBCMD, (8u << 16) | CMD_PSE | CMD_RS);
	wr32(E->op, OP_CONFIGFLAG, 1);		/* route ports to EHCI */
	sleep_ms(10);

	/* Power the root ports. A controller with no port power control
	 * has them on already and the bit reads back as set. */
	for (i = 0; i < E->nports; i++) {
		u32 sc = portsc(i);

		if (!(sc & PORT_POWER))
			portsc_write(i, (sc & ~PORT_RWC) | PORT_POWER);
	}
	sleep_ms(100);				/* power-on settling */

	return 1;
}

int ehci_init(void)
{
	int i;

	/* class 0x0c subclass 0x03 prog_if 0x20 == EHCI. */
	say("no EHCI controller on the PCI bus");
	for (i = 0; i < pci_count() && ne < MAX_EHC; i++) {
		struct pci_dev *d = pci_at(i);

		if (d->class != 0x0c || d->subclass != 0x03 ||
		    d->prog_if != 0x20)
			continue;
		E = &es[ne];
		memset(E, 0, sizeof(*E));
		if (bring_up(d))
			ne++;
	}
	E = es;
	if (ne)
		say("%d controller%s, %d port%s, USB 2.0", ne,
		    ne == 1 ? "" : "s", ehci_ports(),
		    ehci_ports() == 1 ? "" : "s");
	return ne > 0;
}

/* ------------------------------------------------------------------ *
 * The poll
 *
 * One pass over the configured interrupt endpoints. A finished qTD is a
 * report; a halted one is an error, and re-arming is the recovery --
 * which is also what gets a keyboard back after it has been unplugged
 * and plugged in again.
 * ------------------------------------------------------------------ */
void ehci_poll(void)
{
	static u32 looked;
	int i;

	if (!ne)
		return;
	if (timer_ms() - looked >= 400) {
		look_again();
		looked = timer_ms();
	}

	for (i = 0; i < MAX_DEV; i++) {
		struct device *d = &devs[i];
		int n;

		if (!d->used || !d->qh)
			continue;

		/* Harvest in order, and stop at the first one still
		 * running: the controller works through the ring in
		 * order, so anything past an active slot has not been
		 * filled in yet. The bound is the ring size -- a
		 * completion that re-arms its own slot must not let one
		 * device spin here forever. */
		for (n = 0; n < EHCI_QUEUE; n++) {
			struct qtd *t = &d->td[d->consume];
			u32 tok = t->token;
			int got;

			if (tok & TD_STS_ACTIVE)
				break;

			if (tok & (TD_STS_HALTED | TD_STS_ERRMASK)) {
				d->errors++;
				/* A halted queue stays halted until the
				 * overlay is cleared, so the whole ring is
				 * rebuilt rather than just this slot. */
				interrupt_arm(d);
				break;
			}

			/* Total Bytes counts down as the transfer
			 * proceeds, so what arrived is what was asked for
			 * less what is left. */
			got = d->ep_max - (int)((tok >> 16) & 0x7fff);
			if (got > 0) {
				d->reports++;
				d->proto = usbhid_report(HID_BASE + i, d->proto,
							 d->data + d->consume
							 * EHCI_SLOT, got);
			}

			interrupt_rearm(d, d->consume);
			d->consume = (d->consume + 1) % EHCI_QUEUE;
		}
	}
}

/* ------------------------------------------------------------------ *
 * Reporting
 * ------------------------------------------------------------------ */
int         ehci_present(void)      { return ne > 0; }
int         ehci_device_count(void) { return ndevices; }
const char *ehci_status(void)       { return last_error; }

int ehci_ports(void)
{
	int i, n = 0;

	for (i = 0; i < ne; i++)
		n += es[i].nports;
	return n;
}

const char *ehci_device_name(int i)
{
	return (i >= 0 && i < MAX_DEV && devs[i].used) ? devs[i].name : "";
}

u32 ehci_device_reports(int i)
{
	return (i >= 0 && i < MAX_DEV) ? devs[i].reports : 0;
}

/* Ports are counted on from one controller to the next. */
const char *ehci_port_report(int p)
{
	int i;

	for (i = 0; i < ne && p >= 0; p -= es[i++].nports)
		if (p < es[i].nports)
			return es[i].port_note[p][0] ? es[i].port_note[p]
						     : NULL;
	return NULL;
}

int ehci_keyboards(void)
{
	int i, n = 0;

	for (i = 0; i < MAX_DEV; i++)
		if (devs[i].used && devs[i].proto == 1)
			n++;
	return n;
}

int ehci_mice(void)
{
	int i, n = 0;

	for (i = 0; i < MAX_DEV; i++)
		if (devs[i].used && (devs[i].proto == 2 ||
				     devs[i].proto == HID_TABLET))
			n++;
	return n;
}

/* How many have something on them that should have been of use, and is
 * not. */
int ehci_ports_connected(void)
{
	int i, p, n = -unwanted;

	for (i = 0; i < ne; i++) {
		E = &es[i];
		for (p = 0; p < E->nports; p++)
			if ((portsc(p) & (PORT_CCS | PORT_OWNER)) == PORT_CCS)
				n++;
	}
	for (i = 0; i < nhubs; i++)
		n--;
	for (i = 0; i < MAX_DEV; i++)
		n -= devs[i].used && !devs[i].hub_addr;
	return n;
}

int ehci_controller_id(u16 *vendor, u16 *device)
{
	if (!ne)
		return 0;
	if (vendor) *vendor = es[0].pdev->vendor;
	if (device) *device = es[0].pdev->device;
	return 1;
}

/* The raw registers, for when the summary is not enough -- which is the
 * situation this driver was written in. */
void ehci_dump(void)
{
	int i, k;

	if (!ne)
		kprintf("    no EHCI controller is running\n");
	for (k = 0; k < ne; k++) {
		E = &es[k];
		kprintf("    %02x:%02x.%d  cmd=%08x sts=%08x cfg=%d  "
			"%d ports\n", E->pdev->bus, E->pdev->dev, E->pdev->fn,
			rd32(E->op, OP_USBCMD), rd32(E->op, OP_USBSTS),
			(int)rd32(E->op, OP_CONFIGFLAG), E->nports);
		kprintf("    hcs=%08x hcc=%08x  frindex=%u\n",
			rd32(E->cap, CAP_HCSPARAMS),
			rd32(E->cap, CAP_HCCPARAMS), rd32(E->op, OP_FRINDEX));
		for (i = 0; i < E->nports; i++)
			kprintf("      port %d: portsc=%08x%s%s%s%s\n", i,
				portsc(i),
				(portsc(i) & PORT_CCS)   ? " connected" : "",
				(portsc(i) & PORT_PED)   ? " enabled"   : "",
				(portsc(i) & PORT_OWNER) ? " companion" : "",
				(portsc(i) & PORT_POWER) ? " powered"   : "");
	}
	for (i = 0; i < MAX_DEV; i++)
		if (devs[i].used)
			kprintf("      %-40s %u reports, %u errors\n",
				devs[i].name, devs[i].reports, devs[i].errors);
}
