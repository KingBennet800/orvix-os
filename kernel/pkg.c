/* Orvix OS - what is built in, and what of it is wanted
 *
 * Most applications and some notes are compiled into Orvix. Each is a
 * package that can be installed and removed, which for an application means
 * being on the dock or not. What can be added from outside is another
 * matter: see store.c.
 *
 * Which packages are installed is persisted, to pkg.state on the volume, so
 * the set you chose is still the set you have after a reboot.
 *
 * There is some bookkeeping: dependencies are resolved recursively before
 * an install, and a removal that would strand something else is refused.
 */
#include "include/orvix.h"
#include "gui.h"

#define PKG_DEPS  4
#define PKG_FILES 8

/* ------------------------------------------------------------------ *
 * Payloads
 * ------------------------------------------------------------------ */
static const char doc_welcome[] =
	"What Orvix comes with, and what can be added\n"
	"\n"
	"The applications on the dock and a few notes like this one are part\n"
	"of Orvix. The App Store has more, each made for Orvix.\n"
	"\n"
	"  pkg list              everything, installed ones marked\n"
	"  pkg info <name>       version, size, dependencies, file list\n"
	"  pkg search <text>     match names and summaries\n"
	"  pkg install <name>    built in, or from the App Store\n"
	"  pkg remove <name>     refused if something still depends on it\n"
	"  pkg installed         just what is installed\n"
	"\n"
	"Orvix installs and runs only the applications it was made with a list\n"
	"of. Each runs by itself: it cannot reach the network, your files or\n"
	"the rest of the system.\n";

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
	const char *deps[PKG_DEPS];
	struct pkg_file files[PKG_FILES];
	int   app;			/* APP_* this package switches on */
	int   essential;		/* refuse removal */
};

static const struct pkg repo[] = {
	{ "orvix-base", "1.0.0",
	  "Core documents and the package manager's own help",
	  "system", { NULL },
	  { { "welcome.txt", doc_welcome },
	    { "colophon.txt", doc_colophon } },
	  APP_NONE, 1 },

	{ "orvix-docs", "1.2.0",
	  "Notes on x86 bring-up and the PS/2 mouse",
	  "docs", { "orvix-base", NULL },
	  { { "osdev-notes.txt", doc_osdev },
	    { "ps2-mouse.txt", doc_mouse } },
	  APP_NONE, 0 },

	{ "quotes", "0.3.1",
	  "A handful of programming aphorisms",
	  "docs", { NULL },
	  { { "quotes.txt", data_quotes } },
	  APP_NONE, 0 },

	{ "patterns", "1.0.0",
	  "Notes on desktop patterns",
	  "docs", { NULL },
	  { { "patterns.txt", data_pattern } },
	  APP_NONE, 0 },

	{ "notepad", "2.0.0",
	  "A text editor for the files on the volume",
	  "apps", { "orvix-base", NULL },
	  { { NULL, NULL } },
	  APP_NOTEPAD, 0 },

	{ "puzzle", "1.0.2",
	  "The sliding fifteen puzzle",
	  "games", { NULL },
	  { { NULL, NULL } },
	  APP_PUZZLE, 0 },

	{ "clock", "2.0.0",
	  "An analogue clock driven by the CMOS RTC",
	  "apps", { NULL },
	  { { NULL, NULL } },
	  APP_CLOCK, 0 },

	{ "paint", "2.0.0",
	  "Drawing in colour, saved as PNG pictures",
	  "apps", { "patterns", NULL },
	  { { NULL, NULL } },
	  APP_PAINT, 0 },

	{ "monitor", "1.0.0",
	  "Live memory and uptime graphs",
	  "system", { "orvix-base", NULL },
	  { { NULL, NULL } },
	  APP_MONITOR, 0 },
	{ "orvix-storage", "1.0.0",
	  "How the on-disk volume is laid out",
	  "docs", { "orvix-base", NULL },
	  { { "volume.txt", doc_volume } },
	  APP_NONE, 0 },

	{ "calendar", "1.0.0",
	  "A month at a time, with notes kept on the volume",
	  "apps", { "orvix-base", NULL },
	  { { NULL, NULL } },
	  APP_CALENDAR, 0 },

	{ "sheet", "1.0.0",
	  "A small spreadsheet with formulas, saved to disk",
	  "apps", { "orvix-base", NULL },
	  { { NULL, NULL } },
	  APP_SHEET, 0 },

	{ "snake", "1.2.0",
	  "The snake, with a high score that outlives the reboot",
	  "games", { NULL },
	  { { NULL, NULL } },
	  APP_SNAKE, 0 },

	{ "tones", "0.5.0",
	  "A step sequencer: eight notes, sixteen steps",
	  "apps", { "soundnotes", NULL },
	  { { NULL, NULL } },
	  APP_TONES, 0 },

	{ "doom", "1.9",
	  "Doom, on the id Software engine, with the shareware episode",
	  "games", { NULL },
	  { { NULL, NULL } },
	  APP_DOOM, 0 },

	{ "soundnotes", "1.0.0",
	  "Notes on driving the PC speaker from the PIT",
	  "docs", { NULL },
	  { { "pc-speaker.txt", doc_sound } },
	  APP_NONE, 0 },
};

#define REPO_MAX ((int)(sizeof(repo) / sizeof(repo[0])))
#define npkg REPO_MAX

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

	for (i = 0; i < PKG_FILES && p->files[i].name; i++)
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
		for (d = 0; d < PKG_DEPS && repo[i].deps[d]; d++) {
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
	const struct pkg *p;
	int d, f;

	if (idx < 0 || idx >= npkg)
		return PKG_ENOENT;
	if (installed[idx])
		return PKG_ALREADY;
	if (depth > 8)
		return PKG_EDEPTH;

	p = &repo[idx];

	/* dependencies first, depth first */
	for (d = 0; d < PKG_DEPS && p->deps[d]; d++) {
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

	for (f = 0; f < PKG_FILES && p->files[f].name; f++) {
		const char *d2 = p->files[f].data;

		if (fs_write(p->files[f].name, d2, (u32)strlen(d2)) < 0)
			return PKG_ENOSPC;
	}

	installed[idx] = 1;
	if (p->app != APP_NONE)
		apps_register(p->app);
	return PKG_OK;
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
	const struct pkg *p;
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

	for (f = 0; f < PKG_FILES && p->files[f].name; f++)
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
	for (d = 0; d < PKG_DEPS && repo[i].deps[d]; d++)
		out[(*n)++] = repo[i].deps[d];
}

void pkg_files_of(int i, const char **out, int *n)
{
	int f;

	*n = 0;
	for (f = 0; f < PKG_FILES && repo[i].files[f].name; f++)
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
		if (install_index(pkg_index(name), 0, NULL) == PKG_OK)
			n++;
	}
	return n;
}

/* Restore what the volume remembers, or fall back to the default set on
 * a volume that has never been used. */
void pkg_init(void)
{
	memset(installed, 0, sizeof(installed));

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
