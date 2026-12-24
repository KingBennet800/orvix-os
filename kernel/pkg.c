/* Orvix OS - the package manager
 *
 * Packages come from two places. Some are a catalogue compiled into the
 * kernel, always there to install. The rest arrive as .opk files, from the
 * web or the volume, and can bring programs of their own (opk.c). Both end
 * up in one list. Installing copies a package's files to the volume and
 * puts its application, if it has one, on the rail.
 *
 * The .opk itself is kept on the volume for as long as it is installed:
 * programs are loaded out of it, and it says which files are whose.
 *
 * Which packages are installed is itself persisted, to pkg.state on the
 * volume, so the set you chose is still the set you have after a reboot.
 *
 * What makes it a package manager rather than a file copier is the
 * bookkeeping: versions, dependencies resolved recursively before install,
 * and reverse-dependency checks that refuse a removal which would strand
 * something else.
 */
#include "include/orvix.h"
#include "opk.h"
#include "gui.h"

/* ------------------------------------------------------------------ *
 * Payloads
 * ------------------------------------------------------------------ */
static const char doc_welcome[] =
	"Orvix Package Manager\n"
	"\n"
	"Some packages are built into Orvix. Others come as .opk files, from\n"
	"the web or from this volume, and those can bring programs with them.\n"
	"\n"
	"  pkg list              every package, installed ones marked\n"
	"  pkg info <name>       version, size, dependencies, file list\n"
	"  pkg search <text>     match names and summaries\n"
	"  pkg install <name>    pulls in dependencies first\n"
	"  pkg install <x.opk>   from a file on the volume\n"
	"  pkg install <url>     from the web\n"
	"  pkg remove <name>     refused if something still depends on it\n"
	"  pkg installed         just what is installed\n"
	"\n"
	"A program in a package has full control of the machine, and packages\n"
	"are not signed. Install them from places you trust.\n"
	"\n"
	"The installed set is recorded in pkg.state on the volume, so it\n"
	"survives a reboot along with the files.\n";

static const char doc_osdev[] =
	"Notes on bringing up an x86 machine\n"
	"\n"
	"1. The BIOS reads sector 0 to 0x7C00 and jumps there in real mode,\n"
	"   with DL holding the drive you came from. You get 512 bytes.\n"
	"\n"
	"2. Real mode can only reach 1 MiB, and only if the A20 line is open.\n"
	"   Try the BIOS first, then the keyboard controller, then port 0x92.\n"
	"\n"
	"3. Protected mode needs a GDT before you set CR0.PE, and a far jump\n"
	"   immediately after to reload CS.\n"
	"\n"
	"4. Remap the 8259 PICs. Out of reset their IRQs land on vectors 8-15,\n"
	"   which collide with the CPU's own exception vectors, so a double\n"
	"   fault and a timer tick become indistinguishable.\n"
	"\n"
	"5. Ask the BIOS for the memory map with INT 15h/E820 while you still\n"
	"   can. After the switch there is no BIOS left to ask.\n";

static const char doc_mouse[] =
	"The PS/2 mouse, briefly\n"
	"\n"
	"It hangs off the 8042 keyboard controller's auxiliary port and\n"
	"interrupts on IRQ12. Enable the port with controller command 0xA8,\n"
	"then set bit 1 of the config byte so the IRQ is actually delivered.\n"
	"\n"
	"Commands go to the device by writing 0xD4 first; every one is\n"
	"acknowledged with 0xFA.\n"
	"\n"
	"Packets are three bytes. Byte 0 carries the buttons, two sign bits\n"
	"and two overflow bits, and bit 3 is always set -- which is the only\n"
	"way back to a known state if a byte is ever dropped.\n"
	"\n"
	"Sample rates 200, 100, 80 in a row are a magic knock: a wheel mouse\n"
	"answers 0x03 to the following identify and switches to four bytes.\n";

static const char doc_colophon[] =
	"Orvix OS\n"
	"\n"
	"A 32-bit protected-mode operating system written from scratch: its\n"
	"own two-stage BIOS bootloader, GDT and IDT, 8259 remap, frame\n"
	"allocator, paging, PS/2 keyboard and mouse drivers, a VESA\n"
	"framebuffer, a window manager and this package manager.\n"
	"\n"
	"No Linux, no BSD, no libc, no GUI toolkit.\n";

static const char data_quotes[] =
	"Those who do not understand Unix are condemned to reinvent it,\n"
	"poorly.\n"
	"\n"
	"A program that produces incorrect results twice as fast is\n"
	"infinitely slower.\n"
	"\n"
	"Making a program faster is easy; making it correct is hard.\n";

static const char data_pattern[] =
	"Desktop patterns are 8x8 bitmaps tiled across the screen. A 50%\n"
	"checkerboard reads as solid grey at normal viewing distance, which\n"
	"is exactly why the original desktop used one.\n";


static const char doc_volume[] =
	"The Orvix Volume\n"
	"\n"
	"Files are kept on a filesystem written to the boot disk itself,\n"
	"34 MiB in, past the kernel and the EFI partition.\n"
	"\n"
	"  sector  0       superblock: magic, size, label, sync count\n"
	"  sectors 1-16    allocation table, one 16-bit entry per block\n"
	"  sectors 17-24   directory, 64 entries of 64 bytes\n"
	"  sectors 32+     data, in 4 KiB blocks\n"
	"  after the data  a second table and directory\n"
	"\n"
	"The allocation table is also the free map: 0 means the block is\n"
	"free, 0xffff ends a file, anything else is the next block. One\n"
	"structure instead of a bitmap plus extents means there is only one\n"
	"thing to keep consistent.\n"
	"\n"
	"A save never writes over the one before it. Files go into free\n"
	"blocks, the table and directory into whichever copy is not in\n"
	"use, and last of all the superblock is changed to point at it.\n"
	"Lose power at any moment and the disk still holds one whole\n"
	"save, the old one or the new one.\n"
	"\n"
	"Writes are batched: the volume waits about a second after the last\n"
	"change before touching the disk. Run 'sync' to force it, 'df' to\n"
	"see how full it is.\n";

static const char doc_sound[] =
	"Making a noise with the PIT\n"
	"\n"
	"Channel 2 of the 8254 timer is wired to the speaker rather than to\n"
	"an interrupt. Program it in mode 3 (square wave) with divisor\n"
	"1193182/Hz, then set bits 0 and 1 of port 0x61 to gate the output\n"
	"through to the cone.\n"
	"\n"
	"Only those two bits: the rest of 0x61 belongs to the chipset.\n";

/* ------------------------------------------------------------------ *
 * Catalogue
 * ------------------------------------------------------------------ */
struct pkg_file {
	const char *name;
	const char *data;
};

struct pkg {
	const char *name;
	const char *version;
	const char *summary;
	const char *category;
	const char *deps[OPK_DEPS];
	struct pkg_file files[OPK_FILES];
	int   app;			/* APP_* this package switches on */
	int   essential;		/* refuse removal */
	struct opk *opk;		/* where it came from, or NULL */
};

static struct pkg repo[64] = {
	{ "orvix-base", "1.0.0",
	  "Core documents and the package manager's own help",
	  "system", { NULL },
	  { { "welcome.txt", doc_welcome },
	    { "colophon.txt", doc_colophon } },
	  APP_NONE, 1, NULL },

	{ "orvix-docs", "1.2.0",
	  "Notes on x86 bring-up and the PS/2 mouse",
	  "docs", { "orvix-base", NULL },
	  { { "osdev-notes.txt", doc_osdev },
	    { "ps2-mouse.txt", doc_mouse } },
	  APP_NONE, 0, NULL },

	{ "quotes", "0.3.1",
	  "A handful of programming aphorisms",
	  "docs", { NULL },
	  { { "quotes.txt", data_quotes } },
	  APP_NONE, 0, NULL },

	{ "patterns", "1.0.0",
	  "Notes on desktop patterns",
	  "docs", { NULL },
	  { { "patterns.txt", data_pattern } },
	  APP_NONE, 0, NULL },

	{ "notepad", "2.0.0",
	  "A text editor for the files on the volume",
	  "apps", { "orvix-base", NULL },
	  { { NULL, NULL } },
	  APP_NOTEPAD, 0, NULL },

	{ "puzzle", "1.0.2",
	  "The sliding fifteen puzzle",
	  "games", { NULL },
	  { { NULL, NULL } },
	  APP_PUZZLE, 0, NULL },

	{ "clock", "2.0.0",
	  "An analogue clock driven by the CMOS RTC",
	  "apps", { NULL },
	  { { NULL, NULL } },
	  APP_CLOCK, 0, NULL },

	{ "paint", "2.0.0",
	  "Drawing in colour, saved as PNG pictures",
	  "apps", { "patterns", NULL },
	  { { NULL, NULL } },
	  APP_PAINT, 0, NULL },

	{ "monitor", "1.0.0",
	  "Live memory and uptime graphs",
	  "system", { "orvix-base", NULL },
	  { { NULL, NULL } },
	  APP_MONITOR, 0, NULL },
	{ "orvix-storage", "1.0.0",
	  "How the on-disk volume is laid out",
	  "docs", { "orvix-base", NULL },
	  { { "volume.txt", doc_volume } },
	  APP_NONE, 0, NULL },

	{ "calendar", "1.0.0",
	  "A month at a time, with notes kept on the volume",
	  "apps", { "orvix-base", NULL },
	  { { NULL, NULL } },
	  APP_CALENDAR, 0, NULL },

	{ "sheet", "1.0.0",
	  "A small spreadsheet with formulas, saved to disk",
	  "apps", { "orvix-base", NULL },
	  { { NULL, NULL } },
	  APP_SHEET, 0, NULL },

	{ "snake", "1.2.0",
	  "The snake, with a high score that outlives the reboot",
	  "games", { NULL },
	  { { NULL, NULL } },
	  APP_SNAKE, 0, NULL },

	{ "tones", "0.5.0",
	  "A step sequencer: eight notes, sixteen steps",
	  "apps", { "soundnotes", NULL },
	  { { NULL, NULL } },
	  APP_TONES, 0, NULL },

	{ "doom", "1.9",
	  "Doom, on the id Software engine, with the shareware episode",
	  "games", { NULL },
	  { { NULL, NULL } },
	  APP_DOOM, 0, NULL },

	{ "soundnotes", "1.0.0",
	  "Notes on driving the PC speaker from the PIT",
	  "docs", { NULL },
	  { { "pc-speaker.txt", doc_sound } },
	  APP_NONE, 0, NULL },
};

#define REPO_MAX ((int)(sizeof(repo) / sizeof(repo[0])))
static int npkg;			/* the catalogue, then what was added */

static u8 installed[REPO_MAX];
static int restored;		/* the set came off the volume, not defaults */

/* ------------------------------------------------------------------ *
 * Helpers
 * ------------------------------------------------------------------ */
static int pkg_index(const char *name)
{
	int i;

	for (i = 0; i < npkg; i++)
		if (strcmp(repo[i].name, name) == 0)
			return i;
	return -1;
}

static u32 pkg_bytes(const struct pkg *p)
{
	u32 n = 0;
	int i;

	if (p->opk)
		return p->opk->bytes;
	for (i = 0; i < OPK_FILES && p->files[i].name; i++)
		n += (u32)strlen(p->files[i].data);
	if (p->app != APP_NONE)
		n += 2048;		/* nominal size for the applet */
	return n;
}

int  pkg_count(void)              { return npkg; }
int  pkg_is_installed(int i)      { return (i >= 0 && i < npkg) && installed[i]; }
const char *pkg_name(int i)       { return repo[i].name; }
const char *pkg_version(int i)    { return repo[i].version; }
const char *pkg_summary(int i)    { return repo[i].summary; }
const char *pkg_category(int i)   { return repo[i].category; }
u32  pkg_size(int i)              { return pkg_bytes(&repo[i]); }
int  pkg_app(int i)               { return repo[i].app; }
int  pkg_find(const char *name)   { return pkg_index(name); }

/* Is any installed package depending on `idx`? */
static int required_by(int idx, const char **who)
{
	int i, d;

	for (i = 0; i < npkg; i++) {
		if (!installed[i] || i == idx)
			continue;
		for (d = 0; d < OPK_DEPS && repo[i].deps[d]; d++) {
			if (strcmp(repo[i].deps[d], repo[idx].name) == 0) {
				if (who)
					*who = repo[i].name;
				return 1;
			}
		}
	}
	return 0;
}

/* ------------------------------------------------------------------ *
 * Install / remove
 * ------------------------------------------------------------------ */
static int install_index(int idx, int depth, void (*say)(const char *, ...))
{
	struct pkg *p;
	int d, f;

	if (idx < 0 || idx >= npkg)
		return PKG_ENOENT;
	if (installed[idx])
		return PKG_ALREADY;
	if (depth > 8)
		return PKG_EDEPTH;

	p = &repo[idx];

	/* dependencies first, depth first */
	for (d = 0; d < OPK_DEPS && p->deps[d]; d++) {
		int di = pkg_index(p->deps[d]);

		if (di < 0)
			return PKG_EDEP;
		if (!installed[di]) {
			int r = install_index(di, depth + 1, say);

			if (r != PKG_OK && r != PKG_ALREADY)
				return r;
			if (say)
				say("  pulled in dependency %s %s\n",
				    repo[di].name, repo[di].version);
		}
	}

	for (f = 0; f < OPK_FILES && p->files[f].name; f++) {
		const char *d2 = p->files[f].data;

		if (fs_write(p->files[f].name, d2, (u32)strlen(d2)) < 0)
			return PKG_ENOSPC;
	}

	installed[idx] = 1;
	if (p->app != APP_NONE)
		apps_register(p->app);
	return PKG_OK;
}

/* ------------------------------------------------------------------ *
 * Packages from files
 * ------------------------------------------------------------------ */
static int app_used[OPK_MAX];

static void archive_name(const char *name, char *out)
{
	snprintf(out, FS_NAME_MAX, "%s.opk", name);
}

static int by_app(int id)
{
	int i;

	for (i = 0; i < npkg; i++)
		if (repo[i].opk && repo[i].app == id)
			return i;
	return -1;
}

static int same_file(const struct fs_file *f, const u8 *d, u32 n)
{
	return f && f->size == n && !memcmp(f->data, d, n);
}

/* Put a package that has been read into the list. Its strings live in
 * `o`, which it keeps; the bytes stay in the archive on the volume. */
static int list_add(struct opk *o)
{
	struct pkg *p;
	int i, k;

	for (k = 0; o->prog && k < OPK_MAX && app_used[k]; k++)
		;
	if (npkg >= REPO_MAX || k == OPK_MAX)
		return -1;
	p = &repo[npkg];
	memset(p, 0, sizeof(*p));
	p->name = o->name;
	p->version = o->version;
	p->summary = o->summary;
	p->category = o->category;
	for (i = 0; i < o->ndeps; i++)
		p->deps[i] = o->deps[i];
	for (i = 0; i < o->nfiles; i++)
		p->files[i].name = o->files[i].name;
	p->opk = o;
	if (o->prog)
		app_used[k] = 1;
	p->app = o->prog ? APP_COUNT + k : APP_NONE;
	installed[npkg] = 1;
	if (o->prog) {
		int g = !strcmp(o->category, "games") ? 1 :
			!strcmp(o->category, "system") ? 2 : 0;

		rail_add(APP_COUNT + k, o->title, g);
	}
	/* The archive can move in memory whenever the volume changes, so
	 * nothing may point into it for longer than a moment. */
	for (i = 0; i < o->nfiles; i++)
		o->files[i].data = NULL;
	o->prog = o->prog ? (const u8 *)1 : NULL;
	return npkg++;
}

static void list_drop(int i)
{
	struct pkg *p = &repo[i];
	int id = p->app;

	if (id != APP_NONE) {
		rail_drop(id);
		app_used[id - APP_COUNT] = 0;
	}
	kfree(p->opk);
	for (; i < npkg - 1; i++) {
		repo[i] = repo[i + 1];
		installed[i] = installed[i + 1];
	}
	npkg--;
	installed[npkg] = 0;
}

/* Delete its files, except those that are not what it brought any more. */
static void drop_files(int i)
{
	char arc[FS_NAME_MAX];
	struct fs_file *a;
	struct opk *o;
	int k;

	archive_name(repo[i].name, arc);
	a = fs_find(arc);
	o = kmalloc(sizeof(*o));
	if (a && o && !opk_read((u8 *)a->data, a->size, o))
		for (k = 0; k < o->nfiles; k++)
			if (same_file(fs_find(o->files[k].name),
				      o->files[k].data, o->files[k].n))
				fs_delete(o->files[k].name);
	kfree(o);
	fs_delete(arc);
}

static int owns(int i, const char *file)
{
	int k;

	for (k = 0; i >= 0 && k < OPK_FILES && repo[i].files[k].name; k++)
		if (!strcmp(repo[i].files[k].name, file))
			return 1;
	return 0;
}

/* Install the package at `d`. If it does not work out, `why` says so and
 * nothing has changed. */
int pkg_add(const u8 *d, u32 n, char *why, int size)
{
	struct opk *o = kmalloc(sizeof(*o));
	const char *bad;
	struct fs_file *a;
	char arc[FS_NAME_MAX];
	int i, old, k, slots = 0;
	u32 room = 0;

	why[0] = '\0';
	if (!o)
		return PKG_ENOSPC;
	bad = opk_read(d, n, o);
	if (bad) {
		strzcpy(why, bad, (size_t)size);
		goto no;
	}
	old = pkg_index(o->name);
	if (old >= 0 && !repo[old].opk) {
		snprintf(why, (size_t)size, "Orvix already has a package "
			 "called %s.", o->name);
		goto no;
	}
	if (old >= 0 && repo[old].app != APP_NONE &&
	    app_window(repo[old].app)) {
		snprintf(why, (size_t)size, "%s is open. Close it first.",
			 repo[old].opk->title);
		goto no;
	}
	for (i = 0; i < o->ndeps; i++) {
		if (!strcmp(o->deps[i], o->name) ||
		    pkg_index(o->deps[i]) < 0) {
			snprintf(why, (size_t)size, "It needs %s, which is "
				 "not here. Install that first.", o->deps[i]);
			goto no;
		}
	}
	archive_name(o->name, arc);
	a = fs_find(arc);
	if (a && old < 0 && !same_file(a, d, n)) {
		struct opk *b = kmalloc(sizeof(*b));
		int other = !b || opk_read((u8 *)a->data, a->size, b) ||
			    strcmp(b->name, o->name);

		kfree(b);
		if (other) {
			snprintf(why, (size_t)size, "There is a file of yours "
				 "called %s in the way.", arc);
			goto no;
		}
	}
	slots += !a;
	for (i = 0; i < o->nfiles; i++) {
		struct fs_file *f = fs_find(o->files[i].name);

		for (k = 0; k < i; k++)
			if (!strcmp(o->files[k].name, o->files[i].name)) {
				strzcpy(why, "The package is damaged.",
					(size_t)size);
				goto no;
			}
		if (f && !owns(old, f->name) &&
		    !same_file(f, o->files[i].data, o->files[i].n)) {
			snprintf(why, (size_t)size, "There is already a file "
				 "called %s, and it is not this one.", f->name);
			goto no;
		}
		slots += !f;
		room += o->files[i].n;
	}
	for (i = k = 0; i < npkg; i++)
		k += repo[i].opk != NULL;
	if (old < 0 && (k >= OPK_MAX || npkg >= REPO_MAX)) {
		snprintf(why, (size_t)size, "There are %d added packages, "
			 "which is all there is room for.", OPK_MAX);
		goto no;
	}
	if (fs_count() + slots > FS_MAX_FILES ||
	    heap_total() - heap_used() < room + n + 65536 ||
	    (vol_mounted() && (room + n) / 1024 + 16 >
			      vol_total_kb() - vol_used_kb())) {
		strzcpy(why, "There is not enough room for it.", (size_t)size);
		goto no;
	}

	for (i = 0; i < o->ndeps; i++) {
		int r = install_index(pkg_index(o->deps[i]), 1, NULL);

		if (r != PKG_OK && r != PKG_ALREADY) {
			snprintf(why, (size_t)size, "%s: %s", o->deps[i],
				 pkg_strerror(r));
			goto no;
		}
	}
	if (old >= 0) {
		drop_files(old);
		list_drop(old);
	}
	/* `d` may be the very file this would write over. */
	a = fs_find(arc);
	if ((!same_file(a, d, n) && fs_write(arc, (const char *)d, n) < 0) ||
	    !fs_find(arc))
		goto full;
	for (i = 0; i < o->nfiles; i++)
		if (fs_write(o->files[i].name, (const char *)o->files[i].data,
			     o->files[i].n) < 0)
			goto full;
	if (list_add(o) < 0)
		goto full;
	pkg_write_state();
	return PKG_OK;
full:
	for (i = 0; i < o->nfiles; i++)
		fs_delete(o->files[i].name);
	fs_delete(arc);
	pkg_write_state();
	strzcpy(why, "The volume is full.", (size_t)size);
	kfree(o);
	return PKG_ENOSPC;
no:
	kfree(o);
	return PKG_EBAD;
}

/* One that pkg.state says is installed: its archive should be here. */
static int restore_added(const char *name)
{
	char arc[FS_NAME_MAX];
	struct fs_file *f;
	struct opk *o;
	const char *bad;

	if (strlen(name) > 20)
		return 0;
	archive_name(name, arc);
	f = fs_find(arc);
	o = f ? kmalloc(sizeof(*o)) : NULL;
	if (!o)
		return 0;
	bad = opk_read((u8 *)f->data, f->size, o);
	if (bad || strcmp(o->name, name) || pkg_index(name) >= 0 ||
	    list_add(o) < 0) {
		kprintf("package %s left out: %s\n", arc, bad ? bad : "no room");
		kfree(o);
		return 0;
	}
	return 1;
}

int pkg_is_added(int i) { return repo[i].opk != NULL; }

int pkg_run_app(int id)
{
	int i = by_app(id);
	char arc[FS_NAME_MAX];
	struct window *w = app_window(id);
	struct fs_file *f;
	struct opk *o;
	const char *bad = "Its .opk file is gone from the volume.";

	if (i < 0)
		return 0;
	if (w) {
		win_focus(w);
		return 1;
	}
	archive_name(repo[i].name, arc);
	f = fs_find(arc);
	o = kmalloc(sizeof(*o));
	if (f && o)
		bad = opk_read((u8 *)f->data, f->size, o);
	/* Only what was agreed to, not what has the same name now. */
	if (f && o && !bad && memcmp(o->sha, repo[i].opk->sha, 32))
		bad = "Its .opk file is a different one now.";
	if (f && o && !bad)
		bad = opk_run(o, id);
	kfree(o);
	if (bad)
		app_alert(repo[i].opk->title, "It could not be started.", bad);
	return !bad;
}

int pkg_launch(const char *name)
{
	int i = pkg_index(name);

	if (i < 0 || !installed[i] || repo[i].app == APP_NONE)
		return 0;
	apps_launch(repo[i].app);
	return 1;
}

void pkg_app_icon(int id, int cx, int cy, u32 ink)
{
	int i = by_app(id);

	if (i >= 0)
		opk_draw_icon(repo[i].opk->icon, repo[i].opk->nicon, cx, cy,
			      ink);
}

const char *pkg_app_title(int id)
{
	int i = by_app(id);

	return i >= 0 ? repo[i].opk->title : "";
}

int pkg_install(const char *name, void (*say)(const char *, ...))
{
	int r = install_index(pkg_index(name), 0, say);

	if (r == PKG_OK)
		pkg_write_state();
	return r;
}

int pkg_remove(const char *name, const char **blocker)
{
	int idx = pkg_index(name);
	struct pkg *p;
	int f;

	if (idx < 0)
		return PKG_ENOENT;
	if (!installed[idx])
		return PKG_NOTINST;

	p = &repo[idx];
	if (p->essential)
		return PKG_ESSENTIAL;
	if (required_by(idx, blocker))
		return PKG_EREQUIRED;

	if (p->opk) {
		struct window *w = p->app ? app_window(p->app) : NULL;

		if (w)
			win_close(w);
		drop_files(idx);
		list_drop(idx);
		pkg_write_state();
		return PKG_OK;
	}
	for (f = 0; f < OPK_FILES && p->files[f].name; f++)
		fs_delete(p->files[f].name);

	installed[idx] = 0;
	if (p->app != APP_NONE)
		apps_unregister(p->app);
	pkg_write_state();
	return PKG_OK;
}

const char *pkg_strerror(int code)
{
	switch (code) {
	case PKG_OK:         return "ok";
	case PKG_ALREADY:    return "already installed";
	case PKG_NOTINST:    return "not installed";
	case PKG_ENOENT:     return "no such package";
	case PKG_EDEP:       return "a dependency is missing from the repository";
	case PKG_EDEPTH:     return "dependency chain too deep";
	case PKG_ENOSPC:     return "out of space on the volume";
	case PKG_EREQUIRED:  return "another installed package depends on it";
	case PKG_EBAD:       return "it cannot be installed";
	case PKG_ESSENTIAL:  return "essential package, refusing to remove";
	default:             return "unknown error";
	}
}

void pkg_deps_of(int i, const char **out, int *n)
{
	int d;

	*n = 0;
	for (d = 0; d < OPK_DEPS && repo[i].deps[d]; d++)
		out[(*n)++] = repo[i].deps[d];
}

void pkg_files_of(int i, const char **out, int *n)
{
	int f;

	*n = 0;
	for (f = 0; f < OPK_FILES && repo[i].files[f].name; f++)
		out[(*n)++] = repo[i].files[f].name;
}

u32 pkg_installed_bytes(void)
{
	u32 n = 0;
	int i;

	for (i = 0; i < npkg; i++)
		if (installed[i])
			n += pkg_bytes(&repo[i]);
	return n;
}

int pkg_installed_count(void)
{
	int i, n = 0;

	for (i = 0; i < npkg; i++)
		if (installed[i])
			n++;
	return n;
}

/* ------------------------------------------------------------------ *
 * Remembering what is installed
 *
 * pkg.state is one package name per line. It is written on every change
 * and read at boot, before the desktop exists, so the rail comes up with
 * exactly the applications that were there when the machine went down.
 * ------------------------------------------------------------------ */
int pkg_write_state(void)
{
	char out[2048];
	int i, n = 0;

	n += snprintf(out + n, sizeof(out) - n,
		      "# packages installed on this volume\n");
	for (i = 0; i < npkg; i++) {
		if (!installed[i])
			continue;
		if (n > (int)sizeof(out) - 48)
			break;
		n += snprintf(out + n, sizeof(out) - n, "%s\n", repo[i].name);
	}
	return fs_write("pkg.state", out, (u32)n);
}

static int read_state(void)
{
	struct fs_file *f = fs_find("pkg.state");
	const char *p;
	int n = 0;

	if (!f || !f->size)
		return 0;

	for (p = f->data; *p; ) {
		char name[40];
		int k = 0;

		while (*p == ' ' || *p == '\t')
			p++;
		if (*p == '#') {
			while (*p && *p != '\n')
				p++;
		}
		while (*p && *p != '\n' && *p != '\r' &&
		       k < (int)sizeof(name) - 1)
			name[k++] = *p++;
		name[k] = '\0';
		while (*p == '\n' || *p == '\r')
			p++;
		if (!k)
			continue;
		if (install_index(pkg_index(name), 0, NULL) == PKG_OK ||
		    restore_added(name))
			n++;
	}
	return n;
}

/* Restore what the volume remembers, or fall back to the default set on
 * a volume that has never been used. */
void pkg_init(void)
{
	memset(installed, 0, sizeof(installed));
	for (npkg = 0; npkg < REPO_MAX && repo[npkg].name; npkg++)
		;

	if (read_state() > 0) {
		restored = 1;
		return;
	}

	install_index(pkg_index("orvix-base"), 0, NULL);
	install_index(pkg_index("orvix-docs"), 0, NULL);
	install_index(pkg_index("orvix-storage"), 0, NULL);
	/* and enough to write, count and draw with from the first minute */
	install_index(pkg_index("notepad"), 0, NULL);
	install_index(pkg_index("sheet"), 0, NULL);
	install_index(pkg_index("calendar"), 0, NULL);
	install_index(pkg_index("clock"), 0, NULL);
	install_index(pkg_index("paint"), 0, NULL);
	if (limited()) {		/* all on the rail, to be looked at */
		static const char *const show[] = { "puzzle", "snake",
			"tones", "monitor" };
		unsigned i;

		for (i = 0; i < sizeof(show) / sizeof(show[0]); i++)
			install_index(pkg_index(show[i]), 0, NULL);
	}
	pkg_write_state();
}

int pkg_restored(void) { return restored; }
