/* Orvix OS - UEFI boot loader
 *
 * The BIOS path (stage1 + stage2) cannot run on a machine whose firmware
 * is UEFI: there is no INT 13h to read sectors with, no INT 10h to set a
 * video mode with, no INT 15h/E820 to ask about memory, and the firmware
 * will not even list an MBR-only disk in its boot menu. This is the same
 * job done the UEFI way.
 *
 *   - the kernel is read from the same sectors as there, so that an update
 *     is one for both; or, if the disk has none, off the FAT volume this
 *     loader was loaded from
 *   - the framebuffer comes from the Graphics Output Protocol, not VESA
 *   - the memory map comes from GetMemoryMap(), and is translated into
 *     the E820 entries the kernel already understands
 *   - then ExitBootServices(), and the CPU is walked back out of long
 *     mode into the 32-bit protected mode the kernel expects
 *
 * The kernel itself is untouched: it is handed the same boot_info block
 * at the same entry point, and cannot tell which loader it came from
 * except that font_addr is zero (there is no VGA ROM font to borrow).
 *
 * Built with the stock toolchain -- gcc for the code, `ld -m i386pep`
 * for the PE32+ wrapper -- so a UEFI build needs no cross-compiler and
 * no gnu-efi, in keeping with the rest of the project.
 */

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;
typedef signed long long   s64;
typedef u16                ch16;	/* UEFI strings are UTF-16 */

#define EFIAPI __attribute__((ms_abi))
#define NULL ((void *)0)

typedef u64 EFI_STATUS;
typedef void *EFI_HANDLE;

#define EFI_SUCCESS            0
#define EFI_BUFFER_TOO_SMALL   0x8000000000000005ull
#define EFI_ERR(x)             ((x) & 0x8000000000000000ull)

/* ------------------------------------------------------------------ *
 * The slice of UEFI we actually use
 * ------------------------------------------------------------------ */
typedef struct {
	u32 data1; u16 data2; u16 data3; u8 data4[8];
} EFI_GUID;

typedef struct {
	u32 type;
	u32 pad;
	u64 physical_start;
	u64 virtual_start;
	u64 pages;
	u64 attribute;
} EFI_MEMORY_DESCRIPTOR;

/* EFI memory types we care to translate. */
enum {
	EfiReservedMemoryType, EfiLoaderCode, EfiLoaderData,
	EfiBootServicesCode, EfiBootServicesData,
	EfiRuntimeServicesCode, EfiRuntimeServicesData,
	EfiConventionalMemory, EfiUnusableMemory,
	EfiACPIReclaimMemory, EfiACPIMemoryNVS,
	EfiMemoryMappedIO, EfiMemoryMappedIOPortSpace,
	EfiPalCode, EfiPersistentMemory
};

enum { AllocateAnyPages, AllocateMaxAddress, AllocateAddress };

struct EFI_TABLE_HEADER {
	u64 signature; u32 revision; u32 header_size;
	u32 crc32; u32 reserved;
};

typedef struct {
	struct EFI_TABLE_HEADER hdr;
	void *raise_tpl, *restore_tpl;
	EFI_STATUS (EFIAPI *AllocatePages)(u32 type, u32 memtype, u64 pages,
					   u64 *memory);
	EFI_STATUS (EFIAPI *FreePages)(u64 memory, u64 pages);
	EFI_STATUS (EFIAPI *GetMemoryMap)(u64 *size,
					  EFI_MEMORY_DESCRIPTOR *map,
					  u64 *key, u64 *desc_size,
					  u32 *desc_version);
	EFI_STATUS (EFIAPI *AllocatePool)(u32 memtype, u64 size, void **buf);
	EFI_STATUS (EFIAPI *FreePool)(void *buf);
	void *create_event, *set_timer, *wait_for_event, *signal_event;
	void *close_event, *check_event;
	void *install_protocol_interface, *reinstall_protocol_interface;
	void *uninstall_protocol_interface;
	EFI_STATUS (EFIAPI *HandleProtocol)(EFI_HANDLE h, EFI_GUID *guid,
					    void **iface);
	void *reserved2;
	void *register_protocol_notify;
	void *locate_handle, *locate_device_path;
	void *install_configuration_table;
	void *load_image, *start_image, *exit;
	void *unload_image;
	EFI_STATUS (EFIAPI *ExitBootServices)(EFI_HANDLE image, u64 key);
	void *get_next_monotonic_count;
	EFI_STATUS (EFIAPI *Stall)(u64 microseconds);
	void *set_watchdog_timer;
	void *connect_controller, *disconnect_controller;
	void *open_protocol, *close_protocol, *open_protocol_information;
	void *protocols_per_handle;
	EFI_STATUS (EFIAPI *LocateHandleBuffer)(u32 type, EFI_GUID *guid,
						void *key, u64 *count,
						EFI_HANDLE **handles);
	EFI_STATUS (EFIAPI *LocateProtocol)(EFI_GUID *guid, void *registration,
					    void **iface);
} EFI_BOOT_SERVICES;

typedef struct {
	void *reset;
	EFI_STATUS (EFIAPI *OutputString)(void *self, ch16 *s);
	void *test_string;
	EFI_STATUS (EFIAPI *QueryMode)(void *self, u64 n, u64 *cols, u64 *rows);
	EFI_STATUS (EFIAPI *SetMode)(void *self, u64 n);
	EFI_STATUS (EFIAPI *SetAttribute)(void *self, u64 attr);
	EFI_STATUS (EFIAPI *ClearScreen)(void *self);
} EFI_SIMPLE_TEXT_OUT;

typedef struct {
	struct EFI_TABLE_HEADER hdr;
	ch16 *firmware_vendor;
	u32 firmware_revision;
	EFI_HANDLE console_in_handle;
	void *con_in;
	EFI_HANDLE console_out_handle;
	EFI_SIMPLE_TEXT_OUT *con_out;
	EFI_HANDLE standard_error_handle;
	EFI_SIMPLE_TEXT_OUT *std_err;
	void *runtime_services;
	EFI_BOOT_SERVICES *boot_services;
	u64 table_count;
	struct { EFI_GUID guid; void *table; } *tables;
} EFI_SYSTEM_TABLE;

/* ---- Graphics Output Protocol ---- */
typedef struct {
	u32 version;
	u32 horizontal_resolution;
	u32 vertical_resolution;
	u32 pixel_format;		/* 0 RGBX8, 1 BGRX8, 2 bitmask, 3 blt */
	struct { u32 r, g, b, reserved; } pixel_information;
	u32 pixels_per_scan_line;
} EFI_GOP_MODE_INFO;

typedef struct {
	u32 max_mode;
	u32 mode;
	EFI_GOP_MODE_INFO *info;
	u64 size_of_info;
	u64 framebuffer_base;
	u64 framebuffer_size;
} EFI_GOP_MODE;

typedef struct EFI_GOP {
	EFI_STATUS (EFIAPI *QueryMode)(struct EFI_GOP *self, u32 n,
				       u64 *size, EFI_GOP_MODE_INFO **info);
	EFI_STATUS (EFIAPI *SetMode)(struct EFI_GOP *self, u32 n);
	void *blt;
	EFI_GOP_MODE *mode;
} EFI_GOP;

enum { PixelRedGreenBlueReserved8, PixelBlueGreenRedReserved8,
       PixelBitMask, PixelBltOnly };

/* ---- Loaded Image and the file protocols ---- */
typedef struct {
	u32 revision;
	EFI_HANDLE parent_handle;
	void *system_table;
	EFI_HANDLE device_handle;
} EFI_LOADED_IMAGE;

typedef struct EFI_FILE {
	u64 revision;
	EFI_STATUS (EFIAPI *Open)(struct EFI_FILE *self, struct EFI_FILE **new,
				  ch16 *name, u64 mode, u64 attributes);
	EFI_STATUS (EFIAPI *Close)(struct EFI_FILE *self);
	void *delete;
	EFI_STATUS (EFIAPI *Read)(struct EFI_FILE *self, u64 *size, void *buf);
	void *write;
	EFI_STATUS (EFIAPI *GetPosition)(struct EFI_FILE *self, u64 *pos);
	EFI_STATUS (EFIAPI *SetPosition)(struct EFI_FILE *self, u64 pos);
	EFI_STATUS (EFIAPI *GetInfo)(struct EFI_FILE *self, EFI_GUID *type,
				     u64 *size, void *buf);
} EFI_FILE;

typedef struct EFI_SFS {
	u64 revision;
	EFI_STATUS (EFIAPI *OpenVolume)(struct EFI_SFS *self, EFI_FILE **root);
} EFI_SFS;

/* ---- Block I/O, and where a device is ---- */
typedef struct {
	u32 media_id;
	u8  removable, present, partition, read_only, write_caching;
	u32 block_size;
	u32 io_align;
	u64 last_block;
} EFI_BLOCK_MEDIA;

typedef struct EFI_BLOCK_IO {
	u64 revision;
	EFI_BLOCK_MEDIA *media;
	void *reset;
	EFI_STATUS (EFIAPI *ReadBlocks)(struct EFI_BLOCK_IO *self, u32 id,
					u64 lba, u64 size, void *buf);
	EFI_STATUS (EFIAPI *WriteBlocks)(struct EFI_BLOCK_IO *self, u32 id,
					 u64 lba, u64 size, void *buf);
	EFI_STATUS (EFIAPI *FlushBlocks)(struct EFI_BLOCK_IO *self);
} EFI_BLOCK_IO;

#define BY_PROTOCOL 2

#define EFI_FILE_MODE_READ 0x0000000000000001ull

static EFI_GUID GUID_LOADED_IMAGE =
	{ 0x5b1b31a1, 0x9562, 0x11d2,
	  { 0x8e, 0x3f, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };
static EFI_GUID GUID_SFS =
	{ 0x964e5b22, 0x6459, 0x11d2,
	  { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };
static EFI_GUID GUID_GOP =
	{ 0x9042a9de, 0x23dc, 0x4a38,
	  { 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a } };
static EFI_GUID GUID_BLOCK_IO =
	{ 0x964e5b21, 0x6459, 0x11d2,
	  { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };
static EFI_GUID GUID_DEVICE_PATH =
	{ 0x09576e91, 0x6d3f, 0x11d2,
	  { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };
static EFI_GUID GUID_ACPI[2] = {	/* 2.0, and before that */
	{ 0x8868e871, 0xe4f1, 0x11d3,
	  { 0xbc, 0x22, 0x00, 0x80, 0xc7, 0x3c, 0x88, 0x81 } },
	{ 0xeb9d2d30, 0x2d88, 0x11d3,
	  { 0x9a, 0x16, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d } },
};
static EFI_GUID GUID_FILE_INFO =
	{ 0x09576e92, 0x6d3f, 0x11d2,
	  { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };

/* ------------------------------------------------------------------ *
 * The handoff block, byte-identical to the one stage2 builds
 * ------------------------------------------------------------------ */
#define BOOTINFO_MAGIC 0x5856524f	/* "ORVX" */
#define E820_USABLE    1

struct boot_info {
	u32 magic;
	u32 mmap_count;
	u32 mmap_addr;
	u32 kernel_sectors;
	u32 boot_drive;
	u32 fb_addr;
	u32 fb_pitch;
	u16 fb_width;
	u16 fb_height;
	u8  fb_bpp;
	u8  fb_rpos, fb_rsz;
	u8  fb_gpos, fb_gsz;
	u8  fb_bpos, fb_bsz;
	u8  pad;
	u32 font_addr;
	u32 loader;
	u32 acpi;		/* where its tables are, or 0 */
	u32 unused;
	u32 slot_lba;
	u32 trial;
	u32 disk_sectors;
	u32 disk_kind;
} __attribute__((packed));

enum { DISK_UNKNOWN, DISK_USB, DISK_OTHER };

#define BOOT_UEFI 1

struct e820_entry {
	u64 base;
	u64 length;
	u32 type;
	u32 attr;
} __attribute__((packed));

/* Where everything is parked for the kernel. These are the same
 * addresses the BIOS loader uses, and all sit in low memory that the
 * firmware has long since finished with. */
#define KERNEL_PHYS   0x00100000
#define BOOTINFO_PHYS 0x00000500
#define E820_PHYS     0x00001000
#define E820_MAX      128
#define TRAMP_PHYS    0x00008000

/* boot/uefi_enter.S. Takes its arguments in registers rather than
 * through globals: the blob is copied elsewhere before it runs, so
 * nothing may depend on where it was linked. */
/* The trampoline, from uefi_enter.S.
 *
 * `hidden` is not decoration. Built -fpic, GCC assumes an ordinary
 * extern symbol might be interposed at load time and so fetches its
 * address through an indirection slot -- which PE has no equivalent of,
 * so the "slot" ends up being the symbol itself and the generated code
 * loads the first eight bytes of the trampoline's machine code and uses
 * them as a pointer. The result is a #GP inside the copy loop, several
 * steps before anything that looks related. Hidden visibility says the
 * symbol cannot be interposed, and GCC emits the RIP-relative LEA that
 * was wanted all along. */
#define IMAGE_LOCAL __attribute__((visibility("hidden")))

IMAGE_LOCAL extern void enter_protected(u64 entry, u64 info);
IMAGE_LOCAL extern char enter_protected_end[];

/* ------------------------------------------------------------------ *
 * Console
 * ------------------------------------------------------------------ */
static EFI_SYSTEM_TABLE *ST;
static EFI_BOOT_SERVICES *BS;

static void print(const char *s)
{
	ch16 buf[128];
	int i = 0;

	while (*s && i < 125) {
		if (*s == '\n')
			buf[i++] = '\r';
		buf[i++] = (ch16)(u8)*s++;
	}
	buf[i] = 0;
	ST->con_out->OutputString(ST->con_out, buf);
}

static void print_hex(u64 v)
{
	static const char d[] = "0123456789abcdef";
	char b[19];
	int i;

	b[0] = '0'; b[1] = 'x';
	for (i = 0; i < 16; i++)
		b[2 + i] = d[(v >> ((15 - i) * 4)) & 0xf];
	b[18] = 0;
	print(b);
}

static void print_dec(u64 v)
{
	char b[21];
	int i = 20;

	b[20] = 0;
	if (!v)
		b[--i] = '0';
	while (v && i) {
		b[--i] = (char)('0' + (v % 10));
		v /= 10;
	}
	print(b + i);
}

__attribute__((noreturn))
static void fatal(const char *what, EFI_STATUS st)
{
	print("\nOrvix: ");
	print(what);
	print(" failed, status ");
	print_hex(st);
	print("\nThe machine will sit here; power it off.\n");
	for (;;)
		__asm__ volatile("hlt");
}

/* ------------------------------------------------------------------ *
 * Reading the kernel off the volume we were loaded from
 * ------------------------------------------------------------------ */
static void *load_kernel(EFI_HANDLE image, u64 *size_out)
{
	EFI_LOADED_IMAGE *li;
	EFI_SFS *fs;
	EFI_FILE *root, *file;
	EFI_STATUS st;
	u64 size, pos;
	void *dst = (void *)(u64)KERNEL_PHYS;

	/* Tried in order: beside the loader first, so one directory can
	 * carry everything.
	 *
	 * Deliberately a table of fixed-width strings rather than an array
	 * of pointers: pointers would need 64-bit base relocations, and
	 * this image ships a stub .reloc because nothing else in it needs
	 * relocating. */
	static const ch16 paths[3][24] = {
		L"\\EFI\\BOOT\\kernel.bin",
		L"\\orvix\\kernel.bin",
		L"\\kernel.bin",
	};
	int i;

	st = BS->HandleProtocol(image, &GUID_LOADED_IMAGE, (void **)&li);
	if (EFI_ERR(st))
		fatal("HandleProtocol(LoadedImage)", st);

	st = BS->HandleProtocol(li->device_handle, &GUID_SFS, (void **)&fs);
	if (EFI_ERR(st))
		fatal("HandleProtocol(SimpleFileSystem)", st);

	st = fs->OpenVolume(fs, &root);
	if (EFI_ERR(st))
		fatal("OpenVolume", st);

	file = NULL;
	for (i = 0; i < 3; i++) {
		st = root->Open(root, &file, (ch16 *)paths[i],
				EFI_FILE_MODE_READ, 0);
		if (!EFI_ERR(st))
			break;
		file = NULL;
	}
	if (!file)
		fatal("opening kernel.bin (looked in \\EFI\\BOOT, \\orvix "
		      "and the root)", st);

	/* Seek to the end to measure it, rather than parsing EFI_FILE_INFO. */
	st = file->SetPosition(file, 0xffffffffffffffffull);
	if (EFI_ERR(st))
		fatal("SetPosition(end)", st);
	st = file->GetPosition(file, &size);
	if (EFI_ERR(st))
		fatal("GetPosition", st);
	st = file->SetPosition(file, 0);
	if (EFI_ERR(st))
		fatal("SetPosition(0)", st);

	if (!size || size > 16u * 1024 * 1024)
		fatal("kernel.bin has an implausible size", size);

	/* The kernel is linked to run at exactly 1 MiB, so it has to go
	 * there and nowhere else. */
	pos = (u64)KERNEL_PHYS;
	st = BS->AllocatePages(AllocateAddress, EfiLoaderData,
			       (size + 0xfff) / 0x1000 + 16, &pos);
	if (EFI_ERR(st))
		fatal("AllocatePages at 1 MiB", st);

	st = file->Read(file, &size, dst);
	if (EFI_ERR(st))
		fatal("reading kernel.bin", st);
	file->Close(file);

	*size_out = size;
	return dst;
}

/* ------------------------------------------------------------------ *
 * The kernel in sectors
 *
 * An update is written to raw sectors, in one of two places, and sector 0
 * says which is to be started: see boot/stage1.S and kernel/update.c. This
 * does what stage 2 does, on the disk that this loader came from, which is
 * the one whose name the name of its partition starts with.
 * ------------------------------------------------------------------ */
#define SLT1       0x31544c53
#define PREV_LBA   67584
#define KERNEL_OFF 31
#define KERNEL_MAX 2016
#define SEC        512

static int same(const void *a, const void *b, u32 n)
{
	const u8 *p = a, *q = b;

	while (n--)
		if (*p++ != *q++)
			return 0;
	return 1;
}

/* Is what `disk` names on the way to what `part` names? */
static int leads_to(const u8 *disk, const u8 *part, int *usb)
{
	*usb = 0;
	for (;;) {
		u32 n = disk[2] | (u32)disk[3] << 8;

		if (disk[0] == 0x7f)
			return 1;
		if (n < 4 || !same(disk, part, n))
			return 0;
		if (disk[0] == 3 && disk[1] == 5)
			*usb = 1;
		disk += n;
		part += n;
	}
}

static EFI_BLOCK_IO *our_disk(EFI_HANDLE image, int *usb)
{
	EFI_LOADED_IMAGE *li;
	EFI_HANDLE *h;
	u8 *part, *path;
	u64 n, i;

	if (EFI_ERR(BS->HandleProtocol(image, &GUID_LOADED_IMAGE,
				       (void **)&li)) ||
	    EFI_ERR(BS->HandleProtocol(li->device_handle, &GUID_DEVICE_PATH,
				       (void **)&part)) ||
	    EFI_ERR(BS->LocateHandleBuffer(BY_PROTOCOL, &GUID_BLOCK_IO, NULL,
					   &n, &h)))
		return NULL;
	for (i = 0; i < n; i++) {
		EFI_BLOCK_IO *b;

		if (!EFI_ERR(BS->HandleProtocol(h[i], &GUID_BLOCK_IO,
						(void **)&b)) &&
		    !b->media->partition && b->media->present &&
		    b->media->block_size == SEC &&
		    !EFI_ERR(BS->HandleProtocol(h[i], &GUID_DEVICE_PATH,
						(void **)&path)) &&
		    leads_to(path, part, usb))
			return b;
	}
	return NULL;
}

static int is_sector0(const u8 *s)
{
	return *(u32 *)(s + 404) == SLT1 && s[510] == 0x55 && s[511] == 0xaa;
}

/* How long what is at 1 MiB says it is, or 0: see boot/unzip.S. */
static u64 packed_size(const u8 *k)
{
	u32 i, n;

	for (i = SEC; i < SEC * 2; i += 4)
		if (same(k + i, "PACK", 4)) {
			n = *(u32 *)(k + i + 4);
			return n > 65536 && n <= (KERNEL_MAX - 1) * SEC ?
			       SEC + n : 0;
		}
	return 0;
}

static int load_slot(EFI_HANDLE image, struct boot_info *bi, u64 *size)
{
	int usb;
	EFI_BLOCK_IO *b = our_disk(image, &usb);
	u8 *s, *prev;
	u64 at;
	u32 id, lba;

	if (!b)
		return 0;
	bi->disk_kind = usb ? DISK_USB : DISK_OTHER;
	id = b->media->media_id;
	at = 0;
	if (EFI_ERR(BS->AllocatePages(AllocateAnyPages, EfiLoaderData, 1,
				      &at)))
		return 0;
	s = (u8 *)at;
	prev = s + SEC;
	if (EFI_ERR(b->ReadBlocks(b, id, 0, SEC, s)) || !is_sector0(s))
		return 0;
	lba = *(u32 *)(s + 420);

	at = KERNEL_PHYS;
	if (EFI_ERR(BS->AllocatePages(AllocateAddress, EfiLoaderData,
				      KERNEL_MAX * SEC / 0x1000 + 16, &at)))
		return 0;
	if (EFI_ERR(b->ReadBlocks(b, id, lba + KERNEL_OFF, KERNEL_MAX * SEC,
				  (void *)at)) ||
	    !(*size = packed_size((u8 *)at))) {
		BS->FreePages(at, KERNEL_MAX * SEC / 0x1000 + 16);
		return 0;
	}
	bi->slot_lba = lba;

	/* On trial: the sector 0 before this one comes back, now, so that
	 * the next start is the system before unless this one works. */
	if (s[408] &&
	    !EFI_ERR(b->ReadBlocks(b, id, PREV_LBA, SEC, prev)) &&
	    is_sector0(prev) && !prev[408] &&
	    !EFI_ERR(b->WriteBlocks(b, id, 0, SEC, prev)) &&
	    !EFI_ERR(b->WriteBlocks(b, id, PREV_LBA, SEC, s))) {
		b->FlushBlocks(b);
		bi->trial = 1;
	}
	return 1;
}

/* ------------------------------------------------------------------ *
 * Graphics
 *
 * The kernel draws into a 32-bit buffer and blits, so it needs a linear
 * framebuffer with 8 bits per channel. Both of the UEFI "plain" pixel
 * formats qualify; a bitmask format is accepted if the masks happen to
 * be byte-sized, and a blt-only mode is refused because there is no
 * framebuffer to hand over at all.
 * ------------------------------------------------------------------ */
static int mask_to_pos(u32 mask, u8 *pos, u8 *size)
{
	int p = 0, s = 0;

	if (!mask)
		return 0;
	while (!(mask & 1)) { mask >>= 1; p++; }
	while (mask & 1)    { mask >>= 1; s++; }
	*pos = (u8)p;
	*size = (u8)s;
	return 1;
}

/* How much usable memory this machine has, in mebibytes.
 *
 * Asked before the real memory map is taken, because the display mode
 * has to be chosen before ExitBootServices and the choice depends on
 * the answer. GetMemoryMap invalidates its own key every time anything
 * allocates, so this throwaway call costs nothing: the map that matters
 * is fetched again at the very end.
 */
static u32 usable_mib(void)
{
    EFI_MEMORY_DESCRIPTOR *map = NULL;
    u64 size = 0, key, dsize = 0, total = 0;
    u32 dver;
    EFI_STATUS st;
    u64 off;

    st = BS->GetMemoryMap(&size, NULL, &key, &dsize, &dver);
    if (st != EFI_BUFFER_TOO_SMALL)
        return 0;
    size += dsize * 8;
    if (EFI_ERR(BS->AllocatePool(EfiLoaderData, size, (void **)&map)))
        return 0;
    if (EFI_ERR(BS->GetMemoryMap(&size, map, &key, &dsize, &dver))) {
        BS->FreePool(map);
        return 0;
    }

    for (off = 0; off + dsize <= size; off += dsize) {
        EFI_MEMORY_DESCRIPTOR *d =
            (EFI_MEMORY_DESCRIPTOR *)((u8 *)map + off);

        /* What the kernel will get: conventional memory, plus the
         * boot-services regions that become free the moment we exit. */
        if (d->type == EfiConventionalMemory ||
            d->type == EfiBootServicesCode ||
            d->type == EfiBootServicesData ||
            d->type == EfiLoaderCode ||
            d->type == EfiLoaderData)
            total += d->pages * 4096ull;
    }
    BS->FreePool(map);
    return (u32)(total / (1024 * 1024));
}

/* \EFI\BOOT\display.cfg, if someone has put a mode in it.
 *
 * One line of the form WIDTHxHEIGHT wins over everything the automatic
 * choice would do; lines beginning with # are comments. The file is
 * what makes the resolution something a person can change on the stick
 * itself, with no toolchain and no rebuild -- so it is worth the
 * hundred lines it costs to read.
 */
static int wanted_mode(EFI_HANDLE image, u32 *want_w, u32 *want_h)
{
    EFI_LOADED_IMAGE *li;
    EFI_SFS *fs;
    EFI_FILE *root, *file = NULL;
    EFI_STATUS st;
    static u8 buf[2048];
    u64 size = sizeof(buf);
    u64 i;
    int found = 0;

    static const ch16 paths[3][24] = {
        L"\\EFI\\BOOT\\display.cfg",
        L"\\orvix\\display.cfg",
        L"\\display.cfg",
    };

    *want_w = *want_h = 0;

    if (EFI_ERR(BS->HandleProtocol(image, &GUID_LOADED_IMAGE, (void **)&li)))
        return 0;
    if (EFI_ERR(BS->HandleProtocol(li->device_handle, &GUID_SFS, (void **)&fs)))
        return 0;
    if (EFI_ERR(fs->OpenVolume(fs, &root)))
        return 0;

    for (i = 0; i < 3; i++) {
        st = root->Open(root, &file, (ch16 *)paths[i], EFI_FILE_MODE_READ, 0);
        if (!EFI_ERR(st))
            break;
        file = NULL;
    }
    if (!file)
        return 0;

    st = file->Read(file, &size, buf);
    file->Close(file);
    if (EFI_ERR(st) || !size)
        return 0;

    /* Walk the lines. The first one that parses as WIDTHxHEIGHT wins;
     * everything else, comment or not, is skipped. */
    for (i = 0; i < size && !found; ) {
        u64 start = i;
        u32 w = 0, h = 0;
        int digits = 0;

        while (i < size && buf[i] != '\n' && buf[i] != '\r')
            i++;

        {
            u64 j = start;

            while (j < i && (buf[j] == ' ' || buf[j] == '\t'))
                j++;
            if (j < i && buf[j] == '#')
                goto next_line;

            while (j < i && buf[j] >= '0' && buf[j] <= '9') {
                w = w * 10 + (buf[j++] - '0');
                digits++;
            }
            if (!digits || j >= i || (buf[j] != 'x' && buf[j] != 'X'))
                goto next_line;
            j++;
            digits = 0;
            while (j < i && buf[j] >= '0' && buf[j] <= '9') {
                h = h * 10 + (buf[j++] - '0');
                digits++;
            }
            if (!digits || w < 640 || h < 480 || w > 7680 || h > 4320)
                goto next_line;

            *want_w = w;
            *want_h = h;
            found = 1;
        }
next_line:
        while (i < size && (buf[i] == '\n' || buf[i] == '\r'))
            i++;
    }
    return found;
}

/* Is this a shape a desktop belongs on?
 *
 * Firmware mode lists contain things no monitor ever displayed --
 * 2048x2048 is a common one, and scoring purely on area picks it over
 * every real widescreen mode on the list. Anything from 5:4 to 21:9 is
 * a panel someone might own; everything else is an artefact.
 */
static int sane_aspect(u32 w, u32 h)
{
    u32 r;

    if (!h)
        return 0;
    r = (w * 100) / h;
    return r >= 125 && r <= 240;
}

static void setup_gop(struct boot_info *bi, EFI_HANDLE image)
{
    EFI_GOP *gop;
    EFI_GOP_MODE_INFO *info;
    EFI_STATUS st;
    u64 isz;
    u32 best = 0xffffffff, best_px = 0, m;
    u32 want_w, want_h, asked;
    u32 mib, budget_px;

    st = BS->LocateProtocol(&GUID_GOP, NULL, (void **)&gop);
    if (EFI_ERR(st)) {
        print("Orvix: no Graphics Output Protocol; "
              "booting to the text console\n");
        return;
    }

    asked = wanted_mode(image, &want_w, &want_h);

    /* The ceiling on how many pixels this machine can afford.
     *
     * Everything is composited into a 32-bit back buffer the same size
     * as the screen, so the cost of a mode is four bytes a pixel of
     * real memory -- on top of the kernel, the heap, and whatever an
     * application wants. A sixth of RAM for the back buffer leaves the
     * rest of the system comfortable, and on a 64 MB machine that is
     * still enough for 1920x1200.
     *
     * The absolute ceiling is 2560x1600. Past that a software
     * compositor is pushing more pixels than it can repaint at a
     * sensible rate, and a slow desktop is worse than a smaller one.
     */
    mib = usable_mib();
    if (!mib)
        mib = 64;			/* no answer: assume the minimum */
    budget_px = (mib / 6) * (1024 * 1024 / 4);
    if (budget_px > 2560u * 1600u)
        budget_px = 2560u * 1600u;
    if (budget_px < 1024u * 768u)
        budget_px = 1024u * 768u;	/* always allow the floor */

    print("Modes: ");

    for (m = 0; m < gop->mode->max_mode; m++) {
        u32 w, h, px;

        st = gop->QueryMode(gop, m, &isz, &info);
        if (EFI_ERR(st))
            continue;
        if (info->pixel_format == PixelBltOnly)
            continue;

        w = info->horizontal_resolution;
        h = info->vertical_resolution;
        if (w < 640 || h < 480)
            continue;

        print_dec(w); print("x"); print_dec(h); print(" ");

        /* An explicit request beats every rule below it, including
         * the memory budget: it was typed by someone who meant it. */
        if (asked && w == want_w && h == want_h) {
            best = m;
            best_px = 0xffffffff;
            continue;
        }
        if (best_px == 0xffffffff)
            continue;		/* already found what was asked for */

        if (!sane_aspect(w, h))
            continue;
        px = w * h;
        if (px > budget_px)
            continue;
        if (px > best_px) {
            best_px = px;
            best = m;
        }
    }
    print("\n");

    if (asked && best_px != 0xffffffff) {
        print("Orvix: ");
        print_dec(want_w); print("x"); print_dec(want_h);
        print(" is not offered by this firmware; choosing for you\n");
    }

    if (best != 0xffffffff && best != gop->mode->mode) {
        st = gop->SetMode(gop, best);
        if (EFI_ERR(st))
            print("Orvix: SetMode failed; using the current one\n");
    }

	info = gop->mode->info;
	bi->fb_addr  = (u32)gop->mode->framebuffer_base;
	bi->fb_width  = (u16)info->horizontal_resolution;
	bi->fb_height = (u16)info->vertical_resolution;
	bi->fb_bpp    = 32;
	bi->fb_pitch  = info->pixels_per_scan_line * 4;

	switch (info->pixel_format) {
	case PixelRedGreenBlueReserved8:
		bi->fb_rpos = 0;  bi->fb_gpos = 8;  bi->fb_bpos = 16;
		bi->fb_rsz = bi->fb_gsz = bi->fb_bsz = 8;
		break;
	case PixelBlueGreenRedReserved8:
		bi->fb_rpos = 16; bi->fb_gpos = 8;  bi->fb_bpos = 0;
		bi->fb_rsz = bi->fb_gsz = bi->fb_bsz = 8;
		break;
	case PixelBitMask:
		if (!mask_to_pos(info->pixel_information.r, &bi->fb_rpos,
				 &bi->fb_rsz) ||
		    !mask_to_pos(info->pixel_information.g, &bi->fb_gpos,
				 &bi->fb_gsz) ||
		    !mask_to_pos(info->pixel_information.b, &bi->fb_bpos,
				 &bi->fb_bsz)) {
			print("Orvix: unusable pixel masks; text console\n");
			bi->fb_addr = 0;
		}
		break;
	default:
		bi->fb_addr = 0;
		break;
	}

	/* A framebuffer above 4 GiB cannot be reached from 32-bit code. */
	if (gop->mode->framebuffer_base > 0xfffff000ull) {
		print("Orvix: framebuffer sits above 4 GiB; text console\n");
		bi->fb_addr = 0;
	}
}

/* Where the firmware describes the computer, for the battery. */
static u32 find_acpi(void)
{
	int k, i;
	u64 t;

	for (k = 0; k < 2; k++)
		for (t = 0; t < ST->table_count; t++) {
			u8 *a = (u8 *)&ST->tables[t].guid;
			u8 *b = (u8 *)&GUID_ACPI[k];

			for (i = 0; i < 16 && a[i] == b[i]; i++)
				;
			if (i == 16 && (u64)ST->tables[t].table < 0xfffff000ull)
				return (u32)(u64)ST->tables[t].table;
		}
	return 0;
}

/* ------------------------------------------------------------------ *
 * Memory map
 *
 * Translated into E820 entries so mem.c does not need to learn a second
 * format. Everything the firmware no longer needs after ExitBootServices
 * -- loader and boot-services memory -- is handed over as usable, which
 * is where most of the RAM on a UEFI machine actually is.
 * ------------------------------------------------------------------ */
static u32 build_e820(EFI_MEMORY_DESCRIPTOR *map, u64 map_size, u64 desc_size)
{
	struct e820_entry *out = (struct e820_entry *)(u64)E820_PHYS;
	u32 n = 0;
	u64 off;

	for (off = 0; off < map_size && n < E820_MAX; off += desc_size) {
		EFI_MEMORY_DESCRIPTOR *d =
			(EFI_MEMORY_DESCRIPTOR *)((u8 *)map + off);
		u32 type;

		switch (d->type) {
		case EfiConventionalMemory:
		case EfiBootServicesCode:
		case EfiBootServicesData:
		case EfiLoaderCode:
		case EfiLoaderData:
			type = E820_USABLE;
			break;
		case EfiACPIReclaimMemory:
			type = 3;
			break;
		case EfiACPIMemoryNVS:
			type = 4;
			break;
		default:
			type = 2;		/* reserved */
			break;
		}

		/* The kernel is 32-bit: anything it cannot address is noise. */
		if (d->physical_start >= 0x100000000ull)
			continue;

		out[n].base   = d->physical_start;
		out[n].length = d->pages * 4096;
		out[n].type   = type;
		out[n].attr   = 1;
		n++;
	}

	/* The first megabyte holds the handoff block, the E820 table and
	 * the trampoline. Say so, whatever the firmware claimed. */
	if (n < E820_MAX) {
		out[n].base   = 0;
		out[n].length = 0x10000;
		out[n].type   = 2;
		out[n].attr   = 1;
		n++;
	}
	return n;
}

/* ------------------------------------------------------------------ *
 * Entry
 * ------------------------------------------------------------------ */
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *systab)
{
	struct boot_info *bi = (struct boot_info *)(u64)BOOTINFO_PHYS;
	EFI_MEMORY_DESCRIPTOR *map = NULL;
	EFI_STATUS st;
	u64 ksize, map_size = 0, map_key = 0, desc_size = 0, pos;
	u32 desc_ver = 0;
	u8 *p;
	u32 i, tramp_len;

	ST = systab;
	BS = systab->boot_services;

	ST->con_out->ClearScreen(ST->con_out);
	print("Orvix OS - UEFI loader\n");
	print("Firmware: ");
	ST->con_out->OutputString(ST->con_out, ST->firmware_vendor);
	print("  revision ");
	print_hex(ST->firmware_revision);
	print("\n\n");

	/* Low memory for the handoff block, the memory map and the
	 * trampoline. Some firmware has this in use, hence the check. */
	pos = 0;
	st = BS->AllocatePages(AllocateAddress, EfiLoaderData, 16, &pos);
	if (EFI_ERR(st))
		print("Orvix: could not reserve low memory; continuing\n");

	/* Zero the handoff block before filling it: the firmware may have
	 * left anything in low memory. */
	p = (u8 *)bi;
	for (i = 0; i < sizeof(*bi); i++)
		p[i] = 0;

	print("Loading the kernel...");
	if (!load_slot(image, bi, &ksize))
		load_kernel(image, &ksize);
	print(" ");
	print_dec(ksize);
	print(bi->slot_lba ? " bytes from sector " : " bytes from a file");
	if (bi->slot_lba)
		print_dec(bi->slot_lba);
	print("\n");

	bi->magic          = BOOTINFO_MAGIC;
	bi->kernel_sectors = (u32)((ksize + 511) / 512);
	bi->boot_drive     = 0xff;	/* no INT 13h drive number here */
	bi->font_addr      = 0;		/* no VGA ROM font under UEFI */
	bi->loader         = BOOT_UEFI;

	bi->acpi = find_acpi();
	setup_gop(bi, image);
	if (bi->fb_addr) {
		print("Graphics: ");
		print_dec(bi->fb_width);
		print("x");
		print_dec(bi->fb_height);
		print(" at ");
		print_hex(bi->fb_addr);
		print("\n");
	}

	/* Copy the trampoline into low memory. It has to survive the
	 * switch out of long mode, and the loader image itself is above
	 * 4 GiB on some firmware. */
	tramp_len = (u32)((u8 *)enter_protected_end - (u8 *)enter_protected);
	p = (u8 *)(u64)TRAMP_PHYS;
	for (i = 0; i < tramp_len; i++)
		p[i] = ((u8 *)enter_protected)[i];

	/* ---- the point of no return ----
	 *
	 * GetMemoryMap has to be the last thing called before
	 * ExitBootServices, because any allocation invalidates the key --
	 * including the allocation GetMemoryMap itself needs. Hence the
	 * loop: ask, allocate, ask again, and if the key went stale
	 * between the call and the exit, go round once more.
	 */
	for (i = 0; i < 8; i++) {
		map_size = 0;
		st = BS->GetMemoryMap(&map_size, NULL, &map_key, &desc_size,
				      &desc_ver);
		if (st != EFI_BUFFER_TOO_SMALL && EFI_ERR(st))
			fatal("GetMemoryMap(sizing)", st);

		map_size += desc_size * 8;	/* room for the churn below */
		st = BS->AllocatePool(EfiLoaderData, map_size, (void **)&map);
		if (EFI_ERR(st))
			fatal("AllocatePool(memory map)", st);

		st = BS->GetMemoryMap(&map_size, map, &map_key, &desc_size,
				      &desc_ver);
		if (EFI_ERR(st)) {
			BS->FreePool(map);
			continue;
		}

		bi->mmap_count = build_e820(map, map_size, desc_size);
		bi->mmap_addr  = E820_PHYS;

		st = BS->ExitBootServices(image, map_key);
		if (!EFI_ERR(st))
			break;			/* firmware is ours now */
		BS->FreePool(map);
	}
	if (EFI_ERR(st))
		fatal("ExitBootServices", st);

	/* No console, no services, no going back. Walk the CPU out of
	 * long mode and into the 32-bit world the kernel lives in. */
	((void (*)(u64, u64))(u64)TRAMP_PHYS)((u64)KERNEL_PHYS,
					      (u64)BOOTINFO_PHYS);

	for (;;)
		__asm__ volatile("hlt");
}
