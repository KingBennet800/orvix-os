/* Orvix OS - USB HID boot protocol
 *
 * Shared by every host controller driver. The whole point of the boot
 * protocol is that the report layout is fixed by the specification, so
 * there is no report descriptor to parse: a keyboard sends eight bytes,
 * a mouse sends three or four.
 *
 * This used to live inside xhci.c, which was fine while xHCI was the
 * only controller Orvix could drive. It is here now so that the EHCI
 * driver produces identical keystrokes from identical reports -- the
 * two controllers differ in how bytes arrive, and in nothing after
 * that.
 *
 * `slot` is any small stable index the caller uses to tell its own
 * devices apart; this file keeps the previous report per slot so it can
 * take the difference and find the edges.
 */
#include "include/orvix.h"

#define HID_SLOTS 16

/* HID usage ID -> the character the PS/2 driver would have produced.
 * Index is the usage code; two columns, unshifted and shifted. */
static const char hid_ascii[2][104] = {
	{
	  0, 0, 0, 0, 'a','b','c','d','e','f','g','h','i','j','k','l',
	  'm','n','o','p','q','r','s','t','u','v','w','x','y','z',
	  '1','2','3','4','5','6','7','8','9','0',
	  '\n', 27, '\b', '\t', ' ', '-','=','[',']','\\','#',';','\'',
	  '`', ',','.','/', 0,
	  0,0,0,0,0,0,0,0,0,0,0,0,		/* F1-F12 */
	  0,0,0, 0,0,0, 0,0,0,0,		/* print..arrows handled below */
	  0, '/','*','-','+','\n',
	  '1','2','3','4','5','6','7','8','9','0','.'
	},
	{
	  0, 0, 0, 0, 'A','B','C','D','E','F','G','H','I','J','K','L',
	  'M','N','O','P','Q','R','S','T','U','V','W','X','Y','Z',
	  '!','@','#','$','%','^','&','*','(',')',
	  '\n', 27, '\b', '\t', ' ', '_','+','{','}','|','~',':','"',
	  '~', '<','>','?', 0,
	  0,0,0,0,0,0,0,0,0,0,0,0,
	  0,0,0, 0,0,0, 0,0,0,0,
	  0, '/','*','-','+','\n',
	  '1','2','3','4','5','6','7','8','9','0','.'
	}
};

static int hid_special(u8 usage)
{
	switch (usage) {
	case 0x4a: return KEY_HOME;
	case 0x4b: return KEY_PGUP;
	case 0x4c: return KEY_DELETE;
	case 0x4d: return KEY_END;
	case 0x4e: return KEY_PGDN;
	case 0x4f: return KEY_RIGHT;
	case 0x50: return KEY_LEFT;
	case 0x51: return KEY_DOWN;
	case 0x52: return KEY_UP;
	default:   return 0;
	}
}

/* HID usage -> PS/2 set-1 scancode.
 *
 * The ASCII path above already hides which keyboard a keystroke came
 * from. The raw path has to do the same for the other consumer, so a
 * USB keyboard publishes the set-1 codes a PS/2 one would, and the Doom
 * port never learns there are two kinds. Modifiers are not in this
 * table: they arrive in the report's first byte, not its key array. */
static const u8 hid_set1[0x68] = {
	[0x04] = 0x1e, [0x05] = 0x30, [0x06] = 0x2e, [0x07] = 0x20,
	[0x08] = 0x12, [0x09] = 0x21, [0x0a] = 0x22, [0x0b] = 0x23,
	[0x0c] = 0x17, [0x0d] = 0x24, [0x0e] = 0x25, [0x0f] = 0x26,
	[0x10] = 0x32, [0x11] = 0x31, [0x12] = 0x18, [0x13] = 0x19,
	[0x14] = 0x10, [0x15] = 0x13, [0x16] = 0x1f, [0x17] = 0x14,
	[0x18] = 0x16, [0x19] = 0x2f, [0x1a] = 0x11, [0x1b] = 0x2d,
	[0x1c] = 0x15, [0x1d] = 0x2c,
	[0x1e] = 0x02, [0x1f] = 0x03, [0x20] = 0x04, [0x21] = 0x05,
	[0x22] = 0x06, [0x23] = 0x07, [0x24] = 0x08, [0x25] = 0x09,
	[0x26] = 0x0a, [0x27] = 0x0b,
	[0x28] = 0x1c, [0x29] = 0x01, [0x2a] = 0x0e, [0x2b] = 0x0f,
	[0x2c] = 0x39, [0x2d] = 0x0c, [0x2e] = 0x0d, [0x2f] = 0x1a,
	[0x30] = 0x1b, [0x31] = 0x2b, [0x33] = 0x27, [0x34] = 0x28,
	[0x35] = 0x29, [0x36] = 0x33, [0x37] = 0x34, [0x38] = 0x35,
	[0x39] = 0x3a,
	[0x3a] = 0x3b, [0x3b] = 0x3c, [0x3c] = 0x3d, [0x3d] = 0x3e,
	[0x3e] = 0x3f, [0x3f] = 0x40, [0x40] = 0x41, [0x41] = 0x42,
	[0x42] = 0x43, [0x43] = 0x44, [0x44] = 0x57, [0x45] = 0x58,
	[0x49] = 0x52, [0x4a] = 0x47, [0x4b] = 0x49, [0x4c] = 0x53,
	[0x4d] = 0x4f, [0x4e] = 0x51, [0x4f] = 0x4d, [0x50] = 0x4b,
	[0x51] = 0x50, [0x52] = 0x48,
};

/* The modifier byte, bit by bit, in the same set-1 encoding. */
static const u8 mod_set1[8] = {
	0x1d, 0x2a, 0x38, 0x5b,		/* left  ctrl shift alt gui */
	0x1d, 0x36, 0x38, 0x5c,		/* right ctrl shift alt gui */
};

static void hid_raw(const u8 *r, const u8 *prev, u8 mods, u8 pmods)
{
	int i, j;

	/* Modifiers first: both edges, taken from the bitmask. */
	for (i = 0; i < 8; i++) {
		u8 bit = (u8)(1u << i);

		if ((mods & bit) && !(pmods & bit))
			kbd_raw_inject(mod_set1[i]);
		else if (!(mods & bit) && (pmods & bit))
			kbd_raw_inject(mod_set1[i] | 0x80);
	}

	for (i = 2; i < 8; i++) {	/* newly pressed */
		u8 u = r[i];
		int fresh = 1;

		if (!u || u == 1 || u >= 0x68)
			continue;
		for (j = 0; j < 6; j++)
			if (prev[j] == u)
				fresh = 0;
		if (fresh && hid_set1[u])
			kbd_raw_inject(hid_set1[u]);
	}
	for (i = 0; i < 6; i++) {	/* newly released */
		u8 u = prev[i];
		int gone = 1;

		if (!u || u == 1 || u >= 0x68)
			continue;
		for (j = 2; j < 8; j++)
			if (r[j] == u)
				gone = 0;
		if (gone && hid_set1[u])
			kbd_raw_inject(hid_set1[u] | 0x80);
	}
}

static void hid_keyboard(int slot, const u8 *r, int len)
{
	/* A boot keyboard reports the set of keys currently held, not
	 * transitions, so the previous report is kept and the difference
	 * taken: anything newly present is a press. */
	static u8 prev[HID_SLOTS][6];
	static u8 prev_mods[HID_SLOTS];
	int idx = slot;
	u8 mods = r[0];
	int shift = (mods & 0x22) != 0;
	int ctrl  = (mods & 0x11) != 0;
	int alt   = (mods & 0x44) != 0;
	int i, j;

	if (len < 8 || idx < 0 || idx >= HID_SLOTS)
		return;

	/* prev[] starts zeroed, which is already the right baseline: no
	 * keys held. A key that genuinely was held down as the machine
	 * started therefore types once, which is what the PS/2 path does
	 * too. */
	for (i = 2; i < 8; i++) {
		u8 u = r[i];
		int fresh = 1;
		int key;

		if (!u || u == 1)		/* empty, or rollover error */
			continue;

		for (j = 0; j < 6; j++)
			if (prev[idx][j] == u)
				fresh = 0;
		if (!fresh)
			continue;

		key = hid_special(u);
		if (key == KEY_DELETE && ctrl && alt) {
			key = KEY_CAD;
		} else if (key && alt) {
			/* The arrows carry the Alt flag too, so the desktop
			 * can claim Alt-Left from a USB keyboard exactly as
			 * it does from a PS/2 one. */
			key |= KEY_ALT;
		} else if (!key && u < 104) {
			int col = shift ^ (kbd_caps() && u >= 4 && u <= 29);

			key = (u8)hid_ascii[col][u];
			/* Alt flags a system shortcut; Ctrl-A is 1 and
			 * Ctrl-Z is 26. Both conventions match the PS/2
			 * path exactly, which is the whole point of
			 * translating here rather than downstream. */
			if (alt && key) {
				if (key >= 'A' && key <= 'Z')
					key = key - 'A' + 'a';
				key |= KEY_ALT;
			} else if (ctrl && key >= 'a' && key <= 'z')
				key = key - 'a' + 1;
			else if (ctrl && key >= 'A' && key <= 'Z')
				key = key - 'A' + 1;
		}
		if (key)
			kbd_inject(key);
	}

	hid_raw(r, prev[idx], mods, prev_mods[idx]);

	for (i = 0; i < 6; i++)
		prev[idx][i] = r[i + 2];
	prev_mods[idx] = mods;
}

static void hid_mouse(const u8 *r, int len)
{
	int dx, dy, dz = 0;

	if (len < 3)
		return;

	dx = (s8)r[1];
	dy = (s8)r[2];
	if (len >= 4)
		dz = (s8)r[3];

	mouse_inject(dx, dy, (u8)(r[0] & 7), dz);
}

int usbhid_report(int slot, int proto, const u8 *buf, int len)
{
	/* A device that declared itself is taken at its word. One that
	 * did not is judged by its reports: the boot keyboard report is
	 * eight bytes of modifiers and keycodes, the boot mouse report
	 * is three or four of buttons and deltas. Nothing else uses
	 * those shapes. */
	if (proto == 0)
		proto = (len >= 8) ? 1 : 2;

	if (proto == 1)
		hid_keyboard(slot, buf, len);
	else if (proto == 2)
		hid_mouse(buf, len);
	return proto;
}

/* ------------------------------------------------------------------ *
 * The poll
 *
 * One call for every caller, so the idle paths do not have to know
 * which controller this machine turned out to have. Both drivers are
 * cheap when absent: each returns immediately if it found nothing.
 * ------------------------------------------------------------------ */
void usb_poll(void)
{
	xhci_poll();
	ehci_poll();
}
