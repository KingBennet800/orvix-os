# Orvix OS

A small, genuinely bootable 32-bit x86 operating system written from scratch,
with a graphical desktop of its own.

No Linux, no BSD, no GRUB, no libc, no graphics library. Every byte from the
512-byte boot sector up to the window manager is in this repository. It
starts on both BIOS and UEFI machines.

![The Orvix desktop](docs/desktop.jpg)

## Quick start

```bash
make          # build the disk, floppy and CD images
make run      # boot it in QEMU
```

There are 135 more applications in the App Store. Doom is one of them, or type `doom` in the Terminal.

`make run` opens a QEMU window and mirrors the console to your terminal over
COM1. The desktop opens a Terminal; type `help` in it for the commands, or
`keys` for the keyboard shortcuts.

Whatever you save inside Orvix stays in `build/orvix.img` and is still
there after the next `make`. See [Building without losing
anything](#building-without-losing-anything).

## What it actually does

| Area | Implementation |
|---|---|
| Boot | Two-stage BIOS bootloader, INT 13h LBA reads with a full CHS fallback; a separate UEFI loader |
| CPU mode | Real mode → 32-bit protected mode; the kernel in ring 0, store applications in ring 3 |
| Memory | BIOS E820 parsing, 4 KiB physical frame bitmap, `kmalloc`/`kfree` heap; code cannot be written to, and data cannot be run |
| Paging | Identity-mapped, PAE with NX where there is one, or 4 MiB PSE or 4 KiB pages; a space of its own for each store application |
| Interrupts | Own IDT, all 32 exceptions, 8259 PIC remapped to `0x20`–`0x2f` |
| Drivers | VGA text 80×25, PS/2 keyboard and mouse, ATA disk, USB sticks, PIT timer, CMOS RTC, 16550 UART |
| USB | PCI enumeration, xHCI, EHCI and UHCI host controllers, keyboards, mice, touch tablets, and the stick Orvix is on |
| Graphics | Linear framebuffer from VESA or UEFI GOP, up to 2560×1600, double-buffered |
| Input | PS/2 keyboard and mouse (IRQ12, IntelliMouse wheel), and USB |
| Desktop | Window manager with resizing and snapping, anti-aliased text, themes, display scaling to 200% |
| Network | Intel e1000 and NE2000 Ethernet, ARP, IPv4, DHCP, DNS, TCP, TLS 1.3, HTTP |
| Browser (beta) | Text, pictures, links, tables and forms, over HTTPS |
| Preview | PNG, JPEG, GIF, WebP, TIFF, BMP, ICO, QOI, PNM, SVG and PDF, each with a decoder written here |
| App Store | 135 applications from this repository, checked against a list inside Orvix, and sealed off from everything else |
| Storage | Its own filesystem on the disk or USB stick Orvix started from, with folders; files, settings and applications survive a reboot |
| Sound | Intel HD Audio, AC'97 and Sound Blaster 16, through a mixer of its own; the PC speaker without them |
| Userland | A shell with history, cursor editing and tab completion |

It also understands Multiboot 1, so GRUB can boot `build/kernel.elf` directly
if you would rather not use the included bootloader.

## The desktop

Every pixel, glyph and window is drawn by Orvix itself, on the CPU, into a
32-bit back buffer. Shapes and lines are anti-aliased, and text comes from
atlases of Cantarell and JetBrains Mono rendered at build time by
`tools/mkfont.py`.

**The dock** along the bottom has the applications you keep on it, and after
a line whatever else is open. One that is open has a dot under it, and the one
you are using a line.

**The time** is at the left of it, with the date where there is room. It opens
the Calendar.

**The network and the sound** are at the right, the battery on a laptop, and
caps lock, an update or a bell when there is a reason. They open the quick
settings: the desktops, the network, updates, dark, liquid glass and the volume.
Alt-Q does the same. The fan is the sign for a network, though Orvix only knows
networks by cable.

**Four desktops** are in a row at the top of the quick settings, as small
pictures of themselves. Click one to go there, or drag a window from one to
another.

**Notices** come up in the top corner: a timer, a download that has finished, an
update, a battery that is nearly empty, a stick that has been pulled out. A click
opens what it is about. They are kept in a list over the quick settings, and the
bell there is *Do not disturb*, which lets only alarms through.

**The battery** shows how full it is, and about how long that lasts. How to read
one is different in every laptop, and only a program in its firmware knows;
`kernel/aml.c` runs that program and `kernel/battery.c` decides what it may
touch. On tablets and a few laptops the battery is on a bus that Orvix does not
know, and then none is shown.

**The Start menu** opens with the Orvix mark at the left of the dock, the
Windows or Command key, or Alt-Space. The mark is three strokes, and the menu
is those three, unfolded:

- The orange one is where you type. It finds applications, files by name and
  by what is in them, and settings, works out sums, and hands the rest to the
  web. There is nothing to click first.
- The short one has every application, in three groups: what you work in, what
  you play with, and the machine itself.
- The last one has Edit dock, Tidy up, Updates, Lock, Restart and Shut down.

**Edit dock** puts a tick on each application the dock keeps. Click one to
change it, and Done. A click with the right button does the same without going
through that.

![The Start menu](docs/start.jpg)

**Windows** drag by the title bar and resize from any edge or corner. Drag
one against the top or a side of the screen and it snaps there. The three
controls minimise, maximise and close. The window in front has a little of its
application's color along the top.

| Keys | |
|---|---|
| Alt-Tab | the next window |
| Alt-1 … Alt-9 | the first nine on the dock |
| Alt-Space, or the Windows key | the Start menu |
| Alt-F | the same, to find something |
| Alt-Q | the quick settings |
| Alt-P, or PrtSc | a picture of the window in front, as a PNG in Files |
| Alt-M, Alt-H, Alt-W | maximise, hide, close |
| Ctrl-Alt-←, Ctrl-Alt-→, Ctrl-Alt-1 … 4 | another desktop; with Shift and an arrow the window comes along |
| Alt-L | lock |
| Alt-Enter | full screen, and back: one window and nothing else |
| Alt-←, Alt-→, Alt-↑, Alt-↓ | left half, right half, fill, put back |
| Ctrl-C, Ctrl-X, Ctrl-V | copy, cut and paste, between applications too |
| Ctrl-Z, Ctrl-Y | undo and redo, in Notepad and Paint |
| Ctrl-Alt-Del | restart |

`keys` in the Terminal prints the full list.

**Applications**

| Always present | |
|---|---|
| Terminal | The full shell, in a window. Several can run at once. |
| Files | Folders, drag and drop, undo and Trash: see [Files](#files) |
| Tasks | What there is to do, kept in `tasks.txt` |
| App Store | 135 more applications: see [The App Store](#the-app-store) |
| Browser | The web, or the parts of it that are mostly words. A beta |
| Preview | Pictures, drawings and PDFs: see [Preview](#preview) |
| Calculator | Decimals to twelve digits, mouse or keyboard |
| Disks | The volume, the drive under it, and what is stored |
| Disk Sectors | Any sector of the disk, in hex |
| Player | MP3 and WAV files, with a scrubber |
| Welcome | The first time only: the look, the theme and the accent. `welcome` brings it back |
| About | Live memory bars, CPU, display and pointer |
| Settings | Appearance, layout, behavior, updates, and how safe it is |

| Switched on and off in the App Store, under Built in | |
|---|---|
| Clock * | The time, an alarm, a timer and a stopwatch |
| Calendar * | A month at a time, with notes |
| Notepad * | Text editor with undo, find, and copy and paste |
| Sheet * | A small spreadsheet: sums, `SUM`, `AVG`, `MIN`, `MAX` and `COUNT` |
| Paint * | Brushes, colours, fill and undo; saves PNG pictures |
| Tones | A step sequencer |
| Monitor | Memory, heap and files in use, and the heap over two minutes |
| Puzzle, Snake | Two games |

Those with a * are there from the start.

![Preview, Sheet and Tasks](docs/apps.jpg)

![Files and the viewer](docs/files.jpg)

### Files

It begins with Documents, Pictures and Downloads, and folders go as deep as
you like. Drag things into a folder, onto one of the places at the side or
into another Files window; Ctrl or Shift clicks choose several, and Ctrl-Z
takes back the last move, rename or delete. A window that has a file open
follows it when the file is moved.

What you delete goes to Trash, which can put it back where it was. It is
only gone once you empty Trash.

Notepad, Paint, Sheet, Preview and the Browser all ask where to save with the
same window, and it can make a folder on the way.

### Sound

Orvix plays through Intel HD Audio, AC'97 or a Sound Blaster 16, whichever it
finds, and falls back to beeps from the PC speaker. Up to 24 notes sound at
once. *Volume* and *System sounds* are in Settings, System. Player opens
MP3, and WAV files of 8 to 32 bits.

### Preview

![A PDF in Preview](docs/preview.png)

One application for looking at things. Open it for small pictures of all it
can show from the volume, or open a file in Files, or choose *Open in
Preview* in the Browser.

| | |
|---|---|
| Pictures | PNG, JPEG, WebP, TIFF, BMP, ICO, QOI, PBM, PGM, PPM and PAM |
| Moving | GIF. An animated WebP shows its first frame |
| Drawings | SVG, with style sheets, gradients, patterns, clips, masks and text |
| Documents | PDF, with the fonts inside it, shadings, transparency and forms that were filled in |

`+` and `-` zoom, `f` fits it to the window, `1` is its own size, `r` turns
it, and the arrows go to the next one. In a PDF a number and Enter goes to
that page. The pencil opens a picture in Paint and a drawing in Notepad.

It does not open HEIC, AVIF, video or Word files, or a PDF that needs a
password. Inside a PDF, pictures packed as JPEG 2000 or JBIG2 are left out,
and it says so. In an SVG, filters are ignored. PDFs that rely on fonts they
do not bring get Liberation Sans, Serif and Mono, cut from the originals by
`tools/mkglyphs.py`. Those are under the SIL Open Font License, version 1.1.

Large files are drawn a few milliseconds at a time, so the desktop stays
usable and the picture fills in as it goes.

### Settings

Four themes (Paper, Ink, Slate and Mono), six accents, and the shape of
everything else. A change takes effect on the next frame and is saved as it
is made. `set` does the same from the shell.

![Settings](docs/settings.png)

![Ink, Slate, Mono and Paper](docs/themes.jpg)

![The wallpapers](docs/wallpapers.jpg)

There are seven wallpapers: Folds, Peaks, Contours, Aurora, Orbit, Bloom and
Strokes. None of them is a picture file. `kernel/wallart.c` works them out, at
the display's own size, as one byte of brightness a pixel. Color comes from a
256-entry table on the way to the screen, so each follows the theme and the
accent for the cost of a new table. The small ones to choose from in Settings
are made by the same code. Set it to Plain for a gradient, which also saves
that memory if it is set when Orvix starts.

In every theme, text on a window or a filled button has a contrast ratio of
at least 4.5:1, the WCAG AA line. An accent is several colours for that
reason: the one you picked, a darker one that white text is legible on, and
one that can be read as text on the window.

### Icons

The applications' icons are SVG files, in `design/icons`. The kernel draws
them with the same code that shows an SVG in Preview, at the size the display
wants, so they are as sharp at 200% as at 100%. The Calendar's has today's
date on it. After changing one, `python3 tools/mkicons.py` packs them into
the kernel.

### The look

![The desktop with several windows open](docs/new-look.jpg)

The dock is frosted, the wallpaper is lit in the accent color, a window is one
sheet with no header across it, and all the greys take a little of the
accent. This was in beta until 2.0. **Settings → Appearance → Dock and
color**, or `set look.new off`, brings back what was there before: a dark
rail down the side, and flat panels. Themes, accents and scale work with
both.

### Liquid glass

![Liquid glass](docs/glass.jpg)

**Settings → Appearance → Liquid glass**, or `set look.glass on`. The dock and
the buttons become clear glass: what is behind them comes through as it is in
the middle, is bent at the rim, and splits into colors where it bends the
most. The time and the marks on the dock and beside it turn white or black, whichever can
be read on what is under them.

It is [liquid-glass-webgpu](https://github.com/arya3d/liquid-glass-webgpu) by
arya3d (MIT licence), a shader for a graphics card. Orvix has no graphics
card to give it to, so `kernel/glass.c` does the same sums on the processor,
in whole numbers. All of it depends on how far a point is from the edge, so
that is worked out once for each size, and a dock takes the 2 ms it takes to
frost one. With light effects (Settings → System) there is no glass, and it
may not work in the demo on the web page.

### Display scale

**Settings → Appearance → Display scale**, or `set look.scale 150%`. Auto
uses 150% on screens 1440 lines tall and up, and 100% below that. A scale
that would leave less room than about 1024×720 steps down to one that fits.

Applications know nothing about it. They lay out and draw in *layout
pixels*, and `kernel/fb.c` converts to the display's own before anything is
rasterised, not after, so curves and text are drawn at full sharpness
instead of being enlarged. There is a separate font atlas for each scale.

## The App Store

![The App Store](docs/store.png)

Every application in it is in this repository, under `apps/`. Orvix fetches
them from GitHub when you press Get, and puts them in the Start menu. There are
135, on ten shelves:

| Shelf | |
|---|---|
| Arcade | Blocks, Bounce, Bricks, Bubbles, Cannons, Cave, Chase, Dash, Doom, Echo, Flap, Halls, Hop, Invaders, Lander, Mini Golf, Moles, Paddle, Pool, Reflex, Road, Rocks, Shield, Stack, Trails |
| Puzzles | Clusters, Codebreaker, Crates, Five Letters, Flood, Gems, Hangman, Knight, Lights Out, Maze, Merge, Mines, Muddle, Nonogram, Parking, Pipes, Queens, Sudoku, Towers, Word Search |
| Cards and board | Boxes, Checkers, Chess, Draw Poker, Five, Five Dice, Fleet, Four, Freecell, Higher, Mancala, Matches, Noughts, Pairs, Pegs, Pyramid, Reversi, Solitaire, Twenty-One |
| Toys | Ant, Fireworks, Flock, Fractals, Islands, Kaleidoscope, Life, Oracle, Orbits, Pendulum, Plants, Ripples, Rules, Sandbox, Spiro, Starfield, Wheel |
| Create | Pixels, Solids, Turtle |
| Music | Chords, Drums, Intervals, Loops, Metronome, Piano, Rain, Theremin |
| Design | Colors, Easing, Eyeball, Gradients, Grids, Harmony, Hexes, Hue Row, Lorem, Shadows, Type Scale |
| Work | Bases, Board, Dates, Ledger, Loan, Passwords, Patterns, QR, Split, Units |
| Learn | Capitals, Cipher, Elements, Factors, Flashcards, Morse, Plot, Sums, Tape, Typist |
| Every day | Breathe, Countdown, Diary, Focus, Habits, Kitchen, Mood, Moon, Rounds, Score, Water, World Clock |

![Their icons](docs/icons.png)

Type in its window to search. The Start menu finds them too: one that you do not
have yet is at the end of what it finds, and Enter gets it. With many of them
installed the menu grows, and then scrolls.

**Nobody else can add one.** Orvix carries a list of the applications there
are, with the SHA-256 of each (`kernel/storelist.c`). A file that is not on
the list, or is not exactly what the list says, is not installed, wherever it
came from. It is checked again every time it is opened, so changing it on the
disk does not work either. There is no way to install one from a file or a web
page. So the only way in is to put it in `apps/` and release a new Orvix.

**And each is sealed off.** An application runs in ring 3, in memory of its
own. It can draw in its window, be told about the keyboard and the mouse while
that is in front, play sound, and keep up to 64 files and 2 MB in `Apps/<its name>/`. It
cannot see your other files or any other application, and it cannot use the
network. If it crashes, or tries something it may not, it is closed and
nothing else notices. If it hangs, the desktop goes on without it.

What comes with Orvix is under **Built in**: those are part of the kernel, and
only switched on and off. The shell can do all of it too:

```
pkg list              everything there is, installed ones marked
pkg info <name>       version, size, and what it is
pkg search <text>     match names and summaries, case-insensitively
pkg install <name>    get it, or switch it on
pkg remove <name>     and take it away
```

The Orvix on the web page gets them from GitHub too. There is a copy of each on
the web server, for when that does not answer.

**Doom** is one of them: the first episode, with its sound and its music. The
engine is the source that id Software gave away, by way of
[doomgeneric](https://github.com/ozkl/doomgeneric), under the GPL 2, and so is
everything in `apps/doom` that was written to make it run here; when it is
linked into that, the same goes for what is in `sdk/`. `apps/doom/engine/CHANGES`
says what was changed. The episode is the shareware one, whole and as it was;
its terms are in `apps/doom/SHAREWARE.txt`, and it may not be sold. In Doom, F
shoots as well as Ctrl, and Alt-Enter is full screen.

### Making an application for it

An application is a folder in `apps/`: some C, an `icon.svg` and a
`package.txt`, which says what it is called and on which `shelf` it goes.
`sdk/orvix.h` is all that it can use, and `apps/units` is a small one to look at.

Most of them use `sdk/kit.h` too, which has the buttons, lists, fields, shapes
and saving that they all need. In that a button is a number, which is also the
key that does the same, and drawing it is what makes it work, so that a whole
application can be a hundred lines. `apps/water` is a good first one to read. For a game there is `press()`, which hears of every key
going down and up, `ox->screen()`, for a picture in 256 colors as large as the
window, and `ox->sound()`.

```bash
make store                               # build what is new
python3 tools/mkpkg.py --check           # is it all as it should be?
python3 tools/mkpkg.py apps/units -o x.opk     # one, to look at
```

That writes `apps/built/<name>-<version>.opk` and the list. What is in
`apps/built` and has been released is never built again, since those who have
an older Orvix still want exactly that file: a change needs a new version.
When a release passes its tests, the workflow in `.github` puts the files on
the branch `updates`, where Orvix looks for them.

## Security

![Settings, Security](docs/security.png)

Settings → Security says how things are on the machine in front of you.

- **There is nothing to connect to.** Orvix listens on no port and offers no
  service. It does not answer a ping or refuse a connection; it says nothing,
  and `net` counts how often that happened. Only answers to what it asked
  itself are taken, and they have to come from who was asked.
- **A web page cannot reach your home network.** What comes from the internet
  may not load, send or redirect to anything with a private address: your
  router, a printer, the computer beside it. That is decided by the address a
  name turns out to have, not by the name. Following a link there shows a
  warning first. Pages run no scripts, since Orvix has none.
- **Applications cannot either**; see above.
- **A mistake in the kernel is harder to use.** Its code cannot be changed and
  its data cannot be run, on any processor that can tell the difference; the
  stack ends in a page that is not there, and a function that has written past
  its own notices before it returns.
- **It can be locked.** Set a password in Settings → Security, and Orvix asks
  for it when it starts, when you press Alt-L, and after a while with nobody
  there if you like. Only a slow hash of it is kept (PBKDF2 with SHA-256), and
  after five wrong ones it makes you wait. Nobody can tell you a password you
  have forgotten.
- **Updates and applications** come over HTTPS with the certificate checked,
  and applications have to match the list as well.

And what it does not do:

- The Browser, Preview and the network code are part of the kernel. They are
  tested with thousands of damaged pages, pictures and packets on each run,
  but if there is a mistake left in one, a page that knows about it has the
  machine. Nobody outside this project has looked at any of it, so keep
  passwords that matter out of it.
- Whoever can push to this repository decides what an Orvix updates itself to.
  Turn on two-factor authentication for the GitHub account.
- Files are not encrypted on the disk or the stick. The password keeps people
  from using a running Orvix, and from starting it, but somebody who puts the
  stick into another computer can read what is on it.

### Mouse

The mouse hangs off the 8042's auxiliary port on IRQ12. Orvix performs the
IntelliMouse sample-rate knock (200, 100, 80) at startup; if the device
answers with ID 3 it switches to four-byte packets and the scroll wheel
works. Byte 0 of every packet has bit 3 set, which is how the driver
resynchronises if a byte is ever dropped.

## The network and the browser

Plug in an Ethernet cable and Orvix asks the router for an address by itself.
It drives Intel cards of the e1000 family, which is also what QEMU,
VirtualBox and VMware can offer, and the NE2000 kind on the PCI bus, such as
Realtek's 8029. There is no Wi-Fi.

```
net                   the card, the address, and what has gone over it
net renew             ask for an address again
ping <host>           is it there
fetch <url> [file]    get a page, or save it
```

![The Browser](docs/browser.jpg)

The Browser shows text, pictures, links, lists, tables and forms. It does not
do CSS, JavaScript or video, nor sound, so sites that are built by a script come
out empty. Text is ASCII: accents are dropped and other alphabets show as
`?`.

Pictures can be PNG, JPEG, WebP, SVG, GIF and the rest of what
[Preview](#preview) opens, and one that moves shows its first frame only.
They are fetched as you get near
them, shrunk to the size they are shown at while they are being unpacked, and
let go again when memory runs short, so a twelve megapixel photograph needs
less than a megabyte to work in. PDFs open in Preview.

HTTPS is TLS 1.3 only, with the certificate chain, the name and the dates
checked against 54 built-in root certificates. A site that fails is refused.
Whether a certificate has been revoked is not checked, and a site that only
has TLS 1.2 will not open. The cryptography was written for this project and
nobody has audited it, so do not type a password you care about into it.

## Updates

Twenty seconds after it starts, and every six hours, Orvix looks for a newer
version of itself. If there is one it is fetched, checked, and written to the
part of the disk that is not in use, and it starts the next time the machine
does. An arrow at the right of the dock says so. Your files are elsewhere on
the disk and are not touched. Settings, System, Updates turns this off or makes
it ask first.

```
update                fetch and install the latest now
update status         what is going on, and where updates come from
update back           start the version before this one again
update from <url>     get them from somewhere else, or "default"
```

There is room on the disk for two systems, so the one that works stays whole
while the other is written. Which one starts is a field in the boot sector,
and a disk writes one sector entirely or not at all.

A new version is on trial at first. Its loader puts the old boot sector back
before it does anything else, and only when the new system has run for ten
seconds does it make itself the one that starts. If it hangs or crashes
before that, switch the machine off and on, and the old one is back.

An update is a pair of files at an https address: `latest.txt` with the
version, the size and the SHA-256, and the system itself. By default that is
the branch `updates` of this repository. The workflow in `.github` publishes
there when `ORVIX_VERSION` on `master` has changed and every test has passed.
Two things follow. The branch has to be public to be of any use. And whoever
can push to it decides what runs on every machine that updates itself:
updates are protected by HTTPS, and are not signed separately.

It works from an ATA disk and from a USB stick, by way of the BIOS and of UEFI,
and in UTM. A CD cannot be written to. A stick that was written before 2.6 and is
started by UEFI has to be written once more.

## The web page

`site/` is a page about Orvix with Orvix running in it, in
[v86](https://github.com/copy/v86). `make site` puts everything it needs in
`build/site`, which can be uploaded to any web server as it is. For the internet
in the demo that server needs PHP; without it, all but the Browser works.

The Orvix in the page is built with `make LIMITED=1`. Some applications have a
padlock there and ask to be installed instead: the list is at the top of
`kernel/limited.c`. At the bottom of Settings is an Admin button, and the right
password opens everything until the next restart. This is an invitation, not a
lock: the password is in the source, and so is everything behind it.

The demo has a little internet. v86 gives Orvix a network card, and
`site/machine.js` takes what it asks for from there. The App Store gets its
applications from GitHub, as a web page may, and checks them as always. Other
sites do not let a web page read them, so `site/relay.php` fetches those, and only
the ones in the list at its top: Wikipedia, bennettholland.com and example.com. To
open another in the demo, add its name there. The relay only reads. It passes on
no cookies and no forms, and each visitor and each day have a limit. It
counts visitors by a number that means nothing the next day, and writes down no
addresses. It is the relay that makes the secure connection and not Orvix, so
the demo's Browser says "Via this page" where the padlock would be, and that it is
limited.

## Storage

Files, settings and the installed package set are kept on the disk or USB
stick the machine booted from, and come back on their own at the next boot. Nothing
needs telling to write to the disk: applications write to files, and the
volume decides when those files reach it.

![Disks](docs/disks.png)

### The drivers

`kernel/disk.c` knows which disk it is, and passes everything on to one of two
drivers.

`kernel/ata.c` is an ATA driver in the dullest style available: 28-bit
LBA, polled PIO, one command per run of sectors, no DMA and no interrupts.
It probes primary master, primary slave, then the secondary channel, and
rejects anything that answers with the ATAPI signature, because a CD-ROM
cannot be written to. Every write is followed by an explicit `FLUSH CACHE`
-- without it a drive may acknowledge a write it has not committed.

### The volume

On top of that sits a small FAT-style filesystem, 34 MiB into the disk, past
the kernel and the EFI partition. It holds up to 2048 files and folders.

| Offset from LBA 69632 | Contents |
|---|---|
| sector 0 | Superblock: magic, block size, block count, label, which table is current |
| sectors 1–16 | Allocation table A, one 16-bit entry per block |
| sectors 32+ | Data, in 4 KiB blocks |
| after the data | Allocation table B |

An allocation table is also the free map: `0` is a free block, `0xffff`
ends a file, anything else is the next block of it. One structure rather
than a bitmap plus an extent list means there is a single thing to keep
consistent, which matters more here than packing density.

The directory is a chain of blocks like any file, with 256 bytes an entry,
and the superblock says where it begins. Names in it are whole paths, up to
111 letters of them, so a folder is an entry with nothing in it.

You can see it for yourself: **Disk Sectors** reads any LBA on the drive
and names the region it falls in. LBA 69632 is the superblock, with `ORVX`
in the first four bytes and the volume label in plain text.

![Disk Sectors on the superblock](docs/sectors.png)

### Losing power half way

A save never touches anything the last save wrote. A file that has not
changed stays where it is. One that has goes into blocks the current table
marks free, and so does the new directory; the new table goes into whichever
of A and B is not in use; and then one write, the superblock, says which
copy is current. A disk either completes a one-sector write or does not, so
at every moment there is one whole save on the disk, the old one or the new
one.

`tools/volume-test.py` checks that rather than trusting it. It compiles
`vol.c` for the host, runs it against a disk made of memory, and cuts the
power after every single sector of every save.

The volume used to overwrite its data in place, and called that safe
because the table went down last. It was not: the old table then described
blocks holding somebody else's bytes. Volumes from then still mount, and
move to the new layout the first time they are saved. So do those from
before there were folders, though not while an update is on trial: the older
Orvix it may have to go back to could not read them.

### When it writes

Changing a file marks the volume dirty and stamps the time. The desktop
and the shell both call `vol_tick()` from their idle paths, which writes
what changed once about a second has passed with no further changes --
so typing into Notepad is a memory copy per keystroke, not a disk write
per keystroke, and the file is on the disk a moment after you stop.

`halt`, `reboot`, Restart, Shut down and Ctrl-Alt-Del all save first. If a
Notepad window has changes that were never saved, it asks about them and
the machine stays up. `reboot now` and `halt now` skip the question.
`sync` writes immediately.

```
df        how full the volume is, how many syncs, when it last wrote
disk      the drive: model, capacity, sectors read and written, errors
sync      write it out now
sector N  hex dump one sector
format    lay the volume down afresh ('format confirm' does it)
```

`kernel/usbdisk.c` is the one for USB sticks, over any of the three USB drivers.
Sticks are all alike: they take SCSI commands in small envelopes, and say
afterwards how it went. Orvix reads and writes with those, and asks for a flush
wherever the order matters.

### A stick can be pulled out

Everything is in memory as well, so nothing stops when it is. Disks says that the
stick is not in, and once it is back, everything is saved that has changed since.

Unless the stick is not what it was. If another machine has saved something on it
in the meantime, Orvix does not write over that. It stops saving until the next
start and says so.

### It will not write to a disk that is not its own

The drivers find whatever is in the machine, and that is also the disk bolted
inside it, and any other stick. Laying a filesystem into the middle of one of
those would land on somebody's data.

So the boot sector carries a signature, pinned by the linker at offset
430 in the dead space before the partition table, and nothing is mounted
or formatted unless sector 0 carries it. If there are two such disks, what the
firmware said about the one Orvix started from decides. A disk without it is left
alone:

```
[orvix] ATA disk: QEMU HARDDISK, 64 MiB
[orvix] no Orvix volume (not an Orvix disk): files are kept in RAM
```

### orvix.iso on a stick

A CD starts from what its boot catalog names, and a stick from its first sector,
which an ISO leaves free. `tools/mkstick.py` puts the boot sector of an Orvix disk
there. It starts the system inside the floppy image that is in the ISO for the
CD's sake, and its partition table has the volume, behind the ISO. So the same
file is a CD and a disk, and on a stick it keeps files and updates itself. Writing
a newer one to the stick leaves the files there.

A disk that is ours but has no volume yet is formatted on first boot.
With no disk at all everything still works — files live in RAM and the
boot log and `df` both say so.

### What persists

| | |
|---|---|
| Files | Everything in `ls`, including what applications keep in `Apps` |
| Settings | `settings.conf`, written whenever a value changes, read at boot. What the dock keeps is in there too |
| Applications | `pkg.state` and `.apps`, so the Start menu comes up with the same ones |
| Calendar notes | `calendar.txt`, one `YYYY-MM-DD note` line per day |
| Spreadsheets | Any `.sheet` file, one `A1=content` line per cell |
| Snake high score | `snake.score` |
| Tones patterns | `tones.seq` |
| Tasks | `tasks.txt`, one `[ ] something` line each, `[x]` when done |
| Alarm | `clock.state` |

Apart from pictures and sounds, all of them are plain text you can `cat`,
and the formats are the obvious ones, so the calendar file is readable without the calendar.

### Building without losing anything

The volume lives inside `build/orvix.img`, which is also what `make`
builds. So the build lifts it out of the old image and puts it back into
the new one.

| | |
|---|---|
| `make` | keeps your files |
| `make clean` | deletes the build, keeps the image if it has files in it |
| `make fresh` | starts again with an empty volume |
| `make distclean` | deletes everything |

It also means the image carries your files with it. Run `make fresh` before
giving `orvix.img` to somebody else, or give them `orvix.iso`, which never
has a volume in it.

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

`kernel/ehci.c` drives USB 2.0 controllers, for machines from before about
2012 and for the many Intel chipsets that put a hub behind one.

`kernel/uhci.c` drives USB 1 controllers: PCs from before about 2008, the
companions that Intel's USB 2 controllers hand slow devices to, and UTM. It
starts last, after the USB 2 driver has let go of what is too slow for it.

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
  00:04.0  USB xHCI controller      Red Hat 000d

  controller  1b36:000d, 8 ports, 8 slots, 32-byte contexts

  devices
    high-speed keyboard on port 5, 0627:0001     78 reports
    high-speed mouse on port 6, 0627:0001        12 reports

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

Only keyboards, things that point, and sticks. Keyboards have to speak the HID boot
protocol. A tablet or a touch screen has none, so its report descriptor is
read, but only to find the position, the buttons and the wheel. Of sticks, only
the one Orvix is on: others are recognised and left alone. Not hubs on xHCI: a
device behind an external hub is only found on the older controllers. And not OHCI,
the USB 1 controller of machines without an Intel or VIA chipset; firmware
PS/2 emulation is reliable on those anyway.

## The display

Orvix draws into a linear framebuffer the firmware sets up: a VESA mode
chosen by stage 2 under BIOS, a Graphics Output Protocol mode chosen by
the loader under UEFI. There is no driver for any actual graphics chip,
and there is not going to be one — modesetting on an Intel, AMD or
NVIDIA part means gigabytes of reverse-engineered register knowledge
per generation, which is not a thing one kernel can carry.

What that leaves is choosing the mode at boot. Both loaders take the
largest one with a sensible shape, up to 2560×1600, that memory can back:
the desktop is composited into a buffer of four bytes a pixel, and a sixth
of RAM is as much as that may use. 32-bit modes are preferred, and a 24-bit
one is used if there is nothing else.

Under UEFI you can choose for yourself. The first `WIDTHxHEIGHT` line in
`EFI/BOOT/display.cfg` on the EFI partition wins, and one the firmware does
not offer is reported and ignored:

```bash
sudo mount /dev/sdX1 /mnt
sudo nano /mnt/EFI/BOOT/display.cfg      # one line: 1920x1080
```

The desktop is laid out afresh for any size; the cost of a larger one is
paid in compositing time, since every frame is blended by the CPU.

`fb` in the shell reports the mode, the pixel layout, where the
framebuffer came from and which font is in use.

### Making it fast enough

A 2560x1440 desktop is 3.7 million pixels: 14.4 MB per frame, every one
of them composited by the CPU. Four things made that workable.

**The string primitives were moving bytes.** `memcpy` was a
byte-at-a-time loop, and it is what copies the back buffer to the
display. Now they move four bytes at a time, eight times over. Filling and
blending go by whole pixels in the same way, and a 24-bit display gets four
pixels in three writes instead of twelve.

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
compose(damage[i]);        /* every primitive clips to it */
fb_flush_rect(damage[i].x, damage[i].y, damage[i].w, damage[i].h);
```

The trick is that `bounds` is an outer clip which `fb_clip_reset()`
resets *to*, so the existing drawing code confines itself with no
changes. There can be up to six such rectangles at a time, since the clock
and a line of text are at opposite ends of the screen. Within one, nothing
is painted that a window covers. `gui_invalidate()` still means "I do not know what changed"
and still costs a full frame, which is the honest answer for anything
structural — and anything that merely sets the old `dirty` flag keeps
its full repaint, so nothing had to be audited to stay correct.

**Shapes only do arithmetic at their edges.** A rounded window is a plain
rectangle except for four small corners, so only those are worked out a
pixel at a time. A shadow is painted only where the window will not cover
it.

**A slow machine is spared the trimmings.** UTM SE has no processor to run
on: it reads each instruction and does what it says. Orvix measures how fast
it is going when it starts, and if that is slow it moves windows without
their shadow and leaves out the logo's animation. `cpu` shows the figure, and
Settings, System, Effects overrules it. In an emulator of that kind, a
letter typed in the Terminal costs a tenth of what it did before all this,
and starting takes 3 seconds instead of 8.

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
about     what Orvix is and what is inside it
append    append a line to a file
battery   how full a laptop's battery is
banner    redraw the Orvix banner
beep      play a tone: beep [hz] [ms]
bench     time the blit and the screen clear
calc      work out a sum: calc 19.99 * 3
cat       print a file
cd        go to a folder; on its own, home
clear     clear the screen
color     set foreground/background colour
cp        copy a file or folder
cpu       CPU vendor, model and feature flags
crash     fault on purpose: crash [page|opcode]
date      read the hardware clock
df        how full the on-disk volume is
disk      the disk or stick the volume lives on
doom      play Doom, and get it from the App Store first if need be
echo      print the arguments
edit      open a file in Notepad, or a new one
fb        the framebuffer and where it came from
fetch     get something from the web
find      lines with a word in them
format    lay the volume down afresh
halt      save, then stop the machine
help      list these commands
hexdump   dump memory at an address
history   show the command history
keys      keyboard shortcuts and editing keys
ls        list what is in this folder, or that one
lock      lock the screen
lspci     list the devices on the PCI bus
mem       physical and heap memory usage
meminfo   raw BIOS E820 memory map
mkdir     make a folder
mv        rename or move a file or folder
net       the network card and address
notices   what has happened while it was on
open      open a file or folder in a window
ping      see whether another machine answers
pkg       applications: list/install/remove
pwd       which folder this is
redraw    force a full repaint of the screen
reboot    save, then restart the machine
rm        put a file or folder in Trash
sector    hex dump one disk sector
set       configure look and behaviour
sleep     pause for N milliseconds
sync      write the volume out now
timer     ring in some minutes: timer 5
trash     what is in Trash; trash empty, trash restore
uname     one-line system identification
update    get the latest version: update [status|back]
usb       USB controller and attached devices
uptime    time since boot
ver       version and build information
welcome   choose the look of it all again
write     write a line to a file (overwrites)
```

`crash page` writes to an unmapped address so you can watch the page-fault
handler do its job. A fault takes the screen back from the desktop and draws
itself straight on the framebuffer, because a panic cannot rely on an event
loop that may be the thing that died:

![kernel panic](docs/panic.png)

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
    │    opens the A20 gate (BIOS, then 8042, then port 0x92)
    │    enters unreal mode, to write above 1 MiB
    │    reads the kernel in 16 KiB chunks   -> 0x100000
    │    copies the VGA ROM 8x16 font        -> 0x2000
    │    selects a VESA linear-framebuffer mode
    │    installs a flat GDT, sets CR0.PE and jumps
    │
    ├─ unzip    (boot/unzip.S, in front of the packed kernel)
    │    moves itself out of the way, unpacks    -> 0x100000
    │
    └─ kernel   (kernel/)
         zeroes .bss, builds a stack, runs kmain()

UEFI
 └─ loads EFI/BOOT/BOOTX64.EFI from the EFI partition
      (boot/uefi.c, 64-bit)
      reads kernel.bin from the same partition -> 0x100000
      converts the memory map, picks a GOP mode
      leaves long mode for 32-bit protected mode and jumps to the
      same kernel, with the same boot-info block
```

### Disk layout

| LBA | Contents |
|---|---|
| 0 | Stage 1 boot sector, `0x55AA` signature, MBR partition table at 446, and at 404 which slot to start |
| 1–31 | Stage 2 loader (reserved region; the build fails if it overflows) |
| 32–2047 | Kernel, packed, loaded to 1 MiB (the build fails if it overflows) |
| 2048–67583 | EFI System Partition, 32 MiB, FAT16 |
| 67584 | The boot sector to go back to |
| 67585–69631 | The second slot: a stage 2 and a kernel, laid out like 1–2047 |
| 69632–104447 | The Orvix Volume |
| 104448+ | Nothing. Before 2.4, Doom's game data |

`VOL_LBA` in the Makefile and `OV_BASE` in `kernel/vol.c` have to agree.

## Build targets

```bash
make                      # build/orvix.img (64 MiB), orvix.flp (1.44 MB), orvix.iso
make fresh                # the same, with an empty volume
make test                 # everything under Tests
make utm                  # build/Orvix-for-UTM.zip, for UTM on a Mac, iPad or iPhone
make site                 # build/site, the web page with Orvix running in it
make update               # build/update: what a running Orvix updates itself from
make store                # build what is new in apps/
make run                  # boot the hard-disk image, console mirrored to stdio
make run-tty              # boot with the console on your terminal only
make run-floppy           # boot the floppy image
make run-iso              # boot the CD image
make debug                # boot stopped, waiting for gdb on :1234
make size                 # section sizes and the largest symbols
make FORCE_CHS=1          # build a bootloader that ignores LBA, to test CHS
make TEXTMODE=1           # skip VESA; boot the 80x25 text shell instead
make clean                # delete the build, keep saved files
make distclean            # delete everything
```

For `make debug`:

```bash
gdb build/kernel.elf -ex 'target remote :1234' -ex 'break kmain'
```

## Tests

```bash
make test                          # everything below
python3 tools/crypto-test.py       # the cryptography, against known answers
python3 tools/page-test.py         # reading pages and applications, damaged ones too
python3 tools/picture-test.py      # every kind of picture and gzip, against Pillow and zlib
python3 tools/preview-test.py      # PDF and SVG, by their pixels, and against poppler
python3 tools/wire-test.py         # what an attacker could send: packets, TLS and HTTP
python3 tools/relay-test.py        # that the demo's relay is not a way out for others
python3 tools/stick-test.py        # starting from a USB stick, saving to it, pulling it out
python3 tools/mp3-test.py          # MP3 beside ffmpeg, and damaged
python3 tools/aml-test.py          # a laptop's battery, and firmware that wants too much
python3 tools/hid-test.py          # USB tablets and mice that describe themselves
python3 tools/dec-test.py          # the numbers in Calculator and Sheet
python3 tools/opk-test.py          # broken application files
python3 tools/app-test.py          # what comes with Orvix, used with a mouse and keys
python3 tools/store-test.py        # everything in the App Store, opened and poked at
python3 tools/store-test.py chess  # or only that
python3 tools/net-test.py          # network, browser, App Store and those who mean harm, in QEMU
python3 tools/volume-test.py       # saving, and losing power while saving
python3 tools/boot-matrix.py       # every way of booting, in QEMU
python3 tools/boot-matrix.py uefi  # only the cases whose name matches
```

The network tests include updating: versions that arrive damaged, that do not
start, and that lose power half way. They also include an application that tries
everything it may not do, and a web page that goes looking for the router.

The boot tests cover hard disk, floppy, CD and USB stick under BIOS, UEFI,
Multiboot, 64 MB of memory, 24-bit video, a slow disk, USB keyboards and mice on all
three kinds of controller, and the machine that UTM makes. One checks that somebody else's disk is left alone, and
one that a file written just before a restart survives the restart, the next
boot and a rebuild. GitHub runs all of it on every push.

## Running on real hardware

```bash
make usb                  # lists removable disks and asks which
make usb DEV=/dev/sdX     # or name it
make verify-usb           # read it back and boot the copy in QEMU
```

**This erases the target device.** Check `lsblk` first and pass the whole
disk (`/dev/sdb`), not a partition (`/dev/sdb1`).

The stick starts on both BIOS and UEFI machines. Under UEFI, turn Secure
Boot off, since the loader is not signed. What you save is kept on the stick, and
nothing is written to the disk in the machine.

If graphics fail on a BIOS machine, `make TEXTMODE=1` builds an image that
skips them entirely.

## Running on an iPad or iPhone

Orvix runs in [UTM SE](https://getutm.app), which emulates a PC without the
need to unlock anything. Tapping and typing both work.

The short way: `make utm`, copy `build/Orvix-for-UTM.zip` to the device, and
tap it in Files to unpack it. Move the `Orvix.utm` that comes out to On My
iPad, UTM SE, and it is in the list with every setting made.

By hand, with `build/orvix.img` on the device, press + and choose:

| Page | Setting |
|---|---|
| Start | New Machine |
| Operating system | Other |
| Hardware | Intel i440FX based PC (1996, i386), 256 MiB of memory or more |
| Other | Boot Device: Drive Image, then pick `orvix.img` |
| Shared directory | nothing |

After saving, two things need changing in its settings:

| Section | Setting | Why |
|---|---|---|
| Network | Emulated Network Card: Intel Gigabit Ethernet (e1000) | Orvix has no driver for the one UTM picks |
| QEMU | Use local time for base clock: on | or the clock shows UTC |

Leave the rest as it is, and in particular the display card `cirrus-vga`. It
holds the picture to 1024x768, where `VGA` would get 2560x1600, about five
times the work for a processor that is being interpreted. The other machine
in the list, Q35, does not work: its disks are SATA.

From then on Orvix [updates itself](#updates), and the files you save in it
stay. Importing a new zip makes a second machine, with a disk of its own.

## Source map

```
boot/stage1.S      512-byte boot sector: find and load stage 2
boot/stage2.S      E820, A20, kernel load, VESA mode, GDT, protected mode
boot/unzip.S       unpacks the kernel, once in memory; unzip.c
boot/uefi.c        UEFI loader; uefi_enter.S leaves long mode for the kernel
boot/*.ld          linker scripts with size assertions

kernel/entry.S     kernel entry, .bss zeroing, gdt_flush/idt_flush
kernel/isr.S       48 interrupt stubs funnelled into two trampolines
kernel/kmain.c     bring-up, Multiboot/Orvix boot-info handling
kernel/splash.c    the loading screen
kernel/gdt.c       permanent GDT
kernel/idt.c       IDT, PIC remap, exception reporting
kernel/paging.c    identity map, write-combining, CR0.PG
kernel/mem.c       E820 parsing, frame bitmap, heap allocator
kernel/cpu.c       CPUID, reset, halt

kernel/fb.c        drawing: scaling, clipping, shapes, text, scanout
kernel/fonts.c     font atlases, generated by tools/mkfont.py
kernel/romfont.c   8x16 font for when the firmware has none
kernel/vga.c       80x25 text console with a hardware cursor
kernel/fbcon.c     text console drawn on the framebuffer
kernel/console.c   routes kprintf to whichever console is live

kernel/glass.c     liquid glass, for the dock and the buttons
kernel/gui.c       window manager, dock, app registry; the rail and menu of the old look
kernel/start.c     the Start menu
kernel/pills.c     the time, the network and the quick settings
kernel/desks.c     the four desktops
kernel/notes.c     notices, and the list of them
kernel/lock.c      the lock screen and its password
kernel/battery.c   a laptop's battery; aml.c runs the firmware's program for it
kernel/wall.c      the wallpaper, in its colors
kernel/wallart.c   the wallpapers themselves
kernel/settings.c  every setting, the themes, settings.conf
kernel/apps.c      terminal, about, viewer, calculator, alerts
kernel/files.c     Files, and the window every application opens and saves with
kernel/welcome.c   what a new disk starts with
kernel/apps2.c     settings, puzzle, monitor
kernel/storewin.c  the App Store window
kernel/apps3.c     disks, disk sectors
kernel/apps4.c     calendar, sheet, snake, tones
kernel/notepad.c   Notepad; clip.c is what it copies to
kernel/paint.c     Paint
kernel/clock.c     Clock, and the alarm and the timer behind it
kernel/tasks.c     Tasks
kernel/search.c    finding things, for the Start menu and the old look's Search
kernel/dec.c       decimal numbers, for Calculator, Sheet and Search
kernel/shell.c     line editor and builtins
kernel/pkg.c       what is built in, switched on and off
kernel/store.c     the App Store: fetching, checking, keeping; storelist.c is the list
kernel/proc.c      store applications: ring 3, a space each, and what they may ask for
kernel/limited.c   what the Orvix in the web page keeps back
kernel/opk.c       .opk files: checking them and putting them in memory

kernel/e1000.c     Intel Ethernet driver
kernel/ne2k.c      NE2000 Ethernet driver, and which card there is
kernel/net.c       ARP, IPv4, ICMP, UDP, DHCP, DNS, TCP
kernel/tls.c       TLS 1.3; crypto.c and x509.c are what it stands on
kernel/roots.c     root certificates, generated by tools/mkroots.py
kernel/http.c      addresses, HTTP, redirects, connections kept for reuse
kernel/inflate.c   gzip and zlib, unpacking only
kernel/picture.c   PNG, JPEG and GIF; pngout.c writes PNG
kernel/picmore.c   TIFF, BMP, ICO, QOI and the PNM family; webp.c, WebP
kernel/vec.c       fills and strokes shapes; glyph.c, glyphs.c, letters as shapes
kernel/svg.c       SVG
kernel/pdf.c       reads a PDF; pdfcrypt, pdffunc, pdffont, pdfpic, pdfdraw
kernel/unpack.c    LZW, fax, run lengths and the rest of what packs them
kernel/icon.c      the applications' icons; icons.c, packed
kernel/preview.c   the Preview window; co.c, work done a bit at a time
kernel/html.c      reads a page and lays it out
kernel/browser.c   the Browser window

kernel/disk.c      which disk files are kept on
kernel/ata.c       ATA PIO disk driver
kernel/usbdisk.c   USB stick driver
kernel/vol.c       the on-disk volume
kernel/ramfs.c     the working copy of its files, in memory
kernel/pci.c       PCI enumeration
kernel/xhci.c      USB 3 host controller
kernel/ehci.c      USB 2 host controller
kernel/uhci.c      USB 1 host controller
kernel/usbhid.c    USB keyboards, mice and tablets
kernel/keyboard.c  PS/2 scancode set 1
kernel/mouse.c     PS/2 mouse on IRQ12, IntelliMouse wheel
kernel/sound.c     the mixer, HD Audio, AC'97 and Sound Blaster 16
kernel/player.c    Player
kernel/mp3.c       MP3 decoder; its tables are made by tools/mkmp3.py
kernel/speaker.c   PC speaker, when there is nothing better
kernel/timer.c     PIT
kernel/rtc.c       CMOS clock
kernel/serial.c    COM1 debug mirror
kernel/printf.c    vsnprintf, kprintf, panic
kernel/divmod64.c  64-bit division helpers, so no 32-bit libgcc is needed

tools/volume-test.py   power-loss tests; orvixvol.py reads volumes from outside
tools/boot-matrix.py   boot tests
tools/app-test.py      uses what comes with Orvix
tools/store-test.py    opens everything in the App Store
tools/sound-test.py    listens to every sound card
tools/crypto-test.py, page-test.py, picture-test.py, preview-test.py, wire-test.py, hid-test.py, dec-test.py, aml-test.py, mp3-test.py, net-test.py   the rest
tools/mkupdate.py      packs a build for a running Orvix to update to
tools/make-utm.py      packs the disk as a machine for UTM
tools/mksite.sh        puts the web page together, with its own Orvix
site/                  the web page
                       of the tests
tools/opk-test.py      what Orvix does with application files that are broken
tools/mkpkg.py         builds the applications in apps/ and the list; sdk/ is what they build against
tools/mkicons.py       packs the icons in design/icons
tools/mkroots.py       bakes the root certificates
tools/mkfont.py        bakes the font atlases
tools/mkiso.sh         builds the CD image
tools/mkmbr.py         stamps the MBR partition table
tools/make-usb.sh      writes a stick; verify-usb.sh checks it
tools/backup.sh        the whole repository in one file
```

## Deliberate limitations

Orvix is a teaching-scale kernel, and these are missing on purpose:

- **Most of it is ring 0.** The desktop and what is built in run in the kernel.
  Only what comes from the App Store runs in ring 3.
- **One thread of control for the desktop.** Store applications are given
  time in turn, but the desktop is a single event loop, so a shell command
  that blocks also blocks the UI until it returns.
- **Small storage.** Up to 2048 files in 16 MiB, held in memory while the
  machine runs, on ATA disks and USB sticks only. No SATA in AHCI mode, no NVMe.
- **No SMP, and ACPI only for the battery.** PCI is enumerated, but only to find the USB
  controllers, the network card and the sound card.
- **Wired network only**, IPv4 only, and only Intel cards of one family.
- **USB is keyboards, mice, tablets and the stick Orvix is on.**
- **No graphics driver.** The framebuffer comes from firmware and its
  size is fixed at boot.
- **No demand paging.** Paging is there for protection; everything is in
  memory all the time.

## Requirements

`gcc` (with a working `-m32`), GNU `ld`, `make`, `python3`, `dosfstools`,
`mtools` and `xorriso` to build. `qemu-system-i386` to run it, and
`qemu-system-x86_64` with OVMF for the UEFI tests, `ffmpeg` and
`acpica-tools` for two of the others. No cross-compiler is
needed: the kernel is built freestanding and supplies its own division
helpers, so a 32-bit libgcc does not have to be installed.

```bash
# Debian, Ubuntu
sudo apt install build-essential dosfstools mtools xorriso \
                 qemu-system-x86 ovmf
# and for the tests
sudo apt install gcc-multilib python3-cryptography python3-pil
# Fedora
sudo dnf install gcc make python3 dosfstools mtools xorriso \
                 qemu-system-x86 edk2-ovmf
```

`kernel/fonts.c` is checked in, so the fonts are only needed to change it.
