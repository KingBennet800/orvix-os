/* Orvix OS - the web browser
 *
 * A window around http.c and html.c. The page being read stays on screen
 * until the next one has arrived, so there are two buffers and they
 * change places.
 *
 * Pages the browser writes itself (the start page, what went wrong, what
 * was downloaded) are HTML like any other. Links in those, and only in
 * those, may begin with "orvix:" and make the browser do something.
 */
#include "gui.h"
#include "net.h"
#include "html.h"
#include "picture.h"
#include "pdf.h"
#include "files.h"
#include "notes.h"
#include "lock.h"

#ifdef LIMITED
#define NOTE_H  32			/* that this one is limited */
#else
#define NOTE_H  0
#endif
#define TOOLS_H 48
#define BAR_H   (TOOLS_H + NOTE_H)
#define FOOT_H  28
#define PAD     22
#define HIST    24
#define BODY_MAX body_max()		/* a page or a file, unpacked */
#define PICS    96			/* on one page */
#define FETCHES 3			/* at one time */
#ifdef LIMITED
#define SEARCH  "https://en.wikipedia.org/w/index.php"
#define SEARCH_Q "search"
#else
#define SEARCH  "https://html.duckduckgo.com/html/"
#define SEARCH_Q "q"
#endif

enum { FROM_US, FROM_FILE, FROM_WEB };		/* whose page it is */
enum { GO_NEW, GO_HIST };

struct page_mem {
	u8 *p;
	u32 n;
};

struct fetch {
	struct http h;
	struct page_mem mem;
	struct pic *pic;		/* NULL when there is nothing on */
};

struct browser {
	struct http h;
	int loading, step, how, back_to;
	int shown_kb;
	struct page_mem body, spare;	/* on screen; being filled */
	struct page_mem tree;
	u32 body_n;
	struct doc doc;
	int laid_w, scroll, at, hover, typing;
	char url[URL_MAX];		/* of what is on screen */
	int from, secure;
	int near;			/* the site is on this network */
	int outside, sent;		/* a page wants the next one, and
					 * not the person looking at it: 1 a
					 * link, 2 a form. And the last one */
	int held;			/* our page, about one of those */
	char want[URL_MAX];		/* of what is being loaded */
	char addr[URL_MAX];
	int editing, caret, all;
	int grab;			/* the scroll bar */
	char note[128];
	char save_as[FS_NAME_MAX];	/* a download, in body */
	char gen[7000];
	struct {
		char url[URL_MAX];
		int scroll, guard;
	} hist[HIST];
	int nhist, hat;
	int tell;			/* it came from a site, whoever wrote
					 * the page that says so */
	struct pic pic[PICS];
	int npic;
	u32 pic_used, pic_max;		/* bytes of pixels */
	int relay;			/* a size turned out different */
	int aim;			/* where going back wants to be, once
					 * the page is long enough */
	u32 laid_at;
	struct fetch fetch[FETCHES];
};

static struct browser *B;		/* there is one */
static struct window *BW;

static void go(const char *url, const char *post, int how);

/* ------------------------------------------------------------------ *
 * Memory: big, so it comes straight from the page allocator, and as much
 * as there is up to what is useful.
 * ------------------------------------------------------------------ */
/* 2 MB does for a page. A PDF can be a lot more than that, so where there is
 * plenty of memory there is more, up to what the volume could hold. */
static u32 body_max(void)
{
	u32 kb = mem_free_kb(), mb = 2;

	while (mb < 16 && kb / 1024 >= mb * 20)
		mb *= 2;
	return mb * 1024 * 1024;
}

static int mem_get(struct page_mem *m, u32 want, u32 least)
{
	if (m->p)
		return 1;
	for (; want >= least; want /= 2) {
		m->p = palloc_contig(want / 4096);
		if (m->p) {
			m->n = want;
			return 1;
		}
	}
	return 0;
}

static void mem_drop(struct page_mem *m)
{
	if (m->p)
		pfree_contig(m->p, m->n / 4096);
	m->p = NULL;
}

/* ------------------------------------------------------------------ *
 * Showing things
 * ------------------------------------------------------------------ */
static int view_h(void) { return BW->h - BAR_H - FOOT_H; }

static void clamp_scroll(void)
{
	int max = B->doc.height + 40 - view_h();

	if (B->scroll > max)
		B->scroll = max;
	if (B->scroll < 0)
		B->scroll = 0;
}

static int column(void)
{
	int w = BW->w - PAD * 2 - SCROLLBAR_W;

	/* Lines longer than this are hard to find the start of again. */
	return w > 860 ? 860 : w;
}

static void lay_out(void)
{
	int w = column(), off = 0, y;
	const char *mark = NULL;

	if (w == B->laid_w)
		return;
	/* Whatever is being read stays where it is, whatever happens to
	 * the page above it. */
	if (B->laid_w && B->scroll > 0)
		mark = doc_mark(&B->doc, B->scroll, &off);
	doc_layout(&B->doc, w);
	B->laid_w = w;
	B->laid_at = timer_ms();
	B->relay = 0;
	y = mark ? doc_find(&B->doc, mark) : -1;
	if (B->aim)
		B->scroll = B->aim;
	else if (y >= 0)
		B->scroll = y - off;
	clamp_scroll();
}

static void to_fragment(const char *url)
{
	const char *p = strchr(url, '#');
	int y;

	if (!p || !p[1])
		return;
	lay_out();
	y = doc_anchor(&B->doc, p + 1);
	if (y >= 0)
		B->scroll = y;
	clamp_scroll();
}

/* Some sites put a long menu first, and a link in front of it for people who
 * cannot see that it is one: "Jump to content". Here the menu is all there is
 * to see, so that link is taken for you. The menu is above. */
static void skip_menu(void)
{
	struct node *n = doc_foc(&B->doc, 1);
	char to[80];
	int y;

	if (!n || n->field || !doc_attr(n, "href", to, sizeof(to)) ||
	    to[0] != '#' || !to[1])
		return;
	y = doc_anchor(&B->doc, to + 1);
	if (y > view_h())
		B->scroll = y;
	clamp_scroll();
}

static void remember(const char *url)
{
	int i;

	if (B->nhist)
		B->hist[B->hat].scroll = B->scroll;
	if (B->nhist && !strcmp(B->hist[B->hat].url, url)) {
		B->hist[B->hat].guard = 0;
		return;
	}
	B->nhist = B->nhist ? B->hat + 1 : 0;
	if (B->nhist == HIST) {
		for (i = 1; i < HIST; i++)
			B->hist[i - 1] = B->hist[i];
		B->nhist--;
	}
	B->hat = B->nhist++;
	strzcpy(B->hist[B->hat].url, url, URL_MAX);
	B->hist[B->hat].scroll = B->hist[B->hat].guard = 0;
}

/* ------------------------------------------------------------------ *
 * Pictures
 *
 * They come after the page, the ones nearest to what is being looked at
 * first, and only from a little way beyond it. When there are more than
 * there is memory for, the farthest are let go and fetched again if they
 * are wanted.
 * ------------------------------------------------------------------ */
static void pic_free(struct pic *p)
{
	if (p->px) {
		big_free(p->px, (u32)p->pw * (u32)p->ph * 4);
		B->pic_used -= (u32)p->pw * (u32)p->ph * 4;
	}
	p->px = NULL;
}

/* Hang up, and leave the ones that were on their way for later. */
static void pics_pause(void)
{
	int i;

	for (i = 0; i < FETCHES; i++) {
		struct fetch *f = &B->fetch[i];

		http_stop(&f->h);
		if (f->pic)
			f->pic->state = PIC_WAIT;
		f->pic = NULL;
		mem_drop(&f->mem);
	}
}

static void pics_drop(void)
{
	int i;

	pics_pause();
	for (i = 0; i < B->npic; i++)
		pic_free(&B->pic[i]);
	B->npic = 0;
	B->relay = 0;
}

static void pics_add(struct node *n)
{
	struct pic *p = &B->pic[B->npic];
	char src[URL_MAX];

	if (B->npic >= PICS || !doc_pic_src(n, src, sizeof(src)))
		return;
	memset(p, 0, sizeof(*p));
	p->node = n;
	n->pic = p;
	B->npic++;
}

/* How far a picture is from being seen. */
static int pic_away(const struct pic *p)
{
	int top = B->scroll, end = top + view_h(), w, h;

	if (!doc_pic_box(p->node, column(), &w, &h))
		h = 0;
	return p->y > end ? p->y - end : p->y + h < top ? top - p->y - h : 0;
}

/* Make room for some pixels. */
static int pics_room(u32 bytes)
{
	int i, far;

	while (B->pic_used + bytes > B->pic_max) {
		struct pic *out = NULL;

		for (far = view_h() * 2, i = 0; i < B->npic; i++) {
			struct pic *p = &B->pic[i];

			if (p->px && pic_away(p) > far) {
				far = pic_away(p);
				out = p;
			}
		}
		if (!out)
			return 0;
		pic_free(out);
		out->state = PIC_WAIT;
	}
	return 1;
}

/* A length on the page in the display's own pixels. */
static int real(int n) { return n * fb_scale() / 100; }

static void pic_got(struct pic *p, const u8 *d, u32 n)
{
	int w = 0, h = 0, w2, h2, had, tw, th, alpha;
	u32 *px = NULL, size = 0;

	had = doc_pic_box(p->node, column(), &w, &h);
	p->state = PIC_BAD;
	if (pic_size(d, n, &p->nw, &p->nh)) {
		p->state = PIC_READY;
		doc_pic_box(p->node, column(), &w2, &h2);
		/* As many pixels as will be seen, and no more than it has. */
		tw = real(w2) < p->nw ? real(w2) : p->nw;
		th = tw * p->nh / p->nw;
		if (real(h2) < th) {
			th = real(h2);
			tw = th * p->nw / p->nh;
		}
		tw = tw < 1 ? 1 : tw;
		th = th < 1 ? 1 : th;
		size = (u32)tw * (u32)th * 4;
		if (pics_room(size))
			px = big_alloc(size);
		if (px && pic_decode(d, n, px, tw, th, &alpha)) {
			p->px = px;
			p->pw = tw;
			p->ph = th;
			p->alpha = (u8)alpha;
			B->pic_used += size;
		} else {
			if (px)
				big_free(px, size);
			p->state = PIC_BAD;
		}
	}
	if (doc_pic_box(p->node, column(), &w2, &h2) != had ||
	    (had && (w != w2 || h != h2)))
		B->relay = 1;
	gui_damage_body(BW);
}

static const char *base(void);
static void resolve(const char *ref, char *out);
static int allowed(const char *url);

/* What a page out on the internet asks for must be out there too. A router
 * or a printer at home trusts whoever can reach it, and this machine can:
 * without this, any page could give them orders by way of a picture, a link
 * or a form. */
static int foreign(void)
{
	return B->from == FROM_FILE || B->held ||
	       (B->from == FROM_WEB && !B->near);
}

static void pic_start(struct pic *p)
{
	static char src[URL_MAX], url[URL_MAX];
	struct fetch *f = NULL;
	struct fs_file *file;
	int i;

	doc_pic_src(p->node, src, sizeof(src));
	if (!strcmp(src, "orvix:body") && B->from == FROM_US) {
		pic_got(p, B->body.p, B->body_n);
		return;
	}
	resolve(src, url);
	if (!allowed(url)) {
		p->state = PIC_BAD;
		B->relay = 1;
		return;
	}
	if (!strncmp(url, "file:", 5)) {
		file = fs_find(url + 5);
		if (file) {
			pic_got(p, (const u8 *)file->data, file->size);
		} else {
			p->state = PIC_BAD;
			B->relay = 1;
		}
		return;
	}
	/* A page that was private should not ask for its pictures out loud. */
	if (B->secure && !strncmp(url, "http://", 7) &&
	    strlen(url) < URL_MAX - 1) {
		memmove(url + 5, url + 4, strlen(url + 4) + 1);
		url[4] = 's';
	}
	for (i = 0; i < FETCHES; i++)
		if (!B->fetch[i].pic)
			f = &B->fetch[i];
	if (!f || !mem_get(&f->mem, 4 * 1024 * 1024, 128 * 1024))
		return;
	f->pic = p;
	p->state = PIC_BUSY;
	http_start_as(&f->h, url, NULL, "image/webp, image/png, image/jpeg, "
		      "image/gif, image/svg+xml, image/*;q=0.5", f->mem.p, f->mem.n);
	f->h.guard = foreign();
}

/* What to fetch next, if anything is near enough. */
static struct pic *pics_next(void)
{
	struct pic *best = NULL;
	int i, far = view_h() * 2;

	for (i = 0; i < B->npic; i++) {
		struct pic *p = &B->pic[i];

		if (p->state == PIC_WAIT && p->laid && pic_away(p) < far) {
			best = p;
			far = pic_away(p);
		}
	}
	return best;
}

static int pics_busy(void)
{
	int i, n = 0;

	for (i = 0; i < FETCHES; i++)
		n += B->fetch[i].pic != NULL;
	return n;
}

static void pics_tick(void)
{
	struct pic *p;
	int i, busy, was = pics_busy();

	for (i = 0; i < FETCHES; i++) {
		struct fetch *f = &B->fetch[i];

		if (!f->pic || http_poll(&f->h) == HTTP_BUSY)
			continue;
		p = f->pic;
		f->pic = NULL;
		if (f->h.state == HTTP_DONE && f->h.status < 400) {
			pic_got(p, f->h.body, f->h.len);
		} else {
			p->state = PIC_BAD;
			B->relay = 1;
		}
		break;			/* one at a time: decoding is work */
	}
	if (pics_busy() < FETCHES) {
		p = pics_next();
		if (p)
			pic_start(p);
	}
	busy = pics_busy();
	/* Not for every one of them, or the page would never sit still. */
	if (B->relay && (!busy || timer_ms() - B->laid_at > 300)) {
		B->laid_w = B->laid_w ? -1 : 0;
		lay_out();
		gui_damage_body(BW);
	}
	if (busy != was)
		gui_damage(BW->x, BW->y + BW->h - FOOT_H, BW->w, FOOT_H);
	if (!busy && !pics_next())
		for (i = 0; i < FETCHES; i++)
			mem_drop(&B->fetch[i].mem);
	BW->tick_ms = busy || pics_next() || B->relay ? 10 : B->npic ? 150 : 0;
}

static void show(const char *src, u32 n, int plain, const char *charset,
		 const char *url, int from, int secure)
{
	int back = B->scroll;

	pics_drop();
	doc_parse(&B->doc, B->tree.p, B->tree.n, src, n, plain, charset);
	if (B->how == GO_NEW) {
		remember(url);
	} else if (B->back_to >= 0 && B->back_to < B->nhist) {
		if (B->back_to != B->hat)
			B->hist[B->hat].scroll = back;
		B->hat = B->back_to;
	}
	if (url != B->url)
		strzcpy(B->url, url, URL_MAX);
	B->from = from;
	B->secure = secure;
	B->tell = from == FROM_WEB;
	B->held = 0;
	B->laid_w = 0;
	if (!plain)
		doc_pics(&B->doc, pics_add);
	/* A share of what is free now, so that other windows still open. */
	B->pic_max = mem_free_kb() / 3 * 1024;
	if (B->pic_max > 64u * 1024 * 1024)
		B->pic_max = 64u * 1024 * 1024;
	B->at = B->hover = B->typing = 0;
	B->scroll = B->aim = 0;
	B->loading = 0;
	if (!B->editing)
		strzcpy(B->addr, B->url, URL_MAX);
	lay_out();
	if (B->how == GO_HIST) {
		B->scroll = B->aim = B->hist[B->hat].scroll;
		clamp_scroll();
	} else if (from == FROM_WEB && !strchr(B->url, '#')) {
		skip_menu();
	} else {
		to_fragment(B->url);
	}
	B->note[0] = '\0';
	if (B->doc.odd)
		snprintf(B->note, sizeof(B->note),
			 "%d characters have no letters here and show as ?",
			 B->doc.odd);
	if (B->doc.full)
		strcpy(B->note, "This page is too big. The end is missing.");
	BW->tick_ms = B->npic ? 10 : 0;
	gui_damage_body(BW);
}

/* Text into a page of our own, made harmless. */
static int esc(char *out, int size, int n, const char *s)
{
	for (; *s && n < size - 8; s++) {
		if (*s == '<' || *s == '>' || *s == '&' || *s == '"')
			n += snprintf(out + n, (size_t)(size - n), "&#%d;",
				      *s);
		else
			out[n++] = *s;
	}
	out[n] = '\0';
	return n;
}

static int put(int n, const char *s)
{
	int l = (int)strlen(s);

	if (n + l >= (int)sizeof(B->gen))
		return n;
	strcpy(B->gen + n, s);
	return n + l;
}

static void show_own(int n, const char *url)
{
	show(B->gen, (u32)n, 0, "utf-8", url, FROM_US, 0);
}

static void page_start(void)
{
	int n = 0, i, k = 0;
	char a[20];

	n = put(n, "<title>Orvix Browser (Beta)</title>"
		   "<h1>Orvix Browser <small>Beta</small></h1>"
		   "<form action='" SEARCH "'><input name=" SEARCH_Q
		   " size=36 placeholder='Search "
#ifdef LIMITED
		   "Wikipedia"
#else
		   "the web"
#endif
		   "'> <input type=submit value=Search></form><p><small>");
#ifdef LIMITED
	(void)a;
	n = put(n, net_state() == NET_UP ? "Connected, through the web page "
		   "this demo is in" : "No network yet");
	n = put(n, ".</small><h3>This demo is limited</h3><p>A few sites open "
		"here, and no others: a web page cannot go anywhere it likes. "
		"It cannot send forms or sign in either. <b>Install Orvix</b> "
		"and its browser goes to any site by itself."
		"<h3>What opens</h3><ul>"
		"<li><a href='https://en.wikipedia.org/wiki/Main_Page'>"
		"Wikipedia</a>, in any language"
		"<li><a href='https://en.wikipedia.org/wiki/Operating_system'>"
		"What an operating system is</a>, for one"
		"<li><a href='https://bennettholland.com/'>bennettholland.com"
		"</a>, where Orvix is from"
		"<li><a href='https://example.com/'>example.com</a></ul>");
#else
	if (net_state() == NET_UP) {
		ip_text(net_ip(), a, sizeof(a));
		n = put(n, "Connected. This computer is ");
		n = put(n, a);
	} else {
		n = put(n, "No network yet: ");
		n = put(n, net_state_text());
	}
	n = put(n, ". Searches go to DuckDuckGo.</small>"
		"<h3>Sites that are mostly words</h3><ul>"
		"<li><a href='https://en.wikipedia.org/wiki/Main_Page'>"
		"Wikipedia</a>"
		"<li><a href='https://news.ycombinator.com/'>Hacker News</a>"
		"<li><a href='https://text.npr.org/'>NPR, text only</a>"
		"<li><a href='https://lite.cnn.com/'>CNN Lite</a>"
		"<li><a href='https://example.com/'>example.com</a></ul>");
#endif
	for (i = 0; i < fs_count() && k < 20; i++) {
		const char *f = fs_at(i)->name;
		int l = (int)strlen(f);

		if (l < 6 || strcasecmp(f + l - 5, ".html") || fs_in_trash(f))
			continue;
		n = put(n, k++ ? "<li>" : "<h3>Pages on this volume</h3>"
					  "<ul><li>");
		n = put(n, "<a href=\"file:");
		n = esc(B->gen, sizeof(B->gen), n, f);
		n = put(n, "\">");
		n = esc(B->gen, sizeof(B->gen), n, fs_base(f));
		n = put(n, "</a>");
	}
	if (k)
		n = put(n, "</ul>");
	n = put(n, "<h3>What to expect</h3><p>Pages are set in the desktop's "
		"own type from their HTML, with their pictures (PNG, JPEG, "
		"WebP, GIF, SVG and more), and PDFs open in Preview. There is "
		"no CSS and no JavaScript, so sites that are really programs "
		"will come out empty. Links, tables, lists and forms work. "
		"It is a beta: some pages will look wrong.<p>Keys: "
		"<b>Tab</b> moves through links, <b>Enter</b> opens one, "
		"<b>Backspace</b> goes back, <b>Ctrl-L</b> is the address, "
		"<b>Ctrl-R</b> loads again.");
	show_own(n, "about:start");
}

static void page_error(const char *url, const char *why)
{
	int n;

	n = put(0, "<title>Not loaded</title><h2>This page did not load</h2>"
		   "<p>");
	n = esc(B->gen, sizeof(B->gen), n, why);
	n = put(n, "<p><small>");
	n = esc(B->gen, sizeof(B->gen), n, url);
	n = put(n, "</small><p><a href=\"");
	n = esc(B->gen, sizeof(B->gen), n, url);
	n = put(n, "\">Try again</a>");
	if (!strncmp(url, "https://", 8) && strstr_ci(why, "refused")) {
		n = put(n, "<p><a href=\"http://");
		n = esc(B->gen, sizeof(B->gen), n, url + 8);
		n = put(n, "\">Try without encryption</a><br><small>Anyone on "
			   "the way can read it, and change it.</small>");
	}
	show_own(n, url);
}

static void page_blocked(const char *url)
{
	int n;

	n = put(0, "<title>Stopped</title><h2>This leads into your own "
		   "network</h2><p>A page from the internet is sending you "
		   "to something at home, such as a router or a printer:"
		   "<p><b>");
	n = esc(B->gen, sizeof(B->gen), n, url);
	n = put(n, "</b><p>That is how a bad page would try to change their "
		   "settings. If you did not expect this, go back.<p>"
		   "<a href='orvix:back'>Go back</a>");
	/* Never for what a page has filled in itself. */
	if (B->sent != 2) {
		n = put(n, " &nbsp; <a href=\"");
		n = esc(B->gen, sizeof(B->gen), n, url);
		n = put(n, "\">Open it anyway</a>");
	}
	show_own(n, url);
	B->hist[B->hat].guard = 1;
}

static int ends(const char *s, const char *with)
{
	int a = (int)strlen(s), b = (int)strlen(with);

	return a >= b && !strcasecmp(s + a - b, with);
}

/* A name for a download that the volume will take and does not have. */
static void pick_name(const struct http *h)
{
	const char *p = h->filename, *q;
	char base[FS_NAME_MAX];
	int n = 0;

	if (!*p) {
		for (p = q = h->u.path; *q && *q != '?'; q++)
			if (*q == '/')
				p = q + 1;
	}
	for (; *p && *p != '?' && n < 60; p++) {
		char c = *p;

		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
		    (c >= '0' && c <= '9') || c == '-' || c == '_' ||
		    (c == '.' && n))
			base[n++] = c;
	}
	base[n] = '\0';
	snprintf(B->save_as, FS_NAME_MAX, "Downloads/%s",
		 n ? base : "download");
	fs_free_name(B->save_as);
}

#define KEEP "<a href='orvix:save'>Save to Downloads</a> &nbsp; " \
	     "<a href='orvix:saveas'>Save somewhere else</a>"

static void page_download(const char *url)
{
	char b[64];
	int n;

	n = put(0, "<title>Download</title><h2>");
	n = esc(B->gen, sizeof(B->gen), n, fs_base(B->save_as));
	n = put(n, "</h2><p>");
	snprintf(b, sizeof(b), "%u bytes, ", B->body_n);
	n = put(n, b);
	n = put(n, is_pdf(B->body.p, B->body_n) ? "a PDF" :
		   B->h.type[0] ? B->h.type : "of no stated type");
	n = put(n, ". ");
	if (B->h.cut) {
		n = put(n, "<p><b>It is not complete.</b> Either the "
			   "connection broke or it is bigger than the browser "
			   "can hold (");
		snprintf(b, sizeof(b), "%u KB).", B->body.n / 1024);
		n = put(n, b);
	} else {
		n = put(n, "It is in memory, and nothing has been kept yet."
			   "<p>");
		if (is_pdf(B->body.p, B->body_n))
			n = put(n, "<a href='orvix:preview'>Open in Preview"
				   "</a><p>");
		n = put(n, KEEP);
	}
	if (!B->secure)
		n = put(n, "<p><small>It came without encryption, so it may "
			   "have been changed on the way.</small>");
	show_own(n, url);
}

/* A picture on its own. */
static void page_picture(const char *url, const char *name, int keep)
{
	char b[96];
	int w, h, n;

	pic_size(B->body.p, B->body_n, &w, &h);
	n = put(0, "<title>");
	n = esc(B->gen, sizeof(B->gen), n, name);
	n = put(n, "</title><p><img src='orvix:body' alt='This picture is "
		   "damaged, or too big to show.'><p><b>");
	n = esc(B->gen, sizeof(B->gen), n, name);
	snprintf(b, sizeof(b), "</b><br><small>%d by %d, %u KB</small>", w, h,
		 (B->body_n + 1023) / 1024);
	n = put(n, b);
	if (keep)
		n = put(n, "<p><a href='orvix:preview'>Open in Preview</a>"
			   "<p>" KEEP);
	show_own(n, url);
}

/* It is here, but whoever wanted it is looking at something else. */
static void has_come(void)
{
	if (win_front() != BW || lock_on())
		gui_notice("Download finished", fs_base(B->save_as),
			   NOTE_PLAIN, ":Browser");
}

static int is_page(const struct http *h)
{
	const char *t = h->type;

	return !strcmp(t, "text/html") || !strcmp(t, "application/xhtml+xml");
}

static int is_words(const struct http *h)
{
	const char *t = h->type;

	return !strncmp(t, "text/", 5) || strstr_ci(t, "json") ||
	       strstr_ci(t, "xml") || strstr_ci(t, "javascript");
}

static void arrived(void)
{
	struct http *h = &B->h;
	struct page_mem m = B->body;
	char why[96];
	int page, words, w, hh;

	if (h->status >= 400 && !h->len) {
		snprintf(why, sizeof(why), "The site answered with error %d "
			 "and nothing else.", h->status);
		page_error(h->url, why);
		return;
	}
	B->body = B->spare;
	B->spare = m;
	B->body_n = h->len;
	B->secure = h->secure;
	B->near = ip_near(h->ip);
	page = is_page(h);
	words = is_words(h);
	if (!h->type[0]) {
		u32 i;

		for (i = 0; i < h->len && i < 200 && h->body[i] <= ' '; i++)
			;
		page = i < h->len && h->body[i] == '<';
		words = 1;
		for (i = 0; i < h->len && i < 500; i++)
			if (h->body[i] < 9)
				words = 0;
	}
	if (h->filename[0] || ends(h->u.path, ".opk"))
		page = words = 0;
	/* The part after # is for us, so no redirect can carry it. */
	if (strchr(B->want, '#') && !strchr(h->url, '#') &&
	    strlen(h->url) + strlen(strchr(B->want, '#')) < URL_MAX)
		strcpy(h->url + strlen(h->url), strchr(B->want, '#'));
	if (!page && !h->filename[0] &&
	    pic_size(B->body.p, B->body_n, &w, &hh)) {
		int sec = h->secure;

		pick_name(h);
		page_picture(h->url, fs_base(B->save_as), !h->cut);
		has_come();
		B->secure = sec;
		B->tell = 1;
	} else if (page || words) {
		show((char *)B->body.p, B->body_n, !page, h->charset, h->url,
		     FROM_WEB, h->secure);
		if (h->cut)
			strcpy(B->note, h->cut == 2 ? "This page is too big. "
						      "The end is missing." :
			       "The end of this page did not arrive.");
	} else {
		int sec = h->secure;

		pick_name(h);
		page_download(h->url);
		B->secure = sec;
		has_come();
		B->tell = 1;
	}
}

/* ------------------------------------------------------------------ *
 * Going places
 * ------------------------------------------------------------------ */
static void say(const char *s)
{
	strzcpy(B->note, s, sizeof(B->note));
	gui_damage(BW->x, BW->y + BW->h - FOOT_H, BW->w, FOOT_H);
}

static void stop(void)
{
	http_stop(&B->h);
	B->loading = 0;
	BW->tick_ms = B->npic ? 10 : 0;
	gui_damage_body(BW);
}

static void tick(struct window *w)
{
	int r, kb;

	if (!B->loading) {
		pics_tick();
		return;
	}
	r = http_poll(&B->h);
	kb = (int)(B->h.len / 16384);
	if (r == HTTP_BUSY) {
		if (B->h.step != B->step || kb != B->shown_kb) {
			B->step = B->h.step;
			B->shown_kb = kb;
			gui_damage(w->x, w->y + BAR_H - 4, w->w, 6);
			gui_damage(w->x, w->y + w->h - FOOT_H, w->w, FOOT_H);
		}
		return;
	}
	B->loading = 0;
	if (r == HTTP_DONE)
		arrived();
	else if (B->h.blocked)
		page_blocked(B->h.url);
	else {			/* trying again is still its idea */
		int guard = B->h.guard;

		page_error(B->h.url, B->h.error);
		B->held = B->hist[B->hat].guard = guard;
	}
}

static void go_file(const char *url)
{
	char name[FS_NAME_MAX];
	struct fs_file *f;
	int i, w, h;

	for (i = 0; url[5 + i] && url[5 + i] != '#' && i < FS_NAME_MAX - 1;
	     i++)
		name[i] = url[5 + i];
	name[i] = '\0';
	f = fs_find(name);
	if (!f) {			/* pages write a space as %20 */
		for (i = w = 0; name[i]; i++, w++)
			if (!strncmp(name + i, "%20", 3)) {
				name[w] = ' ';
				i += 2;
			} else {
				name[w] = name[i];
			}
		name[w] = '\0';
		f = fs_find(name);
	}
	if (!f) {
		page_error(url, "There is no file with that name.");
		return;
	}
	B->body_n = f->size < B->body.n ? f->size : B->body.n;
	memcpy(B->body.p, f->data, B->body_n);
	if (pic_size(B->body.p, B->body_n, &w, &h)) {
		page_picture(url, fs_base(name), 0);
		return;
	}
	show((char *)B->body.p, B->body_n,
	     !ends(name, ".html") && !ends(name, ".htm"), "", url, FROM_FILE,
	     0);
}

static void go(const char *url, const char *post, int how)
{
	const char *a = strchr(url, '#'), *b = strchr(B->url, '#');
	u32 na = a ? (u32)(a - url) : strlen(url);
	u32 nb = b ? (u32)(b - B->url) : strlen(B->url);

	int guard = B->outside;
	static char u[URL_MAX];

	files_forget(BW);		/* it asks about what was here */
	B->outside = 0;

	if (strlen(url) >= URL_MAX) {
		say("That address is too long.");
		return;
	}
	strcpy(u, url);			/* it may be in the page or in B */
	if (B->loading)
		stop();
	B->how = how;

	if (how == GO_NEW && a && !post && na == nb && !memcmp(u, B->url, na)) {
		remember(u);		/* somewhere else on this page */
		strcpy(B->url, u);
		if (!B->editing)
			strcpy(B->addr, u);
		to_fragment(u);
		gui_damage_body(BW);
		return;
	}
	if (!strncmp(u, "about:", 6)) {
		page_start();
		return;
	}
	if (!strncmp(u, "file:", 5)) {
		go_file(u);
		return;
	}
	if (strncmp(u, "http://", 7) && strncmp(u, "https://", 8)) {
		say("Orvix has nothing that opens that kind of address.");
		return;
	}
	if (!mem_get(&B->spare, BODY_MAX, 128 * 1024)) {
		page_error(u, "There is not enough memory left.");
		return;
	}
	pics_pause();
	strcpy(B->want, u);
	http_start(&B->h, u, post, B->spare.p, B->spare.n);
	B->h.guard = guard != 0;
	B->sent = guard;
	B->loading = 1;
	B->step = -1;
	B->shown_kb = 0;
	B->note[0] = '\0';
	if (!B->editing)
		strcpy(B->addr, u);
	BW->tick_ms = 10;
	BW->tick_at = timer_ms();
	gui_damage_body(BW);
}

static void go_hist(int by)
{
	int to = B->hat + by;

	if (to < 0 || to >= B->nhist)
		return;
	B->back_to = to;
	B->outside = B->hist[to].guard;
	go(B->hist[to].url, NULL, GO_HIST);
}

static void reload(void)
{
	B->back_to = B->hat;
	B->hist[B->hat].scroll = B->scroll;
	B->outside = B->hist[B->hat].guard;
	go(B->url, NULL, GO_HIST);
}

/* What was typed, as an address. */
static void go_typed(void)
{
	static char u[URL_MAX];
	const char *p = B->addr, *q;
	int dots = 0, words = 0, digits = 1, n;

	while (*p == ' ')
		p++;
	if (!*p)
		return;
	B->editing = B->all = 0;
	for (q = p; *q && *q != '/'; q++) {
		if (*q == '.' || *q == ':')
			dots = 1;
		else if (*q < '0' || *q > '9')
			digits = 0;
		if (*q == ' ')
			words = 1;
	}
	if (strstr_ci(p, "://") || !strncmp(p, "about:", 6) ||
	    !strncmp(p, "file:", 5)) {
		strzcpy(u, p, sizeof(u));
	} else if (fs_find(p)) {
		snprintf(u, sizeof(u), "file:%s", p);
	} else if (words || (!dots && !*q)) {
		n = snprintf(u, sizeof(u), "%s?" SEARCH_Q "=", SEARCH);
		for (; *p && n < URL_MAX - 5; p++) {
			char c = *p;

			if (c == ' ')
				u[n++] = '+';
			else if ((c >= 'a' && c <= 'z') ||
				 (c >= 'A' && c <= 'Z') ||
				 (c >= '0' && c <= '9'))
				u[n++] = c;
			else
				n += snprintf(u + n, 4, "%%%x%x", (u8)c >> 4,
					      c & 15);
		}
		u[n] = '\0';
	} else {
		/* A bare number is a machine nearby, which will not have a
		 * certificate for it. Everything else ought to. */
		snprintf(u, sizeof(u), "%s%s", digits ? "http://" : "https://",
			 p);
	}
	go(u, NULL, GO_NEW);
}

static const char *base(void)
{
	static char b[URL_MAX];

	if (!B->doc.base[0])
		return B->url;
	url_join(B->url, B->doc.base, b, sizeof(b));
	return b;
}

static void resolve(const char *ref, char *out)
{
	char here[FS_NAME_MAX], path[FS_NAME_MAX];
	int i;

	if (B->from == FROM_FILE && ref[0] != '#' && !strchr(ref, ':')) {
		/* From the folder that the page is in. */
		for (i = 0; B->url[5 + i] && B->url[5 + i] != '#' &&
		     i < FS_NAME_MAX - 1; i++)
			here[i] = B->url[5 + i];
		here[i] = '\0';
		fs_parent(here, here);
		if (strchr(ref, '#') || !fs_path(here, ref, path))
			strzcpy(path, ref, sizeof(path));
		snprintf(out, URL_MAX, "file:%s", path);
	}
	else if (B->from == FROM_FILE && ref[0] == '#')
		snprintf(out, URL_MAX, "%.*s%s", strchr(B->url, '#') ?
			 (int)(strchr(B->url, '#') - B->url) : 400, B->url,
			 ref);
	else
		url_join(base(), ref, out, URL_MAX);
}

static int allowed(const char *url)
{
	if (!strncmp(url, "http://", 7) || !strncmp(url, "https://", 8))
		return 1;
	if (!strncmp(url, "file:", 5))
		return B->from != FROM_WEB;
	return B->from == FROM_US;
}

static void save_to(struct window *w, const char *path)
{
	char b[80], up[FS_NAME_MAX];

	(void)w;
	/* The page it was on may have gone since it was asked. */
	if (!B->body_n)
		return;
	if (fs_write(path, (char *)B->body.p, B->body_n) < 0) {
		say("There is no room for it.");
		return;
	}
	strzcpy(B->save_as, path, sizeof(B->save_as));
	gui_notice("Saved", fs_base(path), NOTE_PLAIN, path);
	fs_parent(path, up);
	snprintf(b, sizeof(b), "Saved in %s", up[0] ? fs_base(up) : "Home");
	say(b);
}

static void own_link(const char *what)
{
	if (!strcmp(what, "orvix:save")) {
		save_to(BW, B->save_as);
	} else if (!strcmp(what, "orvix:saveas")) {
		file_save_as(BW, B->save_as, NULL, save_to);
	} else if (!strcmp(what, "orvix:preview")) {
		app_preview_bytes(B->save_as, B->body.p, B->body_n);
	} else if (!strcmp(what, "orvix:back")) {
		go_hist(-1);
	}
}

static void link_of(int foc, char *out)
{
	static char ref[URL_MAX];
	struct node *n = doc_foc(&B->doc, foc);

	out[0] = '\0';
	if (!n || n->field)
		return;
	if (!doc_attr(n, "href", ref, sizeof(ref)))
		doc_attr(n, "src", ref, sizeof(ref));
	if (!strncmp(ref, "orvix:", 6))
		strcpy(out, ref);
	else
		resolve(ref, out);
}

static void submit(struct field *by)
{
	static char act[URL_MAX], out[2048], u[URL_MAX];
	struct field *f;
	int how;
	char *q;

	if (is_reset(by)) {
		doc_reset(&B->doc, by);
		gui_damage_body(BW);
		return;
	}
	if (by->kind == FLD_OTHER) {
		say("That button only works with JavaScript.");
		return;
	}
	if (by->kind != FLD_SUBMIT)		/* Enter: the first button */
		for (f = B->doc.fields; f; f = f->next)
			if (f->form == by->form && f->kind == FLD_SUBMIT) {
				by = f;
				break;
			}
	how = doc_submit(&B->doc, by, act, sizeof(act), out, sizeof(out));
	if (!how) {
		say(by->form ? "That is too much to send." :
		    "That only works with JavaScript.");
		return;
	}
	resolve(act, u);
	if (!allowed(u)) {
		say("That form does not go anywhere Orvix can.");
		return;
	}
	if (B->secure && B->from == FROM_WEB && !strncmp(u, "http://", 7)) {
		say("Not sent: that form would send it without encryption.");
		return;
	}
	B->outside = foreign() ? 2 : 0;
	if (how == 2) {
		go(u, out, GO_NEW);
		return;
	}
	q = strchr(u, '#');
	if (q)
		*q = '\0';
	q = strchr(u, '?');
	if (q)
		*q = '\0';
	if (strlen(u) + strlen(out) + 2 > sizeof(u)) {
		say("That is too much to send.");
		return;
	}
	strcpy(u + strlen(u), "?");
	strcpy(u + strlen(u), out);
	go(u, NULL, GO_NEW);
}

static void activate(int foc, int by)
{
	static char u[URL_MAX];
	struct node *n = doc_foc(&B->doc, foc);

	if (!n)
		return;
	B->at = foc;
	B->typing = 0;
	if (n->field) {
		switch (n->field->kind) {
		case FLD_CHECK:
		case FLD_RADIO:
		case FLD_SELECT:
			doc_pick(&B->doc, n->field, by);
			break;
		case FLD_SUBMIT:
		case FLD_OTHER:
			submit(n->field);
			break;
		default:
			B->typing = 1;
		}
		gui_damage_body(BW);
		return;
	}
	link_of(foc, u);
	if (!strncmp(u, "orvix:", 6)) {
		if (B->from == FROM_US)
			own_link(u);
	} else if (!allowed(u)) {
		say("Orvix has nothing that opens that kind of address.");
	} else {
		B->outside = foreign();
		go(u, NULL, GO_NEW);
	}
	gui_damage_body(BW);
}

/* ------------------------------------------------------------------ *
 * Painting
 * ------------------------------------------------------------------ */
static void addr_box(const struct window *w, int *x, int *wd)
{
	*x = 12 + 3 * 34 + 4;
	*wd = w->w - *x - 12;
}

static void tool(int x, int y, int what, int on)
{
	u32 ink = on ? C_TEXT : C_OFF;
	int cx = x + 15, cy = y + 15;

	if (!ui_glass(x, y, 30, 30, BTN_NORMAL, 0, on))
		fb_round_rect_aa(x, y, 30, 30, 8, C_CHIP, 255);
	switch (what) {
	case 0:
		fb_line(cx + 3, cy - 6, cx - 3, cy, 2, ink, 255);
		fb_line(cx - 3, cy, cx + 3, cy + 6, 2, ink, 255);
		break;
	case 1:
		fb_line(cx - 3, cy - 6, cx + 3, cy, 2, ink, 255);
		fb_line(cx + 3, cy, cx - 3, cy + 6, 2, ink, 255);
		break;
	case 2:					/* a ring with a gap */
		fb_round_frame_aa(cx - 7, cy - 7, 15, 15, 7, ink, 255, 2);
		fb_fill(cx + 1, cy - 9, 8, 7, ui_glass_middle(C_WIN));
		fb_line(cx + 1, cy - 9, cx + 1, cy - 3, 2, ink, 255);
		fb_line(cx + 1, cy - 6, cx + 5, cy - 6, 2, ink, 255);
		break;
	default:
		fb_line(cx - 5, cy - 5, cx + 5, cy + 5, 2, ink, 255);
		fb_line(cx + 5, cy - 5, cx - 5, cy + 5, 2, ink, 255);
	}
}

#ifdef LIMITED
#define TOLD "Via this page"		/* it was not Orvix that checked */
#else
#define TOLD "Not secure"
#endif

static void draw_bar(struct window *w)
{
	int x, wd, y = w->y + 9, tx, room;
	const char *s = B->addr;

	tool(w->x + 12, y, 0, B->hat > 0);
	tool(w->x + 46, y, 1, B->hat + 1 < B->nhist);
	tool(w->x + 80, y, B->loading ? 3 : 2, 1);

	addr_box(w, &x, &wd);
	x += w->x;
	fb_round_rect_aa(x, y, wd, 30, 8, C_FIELD, 255);
	fb_round_frame_aa(x, y, wd, 30, 8, B->editing ? C_ACCENT : C_SEP, 255,
			  B->editing ? 2 : 1);
	tx = x + 12;
	if (!B->editing && !B->loading && B->from != FROM_FILE &&
	    !strncmp(B->url, "http", 4) && B->secure) {
		/* A padlock: checked, not just encrypted. */
		fb_round_rect_aa(x + 11, y + 14, 11, 8, 2, C_OK, 255);
		fb_round_frame_aa(x + 13, y + 8, 7, 10, 3, C_OK, 255, 2);
		tx = x + 30;
	} else if (!B->editing && !B->loading && B->tell) {
		fb_text_f(tx, y + 6, TOLD, FONT_UI_BOLD, C_TEXT_2);
		tx += fb_text_wf(TOLD, FONT_UI_BOLD) + 10;
	}
	room = x + wd - 10 - tx;
	if (B->editing) {
		char b[URL_MAX];
		int i, start = 0, cw;

		/* Keep the caret in sight. */
		for (;;) {
			for (cw = 0, i = start; i < B->caret; i++)
				cw += fb_char_wf(s[i], FONT_UI);
			if (cw <= room - 4 || start >= B->caret)
				break;
			start++;
		}
		for (i = 0; s[start + i] && i < URL_MAX - 1; i++)
			b[i] = s[start + i];
		b[i] = '\0';
		fb_clip_set(tx - 2, y, room + 4, 30);
		if (B->all && s[0])
			fb_round_rect_aa(tx - 2, y + 5, fb_text_wf(b, FONT_UI)
					 + 4, 20, 4, C_FILL, 255);
		fb_text_f(tx, y + 6, b, FONT_UI, B->all ? C_WHITE : C_TEXT);
		if (!B->all || !s[0])
			fb_fill(tx + cw, y + 6, 2, 18, C_ACCENT);
		fb_clip_set(w->x, w->y, w->w, w->h);
	} else {
		if (!strcmp(s, "about:start"))
			fb_text_f(tx, y + 6, "Search, or type an address",
				  FONT_UI, C_TEXT_3);
		else
			ui_text_fit(tx, y + 6, room, s, FONT_UI, C_TEXT);
	}
#ifdef LIMITED
	{
		int ny = w->y + TOOLS_H, cw = fb_text_wf("Limited", FONT_UI_BOLD)
					      + 16;

		fb_fill(w->x, ny, w->w, NOTE_H - 1, C_CHIP);
		fb_round_rect_aa(w->x + 12, ny + 5, cw, 21, 6, C_FILL, 255);
		fb_text_f(w->x + 20, ny + 6, "Limited", FONT_UI_BOLD,
			  ui_primary_ink());
		ui_text_fit(w->x + 12 + cw + 10, ny + 6, w->w - cw - 34,
			    "This is a demo, and only a few sites open in it. "
			    "Install Orvix to open any site.", FONT_UI, C_TEXT);
	}
#endif
	ui_hairline(w->x, w->y + BAR_H - 1, w->w);
	if (B->loading) {
		int k = B->h.step * 9 + 6;

		if (B->h.expect > 0)
			k = 50 + (int)(B->h.len / 1024) * 50 /
				 (B->h.expect / 1024 + 1);
		else if (B->h.len)
			k = 70;
		fb_fill(w->x, w->y + BAR_H - 2, w->w * (k > 100 ? 100 : k) /
			100, 2, C_ACCENT);
	}
}

static void draw_foot(struct window *w)
{
	static char u[URL_MAX];
	char b[200];
	int y = w->y + w->h - FOOT_H;
	const char *s = b;

	fb_fill(w->x, y, w->w, FOOT_H, C_WIN);
	ui_hairline(w->x, y, w->w);
	b[0] = '\0';
	if (B->loading) {
		snprintf(b, sizeof(b), "%s %s", http_doing(&B->h),
			 B->h.u.host);
		if (B->h.len)
			snprintf(b, sizeof(b), "%s %s, %u KB",
				 http_doing(&B->h), B->h.u.host,
				 B->h.len / 1024);
	} else if (B->note[0]) {
		s = B->note;
	} else if (B->hover || (B->at && !B->typing)) {
		link_of(B->hover ? B->hover : B->at, u);
		s = !strcmp(u, "orvix:save") ? "Save" :
		    !strcmp(u, "orvix:preview") ? "Open in Preview" :
		    !strcmp(u, "orvix:back") ? "Go back" : u;
	}
	if (!*s && pics_busy()) {
		strcpy(b, "Loading pictures");
		s = b;
	}
	if (!*s)
		s = B->doc.title;
	ui_text_fit(w->x + 14, y + 5, w->w - 28 - GRIP, s, FONT_UI, C_TEXT_2);
}

static void draw(struct window *w)
{
	int vh = view_h(), top = w->y + BAR_H;

	lay_out();
	clamp_scroll();
	fb_clip_set(w->x, top, w->w, vh);
	doc_draw(&B->doc, w->x + PAD, top + 16, vh, B->scroll, B->at,
		 B->hover, B->typing && !B->editing);
	ui_scrollbar(w->x + w->w - 14, top + 4, vh - 8, B->scroll / 16,
		     (B->doc.height + 40) / 16, vh / 16);
	fb_clip_set(w->x, w->y, w->w, w->h);
	draw_bar(w);
	draw_foot(w);
}

/* ------------------------------------------------------------------ *
 * Hands
 * ------------------------------------------------------------------ */
static void scroll_by(int n)
{
	B->aim = 0;
	B->scroll += n;
	clamp_scroll();
	gui_damage_body(BW);
}

static void edit_addr(void)
{
	B->editing = B->all = 1;
	if (!strcmp(B->addr, "about:start"))
		B->addr[0] = '\0';
	B->caret = (int)strlen(B->addr);
	gui_damage_body(BW);
}

static void unedit(void)
{
	B->editing = B->all = 0;
	strcpy(B->addr, B->loading ? B->want : B->url);
	gui_damage_body(BW);
}

static void drag_bar(int y)
{
	int vh = view_h();

	B->scroll = (y - BAR_H) * ((B->doc.height + 40) / 16) / vh * 16 -
		    vh / 2;
	scroll_by(0);
}

static void click(struct window *w, int x, int y, int down, int dbl)
{
	int ax, aw, foc;

	(void)dbl;
	if (!down) {
		B->grab = 0;
		return;
	}
	if (y >= TOOLS_H && y < BAR_H)
		return;
	if (y < BAR_H) {
		addr_box(w, &ax, &aw);
		if (ui_hit(x, y, 12, 9, 30, 30))
			go_hist(-1);
		else if (ui_hit(x, y, 46, 9, 30, 30))
			go_hist(1);
		else if (ui_hit(x, y, 80, 9, 30, 30)) {
			if (B->loading)
				stop();
			else
				reload();
		} else if (x >= ax && !B->editing) {
			edit_addr();
		} else if (x >= ax) {
			B->all = 0;
			gui_damage_body(w);
		}
		return;
	}
	if (B->editing)
		unedit();
	if (y >= w->h - FOOT_H)
		return;
	if (x >= w->w - 18) {
		B->grab = 1;
		drag_bar(y);
		return;
	}
	B->note[0] = '\0';
	foc = doc_hit(&B->doc, x - PAD, y - BAR_H - 16 + B->scroll);
	if (foc) {
		activate(foc, 1);
	} else {
		B->at = B->typing = 0;
		gui_damage_body(w);
	}
}

static void motion(struct window *w, int x, int y)
{
	(void)w;
	(void)x;
	if (B->grab)
		drag_bar(y);
}

static void hover(struct window *w, int x, int y)
{
	int foc = 0;

	if (y >= BAR_H && y < w->h - FOOT_H)
		foc = doc_hit(&B->doc, x - PAD, y - BAR_H - 16 + B->scroll);
	if (foc == B->hover)
		return;
	B->hover = foc;
	gui_damage_body(w);
}

static void wheel(struct window *w, int notches)
{
	(void)w;
	scroll_by(-notches * cfg(S_WHEEL) * UI_LINE);
}

static void key_addr(int key)
{
	int n = (int)strlen(B->addr), c = B->caret;

	switch (key) {
	case '\n': go_typed(); return;
	case 27:   unedit(); return;
	case '\t': unedit(); return;
	case KEY_LEFT:  B->caret = B->all ? 0 : c > 0 ? c - 1 : 0; break;
	case KEY_RIGHT: B->caret = B->all ? n : c < n ? c + 1 : n; break;
	case KEY_HOME:  B->caret = 0; break;
	case KEY_END:   B->caret = n; break;
	case 21:				/* Ctrl-U */
		B->addr[0] = '\0';
		B->caret = 0;
		break;
	case 3:					/* Ctrl-C */
		clip_set(B->addr, n);
		return;
	case 22: {				/* Ctrl-V */
		int had;
		char *line;

		if (B->all)
			n = c = 0;
		had = URL_MAX - n;
		line = kmalloc((u32)had);
		if (!line)
			return;
		had = clip_line(line, had);
		B->addr[n] = '\0';
		memmove(B->addr + c + had, B->addr + c, (u32)(n - c + 1));
		memcpy(B->addr + c, line, (u32)had);
		B->caret = c + had;
		kfree(line);
		break;
	}
	case '\b':
	case KEY_DELETE:
		if (B->all) {
			B->addr[0] = '\0';
			B->caret = 0;
			break;
		}
		if (key == '\b' && c > 0)
			B->caret = --c;
		else if (key == '\b' || c >= n)
			break;
		memmove(B->addr + c, B->addr + c + 1, (u32)(n - c));
		break;
	default:
		if (key < ' ' || key > '~')
			return;
		if (B->all)
			n = c = B->caret = 0;
		if (n >= URL_MAX - 1)
			return;
		if (!n)
			B->addr[0] = '\0';
		memmove(B->addr + c + 1, B->addr + c, (u32)(n - c + 1));
		B->addr[c] = (char)key;
		B->caret++;
	}
	B->all = 0;
	gui_damage(BW->x, BW->y, BW->w, BAR_H);
}

static int key_field(int key)
{
	struct node *n = doc_foc(&B->doc, B->at);
	struct field *f = n ? n->field : NULL;
	int l;

	if (!f)
		return 0;
	l = (int)strlen(f->value);
	if (key == '\n') {
		submit(f);
	} else if (key == 27) {
		B->typing = 0;
	} else if (key == '\b') {
		if (l)
			f->value[l - 1] = '\0';
	} else if (key == 21) {
		f->value[0] = '\0';
	} else if (key == 22) {
		clip_line(f->value + l, FIELD_MAX - l);
	} else if (key >= ' ' && key <= '~') {
		if (l < FIELD_MAX - 1) {
			f->value[l] = (char)key;
			f->value[l + 1] = '\0';
		}
	} else {
		return 0;
	}
	gui_damage_body(BW);
	return 1;
}

static void step_focus(void)
{
	struct node *n;
	int i, y, h, seen = 0;

	/* From what has the focus, or else from the top of the view. */
	if (B->at && doc_foc_box(&B->doc, B->at, &y, &h) &&
	    y + h > B->scroll && y < B->scroll + view_h())
		seen = B->at;
	for (i = seen + 1; i <= B->doc.nfoc; i++) {
		if (!doc_foc_box(&B->doc, i, &y, &h) ||
		    (!seen && y < B->scroll - 16))
			continue;
		B->at = i;
		if (y < B->scroll || y + h + 60 > B->scroll + view_h())
			B->scroll = y - view_h() / 3;
		n = doc_foc(&B->doc, i);
		B->typing = n && n->field && (n->field->kind == FLD_TEXT ||
					      n->field->kind == FLD_PASSWORD);
		scroll_by(0);
		return;
	}
	B->at = B->typing = 0;			/* round to the start */
	scroll_by(-B->scroll);
}

static void key(struct window *w, int k)
{
	struct node *n;

	if (k == 12) {				/* Ctrl-L */
		edit_addr();
		return;
	}
	if (k == 18) {				/* Ctrl-R */
		reload();
		return;
	}
	if (B->editing) {
		key_addr(k);
		return;
	}
	B->note[0] = '\0';
	if (B->typing && key_field(k))
		return;
	n = B->at ? doc_foc(&B->doc, B->at) : NULL;
	if (n && n->field && n->field->kind == FLD_SELECT &&
	    (k == KEY_LEFT || k == KEY_RIGHT)) {
		doc_pick(&B->doc, n->field, k == KEY_LEFT ? -1 : 1);
		gui_damage_body(w);
		return;
	}
	switch (k) {
	case '\t':      step_focus(); break;
	case KEY_UP:    scroll_by(-UI_LINE * 3); break;
	case KEY_DOWN:  scroll_by(UI_LINE * 3); break;
	case KEY_PGUP:  scroll_by(-view_h() + 40); break;
	case KEY_PGDN:  scroll_by(view_h() - 40); break;
	case KEY_HOME:  scroll_by(-B->scroll); break;
	case KEY_END:
		scroll_by(B->doc.height);
		B->aim = 1 << 28;	/* and the end it stays */
		break;
	case KEY_LEFT:
	case '\b':      go_hist(-1); break;
	case KEY_RIGHT: go_hist(1); break;
	case 27:
		if (B->loading)
			stop();
		B->at = 0;
		gui_damage_body(w);
		break;
	case '\n':
		if (B->at)
			activate(B->at, 1);
		break;
	case ' ':
		if (n && n->field)
			activate(B->at, 1);
		else
			scroll_by(view_h() - 40);
		break;
	}
}

static void closed(struct window *w)
{
	pics_drop();
	http_stop(&B->h);
	mem_drop(&B->body);
	mem_drop(&B->spare);
	mem_drop(&B->tree);
	B = NULL;			/* the window manager frees w->data */
	BW = NULL;
	(void)w;
}

/* `url` may be NULL for the start page. */
void app_browser(const char *url)
{
	struct window *w;
	int i;

	if (kept_app("Browser"))
		return;

	if (BW) {
		win_focus(BW);
		if (url)
			go(url, NULL, GO_NEW);
		return;
	}
	w = win_open("Browser", 0, 0, 760, 540);
	if (!w)
		return;
	B = kcalloc(1, sizeof(*B));
	if (!B || !mem_get(&B->tree, 4 * 1024 * 1024, 256 * 1024) ||
	    !mem_get(&B->body, BODY_MAX, 128 * 1024)) {
		if (B) {
			mem_drop(&B->tree);
			kfree(B);
		}
		B = NULL;
		win_close(w);
		app_alert("Browser", "There is not enough memory for it.",
			  "Closing other windows may help.");
		return;
	}
	B->h.tcp = -1;
	B->h.state = HTTP_DONE;
	for (i = 0; i < FETCHES; i++) {
		B->fetch[i].h.tcp = -1;
		B->fetch[i].h.state = HTTP_DONE;
	}
	BW = w;
	w->data = B;
	w->min_w = 420;
	w->min_h = 280;
	w->draw = draw;
	w->click = click;
	w->motion = motion;
	w->hover = hover;
	w->wheel = wheel;
	w->key = key;
	w->tick = tick;
	w->background = 1;		/* goes on loading when minimised */
	w->closed = closed;
	win_focus(w);
	go(url ? url : "about:start", NULL, GO_NEW);
	if (!url && !B->editing)
		edit_addr();
}

/* What Search passes on: the same as typing it in the address bar. */
void app_browse(const char *words)
{
	app_browser(NULL);
	if (!B)
		return;
	strzcpy(B->addr, words, URL_MAX);
	go_typed();
}
