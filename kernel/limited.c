/* Orvix OS - the limited version
 *
 * What the website runs in a page: the real system, with some of its
 * applications kept for people who install it. Built with LIMITED=1, and
 * empty otherwise, so an ordinary Orvix has nothing here to get around.
 *
 * Settings has an Admin button at the end of every section, and the
 * password there opens the rest until the next restart. It is a wink and
 * not a lock: this file is public, and so is the password.
 */
#include "gui.h"

#ifdef LIMITED
static int full;

static const char *const kept[] = {
	"Browser", "Notepad", "Sheet", "Tones", "Snake", "Doom",
	"Packages", "Updates", "Monitor", "Disks", "Sectors",
	/* and the commands that would do the same from the terminal */
	"pkg", "update", "fetch", "doom", "sector", "disk", "format", NULL
};

int limited(void) { return !full; }

int kept_back(const char *name)
{
	int i;

	for (i = 0; !full && kept[i]; i++)
		if (strcmp(kept[i], name) == 0)
			return 1;
	return 0;
}

/* The page listens on the serial port, and points at its Install button. */
static void tell_page(const char *what, const char *name)
{
	serial_puts("[orvix] ");
	serial_puts(what);
	serial_puts(name);
	serial_putc('\n');
}

int kept_app(const char *name)
{
	struct window *w;

	if (!kept_back(name))
		return 0;
	tell_page("kept back: ", name);
	w = win_named("Full version only");
	if (w)
		win_close(w);		/* it is about something else now */
	app_alert("Full version only", name,
		  "Install Orvix to open this one. It is free.");
	return 1;
}

int kept_command(const char *name)
{
	if (!kept_back(name))
		return 0;
	tell_page("kept back: ", name);
	kprintf("%s: only in the full version. Install Orvix, it is free.\n",
		name);
	return 1;
}

int unlock(const char *word)
{
	static const char right[] = "unlimited";
	int i;

	/* A tablet's keyboard likes to start with a capital. */
	for (i = 0; right[i]; i++)
		if ((word[i] | 0x20) != right[i])
			return 0;
	if (word[i])
		return 0;
	full = 1;
	tell_page("full version", "");
	gui_invalidate();
	return 1;
}
#endif
