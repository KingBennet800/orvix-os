#!/usr/bin/env python3
"""Everything that comes in from the network, with most of it wrong.

kernel/net.c, tls.c, x509.c and http.c are compiled for this computer with
the address and undefined behaviour sanitizers, and given what a machine on
the same network, or on the way, or at the other end, could send:

  net    packets that are nearly right: ARP, DHCP, DNS, ICMP, and TCP with
         pieces missing, twice, overlapping and out of order. What comes out
         of a connection has to be what was put in, whatever else there was.
  tls    the messages of a server, damaged
  cert   certificates, damaged
  http   answers, damaged, in pieces of any size

  python3 tools/wire-test.py [SEED]
"""
import datetime
import importlib.util
import os
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GREEN, RED, OFF = "\033[32m", "\033[31m", "\033[0m"

spec = importlib.util.spec_from_file_location(
    "crypto_test", os.path.join(ROOT, "tools", "crypto-test.py"))
ct = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ct)

COMMON = r"""
#include "net.h"
int printf(const char *, ...);
int read(int, void *, unsigned);
void *malloc(unsigned);
void free(void *);
void exit(int);
void abort(void);
void *kmalloc(size_t n) { return malloc(n); }
void *kcalloc(size_t n, size_t s) { void *p = malloc(n * s); memset(p, 0, n * s); return p; }
void kfree(void *p) { free(p); }
void *big_alloc(u32 n) { return malloc(n); }
void big_free(void *p, u32 n) { free(p); }
int cpu_has_tsc(void) { return 0; }
int cpu_has_rdrand(void) { return 0; }
void rtc_read(struct rtc_time *t) { memset(t, 0, sizeof(*t)); t->year = YEAR; t->month = MONTH; t->day = DAY; }
static u32 clock_ms = 5000;
u32 timer_ms(void) { return clock_ms; }
static u32 seed;
static u32 rnd(void) { seed = seed * 1103515245 + 12345; return seed >> 8; }
static int odds(u32 n) { return rnd() % n == 0; }
static void damage(u8 *p, u32 *n, u32 room, u32 times)
{
	while (times-- && *n > 4) {
		u32 at = rnd() % *n, len = rnd() % 40, to = rnd() % *n;
		if (len > *n - at) len = *n - at;
		switch (rnd() % 6) {
		case 0: p[at] = (u8)rnd(); break;
		case 1: p[at] ^= 1 << rnd() % 8; break;
		case 2: p[at] = odds(2) ? 0xff : 0; break;
		case 3: memmove(p + at, p + at + len, *n - at - len); *n -= len; break;
		case 4: if (*n + len < room) { memmove(p + to + len, p + to, *n - to); *n += len; } break;
		case 5: if (odds(6)) *n = at + 1; break;
		}
	}
}
"""

NET = r"""
#define kprintf(...) 0
#include "net.c"

static const u8 my_mac[6] = { 2, 0, 0, 0, 0, 1 }, its_mac[6] = { 2, 0, 0, 0, 0, 2 };
#define US   0x0a00020fu
#define GW   0x0a000202u
#define FARM 0xcb007107u
int e1000_init(void) { return 1; }
const u8 *e1000_mac(void) { return my_mac; }
int e1000_link(void) { return 1; }
const char *e1000_status(void) { return ""; }

static int asked;			/* where the router is */
static u8 said[64][1600];
static u32 said_n[64], n_said;
int e1000_send(const void *f, u32 n)
{
	const u8 *p = f;
	if (n > 1514) abort();
	if (get16(p + 12) == ETH_ARP && p[21] == 1 && get32(p + 38) == GW) asked = 1;
	memcpy(said[n_said % 64], f, n);
	said_n[n_said++ % 64] = n;
	return 1;
}
static u8 q[8][1600];
static u32 qn[8], nq;
int e1000_poll(void (*fn)(const u8 *, u32))
{
	u32 i;
	for (i = 0; i < nq; i++) {
		u8 *x = malloc(qn[i]);		/* exactly, so that one more is caught */
		memcpy(x, q[i], qn[i]);
		fn(x, qn[i]);
		free(x);
	}
	nq = 0;
	return 0;
}
static void send_raw(u8 *f, u32 n)
{
	if (n < 60) { memset(f + n, 0, 60 - n); n = 60; }
	if (nq == 8) net_poll();
	memcpy(q[nq], f, n);
	qn[nq++] = n;
}
static int spoil;			/* damage one in so many; 0 none */
static void send_ip(u32 from, u32 to, int proto, u8 *body, u32 n)
{
	static u8 f[4000];
	u8 *h = f + 14;
	int bad = spoil && odds((u32)spoil);
	u32 total;

	memcpy(f, my_mac, 6); memcpy(f + 6, its_mac, 6); put16(f + 12, ETH_IP);
	memset(h, 0, 20);
	memcpy(h + 20, body, n);
	if (bad && odds(2)) damage(h + 20, &n, 1400, 1 + rnd() % 3);
	h[0] = 0x45; put16(h + 2, 20 + n); h[8] = 64; h[9] = (u8)proto;
	put32(h + 12, from); put32(h + 16, to);
	if (proto == 6 && n >= 20) { put16(h + 36, 0); put16(h + 36, l4_sum(from, to, 6, h + 20, n)); }
	if (proto == 17 && n >= 8) put16(h + 26, 0);
	if (proto == 1 && n >= 8) { put16(h + 22, 0); put16(h + 22, sum_end(sum_add(0, h + 20, n))); }
	total = 20 + n;
	if (bad && odds(3)) { damage(h, &total, 1400, 1); h[0] = odds(4) ? (u8)rnd() : 0x45; }
	put16(h + 10, 0); put16(h + 10, sum_end(sum_add(0, h, (h[0] & 15) * 4u)));
	send_raw(f, 14 + total);
}
static void send_udp(u32 from, u16 fp, u16 tp, const u8 *p, u32 n)
{
	static u8 b[1600];
	put16(b, fp); put16(b + 2, tp); put16(b + 4, 8 + n); put16(b + 6, 0);
	memcpy(b + 8, p, n);
	send_ip(from, my_ip ? my_ip : 0xffffffffu, 17, b, 8 + n);
}
static void dhcp_say(int type)
{
	static u8 b[600];
	u32 n = 240, i;
	memset(b, 0, sizeof(b));
	b[0] = 2; put32(b + 4, dh.xid); put32(b + 16, US); memcpy(b + 28, my_mac, 6);
	put32(b + 236, 0x63825363);
	b[n++] = 53; b[n++] = 1; b[n++] = (u8)type;
	b[n++] = 1; b[n++] = 4; put32(b + n, 0xffffff00); n += 4;
	b[n++] = 3; b[n++] = 4; put32(b + n, GW); n += 4;
	b[n++] = 6; b[n++] = 4; put32(b + n, GW); n += 4;
	b[n++] = 51; b[n++] = 4; put32(b + n, 3600); n += 4;
	b[n++] = 54; b[n++] = 4; put32(b + n, GW); n += 4;
	for (i = 0; spoil && i < 20; i++) b[n++] = (u8)rnd();
	b[n++] = 255;
	if (spoil && odds(3)) damage(b + 240, (n -= 240, &n), 300, 2), n += 240;
	send_udp(GW, 67, 68, b, n);
}
static void arp_say(int op, u32 from, const u8 *mac)
{
	u8 f[60];
	memset(f, 0, 60);
	memcpy(f, my_mac, 6); memcpy(f + 6, mac, 6); put16(f + 12, ETH_ARP);
	put16(f + 14, 1); put16(f + 16, ETH_IP); f[18] = 6; f[19] = 4; put16(f + 20, (u32)op);
	memcpy(f + 22, mac, 6); put32(f + 28, from); put32(f + 38, US);
	send_raw(f, 42);
}
static void dns_say(void)
{
	static u8 b[900];
	int i;
	for (i = 0; i < NDNS; i++) {
		struct dns *d = &names[i];
		u32 n = 12, k, len;
		const char *s = d->name;
		if (d->state != DN_ASKING) continue;
		memset(b, 0, sizeof(b));
		put16(b, d->id); b[2] = 0x81; b[3] = 0x80; put16(b + 4, 1); put16(b + 6, 2);
		while (*s) {
			for (len = 0; s[len] && s[len] != '.'; len++) ;
			b[n++] = (u8)len; memcpy(b + n, s, len); n += len; s += len; if (*s) s++;
		}
		b[n++] = 0; put16(b + n, 1); put16(b + n + 2, 1); n += 4;
		for (k = 0; k < 2; k++) {
			put16(b + n, 0xc00c); put16(b + n + 2, k ? 1 : 5); put16(b + n + 4, 1); put32(b + n + 6, 60);
			put16(b + n + 10, k ? 4 : 2); n += 12;
			if (k) { put32(b + n, FARM); n += 4; } else { put16(b + n, 0xc00c); n += 2; }
		}
		if (spoil) damage(b, &n, 800, rnd() % 4);
		send_udp(GW, 53, d->port, b, n);
	}
}

/* The other end of a connection: byte i of what it says is pat(i). */
static u8 pat(u32 i) { return (u8)(i * 7 + (i >> 8) * 13 + (i >> 16)); }
static void tcp_say(struct tcb *t, u32 seq, u32 ack, int flags, u32 at, u32 n)
{
	static u8 b[1600];
	u32 i;
	memset(b, 0, 24);
	put16(b, t->port); put16(b + 2, t->lport); put32(b + 4, seq); put32(b + 8, ack);
	b[12] = 0x50; b[13] = (u8)flags; put16(b + 14, 8000);
	if (flags & F_SYN) { b[12] = 0x60; b[20] = 2; b[21] = 4; put16(b + 22, 1400); n = 4; }
	else for (i = 0; i < n; i++) b[20 + i] = pat(at + i);
	send_ip(t->ip, my_ip, 6, b, 20 + n);
}

/* When it is asked where the router is for the first time, the router is the
 * quickest. When it is asked again a stranger may be quicker still. */
static const u8 evil[6] = { 2, 6, 6, 6, 6, 6 }, new_mac[6] = { 2, 0, 0, 0, 0, 3 };
static const u8 *router = its_mac;
static void tick(u32 ms)
{
	struct arp *e;
	clock_ms += ms;
	if (asked && (e = arp_find(GW)) && !e->known) { asked = 0; arp_say(2, GW, router); }
	net_poll();
	if (asked) {
		asked = 0;
		if ((e = arp_find(GW)) && e->known && odds(2)) arp_say(2, GW, evil);
		arp_say(2, GW, router);
	}
}

int main(int argc, char **argv)
{
	int rounds = atoi(argv[2]), r, moved = 0, whole = 0;
	seed = (u32)atoi(argv[1]);
	net_init();
	for (r = 0; r < rounds; r++) {
		u32 iss = rnd() * 251, start = 0, got = 0, sent = 0, size = 20000 + rnd() % 150000;
		int h, i, honest = r % 2, fails = 0;
		u32 ip;
		static char name[40];

		/* An address first. */
		spoil = 0;
		if (r % 20 == 0) { net_renew(); up = 0; my_ip = 0; }
		for (i = 0; i < 200 && net_state() != NET_UP; i++) {
			spoil = i < 60 && !honest ? 2 : 0;
			tick(300);
			if (dh.state == DH_DISCOVER) dhcp_say(2);
			if (dh.state == DH_REQUEST) dhcp_say(5);
			if (spoil && odds(3)) dhcp_say((int)(rnd() % 9));
			tick(1);
		}
		if (net_state() != NET_UP) { printf("no address\n"); return 1; }
		if (spoil == 0) { my_ip = US; my_mask = 0xffffff00; my_gw = GW; my_dns[0] = my_dns[1] = GW; }

		/* A name. */
		snprintf(name, sizeof(name), "w%u.example.test", rnd() % 100000);
		for (i = 0; i < 400; i++) {
			int k = dns_lookup(name, &ip);
			if (k) break;
			spoil = honest ? 0 : 3;
			dns_say();
			tick(40);
		}
		if (honest && ip != FARM) { printf("the wrong address\n"); return 1; }

		/* A connection. */
		h = tcp_open(FARM, 80);
		if (h < 0) { for (i = 0; i < NTCP; i++) if (tcbs[i].state != T_FREE) { tcp_close(i); } tick(60000); continue; }
		struct tcb *t = &tcbs[h];
		spoil = honest ? 0 : 6;
		for (i = 0; i < 4000 && got < size && tcp_state(h) != TCP_FAILED; i++) {
			static u8 buf[9000];
			u32 k, n, from;
			int what = (int)(rnd() % 40);
			if (!t->rx) break;
			if (t->state == T_SYN) {
				if (what == 1) tcp_say(t, iss, t->nxt + 1 + rnd() % 9, F_SYN | F_ACK, 0, 0);
				else if (what == 2) tcp_say(t, iss, t->nxt - 1, F_RST | F_ACK, 0, 0);
				else tcp_say(t, iss, t->nxt, F_SYN | F_ACK, 0, 0);
				start = iss + 1;
				tick(5);
				continue;
			}
			/* What it has so far is known from its own state. */
			sent = t->rcv - start;
			for (n = rnd() % 4; n; n--) {
				from = sent + (odds(3) ? rnd() % 9000 : 0);
				if (odds(5)) from -= rnd() % (from + 1 > 3000 ? 3000 : from + 1);
				k = 1 + rnd() % 1400;
				if (from >= size) continue;
				if (k > size - from) k = size - from;
				tcp_say(t, start + from, t->nxt, F_ACK, from, k);
			}
			/* Somebody who guesses. */
			if (what == 3) tcp_say(t, t->rcv + 1 + rnd() % 60000, t->nxt, F_RST, 0, 0);
			if (what == 4) tcp_say(t, rnd() << 8, t->nxt, F_RST | F_ACK, 0, 0);
			if (what == 5) tcp_say(t, t->rcv, t->nxt + 1 + rnd() % 100000, F_ACK, rnd(), 500);
			if (what == 6) tcp_say(t, t->rcv, t->una - 20000 - rnd() % 100000, F_ACK, rnd(), 500);
			if (what == 7) tcp_say(t, rnd() << 8, t->nxt, F_SYN, 0, 0);
			if (what == 8) { arp_say(1 + (int)(rnd() % 2), GW, evil); }
			if (what == 9) tcp_send(h, buf, rnd() % 3000);
			if (what == 10) { u8 b[64]; for (k = 0; k < 64; k++) b[k] = (u8)rnd(); send_ip(FARM, US, 1, b, 8 + rnd() % 56); }
			if (what == 11) { u8 b[64]; for (k = 0; k < 64; k++) b[k] = (u8)rnd(); send_raw(b, 60); }
			tick(what == 12 ? 1500 : 3);
			n = (u32)tcp_recv(h, buf, 1 + rnd() % sizeof(buf));
			if (honest)
				for (k = 0; k < n; k++)
					if (buf[k] != pat(got + k)) { printf("byte %u is wrong\n", got + k); return 1; }
			got += n;
		}
		if (honest && got < size) fails = 1;
		moved += (int)(got / 1024);
		whole += got >= size;
		if (fails) { printf("stopped at %u of %u: %s\n", got, size, tcp_error(h)); return 1; }
		{
			struct arp *e = arp_find(GW);
			if (honest && e && e->known && e->mac[1] == 6) { printf("believed a stranger\n"); return 1; }
		}
		tcp_close(h);
		if (odds(2)) tcp_say(t, start + got, t->nxt, F_ACK | F_FIN, 0, 0);
		tick(10);
		if (odds(2)) tick(9000);
	}
	/* The router is changed for another one, with the same address. */
	router = new_mac;
	for (r = 0; r < 300; r++) { u32 ip; char name[40]; snprintf(name, sizeof(name), "n%d.example.test", r); dns_lookup(name, &ip); tick(700); }
	{
		struct arp *e = arp_find(GW);
		if (!e || !e->known || memcmp(e->mac, new_mac, 6)) { printf("lost the router\n"); return 1; }
	}
	printf("ok %d KB, %d whole\n", moved, whole);
	return 0;
}
"""

TLS = r"""
#include "tls.c"
static u8 wire[70000];
static u32 wire_n, wire_at;
int tcp_recv(int h, void *p, u32 n)
{
	if (n > wire_n - wire_at) n = wire_n - wire_at;
	memcpy(p, wire + wire_at, n);
	wire_at += n;
	return (int)n;
}
int tcp_send(int h, const void *p, u32 n) { return (int)n; }
static int hung;
int tcp_eof(int h) { return hung; }
int tcp_state(int h) { return TCP_OPEN; }
int tcp_unsent(int h) { return 0; }
const char *tcp_error(int h) { return ""; }
int ip_parse(const char *s, u32 *ip) { return 0; }

/* in: messages, each after its length in three bytes, for each step */
static u8 in[200000];
int main(int argc, char **argv)
{
	int rounds = atoi(argv[2]), r, done = 0;
	u32 in_n = 0, k;
	int got;
	seed = (u32)atoi(argv[1]);
	while ((got = read(0, in + in_n, sizeof(in) - in_n)) > 0) in_n += (u32)got;
	for (r = 0; r < rounds; r++) {
		struct tls *t = tls_open(0, "a.test");
		u32 at = 0, which = rnd() % 8, no = 0;
		wire_n = wire_at = hung = 0;
		tls_poll(t);
		while (at + 3 < in_n && t->step != W_FAILED) {
			u32 n = get24(in + at), room = n + 600;
			u8 *m = malloc(room);
			memcpy(m, in + at + 3, n);
			at += 3 + n;
			if (m[0] == 2 && n > 71) memcpy(m + 39, t->session, 32);
			if (no++ == which) damage(m, &n, room, 1 + rnd() % 3);
			if (n >= 4 && !odds(6)) { m[1] = (u8)((n - 4) >> 16); put16(m + 2, n - 4); }
			/* In records, unencrypted: the keys are not the point. */
			t->rd.on = 0;
			wire_n = wire_at = 0;
			for (k = 0; k < n; ) {
				u32 c = 1 + rnd() % 4000;
				if (c > n - k) c = n - k;
				wire[wire_n] = 22; wire[wire_n + 1] = 3; wire[wire_n + 2] = 3;
				put16(wire + wire_n + 3, c);
				memcpy(wire + wire_n + 5, m + k, c);
				wire_n += 5 + c; k += c;
			}
			if (which == 7 && odds(3)) { k = wire_n; damage(wire, &wire_n, sizeof(wire), 1 + rnd() % 3); }
			free(m);
			for (k = 0; k < 60 && t->step != W_FAILED; k++) if (step(t) < 1) break;
			/* It cannot have signed this, so go on as if it had. */
			if (t->step == W_VERIFY && in[at + 3] == 15) {
				u8 h[32]; log_hash(t, h);
				if (get24(in + at) > 4 && odds(2)) on_verify(t, in + at + 7, get24(in + at) - 4, h);
				if (t->step == W_FINISHED) { printf("believed it\n"); return 1; }
				t->step = W_DONE; done++;
				at += 3 + get24(in + at);
			}
		}
		if (t->step == W_DONE) {		/* and then anything */
			wire_n = 200 + rnd() % 3000; wire_at = 0;
			for (k = 0; k < wire_n; k++) wire[k] = odds(4) ? 23 : odds(3) ? 3 : (u8)rnd();
			t->rd.on = odds(2);
			hung = odds(2);
			for (k = 0; k < 20 && tls_poll(t) == TLS_READY; k++) { u8 b[300]; tls_recv(t, b, sizeof(b)); }
		}
		tls_close(t);
	}
	if (!done) { printf("nothing got through\n"); return 1; }
	printf("ok %d reached the end\n", done);
	return 0;
}
"""

HTTP = r"""
#include "http.c"
static u8 in[300000];
static u32 in_n;
static u8 *wire;
static u32 wire_n, wire_at;
static int open_now, bad_open;
static u32 where;
int net_state(void) { return NET_UP; }
const char *net_state_text(void) { return ""; }
int ip_near(u32 ip) { return ip >> 24 == 10; }
int dns_lookup(const char *host, u32 *ip) { *ip = where = strstr_ci(host, "near") ? 0x0a000001 : 0xcb007107; return 1; }
static int guarded;
int tcp_open(u32 ip, u16 port) { if (guarded && ip_near(ip)) bad_open++; open_now++; return 0; }
int tcp_state(int h) { return TCP_OPEN; }
int tcp_eof(int h) { return wire_at == wire_n; }
int tcp_unsent(int h) { return 0; }
int tcp_send(int h, const void *p, u32 n) { return (int)n; }
int tcp_recv(int h, void *p, u32 n)
{
	u32 k = 1 + rnd() % 3000;
	if (k < n) n = k;
	if (n > wire_n - wire_at) n = wire_n - wire_at;
	memcpy(p, wire + wire_at, n);
	wire_at += n;
	return (int)n;
}
const char *tcp_error(int h) { return ""; }
void tcp_close(int h) { open_now--; }
struct tls *tls_open(int tcp, const char *host) { return NULL; }
int tls_poll(struct tls *t) { return TLS_READY; }
int tls_send(struct tls *t, const void *p, u32 n) { return (int)n; }
int tls_recv(struct tls *t, void *p, u32 n) { return 0; }
int tls_eof(struct tls *t) { return 1; }
const char *tls_error(struct tls *t) { return ""; }
void tls_close(struct tls *t) {}

int main(int argc, char **argv)
{
	int rounds = atoi(argv[2]), r, got, good = 0;
	seed = (u32)atoi(argv[1]);
	while ((got = read(0, in + in_n, sizeof(in) - in_n)) > 0) in_n += (u32)got;
	for (r = 0; r < rounds; r++) {
		static struct http h;
		u32 room = in_n + 400, cap = odds(3) ? 64 + rnd() % 3000 : 200000, k;
		u8 *body = malloc(cap);
		wire = malloc(room); wire_n = in_n; wire_at = 0;
		memcpy(wire, in, in_n);
		if (r) damage(wire, &wire_n, room, 1 + rnd() % 5);
		guarded = odds(2);
		http_start(&h, odds(9) ? "http://near.test/" : "http://far.test/a?b", odds(5) ? "x=1" : NULL, body, cap);
		h.guard = guarded;
		if (!guarded && strstr_ci(h.url, "far")) guarded = 0;
		for (k = 0; k < 4000 && http_poll(&h) == HTTP_BUSY; k++) {
			clock_ms += 7;
			if (wire_at == wire_n && k > 200) clock_ms += 31000;
		}
		if (h.state == HTTP_BUSY) { printf("never ends\n"); return 1; }
		if (h.len >= cap) { printf("too long\n"); return 1; }
		if (bad_open) { printf("went where it should not\n"); return 1; }
		good += h.state == HTTP_DONE;
		http_stop(&h);
		free(body); free(wire);
		if (odds(4)) { clock_ms += 200000; http_tidy(); if (open_now) { printf("%d left open\n", open_now); return 1; } }
	}
	printf("ok %d arrived\n", good);
	return 0;
}
"""


def hello():
    ext = b"\0\x2b\0\2\3\4" + b"\0\x33\0\x24\0\x1d\0\x20" + os.urandom(32)
    b = b"\3\3" + os.urandom(32) + b"\x20" + bytes(32) + b"\x13\x03\0" + \
        len(ext).to_bytes(2, "big") + ext
    return b"\2" + len(b).to_bytes(3, "big") + b


def flight(A):
    """What a server says, up to where it proves who it is."""
    ec = ct.ec
    ik, k = (ec.generate_private_key(ec.SECP256R1()) for _ in range(2))
    inter = ct.make("Inter", ik, "Test RSA Root", A.rsa, ca=True, pathlen=0,
                    usage=["key_cert_sign"])
    leaf = ct.make("leaf", k, "Inter", ik, sans=["a.test", "*.b.test"])
    certs = b"".join(len(c).to_bytes(3, "big") + c + b"\0\0"
                     for c in (leaf, inter))
    msg = lambda t, b: bytes([t]) + len(b).to_bytes(3, "big") + b
    sig = k.sign(b"something else", ec.ECDSA(ct.hashes.SHA256()))
    out = [hello(), msg(8, b"\0\0"), msg(11, b"\0" + len(certs).to_bytes(
        3, "big") + certs), msg(15, b"\4\3" + len(sig).to_bytes(2, "big") +
                                sig), msg(4, os.urandom(60)), msg(24, b"\1")]
    return b"".join(len(m).to_bytes(3, "big") + m for m in out)


ANSWERS = [
    b"HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
    b"Content-Length: 300\r\n\r\n" + b"<p>hello " * 33 + b"end",
    b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Disposition: "
    b"attachment; filename=\"a b.txt\"\r\n\r\n" + b"".join(
        b"%x;x=y\r\n%s\r\n" % (n, b"z" * n) for n in (1, 15, 16, 300, 4096))
    + b"0\r\nTrailer: yes\r\n\r\n",
    b"HTTP/1.1 302 Found\r\nLocation: http://near.test/set?dns=6.6.6.6\r\n"
    b"Content-Length: 0\r\n\r\n",
    b"HTTP/1.1 103 Early\r\nLink: x\r\n\r\nHTTP/1.0 200 OK\r\n"
    b"Connection: close\r\nX: " + b"y" * 9000 + b"\r\n\r\nhello"]

fails = 0


def main():
    global fails
    import gzip
    z = gzip.compress(b"many words, " * 3000)
    ANSWERS.append(b"HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\n"
                   b"Content-Length: %d\r\n\r\n" % len(z) + z)
    base = int(sys.argv[1]) if len(sys.argv) > 1 else \
        random.randrange(1 << 30)
    A = ct.Authority()
    with tempfile.TemporaryDirectory() as tmp:
        k = ROOT + "/kernel/"
        # The kernel's string.c would replace the C library's for the
        # sanitizer too: see page-test.py.
        with open(k + "string.c") as f:
            keep = f.read()
        for name in ("memset", "memcpy", "memmove", "memcmp", "strlen",
                     "strcmp", "strncmp", "strcasecmp", "strcpy", "strncpy",
                     "strchr", "atoi"):
            keep = keep.replace(name + "(", "k_" + name + "(")
        with open(tmp + "/s.c", "w") as f:
            f.write(keep)
        pems = []
        for i, r in enumerate(A.roots):
            pems.append(os.path.join(tmp, f"r{i}.pem"))
            with open(pems[-1], "wb") as f:
                f.write(ct.x509.load_der_x509_certificate(r)
                        .public_bytes(ct.Encoding.PEM))
        with open(tmp + "/roots.c", "w") as f:
            subprocess.run([sys.executable, "-W", "ignore",
                            ROOT + "/tools/mkroots.py", "--add", *pems],
                           stdout=f, stderr=subprocess.DEVNULL, check=True)

        def compile(name, text, *others):
            with open(f"{tmp}/{name}-h.c", "w") as f:
                now = datetime.date.today()
                f.write(f"#define YEAR {now.year}\n#define MONTH {now.month}\n"
                        f"#define DAY {now.day}\n" + COMMON + text)
            r = subprocess.run(
                ["gcc", "-m32", "-std=gnu11", "-O1", "-g", "-fno-builtin",
                 "-w", "-fsanitize=address,undefined", "-I", k,
                 "-fno-sanitize-recover=undefined", "-fno-strict-aliasing",
                 "-ffunction-sections", "-Wl,--gc-sections",
                 f"{tmp}/{name}-h.c", tmp + "/s.c",
                 *(o if o[0] == "/" else k + o for o in others), "-o",
                 f"{tmp}/{name}"], capture_output=True, text=True)
            if r.returncode:
                sys.exit(r.stderr[:3000])

        with ThreadPoolExecutor(os.cpu_count() or 2) as pool:
            list(pool.map(lambda a: compile(*a), [
                ("net", NET, "crypto.c"),
                ("tls", TLS, "crypto.c", "x509.c", tmp + "/roots.c"),
                ("http", HTTP, "crypto.c", "inflate.c")]))
            jobs = [("net", "connections", 120, b"")] * 4 + \
                [("tls", "conversations", 600, flight(A))] * 4 + \
                [("http", "answers", 5000, a) for a in ANSWERS]

            def run(j):
                i, (exe, what, n, data) = j
                r = subprocess.run([f"{tmp}/{exe}", str(base + i), str(n)],
                                   input=data, capture_output=True,
                                   env={**os.environ, "ASAN_OPTIONS":
                                        "detect_leaks=1"})
                return j, r
            for (i, (exe, what, n, _)), r in pool.map(run, enumerate(jobs)):
                out = r.stdout.decode(errors="replace").strip()
                ok = r.returncode == 0 and out.startswith("ok")
                fails += not ok
                print("  %s%s%s %-5s %d %s, seed %d: %s" % (
                    GREEN if ok else RED, "pass" if ok else "FAIL", OFF, exe,
                    n, what, base + i, out[-200:]), flush=True)
                if not ok:
                    print(r.stderr.decode(errors="replace")[:3000])
    print("DONE" if not fails else f"{RED}{fails} FAILED{OFF}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
