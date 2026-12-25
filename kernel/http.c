/* Orvix OS - fetching things from the web
 *
 * One request, one connection, HTTP/1.1. The caller owns the struct and
 * the buffer the answer goes into, and calls http_poll() until it is
 * done. Redirects are followed, but never from https to http.
 *
 * A connection that has delivered a whole answer is kept for a few
 * seconds in case the next request is to the same place, which for a page
 * full of pictures it usually is.
 */
#include "net.h"
#include "picture.h"

enum { H_WAIT_NET, H_NAME, H_CONNECT, H_SECURE, H_SEND, H_HEAD, H_BODY };
#define HOPS 8
#define HEAD_MOST (256 * 1024)		/* of headers, all told */

static char low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static int starts(const char *s, const char *with)
{
	while (*with)
		if (low(*s++) != *with++)
			return 0;
	return 1;
}

/* ------------------------------------------------------------------ *
 * URLs
 * ------------------------------------------------------------------ */

/* Something the other end could use to end our line and start one of its
 * own must never get into a request. */
static int url_char(char c, char *out, int room)
{
	static const char hex[] = "0123456789ABCDEF";

	if (c > ' ' && c < 127 && c != '"' && c != '<' && c != '>') {
		if (room < 2)
			return 0;
		out[0] = c;
		return 1;
	}
	if (room < 4)
		return 0;
	out[0] = '%';
	out[1] = hex[(u8)c >> 4];
	out[2] = hex[(u8)c & 15];
	return 3;
}

int url_parse(const char *s, struct url *u)
{
	const char *p, *end;
	u32 port = 0;
	int n = 0, k;

	memset(u, 0, sizeof(*u));
	while (*s == ' ')
		s++;
	if (starts(s, "https://")) {
		u->https = 1;
		s += 8;
	} else if (starts(s, "http://")) {
		s += 7;
	} else {
		return 0;
	}
	for (end = s; *end && *end != '/' && *end != '?' && *end != '#'; end++)
		;
	for (p = s; p < end; p++)		/* user:password@ */
		if (*p == '@')
			return 0;
	for (p = s; p < end && *p != ':'; p++) {
		char c = low(*p);

		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
		      c == '-' || c == '.' || c == '_') ||
		    n >= (int)sizeof(u->host) - 1)
			return 0;
		u->host[n++] = c;
	}
	if (!n)
		return 0;
	if (p < end) {
		for (p++; p < end; p++) {
			if (*p < '0' || *p > '9' || port > 65535)
				return 0;
			port = port * 10 + (u32)(*p - '0');
		}
		if (!port || port > 65535)
			return 0;
	}
	u->port = (u16)(port ? port : u->https ? 443 : 80);
	n = 0;
	if (*end != '/')
		u->path[n++] = '/';
	for (p = end; *p && *p != '#'; p++) {
		k = url_char(*p, u->path + n, URL_MAX - n);
		if (!k)
			return 0;
		n += k;
	}
	u->path[n] = '\0';
	return 1;
}

/* "a/./b/../c" is "a/c". Works on the path only, never the query. */
static void tidy_path(char *path)
{
	char *in = path, *out = path;

	while (*in && *in != '?') {
		if (in[0] == '/' && in[1] == '.' &&
		    (in[2] == '/' || !in[2] || in[2] == '?')) {
			in += 2;
			if (*in != '/')
				*out++ = '/';
		} else if (in[0] == '/' && in[1] == '.' && in[2] == '.' &&
			   (in[3] == '/' || !in[3] || in[3] == '?')) {
			in += 3;
			while (out > path && *--out != '/')
				;
			if (*in != '/')
				*out++ = '/';
		} else {
			*out++ = *in++;
		}
	}
	while (*in)
		*out++ = *in++;
	*out = '\0';
	if (!path[0])
		strcpy(path, "/");
}

/* What `ref` means on the page `base`. */
void url_join(const char *base, const char *ref, char *out, int size)
{
	static struct url u;
	static char path[URL_MAX * 2];
	const char *p;
	char port[8] = "";
	int n;

	while (*ref == ' ' || *ref == '\n' || *ref == '\t' || *ref == '\r')
		ref++;
	for (p = ref; (low(*p) >= 'a' && low(*p) <= 'z') ||
		      (p > ref && ((*p >= '0' && *p <= '9') || *p == '+' ||
				   *p == '-' || *p == '.')); p++)
		;
	if ((*p == ':' && p > ref) || !url_parse(base, &u)) {
		strzcpy(out, ref, (size_t)size);	/* already whole */
		return;
	}
	if (u.port != (u.https ? 443 : 80))
		snprintf(port, sizeof(port), ":%u", u.port);
	if (ref[0] == '/' && ref[1] == '/') {
		snprintf(out, (size_t)size, "%s%s", u.https ? "https:" :
			 "http:", ref);
		return;
	}
	if (ref[0] == '#') {
		snprintf(out, (size_t)size, "%s://%s%s%s%s",
			 u.https ? "https" : "http", u.host, port, u.path, ref);
		return;
	}
	if (ref[0] == '/') {
		strzcpy(path, ref, sizeof(path));
	} else {
		strcpy(path, u.path);
		for (n = 0; path[n] && path[n] != '?'; n++)
			;
		path[n] = '\0';
		if (*ref != '?')
			while (n && path[n - 1] != '/')
				n--;
		strzcpy(path + n, ref, sizeof(path) - (u32)n);
	}
	tidy_path(path);
	snprintf(out, (size_t)size, "%s://%s%s%s",
		 u.https ? "https" : "http", u.host, port, path);
}

/* ------------------------------------------------------------------ *
 * Asking
 * ------------------------------------------------------------------ */
static void hang_up(struct http *h);
static void begin(struct http *h);

static int fail(struct http *h, const char *why)
{
	/* A kept line that the other end had given up on. Ask again on a
	 * new one, once. */
	if (h->reused && (h->step == H_SEND || h->step == H_HEAD) &&
	    !h->headall) {
		hang_up(h);
		h->reused = 0;
		h->fresh = 1;
		begin(h);
		return h->state;
	}
	strzcpy(h->error, why && why[0] ? why : "Something went wrong.",
		sizeof(h->error));
	h->state = HTTP_FAILED;
	http_stop(h);
	return h->state;
}

/* ---- lines kept open ------------------------------------------------ */
#define IDLE_MS 8000

static struct line {
	int used, tcp, https;
	struct tls *tls;
	char host[128];
	u16 port;
	u32 ip, since;
} line[3];

static void drop_line(struct line *l)
{
	tls_close(l->tls);
	tcp_close(l->tcp);
	l->used = 0;
}

static int line_dead(const struct line *l)
{
	return tcp_state(l->tcp) != TCP_OPEN || tcp_eof(l->tcp) ||
	       (l->tls && (tls_poll(l->tls) != TLS_READY || tls_eof(l->tls)));
}

void http_tidy(void)
{
	int i;

	for (i = 0; i < 3; i++)
		if (line[i].used && (timer_ms() - line[i].since > IDLE_MS ||
				     line_dead(&line[i])))
			drop_line(&line[i]);
}

/* The answer is all here. If the line is still good, put it by. */
static void park(struct http *h)
{
	struct line *l = &line[0];
	int i;

	if (!h->keep || h->cut || h->tcp < 0)
		return;
	for (i = 1; i < 3; i++)
		if (l->used && (!line[i].used ||
				(s32)(line[i].since - l->since) < 0))
			l = &line[i];
	if (l->used)
		drop_line(l);
	l->used = 1;
	l->tcp = h->tcp;
	l->tls = h->tls;
	l->https = h->u.https;
	l->port = h->u.port;
	l->ip = h->ip;
	l->since = timer_ms();
	strcpy(l->host, h->u.host);
	h->tcp = -1;
	h->tls = NULL;
	if (line_dead(l))
		drop_line(l);
}

/* The host, the port and whether it was checked all have to match. */
static int unpark(struct http *h)
{
	int i;

	http_tidy();
	/* A form is never sent down a line that might turn out to be dead:
	 * there would be no telling whether it had arrived. */
	if (h->posting || h->fresh)
		return 0;
	for (i = 0; i < 3; i++) {
		struct line *l = &line[i];

		if (!l->used || l->https != h->u.https ||
		    l->port != h->u.port || strcmp(l->host, h->u.host) ||
		    (h->guard && ip_near(l->ip)))
			continue;
		l->used = 0;
		h->tcp = l->tcp;
		h->tls = l->tls;
		h->ip = l->ip;
		return h->reused = 1;
	}
	return 0;
}

static void begin(struct http *h);

static void hang_up(struct http *h)
{
	tls_close(h->tls);
	h->tls = NULL;
	if (h->tcp >= 0)
		tcp_close(h->tcp);
	h->tcp = -1;
	kfree(h->out);
	h->out = NULL;
}

void http_stop(struct http *h)
{
	hang_up(h);
	kfree(h->post);
	h->post = NULL;
	if (h->state == HTTP_BUSY)
		h->state = HTTP_FAILED;
}

static void begin(struct http *h)
{
	h->step = H_WAIT_NET;
#ifdef LIMITED
	/* The page around the demo gets it, over a connection of its own, and
	 * hands it in here. So there is nothing to keep secret on the way, and
	 * nothing that Orvix could check either. */
	h->plain = 1;
#endif
	h->status = 0;
	h->secure = 0;
	h->len = h->headlen = h->headall = 0;
	h->outlen = h->outpos = 0;
	h->expect = -1;
	h->chunked = h->chunk_state = 0;
	h->chunk_left = 0;
	h->bodiless = h->keep = h->reused = h->zipped = 0;
	h->location[0] = h->type[0] = h->charset[0] = h->filename[0] = '\0';
	h->deadline = timer_ms() + 20000;
	if (!url_parse(h->url, &h->u))
		fail(h, "That is not an address Orvix can open.");
}

void http_start(struct http *h, const char *url, const char *post, u8 *body,
		u32 cap)
{
	http_start_as(h, url, post, "text/html, text/plain, */*;q=0.5", body,
		      cap);
}

void http_start_as(struct http *h, const char *url, const char *post,
		   const char *accept, u8 *body, u32 cap)
{
	memset(h, 0, sizeof(*h));
	h->accept = accept;
	h->tcp = -1;
	h->body = body;
	h->cap = cap;
	strzcpy(h->url, url, sizeof(h->url));
	if (strlen(url) >= sizeof(h->url)) {
		fail(h, "That address is too long.");
		return;
	}
	if (post) {
		h->post = kmalloc(strlen(post) + 1);
		if (!h->post) {
			fail(h, "Out of memory.");
			return;
		}
		strcpy(h->post, post);
		h->posting = 1;
	}
	begin(h);
}

const char *http_doing(const struct http *h)
{
	switch (h->step) {
	case H_WAIT_NET: return "Waiting for the network";
	case H_NAME:     return "Looking up";
	case H_CONNECT:  return "Connecting to";
	case H_SECURE:   return "Checking who is at";
	case H_SEND:
	case H_HEAD:     return "Waiting for";
	default:         return "Loading from";
	}
}

static int build(struct http *h)
{
	u32 size = 700 + strlen(h->u.path) + strlen(h->u.host) +
		   (h->posting ? strlen(h->post) : 0);
	char port[8] = "";
	int n;

	h->out = kmalloc(size);
	if (!h->out)
		return 0;
	if (h->u.port != (h->u.https ? 443 : 80))
		snprintf(port, sizeof(port), ":%u", h->u.port);
	n = snprintf(h->out, size,
		     "%s %s HTTP/1.1\r\n"
		     "Host: %s%s\r\n"
		     "User-Agent: Orvix/" ORVIX_VERSION "\r\n"
		     "Accept: %s\r\n"
		     "Accept-Encoding: gzip\r\n"
		     "Connection: keep-alive\r\n",
		     h->posting ? "POST" : "GET", h->u.path, h->u.host, port,
		     h->accept);
	if (h->posting)
		n += snprintf(h->out + n, size - (u32)n,
			      "Content-Type: "
			      "application/x-www-form-urlencoded\r\n"
			      "Content-Length: %u\r\n\r\n%s",
			      strlen(h->post), h->post);
	else
		n += snprintf(h->out + n, size - (u32)n, "\r\n");
	h->outlen = (u32)n;
	return 1;
}

/* ------------------------------------------------------------------ *
 * The answer
 * ------------------------------------------------------------------ */

/* Copy a header's value up to ; or the end, lower case. */
static const char *take(const char *v, char *out, int n)
{
	int i = 0;

	while (*v == ' ' || *v == '"')
		v++;
	while (*v && *v != ';' && *v != '"' && *v != ' ') {
		if (i < n - 1)
			out[i++] = low(*v);
		v++;
	}
	out[i] = '\0';
	return v;
}

static int header(struct http *h, char *line)
{
	char *v = strchr(line, ':'), tmp[24];
	const char *p;

	if (!v)
		return 1;
	*v++ = '\0';
	while (*v == ' ' || *v == '\t')
		v++;
	if (!strcasecmp(line, "content-type")) {
		take(v, h->type, sizeof(h->type));
		p = strstr_ci(v, "charset=");
		if (p)
			take(p + 8, h->charset, sizeof(h->charset));
	} else if (!strcasecmp(line, "content-length")) {
		u32 n = 0;

		for (p = v; *p >= '0' && *p <= '9'; p++) {
			if (n > 100000000)
				return 0;
			n = n * 10 + (u32)(*p - '0');
		}
		h->expect = (s32)n;
	} else if (!strcasecmp(line, "transfer-encoding")) {
		take(v, tmp, sizeof(tmp));
		if (strcmp(tmp, "chunked"))
			return 0;
		h->chunked = 1;
	} else if (!strcasecmp(line, "content-encoding")) {
		take(v, tmp, sizeof(tmp));
		if (!strcmp(tmp, "gzip") || !strcmp(tmp, "x-gzip") ||
		    !strcmp(tmp, "deflate"))
			h->zipped = 1;
		else if (tmp[0] && strcmp(tmp, "identity"))
			return 0;
	} else if (!strcasecmp(line, "connection")) {
		if (strstr_ci(v, "close"))
			h->keep = 0;
	} else if (!strcasecmp(line, "location")) {
		strzcpy(h->location, v, sizeof(h->location));
	} else if (!strcasecmp(line, "content-disposition")) {
		p = strstr_ci(v, "filename=");
		if (p) {
			int i = 0;

			p += 9;
			if (*p == '"')
				p++;
			for (; *p && *p != '"' && *p != ';' &&
			     i < FS_NAME_MAX - 1; p++)
				h->filename[i++] = *p;
			h->filename[i] = '\0';
		}
		if (strstr_ci(v, "attachment") && !h->filename[0])
			strcpy(h->filename, "download");
	}
	return 1;
}

/* One line of the headers is in h->head. The empty one is the last, and
 * brings 1; nonsense brings -1. */
static int head_line(struct http *h)
{
	char *l = h->head;
	u32 n = h->headlen;

	while (n && (l[n - 1] == '\n' || l[n - 1] == '\r'))
		n--;
	l[n] = '\0';
	h->headlen = 0;
	if (!h->status) {
		if (!starts(l, "http/1."))
			return -1;
		h->status = atoi(l + 9);
		h->keep = l[7] == '1';
		return h->status >= 100 ? 0 : -1;
	}
	if (n)
		return header(h, l) ? 0 : -1;
	if (h->status < 200) {		/* "carry on": there is more */
		h->status = 0;
		return 0;
	}
	if (h->chunked)
		h->expect = -1;
	h->bodiless = h->status == 204 || h->status == 304;
	return 1;
}

/* Take the chunk sizes out of what just arrived at body + from, in place.
 * Returns 0 if it is nonsense. chunk_state: 0 size, 1 rest of that line,
 * 2 data, 3 the line end after it, 4 trailer, 5 finished. */
static int dechunk(struct http *h, u32 from, u32 n)
{
	u8 *in = h->body + from, *out = in, *end = in + n;

	while (in < end && h->chunk_state != 5) {
		u8 c = *in;

		if (h->chunk_state == 2) {
			u32 k = (u32)(end - in);

			if (k > h->chunk_left)
				k = h->chunk_left;
			memmove(out, in, k);
			out += k;
			in += k;
			h->chunk_left -= k;
			if (!h->chunk_left)
				h->chunk_state = 3;
			continue;
		}
		in++;
		if (h->chunk_state == 3) {
			if (c == '\n')
				h->chunk_state = 0;
			else if (c != '\r')
				return 0;
		} else if (h->chunk_state == 4) {
			/* chunk_left counts what is on the line */
			if (c == '\n') {
				if (!h->chunk_left)
					h->chunk_state = 5;
				h->chunk_left = 0;
			} else if (c != '\r') {
				h->chunk_left++;
			}
		} else if (c == '\n') {
			h->chunk_state = h->chunk_left ? 2 : 4;
		} else if (h->chunk_state == 0) {
			char l = low((char)c);

			if (c >= '0' && c <= '9')
				h->chunk_left = h->chunk_left * 16 + c - '0';
			else if (l >= 'a' && l <= 'f')
				h->chunk_left = h->chunk_left * 16 +
						(u32)(l - 'a' + 10);
			else if (c == ';' || c == ' ' || c == '\r')
				h->chunk_state = 1;
			else
				return 0;
			if (h->chunk_left > 100000000)
				return 0;
		}
	}
	h->len = from + (u32)(out - (h->body + from));
	return 1;
}

static int got_all(const struct http *h)
{
	return h->bodiless || h->chunk_state == 5 ||
	       (h->expect >= 0 && h->len >= (u32)h->expect);
}

/* The body, where it is. What there is of a broken one is still worth
 * having, as long as it is said to be broken. */
static int unzip(struct http *h)
{
	u32 n = h->len;
	u8 *t = big_alloc(n);
	int r;

	if (!t)
		return 0;
	memcpy(t, h->body, n);
	r = gunzip(t, n, h->body, h->cap - 1, &h->len);
	big_free(t, n);
	if (r == 2)
		h->cut = 2;
	return r || (h->cut && h->len);
}

static int finish(struct http *h)
{
	static char next[URL_MAX];
	int was = h->u.https;

	if ((h->status == 301 || h->status == 302 || h->status == 303 ||
	     h->status == 307 || h->status == 308) && h->location[0]) {
		struct url *u = &h->u;

		if (++h->hops > HOPS)
			return fail(h, "The site keeps sending Orvix "
				       "somewhere else.");
		url_join(h->url, h->location, next, sizeof(next));
		if (got_all(h))
			park(h);
		hang_up(h);
		if (!url_parse(next, u))
			return fail(h, "The site points to an address Orvix "
				       "cannot open.");
		if (was && !u->https)
			return fail(h, "The site sends you on without "
				       "encryption. Orvix stopped there.");
		if (h->status < 307)
			h->posting = 0;
		if (!ip_near(h->ip))
			h->guard = 1;
		strzcpy(h->url, next, sizeof(h->url));
		begin(h);
		return h->state;
	}
	h->secure = h->u.https && !h->plain;
	if (got_all(h))
		park(h);
	if (h->zipped && h->len && !unzip(h))
		return fail(h, "What the site sent was damaged on the way.");
	if (h->len < h->cap)
		h->body[h->len] = '\0';
	h->state = HTTP_DONE;
	http_stop(h);
	return h->state;
}

static int stream_recv(struct http *h, void *p, u32 n)
{
	return h->tls ? tls_recv(h->tls, p, n) : tcp_recv(h->tcp, p, n);
}

static int read_some(struct http *h)
{
	int n;
	char c;

	if (h->step == H_HEAD) {
		/* A byte at a time, so that not one of the body is taken
		 * with the headers. They are all in memory already. What
		 * does not fit of a line is dropped: some sites say more
		 * about what their page may do than there is page, in lines
		 * of many thousands of letters that Orvix has no use for. */
		while ((n = stream_recv(h, &c, 1)) == 1) {
			if (++h->headall > HEAD_MOST) {
				fail(h, "The site's answer began with more "
					"than Orvix will read.");
				return 0;
			}
			if (h->headlen < sizeof(h->head) - 1)
				h->head[h->headlen++] = c;
			if (c != '\n')
				continue;
			n = head_line(h);
			if (n < 0) {
				fail(h, "The site's answer made no sense "
					"(its headers).");
				return 0;
			}
			if (n) {
				h->step = H_BODY;
				break;
			}
		}
		if (h->step == H_HEAD)
			return 0;
	}
	if (h->step == H_BODY && !got_all(h)) {
		u32 room = h->cap - 1 - h->len, at = h->len;

		if (!room) {
			h->cut = 2;
			finish(h);
			return 0;
		}
		if (h->expect >= 0 && room > (u32)h->expect - h->len)
			room = (u32)h->expect - h->len;
		n = stream_recv(h, h->body + at, room);
		h->len += (u32)n;
		if (n && h->chunked && !dechunk(h, at, (u32)n)) {
			fail(h, "The site's answer made no sense (its "
				"pieces).");
			return 0;
		}
		return n > 0;
	}
	return 0;
}

static u16 port_of(const struct http *h)
{
	return h->plain && h->u.https && h->u.port == 443 ? 80 : h->u.port;
}

int http_poll(struct http *h)
{
	int r;

	if (h->state != HTTP_BUSY)
		return h->state;
	if ((s32)(timer_ms() - h->deadline) >= 0) {
		if (h->step == H_BODY && h->len) {
			h->cut = 1;
			return finish(h);
		}
		if (h->step == H_WAIT_NET) {
			char b[96];

			snprintf(b, sizeof(b), "There is no network: %s.",
				 net_state_text());
			return fail(h, b);
		}
		return fail(h, "The site took too long to answer.");
	}

	switch (h->step) {
	case H_WAIT_NET:
		if (net_state() < NET_ASKING) {
			h->deadline = timer_ms();
			break;
		}
		if (net_state() != NET_UP)
			break;
		h->step = H_NAME;
		if (!unpark(h))
			break;
		if (!build(h))
			return fail(h, "Out of memory.");
		h->step = H_SEND;
		break;
	case H_NAME:
		r = dns_lookup(h->u.host, &h->ip);
		if (r < 0)
			return fail(h, "There is no site with that name.");
		if (!r)
			break;
		/* What a name stands for is up to whoever owns it, so it is
		 * the address that counts, and this is the one that will be
		 * used. */
		if (h->guard && ip_near(h->ip)) {
			h->blocked = 1;
			return fail(h, "A page from the internet wants "
				       "something from your own network.");
		}
		h->tcp = tcp_open(h->ip, port_of(h));
		if (h->tcp < 0) {		/* use one that is only kept */
			for (r = 0; r < 3; r++)
				if (line[r].used)
					drop_line(&line[r]);
			h->tcp = tcp_open(h->ip, port_of(h));
		}
		if (h->tcp < 0)
			return fail(h, "Too many connections are open.");
		h->step = H_CONNECT;
		break;
	case H_CONNECT:
		if (tcp_state(h->tcp) == TCP_FAILED)
			return fail(h, tcp_error(h->tcp));
		if (tcp_state(h->tcp) != TCP_OPEN)
			break;
		if (h->u.https && !h->plain) {
			h->tls = tls_open(h->tcp, h->u.host);
			if (!h->tls)
				return fail(h, "Out of memory.");
			h->step = H_SECURE;
			break;
		}
		/* fall through */
	case H_SECURE:
		if (h->tls) {
			r = tls_poll(h->tls);
			if (r == TLS_FAILED)
				return fail(h, tls_error(h->tls));
			if (r != TLS_READY)
				break;
		}
		if (!build(h))
			return fail(h, "Out of memory.");
		h->step = H_SEND;
		h->deadline = timer_ms() + 30000;
		/* fall through */
	case H_SEND:
		if (tcp_state(h->tcp) == TCP_FAILED)
			return fail(h, tcp_error(h->tcp));
		r = h->tls ? tls_send(h->tls, h->out + h->outpos,
				      h->outlen - h->outpos)
			   : tcp_send(h->tcp, h->out + h->outpos,
				      h->outlen - h->outpos);
		h->outpos += (u32)r;
		if (h->outpos >= h->outlen)
			h->step = H_HEAD;
		break;
	default:
		/* Not so long at once that the desktop stops answering. */
		for (r = 0; r < 24 && read_some(h); r++)
			h->deadline = timer_ms() + 30000;
		if (h->state != HTTP_BUSY)
			break;
		if (h->step == H_BODY && got_all(h))
			return finish(h);
		if (r)
			break;
		if (h->tls && tls_poll(h->tls) == TLS_FAILED)
			return fail(h, tls_error(h->tls));
		if ((h->tls && tls_eof(h->tls)) || tcp_eof(h->tcp)) {
			if (h->step == H_HEAD)
				return fail(h, "The site hung up without "
					       "answering.");
			/* Without a length, hanging up is how the end is
			 * shown; over TLS it has to say goodbye as well,
			 * or anybody could cut the page short. */
			h->cut = h->expect >= 0 || h->chunked ||
				 (h->tls && !tls_eof(h->tls));
			return finish(h);
		}
	}
	return h->state;
}
