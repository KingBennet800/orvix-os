/* Orvix OS - xHCI host controller driver
 *
 * Every USB port on a machine built since about 2012 is behind an xHCI
 * controller, including the ones labelled USB 2.0. Firmware emulates a
 * PS/2 keyboard for one of them while its own services are running;
 * once an operating system calls ExitBootServices -- or once a BIOS
 * hands over -- that emulation is on borrowed time, and a USB mouse
 * usually never worked at all. So the controller has to be driven
 * directly.
 *
 * xHCI is a ring-based design rather than a register-poking one. The
 * driver and the controller pass each other 16-byte Transfer Request
 * Blocks through circular buffers:
 *
 *   command ring   driver -> controller: enable a slot, address a
 *                  device, configure an endpoint
 *   event ring     controller -> driver: completions for all of the
 *                  above, plus port-status changes
 *   transfer ring  one per endpoint, carrying the actual data
 *
 * Each ring has a cycle bit that flips every time the producer wraps,
 * which is how the consumer tells a fresh entry from a stale one
 * without either side maintaining a count.
 *
 * Interrupts are not used. The event ring is polled from the desktop's
 * idle loop, which costs one uncached read per frame and avoids having
 * to set up MSI, work out which IRQ line the firmware routed, or make
 * the input path re-entrant.
 */
#include <stdarg.h>
#include "include/orvix.h"

/* ------------------------------------------------------------------ *
 * Register layout
 * ------------------------------------------------------------------ */
/* Capability registers, at the start of BAR 0. */
#define CAP_CAPLENGTH   0x00
#define CAP_HCIVERSION  0x02
#define CAP_HCSPARAMS1  0x04
#define CAP_HCSPARAMS2  0x08
#define CAP_HCCPARAMS1  0x10
#define CAP_DBOFF       0x14
#define CAP_RTSOFF      0x18

/* Operational registers, at BAR 0 + CAPLENGTH. */
#define OP_USBCMD       0x00
#define OP_USBSTS       0x04
#define OP_PAGESIZE     0x08
#define OP_DNCTRL       0x14
#define OP_CRCR         0x18
#define OP_DCBAAP       0x30
#define OP_CONFIG       0x38
#define OP_PORTSC(p)    (0x400 + ((p) - 1) * 0x10)

#define CMD_RS          (1u << 0)
#define CMD_HCRST       (1u << 1)
#define CMD_INTE        (1u << 2)
#define CMD_HSEE        (1u << 3)

#define STS_HCH         (1u << 0)
#define STS_HSE         (1u << 2)
#define STS_EINT        (1u << 3)
#define STS_PCD         (1u << 4)
#define STS_CNR         (1u << 11)

#define PORTSC_CCS      (1u << 0)	/* current connect status      */
#define PORTSC_PED      (1u << 1)	/* port enabled                */
#define PORTSC_OCA      (1u << 3)
#define PORTSC_PR       (1u << 4)	/* port reset                  */
#define PORTSC_PP       (1u << 9)	/* port power                  */
#define PORTSC_CSC      (1u << 17)	/* connect status change       */
#define PORTSC_PEC      (1u << 18)
#define PORTSC_PRC      (1u << 21)	/* port reset change           */
/* Writing 1 to a change bit clears it; the rest must be preserved, and
 * PED is write-1-to-disable, so it is masked out of every read-modify. */
#define PORTSC_RW_MASK  0x0e00c3e0u
#define PORTSC_CHANGES  (PORTSC_CSC | PORTSC_PEC | PORTSC_PRC | \
			 (1u << 19) | (1u << 20) | (1u << 22))
#define PORTSC_SPEED(v) (((v) >> 10) & 0xf)

/* Runtime registers, interrupter 0, at BAR 0 + RTSOFF + 0x20. */
#define IR_IMAN         0x00
#define IR_IMOD         0x04
#define IR_ERSTSZ       0x08
#define IR_ERSTBA       0x10
#define IR_ERDP         0x18

/* TRB types we produce or consume. */
#define TRB_NORMAL          1
#define TRB_SETUP           2
#define TRB_DATA            3
#define TRB_STATUS          4
#define TRB_LINK            6
#define TRB_ENABLE_SLOT     9
#define TRB_DISABLE_SLOT    10
#define TRB_ADDRESS_DEVICE  11
#define TRB_CONFIG_ENDPOINT 12
#define TRB_EVAL_CONTEXT    13
#define TRB_RESET_ENDPOINT  14
#define TRB_NOOP_CMD        23
#define TRB_TRANSFER_EVENT  32
#define TRB_COMMAND_EVENT   33
#define TRB_PORT_EVENT      34

#define TRB_C           (1u << 0)	/* cycle bit                   */
#define TRB_ENT         (1u << 1)
#define TRB_ISP         (1u << 2)
#define TRB_CH          (1u << 4)	/* chain                       */
#define TRB_IOC         (1u << 5)	/* interrupt on completion     */
#define TRB_IDT         (1u << 6)	/* immediate data              */
#define TRB_TYPE(t)     ((u32)(t) << 10)
#define TRB_GET_TYPE(c) (((c) >> 10) & 0x3f)

#define CC_SUCCESS      1
#define CC_SHORT_PACKET 13

struct trb {
	u32 lo, hi, status, control;
} __attribute__((packed));

#define RING_TRBS   64			/* 1 KiB of ring, 63 usable    */
#define EVENT_TRBS  128

struct ring {
	struct trb *trb;
	u32 enqueue;
	u32 cycle;
};

/* ------------------------------------------------------------------ *
 * Driver state
 * ------------------------------------------------------------------ */
#define MAX_PORTS  32
#define MAX_DEVS   8
#define XHCI_EP_MAX 2			/* EP0 plus one interrupt IN   */

struct usb_dev {
	int  used;
	u8   slot;
	u8   port;
	u8   speed;
	u16  vendor, product;
	u8   iface_class, iface_sub, iface_proto;
	u8   ep_addr;			/* interrupt IN endpoint       */
	u16  ep_mps;
	u8   ep_interval;
	u8   ep_dci;			/* device context index        */
	u8  *in_ctx;			/* input context, page aligned */
	u8  *dev_ctx;
	struct ring ep0;
	struct ring ep_in;
	u8  *report;			/* page of report slots        */
	u32  consume;			/* next slot the controller
					 * will complete               */
	int  queued;			/* transfers outstanding       */
	u32  reports;			/* how many have come back     */
	u32  errors;
};

static volatile u8 *cap;		/* BAR 0                       */
static volatile u8 *op;
static volatile u8 *rt;
static volatile u32 *db;

static int   present;
static int   nports;
static int   nslots;
static int   ctx_size;			/* 32 or 64                    */
static u64  *dcbaa;
static struct ring cmd_ring;
static struct trb *event_ring;
static u32   event_index;
static u32   event_cycle;
static u64  *erst;

static struct pci_dev *xpdev;
static struct usb_dev devices[MAX_DEVS];
static int   ndevices;
static char  last_error[64];

/* ------------------------------------------------------------------ *
 * Register access
 *
 * Every one of these is a device register, so all accesses are
 * volatile and none may be folded, reordered or cached by the compiler.
 * The 64-bit registers are written low half first: the specification
 * permits two 32-bit writes and a 32-bit CPU has no other option.
 * ------------------------------------------------------------------ */
static u32 rd32(volatile u8 *base, u32 off)
{
	return *(volatile u32 *)(base + off);
}

static void wr32(volatile u8 *base, u32 off, u32 v)
{
	*(volatile u32 *)(base + off) = v;
}

static void wr64(volatile u8 *base, u32 off, u64 v)
{
	*(volatile u32 *)(base + off)     = (u32)v;
	*(volatile u32 *)(base + off + 4) = (u32)(v >> 32);
}

static u32 cap32(u32 off) { return rd32(cap, off); }

/* ------------------------------------------------------------------ *
 * Contexts
 *
 * The controller's structures come in two sizes, chosen by HCCPARAMS1,
 * and getting it wrong means writing the endpoint context on top of the
 * slot context. Everything is indexed through here so the size is
 * decided in exactly one place.
 * ------------------------------------------------------------------ */
static u32 *ctx_at(u8 *base, int index)
{
	return (u32 *)(base + index * ctx_size);
}

static void *alloc_pages_zeroed(u32 count)
{
	void *p = palloc_contig(count);

	if (p)
		memset(p, 0, count * PAGE_SIZE);
	return p;
}

/* ------------------------------------------------------------------ *
 * Rings
 * ------------------------------------------------------------------ */
static int ring_init(struct ring *r, u32 ntrb)
{
	r->trb = alloc_pages_zeroed(1);
	if (!r->trb)
		return 0;
	r->enqueue = 0;
	r->cycle = 1;

	/* The last entry links back to the start, so the ring really is a
	 * ring; the toggle bit tells the controller to flip its cycle
	 * when it follows the link. */
	r->trb[ntrb - 1].lo      = (u32)(u32)r->trb;
	r->trb[ntrb - 1].hi      = 0;
	r->trb[ntrb - 1].status  = 0;
	r->trb[ntrb - 1].control = TRB_TYPE(TRB_LINK) | (1u << 1) | r->cycle;
	return 1;
}

static struct trb *ring_push(struct ring *r, u32 lo, u32 hi, u32 status,
			     u32 control)
{
	struct trb *t = &r->trb[r->enqueue];

	t->lo     = lo;
	t->hi     = hi;
	t->status = status;
	/* The cycle bit goes in last: until it matches, the controller
	 * treats the entry as not yet produced. */
	t->control = control | r->cycle;

	r->enqueue++;
	if (r->enqueue == RING_TRBS - 1) {
		struct trb *link = &r->trb[RING_TRBS - 1];

		link->control = (link->control & ~TRB_C) | r->cycle;
		r->enqueue = 0;
		r->cycle ^= 1;
	}
	return t;
}

static void doorbell(u32 slot, u32 target)
{
	db[slot] = target;
	(void)db[slot];			/* post the write */
}

/* ------------------------------------------------------------------ *
 * Events
 *
 * One consumer for every kind of event. Command completions and
 * transfer completions are both waited for synchronously during
 * enumeration; once a device is running, transfer events are picked up
 * by the poll from the idle loop.
 * ------------------------------------------------------------------ */
static void event_advance(void)
{
	event_index++;
	if (event_index == EVENT_TRBS) {
		event_index = 0;
		event_cycle ^= 1;
	}
	wr64(rt, 0x20 + IR_ERDP,
	     (u64)(u32)&event_ring[event_index] | (1u << 3));
}

static int event_ready(void)
{
	struct trb *e = &event_ring[event_index];

	return (e->control & TRB_C) == event_cycle;
}

/* Wait for one event of a given type. Returns the completion code, or
 * -1 on timeout. The TRB is copied out because the slot is reused as
 * soon as the dequeue pointer moves past it. */
static int event_wait(int want_type, struct trb *out, u32 ms)
{
	u32 deadline = timer_ms() + ms;

	for (;;) {
		while (event_ready()) {
			struct trb e = event_ring[event_index];
			int type = (int)TRB_GET_TYPE(e.control);

			event_advance();

			if (type == want_type) {
				if (out)
					*out = e;
				return (int)((e.status >> 24) & 0xff);
			}
			/* Port-status events arrive unbidden; the port scan
			 * reads PORTSC directly, so they are simply drained. */
		}
		if ((s32)(timer_ms() - deadline) >= 0)
			return -1;
		__asm__ volatile("pause");
	}
}

static int command_run(u32 lo, u32 hi, u32 control, struct trb *out)
{
	ring_push(&cmd_ring, lo, hi, 0, control | TRB_IOC);
	doorbell(0, 0);
	return event_wait(TRB_COMMAND_EVENT, out, 1000);
}

/* ------------------------------------------------------------------ *
 * Control transfers on endpoint 0
 * ------------------------------------------------------------------ */
static int control_transfer(struct usb_dev *d, u8 type, u8 req, u16 value,
			    u16 index, void *buf, u16 len)
{
	u32 dir_in = (type & 0x80) != 0;
	u32 setup_lo, setup_hi;
	int cc;

	setup_lo = (u32)type | ((u32)req << 8) | ((u32)value << 16);
	setup_hi = (u32)index | ((u32)len << 16);

	/* Setup stage: the eight bytes of the request travel in the TRB
	 * itself rather than through a buffer. */
	ring_push(&d->ep0, setup_lo, setup_hi, 8,
		  TRB_TYPE(TRB_SETUP) | TRB_IDT |
		  (len ? (dir_in ? (3u << 16) : (2u << 16)) : 0));

	if (len)
		ring_push(&d->ep0, (u32)buf, 0, len,
			  TRB_TYPE(TRB_DATA) | (dir_in ? (1u << 16) : 0));

	/* Status stage runs the opposite way to the data stage. */
	ring_push(&d->ep0, 0, 0, 0,
		  TRB_TYPE(TRB_STATUS) | TRB_IOC |
		  ((!len || !dir_in) ? (1u << 16) : 0));

	doorbell(d->slot, 1);		/* EP0 is device context index 1 */

	cc = event_wait(TRB_TRANSFER_EVENT, NULL, 1000);
	if (cc == CC_SHORT_PACKET)
		cc = CC_SUCCESS;
	return cc;
}

/* ------------------------------------------------------------------ *
 * Bring-up
 * ------------------------------------------------------------------ */
static void say(const char *fmt, ...)
{
	__builtin_va_list ap;

	va_start(ap, fmt);
	vsnprintf(last_error, sizeof(last_error), fmt, ap);
	va_end(ap);
}

static int wait_bit(u32 off, u32 mask, u32 want, u32 ms)
{
	u32 deadline = timer_ms() + ms;

	for (;;) {
		if ((rd32(op, off) & mask) == want)
			return 1;
		if ((s32)(timer_ms() - deadline) >= 0)
			return 0;
	}
}

/* Some firmware leaves the controller owned by its own SMM driver, and
 * it has to be asked for it back before any register write sticks. */
static void take_ownership(void)
{
	u32 hcc = cap32(CAP_HCCPARAMS1);
	u32 off = (hcc >> 16) & 0xffff;

	while (off) {
		volatile u8 *x = cap + off * 4;
		u32 id = rd32(x, 0);

		if ((id & 0xff) == 1) {		/* USB legacy support */
			u32 deadline;

			wr32(x, 0, id | (1u << 24));	/* OS owned */
			deadline = timer_ms() + 500;
			while (rd32(x, 0) & (1u << 16)) {
				if ((s32)(timer_ms() - deadline) >= 0)
					break;
			}
			/* Stop it generating SMIs at us either way. */
			wr32(x, 4, 0);
			break;
		}
		off = (id >> 8) & 0xff;
		if (!off)
			break;
		x = x;
		off = ((rd32(x, 0) >> 8) & 0xff);
		break;
	}
}

static int alloc_scratchpads(void)
{
	u32 hcs2 = cap32(CAP_HCSPARAMS2);
	u32 n = (((hcs2 >> 21) & 0x1f) << 5) | ((hcs2 >> 27) & 0x1f);
	u64 *array;
	u32 i;

	if (!n)
		return 1;

	array = alloc_pages_zeroed(1);
	if (!array)
		return 0;
	for (i = 0; i < n && i < PAGE_SIZE / 8; i++) {
		void *pg = alloc_pages_zeroed(1);

		if (!pg)
			return 0;
		array[i] = (u64)(u32)pg;
	}
	dcbaa[0] = (u64)(u32)array;
	return 1;
}

int xhci_init(void)
{
	struct pci_dev *pd;
	u32 hcs1, hcc, caplen, usbcmd;
	u32 rebased = 0;

	present = 0;
	ndevices = 0;
	last_error[0] = '\0';

	pd = pci_find_class(0x0c, 0x03, 0x30, 0);	/* serial bus, USB, xHCI */
	xpdev = pd;
	if (!pd) {
		say("no xHCI controller on the PCI bus");
		return 0;
	}
	if (pd->bar_is_io[0]) {
		say("xHCI BAR0 is an I/O port range, which is not valid");
		return 0;
	}

	/* 64-bit firmware routinely puts this above 4 GiB -- OVMF uses
	 * 0xC000000000 -- where a 32-bit kernel cannot reach it. The
	 * firmware is gone by now, so move it somewhere addressable. */
	if (!pd->bar[0] ||
	    pci_read32(pd->bus, pd->dev, pd->fn, 0x14) != 0) {
		u32 size = pd->bar_size[0] ? pd->bar_size[0] : 0x10000;
		u32 moved = pci_rebase_bar(pd, 0, size);

		if (!moved) {
			say("xHCI sits above 4 GiB and there is no room "
			    "below it");
			return 0;
		}
		rebased = moved;
	}

	pci_enable(pd);
	if (!paging_map_mmio(pd->bar[0], pd->bar_size[0] ?
			     pd->bar_size[0] : 0x10000)) {
		say("could not map the xHCI registers");
		return 0;
	}

	cap = (volatile u8 *)pd->bar[0];
	caplen = cap32(CAP_CAPLENGTH) & 0xff;
	op = cap + caplen;
	rt = cap + (cap32(CAP_RTSOFF) & ~0x1fu);
	db = (volatile u32 *)(cap + (cap32(CAP_DBOFF) & ~0x3u));

	take_ownership();

	/* Stop it, then reset it: a controller left running by firmware
	 * has rings pointing at memory that is now the kernel heap. */
	usbcmd = rd32(op, OP_USBCMD);
	wr32(op, OP_USBCMD, usbcmd & ~CMD_RS);
	if (!wait_bit(OP_USBSTS, STS_HCH, STS_HCH, 500)) {
		say("the controller would not halt");
		return 0;
	}

	wr32(op, OP_USBCMD, CMD_HCRST);
	if (!wait_bit(OP_USBCMD, CMD_HCRST, 0, 1000) ||
	    !wait_bit(OP_USBSTS, STS_CNR, 0, 1000)) {
		say("the controller would not reset");
		return 0;
	}

	hcs1 = cap32(CAP_HCSPARAMS1);
	hcc  = cap32(CAP_HCCPARAMS1);
	nslots = hcs1 & 0xff;
	nports = (hcs1 >> 24) & 0xff;
	ctx_size = (hcc & (1u << 2)) ? 64 : 32;
	if (nports > MAX_PORTS)
		nports = MAX_PORTS;
	if (nslots > MAX_DEVS)
		nslots = MAX_DEVS;

	dcbaa = alloc_pages_zeroed(1);
	if (!dcbaa || !ring_init(&cmd_ring, RING_TRBS)) {
		say("out of memory setting up the controller");
		return 0;
	}
	if (!alloc_scratchpads()) {
		say("out of memory for scratchpad buffers");
		return 0;
	}

	event_ring = alloc_pages_zeroed(1);
	erst = alloc_pages_zeroed(1);
	if (!event_ring || !erst) {
		say("out of memory for the event ring");
		return 0;
	}
	event_index = 0;
	event_cycle = 1;
	erst[0] = (u64)(u32)event_ring;
	erst[1] = EVENT_TRBS;

	wr32(op, OP_CONFIG, (u32)nslots);
	wr64(op, OP_DCBAAP, (u64)(u32)dcbaa);
	wr64(op, OP_CRCR, (u64)(u32)cmd_ring.trb | 1);	/* RCS = 1 */

	wr32(rt, 0x20 + IR_ERSTSZ, 1);
	wr64(rt, 0x20 + IR_ERDP, (u64)(u32)event_ring);
	wr64(rt, 0x20 + IR_ERSTBA, (u64)(u32)erst);

	/* Run, with interrupts left masked: the event ring is polled. */
	wr32(op, OP_USBCMD, CMD_RS);
	if (!wait_bit(OP_USBSTS, STS_HCH, 0, 500)) {
		say("the controller would not start");
		return 0;
	}

	present = 1;
	if (rebased)
		say("%d ports, %d slots, %d-byte contexts (moved to 0x%x)",
		    nports, nslots, ctx_size, rebased);
	else
		say("%d ports, %d slots, %d-byte contexts",
		    nports, nslots, ctx_size);
	return 1;
}

int         xhci_present(void)  { return present; }
int         xhci_ports(void)    { return nports; }
const char *xhci_status(void)   { return last_error; }
int         xhci_device_count(void) { return ndevices; }

/* ================================================================== *
 * Enumeration
 *
 * One port at a time, and strictly sequentially: reset the port, ask
 * the controller for a slot, give the device an address, read its
 * descriptors, configure its interrupt endpoint. Every step can fail in
 * a way worth distinguishing, so each leaves a sentence behind in
 * port_note[] -- that string is the whole content of `usb`, and the
 * difference between "it would not reset" and "it would not configure"
 * is the difference between a dead port and a driver bug.
 * ================================================================== */
#define EP_TYPE_CONTROL  4
#define EP_TYPE_INT_IN   7

/* Device context index: endpoint 0 is 1, and endpoint N IN is 2N+1. */
#define DCI_IN(ep)  (((ep) & 0xf) * 2 + 1)

static char port_note[MAX_PORTS + 1][64];

static const char *speed_name(u8 s)
{
	switch (s) {
	case 1:  return "full";
	case 2:  return "low";
	case 3:  return "high";
	case 4:  return "super";
	default: return "unknown";
	}
}

static u16 default_ep0_mps(u8 speed)
{
	switch (speed) {
	case 2:  return 8;		/* low speed  */
	case 1:  return 8;		/* full speed: 8 until it says more */
	case 4:  return 512;		/* super speed */
	default: return 64;		/* high speed */
	}
}

static void note(int port, const char *s)
{
	if (port >= 0 && port <= MAX_PORTS)
		strzcpy(port_note[port], s, sizeof(port_note[port]));
}

/* ---- the input context, which is how every configuration change is
 * expressed: a copy of what the device context should become, plus a
 * bitmap saying which parts of it the controller should actually read. */
static void in_ctx_reset(struct usb_dev *d)
{
	/* The whole page, not the first three contexts.
	 *
	 * An input context runs from the control context at index 0 up to
	 * the highest endpoint being described, which for an interrupt IN
	 * endpoint on endpoint 1 is index 4 -- so clearing three left the
	 * endpoint context being built on top of whatever was there
	 * before. The page came from alloc_pages_zeroed(), so clearing
	 * all of it is both correct and the simplest thing to say. */
	memset(d->in_ctx, 0, PAGE_SIZE);
}

static void slot_ctx_init(struct usb_dev *d)
{
	u32 *slot = ctx_at(d->in_ctx, 1);

	/* Route string zero: a device on a root port is not behind any
	 * hub, so there is no route to describe. Context entries counts
	 * the endpoint contexts that follow, EP0 included. */
	slot[0] = ((u32)d->speed << 20) | (1u << 27);
	slot[1] = ((u32)d->port << 16);
	slot[2] = 0;
	slot[3] = 0;
}

static void ep0_ctx_init(struct usb_dev *d)
{
	u32 *ep = ctx_at(d->in_ctx, 2);

	ep[0] = 0;
	ep[1] = (3u << 1)			/* CErr: three retries */
	      | ((u32)EP_TYPE_CONTROL << 3)
	      | ((u32)d->ep_mps << 16);
	ep[2] = (u32)d->ep0.trb | d->ep0.cycle;	/* DCS in bit 0 */
	ep[3] = 0;
	ep[4] = 8;				/* average TRB length */
}

/* How often the controller should poll, in the units xHCI actually
 * wants: a log2 of 128-microsecond periods. The descriptor says it two
 * entirely different ways depending on the device's speed, and taking
 * bInterval at face value is how a keyboard ends up polled a thousand
 * times too often or not at all. */
static u32 ep_interval(u8 speed, u8 binterval)
{
	int v;

	if (speed == 3 || speed == 4) {
		/* High and super speed: bInterval is an exponent already,
		 * counting 125 us microframes. */
		v = (int)binterval - 1;
		if (v < 0)  v = 0;
		if (v > 15) v = 15;
		return (u32)v;
	}

	/* Full and low speed: bInterval is a plain count of 1 ms frames. */
	v = 3;					/* 8 * 128 us == 1 ms */
	while ((1 << (v - 3)) < (int)binterval && v < 10)
		v++;
	return (u32)v;
}

static void ep_in_ctx_init(struct usb_dev *d)
{
	u32 *ep = ctx_at(d->in_ctx, d->ep_dci + 1);
	u32 *slot = ctx_at(d->in_ctx, 1);

	/* Context entries has to cover the highest index in use, or the
	 * controller never looks at the endpoint we just described. */
	slot[0] = (slot[0] & ~(0x1fu << 27)) | ((u32)d->ep_dci << 27);

	ep[0] = ep_interval(d->speed, d->ep_interval) << 16;
	ep[1] = (3u << 1)
	      | ((u32)EP_TYPE_INT_IN << 3)
	      | ((u32)d->ep_mps << 16);
	ep[2] = (u32)d->ep_in.trb | d->ep_in.cycle;
	ep[3] = 0;
	ep[4] = (u32)d->ep_mps | ((u32)d->ep_mps << 16);
}

/* ---- descriptors ---- */
static int find_hid_endpoint(struct usb_dev *d, const u8 *cfg, int len,
			     int *iface_out)
{
	int i = 0, in_hid = 0, iface = -1;

	d->iface_class = d->iface_sub = d->iface_proto = 0;
	d->ep_addr = 0;

	while (i + 2 <= len) {
		int dl = cfg[i];
		int dt = cfg[i + 1];

		if (dl < 2 || i + dl > len)
			break;

		if (dt == 4 && dl >= 9) {		/* interface */
			in_hid = (cfg[i + 5] == 0x03);
			if (in_hid) {
				iface = cfg[i + 2];
				d->iface_class = cfg[i + 5];
				d->iface_sub   = cfg[i + 6];
				d->iface_proto = cfg[i + 7];
			}
		} else if (dt == 5 && dl >= 7 && in_hid) {	/* endpoint */
			u8 addr = cfg[i + 2];
			u8 attr = cfg[i + 3];

			if ((addr & 0x80) && (attr & 3) == 3) {
				d->ep_addr = addr;
				d->ep_mps = (u16)(cfg[i + 4] |
						  (cfg[i + 5] << 8));
				d->ep_interval = cfg[i + 6];
				d->ep_dci = (u8)DCI_IN(addr);
				*iface_out = iface;
				return 1;
			}
		}
		i += dl;
	}
	*iface_out = iface;
	return 0;
}

/* ---- the interrupt endpoint, once it is running ----
 *
 * Several transfers are queued at once, each into its own slot of one
 * page. A keyboard that is held down produces a report every poll
 * interval, and one transfer at a time would mean a report could only
 * arrive after the driver had noticed the previous one -- so a key
 * pressed between two passes of the idle loop would be lost.
 */
#define SLOT_BYTES  64
#define SLOT_COUNT  (PAGE_SIZE / SLOT_BYTES)
#define QUEUE_DEPTH 8

static void ep_queue_one(struct usb_dev *d, u32 slot)
{
	u8 *buf = d->report + slot * SLOT_BYTES;
	u16 len = d->ep_mps > SLOT_BYTES ? SLOT_BYTES : d->ep_mps;

	memset(buf, 0, SLOT_BYTES);
	ring_push(&d->ep_in, (u32)buf, 0, len,
		  TRB_TYPE(TRB_NORMAL) | TRB_IOC | TRB_ISP);
	d->queued++;
}

static void ep_refill(struct usb_dev *d)
{
	while (d->queued < QUEUE_DEPTH) {
		u32 slot = (d->consume + (u32)d->queued) % SLOT_COUNT;

		ep_queue_one(d, slot);
	}
	doorbell(d->slot, d->ep_dci);
}

/* ---- one port ---- */
static int enumerate_port(int port)
{
	struct usb_dev *d = NULL;
	struct trb ev;
	u32 sc = rd32(op, OP_PORTSC(port));
	u8  desc[18], cfg[192];
	int i, cc, iface = -1, total;

	port_note[port][0] = '\0';
	if (!(sc & PORTSC_CCS))
		return 0;

	/* Reset the port. USB 3 ports come up enabled on their own; USB 2
	 * ports need the reset, and the reset is also what establishes
	 * the speed. */
	if (!(sc & PORTSC_PED)) {
		wr32(op, OP_PORTSC(port),
		     (sc & PORTSC_RW_MASK) | PORTSC_PR);
		for (i = 0; i < 100; i++) {
			sleep_ms(2);
			sc = rd32(op, OP_PORTSC(port));
			if (sc & PORTSC_PRC)
				break;
		}
		/* Acknowledge the change bits; leaving them set makes the
		 * next port event indistinguishable from this one. */
		wr32(op, OP_PORTSC(port),
		     (sc & PORTSC_RW_MASK) | (sc & PORTSC_CHANGES));
		sleep_ms(20);
		sc = rd32(op, OP_PORTSC(port));
	}

	if (!(sc & PORTSC_PED)) {
		note(port, "connected, but the port would not reset");
		return 0;
	}

	for (i = 0; i < MAX_DEVS; i++)
		if (!devices[i].used) {
			d = &devices[i];
			break;
		}
	if (!d) {
		note(port, "connected, but there is no device slot left");
		return 0;
	}
	memset(d, 0, sizeof(*d));
	d->port  = (u8)port;
	d->speed = (u8)PORTSC_SPEED(sc);

	cc = command_run(0, 0, TRB_TYPE(TRB_ENABLE_SLOT), &ev);
	if (cc != CC_SUCCESS) {
		note(port, "reset, but the controller would not give it a slot");
		return 0;
	}
	d->slot = (u8)((ev.control >> 24) & 0xff);
	if (!d->slot || d->slot >= MAX_DEVS + 1) {
		note(port, "reset, but the controller would not give it a slot");
		return 0;
	}

	/* Three contexts in the input context, plus the device context
	 * the controller owns. One page each is wasteful and simple; the
	 * alternative is a sub-allocator for the sake of a few KiB. */
	d->in_ctx  = alloc_pages_zeroed(1);
	d->dev_ctx = alloc_pages_zeroed(1);
	d->report  = alloc_pages_zeroed(1);
	if (!d->in_ctx || !d->dev_ctx || !d->report ||
	    !ring_init(&d->ep0, RING_TRBS) ||
	    !ring_init(&d->ep_in, RING_TRBS)) {
		note(port, "out of memory setting the device up");
		return 0;
	}
	dcbaa[d->slot] = (u64)(u32)d->dev_ctx;

	d->ep_mps = default_ep0_mps(d->speed);
	in_ctx_reset(d);
	slot_ctx_init(d);
	ep0_ctx_init(d);
	*(u32 *)ctx_at(d->in_ctx, 0) = 0;		/* drop nothing */
	((u32 *)ctx_at(d->in_ctx, 0))[1] = 0x3;		/* add slot + EP0 */

	cc = command_run((u32)d->in_ctx, 0,
			 TRB_TYPE(TRB_ADDRESS_DEVICE) |
			 ((u32)d->slot << 24), NULL);
	if (cc != CC_SUCCESS) {
		note(port, "slotted, but it would not take an address");
		goto fail;
	}

	/* Eight bytes first: byte 7 is the real maximum packet size for
	 * endpoint 0, and a low- or full-speed device given 64 when it
	 * wanted 8 answers nothing at all. */
	cc = control_transfer(d, 0x80, 6, (1u << 8), 0, desc, 8);
	if (cc != CC_SUCCESS) {
		note(port, "addressed, but it would not describe itself");
		goto fail;
	}
	{
		u16 mps = (d->speed == 4) ? (u16)(1u << desc[7]) : desc[7];

		if (mps && mps != d->ep_mps) {
			/* Tell the controller the real size before asking
			 * for anything longer than eight bytes. */
			d->ep_mps = mps;
			in_ctx_reset(d);
			ep0_ctx_init(d);
			((u32 *)ctx_at(d->in_ctx, 0))[1] = 0x1 | 0x2;
			command_run((u32)d->in_ctx, 0,
				    TRB_TYPE(TRB_EVAL_CONTEXT) |
				    ((u32)d->slot << 24), NULL);
		}
	}

	cc = control_transfer(d, 0x80, 6, (1u << 8), 0, desc, 18);
	if (cc != CC_SUCCESS) {
		note(port, "addressed, but it would not describe itself");
		goto fail;
	}
	d->vendor  = (u16)(desc[8]  | (desc[9]  << 8));
	d->product = (u16)(desc[10] | (desc[11] << 8));

	cc = control_transfer(d, 0x80, 6, (2u << 8), 0, cfg, 9);
	if (cc != CC_SUCCESS) {
		note(port, "addressed, but it would not describe itself");
		goto fail;
	}
	total = cfg[2] | (cfg[3] << 8);
	if (total > (int)sizeof(cfg))
		total = (int)sizeof(cfg);
	cc = control_transfer(d, 0x80, 6, (2u << 8), 0, cfg, (u16)total);
	if (cc != CC_SUCCESS) {
		note(port, "addressed, but it would not describe itself");
		goto fail;
	}

	if (!find_hid_endpoint(d, cfg, total, &iface)) {
		note(port, "a HID device with no interrupt IN endpoint");
		goto fail;
	}

	/* SET_CONFIGURATION, then the endpoint, then boot protocol. */
	cc = control_transfer(d, 0x00, 9, cfg[5], 0, NULL, 0);
	if (cc != CC_SUCCESS) {
		note(port, "described itself, but would not configure");
		goto fail;
	}


	in_ctx_reset(d);
	slot_ctx_init(d);
	ep_in_ctx_init(d);

	/* Add the slot context and the new endpoint, and NOT endpoint 0.
	 *
	 * A1 is the one bit a Configure Endpoint command may never set:
	 * endpoint 0 belongs to Address Device, and offering it here is a
	 * parameter error. The controller's answer is a plain failure
	 * with no detail, which reads as "the device would not
	 * configure" -- so a device that was answering perfectly well
	 * looked broken. */
	((u32 *)ctx_at(d->in_ctx, 0))[1] = 0x1 | (1u << d->ep_dci);

	cc = command_run((u32)d->in_ctx, 0,
			 TRB_TYPE(TRB_CONFIG_ENDPOINT) |
			 ((u32)d->slot << 24), NULL);
	if (cc != CC_SUCCESS) {
		snprintf(port_note[port], sizeof(port_note[port]),
			 "described itself, but the controller refused the "
			 "endpoint (cc %d)", cc);
		goto fail;
	}

	/* Boot protocol rather than report protocol: the report layout is
	 * then fixed by the specification and there is no report
	 * descriptor to parse. Non-fatal -- a device that refuses still
	 * sends reports, they are just in its own layout. */
	if (iface >= 0 && d->iface_sub == 1)
		control_transfer(d, 0x21, 0x0b, 0, (u16)iface, NULL, 0);
	else if (iface >= 0) {
		/* No boot protocol: it says itself what it sends. */
		u8 rd[128];

		memset(rd, 0, sizeof(rd));
		if (control_transfer(d, 0x81, 6, 0x22 << 8, (u16)iface, rd,
				     sizeof(rd)) == CC_SUCCESS) {
			int what = usbhid_describe((int)(d - devices), rd,
						   sizeof(rd));

			if (what)
				d->iface_proto = (u8)what;
		}
	}

	d->used = 1;
	d->consume = 0;
	d->queued = 0;
	ep_refill(d);
	ndevices++;

	snprintf(port_note[port], sizeof(port_note[port]),
		 "%s-speed %s, %04x:%04x", speed_name(d->speed),
		 d->iface_proto == 1 ? "keyboard"
		 : d->iface_proto == 2 ? "mouse"
		 : d->iface_proto == HID_TABLET ? "tablet" : "HID device",
		 d->vendor, d->product);
	kprintf("    %s on port %d\n", port_note[port], port);
	return 1;

fail:
	dcbaa[d->slot] = 0;
	command_run(0, 0, TRB_TYPE(TRB_DISABLE_SLOT) |
		    ((u32)d->slot << 24), NULL);
	memset(d, 0, sizeof(*d));
	return 0;
}

int xhci_enumerate(void)
{
	int p, found = 0;

	if (!present)
		return 0;
	for (p = 1; p <= nports; p++)
		found += enumerate_port(p);
	return found;
}

/* ================================================================== *
 * The poll
 *
 * Drain the event ring. Transfer events carry the slot they belong to,
 * so one pass handles every device; each completion is one report,
 * which goes straight to the shared HID translator.
 * ================================================================== */
static struct usb_dev *dev_by_slot(u8 slot)
{
	int i;

	for (i = 0; i < MAX_DEVS; i++)
		if (devices[i].used && devices[i].slot == slot)
			return &devices[i];
	return NULL;
}

void xhci_poll(void)
{
	if (!present)
		return;

	while (event_ready()) {
		struct trb e = event_ring[event_index];
		int type = (int)TRB_GET_TYPE(e.control);
		int cc   = (int)((e.status >> 24) & 0xff);

		event_advance();

		if (type != TRB_TRANSFER_EVENT)
			continue;		/* port changes are polled */

		{
			u8 slot = (u8)((e.control >> 24) & 0xff);
			struct usb_dev *d = dev_by_slot(slot);
			u8 *buf;
			int len;

			if (!d)
				continue;
			if (d->queued > 0)
				d->queued--;

			if (cc != CC_SUCCESS && cc != CC_SHORT_PACKET) {
				d->errors++;
				/* Advance regardless: the slot this
				 * transfer owned is finished with either
				 * way, and not advancing would hand the
				 * same buffer out twice. */
				d->consume = (d->consume + 1) % SLOT_COUNT;
				ep_refill(d);
				continue;
			}

			/* A Transfer Event points at the TRB that
			 * completed, not at the data. Reading the report
			 * straight out of e.lo hands the HID translator
			 * sixteen bytes of ring pointers, which decode as
			 * keys nobody pressed -- so follow the pointer to
			 * the TRB and take the buffer address out of it.
			 *
			 * The pointer is checked against the ring before
			 * it is followed: a controller is hardware and
			 * this is a pointer it supplied. */
			{
				u32 lo = e.lo;
				u32 base = (u32)d->ep_in.trb;

				if (lo >= base && lo < base + PAGE_SIZE &&
				    !(lo & 0xf))
					buf = (u8 *)((struct trb *)lo)->lo;
				else
					buf = d->report +
					      d->consume * SLOT_BYTES;
			}
			len = (int)d->ep_mps - (int)(e.status & 0xffffff);
			if (len > SLOT_BYTES)
				len = SLOT_BYTES;

			if (len > 0) {
				d->reports++;
				d->iface_proto = (u8)usbhid_report(
					(int)(d - devices), d->iface_proto,
					buf, len);
			}
			d->consume = (d->consume + 1) % SLOT_COUNT;
			ep_refill(d);
		}
	}
}

/* ================================================================== *
 * Reporting
 * ================================================================== */
const char *xhci_device_name(int i)
{
	static char buf[64];

	if (i < 0 || i >= MAX_DEVS || !devices[i].used)
		return "";
	snprintf(buf, sizeof(buf), "%s-speed %s on port %d, %04x:%04x",
		 speed_name(devices[i].speed),
		 devices[i].iface_proto == 1 ? "keyboard"
		 : devices[i].iface_proto == 2 ? "mouse"
		 : devices[i].iface_proto == HID_TABLET ? "tablet"
							: "HID device",
		 devices[i].port, devices[i].vendor, devices[i].product);
	return buf;
}

u32 xhci_device_reports(int i)
{
	return (i >= 0 && i < MAX_DEVS) ? devices[i].reports : 0;
}

u32 xhci_device_errors(int i)
{
	return (i >= 0 && i < MAX_DEVS) ? devices[i].errors : 0;
}

int xhci_keyboards(void)
{
	int i, n = 0;

	for (i = 0; i < MAX_DEVS; i++)
		if (devices[i].used && devices[i].iface_proto == 1)
			n++;
	return n;
}

int xhci_mice(void)
{
	int i, n = 0;

	for (i = 0; i < MAX_DEVS; i++)
		if (devices[i].used && (devices[i].iface_proto == 2 ||
					devices[i].iface_proto == HID_TABLET))
			n++;
	return n;
}

const char *xhci_port_report(int port)
{
	if (port < 1 || port > MAX_PORTS)
		return NULL;
	return port_note[port][0] ? port_note[port] : NULL;
}

/* How many ports have something plugged into them, whether or not the
 * driver managed to do anything with it. This is the number that says
 * "there is hardware here and it is not working" rather than "this
 * machine has nothing attached". */
int xhci_ports_connected(void)
{
	int p, n = 0;

	if (!present)
		return 0;
	for (p = 1; p <= nports; p++)
		if (rd32(op, OP_PORTSC(p)) & PORTSC_CCS)
			n++;
	return n;
}

/* On Intel chipsets the USB 2.0 ports can be wired to either this
 * controller or a companion EHCI, and which one gets them is a pair of
 * config registers the firmware sets. It matters because it decides
 * which of Orvix's two USB drivers will ever see the keyboard: a
 * machine whose ports are left on the EHCI looks, from here, exactly
 * like a machine with nothing plugged in.
 *
 * Returns how many USB 2.0 ports are routed to xHCI, or -1 when the
 * question does not apply (anything that is not an Intel controller;
 * on other chipsets the routing is fixed in hardware). */
static int xhci_port_routing(void)
{
	u32 mask;
	int n = 0, i;

	if (!xpdev || xpdev->vendor != 0x8086)
		return -1;

	/* XUSB2PR at 0xD0: one bit per USB 2.0 port, set means xHCI. */
	mask = pci_read32(xpdev->bus, xpdev->dev, xpdev->fn, 0xd0);
	if (mask == 0xffffffff)			/* no such register */
		return -1;
	for (i = 0; i < 16; i++)
		if (mask & (1u << i))
			n++;
	return n;
}

int xhci_controller_id(u16 *vendor, u16 *device, int *routed)
{
	if (!xpdev)
		return 0;
	if (vendor) *vendor = xpdev->vendor;
	if (device) *device = xpdev->device;
	/* Whether the firmware's USB 2.0 ports were routed to this
	 * controller rather than left on a companion EHCI: on Intel
	 * chipsets that is a register, and it decides which of Orvix's
	 * two drivers will see the keyboard. */
	if (routed)
		*routed = xhci_port_routing();
	return 1;
}
