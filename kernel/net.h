/* Orvix OS - networking, from the wire up to the web */
#ifndef _ORVIX_NET_H
#define _ORVIX_NET_H

#include "include/orvix.h"

/* ------------------------------------------------------------------ *
 * crypto.c
 * ------------------------------------------------------------------ */
struct sha {				/* SHA-256, 384 or 512 */
	int len;			/* 32 or 48 */
	u32 h32[8];
	u64 h64[8];
	u8  buf[128];
	u32 n;
	u64 total;
};
void sha_init(struct sha *s, int len);
void sha_add(struct sha *s, const void *p, u32 n);
void sha_end(struct sha *s, u8 *out);
void sha_of(int len, const void *p, u32 n, u8 *out);
void hmac256(const u8 *key, u32 klen, const void *msg, u32 mlen, u8 *out);

/* Authenticated encryption. The tag is the 16 bytes after the data.
 * aead_open() returns 0 and leaves the data alone if the tag is wrong. */
enum { AEAD_CHACHA20, AEAD_AES128 };
void aead_seal(int alg, const u8 *key, const u8 *nonce, const u8 *aad,
	       u32 alen, u8 *data, u32 n);
int  aead_open(int alg, const u8 *key, const u8 *nonce, const u8 *aad,
	       u32 alen, u8 *data, u32 n);

void x25519(u8 out[32], const u8 scalar[32], const u8 point[32]);
extern const u8 x25519_base[32];

enum { EC_P256, EC_P384 };
/* Points are 0x04 || X || Y. All return 1 for good and 0 for bad. */
int  ec_public(int curve, const u8 *priv, u8 *pub);
int  ec_shared(int curve, const u8 *priv, const u8 *pub, u8 *x);
int  ecdsa_verify(int curve, const u8 *pub, const u8 *hash, int hlen,
		  const u8 *sig, u32 siglen);	/* sig is DER */

/* n is big-endian without leading zeros. */
int  rsa_verify_pkcs1(const u8 *n, u32 nlen, u32 e, int hlen, const u8 *hash,
		      const u8 *sig, u32 siglen);
int  rsa_verify_pss(const u8 *n, u32 nlen, u32 e, int hlen, const u8 *hash,
		    const u8 *sig, u32 siglen);

void rng_stir(u32 v);			/* something nobody can predict */
void rng_bytes(void *p, u32 n);
u32  rng_u32(void);

/* ------------------------------------------------------------------ *
 * x509.c
 * ------------------------------------------------------------------ */
struct der { const u8 *p; u32 n; };

enum { KEY_NONE, KEY_RSA, KEY_EC256, KEY_EC384 };
struct pubkey {
	int kind;
	const u8 *p;			/* RSA modulus, or the EC point */
	u32 n;
	u32 e;				/* RSA only */
};

struct root_ca {			/* roots.c, from tools/mkroots.py */
	u8  subject[20];		/* SHA-256 of the name, cut short */
	u8  kind;
	u16 n;
	u32 off;			/* into root_keys */
};
extern const struct root_ca root_cas[];
extern const int root_ca_count;
extern const u8 root_keys[];

/* `certs` are the ones the server sent, its own first. Returns NULL if
 * the chain is good for `host`, or a sentence saying why it is not. The
 * server's key is left in *key either way, if it could be read. */
const char *x509_verify(const struct der *certs, int n, const char *host,
			u64 now, struct pubkey *key);
u64 x509_now(void);			/* yyyymmddhhmmss */

/* ------------------------------------------------------------------ *
 * e1000.c - Intel gigabit Ethernet
 * ------------------------------------------------------------------ */
int         e1000_init(void);
int         e1000_link(void);
const u8   *e1000_mac(void);
const char *e1000_name(void);
const char *e1000_status(void);
int         e1000_send(const void *frame, u32 n);
/* Hands each waiting frame to `fn`; returns how many there were. */
int         e1000_poll(void (*fn)(const u8 *frame, u32 n));

/* ------------------------------------------------------------------ *
 * ne2k.c - NE2000 Ethernet, and the same questions of whichever card
 * there is
 * ------------------------------------------------------------------ */
int         nic_init(void);
int         nic_link(void);
const u8   *nic_mac(void);
const char *nic_status(void);
int         nic_send(const void *frame, u32 n);
int         nic_poll(void (*fn)(const u8 *frame, u32 n));

/* ------------------------------------------------------------------ *
 * net.c - Ethernet, ARP, IPv4, ICMP, UDP, DHCP, DNS and TCP
 *
 * There is one thread, so nothing here waits. net_poll() moves
 * everything along and is called from the event loop; the rest report
 * how far things have got.
 * ------------------------------------------------------------------ */
enum { NET_NONE, NET_NOLINK, NET_ASKING, NET_UP };

void        net_init(void);
void        net_poll(void);
int         net_state(void);
const char *net_state_text(void);
int         net_wait_up(u32 ms);	/* blocks; for the shell */
u32         net_ip(void);
u32         net_mask(void);
u32         net_gateway(void);
u32         net_dns(void);
u32         net_lease(void);
u32         net_rx_packets(void);
u32         net_tx_packets(void);
u32         net_rx_bytes(void);
u32         net_tx_bytes(void);
void        net_renew(void);
void        ip_text(u32 ip, char *buf, int n);
int         ip_parse(const char *s, u32 *ip);
int         ip_near(u32 ip);		/* not out on the internet */
u32         net_refused(void);		/* who wanted in, and did not get */

/* 1 answered, 0 still asking, -1 there is no such name or no answer.
 * Call it again until it is not 0. */
int         dns_lookup(const char *host, u32 *ip);

int         ping_send(u32 ip, u16 seq);
int         ping_reply(u16 *seq, u32 *ms, u8 *ttl);

enum { TCP_FREE, TCP_CONNECTING, TCP_OPEN, TCP_FAILED };
int         tcp_open(u32 ip, u16 port);	/* a handle, or -1 */
int         tcp_state(int h);
int         tcp_send(int h, const void *p, u32 n);	/* bytes taken */
int         tcp_recv(int h, void *p, u32 n);
int         tcp_eof(int h);		/* nothing left and never will be */
int         tcp_unsent(int h);
const char *tcp_error(int h);
void        tcp_close(int h);		/* the handle is gone afterwards */

/* ------------------------------------------------------------------ *
 * tls.c - TLS 1.3, client only
 * ------------------------------------------------------------------ */
struct tls;
enum { TLS_BUSY, TLS_READY, TLS_FAILED };
struct tls *tls_open(int tcp, const char *host);
int         tls_poll(struct tls *t);
int         tls_send(struct tls *t, const void *p, u32 n);
int         tls_recv(struct tls *t, void *p, u32 n);
int         tls_eof(struct tls *t);	/* a proper goodbye was said */
const char *tls_error(struct tls *t);
const char *tls_cipher(struct tls *t);
void        tls_close(struct tls *t);	/* not the TCP handle */

/* ------------------------------------------------------------------ *
 * http.c
 * ------------------------------------------------------------------ */
#define URL_MAX  512

struct url {
	int  https;
	char host[128];
	u16  port;
	char path[URL_MAX];		/* with the query, without the #part */
};
int  url_parse(const char *s, struct url *u);
void url_join(const char *base, const char *ref, char *out, int n);

enum { HTTP_BUSY, HTTP_DONE, HTTP_FAILED };
struct http {
	int   state;
	int   step;
	char  url[URL_MAX];		/* after any redirects */
	struct url u;
	int   status;
	int   secure;			/* the last hop was verified TLS */
	int   plain;			/* somebody else sees to that */
	int   cut;			/* some is missing: 1 for never came,
					 * 2 for did not fit */
	char  type[64];			/* text/html */
	char  charset[24];
	char  filename[FS_NAME_MAX];	/* from Content-Disposition */
	char  error[96];
	u8   *body;			/* the caller's */
	u32   cap, len;
	s32   expect;			/* Content-Length, or -1 */
	/* private */
	int   tcp;
	struct tls *tls;
	u32   ip, deadline;
	int   guard;			/* set it after http_start(): not to
					 * anything ip_near() */
	int   blocked;			/* and it would have been */
	char *out;
	u32   outlen, outpos;
	char  head[4096];		/* a line of the headers */
	u32   headlen, headall;
	int   chunked, chunk_state;
	u32   chunk_left;
	int   hops, posting, bodiless;
	int   keep, reused, fresh;	/* the connection, between requests */
	int   zipped;
	const char *accept;
	char  location[URL_MAX];
	char *post;			/* form data, owned */
};
/* `post` may be NULL. The struct and `body` stay the caller's. */
void http_start(struct http *h, const char *url, const char *post,
		u8 *body, u32 cap);
int  http_poll(struct http *h);		/* HTTP_BUSY until it is not */
void http_stop(struct http *h);		/* always safe, always needed */
/* The same as http_start(), saying what kinds of answer are any use. */
void http_start_as(struct http *h, const char *url, const char *post,
		   const char *accept, u8 *body, u32 cap);
void http_tidy(void);			/* now and then: drop idle lines */
const char *http_doing(const struct http *h);

#endif
