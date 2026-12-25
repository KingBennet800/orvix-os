/* Orvix OS - Ethernet, ARP, IPv4, ICMP, UDP, DHCP, DNS and TCP
 *
 * Enough of each to be a client: get an address, look up a name, open a
 * connection and move data over it. Nothing listens, so nothing outside
 * can start a conversation, and nothing outside gets an answer to one.
 *
 * Every packet that arrives was written by somebody else. Lengths in it
 * are checked against how much really came before they are believed, and
 * anything that does not add up is dropped without an answer.
 */
#include "net.h"

static u16 get16(const u8 *p) { return (u16)((p[0] << 8) | p[1]); }
static u32 get32(const u8 *p)
{
	return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}
static void put16(u8 *p, u32 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static void put32(u8 *p, u32 v) { put16(p, v >> 16); put16(p + 2, v); }

static int present, up;
static u32 my_ip, my_mask, my_gw, my_dns[2];
static u32 n_rx, n_tx, b_rx, b_tx, n_refused;

static int past(u32 when) { return (s32)(timer_ms() - when) >= 0; }

void ip_text(u32 ip, char *buf, int n)
{
	snprintf(buf, (size_t)n, "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255,
		 (ip >> 8) & 255, ip & 255);
}

int ip_parse(const char *s, u32 *ip)
{
	u32 v = 0;
	int i, part, digits;

	for (i = 0; i < 4; i++) {
		for (part = digits = 0; *s >= '0' && *s <= '9'; s++) {
			part = part * 10 + (*s - '0');
			if (++digits > 3 || part > 255)
				return 0;
		}
		if (!digits)
			return 0;
		v = (v << 8) | (u32)part;
		if (i < 3 && *s++ != '.')
			return 0;
	}
	if (*s)
		return 0;
	*ip = v;
	return 1;
}

/* Not an address that a machine can have. */
static int ip_silly(u32 ip)
{
	return !(ip >> 24) || ip >> 24 == 127 || ip >= 0xe0000000u;
}

/* Whether that is on this side of the router: the network Orvix is on, or
 * any other that is not reachable from the internet. */
int ip_near(u32 ip)
{
#ifdef LIMITED
	/* The network of the demo is one that its page makes up, and every
	 * site is at the same address on it. There is nothing near. */
	return ip_silly(ip);
#endif
	return ip_silly(ip) || ip >> 24 == 10 || ip >> 20 == 0xac1 ||
	       ip >> 16 == 0xc0a8 || ip >> 16 == 0xa9fe ||
	       ip >> 22 == (100u << 2 | 1) || ip >> 17 == 0xc612 >> 1 ||
	       (my_ip && my_mask && !((ip ^ my_ip) & my_mask));
}

/* ------------------------------------------------------------------ *
 * Ethernet and ARP
 * ------------------------------------------------------------------ */
#define ETH_IP  0x0800
#define ETH_ARP 0x0806

static const u8 everyone[6] = { 255, 255, 255, 255, 255, 255 };

/* Everything is built in here, headers first at fixed places. */
static u8 pkt[1600];
#define IP_AT  14
#define L4_AT  34

static void eth_send(u8 *frame, const u8 *to, u16 type, u32 n)
{
	memcpy(frame, to, 6);
	memcpy(frame + 6, nic_mac(), 6);
	put16(frame + 12, type);
	if (nic_send(frame, n)) {
		n_tx++;
		b_tx += n;
	}
}

/* Who has which address. A packet for somebody not known yet waits in
 * the entry until the answer comes. */
#define NARP 8
static struct arp {
	u32 ip;
	u8  mac[6];
	u8  known, tries, asked;
	u32 at;				/* asked or learnt */
	u32 held_len;
	u8  held[1514];
} arps[NARP];

static void arp_send(int op, const u8 *to_mac, u32 to_ip)
{
	u8 f[42];
	u8 *a = f + 14;

	put16(a, 1);
	put16(a + 2, ETH_IP);
	a[4] = 6;
	a[5] = 4;
	put16(a + 6, (u32)op);
	memcpy(a + 8, nic_mac(), 6);
	put32(a + 14, my_ip);
	memset(a + 18, 0, 6);
	if (op == 2)
		memcpy(a + 18, to_mac, 6);
	put32(a + 24, to_ip);
	eth_send(f, op == 2 ? to_mac : everyone, ETH_ARP, 42);
}

static struct arp *arp_find(u32 ip)
{
	int i;

	for (i = 0; i < NARP; i++)
		if (arps[i].ip == ip)
			return &arps[i];
	return NULL;
}

static void arp_in(const u8 *a, u32 n)
{
	struct arp *e;
	u32 from, to;

	if (n < 28 || get16(a) != 1 || get16(a + 2) != ETH_IP || a[4] != 6 ||
	    a[5] != 4)
		return;
	from = get32(a + 14);
	to = get32(a + 24);

	/* Only answers to questions that were asked, and the first of them:
	 * taking anybody's word unasked is how one machine on a network
	 * impersonates another. */
	e = from && get16(a + 6) == 2 ? arp_find(from) : NULL;
	/* Somebody known stays who they are for as long as they answer, so
	 * being quicker than the router at a later question gets nobody
	 * anywhere. If it was replaced, arp_route() forgets the old one. */
	if (e && e->known && memcmp(e->mac, a + 8, 6))
		e = NULL;
	if (e && e->asked && to == my_ip && !(a[8] & 1)) {
		memcpy(e->mac, a + 8, 6);
		e->known = 1;
		e->asked = 0;
		e->tries = 0;
		e->at = timer_ms();
		if (e->held_len) {
			eth_send(e->held, e->mac, ETH_IP, e->held_len);
			e->held_len = 0;
		}
	}
	if (get16(a + 6) == 1 && my_ip && to == my_ip)
		arp_send(2, a + 8, from);
}

/* Send the frame in `pkt` to whoever carries traffic for `ip`. */
static void arp_route(u32 ip, u32 n)
{
	struct arp *e, *old = &arps[0];
	int i;

	if (ip == 0xffffffffu) {
		eth_send(pkt, everyone, ETH_IP, n);
		return;
	}
	if ((ip ^ my_ip) & my_mask)
		ip = my_gw;
	if (!ip)
		return;
	e = arp_find(ip);
	if (!e) {
		for (i = 0; i < NARP; i++) {
			if (!arps[i].ip) {
				old = &arps[i];
				break;
			}
			if ((s32)(arps[i].at - old->at) < 0)
				old = &arps[i];
		}
		e = old;
		memset(e, 0, sizeof(*e));
		e->ip = ip;
	}
	/* Check on it now and then, while still using it. After five questions
	 * a second apart with no answer it is gone, and whoever has the
	 * address now is asked for afresh. */
	if (e->known && past(e->at + 60000)) {
		if (e->tries >= 5) {
			e->known = e->tries = 0;
		} else {
			e->tries++;
			e->at = timer_ms() - 59000;
			e->asked = 1;
			arp_send(1, NULL, ip);
		}
	}
	if (e->known) {
		eth_send(pkt, e->mac, ETH_IP, n);
		return;
	}
	memcpy(e->held, pkt, n);
	e->held_len = n;
	if (!e->tries || past(e->at + 1000)) {
		e->tries = 1;
		e->asked = 1;
		e->at = timer_ms();
		arp_send(1, NULL, ip);
	}
}

static void arp_timer(void)
{
	int i;

	for (i = 0; i < NARP; i++) {
		struct arp *e = &arps[i];

		if (!e->ip || e->known || !e->tries || !past(e->at + 1000))
			continue;
		if (++e->tries > 5) {
			memset(e, 0, sizeof(*e));
			continue;
		}
		e->at = timer_ms();
		arp_send(1, NULL, e->ip);
	}
}

/* ------------------------------------------------------------------ *
 * IPv4
 * ------------------------------------------------------------------ */
static u32 sum_add(u32 sum, const u8 *p, u32 n)
{
	for (; n > 1; p += 2, n -= 2)
		sum += get16(p);
	if (n)
		sum += (u32)p[0] << 8;
	return sum;
}

static u16 sum_end(u32 sum)
{
	while (sum >> 16)
		sum = (sum & 0xffff) + (sum >> 16);
	return (u16)~sum;
}

/* Checksum of a UDP or TCP packet, which covers the addresses too. */
static u16 l4_sum(u32 a, u32 b, u8 proto, const u8 *p, u32 n)
{
	u8 h[12];

	put32(h, a);
	put32(h + 4, b);
	h[8] = 0;
	h[9] = proto;
	put16(h + 10, n);
	return sum_end(sum_add(sum_add(0, h, 12), p, n));
}

/* The payload is already at pkt + L4_AT. */
static void ip_send(u32 to, u8 proto, u32 n)
{
	static u16 id;
	u8 *h = pkt + IP_AT;

	h[0] = 0x45;
	h[1] = 0;
	put16(h + 2, 20 + n);
	put16(h + 4, id++);
	put16(h + 6, 0x4000);		/* do not fragment */
	h[8] = 64;
	h[9] = proto;
	put16(h + 10, 0);
	put32(h + 12, my_ip);
	put32(h + 16, to);
	put16(h + 10, sum_end(sum_add(0, h, 20)));
	arp_route(to, L4_AT + n);
}

static void udp_send(u32 to, u16 from_port, u16 port, u32 n)
{
	u8 *u = pkt + L4_AT;
	u16 s;

	put16(u, from_port);
	put16(u + 2, port);
	put16(u + 4, 8 + n);
	put16(u + 6, 0);
	s = l4_sum(my_ip, to, 17, u, 8 + n);
	put16(u + 6, s ? s : 0xffff);
	ip_send(to, 17, 8 + n);
}

/* ------------------------------------------------------------------ *
 * ICMP: sending pings. Nobody who sends one here hears anything back:
 * Orvix has nothing to offer the network, and does not say that it is on it.
 * ------------------------------------------------------------------ */
#define PING_ID 0x4f52

static struct { u16 seq; u32 to, sent, ms; u8 ttl, got; } ping;

int ping_send(u32 ip, u16 seq)
{
	u8 *p = pkt + L4_AT;
	int i;

	if (!up)
		return 0;
	p[0] = 8;
	p[1] = 0;
	put16(p + 2, 0);
	put16(p + 4, PING_ID);
	put16(p + 6, seq);
	for (i = 8; i < 64; i++)
		p[i] = (u8)i;
	put16(p + 2, sum_end(sum_add(0, p, 64)));
	ping.seq = seq;
	ping.to = ip;
	ping.sent = timer_ms();
	ping.got = 0;
	ip_send(ip, 1, 64);
	return 1;
}

int ping_reply(u16 *seq, u32 *ms, u8 *ttl)
{
	if (!ping.got)
		return 0;
	*seq = ping.seq;
	*ms = ping.ms;
	*ttl = ping.ttl;
	return 1;
}

static void icmp_in(u32 from, const u8 *p, u32 n, u8 ttl)
{
	if (n < 8 || sum_end(sum_add(0, p, n)))
		return;
	if (p[0] == 8)
		n_refused++;
	else if (p[0] == 0 && from == ping.to && get16(p + 4) == PING_ID &&
		 get16(p + 6) == ping.seq && !ping.got) {
		ping.ms = timer_ms() - ping.sent;
		ping.ttl = ttl;
		ping.got = 1;
	}
}

/* ------------------------------------------------------------------ *
 * DHCP
 * ------------------------------------------------------------------ */
enum { DH_IDLE, DH_DISCOVER, DH_REQUEST, DH_BOUND, DH_RENEW };

static struct {
	int state, tries;
	u32 xid, at, offered, server, lease, bound_at;
} dh;

static void dhcp_send(void)
{
	u8 *b = pkt + L4_AT + 8, *o;
	int renew = dh.state == DH_RENEW;

	memset(b, 0, 300);
	b[0] = 1;
	b[1] = 1;
	b[2] = 6;
	put32(b + 4, dh.xid);
	put16(b + 10, renew ? 0 : 0x8000);	/* answer to everyone */
	if (renew)
		put32(b + 12, my_ip);
	memcpy(b + 28, nic_mac(), 6);
	put32(b + 236, 0x63825363);
	o = b + 240;
	*o++ = 53; *o++ = 1;
	*o++ = dh.state == DH_DISCOVER ? 1 : 3;
	if (dh.state == DH_REQUEST) {
		*o++ = 50; *o++ = 4; put32(o, dh.offered); o += 4;
		*o++ = 54; *o++ = 4; put32(o, dh.server);  o += 4;
	}
	*o++ = 55; *o++ = 3; *o++ = 1; *o++ = 3; *o++ = 6;
	*o++ = 12; *o++ = 5; memcpy(o, "orvix", 5); o += 5;
	*o = 255;
	udp_send(0xffffffffu, 68, 67, 300);
	dh.at = timer_ms() + (1000u << (dh.tries < 4 ? dh.tries : 4)) +
		(rng_u32() & 255);
	dh.tries++;
}

static void dhcp_start(void)
{
	up = 0;
	my_ip = my_mask = my_gw = my_dns[0] = my_dns[1] = 0;
	memset(arps, 0, sizeof(arps));
	dh.state = DH_DISCOVER;
	dh.tries = 0;
	dh.xid = rng_u32();
	dhcp_send();
}

static void dhcp_in(const u8 *b, u32 n)
{
	u32 i = 240, mask = 0, gw = 0, dns[2] = { 0, 0 }, lease = 0, server = 0;
	int type = 0;

	if (n < 241 || b[0] != 2 || get32(b + 4) != dh.xid ||
	    get32(b + 236) != 0x63825363 || memcmp(b + 28, nic_mac(), 6))
		return;
	while (i < n && b[i] != 255) {
		const u8 *v = b + i + 2;
		u32 len;

		if (!b[i]) {
			i++;
			continue;
		}
		if (i + 2 > n || i + 2 + (len = b[i + 1]) > n)
			return;
		if (b[i] == 53 && len == 1) type = v[0];
		if (b[i] == 1 && len == 4)  mask = get32(v);
		if (b[i] == 3 && len >= 4)  gw = get32(v);
		if (b[i] == 6 && len >= 4)  dns[0] = get32(v);
		if (b[i] == 6 && len >= 8)  dns[1] = get32(v + 4);
		if (b[i] == 51 && len == 4) lease = get32(v);
		if (b[i] == 54 && len == 4) server = get32(v);
		i += 2 + len;
	}
	if ((type == 2 || type == 5) && ip_silly(get32(b + 16)))
		return;
	if (type == 2 && dh.state == DH_DISCOVER) {
		dh.offered = get32(b + 16);
		dh.server = server;
		dh.state = DH_REQUEST;
		dh.tries = 0;
		dhcp_send();
	} else if (type == 5 && (dh.state == DH_REQUEST ||
				 dh.state == DH_RENEW)) {
		my_ip = get32(b + 16);
		my_mask = mask ? mask : 0xffffff00u;
		my_gw = gw;
		my_dns[0] = dns[0] ? dns[0] : gw;
		my_dns[1] = dns[1] ? dns[1] : my_dns[0];
		/* Timers here are 32-bit milliseconds. A week is plenty. */
		dh.lease = lease && lease < 604800 ? lease : 604800;
		if (dh.lease < 60)
			dh.lease = 60;
		dh.bound_at = timer_ms();
		dh.state = DH_BOUND;
		up = 1;
	} else if (type == 6 && dh.state != DH_DISCOVER) {
		dhcp_start();
	}
}

static void dhcp_timer(void)
{
	switch (dh.state) {
	case DH_DISCOVER:
	case DH_REQUEST:
		if (!past(dh.at))
			return;
		if (dh.state == DH_REQUEST && dh.tries > 3)
			dhcp_start();
		else
			dhcp_send();
		break;
	case DH_BOUND:
		if (!past(dh.bound_at + dh.lease * 500))
			return;
		dh.state = DH_RENEW;
		dh.tries = 0;
		dh.xid = rng_u32();
		dhcp_send();
		break;
	case DH_RENEW:
		if (past(dh.bound_at + dh.lease * 1000))
			dhcp_start();
		else if (past(dh.at))
			dhcp_send();
		break;
	}
}

/* ------------------------------------------------------------------ *
 * DNS
 * ------------------------------------------------------------------ */
enum { DN_FREE, DN_ASKING, DN_GOOD, DN_BAD };
#define NDNS 16

static struct dns {
	char name[128];
	u32  ip, at, until;
	u16  id, port;
	u8   state, tries;
} names[NDNS];

static int dns_ask(struct dns *d)
{
	u8 *q = pkt + L4_AT + 8, *o = q + 12;
	const char *s = d->name;

	memset(q, 0, 12);
	put16(q, d->id);
	put16(q + 2, 0x0100);		/* please do the whole lookup */
	put16(q + 4, 1);
	while (*s) {
		u8 *len = o++;

		while (*s && *s != '.')
			*o++ = (u8)*s++;
		if (o - len - 1 < 1 || o - len - 1 > 63)
			return 0;
		*len = (u8)(o - len - 1);
		if (*s == '.')
			s++;
	}
	*o++ = 0;
	put16(o, 1);
	put16(o + 2, 1);
	o += 4;
	udp_send(my_dns[d->tries & 1], d->port, 53, (u32)(o - q));
	d->tries++;
	d->at = timer_ms();
	return 1;
}

int dns_lookup(const char *host, u32 *ip)
{
	struct dns *d = NULL, *old = &names[0];
	int i;

	if (ip_parse(host, ip))
		return 1;
	if (!up)
		return 0;
	if (!host[0] || strlen(host) >= sizeof(names[0].name))
		return -1;
	for (i = 0; i < NDNS; i++) {
		struct dns *e = &names[i];

		if ((e->state == DN_GOOD || e->state == DN_BAD) &&
		    past(e->until))
			e->state = DN_FREE;
		if (e->state != DN_FREE && !strcasecmp(e->name, host))
			d = e;
		if (old->state != DN_FREE &&
		    (e->state == DN_FREE || (s32)(e->at - old->at) < 0))
			old = e;
	}
	if (!d) {
		d = old;
		memset(d, 0, sizeof(*d));
		strcpy(d->name, host);
		/* Somebody guessing at an answer has to guess both. */
		d->id = (u16)rng_u32();
		d->port = (u16)(49152 + (rng_u32() & 16383));
		d->state = DN_ASKING;
		if (!dns_ask(d)) {
			d->state = DN_FREE;
			return -1;
		}
	}
	if (d->state == DN_GOOD) {
		*ip = d->ip;
		return 1;
	}
	return d->state == DN_BAD ? -1 : 0;
}

/* Step over a name, which may end in a pointer to the rest of itself. */
static u32 dns_skip(const u8 *p, u32 n, u32 i)
{
	while (i < n) {
		if (!p[i])
			return i + 1;
		if (p[i] >= 0xc0)
			return i + 2;
		i += p[i] + 1u;
	}
	return n + 1;
}

static int dns_same(const u8 *p, u32 n, u32 i, const char *s)
{
	while (i < n && p[i]) {
		u32 len = p[i++];
		char a, b;

		if (len > 63 || i + len > n)
			return 0;
		while (len--) {
			a = (char)p[i++];
			b = *s++;
			if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
			if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
			if (a != b)
				return 0;
		}
		if (*s == '.')
			s++;
		else if (*s)
			return 0;
	}
	return !*s;
}

static void dns_in(u32 from, u16 port, const u8 *p, u32 n)
{
	struct dns *d = NULL;
	u32 i, k, answers;

	if (n < 12 || (from != my_dns[0] && from != my_dns[1]))
		return;
	for (i = 0; i < NDNS; i++)
		if (names[i].state == DN_ASKING && names[i].port == port &&
		    names[i].id == get16(p))
			d = &names[i];
	if (!d || !(p[2] & 0x80) || get16(p + 4) != 1 ||
	    !dns_same(p, n, 12, d->name))
		return;
	if ((p[3] & 15) == 2 && d->tries < 4)
		return;			/* "server failure": ask again */
	d->state = DN_BAD;
	d->until = timer_ms() + 5000;
	if (p[3] & 15)
		return;
	i = dns_skip(p, n, 12) + 4;
	answers = get16(p + 6);
	for (k = 0; k < answers && i < n; k++) {
		u32 ttl, len;

		i = dns_skip(p, n, i);
		if (i + 10 > n)
			return;
		ttl = get32(p + i + 4);
		len = get16(p + i + 8);
		if (i + 10 + len > n)
			return;
		if (get16(p + i) == 1 && get16(p + i + 2) == 1 && len == 4) {
			d->ip = get32(p + i + 10);
			d->state = DN_GOOD;
			if (ttl > 3600) ttl = 3600;
			if (ttl < 30)   ttl = 30;
			d->until = timer_ms() + ttl * 1000;
			return;
		}
		i += 10 + len;
	}
}

static void dns_timer(void)
{
	int i;

	for (i = 0; i < NDNS; i++) {
		struct dns *d = &names[i];

		if (d->state != DN_ASKING || !past(d->at + 1500))
			continue;
		if (d->tries >= 5) {
			d->state = DN_BAD;
			d->until = timer_ms() + 3000;
		} else {
			dns_ask(d);
		}
	}
}

/* ------------------------------------------------------------------ *
 * TCP
 *
 * What arrives goes into a ring the application empties. One gap in it
 * is allowed for: when a packet is lost, the ones after it are kept and
 * only the lost one has to come again.
 * ------------------------------------------------------------------ */
#define NTCP    8
#define RX_CAP  65536u
#define TX_CAP  16384u
#define MSS     1460u

#define F_FIN 1
#define F_SYN 2
#define F_RST 4
#define F_PSH 8
#define F_ACK 16

enum { T_FREE, T_SYN, T_OPEN, T_CLOSING, T_DEAD };

static struct tcb {
	int state;
	u32 ip;
	u16 port, lport;
	u32 una, nxt, wnd, mss;		/* sending */
	u32 top;			/* the furthest nxt has ever been */
	u32 rcv;			/* the next byte wanted */
	u32 told;			/* the window they last heard of */
	u32 told_at;			/* rcv when it was said */
	u8  *rx, *tx;
	u32 rx_at, rx_n;		/* ring: first byte, how many */
	u32 gap_from, gap_to;		/* bytes kept beyond the gap */
	u32 tx_n;			/* from una on */
	u32 timer, rto;
	int tries;
	int fin_sent, fin_seen, ack_due;
	u32 heard;			/* when, last */
	int nudges;
	const char *error;
} tcbs[NTCP];

static u32 tcp_window(const struct tcb *t)
{
	u32 w = RX_CAP - t->rx_n;

	return w > 65535 ? 65535 : w;
}

/* `off` is how far past una the data starts. */
static void tcp_out(struct tcb *t, u8 flags, u32 seq, u32 off, u32 n)
{
	u8 *h = pkt + L4_AT;
	u32 hl = 20;

	put16(h, t->lport);
	put16(h + 2, t->port);
	put32(h + 4, seq);
	put32(h + 8, (flags & F_ACK) ? t->rcv : 0);
	if (flags & F_SYN) {
		h[20] = 2;
		h[21] = 4;
		put16(h + 22, MSS);
		hl = 24;
	}
	h[12] = (u8)(hl << 2);
	h[13] = flags;
	/* While a packet is missing the window stays as it was. Senders only
	 * take an ACK for "one went missing" if nothing else in it is new. */
	if (!t->rx)
		t->told = 0;
	else if (t->gap_to == t->gap_from || t->rcv != t->told_at)
		t->told = tcp_window(t);
	t->told_at = t->rcv;
	put16(h + 14, t->told);
	put16(h + 16, 0);
	put16(h + 18, 0);
	if (n)
		memcpy(h + hl, t->tx + off, n);
	put16(h + 16, l4_sum(my_ip, t->ip, 6, h, hl + n));
	ip_send(t->ip, 6, hl + n);
	if (flags & F_ACK)
		t->ack_due = 0;
}

static void tcp_drop(struct tcb *t, const char *why)
{
	if (t->state == T_CLOSING) {		/* nobody left to tell */
		kfree(t->tx);
		memset(t, 0, sizeof(*t));
		return;
	}
	t->state = T_DEAD;
	t->error = why;
}

/* Send whatever the other end has room for. */
static void tcp_push(struct tcb *t)
{
	u32 sent = t->nxt - t->una;

	if (t->state != T_OPEN && t->state != T_CLOSING)
		return;
	if (t->fin_sent)
		return;
	while (sent < t->tx_n && sent < t->wnd) {
		u32 n = t->tx_n - sent;

		if (n > t->mss)
			n = t->mss;
		if (n > t->wnd - sent)
			n = t->wnd - sent;
		if (t->nxt == t->una) {
			t->timer = timer_ms() + t->rto;
			t->tries = 0;
		}
		tcp_out(t, F_ACK | F_PSH, t->nxt, sent, n);
		t->nxt += n;
		sent += n;
		if ((s32)(t->nxt - t->top) > 0)
			t->top = t->nxt;
	}
	if (t->state == T_CLOSING && sent == t->tx_n) {
		tcp_out(t, F_ACK | F_FIN, t->nxt, 0, 0);
		t->nxt++;
		t->top = t->nxt;
		t->fin_sent = 1;
		t->timer = timer_ms() + t->rto;
		t->tries = 0;
	}
}

int tcp_open(u32 ip, u16 port)
{
	struct tcb *t = NULL;
	int i, h = -1;

	if (!up)
		return -1;
	for (i = 0; i < NTCP; i++)
		if (tcbs[i].state == T_FREE)
			h = i;
	if (h < 0)		/* one that is only saying goodbye will do */
		for (i = 0; i < NTCP; i++)
			if (tcbs[i].state == T_CLOSING) {
				tcp_drop(&tcbs[i], NULL);
				h = i;
				break;
			}
	if (h < 0)
		return -1;
	t = &tcbs[h];
	memset(t, 0, sizeof(*t));
	t->rx = kmalloc(RX_CAP);
	t->tx = kmalloc(TX_CAP);
	if (!t->rx || !t->tx) {
		kfree(t->rx);
		kfree(t->tx);
		return -1;
	}
again:
	t->lport = (u16)(49152 + (rng_u32() & 16383));
	for (i = 0; i < NTCP; i++)
		if (i != h && tcbs[i].state != T_FREE &&
		    tcbs[i].lport == t->lport)
			goto again;
	t->ip = ip;
	t->port = port;
	t->mss = 536;
	t->una = rng_u32();
	t->nxt = t->top = t->una + 1;
	t->rto = 1000;
	t->timer = timer_ms() + t->rto;
	t->state = T_SYN;
	tcp_out(t, F_SYN, t->una, 0, 0);
	return h;
}

int tcp_state(int h)
{
	switch (tcbs[h].state) {
	case T_SYN:  return TCP_CONNECTING;
	case T_OPEN: return TCP_OPEN;
	case T_DEAD: return TCP_FAILED;
	default:     return TCP_FREE;
	}
}

const char *tcp_error(int h) { return tcbs[h].error; }
int tcp_unsent(int h) { return (int)tcbs[h].tx_n; }

int tcp_eof(int h)
{
	const struct tcb *t = &tcbs[h];

	return !t->rx_n && (t->fin_seen || t->state == T_DEAD);
}

int tcp_send(int h, const void *p, u32 n)
{
	struct tcb *t = &tcbs[h];

	if (t->state != T_OPEN)
		return 0;
	if (n > TX_CAP - t->tx_n)
		n = TX_CAP - t->tx_n;
	memcpy(t->tx + t->tx_n, p, n);
	t->tx_n += n;
	tcp_push(t);
	return (int)n;
}

int tcp_recv(int h, void *out, u32 n)
{
	struct tcb *t = &tcbs[h];
	u32 first;

	if (n > t->rx_n)
		n = t->rx_n;
	if (!n)
		return 0;
	first = RX_CAP - t->rx_at;
	if (first > n)
		first = n;
	memcpy(out, t->rx + t->rx_at, first);
	memcpy((u8 *)out + first, t->rx, n - first);
	t->rx_at = (t->rx_at + n) % RX_CAP;
	t->rx_n -= n;
	/* They stop when the window closes, and only start again if told
	 * that it has opened. */
	if (t->state == T_OPEN && !t->fin_seen &&
	    tcp_window(t) - t->told >= RX_CAP / 4)
		t->ack_due = 1;
	return (int)n;
}

void tcp_close(int h)
{
	struct tcb *t = &tcbs[h];

	kfree(t->rx);
	t->rx = NULL;
	t->rx_n = 0;
	if (t->state != T_OPEN) {
		kfree(t->tx);
		memset(t, 0, sizeof(*t));
		return;
	}
	t->state = T_CLOSING;
	tcp_push(t);
}

static void ring_put(struct tcb *t, u32 off, const u8 *p, u32 n)
{
	u32 at = (t->rx_at + t->rx_n + off) % RX_CAP;
	u32 first = RX_CAP - at;

	if (first > n)
		first = n;
	memcpy(t->rx + at, p, first);
	memcpy(t->rx, p + first, n - first);
}

static void tcp_data(struct tcb *t, u32 seq, const u8 *p, u32 n, int fin)
{
	u32 room = RX_CAP - t->rx_n, off;

	t->ack_due = 1;
	if ((s32)(seq - t->rcv) < 0) {		/* some of it is old news */
		u32 old = t->rcv - seq;

		if (old > n)
			return;
		p += old;
		n -= old;
		seq = t->rcv;
	}
	off = seq - t->rcv;
	if (n && off >= room)
		return;
	if (n > room - off) {
		n = room - off;
		fin = 0;
	}
	if (off) {
		/* Beyond a gap. Keep it if it joins on to what is kept. */
		if (!n)
			return;
		if (t->gap_from == t->gap_to) {
			t->gap_from = seq;
			t->gap_to = seq;
		} else if ((s32)(seq - t->gap_to) > 0 ||
			   (s32)(seq + n - t->gap_from) < 0) {
			tcp_out(t, F_ACK, t->nxt, 0, 0);
			return;
		}
		ring_put(t, off, p, n);
		if ((s32)(seq - t->gap_from) < 0)
			t->gap_from = seq;
		if ((s32)(seq + n - t->gap_to) > 0)
			t->gap_to = seq + n;
		/* One of these for each packet past the gap, at once: three
		 * the same is how a sender learns that something was lost
		 * without waiting for a timer. */
		tcp_out(t, F_ACK, t->nxt, 0, 0);
		return;
	}
	ring_put(t, 0, p, n);
	t->rcv += n;
	t->rx_n += n;
	if (t->gap_from != t->gap_to && (s32)(t->rcv - t->gap_from) >= 0) {
		if ((s32)(t->gap_to - t->rcv) > 0) {
			t->rx_n += t->gap_to - t->rcv;
			t->rcv = t->gap_to;
			fin = 0;	/* it will be sent again */
		}
		t->gap_from = t->gap_to = 0;
	}
	if (fin) {
		t->fin_seen = 1;
		t->rcv++;
	}
}

static void tcp_in(u32 from, const u8 *h, u32 n)
{
	struct tcb *t = NULL;
	u32 seq, ack, hl;
	u8 flags;
	int i;

	if (n < 20)
		return;
	hl = (u32)(h[12] >> 4) * 4;
	if (hl < 20 || hl > n || l4_sum(from, my_ip, 6, h, n))
		return;
	for (i = 0; i < NTCP; i++)
		if (tcbs[i].state != T_FREE && tcbs[i].state != T_DEAD &&
		    tcbs[i].ip == from && tcbs[i].port == get16(h) &&
		    tcbs[i].lport == get16(h + 2))
			t = &tcbs[i];
	if (!t) {
		/* Nothing here listens, so there is nothing to connect to.
		 * It is not even told so. */
		n_refused += (h[13] & (F_SYN | F_ACK)) == F_SYN;
		return;
	}
	seq = get32(h + 4);
	ack = get32(h + 8);
	flags = h[13];
	t->heard = timer_ms();
	t->nudges = 0;

	if (t->state == T_SYN) {
		if (!(flags & F_ACK) || ack != t->nxt)
			return;
		if (flags & F_RST) {
			tcp_drop(t, "The connection was refused.");
			return;
		}
		if (!(flags & F_SYN))
			return;
		for (i = 20; i + 1 < (int)hl && h[i]; ) {
			if (h[i] == 1) {
				i++;
				continue;
			}
			if (h[i] == 2 && h[i + 1] == 4 && i + 4 <= (int)hl) {
				t->mss = get16(h + i + 2);
				if (t->mss > MSS) t->mss = MSS;
				if (t->mss < 64)  t->mss = 64;
			}
			if (h[i + 1] < 2)
				break;
			i += h[i + 1];
		}
		t->rcv = seq + 1;
		t->una = ack;
		t->wnd = get16(h + 14);
		t->state = T_OPEN;
		t->tries = 0;
		/* What the handshake took says how long to wait for an
		 * answer before asking again. */
		t->rto = (timer_ms() - (t->timer - t->rto)) * 3 + 200;
		if (t->rto > 3000)
			t->rto = 3000;
		tcp_out(t, F_ACK, t->nxt, 0, 0);
		return;
	}

	/* Only believe a reset that knows exactly where the conversation is.
	 * One that is close may be a guess: say where it is, and the other
	 * end will get it right if it was them. */
	if (flags & F_RST) {
		if (seq == t->rcv)
			tcp_drop(t, "The connection was closed by the "
				    "other end.");
		else if (seq - t->rcv < RX_CAP)
			t->ack_due = 1;
		return;
	}
	if (flags & F_SYN) {
		t->ack_due = 1;			/* our ACK went missing */
		return;
	}
	if (!(flags & F_ACK))
		return;
	/* An answer to something never said is not from who it says. */
	if ((s32)(ack - t->top) > 0 || (s32)(t->una - ack) > (s32)TX_CAP) {
		t->ack_due = 1;
		return;
	}
	if ((s32)(ack - t->una) > 0 && (s32)(ack - t->top) <= 0) {
		u32 k = ack - t->una;

		if (k > t->tx_n) {		/* the FIN counts as one */
			tcp_drop(t, NULL);
			return;
		}
		/* After going back to send something again, it can turn out
		 * that they had what came after it all along. */
		if ((s32)(ack - t->nxt) > 0)
			t->nxt = ack;
		memmove(t->tx, t->tx + k, t->tx_n - k);
		t->tx_n -= k;
		t->una = ack;
		t->tries = 0;
		t->timer = timer_ms() + t->rto;
	}
	if ((s32)(ack - t->una) >= 0)
		t->wnd = get16(h + 14);

	if (n > hl || (flags & F_FIN)) {
		if (!t->rx) {
			/* Data for something already closed. */
			if (n > hl) {
				tcp_out(t, F_RST | F_ACK, t->nxt, 0, 0);
				tcp_drop(t, NULL);
				return;
			}
			if (seq == t->rcv) {
				t->rcv++;
				t->fin_seen = 1;
			}
			t->ack_due = 1;
		} else if (!t->fin_seen) {
			tcp_data(t, seq, h + hl, n - hl, flags & F_FIN);
		} else {
			t->ack_due = 1;
		}
	}
	tcp_push(t);
}

/* Says at once what has arrived. Some of them wait to hear that before they
 * send any more. Not when it is only piling up, though: then it can wait for
 * the timer, and for somebody to read it. */
static void tcp_answer(void)
{
	int i;

	for (i = 0; i < NTCP; i++)
		if (tcbs[i].state != T_FREE && tcbs[i].state != T_DEAD &&
		    tcbs[i].ack_due && tcbs[i].rx_n < RX_CAP / 2)
			tcp_out(&tcbs[i], F_ACK, tcbs[i].nxt, 0, 0);
}

static void tcp_timer(void)
{
	int i;

	for (i = 0; i < NTCP; i++) {
		struct tcb *t = &tcbs[i];
		int stuck;

		if (t->state == T_FREE || t->state == T_DEAD)
			continue;
		/* Waiting for an answer, or for a closed window to open. */
		stuck = t->nxt != t->una || (t->tx_n && !t->wnd);
		if (stuck && past(t->timer)) {
			u32 wait;

			if (++t->tries > (t->state == T_CLOSING ? 3 : 6)) {
				tcp_drop(t, t->state == T_SYN ?
					 "It did not answer." :
					 "The connection was lost.");
				continue;
			}
			wait = t->rto << t->tries;
			t->timer = timer_ms() + (wait > 8000 ? 8000 : wait);
			if (t->state == T_SYN) {
				tcp_out(t, F_SYN, t->una, 0, 0);
			} else {
				u32 k = t->tx_n < t->mss ? t->tx_n : t->mss;

				if (k > t->wnd)
					k = t->wnd ? t->wnd : 1;
				/* All of it again, from the start. */
				if (t->tx_n) {
					tcp_out(t, F_ACK | F_PSH, t->una, 0,
						k);
					t->nxt = t->una + k;
					t->fin_sent = 0;
				} else if (t->fin_sent) {
					tcp_out(t, F_ACK | F_FIN, t->una, 0,
						0);
				}
			}
		}
		/* If nothing comes, perhaps it was our last ACK that got
		 * lost. The other end finds out by itself, but it waits
		 * twice as long each time, and this costs next to nothing. */
		if (t->state == T_OPEN && t->rx && !t->fin_seen &&
		    t->nxt == t->una && t->nudges < 12 &&
		    past(t->heard + 1000 * ((u32)t->nudges + 1))) {
			t->nudges++;
			t->ack_due = 1;
		}
#ifdef LIMITED
		/* v86 does not look at how much room there is, and does not
		 * send again what there was none for. It does wait for this. */
		if (t->rx && RX_CAP - t->rx_n < 4096)
			continue;
#endif
		if (t->ack_due)
			tcp_out(t, F_ACK, t->nxt, 0, 0);
	}
}

/* ------------------------------------------------------------------ *
 * Coming in, and keeping time
 * ------------------------------------------------------------------ */
static void ip_in(const u8 *h, u32 n)
{
	u32 hl, total, from, to;

	if (n < 20 || (h[0] >> 4) != 4)
		return;
	hl = (u32)(h[0] & 15) * 4;
	total = get16(h + 2);
	if (hl < 20 || total < hl || total > n || sum_end(sum_add(0, h, hl)))
		return;
	if (get16(h + 6) & 0x3fff)	/* a fragment: nobody we asked */
		return;			/* has any reason to send one */
	from = get32(h + 12);
	to = get32(h + 16);
	h += hl;
	n = total - hl;
	if (ip_silly(from) || (up && from == my_ip))
		return;

	if (h[-(s32)hl + 9] == 17) {
		u32 len;

		if (n < 8)
			return;
		len = get16(h + 4);
		if (len < 8 || len > n)
			return;
		if (get16(h + 6) && l4_sum(from, to, 17, h, len))
			return;
		if (get16(h + 2) == 68 && get16(h) == 67)
			dhcp_in(h + 8, len - 8);
		else if (up && to == my_ip && get16(h) == 53)
			dns_in(from, get16(h + 2), h + 8, len - 8);
		else if (up && to == my_ip)
			n_refused++;
		return;
	}
	if (!up || to != my_ip)
		return;
	if (h[-(s32)hl + 9] == 1)
		icmp_in(from, h, n, h[-(s32)hl + 8]);
	else if (h[-(s32)hl + 9] == 6)
		tcp_in(from, h, n);
}

static void frame_in(const u8 *f, u32 n)
{
	n_rx++;
	b_rx += n;
	rng_stir(n);
	if (get16(f + 12) == ETH_ARP)
		arp_in(f + 14, n - 14);
	else if (get16(f + 12) == ETH_IP)
		ip_in(f + 14, n - 14);
}

void net_poll(void)
{
	static u32 last, link_at;
	static int linked;
	u32 now;
	int i;

	if (!present)
		return;
	for (i = 0; i < 48 && nic_poll(frame_in); i++)
		tcp_answer();
	now = timer_ms();
	if (now == last)
		return;
	last = now;

	if (past(link_at)) {
		link_at = now + 500;
		if (nic_link() != linked) {
			linked = !linked;
			if (linked) {
				dhcp_start();
			} else {
				up = 0;
				dh.state = DH_IDLE;
			}
		}
	}
	if (!linked)
		return;
	dhcp_timer();
	arp_timer();
	dns_timer();
	tcp_timer();
}

void net_init(void)
{
	present = nic_init();
}

void net_renew(void)
{
	if (present && nic_link())
		dhcp_start();
}

int net_state(void)
{
	return !present ? NET_NONE : !nic_link() ? NET_NOLINK
	     : up ? NET_UP : NET_ASKING;
}

const char *net_state_text(void)
{
	switch (net_state()) {
	case NET_NONE:   return nic_status();
	case NET_NOLINK: return "the cable is not plugged in";
	case NET_ASKING: return "asking for an address";
	default:         return "connected";
	}
}

int net_wait_up(u32 ms)
{
	u32 end = timer_ms() + ms;

	while (present && !up && !past(end)) {
		net_poll();
		hlt();
	}
	return up;
}

u32 net_ip(void)      { return my_ip; }
u32 net_mask(void)    { return my_mask; }
u32 net_gateway(void) { return my_gw; }
u32 net_dns(void)     { return my_dns[0]; }
u32 net_lease(void)
{
	u32 gone = (timer_ms() - dh.bound_at) / 1000;

	return up && gone < dh.lease ? dh.lease - gone : 0;
}
u32 net_rx_packets(void) { return n_rx; }
u32 net_refused(void) { return n_refused; }
u32 net_tx_packets(void) { return n_tx; }
u32 net_rx_bytes(void)   { return b_rx; }
u32 net_tx_bytes(void)   { return b_tx; }
