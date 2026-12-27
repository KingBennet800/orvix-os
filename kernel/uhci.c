/* Orvix OS - UHCI host controller driver (USB 1.1)
 *
 * What a keyboard or a mouse was plugged into until about 2008, and what
 * emulated PCs of that age still have: UTM puts its keyboard, mouse and
 * touch tablet on one of these and takes the PS/2 ports away.
 *
 * It is also the other half of an Intel EHCI controller. A slow device in
 * one of that controller's own ports is handed to a companion, and the
 * companion is this. So this driver starts after ehci.c has let go of
 * what it does not want.
 *
 * The controller reads a list of 1024 pointers, one a millisecond, and
 * follows each to a chain of queue heads. Here every chain ends at the
 * queue for control transfers, and every eighth one first goes past a
 * queue for each device that is asked for reports:
 *
 *   frame 0, 8, 16 ...   device n -> ... -> device 1 -> control
 *   all the others                                     control
 *
 * Nothing is interrupt driven, for the reason given in ehci.c.
 */
#include "include/orvix.h"

/* I/O registers */
#define R_CMD       0x00
#define R_STS       0x02
#define R_INTR      0x04
#define R_FRNUM     0x06
#define R_FLBASE    0x08
#define R_SOFMOD    0x0c
#define R_PORT      0x10

#define CMD_RUN     0x0001
#define CMD_HCRESET 0x0002
#define CMD_CF      0x0040		/* configured, for the firmware */
#define CMD_MAXP    0x0080

#define PORT_CCS    0x0001		/* something is connected */
#define PORT_CSC    0x0002		/* cleared by writing it  */
#define PORT_PE     0x0004		/* enabled                */
#define PORT_PEC    0x0008		/* cleared by writing it  */
#define PORT_ONE    0x0080		/* always reads as 1      */
#define PORT_LOW    0x0100
#define PORT_RESET  0x0200

/* PCI configuration: the firmware's keyboard emulation */
#define LEGSUP      0xc0
#define LEGSUP_OFF  0x8f00		/* no traps, no SMI */

/* links */
#define L_END       1u
#define L_QH        2u
#define L_DEPTH     4u			/* go on down this queue */

/* transfer status */
#define TD_ACTIVE   (1u << 23)
#define TD_STALLED  (1u << 22)
#define TD_BAD      (0x76u << 16)	/* everything but "not now" */
#define TD_LOW      (1u << 26)
#define TD_TRIES    (3u << 27)
#define TD_SHORT    (1u << 29)		/* stop if less comes */

#define PID_SETUP   0x2d
#define PID_IN      0x69
#define PID_OUT     0xe1

struct td {
	volatile u32 link, status;
	u32 token, buf;
	u32 pad[4];
};

struct qh {
	volatile u32 link, elem;
	u32 pad[2];
};

#define MAX_HC      6
#define MAX_DEV     8
#define HID_BASE    20			/* after the other drivers' slots */
/* Reports kept waiting: see ehci.c for why one is not enough. On a machine
 * that has to be interpreted, such as UTM SE's, drawing can take a good
 * part of a second, and somebody may be typing all the while. Even, so
 * that a place in the ring always has the same toggle. */
#define QUEUE       64
#define SLOT        64
#define CTRL_TDS    40
#define CTRL_DATA   256
#define BULK_TDS    250			/* and the queue, in two pages */

/* One page of these to a controller, and one for its frame list. */
struct hc_mem {
	struct qh ctrl;
	struct td td[CTRL_TDS];
	u8 setup[8];
	u8 data[CTRL_DATA];
};

struct hc {
	u16 io;
	int ports;
	u32 *frame;
	struct hc_mem *m;
	struct qh *first;		/* of the devices, or ctrl */
	int next_addr;
	int port;			/* the one being looked at */
	struct qh *bulk;		/* for sticks: made for the first */
	struct td *btd;
};

/* And two pages to a device. */
struct dev_mem {
	struct qh qh;
	struct td td[QUEUE];
	u8 data[QUEUE][SLOT];
};

struct device {
	int used, port;
	struct hc *hc;
	int addr, low, ep0, proto, boot, iface;
	int ep, max, at, toggle;
	struct dev_mem *m;
	u32 reports, errors;
	char name[40];
	int stick;			/* two bulk pipes instead */
	struct usb_bulk pipe;
	int bulk_toggle[2];		/* out, in */
};

static struct hc hc[MAX_HC];
static int nhc, nports, nbad;
static struct device devs[MAX_DEV];
static int ndev, nused;
static char status[64] = "no USB 1 controller";

/* ---- transfers ------------------------------------------------------ */
static void td_set(struct td *t, int low, int pid, int addr, int ep,
		   int toggle, void *buf, int len)
{
	t->token = ((u32)(len - 1) & 0x7ff) << 21 | (u32)toggle << 19 |
		   (u32)ep << 15 | (u32)addr << 8 | (u32)pid;
	t->buf = (u32)buf;
	t->status = TD_ACTIVE | TD_TRIES | (low ? TD_LOW : 0);
}

/* A queue is done with: take what is in it out. The controller says that a
 * transfer is over first, and only then moves the queue on. Whatever is put
 * in there in between, it writes over, and that would never be started. */
static void empty(struct hc *h, struct qh *q)
{
	u16 io = (u16)(h->io + R_FRNUM);
	u32 t0 = timer_ms();
	int turn;

	for (turn = 0; turn < 2; turn++) {
		u16 frame = inw(io);

		if (q->elem & L_END)
			return;			/* it has been there */
		if (turn)
			q->elem = L_END;
		while (inw(io) == frame && timer_ms() - t0 < 30)
			if (!turn && (q->elem & L_END))
				return;
	}
	q->elem = L_END;
}

/* How much came, or -1. `d` need not be in the table yet. */
static int control(struct device *d, u8 type, u8 req, u16 value, u16 index,
		   void *data, int len)
{
	struct hc_mem *m = d->hc->m;
	int in = type & 0x80, n = 0, at = 0, toggle = 1, i, got = 0;
	u32 t0;

	if (len > CTRL_DATA || len > (CTRL_TDS - 2) * d->ep0)
		return -1;
	m->setup[0] = type;
	m->setup[1] = req;
	m->setup[2] = (u8)value;
	m->setup[3] = (u8)(value >> 8);
	m->setup[4] = (u8)index;
	m->setup[5] = (u8)(index >> 8);
	m->setup[6] = (u8)len;
	m->setup[7] = (u8)(len >> 8);
	if (len && !in)
		memcpy(m->data, data, (size_t)len);

	td_set(&m->td[n++], d->low, PID_SETUP, d->addr, 0, 0, m->setup, 8);
	for (at = 0; at < len; at += d->ep0) {
		int k = len - at < d->ep0 ? len - at : d->ep0;

		td_set(&m->td[n++], d->low, in ? PID_IN : PID_OUT, d->addr, 0,
		       toggle, m->data + at, k);
		if (in)
			m->td[n - 1].status |= TD_SHORT;
		toggle ^= 1;
	}
	/* The other way round, to say that it was all understood. */
	td_set(&m->td[n++], d->low, in ? PID_OUT : PID_IN, d->addr, 0, 1,
	       NULL, 0);
	for (i = 0; i < n; i++)
		m->td[i].link = i + 1 < n ? (u32)&m->td[i + 1] | L_DEPTH
					  : L_END;
	m->ctrl.elem = (u32)&m->td[0];

	t0 = timer_ms();
	for (i = 0; i < n; ) {
		u32 s = m->td[i].status;

		if (!(s & TD_ACTIVE)) {
			if (s & TD_BAD)
				break;
			if (i && i < n - 1) {
				int k = (int)((s + 1) & 0x7ff);
				int want = (int)((m->td[i].token >> 21) + 1)
					   & 0x7ff;

				got += k;
				/* That was all it had: on to the end. */
				if (k < want) {
					i = n - 1;
					m->ctrl.elem = (u32)&m->td[i];
					continue;
				}
			}
			i++;
			continue;
		}
		if (timer_ms() - t0 > 600)
			break;
	}
	empty(d->hc, &m->ctrl);
	if (i < n)
		return -1;
	if (len && in)
		memcpy(data, m->data, (size_t)got);
	return got;
}

/* ---- sticks --------------------------------------------------------- */
static int stick_control(void *dev, u8 type, u8 req, u16 value, u16 index,
			 void *data, int len)
{
	return control(dev, type, req, value, index, data, len);
}

static void stick_unhalt(void *dev, int in)
{
	((struct device *)dev)->bulk_toggle[in] = 0;
}

/* Up to BULK_TDS packets. */
static int some(struct device *d, int in, u8 *buf, u32 len, u32 ms)
{
	struct hc *h = d->hc;
	int max = in ? d->pipe.in_max : d->pipe.out_max;
	int n = 0, i, got = 0, rc = 0;
	u32 at, t0 = timer_ms();

	for (at = 0; at < len; at += (u32)max, n++) {
		u32 k = len - at < (u32)max ? len - at : (u32)max;
		struct td *t = &h->btd[n];

		td_set(t, 0, in ? PID_IN : PID_OUT, d->addr,
		       in ? d->pipe.in : d->pipe.out,
		       (d->bulk_toggle[in] ^ n) & 1, buf + at, (int)k);
		if (in)
			t->status |= TD_SHORT;
		t->link = at + k < len ? (u32)(t + 1) | L_DEPTH : L_END;
	}
	h->bulk->elem = (u32)h->btd;
	for (i = 0; i < n; ) {
		u32 s = h->btd[i].status;
		int k = (int)((s + 1) & 0x7ff);

		if (s & TD_ACTIVE) {
			if (timer_ms() - t0 >= ms) {
				rc = -1;
				break;
			}
			continue;
		}
		if (s & TD_BAD) {
			/* It said no, or nothing was there to say so. */
			rc = (s & TD_BAD) == TD_STALLED ? USB_HALTED : -1;
			break;
		}
		got += k;
		i++;
		if (k < (int)((h->btd[i - 1].token >> 21) + 1) % 0x800)
			break;
	}
	empty(h, h->bulk);
	d->bulk_toggle[in] ^= i & 1;
	if (rc) {
		d->errors++;
		return rc;
	}
	return got;
}

static int stick_bulk(void *dev, int in, void *buf, u32 len, u32 ms)
{
	struct device *d = dev;
	u32 at, most = BULK_TDS * (u32)(in ? d->pipe.in_max : d->pipe.out_max);

	for (at = 0; at < len; ) {
		u32 k = len - at < most ? len - at : most;
		int got = some(d, in, (u8 *)buf + at, k, ms);

		if (got < 0)
			return got;
		at += (u32)got;
		if ((u32)got < k)
			break;
	}
	d->reports++;
	return (int)at;
}

static int stick_gone(void *dev)
{
	struct device *d = dev;

	return (inw((u16)(d->hc->io + R_PORT + d->port * 2)) &
		(PORT_CCS | PORT_CSC)) != PORT_CCS;
}

static const struct usb_host stick_host = {
	stick_control, stick_bulk, stick_unhalt, stick_gone
};

/* The queue is behind the one for control, so whatever of a frame is left
 * when everybody else has had their turn is for this. */
static int stick_queue(struct hc *h)
{
	if (h->bulk)
		return 1;
	h->btd = palloc_contig(2);
	if (!h->btd)
		return 0;
	memset(h->btd, 0, 2 * PAGE_SIZE);
	h->bulk = (struct qh *)&h->btd[BULK_TDS];
	h->bulk->link = L_END;
	h->bulk->elem = L_END;
	h->m->ctrl.link = (u32)h->bulk | L_QH;
	return 1;
}

/* ---- reports -------------------------------------------------------- */
static void ask(struct device *d, int i)
{
	td_set(&d->m->td[i], d->low, PID_IN, d->addr, d->ep,
	       (d->toggle ^ i) & 1, d->m->data[i], d->max);
}

/* A ring. The controller stops at one that is done and goes on when it
 * has been read and asked for again. */
static void arm(struct device *d)
{
	int i;

	d->m->qh.elem = L_END;
	for (i = 0; i < QUEUE; i++) {
		ask(d, i);
		d->m->td[i].link = (u32)&d->m->td[(i + 1) % QUEUE];
	}
	d->at = 0;
	d->m->qh.elem = (u32)&d->m->td[0];
}

static void look_again(void);

void uhci_poll(void)
{
	static u32 looked;
	int i, n;

	if (!nhc)
		return;
	if (timer_ms() - looked >= 400) {
		look_again();
		looked = timer_ms();
	}
	for (i = 0; i < ndev; i++) {
		struct device *d = &devs[i];

		if (!d->used || d->stick)
			continue;
		for (n = 0; n < QUEUE; n++) {
			u32 s = d->m->td[d->at].status;
			int got = (int)((s + 1) & 0x7ff);

			if (s & TD_ACTIVE)
				break;
			if (s & TD_BAD) {
				/* Unplugged, or upset. A stall has to be
				 * cleared, and the count starts again. */
				d->toggle = (int)(d->m->td[d->at].token >> 19
						  & 1);
				d->m->qh.elem = L_END;
				if (d->errors++ < 20) {
					if (s & TD_STALLED &&
					    control(d, 0x02, 1, 0,
						    (u16)(d->ep | 0x80), NULL,
						    0) >= 0)
						d->toggle = 0;
					arm(d);
				}
				break;
			}
			if (got > 0 && got <= SLOT) {
				d->reports++;
				d->errors = 0;
				d->proto = usbhid_report(HID_BASE + i,
							 d->proto,
							 d->m->data[d->at],
							 got);
			}
			ask(d, d->at);
			d->at = (d->at + 1) % QUEUE;
		}
	}
}

/* ---- finding out what there is -------------------------------------- */

/* The first interface that sends reports. */
static int parse_config(struct device *d, const u8 *c, int len)
{
	int i, hid = 0;

	for (i = 0; i + 2 <= len && c[i] >= 2 && i + c[i] <= len; i += c[i]) {
		if (c[i + 1] == 4 && c[i] >= 9) {
			hid = c[i + 5] == 3;
			d->iface = c[i + 2];
			d->boot = c[i + 6] == 1;
			d->proto = d->boot ? c[i + 7] : 0;
		} else if (c[i + 1] == 5 && c[i] >= 7 && hid &&
			   (c[i + 2] & 0x80) && (c[i + 3] & 3) == 3) {
			d->ep = c[i + 2] & 15;
			d->max = c[i + 4] | c[i + 5] << 8;
			if (d->max > SLOT)
				d->max = SLOT;
			return d->max > 0;
		}
	}
	return 0;
}

static void start(struct hc *h, int low, int depth);

static void hub(struct device *d, int depth)
{
	u8 b[8];
	int p, n, i;

	if (control(d, 0xa0, 6, 0x29 << 8, 0, b, 8) < 7)
		return;
	n = b[2] > 15 ? 15 : b[2];
	for (p = 1; p <= n; p++)
		control(d, 0x23, 3, 8, (u16)p, NULL, 0);	/* power */
	sleep_ms(b[5] * 2 + 20);
	for (p = 1; p <= n; p++) {
		if (control(d, 0xa3, 0, 0, (u16)p, b, 4) < 4 || !(b[0] & 1))
			continue;
		control(d, 0x23, 3, 4, (u16)p, NULL, 0);	/* reset */
		for (i = 0; i < 20; i++) {
			sleep_ms(10);
			if (control(d, 0xa3, 0, 0, (u16)p, b, 4) < 4 ||
			    (b[0] & 0x12) == 2)
				break;
		}
		control(d, 0x23, 1, 20, (u16)p, NULL, 0);	/* it has */
		control(d, 0x23, 1, 16, (u16)p, NULL, 0);
		sleep_ms(10);
		if (b[0] & 2)
			start(d->hc, b[1] & 2, depth + 1);
	}
}

/* Something has just been reset, so it answers to address 0. */
static void start(struct hc *h, int low, int depth)
{
	struct device t, *d = NULL;
	u8 b[CTRL_DATA];
	int n, i;

	memset(&t, 0, sizeof(t));
	t.hc = h;
	t.port = h->port;
	t.low = low;
	t.ep0 = 8;
	nbad++;				/* until it turns out otherwise */
	if (h->next_addr > 127 || control(&t, 0x80, 6, 1 << 8, 0, b, 8) < 8)
		return;
	if (b[7] == 8 || b[7] == 16 || b[7] == 32 || b[7] == 64)
		t.ep0 = b[7];
	if (control(&t, 0x00, 5, (u16)h->next_addr, 0, NULL, 0) < 0)
		return;
	sleep_ms(4);
	t.addr = h->next_addr++;
	if (control(&t, 0x80, 6, 1 << 8, 0, b, 18) < 18)
		return;
	n = b[4];
	if (control(&t, 0x80, 6, 2 << 8, 0, b, 9) < 9)
		return;
	if (n == 9) {
		if (control(&t, 0x00, 9, b[5], 0, NULL, 0) >= 0) {
			nbad--;
			if (depth < 4)
				hub(&t, depth);
		}
		return;
	}
	n = b[2] | b[3] << 8;
	n = control(&t, 0x80, 6, 2 << 8, 0, b, n > CTRL_DATA ? CTRL_DATA : n);
	if (n < 9)
		return;
	if (!parse_config(&t, b, n)) {
		t.stick = !low && usbdisk_find(b, n, &t.pipe);
		if (!t.stick) {
			nbad--;		/* fine, but nothing for Orvix */
			return;
		}
	}
	/* Something that was here before may have left its place, with a
	 * queue that the controller still goes by. */
	for (i = 0; i < ndev; i++)
		if (!devs[i].used && (!devs[i].m || devs[i].hc == h) &&
		    (!d || devs[i].m))
			d = &devs[i];
	if (!d && ndev < MAX_DEV)
		d = &devs[ndev];
	if (!d || control(&t, 0x00, 9, b[5], 0, NULL, 0) < 0)
		return;
	t.m = d->m;
	if (t.stick) {
		if (!stick_queue(h))
			return;
		snprintf(t.name, sizeof(t.name), "full-speed stick");
		kprintf("    %s\n", t.name);
		t.used = 1;
		*d = t;
		if (d == &devs[ndev])
			ndev++;
		nused++;
		nbad--;
		usbdisk_attach(&stick_host, d, &d->pipe);
		return;
	}
	if (!t.m)
		t.m = palloc_contig(2);
	if (!t.m)
		return;
	if (!d->m)
		memset(t.m, 0, 2 * PAGE_SIZE);
	usbhid_forget(HID_BASE + (int)(d - devs));
	/* Boot protocol where there is one, or else what the device says
	 * about its own reports. And only to speak when there is news. */
	if (t.boot)
		control(&t, 0x21, 0x0b, 0, (u16)t.iface, NULL, 0);
	control(&t, 0x21, 0x0a, 0, (u16)t.iface, NULL, 0);
	if (!t.boot) {
		n = control(&t, 0x81, 6, 0x22 << 8, (u16)t.iface, b,
			    CTRL_DATA < 38 * t.ep0 ? CTRL_DATA : 38 * t.ep0);
		if (n > 0)
			t.proto = usbhid_describe(HID_BASE + (int)(d - devs),
						  b, n);
	}

	i = d->m != NULL;
	t.used = 1;
	*d = t;
	if (d == &devs[ndev])
		ndev++;
	nused++;
	snprintf(d->name, sizeof(d->name), "%s-speed %s", low ? "low" : "full",
		 d->proto == 1 ? "keyboard" : d->proto == 2 ? "mouse" :
		 d->proto == HID_TABLET ? "tablet" : "HID device");
	kprintf("    %s\n", d->name);
	arm(d);
	nbad--;
	if (i)
		return;			/* it is in the list already */
	d->m->qh.link = (u32)h->first | L_QH;
	h->first = &d->m->qh;
	for (n = 0; n < 1024; n += 8)
		((volatile u32 *)h->frame)[n] = (u32)h->first | L_QH;
}

static void root_port(struct hc *h, int p)
{
	u16 r = (u16)(h->io + R_PORT + p * 2);
	int i;

	h->port = p;
	if (!(inw(r) & PORT_CCS)) {
		outw(r, PORT_CSC | PORT_PEC);	/* that has been seen */
		return;
	}
	outw(r, PORT_RESET);
	sleep_ms(50);
	outw(r, 0);
	sleep_ms(1);
	for (i = 0; i < 10; i++) {
		u16 s = inw(r);

		if (!(s & PORT_CCS))
			return;
		if (s & (PORT_CSC | PORT_PEC))
			outw(r, s & (PORT_PE | PORT_CSC | PORT_PEC));
		else if (s & PORT_PE)
			break;
		else
			outw(r, PORT_PE);
		sleep_ms(10);
	}
	if (inw(r) & PORT_PE)
		start(h, inw(r) & PORT_LOW, 0);
	else
		nbad++;
}

/* Whatever was on a port, or behind a hub on it, is gone. */
static void unplugged(struct hc *h, int p)
{
	int i;

	for (i = 0; i < ndev; i++) {
		struct device *d = &devs[i];

		if (!d->used || d->hc != h || d->port != p)
			continue;
		if (d->stick)
			usbdisk_detach(d);
		else
			d->m->qh.elem = L_END;
		usbhid_forget(HID_BASE + i);
		d->used = 0;
		d->name[0] = '\0';
		nused--;
	}
}

static void look_again(void)
{
	int i, p;

	for (i = 0; i < nhc; i++)
		for (p = 0; p < hc[i].ports; p++) {
			if (!(inw((u16)(hc[i].io + R_PORT + p * 2)) &
			      PORT_CSC))
				continue;
			unplugged(&hc[i], p);
			nbad = 0;	/* what was wrong may be gone too */
			sleep_ms(100);		/* it may still be moving */
			root_port(&hc[i], p);
		}
}

static int take(struct pci_dev *p)
{
	struct hc *h = &hc[nhc];
	int i;

	if (!p->bar_is_io[4] || !p->bar[4])
		return 0;
	h->io = (u16)(p->bar[4] & ~31u);
	pci_write16(p->bus, p->dev, p->fn, LEGSUP, LEGSUP_OFF);
	pci_enable(p);
	pci_write16(p->bus, p->dev, p->fn, 4,
		    pci_read16(p->bus, p->dev, p->fn, 4) | 1);

	outw((u16)(h->io + R_CMD), 0);
	outw((u16)(h->io + R_CMD), CMD_HCRESET);
	for (i = 0; i < 20 && (inw((u16)(h->io + R_CMD)) & CMD_HCRESET); i++)
		sleep_ms(1);
	if (inw((u16)(h->io + R_CMD)) & CMD_HCRESET)
		return 0;		/* nobody home */

	h->frame = palloc_contig(1);
	h->m = palloc_contig(1);
	if (!h->frame || !h->m)
		return 0;
	memset(h->m, 0, PAGE_SIZE);
	h->m->ctrl.link = L_END;
	h->m->ctrl.elem = L_END;
	h->first = &h->m->ctrl;
	h->next_addr = 1;
	for (i = 0; i < 1024; i++)
		h->frame[i] = (u32)&h->m->ctrl | L_QH;

	outw((u16)(h->io + R_INTR), 0);
	outw((u16)(h->io + R_FRNUM), 0);
	outl((u16)(h->io + R_FLBASE), (u32)h->frame);
	outb((u16)(h->io + R_SOFMOD), 64);
	outw((u16)(h->io + R_STS), 0x3f);
	outw((u16)(h->io + R_CMD), CMD_RUN | CMD_CF | CMD_MAXP);

	/* The bit that is always 1 is how to tell where the ports end. */
	for (h->ports = 0; h->ports < 8; h->ports++) {
		u16 s = inw((u16)(h->io + R_PORT + h->ports * 2));

		if (s == 0xffff || !(s & PORT_ONE))
			break;
	}
	return 1;
}

int uhci_init(void)
{
	int i, p;

	for (i = 0; i < pci_count() && nhc < MAX_HC; i++) {
		struct pci_dev *d = pci_at(i);

		if (d->class == 0x0c && d->subclass == 3 && !d->prog_if &&
		    take(d)) {
			nports += hc[nhc].ports;
			nhc++;
		}
	}
	if (!nhc)
		return 0;
	sleep_ms(100);			/* for whatever is there to notice */
	for (i = 0; i < nhc; i++)
		for (p = 0; p < hc[i].ports; p++)
			root_port(&hc[i], p);
	snprintf(status, sizeof(status), "%d controller%s, %d ports, USB 1.1",
		 nhc, nhc == 1 ? "" : "s", nports);
	return 1;
}

/* ---- what the rest of the system asks ------------------------------- */
int         uhci_present(void)      { return nhc > 0; }
int         uhci_device_count(void) { return nused; }
int         uhci_unusable(void)     { return nbad; }
const char *uhci_status(void)       { return status; }

const char *uhci_device_name(int i)
{
	return i >= 0 && i < ndev ? devs[i].name : "";
}

u32 uhci_device_reports(int i)
{
	return i >= 0 && i < ndev ? devs[i].reports : 0;
}

static int count(int a, int b)
{
	int i, n = 0;

	for (i = 0; i < ndev; i++)
		n += devs[i].used && !devs[i].stick &&
		     (devs[i].proto == a || devs[i].proto == b);
	return n;
}

int uhci_keyboards(void) { return count(1, 1); }
int uhci_mice(void)      { return count(2, HID_TABLET); }
