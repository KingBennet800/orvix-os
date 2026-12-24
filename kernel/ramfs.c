/* Orvix OS - flat in-memory filesystem
 *
 * No directories: a single namespace of files held in the kernel heap.
 * This is the working copy. Every call that changes a file marks the
 * volume dirty, and vol.c writes the whole set back to the disk once the
 * changes stop coming -- so what you see here survives a reboot without
 * any of the applications having to think about storage.
 */
#include "include/orvix.h"

static struct fs_file files[FS_MAX_FILES];

static int grow(struct fs_file *f, u32 need)
{
	u32 cap = f->cap ? f->cap : 64;
	char *n;

	if (need <= f->cap)
		return 0;
	while (cap < need)
		cap *= 2;

	n = kmalloc(cap);
	if (!n)
		return -1;
	if (f->data) {
		memcpy(n, f->data, f->size);
		kfree(f->data);
	}
	f->data = n;
	f->cap  = cap;
	return 0;
}

struct fs_file *fs_find(const char *name)
{
	int i;

	for (i = 0; i < FS_MAX_FILES; i++)
		if (files[i].used && strcmp(files[i].name, name) == 0)
			return &files[i];
	return NULL;
}

struct fs_file *fs_create(const char *name)
{
	struct fs_file *f = fs_find(name);
	int i;

	if (f)
		return f;
	if (!name[0])
		return NULL;

	for (i = 0; i < FS_MAX_FILES; i++) {
		if (files[i].used)
			continue;
		f = &files[i];
		memset(f, 0, sizeof(*f));
		strzcpy(f->name, name, FS_NAME_MAX);
		f->used = 1;
		return f;
	}
	return NULL;
}

int fs_write(const char *name, const char *data, u32 len)
{
	struct fs_file *f = fs_create(name);

	if (!f)
		return -1;
	if (grow(f, len + 1) < 0)
		return -1;
	memcpy(f->data, data, len);
	f->data[len] = '\0';
	f->size = len;
	vol_touch();
	return (int)len;
}

int fs_append(const char *name, const char *data, u32 len)
{
	struct fs_file *f = fs_create(name);

	if (!f)
		return -1;
	if (grow(f, f->size + len + 1) < 0)
		return -1;
	memcpy(f->data + f->size, data, len);
	f->size += len;
	f->data[f->size] = '\0';
	vol_touch();
	return (int)len;
}

int fs_delete(const char *name)
{
	struct fs_file *f = fs_find(name);

	if (!f)
		return -1;
	if (f->data)
		kfree(f->data);
	memset(f, 0, sizeof(*f));
	vol_touch();
	return 0;
}

/* -1 no such file, -2 the new name is taken or is no name. */
int fs_rename(const char *from, const char *to)
{
	struct fs_file *f = fs_find(from);

	if (!f)
		return -1;
	if (!to[0] || strlen(to) >= FS_NAME_MAX || fs_find(to))
		return -2;
	strzcpy(f->name, to, FS_NAME_MAX);
	vol_touch();
	return 0;
}

int fs_full(void)
{
	return fs_count() >= FS_MAX_FILES;
}

int fs_count(void)
{
	int i, n = 0;

	for (i = 0; i < FS_MAX_FILES; i++)
		if (files[i].used)
			n++;
	return n;
}

struct fs_file *fs_at(int idx)
{
	int i, n = 0;

	for (i = 0; i < FS_MAX_FILES; i++) {
		if (!files[i].used)
			continue;
		if (n == idx)
			return &files[i];
		n++;
	}
	return NULL;
}

void ramfs_init(void)
{
	static const char motd[] =
		"Welcome to Orvix OS.\n"
		"\n"
		"This is a 32-bit protected-mode operating system written from\n"
		"scratch: a custom BIOS bootloader, its own GDT/IDT, an 8259 PIC\n"
		"remap, a PIT timer, a PS/2 keyboard driver, a physical frame\n"
		"allocator and this shell.\n"
		"\n"
		"Type 'help' to see what it can do, or 'df' to see the\n"
		"volume your files are kept on.\n";

	static const char readme[] =
		"Orvix OS " ORVIX_VERSION " (" ORVIX_CODENAME ")\n"
		"\n"
		"Files are kept on the Orvix Volume, a filesystem laid down on\n"
		"the boot disk past the end of the kernel image. Changes are\n"
		"written back automatically about a second after you stop\n"
		"making them, so anything you save is still here next boot.\n"
		"\n"
		"Try:  write notes.txt hello world\n"
		"      cat notes.txt\n"
		"      df        how full the volume is\n"
		"      sync      write it out right now\n";

	memset(files, 0, sizeof(files));
	fs_write("motd.txt", motd, (u32)(sizeof(motd) - 1));
	fs_write("readme.txt", readme, (u32)(sizeof(readme) - 1));
}
