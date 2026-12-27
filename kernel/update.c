/* Orvix OS - updating itself from the web
 *
 * A small text file at a known address says which version is the latest,
 * how long it is and what its SHA-256 is. If it is newer than this one it
 * is fetched, checked, and written to the disk.
 *
 * There are two places on the disk for the system, called slots, and
 * sector 0 says which is started (boot/stage1.S). The new one goes where
 * this one is not:
 *
 *   sector 0        which slot, and whether it is on trial
 *   1..2047         one slot: stage 2, then the kernel 31 sectors on
 *   67584           the sector 0 to go back to
 *   67585..69631    the other slot
 *
 * so whatever goes wrong while it is being written, what works still
 * works. Only when it has been read back and found right is sector 0
 * changed, and that is one sector, which gets written or does not.
 *
 * It is not trusted even then. Stage 2 of a system on trial first puts the
 * old sector 0 back, and only once the new one has run for a while does it
 * change it again, for good. One that hangs or crashes has undone itself
 * by the next start.
 *
 * What makes it safe to run something from the web is that the address is
 * https: the site has to prove who it is, and nobody on the way can change
 * what it says. So whoever can publish at that address decides what runs.
 */
#include "include/orvix.h"
#include "net.h"
#include "gui.h"
#include "update.h"
#include "notes.h"

#define DEFAULT_ADDRESS \
	"https://raw.githubusercontent.com/KingBennet800/orvix-os/updates/" \
	"latest.txt"
#define CONF "update.conf"

#define PREV_LBA   67584u
#define SLOT_A     1u			/* where their stage 2s are */
#define SLOT_B     (PREV_LBA + 1)
#define KERNEL_OFF 31u
#define KERNEL_MAX 2016u		/* sectors */

#define SEC_SLOT   404			/* offsets in sector 0 */
#define SEC_TRIAL  408
#define SEC_HOME   409			/* three bytes: see home() */
#define SEC_LBA    420
#define SEC_KEEP   446			/* the partitions, not ours to alter */

#define FIRST_CHECK (20 * 1000u)
#define NEXT_CHECK  (6 * 3600 * 1000u)
#define TRY_AGAIN   (3600 * 1000u)
#define PROVEN      (10 * 1000u)	/* running this long is working */

enum { ST_IDLE, ST_ASK, ST_FETCH, ST_WRITE, ST_CHECK };

static int  state, install, by_hand, pending, ready;
static int  skipped;			/* the last one, since it failed */
static u32  next_at, born;
static int  polled;
static int  on_trial, proven;
static char line[112] = "Not checked yet";
static char note[96];
static char address[URL_MAX];

static struct http *h;
static u8  *text;			/* the small file */
static u8  *data;			/* the large one */
static u32  size, at;
static u8   want[32];
static char version[24], file[128], skip[24], trying[24];

static u8 sec[512], prev[512];

/* ------------------------------------------------------------------ *
 * What is remembered between starts
 * ------------------------------------------------------------------ */
static void word_of(const char *p, const char *key, char *out, int n)
{
	int k = (int)strlen(key), i;

	while (*p) {
		if (strncmp(p, key, (size_t)k) == 0 && p[k] == ' ') {
			for (p += k; *p == ' '; p++)
				;
			for (i = 0; i < n - 1 && *p && *p != '\n' &&
			     *p != '\r'; i++)
				out[i] = *p++;
			out[i] = '\0';
			return;
		}
		while (*p && *p != '\n')
			p++;
		if (*p)
			p++;
	}
}

static void conf_save(void)
{
	char b[URL_MAX + 96];
	int n = 0;

	if (strcmp(address, DEFAULT_ADDRESS))
		n += snprintf(b + n, sizeof(b) - (u32)n, "address %s\n",
			      address);
	if (skip[0])
		n += snprintf(b + n, sizeof(b) - (u32)n, "skip %s\n", skip);
	if (trying[0])
		n += snprintf(b + n, sizeof(b) - (u32)n, "trying %s\n",
			      trying);
	if (n)
		fs_write(CONF, b, (u32)n);
	else if (fs_find(CONF))
		fs_delete(CONF);
}

static void conf_load(void)
{
	struct fs_file *f = fs_find(CONF);
	char b[URL_MAX + 96];
	u32 n;

	strzcpy(address, DEFAULT_ADDRESS, sizeof(address));
	if (!f)
		return;
	n = f->size < sizeof(b) - 1 ? f->size : sizeof(b) - 1;
	memcpy(b, f->data, n);
	b[n] = '\0';
	word_of(b, "address", address, sizeof(address));
	word_of(b, "skip", skip, sizeof(skip));
	word_of(b, "trying", trying, sizeof(trying));
}

/* 1.10.0 is after 1.9.3. */
static int compare(const char *a, const char *b)
{
	int i;

	for (i = 0; i < 4; i++) {
		int x = 0, y = 0;

		while (*a >= '0' && *a <= '9' && x < 100000)
			x = x * 10 + *a++ - '0';
		while (*b >= '0' && *b <= '9' && y < 100000)
			y = y * 10 + *b++ - '0';
		if (x != y)
			return x < y ? -1 : 1;
		if (*a == '.') a++;
		if (*b == '.') b++;
	}
	return 0;
}

/* ------------------------------------------------------------------ *
 * The disk
 * ------------------------------------------------------------------ */
static u32 lba_in(const u8 *s) { return *(const u32 *)(s + SEC_LBA); }

/* The first slot is at SLOT_A, or where sector 0 says. On a stick that
 * orvix.iso was written to, it is the floppy image in there. */
static u32 home(const u8 *s)
{
	u32 at = s[SEC_HOME] | (u32)s[SEC_HOME + 1] << 8 |
		 (u32)s[SEC_HOME + 2] << 16;

	return at ? at : SLOT_A;
}

static int is_sector0(const u8 *s)
{
	return memcmp(s + SEC_SLOT, "SLT1", 4) == 0 && s[510] == 0x55 &&
	       s[511] == 0xaa && home(s) < PREV_LBA - KERNEL_OFF - KERNEL_MAX &&
	       (lba_in(s) == home(s) || lba_in(s) == SLOT_B);
}

static u32 our_slot(void) { return g_boot->slot_lba; }

/* Where it is, for Disk Sectors. */
u32 update_first(void)
{
	return disk_present() && disk_read(0, 1, prev) == 0 &&
	       is_sector0(prev) ? home(prev) : SLOT_A;
}

/* One of the two sectors that everything hangs on: after all that has been
 * written, and before anything that will be. */
static int put(u32 lba, const u8 *s)
{
	return disk_flush() < 0 || disk_write(lba, 1, s) < 0 ||
	       disk_flush() < 0 ? -1 : 0;
}

/* Why this machine cannot be updated, or NULL. The disk the driver found
 * need not be the one Orvix was started from, so what is on it is compared
 * with what is running. */
static const char *hopeless(void)
{
	u32 slot = our_slot();

	if (disk_lost())
		return "The USB stick is not in";
	if (!disk_present() || !vol_disk_is_ours())
		return "Orvix did not start from a disk it can write to";
	if (g_boot->loader == BOOT_UEFI && !slot)
		return "To get updates, write orvix.iso to the disk once more";
	if (disk_read(0, 1, sec) < 0 || !is_sector0(sec) ||
	    (slot != home(sec) && slot != SLOT_B) ||
	    disk_read(slot + KERNEL_OFF, 1, prev) < 0 ||
	    memcmp(prev, (const void *)0x100000, 512))
		return "Orvix did not start from the disk in this machine";
	return NULL;
}

static void settle_disk(void)
{
	if (hopeless() || !on_trial)
		return;
	if (sec[SEC_TRIAL]) {		/* the loader could not change them */
		sec[SEC_TRIAL] = 0;
		if (put(0, sec) < 0)
			return;
	} else {
		if (disk_read(PREV_LBA, 1, prev) < 0 || !is_sector0(prev) ||
		    lba_in(prev) != our_slot())
			return;
		prev[SEC_TRIAL] = 0;
		if (put(0, prev) < 0 || put(PREV_LBA, sec) < 0)
			return;
	}
	on_trial = 0;
	trying[0] = skip[0] = '\0';
	conf_save();
	serial_puts("[orvix] update: this version works, and stays\n");
}

/* It has run for a while, or well enough to be asked to stop: from now on
 * this is the one to start. Only now may the volume become something the
 * one before it cannot read. */
void update_settle(void)
{
	if (proven)
		return;
	proven = 1;
	settle_disk();
	vol_hold(0);
	if (vol_version() < 3)
		fs_home();
}

/* Start the other one next time. */
int update_back(void)
{
	if (state != ST_IDLE || hopeless() || on_trial ||
	    disk_read(PREV_LBA, 1, prev) < 0 || !is_sector0(prev) ||
	    prev[SEC_TRIAL] || lba_in(prev) == lba_in(sec))
		return -1;
	if (put(0, prev) < 0 || put(PREV_LBA, sec) < 0)
		return -1;
	/* Or it would be back within the hour. */
	strzcpy(skip, ORVIX_VERSION, sizeof(skip));
	conf_save();
	strzcpy(line, "The version before this one starts next time",
		sizeof(line));
	ready = pending = 1;
	return 0;
}

/* ------------------------------------------------------------------ *
 * The work
 * ------------------------------------------------------------------ */
static void done(const char *what)
{
	if (h) {
		http_stop(h);
		kfree(h);
		h = NULL;
	}
	if (text)
		kfree(text);
	if (data)
		big_free(data, size + 1);
	text = data = NULL;
	state = ST_IDLE;
	strzcpy(line, what, sizeof(line));
	serial_puts("[orvix] update: ");
	serial_puts(line);
	serial_puts("\n");
	gui_invalidate();
}

static void failed(const char *what)
{
	next_at = timer_ms() + TRY_AGAIN;
	done(what);
}

static int hex(const char *s, u8 *out)
{
	int i, k;

	for (i = 0; i < 64; i++) {
		char c = s[i];

		k = c >= '0' && c <= '9' ? c - '0' :
		    c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
		if (k < 0)
			return 0;
		out[i / 2] = (u8)(i & 1 ? out[i / 2] | k : k << 4);
	}
	return s[64] == '\0';
}

#define TEXT_MAX 2048

void update_check(int now)
{
	const char *no;

	if (state != ST_IDLE || ready)
		return;
#ifdef LIMITED
	(void)now;			/* what is there is not for a demo */
	next_at = timer_ms() + NEXT_CHECK;
	done("The demo is always the newest version");
	return;
#endif
	next_at = timer_ms() + NEXT_CHECK;
	by_hand = install = now;
	no = on_trial ? "This version is still on trial: ask in a moment" :
	     hopeless();
	if (no) {
		done(no);
		return;
	}
	h = kmalloc(sizeof(*h));
	text = kmalloc(TEXT_MAX);
	if (!h || !text) {
		failed("There is not enough memory to look for updates");
		return;
	}
	state = ST_ASK;
	strzcpy(line, "Looking for a newer version...", sizeof(line));
	http_start(h, address, NULL, text, TEXT_MAX);
	gui_invalidate();
}

/* The small file has come. */
static void read_text(void)
{
	char num[16] = "", sum[72] = "", url[URL_MAX], b[112];

	text[h->len] = '\0';
	version[0] = file[0] = note[0] = '\0';
	word_of((char *)text, "version", version, sizeof(version));
	word_of((char *)text, "file", file, sizeof(file));
	word_of((char *)text, "size", num, sizeof(num));
	word_of((char *)text, "sha256", sum, sizeof(sum));
	word_of((char *)text, "notes", note, sizeof(note));
	size = (u32)atoi(num);
	if (strncmp((char *)text, "orvix-update 1", 14) || !version[0] ||
	    !file[0] || !hex(sum, want) || size < 4096 ||
	    size > (KERNEL_MAX + KERNEL_OFF + 2) * 512) {
		failed("What is at the update address is not an update");
		return;
	}
	if (compare(version, ORVIX_VERSION) <= 0) {
		pending = 0;
		note[0] = '\0';
		done("Orvix is up to date");
		return;
	}
	if (!by_hand && strcmp(version, skip) == 0) {
		snprintf(b, sizeof(b), "Version %s did not work here, or was "
			 "undone", version);
		done(b);
		return;
	}
	if (!install && cfg(S_UPDATE) != 0) {
		snprintf(b, sizeof(b), "Version %s is available", version);
		pending = 1;
		done(b);
		gui_notice("There is a new Orvix", b, NOTE_PLAIN, ":Updates");
		return;
	}
	url_join(address, file, url, sizeof(url));
	data = big_alloc(size + 1);	/* http.c ends it with a zero */
	if (!data) {
		failed("There is not enough memory for the update");
		return;
	}
	http_stop(h);
	snprintf(line, sizeof(line), "Getting version %s...", version);
	state = ST_FETCH;
	http_start(h, url, NULL, data, size + 1);
	gui_invalidate();
}

/* The large one is: "ORVXUPD1", the sizes of stage 2 and the kernel, then
 * sector 0, stage 2 and the kernel, each filled up to whole sectors. */
static u32 stage2_len, kernel_len;

static int looks_right(void)
{
	u8 sum[32];

	sha_of(32, data, size, sum);
	if (memcmp(sum, want, 32) || memcmp(data, "ORVXUPD1", 8))
		return 0;
	stage2_len = *(u32 *)(data + 8);
	kernel_len = *(u32 *)(data + 12);
	return stage2_len && !(stage2_len & 511) && !(kernel_len & 511) &&
	       kernel_len && stage2_len <= KERNEL_OFF * 512 &&
	       kernel_len <= KERNEL_MAX * 512 &&
	       size == 1024 + stage2_len + kernel_len &&
	       is_sector0(data + 512) && lba_in(data + 512) == SLOT_A;
}

static u32 other_slot(void)
{
	return our_slot() == SLOT_B ? home(sec) : SLOT_B;
}

/* One piece of what goes on the disk: where in `data`, and where to. */
#define PIECE 64u			/* sectors */

static u32 piece(u32 off, u32 *lba, u8 **p)
{
	u32 slot = other_slot(), left;

	if (off < stage2_len) {
		*lba = slot + off / 512;
		left = stage2_len - off;
	} else {
		*lba = slot + KERNEL_OFF + (off - stage2_len) / 512;
		left = stage2_len + kernel_len - off;
	}
	*p = data + 1024 + off;
	left /= 512;
	return left > PIECE ? PIECE : left;
}

static void begin_writing(void)
{
	if (h->status != 200 || h->cut || h->len != size || !looks_right()) {
		failed("The update arrived damaged, and was thrown away");
		return;
	}
	/* The way back leads to this one from here on: what it led to is
	 * about to be written over. */
	if (hopeless()) {
		failed("The disk is not what it was");
		return;
	}
	sec[SEC_TRIAL] = 0;
	if (put(PREV_LBA, sec) < 0) {
		failed("The disk could not be written");
		return;
	}
	snprintf(line, sizeof(line), "Installing version %s...", version);
	at = 0;
	state = ST_WRITE;
}

static void step_disk(void)
{
	static u8 back[PIECE * 512];
	char b[112];
	u32 lba, n;
	u8 *p, was[3];

	n = piece(at, &lba, &p);
	if (state == ST_WRITE ? disk_write(lba, n, p) < 0 :
	    disk_read(lba, n, back) < 0 || memcmp(back, p, n * 512)) {
		failed("The disk could not be written. Nothing has changed");
		return;
	}
	at += n * 512;
	if (at < stage2_len + kernel_len)
		return;
	at = 0;
	if (state == ST_WRITE) {
		state = ST_CHECK;
		return;
	}

	/* All of it is there. Now the one sector that matters, with the
	 * partitions and whatever else is at its end left as they are. */
	strzcpy(trying, version, sizeof(trying));
	conf_save();
	vol_flush();
	if (disk_read(0, 1, sec) < 0) {
		failed("The disk could not be read. Nothing has changed");
		return;
	}
	lba = other_slot();
	memcpy(was, sec + SEC_HOME, 3);
	memcpy(sec, data + 512, SEC_KEEP);
	memcpy(sec + SEC_HOME, was, 3);
	*(u32 *)(sec + SEC_LBA) = lba;
	sec[SEC_TRIAL] = 1;
	if (put(0, sec) < 0) {
		failed("The disk could not be written. Nothing has changed");
		return;
	}
	ready = pending = 1;
	snprintf(b, sizeof(b), "Version %s is installed, and starts next time",
		 version);
	done(b);
	gui_notice("Orvix is updated", b, NOTE_PLAIN, ":Updates");
}

static void step_web(void)
{
	char b[112];
	int r = http_poll(h);

	if (r == HTTP_BUSY)
		return;
	if (r == HTTP_FAILED) {
		snprintf(b, sizeof(b), "%s", h->error);
		failed(b);
	} else if (!h->secure) {
		failed("The update address is not secure, so it was not used");
	} else if (h->status == 404) {
		failed("No updates have been published there yet");
	} else if (h->status != 200) {
		snprintf(b, sizeof(b), "The update site answered %d",
			 h->status);
		failed(b);
	} else if (state == ST_ASK) {
		read_text();
	} else {
		begin_writing();
	}
}

void update_poll(void)
{
	u32 now = timer_ms();

	if (!polled) {
		polled = 1;
		born = now;
		next_at = now + FIRST_CHECK;
		if (skipped)
			gui_notice("The update did not work", line, NOTE_PLAIN,
				   ":Updates");
	}
	if (!proven && now - born >= PROVEN)
		update_settle();
	if (state == ST_ASK || state == ST_FETCH)
		step_web();
	else if (state != ST_IDLE)
		step_disk();
	else if (cfg(S_UPDATE) != 2 && !ready && proven &&
		 (s32)(now - next_at) >= 0 && net_state() == NET_UP)
		update_check(0);
}

void update_init(void)
{
	conf_load();
	on_trial = our_slot() && g_boot->trial;
	if (hopeless()) {
		update_settle();
		return;
	}
	if (sec[SEC_TRIAL])
		on_trial = 1;
	vol_hold(on_trial);
	if (!on_trial && vol_version() < 3)
		fs_home();
	if (on_trial || disk_read(PREV_LBA, 1, prev) < 0 ||
	    !is_sector0(prev) || !prev[SEC_TRIAL])
		return;
	put(PREV_LBA, sec);
	if (lba_in(prev) == lba_in(sec))
		return;			/* cut off just as it was settled */
	/* A trial that nobody ended: it did not get far enough. */
	strzcpy(skip, trying, sizeof(skip));
	trying[0] = '\0';
	conf_save();
	snprintf(line, sizeof(line), "Version %s did not start properly, so "
		 "this is the one before", skip);
	serial_puts("[orvix] update: ");
	serial_puts(line);
	serial_puts("\n");
	pending = skipped = 1;
}

int update_from(const char *url)
{
	struct url u;

	if (state != ST_IDLE)
		return -1;
	if (strcmp(url, "default") == 0)
		url = DEFAULT_ADDRESS;
	if (!url_parse(url, &u) || !u.https)
		return -1;
	strzcpy(address, url, sizeof(address));
	skip[0] = '\0';
	conf_save();
	return 0;
}

int         update_busy(void)    { return state != ST_IDLE; }
int         update_pending(void) { return pending; }
const char *update_line(void)    { return line; }
const char *update_note(void)    { return note; }
const char *update_address(void) { return address; }

int update_percent(void)
{
	u32 all = stage2_len + kernel_len;

	if (state == ST_FETCH && size)
		return (int)(h->len / (size / 80 + 1));
	if (state == ST_WRITE)
		return 80 + (int)(at / (all / 10 + 1));
	if (state == ST_CHECK)
		return 90 + (int)(at / (all / 10 + 1));
	return -1;
}

/* ------------------------------------------------------------------ *
 * The window
 * ------------------------------------------------------------------ */
#define UW 460
#define UH 212
#define UB_W 128
#define UB_X (w->w - 20 - UB_W)
#define UB_Y (w->h - 52)

static const char *button(void)
{
	if (state != ST_IDLE)
		return NULL;
	return ready ? "Restart now" : pending && version[0] &&
	       compare(version, ORVIX_VERSION) > 0 ? "Install" : "Check now";
}

static void up_draw(struct window *w)
{
	static const char *const how[] = {
		"Orvix keeps itself up to date",
		"Orvix asks before it installs one",
		"Orvix does not look by itself",
	};
	int x = w->x + 20, y = w->y + 18, pc = update_percent();
	int fill;

	fb_text_f(x, y, "Orvix " ORVIX_VERSION, FONT_TITLE, C_TEXT);
	ui_text_fit(x, y + 40, w->w - 40, line, FONT_UI_BOLD, C_TEXT);
	if (pc >= 0) {
		fb_round_rect_aa(x, y + 72, w->w - 40, 6, 3, C_CHIP, 255);
		fill = (w->w - 40) * (pc > 100 ? 100 : pc) / 100;
		if (fill >= 6)
			fb_round_rect_aa(x, y + 72, fill, 6, 3, C_ACCENT, 255);
	} else if (note[0]) {
		ui_text_fit(x, y + 64, w->w - 40, note, FONT_UI, C_TEXT_2);
	}
	ui_hairline(x, w->y + UB_Y - 14, w->w - 40);
	ui_text_fit(x, w->y + UB_Y + (32 - fb_font_line(FONT_UI)) / 2,
		    UB_X - 32, how[cfg(S_UPDATE)], FONT_UI, C_TEXT_2);
	if (button())
		ui_button(w->x + UB_X, w->y + UB_Y, UB_W, 32, button(), 0, 1,
			  BTN_PRIMARY);
}

static void up_press(struct window *w)
{
	if (!button())
		return;
	if (ready)
		sys_restart();
	else
		update_check(pending && version[0]);
	gui_damage_body(w);
}

static void up_click(struct window *w, int x, int y, int down, int dbl)
{
	(void)dbl;
	if (down && ui_hit(x, y, UB_X, UB_Y, UB_W, 32))
		up_press(w);
}

static void up_key(struct window *w, int key)
{
	if (key == '\n')
		up_press(w);
	else if (key == 27)
		win_close(w);
}

static void up_tick(struct window *w)
{
	if (state != ST_IDLE)
		gui_damage_body(w);
}

void app_updates(void)
{
	struct window *w = win_named("Updates");

	if (kept_app("Updates"))
		return;
	if (!w) {
		w = win_open("Updates", (fb_width() - UW) / 2,
			     (fb_height() - UH) / 3, UW, UH);
		if (!w)
			return;
		w->min_w = UW;
		w->min_h = UH;
		w->draw = up_draw;
		w->click = up_click;
		w->key = up_key;
		w->tick = up_tick;
		w->tick_ms = 200;
	}
	w->minimised = 0;
	win_focus(w);
	gui_invalidate();
}
