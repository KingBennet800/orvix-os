# Orvix OS

A small, genuinely bootable 32-bit x86 operating system written from scratch,
with a graphical desktop inspired by classic Mac OS.

No Linux, no BSD, no GRUB, no libc, no graphics library. Every byte from the
512-byte boot sector up to the window manager is in this repository.

![The Orvix desktop](docs/desktop.png)

## Quick start

```bash
make          # build the disk, floppy and CD images
make run      # boot it in QEMU
```

To include Doom, fetch the two things that are not ours to carry first:

```bash
./tools/fetch-doom.sh   # doomgeneric, and where to get DOOM1.WAD
make
```

Without them everything else still builds, and the Doom window says so
when you open it.

`make run` opens a QEMU window and mirrors the console to your terminal over
COM1. The desktop comes up after the boot log; type `help` in the Terminal
window.

## What it actually does

| Area | Implementation |
|---|---|
| Boot | Two-stage BIOS bootloader; INT 13h LBA reads with a full CHS fallback |
| CPU mode | Real mode → 32-bit protected mode, flat segmentation |
| Memory | BIOS E820 parsing, 4 KiB physical frame bitmap, `kmalloc`/`kfree` heap |
| Paging | Identity-mapped, 4 MiB PSE pages (4 KiB fallback), `CR0.PG` enabled |
| Interrupts | Own IDT, all 32 exceptions, 8259 PIC remapped to `0x20`–`0x2f` |
| Drivers | VGA text 80×25, PS/2 keyboard and mouse, PIT timer, CMOS RTC, 16550 UART |
| USB | PCI enumeration, xHCI host controller, HID boot keyboard and mouse |
| Graphics | VESA linear framebuffer set from real mode, double-buffered |
| Input | PS/2 keyboard and mouse (IRQ12, IntelliMouse wheel), and USB keyboard and mouse over xHCI |
| Desktop | Window manager, menu bar, dragging, zoom, icons, scrollbars |
| Packages | Local package manager with versions and dependency resolution |
| Storage | ATA PIO disk driver and its own on-disk filesystem; files, settings and packages survive a reboot |
| Sound | PC speaker, PIT channel 2 |
| Userland | A shell with history, cursor editing and tab completion |

It also understands Multiboot 1, so GRUB can boot `build/kernel.bin` directly
if you would rather not use the included bootloader.

## The desktop

Stage 2 asks the BIOS for a linear-framebuffer VESA mode (1024x768x32 by
preference, down to 640x480x24) before leaving real mode, and copies the VGA
ROM's 8x16 character generator somewhere the kernel can reach. From then on
every pixel, glyph and window is drawn by Orvix itself.

Rendering is immediate-mode into a 32-bit back buffer. The whole scene is
recomposed only when something changes; moving the mouse on its own saves,
redraws and flushes just the two 16x16 rectangles involved, so tracking the
pointer costs nothing.

**Menus** — click a title to drop it, move to highlight, click to choose.
Greyed items are genuinely disabled.

**Windows** — pinstriped title bars, a close box on the active window only, a
hard one-pixel drop shadow. Drag by the title bar; clicking a background
window raises it without passing the click through.

**Applications**

| Always present | |
|---|---|
| Terminal | The full shell, in a window. Several can run at once. |
| About This Computer | Live memory bars, CPU, display and mouse status |
| Orvix (Files) | The ramfs; double-click a file to open it |
| Text viewer | Scroll with the arrow keys |
| Calculator | Four-function, mouse or keyboard |
| Package Manager | Browse, install and remove packages |

| Installed by package | |
|---|---|
| Clock | Analogue face driven by the CMOS RTC (installed by default) |
| Puzzle | The sliding fifteen |
| Notepad | Text editor; Ctrl-S writes back to the ramfs |
| Paint | One-bit drawing pad with pencil, eraser and brush size |
| Monitor | Live heap graph, uptime, package and file counts |

![Puzzle, Monitor and Clock](docs/apps.png)

Windows have a close box on the left of the title bar and a zoom box on
the right; double-clicking the title bar zooms too. Buttons, dialogs and
tiles are drawn as rounded rects, and lists get a proper scrollbar with
arrows and a proportional thumb.

Double-clicking the disk icon opens the file list; double-clicking a file
opens a viewer:

![Files and viewer](docs/files.png)

## The package manager

Orvix has no network, so "local" is literal: the repository is a read-only
catalogue compiled into the kernel image. Installing copies a package's
payload onto the volume and switches on any application it provides, which
appears on the rail immediately.

What makes it a package manager rather than a file copier is the
bookkeeping — versions, recursive dependency resolution before install, and
reverse-dependency checks that refuse a removal which would strand
something else.

![Package Manager](docs/packages.png)

The same catalogue is reachable from the shell:

```
pkg list              every package, installed ones marked
pkg installed         just what is installed
pkg info <name>       version, size, dependencies, files, provided app
pkg search <text>     match names and summaries, case-insensitively
pkg install <name>    pulls in dependencies first
pkg remove <name>     refused if something still depends on it
```

![pkg on the command line](docs/pkg-cli.png)

`orvix-base` is marked essential and will not be removed. The installed set
is recorded in `pkg.state` on the volume and read back at boot, so the
applications you installed are still on the rail next time. A volume that
has never been used starts with base, docs, storage notes, the clock and
the calendar.

### Mouse

The mouse hangs off the 8042's auxiliary port on IRQ12. Orvix performs the
IntelliMouse sample-rate knock (200, 100, 80) at startup; if the device
answers with ID 3 it switches to four-byte packets and the scroll wheel
works. Byte 0 of every packet has bit 3 set, which is how the driver
resynchronises if a byte is ever dropped.

## Storage

Files, settings and the installed package set are kept on the disk the
machine booted from, and come back on their own at the next boot. Nothing
in the system has a save button: the applications write to files, and the
volume decides when those files reach the disk.

![Disks](docs/disks.png)

### The driver

`kernel/ata.c` is an ATA driver in the dullest style available: 28-bit
LBA, polled PIO, one command per run of sectors, no DMA and no interrupts.
It probes primary master, primary slave, then the secondary channel, and
rejects anything that answers with the ATAPI signature, because a CD-ROM
cannot be written to. Every write is followed by an explicit `FLUSH CACHE`
-- without it a drive may acknowledge a write it has not committed.

### The volume

On top of that sits a small FAT-style filesystem, laid down 2 MiB into the
disk so it can never collide with the kernel image. The build refuses to
produce an image whose kernel would reach that far.

| Offset from LBA 4096 | Contents |
|---|---|
| sector 0 | Superblock: magic, block size, block count, label, sync count |
| sectors 1–16 | Allocation table, one 16-bit entry per block |
| sectors 17–24 | Directory, 64 entries of 64 bytes |
| sectors 32+ | Data, in 4 KiB blocks |

The allocation table is also the free map: `0` is a free block, `0xffff`
ends a file, anything else is the next block of it. One structure rather
than a bitmap plus an extent list means there is a single thing to keep
consistent, which matters more here than packing density.

A sync rebuilds the table and the directory from the files in memory and
lays the data out again from block zero. At this scale that costs a few
hundred kilobytes of I/O and removes every incremental allocation path,
and with it every way for the two copies to drift apart. Data goes down
first and the superblock last, so losing power midway leaves the previous
consistent volume rather than a table pointing at rubble.

You can see it for yourself: **Disk Sectors** reads any LBA on the drive
and names the region it falls in. LBA 4096 is the superblock, with `ORVX`
in the first four bytes and the volume label in plain text.

![Disk Sectors on the superblock](docs/sectors.png)

### When it writes

Changing a file marks the volume dirty and stamps the time. The desktop
and the shell both call `vol_tick()` from their idle paths, which writes
everything out once about a second has passed with no further changes --
so typing into Notepad is a memory copy per keystroke, not a disk write
per keystroke, and the file is on the disk a moment after you stop.

`halt` and `reboot` flush first. `sync` writes immediately.

```
df        how full the volume is, how many syncs, when it last wrote
disk      the drive: model, capacity, sectors read and written, errors
sync      write it out now
sector N  hex dump one sector
format    erase the volume (asks first; 'format confirm' does it)
```

### It will not write to a disk that is not its own

The driver talks to the IDE ports directly, and on a real machine those
lead to whatever disk is bolted inside it — not necessarily the one the
BIOS booted from. Boot Orvix off a USB stick on a laptop and the first
ATA disk is the laptop's own; laying a filesystem 2 MiB into that would
land on somebody's EFI partition.

So the boot sector carries a signature, pinned by the linker at offset
430 in the dead space before the partition table, and nothing is mounted
or formatted unless sector 0 of the ATA disk carries it. A disk Orvix was
never installed on is left alone:

```
[orvix] disk: QEMU HARDDISK, 16 MiB
[orvix] the ATA disk is not an Orvix disk; leaving it alone, files stay in RAM
```

That is also why booting the stick on a real machine usually gives you no
persistence: a USB stick is reached through the BIOS, not through the IDE
ports, so Orvix cannot see the disk it booted from. Written to an actual
IDE or legacy-mode SATA disk, it saves.

A disk that is ours but has no volume yet is formatted on first boot.
With no disk at all everything still works — files live in RAM and the
boot log and `df` both say so.

### What persists

| | |
|---|---|
| Files | Everything in `ls`, including anything a package installed |
| Settings | `settings.conf`, written whenever a value changes, read at boot |
| Packages | `pkg.state`, so the rail comes up with the same applications |
| Calendar notes | `calendar.txt`, one `YYYY-MM-DD note` line per day |
| Spreadsheets | `book1.sheet`, one `A1=content` line per cell |
| Snake high score | `snake.score` |
| Tones patterns | `tones.seq` |

All of them are plain text you can `cat`, and the formats are the obvious
ones, so the calendar file is readable without the calendar.

A rebuild keeps the volume: `make` lifts the region out of the old image
and puts it back afterwards. `make fresh` throws it away instead.

## USB

Firmware emulates a PS/2 keyboard for a USB one while its own services
are running. It rarely does the same for a mouse, and the emulation is
on borrowed time once the OS takes over — so on a machine with no PS/2
ports, Orvix booted with a working keyboard and a dead pointer. The way
out is to drive the controller.

![lspci and usb](docs/usb.png)

### What is there

`kernel/pci.c` is configuration mechanism 1 — the 0xCF8/0xCFC port pair
— with a blind scan of all 256 buses. No ACPI, no bridge recursion;
8192 config reads take microseconds and every machine answers.

`kernel/xhci.c` drives the controller every machine built since about
2012 has, including for the ports labelled USB 2.0. xHCI is ring-based
rather than register-poked: the driver and the controller pass each
other 16-byte Transfer Request Blocks through circular buffers, and a
cycle bit that flips on each wrap tells the consumer a fresh entry from
a stale one.

| Ring | Direction |
|---|---|
| Command | driver → controller: enable a slot, address a device, configure an endpoint |
| Event | controller → driver: completions, port-status changes |
| Transfer | one per endpoint, carrying the reports |

Bring-up is: take ownership from the firmware's SMM driver, halt, reset,
allocate the device-context array, scratchpads, command ring and event
ring, then run. Each connected port is reset, given a slot, addressed,
and asked for its descriptors. An interface that reports class 3,
subclass 1 is a HID **boot** device, which is the whole reason this is
tractable: boot keyboards and boot mice have a report layout fixed by
the specification, so there is no report-descriptor parser here.

Nothing uses interrupts. The event ring is polled from the compositor's
idle loop, which costs one uncached read per frame and avoids setting
up MSI, working out which line the firmware routed, or making the input
path re-entrant.

```
orvix> usb
  controller  xHCI, 8 ports, 8 slots, 32-byte contexts (moved to 0xfebe0000)
  high keyboard on port 5, 0627:0001             7 reports
  high mouse on port 6, 0627:0001               12 reports
  1 keyboard, 1 mouse/mice
```

A USB keyboard produces exactly what the PS/2 path produces — an ASCII
byte or a `KEY_*` constant — and hands it to `kbd_inject()`. A USB mouse
supplies deltas and a button mask to `mouse_inject()`. Nothing
downstream knows there are two kinds of keyboard, or which one a
keystroke came from.

### Two things that are easy to get wrong

**The BAR is above 4 GiB.** 64-bit firmware puts 64-bit BARs wherever it
likes, and on a UEFI machine that is routinely tens of gigabytes up:
OVMF parks the controller at `0xC000000000`. A 32-bit kernel cannot
address it, map it, or drive it. The firmware has handed the machine
over by then, so Orvix reassigns the BAR into a free window below 4 GiB
— avoiding RAM, the framebuffer, every other device's BAR, and the
interrupt controllers at the top — and says so:

```
USB (xHCI): 8 ports, 8 slots, 32-byte contexts (moved to 0xfebe0000)
```

**One transfer in flight is not enough.** An interrupt endpoint reports
the keys *currently held*, not transitions. With a single buffer queued,
a press and its release that both happen while the driver is busy
drawing cancel out, and the controller delivers "nothing is pressed" —
the keystroke vanishes. Eight buffers stay queued so the hardware can
record the transitions while the software is elsewhere.

### What is not here

Only the HID boot protocol, so: keyboards and mice. Not USB mass
storage (which is why a stick has no persistence), not hubs — a device
behind an external hub is not enumerated — and not UHCI, OHCI or EHCI,
the pre-xHCI controllers. On a machine old enough to have only those,
firmware PS/2 emulation is reliable anyway.

## The display

Orvix draws into a linear framebuffer the firmware sets up: a VESA mode
chosen by stage 2 under BIOS, a Graphics Output Protocol mode chosen by
the loader under UEFI. There is no driver for any actual graphics chip,
and there is not going to be one — modesetting on an Intel, AMD or
NVIDIA part means gigabytes of reverse-engineered register knowledge
per generation, which is not a thing one kernel can carry.

What that leaves is choosing the mode at boot. The UEFI loader prints
every mode the firmware offers:

```
Modes: 1920x1080 640x480 800x480 800x600 832x624 960x640 1024x600 1024x768 ...
Graphics: 1024x768 at 0x0000000080000000
```

`EFI/BOOT/display.cfg` on the EFI partition chooses the mode; the
first `WIDTHxHEIGHT` line in it wins, and comments are ignored. With
no setting, or one the firmware does not offer, it falls back to
1024x768 and then to the largest sensible mode it can find. To change
it:

```bash
sudo mount /dev/sdX1 /mnt
sudo nano /mnt/EFI/BOOT/display.cfg      # one line: 1920x1080
```

The desktop is fully responsive, so it lays out correctly at any size;
the cost of a larger one is paid in compositing time, since every frame
is blended by the CPU.

`display` in the shell reports the mode, the pixel layout, where the
framebuffer came from and which font is in use.

### Making it fast enough

A 2560x1440 desktop is 3.7 million pixels: 14.4 MB per frame, every one
of them blended by the CPU. Three things made that workable.

**The string primitives were moving bytes.** `memcpy` was a
byte-at-a-time loop, and it is what copies the back buffer to the
display. Four times the instructions is the smaller half of the
problem: a partial write to a cache line the CPU does not own makes it
read that line back first, and on a framebuffer that read crosses the
bus. `rep movsl` instead.

**The framebuffer was mapped write-back.** The memory type decides what
a long run of sequential stores into a display aperture costs, and
write-combining is the type meant for it: stores accumulate in a buffer
and leave as full bursts, nothing is ever read back. There is no
write-combining entry in the default PAT, so Orvix puts one in slot 4
and tags the framebuffer's pages to select it. An MTRR of UC over the
region does not defeat this — UC with a WC page type is the one
combination the architecture resolves in favour of WC, which is why it
works without touching MTRRs at all.

**Almost nothing needs a full repaint.** A keystroke changes one
window. The clock changes one corner of the rail. A game's tick changes
its own board. Dragging a window changes where it was and where it now
is. So callers say what changed, and the compositor confines itself to
that rectangle:

```c
fb_bounds_set(damage.x, damage.y, damage.w, damage.h);
compose();                 /* unchanged: every primitive clips */
fb_flush_rect(damage.x, damage.y, damage.w, damage.h);
```

The trick is that `bounds` is an outer clip which `fb_clip_reset()`
resets *to*, so the existing drawing code confines itself with no
changes. `gui_invalidate()` still means "I do not know what changed"
and still costs a full frame, which is the honest answer for anything
structural — and anything that merely sets the old `dirty` flag keeps
its full repaint, so nothing had to be audited to stay correct.

What that adds up to, measured on a 1440p desktop after idling,
typing and dragging:

```
orvix> bench
  surface    2560x1440, 14400 KiB per frame
  memory     write-combining
  blit       17.00 ms per frame   (827 MiB/s)
  clear       9.50 ms per frame

  since boot 1499 regions pushed, 337 MiB total
  average    58987 pixels, 1% of the screen
```

One percent of the screen per repaint rather than all of it. The blit
and clear figures are from QEMU, where the "framebuffer" is ordinary
host memory — on real hardware, across a bus, the write-combining
mapping is worth far more than the three milliseconds it shows here.

## The shell

The same shell runs in the Terminal window and on the text console.

![help output](docs/shell.png)

Line editing is real: ← → Home End to move, Delete and Backspace to edit,
↑ ↓ for history, Tab to complete command names, Ctrl-U to kill the line,
Ctrl-L to clear, Ctrl-C to abandon, Ctrl-Alt-Del to reboot.

```
about     what Orvix is and what is inside it      hexdump   dump memory at an address
append    append a line to a file                  history   show the command history
banner    redraw the Orvix banner                  ls        list the files on the volume
beep      sound the speaker: beep [hz] [ms]        mem       physical and heap memory usage
cat       print a file                             meminfo   raw BIOS E820 memory map
clear     clear the screen                         pkg       package manager
color     set foreground/background colour         reboot    restart the machine
cpu       CPU vendor, model and feature flags      rm        delete a file
crash     fault on purpose: crash [page|opcode]    sector    hex dump one disk sector
date      read the hardware clock                  set       configure look and behaviour
df        how full the on-disk volume is           sleep     pause for N milliseconds
disk      the ATA disk the volume lives on         sync      write the volume out now
echo      print the arguments                      uname     one-line system identification
format    erase the volume (asks first)            uptime    time since boot
halt      stop the CPU                             ver       version and build information
help      list these commands                      write     write a line to a file
```

`crash page` writes to an unmapped address so you can watch the page-fault
handler do its job. A fault takes the screen back from the desktop and draws
itself straight on the framebuffer, because a panic cannot rely on an event
loop that may be the thing that died:

![kernel panic](docs/panic.png)

![The Orvix desktop](docs/desktop.png)

## Boot sequence

```
BIOS
 └─ loads LBA 0 to 0x7C00, jumps there with DL = boot drive
    │
    ├─ stage 1  (boot/stage1.S, 512 bytes)
    │    probes INT 13h extensions, reads stage 2 to 0x8000, jumps
    │
    ├─ stage 2  (boot/stage2.S)
    │    collects the E820 memory map        -> 0x1000
    │    publishes a boot-info block         -> 0x0500
    │    reads the kernel in 16 KiB chunks   -> 0x10000
    │    copies the VGA ROM 8x16 font        -> 0x2000
    │    opens the A20 gate (BIOS, then 8042, then port 0x92)
    │    selects a VESA linear-framebuffer mode
    │    installs a flat GDT, sets CR0.PE
    │    relocates the kernel to 1 MiB and jumps
    │
    └─ kernel   (kernel/, loaded at 0x100000)
         zeroes .bss, builds a stack, runs kmain()
```

### Disk layout

| LBA | Contents |
|---|---|
| 0 | Stage 1 boot sector, `0x55AA` signature, MBR partition table at 446 |
| 1–31 | Stage 2 loader (reserved region; the build fails if it overflows) |
| 32–4095 | Kernel, flat binary, loaded to 1 MiB |
| 4096+ | The Orvix Volume: superblock, allocation table, directory, data |

The hard-disk image carries a one-entry MBR partition table marked active.
Orvix does not need it — the bootloader reads absolute LBAs and the volume
is found at a fixed offset — but some BIOSes refuse to boot a USB stick
without one.

`VOL_LBA` in the Makefile and `OV_BASE` in `kernel/vol.c` have to agree;
the image rule fails the build if the kernel ever grows far enough to reach
the volume.

## Build targets

```bash
make                      # build/orvix.img (16 MiB), orvix.flp (1.44 MB), orvix.iso
                          #   keeps whatever the volume already holds
make run                  # boot the hard-disk image, console mirrored to stdio
make run-tty              # boot with the console on your terminal only
make run-floppy           # boot the floppy image
make run-iso              # boot the El Torito CD image
make debug                # boot stopped, waiting for gdb on :1234
make size                 # section sizes and the largest symbols
make FORCE_CHS=1          # build a bootloader that ignores LBA, to test CHS
make TEXTMODE=1           # skip VESA; boot the 80x25 text shell instead
make clean
```

For `make debug`:

```bash
gdb build/kernel.elf -ex 'target remote :1234' -ex 'break kmain'
```

## Running on real hardware

```bash
make usb DEV=/dev/sdX     # asks for confirmation, then dd's the image
```

**This erases the target device.** Check `lsblk` first and pass the whole
disk (`/dev/sdb`), not a partition (`/dev/sdb1`).

Orvix is a **BIOS/legacy** operating system. On a modern machine you must
enable CSM / Legacy Boot in firmware; it will not start from pure UEFI.
It also assumes a PS/2 keyboard controller, which most firmware still
emulates for USB keyboards and trackpads, but not all. If the mouse does not
move, the desktop still works from the keyboard, and `make TEXTMODE=1`
builds an image that skips graphics entirely.

## Source map

```
boot/stage1.S      512-byte boot sector: find and load stage 2
boot/stage2.S      E820, A20, kernel load, GDT, protected mode
boot/*.ld          flat-binary linker scripts with size assertions

kernel/entry.S     kernel entry, .bss zeroing, gdt_flush/idt_flush
kernel/isr.S       48 interrupt stubs funnelled into two trampolines
kernel/kmain.c     bring-up, Multiboot/Orvix boot-info handling
kernel/gdt.c       permanent GDT
kernel/idt.c       IDT, PIC remap, exception reporting
kernel/paging.c    identity map, CR0.PG
kernel/mem.c       E820 parsing, frame bitmap, heap allocator
kernel/vga.c       80x25 text console with a hardware cursor
kernel/fb.c        linear framebuffer: clipping, glyphs, blits, scanout
kernel/fbcon.c     text console drawn on the framebuffer
kernel/console.c   routes kprintf to whichever console is live
kernel/gui.c       window manager, menu bar, desktop, app registry
kernel/apps.c      terminal, about, files, viewer, calculator, alerts
kernel/apps2.c     puzzle, clock, notepad, paint, monitor, package manager
kernel/pkg.c       local package manager: catalogue, deps, install/remove
kernel/keyboard.c  PS/2 scancode set 1
kernel/mouse.c     PS/2 mouse on IRQ12, IntelliMouse wheel
kernel/timer.c     PIT at 100 Hz
kernel/rtc.c       CMOS clock
kernel/cpu.c       CPUID, reset, halt
kernel/serial.c    COM1 debug mirror
kernel/printf.c    vsnprintf, kprintf, panic
kernel/divmod64.c  64-bit division helpers, so no 32-bit libgcc is needed
kernel/ramfs.c     volatile in-memory filesystem
kernel/shell.c     line editor and builtins
tools/mkmbr.py     stamps the MBR partition table
```

## Deliberate limitations

Orvix is a teaching-scale kernel, and these are missing on purpose:

- **Ring 0 only.** The GDT defines user segments but there is no TSS, no
  syscall boundary and no process model. Everything runs in the kernel, the
  desktop included.
- **No scheduler.** One thread of control. The desktop is a single event
  loop, so a shell command that blocks also blocks the UI until it returns.
- **Windows zoom but do not resize** by dragging: there is a zoom box, no
  grow box.
- **Packages cannot add code.** There is no loader and no writable storage,
  so a package can ship files and switch on an application that is already
  compiled into the kernel. It cannot introduce a new binary.
- **No persistence.** `ramfs` lives in the heap and dies on reboot. There is
  no disk driver beyond the BIOS calls the bootloader makes.
- **No SMP, no ACPI, no network.** PCI is enumerated, but only to find
  the USB controller.
- **USB is keyboards and mice only**, over xHCI, using the HID boot
  protocol. No mass storage, no hubs, no pre-xHCI controllers.
- **No graphics driver.** The framebuffer comes from firmware and its
  size is fixed at boot.
- **Identity mapping only.** Paging is enabled for protection, not for
  virtual address spaces or demand paging.

## Requirements

`gcc` (with a working `-m32`), GNU `ld`, `make`, `python3`. `qemu-system-i386`
to run it, `xorriso` for the ISO target. No cross-compiler is needed: the
kernel is built freestanding and supplies its own division helpers, so a
32-bit libgcc does not have to be installed.
