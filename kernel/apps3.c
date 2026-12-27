/* Orvix OS - storage applications
 *
 * Disks shows the volume the filesystem lives on and lets you force a
 * write, reload from the disk or reformat. Disk Sectors is the layer
 * below that: a raw hex view of any sector on the drive, which is the
 * only honest way to show that the files really are on the disk and not
 * just claimed to be.
 */
#include "gui.h"
#include "update.h"

/* ================================================================== *
 * Disks
 * ================================================================== */
#define DK_HEAD 160			/* summary block above the list */
#define DK_ROW  24
#define DK_LIST 26			/* the heading over it */
#define DK_FOOT 52			/* button strip below it        */

struct disks {
	int  top;			/* first file row shown */
	int  confirm;			/* format needs a second click */
	char status[64];
};

static void dk_say(struct disks *d, const char *s)
{
	strncpy(d->status, s, sizeof(d->status) - 1);
	d->status[sizeof(d->status) - 1] = '\0';
}

static int dk_rows(struct window *w)
{
	int n = (w->h - DK_HEAD - DK_FOOT - DK_LIST - 4) / DK_ROW;

	return n < 1 ? 1 : n;
}

/* A horizontal meter. Full enough to read at a glance, exact figures
 * printed beside it rather than inside it. */
static void dk_meter(int x, int y, int w, u32 used, u32 total)
{
	int fillw;

	if (!total)
		total = 1;
	if (used > total)
		used = total;
	fillw = (int)((u64)used * (u32)(w - 2) / total);

	fb_round_rect_aa(x, y, w, 10, 5, C_FIELD, 255);
	if (used) {
		/* A nearly empty volume still gets a visible sliver, but a
		 * squat rounded rect reads as a dash rather than a stray
		 * dot, which is what a radius of half its width looks like. */
		if (fillw < 6)
			fillw = 6;
		fb_round_rect_aa(x + 1, y + 1, fillw, 8, 2,
				 used * 10 > total * 9 ? C_WARN : C_ACCENT,
				 255);
	}
	fb_round_frame_aa(x, y, w, 10, 5, C_SEP, 255, 1);
}

static void dk_draw(struct window *w)
{
	struct disks *d = w->data;
	char buf[80];
	int x = w->x + 16, y = w->y + 12;
	int listy, i, rows, shown = 0;

	/* ---- the volume itself ---- */
	ui_eyebrow(x, y, "VOLUME", C_TEXT_3);
	snprintf(buf, sizeof(buf), "%s", vol_label());
	fb_text_f(x + ui_eyebrow_w("VOLUME") + 12, y - 3, buf, FONT_TITLE,
		  C_TEXT);

	snprintf(buf, sizeof(buf), "%s  -  %s", vol_status(),
		 vol_mounted() ? "automatic save" : "nothing is being saved");
	fb_text_f(w->x + w->w - 16 - fb_text_wf(buf, FONT_UI), y,
		  buf, FONT_UI, vol_dirty() ? C_WARN : C_TEXT_3);

	y += 30;
	dk_meter(x, y + 4, w->w - 32, vol_used_kb(), vol_total_kb());

	y += 22;
	snprintf(buf, sizeof(buf),
		 "%u KiB of %u KiB used   %u of %u blocks of %u bytes",
		 vol_used_kb(), vol_total_kb(), vol_blocks_used(),
		 vol_blocks(), vol_block_size());
	ui_label(x, y, buf, 0);

	/* ---- the drive under it ---- */
	y += UI_LINE + 8;
	ui_hairline(x, y, w->w - 32);
	y += 10;

	snprintf(buf, sizeof(buf), "%s", disk_model());
	ui_label(x, y, buf, 1);
	snprintf(buf, sizeof(buf), "%u MiB, volume starts at LBA %u",
		 disk_sectors() / 2048, vol_base_lba());
	ui_label(x, y + UI_LINE, buf, 0);

	snprintf(buf, sizeof(buf), "%u syncs   %u mount%s", vol_syncs(),
		 vol_mounts(), vol_mounts() == 1 ? "" : "s");
	ui_label(w->x + w->w - 16 - fb_text_wf(buf, FONT_UI), y, buf, 0);
	snprintf(buf, sizeof(buf), "%u sectors read   %u written   %u errors",
		 disk_reads(), disk_writes(), disk_errors());
	ui_label(w->x + w->w - 16 - fb_text_wf(buf, FONT_UI), y + UI_LINE,
		 buf, 0);

	/* ---- what is on it ---- */
	listy = w->y + DK_HEAD;
	ui_hairline(x, listy - 10, w->w - 32);
	snprintf(buf, sizeof(buf), "%d of %d", fs_count(),
		 vol_max_files());
	ui_eyebrow(x, listy, "FILES AND FOLDERS", C_TEXT_3);
	fb_text_f(w->x + w->w - 16 - fb_text_wf(buf, FONT_UI), listy, buf,
		  FONT_UI, C_TEXT_3);

	listy += DK_LIST;
	rows = dk_rows(w);
	if (d->top > fs_count() - rows)
		d->top = fs_count() - rows;
	if (d->top < 0)
		d->top = 0;

	for (i = d->top; i < fs_count() && shown < rows; i++, shown++) {
		struct fs_file *f = fs_at(i);
		int ry = listy + shown * DK_ROW;
		u32 blocks;

		if (!f)
			break;
		if (shown & 1)
			fb_round_rect_aa(x - 8, ry - 3, w->w - 28, DK_ROW, 6,
					 C_FIELD, 255);

		ui_text_fit(x, ry, w->w - 260, f->name, FONT_UI, C_TEXT);

		blocks = (f->size + vol_block_size() - 1) / vol_block_size();
		if (f->dir) {
			fb_text_f(w->x + w->w - 130, ry, "folder", FONT_UI,
				  C_TEXT_3);
			continue;
		}
		snprintf(buf, sizeof(buf), "%u", f->size);
		fb_text_f(w->x + w->w - 150 - fb_text_wf(buf, FONT_MONO), ry,
			  buf, FONT_MONO, C_TEXT_2);
		snprintf(buf, sizeof(buf), "%u block%s", blocks,
			 blocks == 1 ? "" : "s");
		fb_text_f(w->x + w->w - 130, ry, buf, FONT_UI, C_TEXT_3);
	}
	if (fs_count() > rows)
		ui_scrollbar(w->x + w->w - 14, listy, rows * DK_ROW, d->top,
			     fs_count(), rows);

	/* ---- actions ---- */
	{
		int by = w->y + w->h - 42;

		fb_fill(w->x, w->y + w->h - DK_FOOT, w->w, DK_FOOT, C_HEAD);
		ui_hairline(w->x, w->y + w->h - DK_FOOT, w->w);

		ui_button(w->x + 12, by, 94, 30, "Sync now", 0,
			  vol_mounted(), vol_dirty() ? BTN_PRIMARY
						     : BTN_NORMAL);
		ui_button(w->x + 114, by, 94, 30, "Reload", 0, vol_mounted(),
			  BTN_NORMAL);
		ui_button(w->x + w->w - 118, by, 106, 30,
			  d->confirm ? "Format now" : "Format...", 0,
			  vol_mounted(), d->confirm ? BTN_PRIMARY : BTN_QUIET);

		fb_text_f(w->x + 220, by + (30 - UI_LINE) / 2, d->status,
			  FONT_UI, d->confirm ? C_WARN : C_TEXT_3);
	}
}

static void dk_click(struct window *w, int mx, int my, int down, int dbl)
{
	struct disks *d = w->data;
	int by = w->h - 42;

	if (!down)
		return;

	if (ui_hit(mx, my, 12, by, 94, 30)) {
		int n = vol_sync();
		char buf[64];

		if (n < 0)
			dk_say(d, "write failed");
		else
			snprintf(buf, sizeof(buf), "wrote %d files to disk",
				 n), dk_say(d, buf);
		d->confirm = 0;
	} else if (ui_hit(mx, my, 114, by, 94, 30)) {
		int n = vol_load();
		char buf[64];

		snprintf(buf, sizeof(buf), "reloaded %d files from disk", n);
		dk_say(d, buf);
		d->confirm = 0;
	} else if (ui_hit(mx, my, w->w - 118, by, 106, 30)) {
		/* Two clicks: everything on the disk that is not in memory
		 * goes, which for a volume that would not mount is all of it. */
		if (!d->confirm) {
			d->confirm = 1;
			dk_say(d, "rewrites the disk from the files in memory");
		} else {
			d->confirm = 0;
			if (vol_format("Orvix") < 0) {
				dk_say(d, "format failed");
			} else {
				vol_sync();	/* lay the live files back down */
				dk_say(d, "volume reformatted");
			}
		}
	} else if (my > DK_HEAD && dbl) {
		int rows = dk_rows(w);
		int idx = d->top + (my - DK_HEAD - DK_LIST + 3) / DK_ROW;
		struct fs_file *f;

		if (idx >= 0 && idx < fs_count() && idx < d->top + rows) {
			f = fs_at(idx);
			if (f)
				app_open_file(f->name);
		}
	}
	gui_damage_body(w);
}

static void dk_wheel(struct window *w, int notches)
{
	struct disks *d = w->data;

	d->top -= notches * cfg(S_WHEEL);
	gui_damage_body(w);
}

void app_disks(void)
{
	struct window *w;
	struct disks *d;

	if (kept_app("Disks"))
		return;
	w = win_open("Disks", 150, 90, 600, 510);
	if (!w)
		return;
	d = kcalloc(1, sizeof(*d));
	if (!d) {
		win_close(w);
		return;
	}
	dk_say(d, vol_mounted() ? "" : "no volume: nothing is being saved");

	w->data   = d;
	w->draw   = dk_draw;
	w->click  = dk_click;
	w->wheel  = dk_wheel;
	w->min_w  = 460;
	w->min_h  = 320;
	/* The counters move on their own, so the window refreshes itself
	 * rather than only when something is clicked. */
	w->tick    = gui_damage_body;
	w->tick_ms = 500;
	win_focus(w);
}

/* ================================================================== *
 * Disk Sectors - a raw hex view of the drive
 * ================================================================== */
struct sectors {
	u32 lba;
	u32 first;			/* where the system starts */
	u8  buf[512];
	int loaded;
	int failed;
};

static void sc_load(struct sectors *s)
{
	s->failed = 0;
	memset(s->buf, 0, sizeof(s->buf));
	if (!disk_present() || s->lba >= disk_sectors()) {
		s->failed = 1;
		return;
	}
	if (disk_read(s->lba, 1, s->buf) < 0)
		s->failed = 1;
	s->loaded = 1;
}

static void sc_goto(struct sectors *s, u32 lba)
{
	if (disk_present() && lba >= disk_sectors())
		lba = disk_sectors() - 1;
	s->lba = lba;
	sc_load(s);
}

#define SC_BAR 44

static void sc_draw(struct window *w)
{
	struct sectors *s = w->data;
	char buf[128];
	int cw = term_cw(), ch = term_ch();
	int x = w->x + 12, y = w->y + SC_BAR + 10;
	int rows = (w->h - SC_BAR - 20) / ch;
	int r, c;
	const char *what;

	/* ---- toolbar ---- */
	fb_fill(w->x, w->y, w->w, SC_BAR, C_HEAD);
	ui_hairline(w->x, w->y + SC_BAR - 1, w->w);
	ui_arrow(w->x + 12, w->y + 8, 34, 28, -1);
	ui_arrow(w->x + 50, w->y + 8, 34, 28, 1);
	ui_button(w->x + 92, w->y + 8, 56, 28, "Boot", 0, 1, BTN_NORMAL);
	ui_button(w->x + 152, w->y + 8, 72, 28, "Volume", 0, 1, BTN_NORMAL);

	snprintf(buf, sizeof(buf), "LBA %u   offset %u KiB", s->lba,
		 s->lba / 2);
	fb_text_f(w->x + 240, w->y + 8 + (28 - UI_LINE) / 2, buf,
		  FONT_UI_BOLD, C_TEXT);

	/* Name the sector, so the dump is not just a wall of hex. */
	if (s->lba == 0)
		what = "boot sector";
	else if (s->lba < 67584 && s->first != 1)
		what = s->lba - s->first < 2047 ? "system, first slot" :
		       "the rest of orvix.iso";
	else if (s->lba < 32)
		what = "stage 2 loader";
	else if (s->lba < 2048)
		what = "system, first slot";
	else if (s->lba < 67584)
		what = "EFI partition";
	else if (s->lba == 67584)
		what = "the boot sector before";
	else if (s->lba < vol_base_lba())
		what = "system, second slot";
	else if (s->lba == vol_base_lba())
		what = "volume superblock";
	else if (s->lba < vol_base_lba() + 17)
		what = "volume allocation table";
	else if (s->lba < vol_base_lba() + 25)
		what = "volume directory";
	else if (s->lba >= vol_base_lba() + 32 + vol_blocks() * 8 &&
		 s->lba < vol_base_lba() + 32 + vol_blocks() * 8 + 24)
		what = "volume tables, second copy";
	else if (s->lba >= vol_base_lba() + 32 + vol_blocks() * 8 + 24)
		what = "past the volume";
	else
		what = "volume data";
	fb_text_f(w->x + w->w - 12 - fb_text_wf(what, FONT_UI),
		  w->y + 8 + (28 - UI_LINE) / 2, what, FONT_UI, C_ACCENT_T);

	if (s->failed) {
		ui_label(x, y, disk_present() ? "sector is past the end of"
					       " the disk"
					     : "no disk to read", 1);
		return;
	}

	/* ---- the dump: 16 bytes a row, hex then characters ---- */
	if (rows > 32)
		rows = 32;
	for (r = 0; r < rows; r++) {
		int ry = y + r * ch;
		int px = x;

		snprintf(buf, sizeof(buf), "%03x", r * 16);
		fb_text_f(px, ry, buf, FONT_MONO, C_TEXT_3);
		px += cw * 5;

		for (c = 0; c < 16; c++) {
			u8 v = s->buf[r * 16 + c];

			snprintf(buf, sizeof(buf), "%02x", v);
			fb_text_f(px, ry, buf, FONT_MONO,
				  v ? C_TEXT : C_TEXT_3);
			px += cw * 2 + (c == 7 ? cw + cw / 2 : cw / 2 + 2);
		}

		px += cw;
		for (c = 0; c < 16; c++) {
			u8 v = s->buf[r * 16 + c];
			char one[2];

			one[0] = (v >= 0x20 && v < 0x7f) ? (char)v : '.';
			one[1] = '\0';
			fb_text_f(px, ry, one, FONT_MONO,
				  one[0] == '.' ? C_TEXT_3 : C_TEXT_2);
			px += cw;
		}
	}

	if (rows < 32) {
		snprintf(buf, sizeof(buf),
			 "showing %d of 32 rows - make the window taller",
			 rows);
		fb_text_f(x, y + rows * ch + 4, buf, FONT_UI, C_TEXT_3);
	}
}

static void sc_click(struct window *w, int mx, int my, int down, int dbl)
{
	struct sectors *s = w->data;

	if (!down || my >= SC_BAR)
		return;
	if (ui_hit(mx, my, 12, 8, 34, 28) && s->lba)
		sc_goto(s, s->lba - 1);
	else if (ui_hit(mx, my, 50, 8, 34, 28))
		sc_goto(s, s->lba + 1);
	else if (ui_hit(mx, my, 92, 8, 56, 28))
		sc_goto(s, 0);
	else if (ui_hit(mx, my, 152, 8, 72, 28))
		sc_goto(s, vol_base_lba());
	gui_damage_body(w);
}

static void sc_key(struct window *w, int key)
{
	struct sectors *s = w->data;

	switch (key) {
	case KEY_RIGHT:
	case KEY_DOWN:  sc_goto(s, s->lba + 1); break;
	case KEY_LEFT:
	case KEY_UP:    if (s->lba) sc_goto(s, s->lba - 1); break;
	case KEY_PGDN:  sc_goto(s, s->lba + 16); break;
	case KEY_PGUP:  sc_goto(s, s->lba > 16 ? s->lba - 16 : 0); break;
	case KEY_HOME:  sc_goto(s, 0); break;
	case 'v': case 'V': sc_goto(s, vol_base_lba()); break;
	default: return;
	}
	gui_damage_body(w);
}

static void sc_wheel(struct window *w, int notches)
{
	struct sectors *s = w->data;

	if (notches > 0 && s->lba >= (u32)notches)
		sc_goto(s, s->lba - (u32)notches);
	else if (notches < 0)
		sc_goto(s, s->lba + (u32)(-notches));
	gui_damage_body(w);
}

void app_sectors(void)
{
	struct window *w;
	struct sectors *s;

	if (kept_app("Sectors"))
		return;
	w = win_open("Disk Sectors", 190, 120, 700, 480);
	if (!w)
		return;
	s = kcalloc(1, sizeof(*s));
	if (!s) {
		win_close(w);
		return;
	}
	s->first = update_first();
	sc_goto(s, vol_base_lba());

	w->data  = s;
	w->draw  = sc_draw;
	w->click = sc_click;
	w->key   = sc_key;
	w->wheel = sc_wheel;
	w->min_w = 560;
	w->min_h = 260;
	win_focus(w);
}
