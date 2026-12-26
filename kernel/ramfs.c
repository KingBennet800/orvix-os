/* Orvix OS - the files, in memory
 *
 * This is the working copy. Every call that changes something marks the
 * volume dirty, and vol.c writes what changed back to the disk once the
 * changes stop coming -- so what you see here survives a reboot without
 * any of the applications having to think about storage.
 *
 * There is one list, and the name of a file in it is its whole path, like
 * "Pictures/cat.png", with no slash in front. A folder is on the list too,
 * so that one can be empty. Moving a folder is renaming all that is in it,
 * which with a list this short nobody notices.
 *
 * What is thrown away goes to a folder called Trash and remembers where it
 * was. That is only a name like any other: what makes it the trash is that
 * fs_trash() moves things there and fs_restore() moves them back.
 */
#include "include/orvix.h"

/* Each is allocated by itself, so a pointer to one is good for as long as
 * the file is there, whatever happens to the others. */
static struct fs_file **tab;
static int count;
static u32 ids;

/* Whoever has files open wants to know when one goes somewhere else. */
void (*fs_moved)(const char *from, const char *to);

/* Large ones come in whole pages, which are taken from all of memory; the
 * heap is only a corner of it. */
#define SMALL 32768u

static char *room_for(u32 n)
{
	return n > SMALL ? big_alloc(n) : kmalloc(n);
}

static void let_go(char *p, u32 cap)
{
	if (!p)
		return;
	if (cap > SMALL)
		big_free(p, cap);
	else
		kfree(p);
}

/* ------------------------------------------------------------------ *
 * Names
 * ------------------------------------------------------------------ */
const char *fs_base(const char *path)
{
	const char *p, *b = path;

	for (p = path; *p; p++)
		if (*p == '/')
			b = p + 1;
	return b;
}

/* "" for what is at the top. */
char *fs_parent(const char *path, char *out)
{
	int n = (int)(fs_base(path) - path);

	if (n)
		n--;
	memmove(out, path, (size_t)n);
	out[n] = '\0';
	return out;
}

/* Anywhere inside, at any depth; everything is inside "". */
int fs_under(const char *path, const char *dir)
{
	size_t n = strlen(dir);

	return !n || (strncmp(path, dir, n) == 0 && path[n] == '/');
}

/* Directly inside. */
int fs_in(const char *path, const char *dir)
{
	size_t n = strlen(dir);

	return fs_under(path, dir) && !strchr(path + n + (n > 0), '/');
}

int fs_in_trash(const char *path)
{
	return fs_under(path, FS_TRASH);
}

/* What the system keeps for itself, which is nothing to show by default. */
int fs_is_system(const char *path)
{
	static const char *const own[] = {
		"settings.conf", "update.conf", "pkg.state", "clock.state",
		"snake.score", "tones.seq", "motd.txt", "lock.conf",
	};
	u32 i;

	for (i = 0; i < sizeof(own) / sizeof(own[0]); i++)
		if (strcmp(path, own[i]) == 0)
			return 1;
	return path[0] == '.';
}

/* "a//b/./../c" is "a/c". `dir` is what a path that does not begin with a
 * slash is meant from. 0 if it is too long or has something in it that
 * nothing can be called. */
int fs_path(const char *dir, const char *path, char *out)
{
	char all[FS_NAME_MAX * 2];
	const char *p = all;
	int n = 0;

	if (strlen(dir) + strlen(path) + 2 > sizeof(all))
		return 0;
	snprintf(all, sizeof(all), "%s/%s", *path == '/' ? "" : dir, path);
	while (*p) {
		const char *e = p;
		int l;

		while (*e && *e != '/') {
			if ((u8)*e < ' ' || *e == 0x7f)
				return 0;
			e++;
		}
		l = (int)(e - p);
		if (l == 2 && p[0] == '.' && p[1] == '.') {
			while (n && out[n - 1] != '/')
				n--;
			if (n)
				n--;
		} else if (l && !(l == 1 && *p == '.')) {
			if (n + l + 2 > FS_NAME_MAX)
				return 0;
			if (n)
				out[n++] = '/';
			memcpy(out + n, p, (size_t)l);
			n += l;
		}
		p = *e ? e + 1 : e;
	}
	out[n] = '\0';
	return 1;
}

/* Is this something a file could be called, as it stands? */
static int good_path(const char *path)
{
	char b[FS_NAME_MAX];

	/* A little is kept back, for what a name needs more of in Trash. */
	return path[0] && fs_path("", path, b) && strcmp(b, path) == 0 &&
	       (strlen(path) <= FS_PATH_MAX || fs_in_trash(path));
}

/* ------------------------------------------------------------------ *
 * The list
 * ------------------------------------------------------------------ */
static int find(const char *path)
{
	int i;

	for (i = 0; i < count; i++)
		if (strcmp(tab[i]->name, path) == 0)
			return i;
	return -1;
}

struct fs_file *fs_find(const char *path)
{
	int i = find(path);

	return i < 0 || tab[i]->dir ? NULL : tab[i];
}

int fs_is_dir(const char *path)
{
	int i;

	if (!path[0])
		return 1;
	i = find(path);
	return i >= 0 && tab[i]->dir;
}

int fs_exists(const char *path)
{
	return !path[0] || find(path) >= 0;
}

static struct fs_file *add(const char *path, int dir)
{
	struct fs_file *f;

	if (!tab)
		tab = kmalloc(FS_MAX_FILES * sizeof(*tab));
	if (!tab || count >= FS_MAX_FILES)
		return NULL;
	f = kcalloc(1, sizeof(*f));
	if (!f)
		return NULL;
	strzcpy(f->name, path, sizeof(f->name));
	f->dir = dir;
	f->used = 1;
	f->id = ++ids;
	tab[count++] = f;
	return f;
}

static void drop(int i)
{
	let_go(tab[i]->data, tab[i]->cap);
	kfree(tab[i]);
	count--;
	memmove(&tab[i], &tab[i + 1], (size_t)(count - i) * sizeof(*tab));
}

/* A folder, and the ones it is in. 0, -1 there is no room for it or no such
 * name, -2 there is a file called that. */
int fs_mkdir(const char *path)
{
	char up[FS_NAME_MAX];
	int i;

	if (!path[0])
		return 0;
	i = find(path);
	if (i >= 0)
		return tab[i]->dir ? 0 : -2;
	if (!good_path(path))
		return -1;
	fs_parent(path, up);
	i = fs_mkdir(up);
	if (i)
		return i;
	if (!add(path, 1))
		return -1;
	vol_touch();
	return 0;
}

struct fs_file *fs_create(const char *path)
{
	char up[FS_NAME_MAX];
	int i = find(path);

	if (i >= 0)
		return tab[i]->dir ? NULL : tab[i];
	if (!good_path(path))
		return NULL;
	fs_parent(path, up);
	if (fs_mkdir(up))
		return NULL;
	return add(path, 0);
}

static void changed(struct fs_file *f)
{
	f->saved = 0;
	f->stamp = 0;
	vol_touch();
}

int fs_write(const char *path, const char *data, u32 len)
{
	int fresh = find(path) < 0;
	struct fs_file *f = fs_create(path);
	char *n;

	if (!f)
		return -1;
	/* A buffer it fits in is used again, unless most of it would be
	 * empty. */
	if (len + 1 > f->cap || f->cap / 4 > len + 1) {
		u32 cap = len + 1 < 64 ? 64 : len + 1;

		n = room_for(cap);
		if (!n) {
			if (fresh)
				drop(count - 1);
			return -1;
		}
		memcpy(n, data, len);
		let_go(f->data, f->cap);
		f->data = n;
		f->cap = cap;
	} else {
		memmove(f->data, data, len);
	}
	f->data[len] = '\0';
	f->size = len;
	changed(f);
	return (int)len;
}

int fs_append(const char *path, const char *data, u32 len)
{
	struct fs_file *f = fs_find(path);
	u32 need, cap;
	char *n;

	if (!f)
		return fs_write(path, data, len);
	need = f->size + len + 1;
	if (need > f->cap) {
		for (cap = f->cap; cap < need; )
			cap *= 2;
		n = room_for(cap);
		if (!n)
			return -1;
		memcpy(n, f->data, f->size);
		let_go(f->data, f->cap);
		f->data = n;
		f->cap = cap;
	}
	memcpy(f->data + f->size, data, len);
	f->size += len;
	f->data[f->size] = '\0';
	changed(f);
	return (int)len;
}

/* For good, and a folder with all that is in it. */
int fs_delete(const char *path)
{
	int i = path[0] ? find(path) : -1;

	if (i < 0)
		return -1;
	if (tab[i]->dir) {
		int k;

		for (k = count - 1; k >= 0; k--)
			if (fs_under(tab[k]->name, path))
				drop(k);
		i = find(path);
	}
	drop(i);
	vol_touch();
	return 0;
}

/* A file, or a folder with all that is in it. 0; -1 there is no such file;
 * -2 the new name is taken or is no name; -3 it would be too long for
 * something in there; -4 a folder cannot go inside itself. */
int fs_rename(const char *from, const char *to)
{
	char up[FS_NAME_MAX], old[FS_NAME_MAX];
	int i = from[0] ? find(from) : -1, r;
	size_t a = strlen(from), b = strlen(to), most;

	if (i < 0)
		return -1;
	if (fs_exists(to) || !good_path(to))
		return -2;
	if (tab[i]->dir && fs_under(to, from))
		return -4;
	most = fs_in_trash(to) ? FS_NAME_MAX - 1 : FS_PATH_MAX;
	strzcpy(old, from, sizeof(old));	/* it may be the entry's own */
	for (r = 0; r < count; r++)
		if (fs_under(tab[r]->name, old) &&
		    strlen(tab[r]->name) - a + b > most)
			return -3;
	fs_parent(to, up);
	if (fs_mkdir(up))
		return -2;
	if (tab[i]->dir)
		for (r = 0; r < count; r++)
			if (fs_under(tab[r]->name, old)) {
				char *n = tab[r]->name;

				memmove(n + b, n + a, strlen(n + a) + 1);
				memcpy(n, to, b);
			}
	strcpy(tab[i]->name, to);
	vol_touch();
	if (fs_moved)
		fs_moved(old, to);
	return 0;
}

/* `path` was `from` or somewhere in it, and now that is `to`. 1 if so. */
int fs_follow(char *path, const char *from, const char *to)
{
	size_t a = strlen(from), b = strlen(to), n = strlen(path);

	if ((strcmp(path, from) && !fs_under(path, from)) ||
	    n - a + b >= FS_NAME_MAX)
		return 0;
	memmove(path + b, path + a, n - a + 1);
	memcpy(path, to, b);
	return 1;
}

/* If the name is taken, the next one like it: "a.txt", "a-2.txt". */
void fs_free_name(char *path)
{
	char stem[FS_NAME_MAX], end[FS_NAME_MAX];
	int n = (int)strlen(path), dot, i;

	if (!fs_exists(path))
		return;
	for (dot = n - 1; dot > 0 && path[dot] != '.' && path[dot] != '/';
	     dot--)
		;
	if (dot <= 0 || path[dot] == '/' || path[dot - 1] == '/')
		dot = n;
	strcpy(end, path + dot);
	strzcpy(stem, path, (size_t)dot + 1);
	/* It has to stay short enough to be a name. */
	while (dot + 5 + (int)strlen(end) > FS_NAME_MAX - 1)
		stem[--dot] = '\0';
	for (i = 2; i < FS_MAX_FILES + 2; i++) {
		snprintf(path, FS_NAME_MAX, "%s-%d%s", stem, i, end);
		if (!fs_exists(path))
			return;
	}
}

/* ------------------------------------------------------------------ *
 * Trash
 * ------------------------------------------------------------------ */
/* For vol.c, which knows from the disk. */
void fs_from(const char *path, const char *from)
{
	int i = find(path);

	if (i >= 0)
		strzcpy(tab[i]->from, from, sizeof(tab[i]->from));
}

int fs_trash(const char *path)
{
	char to[FS_NAME_MAX], was[FS_NAME_MAX];
	int i = path[0] ? find(path) : -1, r;

	if (i < 0 || strcmp(path, FS_TRASH) == 0)
		return -1;
	if (fs_in_trash(path))
		return fs_delete(path);
	strcpy(was, path);
	snprintf(to, sizeof(to), FS_TRASH "/%s", fs_base(path));
	fs_free_name(to);
	r = fs_rename(was, to);
	if (r == 0) {
		i = find(to);
		strcpy(tab[i]->from, was);
	}
	return r;
}

/* Back to where it was, or beside what is there now. `to`, if it is not
 * NULL, says where that is. */
int fs_restore(const char *path, char *to)
{
	int i = path[0] ? find(path) : -1, r;
	char b[FS_NAME_MAX];

	if (i < 0 || !fs_in_trash(path))
		return -1;
	strcpy(b, tab[i]->from[0] ? tab[i]->from : fs_base(path));
	fs_free_name(b);
	r = fs_rename(path, b);
	if (r == -2) {			/* its folder is a file by now */
		strcpy(b, fs_base(path));
		fs_free_name(b);
		r = fs_rename(path, b);
	}
	if (r)
		return r;
	tab[find(b)]->from[0] = '\0';
	if (to)
		strcpy(to, b);
	return 0;
}

void fs_empty_trash(void)
{
	int i, n = count;

	for (i = count - 1; i >= 0; i--)
		if (fs_in_trash(tab[i]->name))
			drop(i);
	if (count != n)
		vol_touch();
}

int fs_trash_count(void)
{
	int i, n = 0;

	for (i = 0; i < count; i++)
		n += fs_in(tab[i]->name, FS_TRASH);
	return n;
}

/* In the order they are shown: folders, then files, by name. */
int fs_before(const struct fs_file *a, const struct fs_file *b)
{
	int c;

	if (a->dir != b->dir)
		return a->dir;
	c = strcasecmp(fs_base(a->name), fs_base(b->name));
	return c ? c < 0 : strcmp(a->name, b->name) < 0;
}

int fs_full(void)
{
	return count >= FS_MAX_FILES;
}

int fs_count(void)
{
	return count;
}

struct fs_file *fs_at(int i)
{
	return i >= 0 && i < count ? tab[i] : NULL;
}

/* All of it out of memory, and nothing on the disk the worse for it. */
void fs_clear(void)
{
	while (count)
		drop(count - 1);
}

/* The folders there are to begin with. Whoever throws one away has it
 * gone: this is for a new volume, or one from before there were any. */
void fs_home(void)
{
	fs_mkdir("Documents");
	fs_mkdir("Pictures");
	fs_mkdir("Downloads");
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
		"the disk or USB stick Orvix started from. Changes are\n"
		"written back automatically about a second after you stop\n"
		"making them, so anything you save is still here next boot.\n"
		"\n"
		"Try:  mkdir Ideas\n"
		"      write Ideas/first.txt hello world\n"
		"      cat Ideas/first.txt\n"
		"      df        how full the volume is\n"
		"      sync      write it out right now\n";

	fs_clear();
	fs_write("motd.txt", motd, (u32)(sizeof(motd) - 1));
	fs_write("readme.txt", readme, (u32)(sizeof(readme) - 1));
}
