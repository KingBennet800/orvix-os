/* Orvix OS - interactive shell
 *
 * Line editing with a movable cursor, command history on the arrow keys
 * and tab completion over the builtin table.
 */
#include "include/orvix.h"
#include "lock.h"
#include "notes.h"
#include "battery.h"
#include "gui.h"
#include "net.h"
#include "store.h"
#include "proc.h"
#include "update.h"
#include "dec.h"

#define CMD_MAX   72
#define EDIT_MAX  70
#define HIST_MAX  16
#define ARGV_MAX  12

static char hist[HIST_MAX][CMD_MAX];
static int  hist_count;

struct cmd {
	const char *name;
	const char *help;
	void (*fn)(int argc, char **argv);
};

static const struct cmd cmds[];

/* ------------------------------------------------------------------ *
 * Banner
 * ------------------------------------------------------------------ */
void draw_banner(void)
{
	static const char *const art[] = {
		"  ___  ______     _____ __  __ ",
		" / _ \\|  _ \\ \\   / /_ _|  \\/  |",
		"| | | | |_) \\ \\ / / | || |\\/| |",
		"| |_| |  _ < \\ V /  | || |  | |",
		" \\___/|_| \\_\\ \\_/  |___|_|  |_|"
	};
	u8 saved = console_get_color();
	unsigned i;

	console_set_color(VGA_LCYAN, VGA_BLACK);
	for (i = 0; i < sizeof(art) / sizeof(art[0]); i++) {
		console_puts("   ");
		console_puts(art[i]);
		console_putc('\n');
	}
	console_set_color(VGA_DGREY, VGA_BLACK);
	console_puts("   ");
	kprintf("Orvix OS %s \"%s\"  -  32-bit x86, built from scratch\n\n",
		ORVIX_VERSION, ORVIX_CODENAME);
	console_restore_color(saved);
}

/* ------------------------------------------------------------------ *
 * Commands
 * ------------------------------------------------------------------ */
static void cmd_help(int argc, char **argv)
{
	int i;
	u8 saved = console_get_color();

	(void)argc; (void)argv;
	kprintf("Orvix builtins:\n");
	for (i = 0; cmds[i].name; i++) {
		console_set_color(VGA_LGREEN, VGA_BLACK);
		kprintf("  %-10s", cmds[i].name);
		console_restore_color(saved);
		kprintf(" %s\n", cmds[i].help);
	}
}

static void cmd_clear(int argc, char **argv)
{
	(void)argc; (void)argv;
	console_clear();
}

static void cmd_echo(int argc, char **argv)
{
	int i;

	for (i = 1; i < argc; i++)
		kprintf("%s%s", argv[i], (i + 1 < argc) ? " " : "");
	kprintf("\n");
}

static void cmd_ver(int argc, char **argv)
{
	(void)argc; (void)argv;
	kprintf("Orvix OS %s \"%s\"\n", ORVIX_VERSION, ORVIX_CODENAME);
	kprintf("built " __DATE__ " " __TIME__ " with gcc " __VERSION__ "\n");
}

static void cmd_uname(int argc, char **argv)
{
	(void)argc; (void)argv;
	kprintf("Orvix %s i686 x86 protected-mode\n", ORVIX_VERSION);
}

static void cmd_banner(int argc, char **argv)
{
	(void)argc; (void)argv;
	draw_banner();
}

static void cmd_mem(int argc, char **argv)
{
	u32 total = mem_total_kb();
	u32 used  = mem_used_kb();
	u32 freek = mem_free_kb();

	(void)argc; (void)argv;
	kprintf("Physical memory\n");
	kprintf("  total      %u KiB (%u MiB)\n", total, total / 1024);
	kprintf("  reserved   %u KiB\n", used);
	kprintf("  available  %u KiB (%u MiB)\n", freek, freek / 1024);
	kprintf("Kernel heap\n");
	kprintf("  arena      %u KiB\n", heap_total() / 1024);
	kprintf("  in use     %u bytes\n", heap_used());
}

static void cmd_meminfo(int argc, char **argv)
{
	(void)argc; (void)argv;
	kprintf("BIOS E820 physical memory map:\n");
	mem_dump_map();
}

static void cmd_uptime(int argc, char **argv)
{
	u32 ms = timer_ms();
	u32 s  = ms / 1000;

	(void)argc; (void)argv;
	kprintf("up %u:%02u:%02u.%03u  (%u ticks at %u Hz)\n",
		s / 3600, (s / 60) % 60, s % 60, ms % 1000,
		(u32)timer_ticks(), TIMER_HZ);
}

static void cmd_date(int argc, char **argv)
{
	struct rtc_time t;

	(void)argc; (void)argv;
	rtc_read(&t);
	kprintf("%04u-%02u-%02u %02u:%02u:%02u (RTC)\n",
		t.year, t.month, t.day, t.hour, t.min, t.sec);
}

static void cmd_cpu(int argc, char **argv)
{
	(void)argc; (void)argv;
	kprintf("CPU\n");
	kprintf("  brand      %s\n", cpu_brand());
	kprintf("  vendor     %s\n", cpu_vendor());
	kprintf("  speed      %u million steps a second%s\n", cpu_speed(),
		cpu_is_qemu() ? ", in QEMU or UTM" : "");
	kprintf("  effects    %s\n", cpu_light() ? "light" : "full");
	cpu_print_features();
}

/* ---- where we are ---------------------------------------------------- */
static char cwd[FS_NAME_MAX];

const char *shell_cwd(void) { return cwd; }

/* Home, if it is not there any more. */
void shell_set_cwd(const char *path)
{
	strzcpy(cwd, fs_is_dir(path) ? path : "", sizeof(cwd));
}

/* What an argument means from here. Good until the fourth one after it.
 * Something that cannot be a name becomes one that nothing has. */
static const char *at(const char *arg)
{
	static char b[4][FS_NAME_MAX];
	static int k;

	k = (k + 1) & 3;
	if (!fs_path(cwd, arg, b[k]))
		strcpy(b[k], "?/?");
	return b[k];
}

/* The same for where something is to go: into a folder, if it is one. */
static const char *goes_to(const char *arg, const char *from)
{
	const char *to = at(arg);
	char b[FS_NAME_MAX];

	if (!fs_is_dir(to))
		return to;
	snprintf(b, sizeof(b), "/%s/%s", to, fs_base(from));
	return at(b);
}

/* A path as it is read from here: "cat.png", when we are in its folder. */
static const char *from_here(const char *path)
{
	size_t n = strlen(cwd);

	return n && fs_under(path, cwd) ? path + n + 1 : path;
}

static void cmd_pwd(int argc, char **argv)
{
	(void)argc; (void)argv;
	kprintf("/%s\n", cwd);
}

static void cmd_cd(int argc, char **argv)
{
	const char *to = at(argc > 1 ? argv[1] : "/");

	if (fs_is_dir(to))
		strcpy(cwd, to);
	else
		kprintf(fs_find(to) ? "cd: %s is a file\n" :
			"cd: there is no folder %s\n", argv[1]);
}

static void cmd_mkdir(int argc, char **argv)
{
	int i, r;

	if (argc < 2)
		kprintf("usage: mkdir <folder>\n");
	for (i = 1; i < argc; i++) {
		if (fs_exists(at(argv[i]))) {
			kprintf("mkdir: %s is already there\n", argv[i]);
			continue;
		}
		r = fs_mkdir(at(argv[i]));
		if (r)
			kprintf(r == -2 ? "mkdir: %s: there is a file in the "
				"way\n" : fs_full() ? "mkdir: %s: there is no "
				"room for more\n" : "mkdir: %s: nothing can "
				"be called that\n", argv[i]);
	}
}

/* The next one in `dir` after `last`, which is slow and needs no room. */
static struct fs_file *next_in(const char *dir, const struct fs_file *last)
{
	struct fs_file *best = NULL;
	int i;

	for (i = 0; i < fs_count(); i++) {
		struct fs_file *f = fs_at(i);

		if (f != last && fs_in(f->name, dir) &&
		    (!last || fs_before(last, f)) &&
		    (!best || fs_before(f, best)))
			best = f;
	}
	return best;
}

static void cmd_ls(int argc, char **argv)
{
	const char *dir = argc > 1 ? at(argv[1]) : cwd;
	struct fs_file *f;
	int files = 0, dirs = 0, y, mo, d, h, mi;
	u32 total = 0;

	f = fs_find(dir);
	if (f) {
		kprintf("  %-24s %8u\n", argv[1], f->size);
		return;
	}
	if (!fs_is_dir(dir)) {
		kprintf("ls: there is no %s\n", argv[1]);
		return;
	}
	f = next_in(dir, NULL);
	if (!f) {
		kprintf("(no files)\n");
		return;
	}
	kprintf("  %-24s %8s\n", "NAME", "SIZE");
	for (; f; f = next_in(dir, f)) {
		char name[FS_NAME_MAX + 1];

		if (f->dir) {
			snprintf(name, sizeof(name), "%s/", fs_base(f->name));
			kprintf("  %s\n", name);
			dirs++;
			continue;
		}
		kprintf("  %-24s %8u", fs_base(f->name), f->size);
		if (f->stamp) {
			vol_unpack(f->stamp, &y, &mo, &d, &h, &mi);
			kprintf("  %04d-%02d-%02d %02d:%02d", y, mo, d, h, mi);
		}
		kprintf("\n");
		total += f->size;
		files++;
	}
	kprintf("  %d file%s, %u bytes", files, files == 1 ? "" : "s", total);
	if (dirs)
		kprintf(", and %d folder%s", dirs, dirs == 1 ? "" : "s");
	kprintf("\n");
}

static void cmd_cat(int argc, char **argv)
{
	struct fs_file *f;

	if (argc < 2) {
		kprintf("usage: cat <file>\n");
		return;
	}
	f = fs_find(at(argv[1]));
	if (!f) {
		kprintf(fs_is_dir(at(argv[1])) ? "cat: %s is a folder; try "
			"ls\n" : "cat: %s: no such file\n", argv[1]);
		return;
	}
	if (f->size)
		console_puts(f->data);
	if (f->size && f->data[f->size - 1] != '\n')
		console_putc('\n');
}

/* Rebuild the tail of the command line as a single string. */
static void join_args(char *out, size_t cap, int argc, char **argv, int from)
{
	size_t n = 0;
	int i;

	out[0] = '\0';
	for (i = from; i < argc; i++) {
		size_t l = strlen(argv[i]);

		if (n + l + 2 >= cap)
			break;
		if (i > from)
			out[n++] = ' ';
		memcpy(out + n, argv[i], l);
		n += l;
	}
	out[n] = '\0';
}

/* Different problems with different answers. */
static void no_room(const char *cmd, const char *name)
{
	const char *to = at(name);

	if (fs_is_dir(to))
		kprintf("%s: %s is a folder\n", cmd, name);
	else if (fs_full() && !fs_find(to))
		kprintf("%s: %s: there are already %d files, which is as many "
			"as Orvix keeps; rm one first\n", cmd, name, fs_count());
	else if (!fs_create(to))
		kprintf("%s: %s: nothing can be called that\n", cmd, name);
	else
		kprintf("%s: %s: out of memory\n", cmd, name);
}

static void cmd_write(int argc, char **argv)
{
	char text[CMD_MAX + 2];
	int n;

	if (argc < 2) {
		kprintf("usage: write <file> [text]\n");
		return;
	}
	join_args(text, sizeof(text), argc, argv, 2);
	n = (int)strlen(text);
	text[n++] = '\n';
	text[n] = '\0';
	if (fs_write(at(argv[1]), text, (u32)n) < 0)
		no_room("write", argv[1]);
	else
		kprintf("wrote %d bytes to %s\n", n, argv[1]);
}

static void cmd_append(int argc, char **argv)
{
	char text[CMD_MAX + 2];
	int n;

	if (argc < 3) {
		kprintf("usage: append <file> <text>\n");
		return;
	}
	join_args(text, sizeof(text), argc, argv, 2);
	n = (int)strlen(text);
	text[n++] = '\n';
	text[n] = '\0';
	if (fs_append(at(argv[1]), text, (u32)n) < 0)
		no_room("append", argv[1]);
}

static void cmd_rm(int argc, char **argv)
{
	int now = argc > 1 && strcmp(argv[1], "-f") == 0, i, r;

	if (argc < 2 + now) {
		kprintf("usage: rm <file or folder>, which goes to Trash;\n"
			"       rm -f <file or folder> is for good\n");
		return;
	}
	for (i = 1 + now; i < argc; i++) {
		r = now ? fs_delete(at(argv[i])) : fs_trash(at(argv[i]));
		if (r == -1 && fs_exists(at(argv[i])))
			kprintf("rm: %s stays; 'trash empty' empties the "
				"trash\n", argv[i]);
		else if (r == -1)
			kprintf("rm: %s: no such file\n", argv[i]);
		else if (r)
			kprintf("rm: %s does not fit in Trash; rm -f deletes "
				"it for good\n", argv[i]);
	}
	shell_set_cwd(cwd);
}

static void cmd_trash(int argc, char **argv)
{
	const char *what = argc > 1 ? argv[1] : "";
	char b[FS_NAME_MAX], to[FS_NAME_MAX];
	struct fs_file *f;
	int n = fs_trash_count(), i;

	if (strcmp(what, "empty") == 0) {
		fs_empty_trash();
		shell_set_cwd(cwd);
		kprintf("%d thing%s gone for good\n", n, n == 1 ? "" : "s");
	} else if (strcmp(what, "restore") == 0 && argc > 2) {
		for (i = 2; i < argc; i++) {
			if (!fs_path(FS_TRASH, argv[i], b) ||
			    fs_restore(b, to))
				kprintf("trash: there is no %s in it\n",
					argv[i]);
			else
				kprintf("%s is back\n", to);
		}
	} else if (what[0]) {
		kprintf("usage: trash, trash empty, or trash restore "
			"<name>\n");
	} else if (!n) {
		kprintf("(nothing in it)\n");
	} else {
		for (f = next_in(FS_TRASH, NULL); f; f = next_in(FS_TRASH, f))
			kprintf("  %-24s was %s\n", fs_base(f->name),
				f->from[0] ? f->from : "in Trash");
	}
}

static void cmd_cp(int argc, char **argv)
{
	const char *from, *to;
	struct fs_file *f;
	int i, n, r = 0;

	if (argc != 3) {
		kprintf("usage: cp <file> <new file, or folder>\n");
		return;
	}
	from = at(argv[1]);
	to = goes_to(argv[2], from);
	f = fs_find(from);
	if (!fs_exists(from)) {
		kprintf("cp: %s: no such file\n", argv[1]);
	} else if (fs_exists(to)) {
		kprintf("cp: %s is already there; rm it first\n",
			from_here(to));
	} else if (f) {
		if (fs_write(to, f->data ? f->data : "", f->size) < 0)
			no_room("cp", argv[2]);
	} else if (fs_under(to, from)) {
		kprintf("cp: a folder cannot go inside itself\n");
	} else {
		/* What is added goes on the end, past `n`. */
		n = fs_count();
		r = fs_mkdir(to);
		for (i = 0; i < n && !r; i++) {
			char b[FS_NAME_MAX * 2];

			f = fs_at(i);
			if (!fs_under(f->name, from))
				continue;
			snprintf(b, sizeof(b), "%s%s", to,
				 f->name + strlen(from));
			r = f->dir ? fs_mkdir(b) :
			    fs_write(b, f->data ? f->data : "", f->size) < 0;
		}
		if (r)
			kprintf("cp: not all of it could be copied\n");
	}
}

static void cmd_mv(int argc, char **argv)
{
	const char *from, *to;
	int r;

	if (argc != 3) {
		kprintf("usage: mv <file> <new name, or folder>\n");
		return;
	}
	from = at(argv[1]);
	to = goes_to(argv[2], from);
	r = fs_rename(from, to);
	if (r == -1)
		kprintf("mv: %s: no such file\n", argv[1]);
	else if (r == -4)
		kprintf("mv: a folder cannot go inside itself\n");
	else if (r)
		kprintf(fs_exists(to) ? "mv: %s is already there; rm it "
			"first\n" : "mv: %s: that name is too long\n",
			from_here(to));
	shell_set_cwd(cwd);
}

/* The lines with these words in them, in one file or in all. */
static void cmd_find(int argc, char **argv)
{
	const char *in = argc > 2 ? at(argv[2]) : cwd;
	int i, found = 0;

	if (argc < 2) {
		kprintf("usage: find <text> [file or folder]\n");
		return;
	}
	for (i = 0; i < fs_count(); i++) {
		struct fs_file *f = fs_at(i);
		const char *p, *end;
		char line[96];
		u32 k;

		if (!f->size || (!fs_under(f->name, in) && strcmp(f->name, in)) ||
		    (fs_in_trash(f->name) && !fs_under(in, FS_TRASH) &&
		     strcmp(in, FS_TRASH)))
			continue;
		for (k = 0; k < f->size && k < 512 && f->data[k]; k++)
			;
		if (k < f->size && k < 512)
			continue;		/* it is no text */
		for (p = f->data; *p; p = *end ? end + 1 : end) {
			int n = 0;

			for (end = p; *end && *end != '\n'; end++)
				if (n < (int)sizeof(line) - 1)
					line[n++] = *end;
			line[n] = '\0';
			if (!strstr_ci(line, argv[1]))
				continue;
			kprintf("%s: %s\n", from_here(f->name), line);
			if (++found == 100) {
				kprintf("... and more\n");
				return;
			}
		}
	}
	if (!found)
		kprintf("find: nothing with \"%s\" in it\n", argv[1]);
}

static void cmd_calc(int argc, char **argv)
{
	char sum[CMD_MAX], out[DEC_TEXT];
	struct dec v;

	join_args(sum, sizeof(sum), argc, argv, 1);
	if (!sum[0]) {
		kprintf("usage: calc <sum>, like calc (19.99 + 5) * 3\n");
	} else if (!sheet_sum(sum, &v)) {
		kprintf("calc: I cannot work that out\n");
	} else {
		dec_text(v, out);
		kprintf("%s\n", v.bad ? "that has no answer" : out);
	}
}

static void cmd_welcome(int argc, char **argv)
{
	(void)argc; (void)argv;
	if (fb_ready())
		app_welcome();
}

/* One that is not there yet as well. */
static void cmd_edit(int argc, char **argv)
{
	char what[FS_NAME_MAX];

	if (argc < 2) {
		kprintf("usage: edit <file>\n");
		return;
	}
	strcpy(what, at(argv[1]));
	if (!*what || fs_is_dir(what))
		kprintf("edit: %s: that is not a file\n", argv[1]);
	else if (!fb_ready())
		kprintf("edit: there are no windows here; try write\n");
	else
		app_notepad(what);
}

static void cmd_open(int argc, char **argv)
{
	const char *what;

	if (argc < 2) {
		kprintf("usage: open <file or folder>\n");
		return;
	}
	what = at(argv[1]);
	if (!fs_exists(what))
		kprintf("open: %s: no such file\n", argv[1]);
	else if (!fb_ready())
		kprintf("open: there are no windows here; try cat\n");
	else if (fs_is_dir(what))
		app_folder(what);
	else
		app_open_file(what);
}

static void cmd_timer(int argc, char **argv)
{
	int n = argc > 1 ? atoi(argv[1]) : 0;
	const char *p = argc > 1 ? argv[1] : "";

	while (*p >= '0' && *p <= '9')
		p++;
	if (n < 1 || n > 1439 || (*p && strcmp(p, "s") && strcmp(p, "m"))) {
		kprintf("usage: timer <minutes>, or with an s for seconds\n");
	} else if (!fb_ready()) {
		kprintf("timer: that needs the desktop; try sleep\n");
	} else {
		clock_timer((u32)n * (*p == 's' ? 1000 : 60000));
		kprintf("it will ring in %d %s%s\n", n,
			*p == 's' ? "second" : "minute", n == 1 ? "" : "s");
	}
}

static void cmd_hexdump(int argc, char **argv)
{
	u32 addr, len = 64, off;

	if (argc < 2) {
		kprintf("usage: hexdump <hex-addr> [len]\n");
		return;
	}
	addr = strtoul16(argv[1]);
	if (argc >= 3)
		len = (u32)atoi(argv[2]);
	if (len > 512)
		len = 512;

	for (off = 0; off < len; off += 16) {
		const u8 *p = (const u8 *)(addr + off);
		u32 i;

		kprintf("%p  ", (void *)(addr + off));
		for (i = 0; i < 16; i++) {
			if (off + i < len)
				kprintf("%02x ", p[i]);
			else
				kprintf("   ");
		}
		kprintf(" ");
		for (i = 0; i < 16 && off + i < len; i++)
			console_putc((p[i] >= 0x20 && p[i] < 0x7f) ? (char)p[i] : '.');
		kprintf("\n");
	}
}

static void cmd_color(int argc, char **argv)
{
	static const char *const names[16] = {
		"black", "blue", "green", "cyan", "red", "magenta", "brown",
		"lgrey", "dgrey", "lblue", "lgreen", "lcyan", "lred",
		"lmagenta", "yellow", "white"
	};
	int fg = -1, bg = 0, i;

	if (argc < 2) {
		kprintf("usage: color <fg> [bg]\nnames:");
		for (i = 0; i < 16; i++)
			kprintf(" %s", names[i]);
		kprintf("\n");
		return;
	}
	for (i = 0; i < 16; i++) {
		if (strcasecmp(argv[1], names[i]) == 0)
			fg = i;
		if (argc >= 3 && strcasecmp(argv[2], names[i]) == 0)
			bg = i;
	}
	if (fg < 0) {
		kprintf("color: unknown color '%s'\n", argv[1]);
		return;
	}
	console_set_color((u8)fg, (u8)bg);
	kprintf("color set\n");
}

static void cmd_sleep(int argc, char **argv)
{
	int ms;

	if (argc < 2) {
		kprintf("usage: sleep <milliseconds>\n");
		return;
	}
	ms = atoi(argv[1]);
	if (ms < 0 || ms > 60000) {
		kprintf("sleep: out of range (0-60000)\n");
		return;
	}
	sleep_ms((u32)ms);
}

static void cmd_history(int argc, char **argv)
{
	int i;

	(void)argc; (void)argv;
	for (i = 0; i < hist_count; i++)
		kprintf("  %3d  %s\n", i + 1, hist[i]);
}

static int gave_up(void);

static void cmd_update(int argc, char **argv)
{
	const char *what = argc > 1 ? argv[1] : "";
	char was[112] = "";
	int pc = -1;

	if (strcmp(what, "status") == 0) {
		kprintf("  version    %s\n  updates    %s\n  address    %s\n",
			ORVIX_VERSION, update_line(), update_address());
		return;
	}
	if (strcmp(what, "back") == 0) {
		if (update_back() < 0)
			kprintf("update: there is no version to go back to\n");
		else
			kprintf("  %s: type reboot\n"
				"  If that is older than 1.9 it cannot read "
				"folders. Your files are then\n  not there "
				"to see, but safe, until you update again.\n",
				update_line());
		return;
	}
	if (strcmp(what, "from") == 0 && argc > 2) {
		if (update_from(argv[2]) < 0)
			kprintf("update: that is not an https address\n");
		else
			kprintf("  updates come from %s\n", update_address());
		return;
	}
	if (what[0]) {
		kprintf("usage: update            fetch and install the latest\n"
			"       update status\n"
			"       update back       the version before this one\n"
			"       update from <https address, or default>\n");
		return;
	}
	if (!net_wait_up(8000)) {
		kprintf("update: %s\n", net_state_text());
		return;
	}
	if (!update_busy())
		update_check(1);
	while (update_busy()) {
		if (strcmp(was, update_line())) {
			strzcpy(was, update_line(), sizeof(was));
			kprintf("  %s\n", was);
		}
		if (update_percent() / 25 > pc / 25 && update_percent() < 100) {
			pc = update_percent();
			kprintf("  %d%%\n", pc);
		}
		if (gave_up()) {
			kprintf("  it goes on in the background\n");
			return;
		}
		hlt();
		net_poll();
		update_poll();
	}
	kprintf("  %s\n", update_line());
	if (update_note()[0])
		kprintf("  %s\n", update_note());
}

static void cmd_reboot(int argc, char **argv)
{
	if (argc >= 2 && strcmp(argv[1], "now") == 0) {
		if (vol_waits())
			update_settle();
		vol_flush();
		cpu_reboot();
	}
	kprintf("Rebooting...\n");
	sys_restart();
	kprintf("Not yet: a window has unsaved changes and is asking about\n"
		"them. 'reboot now' restarts anyway and discards them.\n");
}

static void cmd_halt(int argc, char **argv)
{
	if (argc >= 2 && strcmp(argv[1], "now") == 0) {
		if (vol_waits())
			update_settle();
		vol_flush();
		kprintf("\nIt is now safe to turn off your computer.\n");
		cpu_halt();
	}
	sys_shutdown();
	kprintf("Not yet: a window has unsaved changes and is asking about\n"
		"them. 'halt now' stops anyway and discards them.\n");
}

/* Each of these is what somebody would try who had found a mistake in the
 * kernel, and each of them is supposed to end here. */
static __attribute__((noinline)) int dig(int n)
{
	volatile char hole[512];

	hole[0] = (char)n;
	return n < 0 ? 0 : dig(n + 1) + hole[0];
}

static __attribute__((noinline)) void smash(int n)
{
	char b[16];
	volatile char *p = b;
	int i;

	for (i = 0; i < n; i++)
		p[i] = 'A';
}

static void cmd_crash(int argc, char **argv)
{
	static u8 ret[4] = { 0xc3 };		/* data that is also code */
	const char *how = argc >= 2 ? argv[1] : "";

	if (!strcmp(how, "data")) {
		kprintf("running data ...\n");
		((void (*)(void))(u32)ret)();
		kprintf("that worked: this processor has no way to refuse\n");
		return;
	}
	if (!strcmp(how, "code")) {
		kprintf("changing the kernel ...\n");
		*(volatile u8 *)(u32)cmd_crash = 0xc3;
		return;
	}
	if (!strcmp(how, "stack")) {
		kprintf("using up the stack ...\n");
		kprintf("%d\n", dig(1));
		return;
	}
	if (!strcmp(how, "smash")) {
		kprintf("writing past the end of an array ...\n");
		smash(64);
		return;
	}
	if (!strcmp(how, "page")) {
		volatile u32 *bad = (volatile u32 *)0xdeadb000;

		kprintf("dereferencing %p ...\n", (void *)bad);
		*bad = 1;
		return;
	}
	kprintf("raising a divide-by-zero ...\n");
	{
		volatile int z = 0;

		kprintf("%d\n", 1 / z);
	}
}

/* ------------------------------------------------------------------ *
 * The network
 *
 * These wait for their answers, unlike the browser, because a command
 * has nowhere else to be. Ctrl-C or Esc gives up.
 * ------------------------------------------------------------------ */
static int gave_up(void)
{
	int k;

	usb_poll();
	while ((k = kbd_poll()) != 0)
		if (k == 3 || k == 27)
			return 1;
	return 0;
}

static int need_net(const char *who)
{
	if (net_wait_up(8000))
		return 1;
	kprintf("%s: no network: %s\n", who, net_state_text());
	return 0;
}

static void cmd_net(int argc, char **argv)
{
	char a[20];

	if (argc > 1 && strcmp(argv[1], "renew") == 0) {
		net_renew();
		net_wait_up(8000);
	} else if (argc > 1) {
		kprintf("usage: net [renew]\n");
		return;
	}
	kprintf("  card       %s\n", nic_status());
	kprintf("  state      %s\n", net_state_text());
	if (net_state() == NET_UP) {
		ip_text(net_ip(), a, sizeof(a));
		kprintf("  address    %s", a);
		ip_text(net_mask(), a, sizeof(a));
		kprintf("  mask %s\n", a);
		ip_text(net_gateway(), a, sizeof(a));
		kprintf("  gateway    %s\n", a);
		ip_text(net_dns(), a, sizeof(a));
		kprintf("  names      %s\n", a);
		kprintf("  lease      %u minutes left\n", net_lease() / 60);
	}
	kprintf("  received   %u packets, %u KiB\n", net_rx_packets(),
		net_rx_bytes() / 1024);
	kprintf("  sent       %u packets, %u KiB\n", net_tx_packets(),
		net_tx_bytes() / 1024);
	kprintf("  refused    %u, that nobody here had asked for\n",
		net_refused());
}

static void cmd_ping(int argc, char **argv)
{
	char a[20];
	u32 ip, end;
	int i, r, got = 0;

	if (argc < 2) {
		kprintf("usage: ping <name or address>\n");
		return;
	}
	if (!need_net("ping"))
		return;
	while (!(r = dns_lookup(argv[1], &ip))) {
		net_poll();
		if (gave_up())
			return;
		hlt();
	}
	if (r < 0) {
		kprintf("ping: nobody is called %s\n", argv[1]);
		return;
	}
	ip_text(ip, a, sizeof(a));
	for (i = 1; i <= 4; i++) {
		u32 ms = 0;
		u16 seq;
		u8 ttl = 0;

		ping_send(ip, (u16)i);
		end = timer_ms() + 1000;
		while (!(r = ping_reply(&seq, &ms, &ttl)) &&
		       (s32)(timer_ms() - end) < 0) {
			if (gave_up())
				return;
			hlt();
			net_poll();
		}
		if (r) {
			got++;
			kprintf("  %s answered in %u ms, ttl %u\n", a, ms,
				ttl);
		} else {
			kprintf("  %s: no answer\n", a);
		}
		while (i < 4 && r && (s32)(timer_ms() - end) < -500) {
			hlt();
			net_poll();
		}
	}
	kprintf("  %d of 4 came back\n", got);
}

#define FETCH_MAX (1024u * 1024)

/* Get a URL into memory. Returns the bytes, which the caller frees. */
static u8 *fetch(const char *url, struct http **out)
{
	struct http *h = kmalloc(sizeof(*h));
	u8 *body = kmalloc(FETCH_MAX);
	int step = -1;

	if (!h || !body) {
		kprintf("fetch: out of memory\n");
		goto bad;
	}
	http_start(h, url, NULL, body, FETCH_MAX);
	while (http_poll(h) == HTTP_BUSY) {
		if (h->step != step) {
			step = h->step;
			kprintf("  %s %s\n", http_doing(h), h->u.host);
		}
		if (gave_up()) {
			kprintf("^C\n");
			http_stop(h);
			goto bad;
		}
		hlt();
		net_poll();
	}
	if (h->state == HTTP_DONE) {
		*out = h;
		return body;
	}
	kprintf("fetch: %s\n", h->error);
bad:
	kfree(h);
	kfree(body);
	return NULL;
}

static void cmd_fetch(int argc, char **argv)
{
	struct http *h;
	const char *name;
	u8 *b;
	u32 i, ms = timer_ms();

	if (argc < 2) {
		kprintf("usage: fetch <url> [file]\n");
		return;
	}
	b = fetch(argv[1], &h);
	if (!b)
		return;
	ms = timer_ms() - ms;
	kprintf("  %d, %s, %u bytes in %u ms, %s%s\n", h->status,
		h->type[0] ? h->type : "no type given", h->len, ms,
		h->secure ? "secure" : "not encrypted",
		h->cut ? ", CUT SHORT" : "");
	name = argc > 2 ? argv[2] : NULL;
	if (name) {
		if (fs_write(at(name), (char *)b, h->len) < 0)
			kprintf("fetch: no room for %s\n", name);
		else
			kprintf("  saved as %s\n", name);
	} else {
		for (i = 0; i < h->len && i < 2000; i++)
			console_putc((char)((b[i] >= ' ' && b[i] < 127) ||
					    b[i] == '\n' || b[i] == '\t' ?
					    b[i] : b[i] == '\r' ? ' ' : '.'));
		if (h->len > 2000)
			kprintf("\n  (the first 2000 bytes; "
				"fetch <url> <file> keeps all of it)");
		kprintf("\n");
	}
	kfree(b);
	kfree(h);
}

/* One from the store. It comes in the background, and a command has nothing
 * to do but wait for it. */
static void store_wait(int i)
{
	const char *bad;

	if (store_state(i) == APP_HERE) {
		kprintf("pkg: %s: already installed\n", store_apps[i].name);
		return;
	}
	store_get(i);
	do {
		net_poll();
		store_poll();
		if (gave_up())
			return;
		hlt();
	} while (store_state(i) == APP_GETTING);
	bad = store_trouble(i);
	if (bad)
		kprintf("pkg: %s\n", bad);
	else
		kprintf("installed %s\n", store_apps[i].name);
}

static void store_list(int have)
{
	int i;

	for (i = 0; i < store_count; i++) {
		int on = store_state(i) == APP_HERE ||
			 store_state(i) == APP_OLD;

		if (on || !have)
			kprintf("%s %-14s %-8s %-9s %s\n", on ? "*" : " ",
				store_apps[i].name, store_apps[i].version,
				store_apps[i].category, store_apps[i].summary);
	}
}

static void cmd_pkg(int argc, char **argv)
{
	int i, n = pkg_count();
	u8 saved = console_get_color();

	if (argc < 2 || strcmp(argv[1], "list") == 0) {
		kprintf("  %-14s %-8s %-9s %s\n",
			"PACKAGE", "VERSION", "CATEGORY", "SUMMARY");
		for (i = 0; i < n; i++) {
			int on = pkg_is_installed(i);

			console_set_color(on ? VGA_LGREEN : VGA_LGREY,
					  VGA_BLACK);
			kprintf("%s ", on ? "*" : " ");
			console_restore_color(saved);
			kprintf("%-14s %-8s %-9s %s\n",
				pkg_name(i), pkg_version(i),
				pkg_category(i), pkg_summary(i));
		}
		kprintf("\n  From the App Store:\n");
		store_list(0);
		kprintf("\n  * = installed   (%d of %d)\n",
			pkg_installed_count() + store_have(), n + store_count);
		return;
	}

	if (strcmp(argv[1], "installed") == 0) {
		for (i = 0; i < n; i++)
			if (pkg_is_installed(i))
				kprintf("  %-14s %-8s %s\n", pkg_name(i),
					pkg_version(i), pkg_summary(i));
		store_list(1);
		return;
	}

	if (strcmp(argv[1], "search") == 0) {
		int hits = 0;

		if (argc < 3) {
			kprintf("usage: pkg search <text>\n");
			return;
		}
		for (i = 0; i < n; i++) {
			if (!strstr_ci(pkg_name(i), argv[2]) &&
			    !strstr_ci(pkg_summary(i), argv[2]))
				continue;
			kprintf("  %-14s %-8s %s\n", pkg_name(i),
				pkg_version(i), pkg_summary(i));
			hits++;
		}
		if (!hits)
			kprintf("  nothing matches '%s'\n", argv[2]);
		return;
	}

	if (strcmp(argv[1], "info") == 0) {
		const char *lst[8];
		int ln, k;

		if (argc < 3) {
			kprintf("usage: pkg info <name>\n");
			return;
		}
		i = store_find(argv[2]);
		if (i >= 0) {
			const struct store_app *a = &store_apps[i];

			kprintf("  %s %s, from the App Store, %u bytes\n  %s\n"
				"  sha-256    ", a->title, a->version, a->bytes,
				a->about);
			for (k = 0; k < 32; k++)
				kprintf("%02x", a->sha[k]);
			kprintf("\n  state      %s\n", store_state(i) ==
				APP_HERE ? "installed" : store_state(i) ==
				APP_OLD ? "has to be fetched again" :
				"not installed");
			return;
		}
		i = pkg_find(argv[2]);
		if (i < 0) {
			kprintf("pkg: no such package '%s'\n", argv[2]);
			return;
		}
		kprintf("  name       %s\n", pkg_name(i));
		kprintf("  version    %s\n", pkg_version(i));
		kprintf("  category   %s\n", pkg_category(i));
		kprintf("  size       %u bytes\n", pkg_size(i));
		kprintf("  state      %s\n",
			pkg_is_installed(i) ? "installed" : "not installed");
		kprintf("  summary    %s\n", pkg_summary(i));

		pkg_deps_of(i, lst, &ln);
		kprintf("  requires   ");
		if (!ln) kprintf("nothing");
		for (k = 0; k < ln; k++)
			kprintf("%s%s", k ? " " : "", lst[k]);
		kprintf("\n");

		pkg_files_of(i, lst, &ln);
		kprintf("  files      ");
		if (!ln) kprintf("(none)");
		for (k = 0; k < ln; k++)
			kprintf("%s%s", k ? " " : "", lst[k]);
		kprintf("\n");

		if (pkg_app(i) != APP_NONE)
			kprintf("  provides   the %s application\n",
				apps_title(pkg_app(i)));
		return;
	}

	if (strcmp(argv[1], "install") == 0) {
		int r;

		if (argc < 3) {
			kprintf("usage: pkg install <name>\n");
			return;
		}
		if (strchr(argv[2], '/') || strstr_ci(argv[2], ".opk")) {
			kprintf("pkg: only what is built in or in the App "
				"Store can be installed\n");
			return;
		}
		if (store_find(argv[2]) >= 0) {
			store_wait(store_find(argv[2]));
			return;
		}
		r = pkg_install(argv[2], kprintf);
		if (r == PKG_OK)
			kprintf("installed %s\n", argv[2]);
		else
			kprintf("pkg: %s: %s\n", argv[2], pkg_strerror(r));
		return;
	}

	if (strcmp(argv[1], "remove") == 0) {
		const char *blocker = NULL;
		int r;

		if (argc < 3) {
			kprintf("usage: pkg remove <name>\n");
			return;
		}
		i = store_find(argv[2]);
		if (i >= 0 && (store_state(i) == APP_HERE ||
			       store_state(i) == APP_OLD)) {
			store_remove(i);
			kprintf("removed %s\n", store_apps[i].name);
			return;
		}
		r = pkg_remove(argv[2], &blocker);
		if (r == PKG_OK)
			kprintf("removed %s\n", argv[2]);
		else if (r == PKG_EREQUIRED && blocker)
			kprintf("pkg: %s is required by %s\n",
				argv[2], blocker);
		else
			kprintf("pkg: %s: %s\n", argv[2], pkg_strerror(r));
		return;
	}

	kprintf("usage: pkg [list|installed|search|info|install|remove]\n");
}

static void cmd_about(int argc, char **argv)
{
	(void)argc; (void)argv;
	draw_banner();
	kprintf("Orvix is a hobby operating system: no Linux, no BSD, no\n");
	kprintf("libc. Everything from the 512-byte boot sector up to this\n");
	kprintf("prompt is purpose-built.\n\n");
	kprintf("  bootloader   two-stage BIOS, and its own UEFI loader\n");
	kprintf("  cpu mode     32-bit protected mode, flat segmentation\n");
	kprintf("  interrupts   own IDT, 8259 PIC remapped to 0x20-0x2f\n");
	kprintf("  drivers      PS/2, USB 1 to 3, ATA, PIT, RTC, UART\n");
	kprintf("  memory       E820 parsing, 4 KiB frame bitmap, kmalloc\n");
	kprintf("  storage      ATA PIO, and a filesystem of its own\n");
}

static void cmd_usb(int argc, char **argv)
{
	int i, n;
	u16 vend = 0, dev = 0;
	int routed = 0;

	(void)argc; (void)argv;

	/* Every USB controller on the machine, so a report says what is
	 * there and not merely what is driven. */
	{
		struct pci_dev *p;
		int from = 0, any = 0;

		while ((p = pci_find_class(0x0c, 0x03, -1, from))) {
			const char *v = pci_vendor_name(p->vendor);

			kprintf("  %02x:%02x.%d  %-24s %s%s%04x\n",
				p->bus, p->dev, p->fn,
				pci_class_name(p->class, p->subclass,
					       p->prog_if),
				v ? v : "", v ? " " : "", p->device);
			any = 1;
			from = (int)(p - pci_at(0)) + 1;
		}
		if (!any)
			kprintf("  no USB controllers on the PCI bus\n");
		kprintf("\n");
	}

	/* Pre-xHCI machines: USB 2.0 is all there is, and the keyboard
	 * hangs off a rate-matching hub behind it. */
	if (!xhci_present() && ehci_present()) {
		u16 ev = 0, ed = 0;

		ehci_controller_id(&ev, &ed);
		kprintf("  xHCI not in use: %s\n", xhci_status());
		kprintf("  driving USB 2.0 instead: %04x:%04x, %s\n",
			ev, ed, ehci_status());
		kprintf("\n  registers\n");
		ehci_dump();

		kprintf("\n  ports\n");
		{
			int any = 0;

			for (i = 1; i <= ehci_ports(); i++) {
				const char *r = ehci_port_report(i - 1);

				if (r) {
					kprintf("    %-2d  %s\n", i, r);
					any = 1;
				}
			}
			if (!any)
				kprintf("    all %d report nothing connected\n",
					ehci_ports());
		}

		n = ehci_device_count();
		if (n) {
			kprintf("\n  devices\n");
			for (i = 0; i < n; i++)
				kprintf("    %-40s %u reports\n",
					ehci_device_name(i),
					ehci_device_reports(i));
		}
		kprintf("\n  %d keyboard%s, %d mouse/mice\n",
			ehci_keyboards(), ehci_keyboards() == 1 ? "" : "s",
			ehci_mice());
		if (!ehci_keyboards())
			kprintf("\n  ps/2      mouse %s\n",
				mouse_present() ? "answered" : "no answer");
		return;
	}

	if (!xhci_present()) {
		int uefi = g_boot && g_boot->loader == BOOT_UEFI;

		kprintf("  xHCI not in use: %s\n", xhci_status());
		kprintf("  EHCI not in use: %s\n\n", ehci_status());
		kprintf("  Nothing above is a controller Orvix can drive, so\n");
		kprintf("  USB devices reach this machine only through the\n");
		kprintf("  firmware's legacy emulation, as PS/2.\n");

		kprintf("\n  ps/2      mouse %s\n",
			mouse_present() ? "answered" : "no answer");

		if (uefi) {
			/* The emulation is the firmware's, and the firmware
			 * is gone. Saying "PS/2 emulation is your keyboard"
			 * is only true up to ExitBootServices. */
			kprintf("\n  Booted through UEFI. Most firmware shuts\n");
			kprintf("  that emulation down at ExitBootServices, so a\n");
			kprintf("  USB keyboard works in the boot menu and then\n");
			kprintf("  stops the moment Orvix takes over.\n");
			kprintf("\n  Try booting this stick in legacy/CSM mode:\n");
			kprintf("  the emulation stays up for a BIOS-era OS.\n");
		}
		return;
	}

	xhci_controller_id(&vend, &dev, &routed);
	kprintf("  controller  %04x:%04x, %s\n", vend, dev, xhci_status());
	if (routed)
		kprintf("              Intel port routing claimed for xHCI\n");

	kprintf("\n  ports\n");
	{
		int any = 0;

		for (i = 1; i <= xhci_ports(); i++) {
			const char *r = xhci_port_report(i);

			if (r) {
				kprintf("    %-2d  %s\n", i, r);
				any = 1;
			}
		}
		if (!any)
			kprintf("    all %d report nothing connected\n",
				xhci_ports());
	}

	n = xhci_device_count();
	if (!n) {
		kprintf("\n  No devices came up.\n");
		return;
	}

	kprintf("\n  devices\n");
	for (i = 0; i < n; i++)
		kprintf("    %-44s %u reports%s\n", xhci_device_name(i),
			xhci_device_reports(i),
			xhci_device_errors(i) ? " (with errors)" : "");
	kprintf("\n  %d keyboard%s, %d mouse/mice\n",
		xhci_keyboards(), xhci_keyboards() == 1 ? "" : "s",
		xhci_mice());
}

/* ------------------------------------------------------------------ *
 * The volume, the disk and the framebuffer
 * ------------------------------------------------------------------ */
static void cmd_df(int argc, char **argv)
{
	int y, mo, d, h, mi;

	(void)argc; (void)argv;
	if (!vol_mounted()) {
		kprintf("  no volume: files are kept in RAM and lost on reboot\n");
		return;
	}
	kprintf("  label      %s\n", vol_label());
	kprintf("  size       %u KiB in %u blocks of %u bytes\n",
		vol_total_kb(), vol_blocks(), vol_block_size());
	kprintf("  used       %u KiB in %u blocks (%u%%)\n",
		vol_used_kb(), vol_blocks_used(),
		vol_blocks() ? vol_blocks_used() * 100 / vol_blocks() : 0);
	kprintf("  files      %d, folders included, of %d\n", fs_count(),
		vol_max_files());
	if (fs_trash_count())
		kprintf("  in Trash   %d\n", fs_trash_count());
	kprintf("  state      %s, %u syncs over %u mount%s\n",
		vol_status(), vol_syncs(), vol_mounts(),
		vol_mounts() == 1 ? "" : "s");
	if (vol_stamp()) {
		vol_unpack(vol_stamp(), &y, &mo, &d, &h, &mi);
		kprintf("  last sync  %04d-%02d-%02d %02d:%02d\n",
			y, mo, d, h, mi);
	}
	kprintf("  location   LBA %u onward on the %s Orvix started from\n",
		vol_base_lba(), disk_usb() ? "USB stick" : "disk");
}

static void cmd_disk(int argc, char **argv)
{
	(void)argc; (void)argv;
	if (!disk_present()) {
		kprintf("  %s\n", disk_lost() ? "the USB stick is not in" :
			"no disk was found, and no USB stick with Orvix on it");
		return;
	}
	kprintf("  model      %s\n", disk_model());
	kprintf("  capacity   %u sectors, %u MiB\n",
		disk_sectors(), disk_sectors() / 2048);
	kprintf("  kind       %s\n", disk_usb() ? "USB stick" : "ATA disk");
	kprintf("  transfers  %u sectors read, %u written, %u errors\n",
		disk_reads(), disk_writes(), disk_errors());
	if (vol_mounted())
		kprintf("  volume     %u MiB, volume starts at LBA %u\n",
			vol_total_kb() / 1024, vol_base_lba());
}

static void cmd_sync(int argc, char **argv)
{
	int n;

	(void)argc; (void)argv;
	if (!vol_mounted()) {
		kprintf("sync: no volume is mounted; nothing is being saved\n");
		return;
	}
	n = vol_sync();
	if (n < 0) {
		kprintf("sync: write failed (%s)\n", vol_status());
		return;
	}
	kprintf("wrote %d file%s to %s\n", n, n == 1 ? "" : "s", vol_label());
}

static void cmd_notices(int argc, char **argv)
{
	(void)argc; (void)argv;
	notes_print();
}

static void cmd_battery(int argc, char **argv)
{
	(void)argc; (void)argv;
	battery_print();
}

static void cmd_lock(int argc, char **argv)
{
	(void)argc; (void)argv;
	lock_now();
}

/* Destructive, and the second word is the whole safety mechanism: a
 * mistyped `format` has to be inert, so the bare command only explains
 * itself. */
static void cmd_format(int argc, char **argv)
{
	if (!vol_mounted() && !disk_present()) {
		kprintf("format: no disk to format\n");
		return;
	}
	if (argc < 2 || strcmp(argv[1], "confirm") != 0) {
		kprintf("This erases %s and writes the files now in memory back.\n",
			vol_mounted() ? vol_label() : disk_model());
		kprintf("Run 'format confirm' if that is what you want.\n");
		return;
	}
	if (vol_format("Orvix") < 0 || vol_sync() < 0) {
		kprintf("format: failed\n");
		return;
	}
	kprintf("formatted: %u KiB free\n", vol_total_kb() - vol_used_kb());
	kprintf("the files currently in memory were written back\n");
}

static void cmd_sector(int argc, char **argv)
{
	static u8 sec[512];
	u32 lba, off;

	if (!disk_present()) {
		kprintf("sector: no disk\n");
		return;
	}
	if (argc < 2) {
		kprintf("usage: sector <lba>    (volume starts at %u)\n",
			vol_base_lba());
		return;
	}
	lba = (u32)atoi(argv[1]);
	if (lba >= disk_sectors()) {
		kprintf("sector is past the end of the disk\n");
		return;
	}
	if (disk_read(lba, 1, sec) < 0) {
		kprintf("sector: read of LBA %u failed\n", lba);
		return;
	}

	for (off = 0; off < 512; off += 16) {
		u32 i;

		kprintf("%04x  ", off);
		for (i = 0; i < 16; i++)
			kprintf("%02x ", sec[off + i]);
		kprintf(" ");
		for (i = 0; i < 16; i++)
			console_putc((sec[off + i] >= 0x20 && sec[off + i] < 0x7f)
				 ? (char)sec[off + i] : '.');
		kprintf("\n");
	}
}

static void cmd_fb(int argc, char **argv)
{
	(void)argc; (void)argv;

	if (!fb_ready()) {
		kprintf("  text console, 80x25: no linear framebuffer\n");
		return;
	}
	kprintf("  mode       %dx%d, %u bpp\n", fb_phys_width(),
		fb_phys_height(), g_boot ? g_boot->fb_bpp : 32);
	kprintf("  scale      %d%%, laid out as %dx%d\n", fb_scale(),
		fb_width(), fb_height());
	if (g_boot) {
		kprintf("  memory     %u KiB at 0x%x, %u bytes per line\n",
			g_boot->fb_pitch * (u32)fb_phys_height() / 1024,
			g_boot->fb_addr, g_boot->fb_pitch);
		kprintf("  channels   r at %u, g at %u, b at %u\n",
			g_boot->fb_rpos, g_boot->fb_gpos, g_boot->fb_bpos);
		kprintf("  source     %s\n",
			g_boot->loader == BOOT_UEFI
			? "UEFI Graphics Output Protocol"
			: "VESA BIOS mode set by stage 2");
		kprintf("  font       %s\n",
			g_boot->font_addr ? "VGA ROM 8x16, borrowed from the BIOS"
					  : "built into the kernel");
	}
	kprintf("  memory     %s\n",
		fb_wc() ? "write-combining" : "write-back (uncombined)");
	kprintf("  since boot %u regions pushed, %u MiB total\n",
		fb_flush_count(),
		(u32)(fb_flush_pixels() * 4 / (1024 * 1024)));
	if (fb_flush_count())
		kprintf("  average    %u pixels, %u%% of the screen\n",
			(u32)(fb_flush_pixels() / fb_flush_count()),
			(u32)(fb_flush_pixels() / fb_flush_count() * 100
			      / ((u32)fb_phys_width() * (u32)fb_phys_height())));

	kprintf("  Both loaders take the largest mode the display\n");
	kprintf("  offers, bounded by how much memory there is to\n");
	kprintf("  back it: the compositor needs four bytes a pixel\n");
	kprintf("  of real memory, so a bigger screen costs RAM.\n");
	kprintf("  Shapes no monitor ever had are skipped, and the\n");
	kprintf("  ceiling is 2560x1600.\n");
	kprintf("  To pick a mode yourself, mount the EFI partition\n");
	kprintf("  of the disk on another machine and put it in\n");
	kprintf("  EFI/BOOT/display.cfg as WIDTHxHEIGHT.\n");
	kprintf("  There is no mode switching from here: that needs a\n");
	kprintf("  driver for the actual graphics chip, and Orvix uses\n");
	kprintf("  the framebuffer the firmware set up.\n");
}

/* ------------------------------------------------------------------ *
 * Measurement
 *
 * Two numbers decide how fast the desktop can possibly be: how long it
 * takes to clear the back buffer, and how long it takes to push it to
 * the display. Everything else is drawing on top of those.
 * ------------------------------------------------------------------ */
static void cmd_bench(int argc, char **argv)
{
	u32 t0, blit_us, clear_us, bytes;
	int i, reps = 20;

	(void)argc; (void)argv;
	if (!fb_ready()) {
		kprintf("  no framebuffer to measure\n");
		return;
	}
	bytes = (u32)fb_phys_width() * (u32)fb_phys_height() * 4;

	t0 = timer_ms();
	for (i = 0; i < reps; i++)
		fb_flush();
	blit_us = (timer_ms() - t0) * 1000 / (u32)reps;

	t0 = timer_ms();
	for (i = 0; i < reps; i++)
		fb_fill(0, 0, fb_width(), fb_height(), 0);
	clear_us = (timer_ms() - t0) * 1000 / (u32)reps;

	kprintf("  surface    %dx%d, %u KiB per frame\n",
		fb_phys_width(), fb_phys_height(), bytes / 1024);
	kprintf("  blit       %u.%02u ms per frame", blit_us / 1000,
		blit_us % 1000 / 10);
	if (blit_us)
		kprintf("   (%u MiB/s)", (u32)((u64)bytes * 1000000u
					       / blit_us / (1024 * 1024)));
	kprintf("\n");
	kprintf("  clear      %u.%02u ms per frame", clear_us / 1000,
		clear_us % 1000 / 10);
	if (clear_us)
		kprintf("   (%u MiB/s)", (u32)((u64)bytes * 1000000u
						/ clear_us / (1024 * 1024)));
	kprintf("\n");
	kprintf("  memory     %s\n",
		fb_wc() ? "write-combining" : "write-back (uncombined)");
	if (blit_us + clear_us) {
		kprintf("  A frame is one composite plus one blit, so the\n");
		kprintf("  ceiling is roughly %u frames a second before any\n",
			1000000u / (blit_us + clear_us));
		kprintf("  drawing is done at all.\n");
	}

	gui_invalidate();		/* we just scribbled on the screen */
}

static void cmd_redraw(int argc, char **argv)
{
	(void)argc; (void)argv;
	gui_invalidate();
	if (!fb_ready()) {
		console_clear();
		draw_banner();
	}
}

static void cmd_beep(int argc, char **argv)
{
	u32 hz = 880, ms = 150;

	if (argc >= 2)
		hz = (u32)atoi(argv[1]);
	if (argc >= 3)
		ms = (u32)atoi(argv[2]);
	if (hz < 20)   hz = 20;
	if (hz > 20000) hz = 20000;
	if (ms > 5000) ms = 5000;

	kprintf("%u Hz for %u ms\n", hz, ms);
	beep_on(hz);
	sleep_ms(ms);
	beep_off();
}

/* ------------------------------------------------------------------ *
 * Hardware inventory
 * ------------------------------------------------------------------ */
static void cmd_lspci(int argc, char **argv)
{
	int i, n = pci_count();

	(void)argc; (void)argv;
	if (!n) {
		kprintf("  no PCI devices (no PCI bus, or none enumerated)\n");
		return;
	}
	for (i = 0; i < n; i++) {
		struct pci_dev *d = pci_at(i);

		if (!d)
			break;
		kprintf("  %02x:%02x.%u  %04x:%04x  %s\n",
			d->bus, d->dev, d->fn, d->vendor, d->device,
			pci_class_name(d->class, d->subclass, d->prog_if));
		kprintf("             %s\n", pci_vendor_name(d->vendor));
	}
	kprintf("  %d device%s\n", n, n == 1 ? "" : "s");
}

/* ------------------------------------------------------------------ *
 * Settings from the command line
 *
 * The Settings window is the usual way; this is here because a setting
 * that has made the desktop unreadable has to be reachable from a place
 * that is not the desktop.
 * ------------------------------------------------------------------ */
static void set_show(int id)
{
	char vbuf[16];

	kprintf("  %-22s %-12s %s\n", cfg_key(id),
		cfg_value_text(id, vbuf, sizeof(vbuf)), cfg_label(id));
}

static void set_values(int id)
{
	int i;

	switch (cfg_type(id)) {
	case ST_BOOL:
		kprintf("  values: on off\n");
		break;
	case ST_ENUM:
		kprintf("  values:");
		for (i = cfg_min(id); i <= cfg_max(id); i++)
			kprintf(" %s", cfg_choice(id, i));
		kprintf("\n");
		break;
	default:
		kprintf("  range: %d to %d\n", cfg_min(id), cfg_max(id));
		break;
	}
}

static void cmd_set(int argc, char **argv)
{
	char vbuf[16];
	int id, v, c;

	/* Bare `set`, or `set list`: everything, grouped the way the
	 * Settings window groups it, because a flat list of twenty-one
	 * keys is not readable. */
	if (argc < 2 || strcmp(argv[1], "list") == 0) {
		for (c = 0; c < SC_COUNT; c++) {
			kprintf("  %s\n", cfg_cat_name(c));
			for (id = 0; id < S_COUNT; id++)
				if (cfg_cat(id) == c)
					set_show(id);
		}
		return;
	}

	if (strcmp(argv[1], "reset") == 0) {
		cfg_reset_all();
		gui_invalidate();
		kprintf("all settings reset\n");
		return;
	}

	id = cfg_find(argv[1]);
	if (id < 0) {
		kprintf("set: no setting called '%s' (run 'set' for the "
			"list)\n", argv[1]);
		return;
	}

	if (argc < 3) {
		kprintf("  %s = %s\n", cfg_key(id),
			cfg_value_text(id, vbuf, sizeof(vbuf)));
		set_values(id);
		return;
	}

	switch (cfg_type(id)) {
	case ST_BOOL:
		if (strcmp(argv[2], "on") == 0 || strcmp(argv[2], "1") == 0)
			v = 1;
		else if (strcmp(argv[2], "off") == 0 ||
			 strcmp(argv[2], "0") == 0)
			v = 0;
		else {
			kprintf("set: %s takes on or off\n", cfg_key(id));
			return;
		}
		break;
	case ST_ENUM: {
		/* By name: the numbers behind an enum mean nothing to
		 * anyone reading or writing settings.conf. */
		int i;

		v = -1;
		for (i = cfg_min(id); i <= cfg_max(id); i++)
			if (strcasecmp(argv[2], cfg_choice(id, i)) == 0)
				v = i;
		if (v < 0) {
			kprintf("set: %s takes one of:\n", cfg_key(id));
			set_values(id);
			return;
		}
		break;
	}
	default:
		v = atoi(argv[2]);
		if (v < cfg_min(id) || v > cfg_max(id)) {
			kprintf("set: %s takes %d to %d\n", cfg_key(id),
				cfg_min(id), cfg_max(id));
			return;
		}
		break;
	}

	cfg_set(id, v);
	gui_invalidate();
	kprintf("  %s = %s\n", cfg_key(id),
		cfg_value_text(id, vbuf, sizeof(vbuf)));
	if (id == S_SCALE && v && v * 50 + 50 != fb_scale())
		kprintf("  this screen only has room for %d%%\n", fb_scale());
}

/* ------------------------------------------------------------------ *
 * What is in the App Store, by its name: this opens it. Doom is a command of
 * its own, so that it is in the list, and it is fetched if need be.
 * ------------------------------------------------------------------ */
static int app_from_store(const char *name, int fetch)
{
	int i = store_find(name);

	if (i < 0)
		return 0;
	if (store_state(i) == APP_HERE || fetch) {
		if (store_state(i) != APP_HERE)
			kprintf("Getting %s from the App Store. It opens by "
				"itself.\n", store_apps[i].title);
		store_run(i);
	} else {
#ifdef LIMITED
		kprintf("%s is in the App Store. It is free, like all of "
			"them.\n", store_apps[i].title);
#else
		kprintf("%s is in the App Store. 'pkg install %s' gets it.\n",
			store_apps[i].title, store_apps[i].name);
#endif
	}
	return 1;
}

static void cmd_doom(int argc, char **argv)
{
	(void)argc; (void)argv;
	app_from_store("doom", 1);
}

/* ------------------------------------------------------------------ *
 * Keyboard reference
 *
 * Printed rather than drawn, because the one time you need it is when
 * something about the desktop is not responding to the mouse.
 * ------------------------------------------------------------------ */
static void cmd_keys(int argc, char **argv)
{
	static const struct { const char *key, *what; } tbl[] = {
		{ NULL,           "Desktop" },
		{ "Alt-Tab",      "move to the next window (Alt-` goes back)" },
		{ "Alt-1..9",     "the first nine on the dock" },
		{ "Alt-Space",    "the Start menu; the Windows key does it too" },
		{ "Alt-F",        "the same, to find something: just type" },
		{ "Alt-Q",        "quick settings: network, dark, glass, volume" },
		{ "Alt-P",        "a picture of the window in front (or PrtSc)" },
		{ "Alt-M",        "maximise the front window, or put it back" },
		{ "Alt-Enter",    "only that window, on all of the screen" },
		{ "Alt-H",        "hide the front window" },
		{ "Alt-W",        "close the front window" },
		{ "Ctrl-Alt-Left", "the desktop before this; Right: the next" },
		{ "Ctrl-Alt-1..4", "that desktop. With Shift and an arrow, the"
				  " window comes along" },
		{ "Alt-L",        "lock the screen, or make a password for that" },
		{ "Alt-T",        "restore and cascade every window" },
		{ "Ctrl-Alt-Del", "restart" },

		{ NULL,           "Arranging windows" },
		{ "Alt-Left",     "fill the left half of the screen" },
		{ "Alt-Right",    "fill the right half" },
		{ "Alt-Up",       "fill the screen" },
		{ "Alt-Down",     "put it back, or hide it if it is already back" },
		{ "Alt-drag",     "move a window from anywhere inside it" },
		{ "Drag an edge", "resize from any edge or corner, not only the grip" },
		{ "Drag to an edge", "drop against the top or a side to snap it there" },

		{ NULL,           "Editing" },
		{ "Tab",          "complete a command, or a filename after it" },
		{ "Up / Down",    "walk back through the history" },
		{ "Ctrl-A / E",   "start of line / end of line" },
		{ "Ctrl-B / F",   "back one character / forward one" },
		{ "Ctrl-W",       "delete the word before the cursor" },
		{ "Ctrl-K",       "delete to the end of the line" },
		{ "Ctrl-U",       "delete the whole line" },
		{ "Ctrl-C",       "abandon the line" },
		{ "Ctrl-L",       "clear the screen" },

		{ NULL,           "Terminal" },
		{ "PgUp / PgDn",  "scroll back through the output" },
		{ "Wheel",        "the same, with the mouse" },
	};
	unsigned i;

	(void)argc; (void)argv;
	for (i = 0; i < sizeof(tbl) / sizeof(tbl[0]); i++) {
		if (!tbl[i].key) {
			u8 saved = console_get_color();

			kprintf("\n");
			console_set_color(VGA_WHITE, VGA_BLACK);
			kprintf("%s\n", tbl[i].what);
			console_restore_color(saved);
			continue;
		}
		kprintf("  %-14s %s\n", tbl[i].key, tbl[i].what);
	}
}

static const struct cmd cmds[] = {
	{ "about",   "what Orvix is and what is inside it",   cmd_about   },
	{ "append",  "append a line to a file",               cmd_append  },
	{ "banner",  "redraw the Orvix banner",               cmd_banner  },
	{ "battery", "how full a laptop's battery is",       cmd_battery },
	{ "beep",    "play a tone: beep [hz] [ms]",           cmd_beep    },
	{ "bench",   "time the blit and the screen clear",    cmd_bench   },
	{ "calc",    "work out a sum: calc 19.99 * 3",         cmd_calc    },
	{ "cat",     "print a file",                          cmd_cat     },
	{ "cd",      "go to a folder; on its own, home",      cmd_cd      },
	{ "clear",   "clear the screen",                      cmd_clear   },
	{ "color",   "set foreground/background color",      cmd_color   },
	{ "cp",      "copy a file or folder",                 cmd_cp      },
	{ "cpu",     "CPU vendor, model and feature flags",   cmd_cpu     },
	{ "crash",   "fault on purpose: page, data, code, stack, smash", cmd_crash   },
	{ "date",    "read the hardware clock",               cmd_date    },
	{ "df",      "how full the on-disk volume is",        cmd_df      },
	{ "disk",    "the disk or stick the volume lives on",      cmd_disk    },
	{ "doom",    "play Doom, from the App Store",    cmd_doom    },
	{ "echo",    "print the arguments",                   cmd_echo    },
	{ "edit",    "open a file in Notepad, or a new one",  cmd_edit    },
	{ "fb",      "the framebuffer and where it came from", cmd_fb     },
	{ "fetch",   "get a page or a file: fetch <url> [file]", cmd_fetch },
	{ "find",    "lines with a word in them: find <text> [file or folder]", cmd_find },
	{ "format",  "lay the volume down afresh",            cmd_format  },
	{ "halt",    "save, then stop the machine",           cmd_halt    },
	{ "help",    "list these commands",                   cmd_help    },
	{ "hexdump", "dump memory at an address",             cmd_hexdump },
	{ "history", "show the command history",              cmd_history },
	{ "keys",    "keyboard shortcuts and editing keys",   cmd_keys    },
	{ "lock",    "lock the screen, with a password",    cmd_lock    },
	{ "ls",      "list what is in this folder, or that one", cmd_ls   },
	{ "lspci",   "list the devices on the PCI bus",       cmd_lspci   },
	{ "mem",     "physical and heap memory usage",        cmd_mem     },
	{ "meminfo", "raw BIOS E820 memory map",              cmd_meminfo },
	{ "mkdir",   "make a folder",                         cmd_mkdir   },
	{ "mv",      "rename or move a file or folder",       cmd_mv      },
	{ "notices", "what has happened while it was on",    cmd_notices },
	{ "net",     "the network card, and our address",    cmd_net     },
	{ "open",    "open a file or folder in a window",     cmd_open    },
	{ "ping",    "see if a machine answers",             cmd_ping    },
	{ "pkg",     "applications: list/install/remove"  ,  cmd_pkg     },
	{ "pwd",     "which folder this is",                  cmd_pwd     },
	{ "reboot",  "save, then restart the machine",        cmd_reboot  },
	{ "redraw",  "force a full repaint of the screen",    cmd_redraw  },
	{ "rm",      "put a file or folder in Trash",         cmd_rm      },
	{ "sector",  "hex dump one disk sector",              cmd_sector  },
	{ "set",     "configure look and behavior",          cmd_set     },
	{ "sleep",   "pause for N milliseconds",              cmd_sleep   },
	{ "sync",    "write the volume out now",              cmd_sync    },
	{ "timer",   "ring in some minutes: timer 5, timer 30s", cmd_timer },
	{ "trash",   "what is in Trash; trash empty, or restore", cmd_trash },
	{ "uname",   "one-line system identification",        cmd_uname   },
	{ "update",  "get the latest version: update [status|back]", cmd_update },
	{ "uptime",  "time since boot",                       cmd_uptime  },
	{ "usb",     "USB controller and attached devices",   cmd_usb     },
	{ "ver",     "version and build information",         cmd_ver     },
	{ "welcome", "choose the look of it all again",       cmd_welcome },
	{ "write",   "write a line to a file (overwrites)",   cmd_write   },
	{ NULL, NULL, NULL }
};

/* ------------------------------------------------------------------ *
 * Line editor
 * ------------------------------------------------------------------ */
static void redraw(const char *buf, int len, int pos, int srow, int scol)
{
	/* How much was on screen last time. One trailing space is enough
	 * to scrub a backspace, and not enough for anything that shortens
	 * the line by more than a character: Ctrl-U on a full line left
	 * almost all of it still showing. */
	static int drawn;
	int i;

	vga_mirror(0);
	vga_move(srow, scol);
	for (i = 0; i < len; i++)
		vga_putc(buf[i]);
	for (i = len; i < drawn; i++)
		vga_putc(' ');
	drawn = len;
	vga_move(srow, scol + pos);
	vga_mirror(1);
}

static void complete(char *buf, int *len, int *pos)
{
	const char *match = NULL;
	int n = 0, i;

	if (*pos != *len)
		return;
	for (i = 0; cmds[i].name; i++) {
		if (strncmp(cmds[i].name, buf, (size_t)*len) == 0) {
			match = cmds[i].name;
			n++;
		}
	}
	if (n == 1) {
		int l = (int)strlen(match);

		if (l < EDIT_MAX) {
			strcpy(buf, match);
			buf[l] = ' ';
			buf[l + 1] = '\0';
			*len = *pos = l + 1;
		}
	} else if (n > 1) {
		kprintf("\n");
		for (i = 0; cmds[i].name; i++)
			if (strncmp(cmds[i].name, buf, (size_t)*len) == 0)
				kprintf("  %s", cmds[i].name);
		kprintf("\n");
	}
}

static void prompt(void)
{
	u8 saved = vga_get_color();

	vga_set_color(VGA_LGREEN, VGA_BLACK);
	vga_puts("orvix");
	if (cwd[0]) {
		vga_puts(":");
		vga_puts(fs_base(cwd));
	}
	vga_set_color(VGA_DGREY, VGA_BLACK);
	vga_puts("> ");
	vga_restore_color(saved);
}

static void readline(char *out)
{
	char buf[CMD_MAX];
	int len = 0, pos = 0;
	int hidx = hist_count;		/* one past the end == new line */
	int srow, scol;
	int reprint = 0;

	prompt();
	srow = vga_row();
	scol = vga_col();
	buf[0] = '\0';

	for (;;) {
		int k;

		while (!(k = kbd_poll())) {
			net_poll();
			update_poll();
			hlt();
		}
		switch (k) {
		case '\n':
			vga_move(srow, scol + len);
			vga_putc('\n');
			buf[len] = '\0';
			strcpy(out, buf);
			return;

		case '\b':
			if (pos > 0) {
				memmove(buf + pos - 1, buf + pos,
					(size_t)(len - pos));
				pos--;
				len--;
				reprint = 1;
				serial_puts("\b \b");
			}
			break;

		case KEY_DELETE:
			if (pos < len) {
				memmove(buf + pos, buf + pos + 1,
					(size_t)(len - pos - 1));
				len--;
				reprint = 1;
			}
			break;

		case KEY_LEFT:
			if (pos > 0) { pos--; reprint = 1; }
			break;

		case KEY_RIGHT:
			if (pos < len) { pos++; reprint = 1; }
			break;

		case KEY_HOME:
			pos = 0;
			reprint = 1;
			break;

		case KEY_END:
			pos = len;
			reprint = 1;
			break;

		case KEY_UP:
			if (hidx > 0) {
				hidx--;
				strzcpy(buf, hist[hidx], CMD_MAX);
				len = pos = (int)strlen(buf);
				reprint = 1;
			}
			break;

		case KEY_DOWN:
			if (hidx < hist_count) {
				hidx++;
				if (hidx == hist_count)
					buf[0] = '\0';
				else
					strzcpy(buf, hist[hidx], CMD_MAX);
				len = pos = (int)strlen(buf);
				reprint = 1;
			}
			break;

		case '\t':
			complete(buf, &len, &pos);
			prompt();
			srow = vga_row();
			scol = vga_col();
			reprint = 1;
			break;

		case 21:			/* Ctrl-U: kill the line */
			len = pos = 0;
			buf[0] = '\0';
			reprint = 1;
			break;

		case 3:				/* Ctrl-C: abandon the line */
			vga_move(srow, scol + len);
			vga_puts("^C\n");
			out[0] = '\0';
			return;

		case 12:			/* Ctrl-L: clear and redraw */
			vga_clear();
			prompt();
			srow = vga_row();
			scol = vga_col();
			reprint = 1;
			break;

		default:
			if (k >= 0x20 && k < 0x7f && len < EDIT_MAX) {
				memmove(buf + pos + 1, buf + pos,
					(size_t)(len - pos));
				buf[pos++] = (char)k;
				len++;
				reprint = 1;
				serial_putc((char)k);
			}
			break;
		}

		if (reprint) {
			buf[len] = '\0';
			redraw(buf, len, pos, srow, scol);
			reprint = 0;
		}
	}
}

/* ------------------------------------------------------------------ *
 * Dispatch
 * ------------------------------------------------------------------ */
/* Words end at a space. One that has to have spaces in it goes in quotes,
 * or has a backslash before each. Quotes further on in a word are only
 * letters: there are more of those in HTML than in file names. */
static int tokenize(char *line, char **argv)
{
	int argc = 0;
	char *out, *end;

	while (*line && argc < ARGV_MAX) {
		while (*line == ' ' || *line == '\t')
			*line++ = '\0';
		if (!*line)
			break;
		if (*line == '"') {
			for (end = line + 1; *end && *end != '"'; end++)
				;
			if (*end && (!end[1] || end[1] == ' ')) {
				argv[argc++] = line + 1;
				*end = '\0';
				line = end + 1;
				continue;
			}
		}
		argv[argc++] = out = line;
		while (*line && *line != ' ' && *line != '\t') {
			if (*line == '\\' && line[1] == ' ')
				line++;
			*out++ = *line++;
		}
		if (out != line) {
			*out = '\0';
			if (*line)
				*line++ = '\0';
		}
	}
	return argc;
}

static void remember(const char *line)
{
	int i;

	if (!line[0])
		return;
	if (hist_count && strcmp(hist[hist_count - 1], line) == 0)
		return;
	if (hist_count == HIST_MAX) {
		for (i = 1; i < HIST_MAX; i++)
			strcpy(hist[i - 1], hist[i]);
		hist_count--;
	}
	strzcpy(hist[hist_count++], line, CMD_MAX);
}

/* ------------------------------------------------------------------ *
 * The same shell, from somewhere else
 *
 * The windowed Terminal does its own line editing -- it has a proportional
 * font, a caret it draws itself and no VGA cursor to move -- but it must
 * not have its own idea of what the commands, the history or completion
 * are. So the parts that are not about the screen are exported, and the
 * two front ends share one command table and one history.
 * ------------------------------------------------------------------ */
void shell_remember(const char *line) { remember(line); }

int         shell_history_count(void) { return hist_count; }

const char *shell_history(int i)
{
	return (i >= 0 && i < hist_count) ? hist[i] : "";
}

void shell_execute(char *line)
{
	char *argv[ARGV_MAX];
	int argc, i;

	argc = tokenize(line, argv);
	if (!argc)
		return;

	for (i = 0; cmds[i].name; i++) {
		if (strcmp(argv[0], cmds[i].name) == 0) {
			if (!kept_command(cmds[i].name))
				cmds[i].fn(argc, argv);
			return;
		}
	}
	if (strcmp(argv[0], "cls") == 0)      { cmd_clear(argc, argv); return; }
	if (strcmp(argv[0], "version") == 0)  { cmd_ver(argc, argv);   return; }
	if (strcmp(argv[0], "shutdown") == 0) { cmd_halt(argc, argv);  return; }

	if (argc == 1 && app_from_store(argv[0], 0))
		return;
	kprintf("%s: command not found (try 'help')\n", argv[0]);
}

void shell_list_commands(void)
{
	int i;

	for (i = 0; cmds[i].name; i++)
		kprintf("  %-9s %s\n", cmds[i].name, cmds[i].help);
}

/* ---- completion ----
 *
 * The first word completes against the command table; anything after it
 * completes against what is in the folder it names, because every command
 * that takes an argument at all takes a filename. The candidates are
 * left in a table the caller can list, rather than printed here: the
 * windowed terminal has nowhere for a kprintf to go at this point.
 */
#define CAND_MAX 48
static char cands[CAND_MAX][FS_NAME_MAX + 16];
static int  ncands;

int         shell_candidate_count(void) { return ncands; }

const char *shell_candidate(int i)
{
	return (i >= 0 && i < ncands) ? cands[i] : "";
}

/* Where the word under the cursor starts. */
static int word_start(const char *buf, int pos)
{
	int i = pos;

	while (i > 0 && ((buf[i - 1] != ' ' && buf[i - 1] != '\t') ||
			 (i > 1 && buf[i - 2] == '\\')))
		i--;
	return i;
}

/* A name the way it is typed, and a slash after a folder. 0: too long. */
static int as_typed(const char *name, int dir, char *out, int room)
{
	int n = 0;

	for (; *name && n < room - 3; name++) {
		if (*name == ' ')
			out[n++] = '\\';
		out[n++] = *name;
	}
	if (dir)
		out[n++] = '/';
	out[n] = '\0';
	return !*name;
}

/* The longest prefix every candidate shares, so that a partial match
 * still makes progress instead of doing nothing at all. */
static int common_prefix(int from)
{
	int n = (int)strlen(cands[0]), i;

	for (i = 1; i < ncands; i++) {
		int k = from;

		while (k < n && cands[i][k] && cands[i][k] == cands[0][k])
			k++;
		n = k;
	}
	return n;
}

int shell_complete(char *buf, int cap, int *len, int *pos)
{
	int ws = word_start(buf, *pos);
	int wl;
	int first = (ws == 0);
	int i, n, only = strncmp(buf, "cd ", 3) == 0;

	ncands = 0;
	if (*pos != *len)
		return 0;		/* only at the end of the line */

	if (first) {
		wl = *pos;
		for (i = 0; cmds[i].name && ncands < CAND_MAX; i++)
			if (strncmp(cmds[i].name, buf, (size_t)wl) == 0)
				strcpy(cands[ncands++], cmds[i].name);
	} else {
		char dir[FS_NAME_MAX], typed[FS_NAME_MAX];

		/* The folder is as far as the last slash. */
		for (i = *pos; i > ws && buf[i - 1] != '/'; i--)
			;
		for (n = 0; ws < i && n < FS_NAME_MAX - 1; ws++)
			if (buf[ws] != '\\')
				typed[n++] = buf[ws];
		typed[n] = '\0';
		ws = i;
		wl = *pos - ws;
		if (!fs_path(cwd, typed, dir))
			return 0;
		for (i = 0; i < fs_count() && ncands < CAND_MAX; i++) {
			struct fs_file *f = fs_at(i);

			if (fs_in(f->name, dir) && (f->dir || !only) &&
			    as_typed(fs_base(f->name), f->dir, cands[ncands],
				     sizeof(cands[0])) &&
			    strncmp(cands[ncands], buf + ws, (size_t)wl) == 0)
				ncands++;
		}
	}

	if (!ncands)
		return 0;

	n = (ncands == 1) ? (int)strlen(cands[0]) : common_prefix(wl);
	if (n > wl && ws + n < cap - 2) {
		memcpy(buf + ws, cands[0], (size_t)n);
		*len = *pos = ws + n;
		/* A single match is finished, so leave the separator the
		 * next word needs; a shared prefix is not, and nor is a
		 * folder. */
		if (ncands == 1 && buf[*len - 1] != '/')
			buf[(*len)++] = ' ';
		*pos = *len;
		buf[*len] = '\0';
	}
	return ncands;
}

/* Where Ctrl-W should delete back to: over any run of spaces first, then
 * over the word itself, so a trailing space does not make it a no-op. */
int shell_word_back(const char *buf, int pos)
{
	int i = pos;

	while (i > 0 && (buf[i - 1] == ' ' || buf[i - 1] == '\t'))
		i--;
	while (i > 0 && buf[i - 1] != ' ' && buf[i - 1] != '\t')
		i--;
	return i;
}

void shell_run(void)
{
	char line[CMD_MAX];
	char *argv[ARGV_MAX];

	for (;;) {
		int argc, i, found = 0;

		readline(line);
		remember(line);
		argc = tokenize(line, argv);
		if (!argc)
			continue;

		for (i = 0; cmds[i].name; i++) {
			if (strcmp(argv[0], cmds[i].name) == 0) {
				if (!kept_command(cmds[i].name))
					cmds[i].fn(argc, argv);
				found = 1;
				break;
			}
		}
		/* a couple of friendly aliases */
		if (!found && (strcmp(argv[0], "cls") == 0)) {
			cmd_clear(argc, argv);
			found = 1;
		}
		if (!found && (strcmp(argv[0], "version") == 0)) {
			cmd_ver(argc, argv);
			found = 1;
		}
		if (!found && (strcmp(argv[0], "shutdown") == 0)) {
			cmd_halt(argc, argv);
			found = 1;
		}
		if (!found) {
			u8 saved = vga_get_color();

			vga_set_color(VGA_LRED, VGA_BLACK);
			kprintf("%s: command not found", argv[0]);
			vga_restore_color(saved);
			kprintf(" (try 'help')\n");
		}
	}
}
