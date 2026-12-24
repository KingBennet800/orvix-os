/* Orvix OS - kernel bring-up */
#include "include/orvix.h"
#include "net.h"
#include "store.h"
#include "update.h"
#include "sound.h"

#define MULTIBOOT_MAGIC 0x2badb002

struct boot_info *g_boot;

/* Multiboot 1 info block, only the fields we care about. */
struct mb_info {
	u32 flags;
	u32 mem_lower, mem_upper;
	u32 boot_device;
	u32 cmdline;
	u32 mods_count, mods_addr;
	u32 syms[4];
	u32 mmap_length, mmap_addr;
} __attribute__((packed));

struct mb_mmap {
	u32 size;
	u64 base;
	u64 length;
	u32 type;
} __attribute__((packed));

static struct boot_info  synth_bi;
static struct e820_entry synth_map[48];

/* Build an Orvix boot_info out of whatever GRUB handed us. */
static struct boot_info *from_multiboot(struct mb_info *mb)
{
	u32 n = 0;

	if (mb->flags & (1u << 6)) {
		u8 *p   = (u8 *)mb->mmap_addr;
		u8 *end = p + mb->mmap_length;

		while (p < end && n < 48) {
			struct mb_mmap *e = (struct mb_mmap *)p;

			synth_map[n].base   = e->base;
			synth_map[n].length = e->length;
			synth_map[n].type   = e->type;
			synth_map[n].attr   = 1;
			n++;
			p += e->size + 4;
		}
	} else if (mb->flags & (1u << 0)) {
		/* No map, just the classic lower/upper totals. */
		synth_map[n].base   = 0;
		synth_map[n].length = (u64)mb->mem_lower * 1024;
		synth_map[n].type   = E820_USABLE;
		n++;
		synth_map[n].base   = 0x100000;
		synth_map[n].length = (u64)mb->mem_upper * 1024;
		synth_map[n].type   = E820_USABLE;
		n++;
	}

	synth_bi.magic          = BOOTINFO_MAGIC;
	synth_bi.mmap_count     = n;
	synth_bi.mmap_addr      = (u32)synth_map;
	synth_bi.kernel_sectors = 0;
	synth_bi.boot_drive     = 0xff;
	return &synth_bi;
}

/* Fallback when neither loader gave us anything usable. */
static struct boot_info *assume_16mb(void)
{
	synth_map[0].base   = 0;
	synth_map[0].length = 0x9fc00;
	synth_map[0].type   = E820_USABLE;
	synth_map[1].base   = 0x100000;
	synth_map[1].length = 0x1000000 - 0x100000;
	synth_map[1].type   = E820_USABLE;

	synth_bi.magic      = BOOTINFO_MAGIC;
	synth_bi.mmap_count = 2;
	synth_bi.mmap_addr  = (u32)synth_map;
	synth_bi.boot_drive = 0xff;
	return &synth_bi;
}

/* Init runs before we know which console to use, so each step is recorded
 * and the whole log is replayed once a console exists. Serial gets it
 * immediately, which is what you want when something fails early. */
static const char *steps[16];
static int nsteps;

/* How many USB ports have something attached, whether or not it was
 * driven. The difference between "nothing is plugged in" and "something
 * is plugged in and did not work" is the whole diagnosis. */
static int usb_ports_connected(void)
{
	int i, n = 0;

	if (!xhci_present())
		return 0;
	for (i = 1; i <= xhci_ports(); i++)
		if (xhci_port_report(i))
			n++;
	return n;
}

static void note(const char *what)
{
	if (nsteps < (int)(sizeof(steps) / sizeof(steps[0])))
		steps[nsteps++] = what;
	serial_puts("[orvix] ");
	serial_puts(what);
	serial_putc('\n');
	splash_step(what);
}

static void replay(void)
{
	u8 saved = console_get_color();
	int i;

	for (i = 0; i < nsteps; i++) {
		console_puts("  [");
		console_set_color(VGA_LGREEN, VGA_BLACK);
		console_puts("ok");
		console_restore_color(saved);
		console_puts("] ");
		console_puts(steps[i]);
		console_putc('\n');
	}
}

void kmain(u32 magic, u32 info)
{
	static char line[80];
	const char *loader;
	int no_pointer, usb_kbd_failed, hold_report;
	struct fs_file *motd;
	int graphical;
	int usb_devices = 0;

	serial_init();
	serial_puts("\n[orvix] kernel entered\n");

	if (magic == MULTIBOOT_MAGIC) {
		g_boot = from_multiboot((struct mb_info *)info);
		loader = "Multiboot";
	} else {
		struct boot_info *bi = (struct boot_info *)info;

		if (info && bi->magic == BOOTINFO_MAGIC) {
			g_boot = bi;
			loader = bi->loader == BOOT_UEFI
			       ? "Orvix UEFI loader"
			       : "Orvix stage2 (BIOS)";
		} else {
			g_boot = assume_16mb();
			loader = "unknown (assuming 16 MiB)";
		}
	}

	gdt_init();
	note("global descriptor table");

	idt_init();
	note("interrupt descriptor table, PIC remapped to 0x20");

	cpu_detect();
	guard_init();
	note("CPU identified");

	/* Before anything can execute a floating point instruction, which
	 * in practice means before Doom. Nothing in the kernel's own code
	 * uses the FPU -- it is built -mgeneral-regs-only -- so this is
	 * entirely for the engine's benefit. */
	note(cpu_fpu_init() ? "x87 FPU ready" : "no x87 FPU on this CPU");

	mem_init(g_boot);
	note("physical memory manager and kernel heap");

	paging_init(g_boot);
	gdt_double_fault();
	snprintf(line, sizeof(line),
		 "paging enabled, %u MiB identity-mapped with %s pages%s",
		 paging_mapped() / (1024 * 1024),
		 paging_nx() ? "2 MiB" : paging_pse() ? "4 MiB" : "4 KiB",
		 paging_nx() ? ", data cannot be run" : "");
	note(line);

	/* Pick a console: the framebuffer if the BIOS gave us one. */
	graphical = fb_init(g_boot);
	if (!graphical && g_boot->fb_addr) {
		/* The BIOS already switched the display to graphics and we
		 * cannot switch it back without real mode, so the VGA text
		 * console below will be invisible. Serial still works. */
		serial_puts("[orvix] WARNING: VESA mode set but fb_init "
			    "failed; console is serial-only\n");
	}
	if (graphical) {
		fbcon_init();
		console_set(&console_fb);
	} else {
		vga_init();
		console_set(&console_vga);
	}

	/* The loading screen draws with theme[], and settings_init() is a
	 * long way below here -- the whole point of the screen is to cover
	 * the part of the boot that happens first. So the palette gets its
	 * defaults now; the settings file can change it later. */
	if (graphical) {
		settings_theme_defaults();
		splash_begin();
	}

	timer_init();
	note("PIT timer at 100 Hz");

	keyboard_init();
	note("PS/2 keyboard");

	if (graphical) {
		mouse_init(fb_width(), fb_height());
		note(mouse_present() ? "PS/2 mouse" : "no PS/2 mouse found");
	}

	ramfs_init();
	note("in-memory filesystem ready");

	/* Storage, before settings: settings.conf lives on the volume, and
	 * reading it back is the whole reason the volume is mounted this
	 * early rather than on first use. */
	if (ata_init()) {
		static char al[80];

		snprintf(al, sizeof(al), "ATA disk: %s, %u MiB",
			 ata_model(), ata_sectors() / 2048);
		note(al);

		{
			int rc = vol_mount();
			static char vl[96];

			if (rc < 0) {
				snprintf(vl, sizeof(vl), "no Orvix volume "
					 "(%s): files are kept in RAM",
					 vol_status());
				note(vl);
			} else if (rc == 1) {
				first_run = 1;
				fs_home();
				/* Nothing of ours was on the disk, so a
				 * fresh volume was laid down. Write the
				 * files that are in memory out to it, so
				 * what is on the disk matches what is on
				 * screen from the very first boot. */
				vol_sync();
				snprintf(vl, sizeof(vl),
					 "%s: %u KiB on a fresh volume",
					 vol_label(), vol_used_kb());
				note(vl);
			} else {
				/* Mounting only reads the superblock and
				 * the directory. This is what actually
				 * brings the files back -- without it the
				 * only files in the ramfs are the built-in
				 * defaults, every saved file silently
				 * vanishes on reboot, and the next sync
				 * writes the defaults back over it. */
				int n = vol_load();

				snprintf(vl, sizeof(vl),
					 "%s: %d file%s, %u KiB from the "
					 "volume on disk", vol_label(),
					 n, n == 1 ? "" : "s", vol_used_kb());
				note(vl);
			}
		}
	} else {
		note("no ATA disk: files are kept in RAM");
	}

	settings_init();
	update_init();
	note("settings loaded");

	pkg_init();
	store_init();
	{
		static char pl[64];

		snprintf(pl, sizeof(pl),
			 "package manager: %d of %d packages installed",
			 pkg_installed_count(), pkg_count());
		note(pl);
	}

	/* Where the Doom data is, if it is anywhere. Cheap: it reads one
	 * sector and checks a header. */
	wad_init(g_boot);
	if (wad_present()) {
		static char wl[96];

		snprintf(wl, sizeof(wl), "game data: %s, %u KiB from %s",
			 wad_name(), wad_size() / 1024, wad_source());
		note(wl);
	}

	sti();
	note("interrupts enabled");
	{
		static char sp[72];

		cpu_measure();
		snprintf(sp, sizeof(sp), "speed: %u million steps a second%s%s",
			 cpu_speed(), cpu_is_qemu() ? ", in QEMU or UTM" : "",
			 cpu_light() ? "; light effects" : "");
		note(sp);
	}

	/* USB comes up last, and only now: every timeout in the driver is
	 * measured against the timer tick, so none of it can run with
	 * interrupts still masked. */
	pci_init();
	{
		static char pc[64];

		snprintf(pc, sizeof(pc), "PCI: %d devices", pci_count());
		note(pc);
	}

	/* The address comes later, by itself: nothing waits for it. */
	{
		static char nl[112];

		net_init();
		snprintf(nl, sizeof(nl), "network: %s", e1000_status());
		note(nl);
		sound_init();
		snprintf(nl, sizeof(nl), "sound: %s", sound_card());
		note(nl);
	}

	if (xhci_init()) {
		static char xl[112];
		static char dl[4][96];
		static char pl[8][96];
		int n, k = 0;

		n = xhci_enumerate();
		snprintf(xl, sizeof(xl), "USB (xHCI): %s, %d device%s",
			 xhci_status(), n, n == 1 ? "" : "s");
		note(xl);

		/* Into the report, not only down the serial line. On a
		 * machine whose only keyboard is a USB one that did not
		 * come up, the screen is the single channel left -- there
		 * is no way to type `usb` to ask. */
		for (n = 0; n < xhci_device_count() && n < 4; n++) {
			snprintf(dl[n], sizeof(dl[n]), "  usb: %s",
				 xhci_device_name(n));
			note(dl[n]);
		}
		usb_devices = xhci_device_count();

		/* Something is plugged in and we failed to drive it as a
		 * keyboard: print what every occupied port actually did. */
		if (!xhci_keyboards() && usb_ports_connected()) {
			note("  no USB keyboard came up. Ports:");
			for (n = 1; n <= xhci_ports() && k < 8; n++) {
				const char *r = xhci_port_report(n);

				if (!r)
					continue;
				snprintf(pl[k], sizeof(pl[k]), "    port %d: %s",
					 n, r);
				note(pl[k]);
				k++;
			}
		}
	} else {
		static char xl[112];

		snprintf(xl, sizeof(xl), "USB: %s", xhci_status());
		note(xl);

		/* No xHCI. On anything built before about 2012 that is
		 * the normal answer, and USB 2.0 is all there is. */
		if (ehci_init()) {
			static char el[112];
			static char ed[4][96];
			static char ep[8][96];
			int n, k = 0;

			n = ehci_enumerate();
			snprintf(el, sizeof(el), "USB (EHCI): %s, %d device%s",
				 ehci_status(), n, n == 1 ? "" : "s");
			note(el);

			for (n = 0; n < ehci_device_count() && n < 4; n++) {
				snprintf(ed[n], sizeof(ed[n]), "  usb: %s",
					 ehci_device_name(n));
				note(ed[n]);
			}
			usb_devices += ehci_device_count();

			if (!ehci_keyboards() && ehci_ports_connected()) {
				note("  no USB keyboard came up. Ports:");
				for (n = 1; n <= ehci_ports() && k < 8; n++) {
					const char *r = ehci_port_report(n);

					if (!r)
						continue;
					snprintf(ep[k], sizeof(ep[k]),
						 "    port %d: %s", n, r);
					note(ep[k]);
					k++;
				}
			}
		} else {
			static char el[112];

			snprintf(el, sizeof(el), "USB (EHCI): %s",
				 ehci_status());
			note(el);
		}
	}

	/* Last, because the USB 2 driver has to have let go of what is too
	 * slow for it before these can see it. */
	if (uhci_init()) {
		static char ul[112];
		static char ud[4][96];
		int n = uhci_device_count();

		snprintf(ul, sizeof(ul), "USB (UHCI): %s, %d device%s",
			 uhci_status(), n, n == 1 ? "" : "s");
		note(ul);
		for (n = 0; n < uhci_device_count() && n < 4; n++) {
			snprintf(ud[n], sizeof(ud[n]), "  usb: %s",
				 uhci_device_name(n));
			note(ud[n]);
		}
		usb_devices += uhci_device_count();
	}

	/* Is the full report worth the screen, or is the loading screen the
	 * better thing to be looking at?
	 *
	 * Normally the loading screen wins: the report is twenty lines of
	 * [ok] that tell a stranger nothing, and all of it has already
	 * gone down the serial line. It stops being decoration the moment
	 * something is wrong that the reader cannot ask about -- no
	 * pointer, or a USB keyboard that did not come up -- because then
	 * it is the only account there is, and it cannot be requested from
	 * a shell nobody can type into.
	 *
	 * console_set(NULL) sends kprintf to the serial line and nowhere
	 * else, which is how the report below is kept off a screen that
	 * is busy showing something better. */
	no_pointer = graphical && !mouse_present() && !xhci_mice() &&
		     !ehci_mice() && !uhci_mice();
	usb_kbd_failed = !uhci_device_count() &&
			 (uhci_unusable() ||
			  (xhci_present() && !xhci_keyboards() &&
			   usb_ports_connected()) ||
			  (ehci_present() && !ehci_keyboards() &&
			   ehci_ports_connected()));
	hold_report = !graphical || no_pointer || usb_kbd_failed;

	if (hold_report)
		splash_abandon();
	else
		console_set(NULL);

	draw_banner();
	replay();

	kprintf("\n");
	kprintf("  loader     %s\n", loader);
	kprintf("  cpu        %s\n", cpu_brand());
	kprintf("  memory     %u KiB total, %u KiB available\n",
		mem_total_kb(), mem_free_kb());
	if (graphical)
		kprintf("  display    %dx%d, %u bpp, framebuffer at %p\n",
			fb_phys_width(), fb_phys_height(), g_boot->fb_bpp,
			(void *)g_boot->fb_addr);
	else
		kprintf("  display    VGA text 80x25 (no VESA mode)\n");
	if (g_boot->boot_drive != 0xff)
		kprintf("  boot disk  0x%x\n", g_boot->boot_drive);
	kprintf("\n");

	motd = fs_find("motd.txt");
	if (motd && motd->size) {
		u8 saved = console_get_color();

		console_set_color(VGA_LCYAN, VGA_BLACK);
		console_puts(motd->data);
		console_restore_color(saved);
		console_putc('\n');
	}

	if (xhci_present() && (!usb_devices || !mouse_present())) {
		int p;

		int any = 0;

		kprintf("  USB ports\n");
		for (p = 1; p <= xhci_ports(); p++) {
			const char *r = xhci_port_report(p);

			if (r) {
				kprintf("    %-2d  %s\n", p, r);
				any = 1;
			}
		}
		if (!any)
			kprintf("    all %d report nothing connected\n",
				xhci_ports());
		kprintf("\n");
	}

	if (graphical) {
		serial_puts("[orvix] starting desktop\n");
		sound_play(SND_HELLO);

		if (hold_report) {
			/* Left up long enough to read, or to photograph. */
			if (usb_kbd_failed)
				serial_puts("[orvix] holding the boot report: "
					    "a USB device is attached but no "
					    "keyboard came up\n");
			sleep_ms(12000);
		} else {
			splash_done();
		}

		/* The desktop owns the screen from here; a stray kprintf
		 * must not land on top of it. The terminal window installs
		 * itself as the console while a command runs. */
		console_set(NULL);
		gui_run();
	}

	serial_puts("[orvix] entering text shell\n");
	shell_run();

	panic("the shell returned, which should be impossible");
}
