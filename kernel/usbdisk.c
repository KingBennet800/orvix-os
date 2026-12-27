/* Orvix OS - USB sticks
 *
 * A stick is a SCSI disk at the far end of two pipes. Every command is a
 * block of 31 bytes one way, the data whichever way it goes, and 13 bytes
 * back that say how it went: "Bulk-Only Transport". What carries the bytes
 * is whichever of the three host controller drivers found the stick, by way
 * of a struct usb_host.
 *
 * Any stick is asked what it is and for its first sector. Only one that has
 * the mark of Orvix in there (see vol.c) is ever used, and nothing is ever
 * written to another.
 */
#include "include/orvix.h"

#define MAX_STICKS 4
#define BOUNCE     32768u		/* the most that goes in one command */

#define CBW_SIG 0x43425355u
#define CSW_SIG 0x53425355u

struct stick {
	int used;
	const struct usb_host *host;
	void *dev;
	struct usb_bulk pipe;
	u32 sectors, tag;
	int ours, no_flush;
	char model[28];
};

/* What the controllers read and write themselves. */
struct pages {
	u8 cbw[64];
	u8 csw[64];
	u8 small[256];
	u8 sector[512];
	u8 pad[PAGE_SIZE - 896];
	u8 data[BOUNCE];
};

static struct stick sticks[MAX_STICKS];
static struct pages *mem;
static struct stick *cur;		/* the one with the files on it */
static u32 cur_sectors;
static u32 n_reads, n_writes, n_errors;
static int protected;

/* ---- one command ----------------------------------------------------- */
enum { BOT_LOST = -1, BOT_REFUSED = -2 };

static void unhalt(struct stick *s, int in)
{
	s->host->control(s->dev, 0x02, 1, 0,
			 (u16)(in ? s->pipe.in | 0x80 : s->pipe.out), NULL, 0);
	s->host->unhalt(s->dev, in);
}

static void start_over(struct stick *s)
{
	s->host->control(s->dev, 0x21, 0xff, 0, s->pipe.iface, NULL, 0);
	unhalt(s, 1);
	unhalt(s, 0);
}

/* `data` is somewhere in `mem`. How much came or went, or why not. */
static int command(struct stick *s, const u8 *cdb, int n, int in, void *data,
		   u32 len)
{
	u32 *w = (u32 *)mem->cbw;
	int got = 0, r, i;

	memset(mem->cbw, 0, 32);
	w[0] = CBW_SIG;
	w[1] = ++s->tag;
	w[2] = len;
	mem->cbw[12] = in ? 0x80 : 0;
	mem->cbw[14] = (u8)n;
	memcpy(mem->cbw + 15, cdb, (size_t)n);
	if (s->host->bulk(s->dev, 0, mem->cbw, 31, 3000) != 31)
		goto lost;
	if (len) {
		got = s->host->bulk(s->dev, in, data, len, 10000);
		if (got == USB_HALTED) {
			unhalt(s, in);
			got = 0;
		} else if (got < 0) {
			goto lost;
		}
	}
	memset(mem->csw, 0, 16);
	for (i = 0; i < 2; i++) {
		/* A cheap one tidies up now, for as long as it likes. */
		r = s->host->bulk(s->dev, 1, mem->csw, 13, 20000);
		if (r != USB_HALTED)
			break;
		unhalt(s, 1);
	}
	w = (u32 *)mem->csw;
	if (r != 13 || w[0] != CSW_SIG || w[1] != s->tag || mem->csw[12] > 1)
		goto lost;
	return mem->csw[12] ? BOT_REFUSED : got;
lost:
	/* There is no need to be patient with something that is not there. */
	if (!s->host->gone(s->dev))
		start_over(s);
	return BOT_LOST;
}

/* The same, asking why if it is refused, and again if it is worth it. */
static int ask(struct stick *s, const u8 *cdb, int n, int in, void *data,
	       u32 len)
{
	static const u8 why[6] = { 0x03, 0, 0, 0, 18, 0 };
	u32 t0 = timer_ms();
	int tries, r;

	for (tries = 0; tries < 4; ) {
		u8 key, code;

		r = command(s, cdb, n, in, data, len);
		if (r >= 0)
			return r;
		tries++;
		if (s->host->gone(s->dev))
			break;
		if (r == BOT_LOST)
			continue;
		if (command(s, why, 6, 1, mem->small, 18) < 14)
			continue;
		key = mem->small[2] & 15;
		code = mem->small[12];
		if (key == 7)
			protected = 1;
		if (key == 5 || key == 7 || key == 8)
			return BOT_REFUSED;
		if (key == 2) {			/* not ready */
			if (code == 0x3a)	/* nothing in it: a reader */
				return BOT_REFUSED;
			if (timer_ms() - t0 < 5000) {
				sleep_ms(50);
				tries--;
			}
		}
	}
	return BOT_LOST;
}

static int move(struct stick *s, u32 lba, u32 count, int in)
{
	u8 c[10];

	memset(c, 0, sizeof(c));
	c[0] = in ? 0x28 : 0x2a;
	c[2] = (u8)(lba >> 24);
	c[3] = (u8)(lba >> 16);
	c[4] = (u8)(lba >> 8);
	c[5] = (u8)lba;
	c[7] = (u8)(count >> 8);
	c[8] = (u8)count;
	return ask(s, c, 10, in, mem->data, count * 512) == (int)count * 512
	       ? 0 : -1;
}

/* ---- what there is --------------------------------------------------- */

/* The interface that is a stick, if one is: mass storage, SCSI, over bulk
 * pipes. Newer ones offer a faster way as well, which has to be asked for,
 * so what is there without asking is always this. */
int usbdisk_find(const u8 *c, int len, struct usb_bulk *b)
{
	int i, on = 0;
	u8 *burst = NULL;

	memset(b, 0, sizeof(*b));
	for (i = 0; i + 2 <= len && c[i] >= 2 && i + c[i] <= len; i += c[i]) {
		if (c[i + 1] == 4 && c[i] >= 9) {
			if (b->in && b->out)
				break;
			on = c[i + 5] == 8 && c[i + 6] == 6 &&
			     c[i + 7] == 0x50 && !c[i + 3];
			if (on)
				b->iface = c[i + 2];
			b->in = b->out = 0;
			burst = NULL;
		} else if (c[i + 1] == 5 && c[i] >= 7 && on &&
			   (c[i + 3] & 3) == 2) {
			u16 max = (u16)((c[i + 4] | c[i + 5] << 8) & 0x7ff);

			if (c[i + 2] & 0x80 && !b->in) {
				b->in = c[i + 2] & 15;
				b->in_max = max;
				burst = &b->in_burst;
			} else if (!(c[i + 2] & 0x80) && !b->out) {
				b->out = c[i + 2] & 15;
				b->out_max = max;
				burst = &b->out_burst;
			} else {
				burst = NULL;
			}
		} else if (c[i + 1] == 0x30 && c[i] >= 6 && burst) {
			*burst = c[i + 2] & 15;		/* USB 3 */
			burst = NULL;
		}
	}
	return b->in && b->out && b->in_max && b->out_max;
}

static void tidy(char *out, const u8 *in, int n)
{
	int i, k = (int)strlen(out);

	for (i = 0; i < n; i++)
		if (in[i] > ' ' && in[i] < 127)
			out[k++] = (char)in[i];
		else if (k && out[k - 1] != ' ')
			out[k++] = ' ';
	while (k && out[k - 1] == ' ')
		k--;
	out[k] = '\0';
}

static int who(struct stick *s)
{
	static const u8 inquiry[6] = { 0x12, 0, 0, 0, 36, 0 };
	static const u8 ready[6];
	static const u8 size[10] = { 0x25 };
	u8 *p = mem->small;
	int n;

	memset(p, 0, 36);
	if (ask(s, inquiry, 6, 1, p, 36) < 5 || (p[0] & 0x1f) != 0)
		return 0;			/* not a disk */
	tidy(s->model, p + 8, 8);
	n = (int)strlen(s->model);
	if (n)
		strzcpy(s->model + n, " ", 2);
	tidy(s->model, p + 16, 16);
	if (ask(s, ready, 6, 0, NULL, 0) < 0 ||
	    ask(s, size, 10, 1, p, 8) != 8)
		return 0;
	if (p[4] || p[5] || p[6] != 2 || p[7])
		return 0;			/* sectors of 512 bytes */
	s->sectors = ((u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 |
		      p[3]) + 1;
	if (!s->sectors)
		s->sectors = 0xffffffffu;	/* 2 TB and more */
	if (move(s, 0, 1, 1) < 0)
		return 0;
	s->ours = disk_has_mark(mem->data);
	return 1;
}

/* A controller driver has found one and set it up. */
int usbdisk_attach(const struct usb_host *h, void *dev,
		   const struct usb_bulk *b)
{
	struct stick *s;
	int i;

	if (!mem)
		mem = palloc_contig(sizeof(*mem) / PAGE_SIZE);
	for (i = 0; i < MAX_STICKS && sticks[i].used; i++)
		;
	if (!mem || i == MAX_STICKS)
		return 0;
	s = &sticks[i];
	memset(s, 0, sizeof(*s));
	s->host = h;
	s->dev = dev;
	s->pipe = *b;
	if (!who(s))
		return 0;
	s->used = 1;
	kprintf("    USB stick: %s, %u MiB%s\n", s->model, s->sectors / 2048,
		s->ours ? ", with Orvix on it" : ", not ours: left alone");
	return 1;
}

void usbdisk_detach(void *dev)
{
	int i;

	for (i = 0; i < MAX_STICKS; i++)
		if (sticks[i].used && sticks[i].dev == dev) {
			sticks[i].used = 0;
			if (cur == &sticks[i])
				cur = NULL;
		}
}

/* One that may be used, and as many sectors as `want` if that is not 0. */
int usbdisk_pick(u32 want)
{
	int i;

	for (i = 0; i < MAX_STICKS; i++)
		if (sticks[i].used && sticks[i].ours &&
		    (!want || sticks[i].sectors == want)) {
			cur = &sticks[i];
			cur_sectors = cur->sectors;
			return 1;
		}
	return 0;
}

int         usbdisk_here(void)    { return cur != NULL; }
int         usbdisk_locked(void)  { return protected; }
u32         usbdisk_sectors(void) { return cur_sectors; }
u32         usbdisk_reads(void)   { return n_reads; }
u32         usbdisk_writes(void)  { return n_writes; }
u32         usbdisk_errors(void)  { return n_errors; }
const char *usbdisk_model(void)   { return cur ? cur->model : "none"; }

int usbdisk_count(void)
{
	int i, n = 0;

	for (i = 0; i < MAX_STICKS; i++)
		n += sticks[i].used;
	return n;
}

/* ---- using it -------------------------------------------------------- */
int usbdisk_read(u32 lba, u32 count, void *buf)
{
	u8 *p = buf;

	while (count) {
		u32 n = count > BOUNCE / 512 ? BOUNCE / 512 : count;

		if (!cur || lba >= cur->sectors || n > cur->sectors - lba)
			return -1;
		if (move(cur, lba, n, 1) < 0) {
			n_errors++;
			return -1;
		}
		memcpy(p, mem->data, n * 512);
		n_reads += n;
		p += n * 512;
		lba += n;
		count -= n;
	}
	return 0;
}

int usbdisk_write(u32 lba, u32 count, const void *buf)
{
	const u8 *p = buf;

	while (count) {
		u32 n = count > BOUNCE / 512 ? BOUNCE / 512 : count;

		if (!cur || lba >= cur->sectors || n > cur->sectors - lba)
			return -1;
		memcpy(mem->data, p, n * 512);
		if (move(cur, lba, n, 0) < 0) {
			n_errors++;
			return -1;
		}
		n_writes += n;
		p += n * 512;
		lba += n;
		count -= n;
	}
	return 0;
}

/* Everything written so far is to be on the stick, and not on its way. */
int usbdisk_flush(void)
{
	static const u8 sync[10] = { 0x35 };
	int r;

	if (!cur)
		return -1;
	if (cur->no_flush)
		return 0;
	r = ask(cur, sync, 10, 0, NULL, 0);
	if (r == BOT_REFUSED) {			/* it has nothing to flush */
		cur->no_flush = 1;
		return 0;
	}
	return r < 0 ? -1 : 0;
}
