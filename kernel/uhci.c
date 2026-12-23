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
#define HID_BASE    16			/* after the other drivers' slots */
/* Reports kept waiting: see ehci.c for why one is not enough. On a machine
 * that has to be interpreted, such as UTM SE's, drawing can take a good
 * part of a second, and somebody may be typing all the while. Even, so
 * that a place in the ring always has the same toggle. */
#define QUEUE       64
#define SLOT        64
#define CTRL_TDS    40
#define CTRL_DATA   256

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
};

/* And two pages to a device. */
struct dev_mem {
	struct qh qh;
	struct td td[QUEUE];
	u8 data[QUEUE][SLOT];
};

struct device {
	struct hc *hc;
	int addr, low, ep0, proto, boot, iface;
	int ep, max, at, toggle;
	struct dev_mem *m;
	u32 reports, errors;
	char name[40];
};

static struct hc hc[MAX_HC];
static int nhc, nports, nbad;
static struct device devs[MAX_DEV];
static int ndev;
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
	m->ctrl.elem = L_END;
	if (i < n) {
		sleep_ms(2);		/* the controller may be in there */
		return -1;
	}
	if (len && in)
		memcpy(data, m->data, (size_t)got);
	return got;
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

void uhci_poll(void)
{
	int i, n;

	for (i = 0; i < ndev; i++) {
		struct device *d = &devs[i];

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
	struct device t, *d;
	u8 b[CTRL_DATA];
	int n;

	memset(&t, 0, sizeof(t));
	t.hc = h;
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
		nbad--;			/* fine, but nothing for Orvix */
		return;
	}
	if (ndev >= MAX_DEV || control(&t, 0x00, 9, b[5], 0, NULL, 0) < 0)
		return;
	t.m = palloc_contig(2);
	if (!t.m)
		return;
	memset(t.m, 0, 2 * PAGE_SIZE);
	/* Boot protocol where there is one, or else what the device says
	 * about its own reports. And only to speak when there is news. */
	if (t.boot)
		control(&t, 0x21, 0x0b, 0, (u16)t.iface, NULL, 0);
	control(&t, 0x21, 0x0a, 0, (u16)t.iface, NULL, 0);
	if (!t.boot) {
		n = control(&t, 0x81, 6, 0x22 << 8, (u16)t.iface, b,
			    CTRL_DATA < 38 * t.ep0 ? CTRL_DATA : 38 * t.ep0);
		if (n > 0)
			t.proto = usbhid_describe(HID_BASE + ndev, b, n);
	}

	d = &devs[ndev++];
	*d = t;
	snprintf(d->name, sizeof(d->name), "%s-speed %s", low ? "low" : "full",
		 d->proto == 1 ? "keyboard" : d->proto == 2 ? "mouse" :
		 d->proto == HID_TABLET ? "tablet" : "HID device");
	kprintf("    %s\n", d->name);
	arm(d);
	d->m->qh.link = (u32)h->first | L_QH;
	h->first = &d->m->qh;
	for (n = 0; n < 1024; n += 8)
		((volatile u32 *)h->frame)[n] = (u32)h->first | L_QH;
	nbad--;
}

static void root_port(struct hc *h, int p)
{
	u16 r = (u16)(h->io + R_PORT + p * 2);
	int i;

	if (!(inw(r) & PORT_CCS))
		return;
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
int         uhci_device_count(void) { return ndev; }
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
		n += devs[i].proto == a || devs[i].proto == b;
	return n;
}

int uhci_keyboards(void) { return count(1, 1); }
int uhci_mice(void)      { return count(2, HID_TABLET); }
