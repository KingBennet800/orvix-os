# ---------------------------------------------------------------------------
# Orvix OS
#
#   make          build build/orvix.img, keeping the files saved in it
#   make fresh    the same, but start with an empty volume
#   make test     check saving, then boot every supported way in QEMU
#   make run      boot the image in QEMU (graphical window)
#   make run-tty  boot with the console on the terminal via COM1
#   make debug    boot stopped, waiting for gdb on :1234
#   make usb DEV=/dev/sdX   write the image to a USB stick (destructive)
#   make verify-usb         check a written stick actually boots (read-only)
#   make clean     delete the build, keeping the files saved in the image
#   make distclean delete everything, saved files included
#
# Disk layout
#   LBA 0       stage 1 boot sector (512 bytes, 0x55AA signature)
#   LBA 1..31   stage 2 loader
#   LBA 32..    kernel image, flat binary, loaded to 1 MiB
#   LBA 2048..  EFI System Partition, 32 MiB
#   LBA 69632.. the Orvix Volume: everything the user has saved
#   LBA 104448..  Doom's game data, when there is any
# ---------------------------------------------------------------------------

CC      := gcc
LD      := ld
OBJCOPY := objcopy

BUILD   := build
IMG     := $(BUILD)/orvix.img
FLP     := $(BUILD)/orvix.flp
ISO     := $(BUILD)/orvix.iso

# 64 MiB image: a megabyte of boot code and kernel, a 32 MiB EFI System
# Partition, then the Orvix Volume, then the game data.
IMG_SECTORS := 131072
KERNEL_LBA  := 32

# The ESP. FAT16 with 1 KiB clusters, deliberately: a 32 MiB FAT32 has
# fewer clusters than FAT32 permits and firmware may refuse it.
ESP_LBA     := 2048
ESP_SECTORS := 65536

# Must match OV_BASE in kernel/vol.c.
VOL_LBA     := 69632

# ---- Doom -------------------------------------------------------------
# The WAD is game data, not source, and not a file: it gets its own
# region past the volume's maximum extent, which the kernel reads with
# ata_read(). A second copy goes in the ESP for the UEFI path, because a
# machine booted from a USB stick has no ATA disk at all.
WAD         ?= doom/DOOM1.WAD
WAD_LBA     := 104448

# The kernel has to fit between sector 32 and sector 2047, a little under a
# megabyte, and is packed for that (boot/unzip.S). Doom takes a good third
# of it all the same. So most of it is built to be small, and only what does
# the heavy lifting -- pixels, memory, ciphers, and in Doom the renderer --
# to be fast.
FAST      := fb glass fbcon wall wallart gui mem string crypto picture inflate vec
FAST_DOOM := r_bsp r_data r_draw r_main r_plane r_segs r_things v_video \
             i_video m_fixed tables doomgeneric_orvix orvix_libc
OPT       := -Os
$(FAST:%=$(BUILD)/%.o) $(FAST_DOOM:%=$(BUILD)/doom/%.o): OPT := -O2

CFLAGS := -m32 -std=gnu11 \
          -ffreestanding -nostdlib -fno-builtin \
          -fno-pie -fno-pic -fno-strict-aliasing \
          -fstack-protector-strong -mstack-protector-guard=global \
          -fno-asynchronous-unwind-tables -fno-unwind-tables \
          -mgeneral-regs-only \
          -Wall -Wextra -Wno-unused-parameter \
          -Ikernel

ASFLAGS := -m32 -c -nostdlib -ffreestanding -Wa,--fatal-warnings

# ---- Doom -------------------------------------------------------------
# The engine is 1993 C built against a hosted library, so it gets its own
# flags: no -mgeneral-regs-only, because it uses x87; its own headers,
# which are the small freestanding libc in doom/include; and warnings
# turned down, because thirty-year-old source warns constantly and none
# of it is ours to fix. The kernel's own sources keep -Wall -Wextra.
DOOM_CFLAGS := -m32 -std=gnu11 \
               -ffreestanding -nostdlib -fno-builtin \
               -fno-pie -fno-pic -fno-stack-protector -fno-strict-aliasing \
               -fno-asynchronous-unwind-tables -fno-unwind-tables \
               -mfpmath=387 -mno-sse -mno-mmx \
               -w -DNORMALUNIX -DDOOMGENERIC_RESX=640 -DDOOMGENERIC_RESY=400 \
               -nostdinc -Idoom/include -Idoom/engine

# The engine is a separate download -- it is not ours and does not
# belong in this tree -- so the build adapts to whether it is there. With
# it, HAVE_DOOM is defined and kernel/doomapp.c drives it; without it,
# everything else still builds and the Doom window says so.
DOOM_ENGINE := $(wildcard doom/engine/*.c)

ifneq ($(DOOM_ENGINE),)
HAVE_DOOM := 1
CFLAGS   += -DHAVE_DOOM
DOOM_SRC := $(DOOM_ENGINE) doom/orvix_libc.c doom/doomgeneric_orvix.c
DOOM_OBJ := $(patsubst %.c,$(BUILD)/doom/%.o,$(notdir $(DOOM_SRC))) \
            $(BUILD)/doom/orvix_setjmp.o
else
DOOM_OBJ :=
endif

# FORCE_CHS=1 makes the bootloader ignore INT 13h extensions and take the
# CHS path, so that fallback can be tested on a machine whose BIOS has LBA.
ifeq ($(FORCE_CHS),1)
ASFLAGS += -DFORCE_CHS
endif

# LIMITED=1 is the version the website runs in a page: some applications are
# kept back until it is installed for real. See kernel/limited.c.
ifeq ($(LIMITED),1)
CFLAGS += -DLIMITED
DEMO_OBJ := $(BUILD)/storedata.o
endif

# TEXTMODE=1 skips VESA entirely and boots the 80x25 text shell instead of
# the desktop. Useful on firmware whose VBE implementation misbehaves.
ifeq ($(TEXTMODE),1)
ASFLAGS += -DNO_VBE
endif

KSRC := kernel/kmain.c kernel/wall.c kernel/wallart.c kernel/glass.c kernel/vga.c kernel/serial.c kernel/printf.c \
        kernel/string.c kernel/gdt.c kernel/idt.c kernel/timer.c \
        kernel/keyboard.c kernel/mem.c kernel/guard.c kernel/cpu.c kernel/rtc.c \
        kernel/ramfs.c kernel/shell.c kernel/divmod64.c \
        kernel/paging.c kernel/fb.c kernel/fbcon.c \
        kernel/console.c kernel/mouse.c kernel/gui.c kernel/apps.c \
        kernel/apps2.c kernel/pkg.c kernel/fonts.c kernel/settings.c \
        kernel/ata.c kernel/vol.c kernel/speaker.c kernel/sound.c kernel/player.c kernel/welcome.c \
        kernel/apps3.c kernel/apps4.c kernel/pci.c kernel/xhci.c \
        kernel/wadsrc.c kernel/doomapp.c kernel/usbhid.c kernel/ehci.c kernel/uhci.c \
        kernel/splash.c kernel/romfont.c \
        kernel/e1000.c kernel/ne2k.c kernel/net.c kernel/crypto.c kernel/x509.c \
        kernel/roots.c kernel/tls.c kernel/http.c \
        kernel/html.c kernel/browser.c kernel/opk.c kernel/proc.c kernel/store.c \
        kernel/storewin.c kernel/storelist.c kernel/update.c \
        kernel/inflate.c kernel/picture.c kernel/pngout.c \
        kernel/dec.c kernel/clip.c kernel/notepad.c kernel/paint.c \
        kernel/search.c kernel/start.c kernel/pills.c kernel/tasks.c kernel/clock.c \
        kernel/limited.c kernel/co.c kernel/preview.c kernel/vec.c \
        kernel/files.c kernel/icon.c kernel/icons.c \
        kernel/glyph.c kernel/glyphs.c kernel/svg.c kernel/picmore.c \
        kernel/webp.c kernel/unpack.c kernel/pdf.c kernel/pdfcrypt.c \
        kernel/pdffunc.c kernel/pdffont.c kernel/pdfpic.c kernel/pdfdraw.c
KASM := kernel/entry.S kernel/isr.S

# The UEFI loader is a 64-bit PE32+ application, so it is built with its
# own flags and linked by ld's PE emulation. No cross-compiler and no
# gnu-efi: binutils can emit PE directly.
#
#   -fpic         every reference RIP-relative, so the image needs no
#                 base relocations and can be loaded anywhere
#   -mno-red-zone mandatory: firmware interrupts would eat it
#   -fshort-wchar UEFI strings are UTF-16
EFI_CFLAGS := -m64 -std=gnu11 -O2 \
              -ffreestanding -nostdlib -fno-builtin \
              -fno-stack-protector -fno-ident \
              -fshort-wchar -mno-red-zone -fpic \
              -Wall -Wextra -Wno-unused-parameter

EFI_OBJ := $(BUILD)/uefi.o $(BUILD)/uefi_enter.o $(BUILD)/uefi_reloc.o
EFI_APP := $(BUILD)/BOOTX64.EFI
ESP     := $(BUILD)/esp.img

KOBJ := $(patsubst kernel/%.c,$(BUILD)/%.o,$(KSRC)) \
        $(patsubst kernel/%.S,$(BUILD)/%.o,$(KASM)) $(DEMO_OBJ)

.PHONY: all fresh test utm site update store distclean verify-usb clean run run-tty run-floppy run-iso debug usb size kill
.SUFFIXES:

all: $(IMG) $(FLP) $(ISO)

$(BUILD):
	@mkdir -p $(BUILD)

# Every object depends on the Makefile, because the Makefile is where
# the flags are. Without this, adding -DHAVE_DOOM rebuilds nothing and
# the stale objects quietly keep the old behaviour -- which looks like
# the new code not working rather than like the old code still running.
#
# -MMD -MP writes a .d file beside each object listing the headers it
# actually included; the -include at the bottom feeds those back to
# make. Without them, editing a header rebuilds nothing at all, and a
# field added to `struct window` left half the applications compiled
# against the old layout -- reading one member and getting another.
# That failure does not look like a build problem from the outside: it
# looks like the window manager painting the wrong colours.
$(BUILD)/%.o: kernel/%.c Makefile | $(BUILD)
	$(CC) $(OPT) $(CFLAGS) -MMD -MP -c $< -o $@

# The certificate authorities Orvix trusts. tools/net-test.py builds with
# one of its own added, so that it can be every kind of website.
ROOTS ?= kernel/roots.c

# And so is the list of the App Store's applications, for the same reason.
STORELIST ?= kernel/storelist.c

$(BUILD)/storelist.o: $(STORELIST) kernel/store.h Makefile | $(BUILD)
	$(CC) $(OPT) $(CFLAGS) -c $< -o $@

$(BUILD)/roots.o: $(ROOTS) kernel/net.h Makefile | $(BUILD)
	$(CC) $(OPT) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: kernel/%.S Makefile | $(BUILD)
	$(CC) $(ASFLAGS) $< -o $@

# The demo on the website has no network, so what the App Store would fetch
# is built in: the same files, in the order storelist.c has them.
$(BUILD)/storedata.o: kernel/storelist.c $(wildcard apps/built/*.opk) Makefile | $(BUILD)
	python3 tools/mkpkg.py --built-in > $(BUILD)/storedata.S
	$(CC) $(ASFLAGS) $(BUILD)/storedata.S -o $@

# ---- kernel -----------------------------------------------------------
$(BUILD)/doom:
	@mkdir -p $(BUILD)/doom

$(BUILD)/doom/%.o: doom/engine/%.c Makefile | $(BUILD)/doom
	$(CC) $(OPT) $(DOOM_CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/doom/%.o: doom/%.c Makefile | $(BUILD)/doom
	$(CC) $(OPT) $(DOOM_CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/doom/%.o: doom/%.S Makefile | $(BUILD)/doom
	$(CC) $(ASFLAGS) $< -o $@

$(BUILD)/kernel.elf: $(KOBJ) $(DOOM_OBJ) kernel/kernel.ld
	$(LD) -m elf_i386 -T kernel/kernel.ld -o $@ \
	      $(BUILD)/entry.o $(BUILD)/isr.o \
	      $(filter-out $(BUILD)/entry.o $(BUILD)/isr.o,$(KOBJ)) \
	      $(DOOM_OBJ)

$(BUILD)/kernel.raw: $(BUILD)/kernel.elf
	$(OBJCOPY) -O binary $< $@

# What goes on the disk is packed, with what unpacks it in front. That runs
# from the first 64 KiB boundary past everything the kernel will use.
$(BUILD)/unzip.bin: boot/unzip.S boot/unzip.c boot/unzip.ld \
                    kernel/inflate.c kernel/picture.h kernel/include/orvix.h \
                    $(BUILD)/kernel.elf Makefile
	$(CC) $(ASFLAGS) boot/unzip.S -o $(BUILD)/unzip_s.o
	$(CC) -O2 $(CFLAGS) -fno-stack-protector -DKERNEL_BASE=0x100000 -c boot/unzip.c \
	      -o $(BUILD)/unzip_c.o
	@end=$$(nm $(BUILD)/kernel.elf | sed -n 's/ . _kernel_end$$//p'); \
	$(LD) -m elf_i386 -T boot/unzip.ld -o $(BUILD)/unzip.elf \
	      --defsym=BASE=$$(( (0x$$end + 0xffff) & ~0xffff )) \
	      $(BUILD)/unzip_s.o $(BUILD)/unzip_c.o
	$(OBJCOPY) -O binary -j .text $(BUILD)/unzip.elf $@

$(BUILD)/kernel.bin: $(BUILD)/kernel.raw $(BUILD)/unzip.bin tools/mkkernel.py
	python3 tools/mkkernel.py $(BUILD)/kernel.raw $(BUILD)/unzip.bin $@

# ---- stage 2 (needs the kernel's sector count) ------------------------
$(BUILD)/stage2.bin: boot/stage2.S boot/stage2.ld $(BUILD)/kernel.bin
	@ks=$$(( ( $$(stat -c%s $(BUILD)/kernel.bin) + 511 ) / 512 )); \
	echo "  kernel occupies $$ks sectors"; \
	$(CC) $(ASFLAGS) -DKERNEL_SECTORS=$$ks boot/stage2.S -o $(BUILD)/stage2.o
	$(LD) -m elf_i386 -T boot/stage2.ld $(BUILD)/stage2.o -o $@

# ---- stage 1 (needs stage 2's sector count) ---------------------------
$(BUILD)/stage1.bin: boot/stage1.S boot/stage1.ld $(BUILD)/stage2.bin
	@s2=$$(( ( $$(stat -c%s $(BUILD)/stage2.bin) + 511 ) / 512 )); \
	echo "  stage2 occupies $$s2 sectors"; \
	$(CC) $(ASFLAGS) -DSTAGE2_SECTORS=$$s2 boot/stage1.S -o $(BUILD)/stage1.o
	$(LD) -m elf_i386 -T boot/stage1.ld $(BUILD)/stage1.o -o $@

# ---- UEFI loader ------------------------------------------------------
# What -MMD wrote last time. Absent on a clean tree, which is why this
# is -include rather than include.
-include $(KOBJ:.o=.d) $(DOOM_OBJ:.o=.d)

$(BUILD)/uefi.o: boot/uefi.c | $(BUILD)
	$(CC) $(EFI_CFLAGS) -c $< -o $@

$(BUILD)/uefi_enter.o: boot/uefi_enter.S | $(BUILD)
	$(CC) -m64 -c -ffreestanding -nostdlib $< -o $@

$(BUILD)/uefi_reloc.o: boot/uefi_reloc.S | $(BUILD)
	$(CC) -m64 -c -ffreestanding -nostdlib $< -o $@

# --subsystem=10 is "EFI application". The image base is arbitrary --
# the firmware relocates -- but it must not be 1 MiB, which is where the
# loader is about to put the kernel.
$(EFI_APP): $(EFI_OBJ) boot/uefi.ld
	$(LD) -m i386pep -T boot/uefi.ld --subsystem=10 -e efi_main \
	      --image-base 0x40000000 --no-insert-timestamp -nostdlib \
	      $(EFI_OBJ) -o $@
	@echo "  BOOTX64.EFI $$(stat -c%s $@) bytes"

# ---- EFI System Partition --------------------------------------------
# The UEFI loader reads the kernel as a file, so the ESP carries its own
# copy. It is the same bytes the BIOS path reads from raw sectors.
$(ESP): $(EFI_APP) $(BUILD)/kernel.bin
	@dd if=/dev/zero of=$@ bs=512 count=$(ESP_SECTORS) status=none
	@mkfs.vfat -F 16 -s 2 -n ORVIX $@ >/dev/null
	@mmd -i $@ ::/EFI ::/EFI/BOOT
	@mcopy -i $@ $(EFI_APP) ::/EFI/BOOT/BOOTX64.EFI
	@mcopy -i $@ $(BUILD)/kernel.bin ::/EFI/BOOT/kernel.bin
	@printf '%s\n' \
	  '# Orvix display resolution: the first WIDTHxHEIGHT line wins.' \
	  '#' \
	  '# With no line here, Orvix takes the largest mode your display' \
	  '# offers, bounded by how much memory there is to back it -- the' \
	  '# desktop composites into a buffer of four bytes a pixel, so a' \
	  '# bigger screen costs real memory. The ceiling is 2560x1600.' \
	  '#' \
	  '# The loader prints the modes your firmware offers while it' \
	  '# boots. If the one you ask for is not among them it says so' \
	  '# and chooses for you.' \
	  '#' \
	  '# To change it, mount the EFI partition of the stick:' \
	  '#     sudo mount /dev/sdX1 /mnt' \
	  '#     sudo nano /mnt/EFI/BOOT/display.cfg' \
	  '#     sudo umount /mnt' > $(BUILD)/display.cfg
	@mcopy -i $@ $(BUILD)/display.cfg ::/EFI/BOOT/display.cfg
	@echo "  EFI system partition: $$(( $(ESP_SECTORS) / 2048 )) MiB"

# ---- disk image -------------------------------------------------------
# The volume is not something the build makes: it is what the person using
# the last image saved. So it is lifted out of the old image and put back
# into the new one, and the new image only takes the old one's place once
# it is complete -- a build that fails half way costs nothing.
#
# The space after the volume's last block belongs to it too (it keeps its
# second set of tables there), so what moves is everything up to the WAD.
IMGVM := ^qemu-system-[^ ]* .*file=$(IMG),
VOL_MAX := $(shell echo $$(( $(WAD_LBA) - $(VOL_LBA) )))
has_volume = [ -f $(1) ] && [ "$$(dd if=$(1) bs=512 skip=$(VOL_LBA) count=1 \
             status=none | head -c 4)" = "ORVX" ]

$(IMG): $(BUILD)/stage1.bin $(BUILD)/stage2.bin $(BUILD)/kernel.bin \
       $(ESP) tools/mkmbr.py
	@if pgrep -f "$(IMGVM)" >/dev/null 2>&1; then \
	  echo "ERROR: an Orvix VM is using $@, and anything it saved from"; \
	  echo "       here on would be lost. Shut it down first: make kill"; \
	  exit 1; \
	fi
	@ks=$$(( ( $$(stat -c%s $(BUILD)/kernel.bin) + 511 ) / 512 )); \
	if [ $$(( $(KERNEL_LBA) + ks )) -gt $(ESP_LBA) ]; then \
	  echo "ERROR: the kernel is $$ks sectors and would run into the EFI"; \
	  echo "       partition at sector $(ESP_LBA)"; \
	  exit 1; \
	fi
	@rm -f $@.new
	@dd if=/dev/zero of=$@.new bs=512 count=$(IMG_SECTORS) status=none
	@dd if=$(BUILD)/stage1.bin of=$@.new conv=notrunc status=none
	@dd if=$(BUILD)/stage2.bin of=$@.new bs=512 seek=1 conv=notrunc \
	    status=none
	@dd if=$(BUILD)/kernel.bin of=$@.new bs=512 seek=$(KERNEL_LBA) \
	    conv=notrunc status=none
	@dd if=$(ESP) of=$@.new bs=512 seek=$(ESP_LBA) conv=notrunc status=none
	@python3 tools/mkmbr.py $@.new $(ESP_LBA) $(ESP_SECTORS) \
	    $(VOL_LBA) $$(( $(IMG_SECTORS) - $(VOL_LBA) ))
	@if [ -f "$(WAD)" ]; then \
	  python3 tools/mkwad.py $@.new $(WAD_LBA) "$(WAD)"; \
	fi
	@if $(call has_volume,$@); then \
	  dd if=$@ of=$@.new bs=512 skip=$(VOL_LBA) seek=$(VOL_LBA) \
	     count=$(VOL_MAX) conv=notrunc status=none || exit 1; \
	  echo "  kept the files saved in the last image"; \
	fi
	@mv $@.new $@
	@echo ""
	@echo "  Orvix OS image ready: $@ ($$(( $(IMG_SECTORS) / 2048 )) MiB)"
	@echo "    kernel.bin  $$(stat -c%s $(BUILD)/kernel.bin) bytes, unpacks to $$(stat -c%s $(BUILD)/kernel.raw)"
	@echo "    BOOTX64.EFI $$(stat -c%s $(EFI_APP)) bytes"
	@echo "    stage2.bin  $$(stat -c%s $(BUILD)/stage2.bin) bytes"
	@echo "    stage1.bin  $$(stat -c%s $(BUILD)/stage1.bin) bytes"
	@echo ""
	@echo "  Run it:   make run"

# ---- 1.44 MB floppy image (also the El Torito payload) ----------------
FLP_SECTORS := 2880

$(FLP): $(BUILD)/stage1.bin $(BUILD)/stage2.bin $(BUILD)/kernel.bin
	@ks=$$(( ( $$(stat -c%s $(BUILD)/kernel.bin) + 511 ) / 512 )); \
	need=$$(( $(KERNEL_LBA) + ks + 1 )); \
	if [ $$need -gt $(FLP_SECTORS) ]; then \
	  echo "ERROR: kernel needs $$need sectors, a floppy holds $(FLP_SECTORS)"; \
	  exit 1; \
	fi
	@dd if=/dev/zero of=$@ bs=512 count=$(FLP_SECTORS) status=none
	@dd if=$(BUILD)/stage1.bin of=$@ conv=notrunc status=none
	@dd if=$(BUILD)/stage2.bin of=$@ bs=512 seek=1 conv=notrunc status=none
	@dd if=$(BUILD)/kernel.bin of=$@ bs=512 seek=$(KERNEL_LBA) \
	    conv=notrunc status=none

# ---- bootable CD: El Torito, 1.44 MB floppy emulation -----------------
# Emulation (rather than no-emulation) means the BIOS presents the disc as
# drive 0x00 with 512-byte sectors, so the same bootloader works unchanged.
# The shareable image: one ISO that boots under BIOS and UEFI alike,
# carries the game data, and picks the monitor's resolution for itself.
# The script does the work because it has to build a second filesystem
# (an EFI system partition) along the way.
$(ISO): $(FLP) $(ESP) $(EFI_APP) $(BUILD)/kernel.bin tools/mkiso.sh
	@WAD=$(WAD) ./tools/mkiso.sh $@

size: $(BUILD)/kernel.elf
	@size $(BUILD)/kernel.elf 2>/dev/null || true
	@nm -S --size-sort -t d $(BUILD)/kernel.elf | tail -15

# ---- running ----------------------------------------------------------
QEMU_ARGS := -drive file=$(IMG),format=raw,if=ide,index=0,media=disk \
             -m 256M -boot c -rtc base=localtime

# QEMU takes an exclusive write lock on the image, so a second `make run`
# fails with a fairly cryptic message. Say something useful instead.
#
# The pattern is anchored to the start of the command line on purpose.
# An unanchored "qemu-system-i386.*orvix" also matches any shell whose
# command line merely mentions those words -- including the shell running
# this very check, and any script that launches QEMU -- which made the
# check fire when no VM was running at all, and made `kill` lethal to the
# calling shell.
VMPAT := ^qemu-system-i386 .*orvix

define check_running
	@if pgrep -f "$(VMPAT)" >/dev/null 2>&1; then \
	  echo ""; \
	  echo "  An Orvix VM is already running and holds the disk image:"; \
	  pgrep -af "$(VMPAT)" | sed 's/^/    pid /; s/\(.\{72\}\).*/\1.../'; \
	  echo ""; \
	  echo "  Close its window, press Ctrl-C in the terminal running it,"; \
	  echo "  or stop it from here with:  make kill"; \
	  echo ""; \
	  exit 1; \
	fi
endef

# Stop any Orvix VM left running. This is pulling the plug: the volume
# comes back as it was at the last save, about a second behind.
kill:
	@if pkill -f "$(VMPAT)" 2>/dev/null; then \
	  echo "  stopped the running Orvix VM"; \
	else \
	  echo "  no Orvix VM is running"; \
	fi

# Stamp each launch with the time and PID. Terminal scrollback from an
# earlier session looks identical to a fresh boot otherwise, which makes
# "did this actually just run?" impossible to answer from the log alone.
run: $(IMG)
	$(call check_running)
	@echo "=== Orvix run $$(date '+%H:%M:%S')  pid $$$$ ==="
	qemu-system-i386 $(QEMU_ARGS) -serial stdio

run-tty: $(IMG)
	$(call check_running)
	qemu-system-i386 $(QEMU_ARGS) -nographic

run-floppy: $(FLP)
	qemu-system-i386 -fda $(FLP) -m 256M -boot a -serial stdio

run-iso: $(ISO)
	qemu-system-i386 -cdrom $(ISO) -m 512M -boot d -serial stdio

debug: $(IMG)
	qemu-system-i386 $(QEMU_ARGS) -serial stdio -s -S

# Interactive writer: lists removable disks, refuses system disks and
# partitions, confirms, writes and verifies. DEV= skips the picker.
usb: $(IMG)
	@tools/make-usb.sh $(DEV)

# Read-only: copies the front of the stick off and boots that copy.
verify-usb: $(IMG)
	@tools/verify-usb.sh $(DEV)

fresh:
	rm -f $(IMG)
	$(MAKE) all

# A machine for UTM and UTM SE, with a copy of the disk as it is now.
utm: $(IMG)
	@python3 tools/make-utm.py $(IMG) $(BUILD)/Orvix-for-UTM.zip

# The web page, with an Orvix running in it: see tools/mksite.sh.
site:
	@MAKE="$(MAKE)" tools/mksite.sh $(BUILD)

# What a running Orvix fetches to update itself: see tools/mkupdate.py.
update: all
	@python3 tools/mkupdate.py $(BUILD) $(BUILD)/update
	@mkdir -p $(BUILD)/update/apps
	@cp apps/built/*.opk $(BUILD)/update/apps/

test: all
	python3 tools/mkpkg.py --check
	python3 tools/crypto-test.py
	python3 tools/wire-test.py
	python3 tools/page-test.py
	python3 tools/picture-test.py
	python3 tools/preview-test.py
	python3 tools/hid-test.py
	python3 tools/dec-test.py
	python3 tools/volume-test.py
	python3 tools/app-test.py
	python3 tools/sound-test.py
	python3 tools/boot-matrix.py
	python3 tools/net-test.py

# The App Store's applications. What is in apps/built is what is published,
# so this only makes what is missing there: see tools/mkpkg.py.
store:
	python3 tools/mkpkg.py

# The image is the one thing in build/ that `make` cannot make again.
clean:
	@if $(call has_volume,$(IMG)); then \
	  find $(BUILD) -mindepth 1 ! -path $(IMG) -delete; \
	  echo "  kept $(IMG), which has saved files in it"; \
	  echo "  (make distclean deletes that too)"; \
	else \
	  rm -rf $(BUILD); \
	fi

distclean:
	rm -rf $(BUILD)
