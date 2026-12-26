/* Orvix OS - USB HID boot protocol
 *
 * Shared by every host controller driver. The whole point of the boot
 * protocol is that the report layout is fixed by the specification, so
 * there is no report descriptor to parse: a keyboard sends eight bytes,
 * a mouse sends three or four. A tablet or a touch screen has no boot
 * protocol, and for those the descriptor is read, but only as far as it
 * takes to find the pointer in it.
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

#define HID_SLOTS 28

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
 * USB keyboard publishes the set-1 codes a PS/2 one would, and a game
 * never learns there are two kinds. Modifiers are not in this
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

		key = u == 0x46 ? KEY_ALT | 'p' : hid_special(u);	/* PrtSc */
		if (key == KEY_DELETE && ctrl && alt) {
			key = KEY_CAD;
		} else if (key && alt) {
			/* The arrows carry the Alt flag too, so the desktop
			 * can claim Alt-Left from a USB keyboard exactly as
			 * it does from a PS/2 one. */
			key |= KEY_ALT | (ctrl ? KEY_CTRL : 0) |
			       (shift ? KEY_SHIFT : 0);
		} else if (key && shift) {
			key |= KEY_SHIFT;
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
				key |= KEY_ALT | (ctrl ? KEY_CTRL : 0);
			} else if (ctrl && key >= 'a' && key <= 'z')
				key = key - 'a' + 1;
			else if (ctrl && key >= 'A' && key <= 'Z')
				key = key - 'A' + 1;
		}
		if (key)
			kbd_inject(key);
	}

	hid_raw(r, prev[idx], mods, prev_mods[idx]);

	for (i = 2; i < 8; i++)
		if (r[i] > 1)
			kbd_logo_off();
	if ((mods ^ prev_mods[idx]) & 0x88)
		kbd_logo((mods & 0x88) != 0);
	if (mods & 0x77)
		kbd_logo_off();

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

/* ------------------------------------------------------------------ *
 * Reports that describe themselves
 * ------------------------------------------------------------------ */
struct field {
	u16 at;				/* bits from the start of the report */
	u8  bits;			/* 0 when there is none */
	s32 min, max;
};

static struct layout {
	u8 id;				/* 0 when reports have none */
	u8 absolute, buttons;
	struct field x, y, wheel;
	u16 button_at;
} layout[HID_SLOTS];

int usbhid_describe(int slot, const u8 *d, int len)
{
	struct layout *l = &layout[slot];
	u32 page = 0, size = 0, count = 0, id = 0, at = 0;
	u32 use[8], nuse = 0, low = 0;
	s32 min = 0, max = 0;
	int i = 0, k;

	if (slot < 0 || slot >= HID_SLOTS)
		return 0;
	memset(l, 0, sizeof(*l));
	while (i < len) {
		int n = d[i] & 3, tag = d[i] & 0xfc;
		u32 v = 0;
		s32 sv;

		if (n == 3)
			n = 4;
		if (d[i] == 0xfe || i + 1 + n > len)
			break;		/* a long item: nothing uses them */
		for (k = 0; k < n; k++)
			v |= (u32)d[i + 1 + k] << (8 * k);
		sv = n == 1 ? (s8)v : n == 2 ? (s16)v : (s32)v;
		i += 1 + n;

		switch (tag) {
		case 0x04: page = v; break;
		case 0x14: min = sv; break;
		case 0x24: max = sv < min ? (s32)v : sv; break;
		case 0x74: size = v; break;
		case 0x94: count = v; break;
		case 0x84:
			/* A second kind of report. If the pointer was in
			 * the first, that is all there is to know. */
			if (l->x.bits && l->y.bits)
				i = len;
			id = v;
			at = 8;
			memset(l, 0, l->x.bits && l->y.bits ? 0 : sizeof(*l));
			break;
		case 0x08:
			if (nuse < 8)
				use[nuse++] = n == 4 ? v : page << 16 | v;
			break;
		case 0x18: low = n == 4 ? v : page << 16 | v; break;
		case 0x80:				/* input */
			if (size > 32 || count > 512 || at > 4096)
				return 0;
			if (!(v & 1) && page == 9 && !l->buttons) {
				l->button_at = (u16)at;
				l->buttons = (u8)(count > 3 ? 3 : count);
				if (size != 1)
					l->buttons = 1;
			}
			for (k = 0; !(v & 1) && k < (int)count; k++) {
				u32 u = !nuse ? low + (u32)k :
					use[k < (int)nuse ? k : (int)nuse - 1];
				struct field *f = u == 0x10030 ? &l->x :
						  u == 0x10031 ? &l->y :
						  u == 0x10038 ? &l->wheel :
						  NULL;

				if (u == 0xd0042 && !l->buttons) {
					/* A finger on the glass. */
					l->button_at = (u16)(at + (u32)k *
							     size);
					l->buttons = 1;
				}
				if (!f || f->bits)
					continue;
				f->at = (u16)(at + (u32)k * size);
				f->bits = (u8)size;
				f->min = min;
				f->max = max;
				if (f == &l->x) {
					l->absolute = !(v & 4);
					l->id = (u8)id;
				}
			}
			at += size * count;
			/* fall through */
		case 0x90: case 0xb0: case 0xa0: case 0xc0:
			nuse = 0;
			low = 0;
			break;
		}
	}
	if (!l->x.bits || !l->y.bits ||
	    (l->absolute && (l->x.max <= l->x.min || l->y.max <= l->y.min))) {
		memset(l, 0, sizeof(*l));
		return 0;
	}
	return l->absolute ? HID_TABLET : 2;
}

static s32 bits_at(const u8 *r, int len, const struct field *f)
{
	u32 v = 0;
	int i;

	for (i = 0; i < f->bits; i++) {
		int b = f->at + i;

		if (b / 8 < len && (r[b / 8] >> (b & 7) & 1))
			v |= 1u << i;
	}
	/* Signed, if it can be less than nothing. */
	if (f->min < 0 && f->bits < 32 && f->bits && (v >> (f->bits - 1) & 1))
		v |= ~0u << f->bits;
	return (s32)v;
}

/* Where in its range, in 65536ths. */
static int part_of(s32 v, const struct field *f)
{
	u32 range = (u32)f->max - (u32)f->min, in;

	if (v < f->min)
		v = f->min;
	if (v > f->max)
		v = f->max;
	in = (u32)v - (u32)f->min;
	while (range > 0xffff) {
		range >>= 1;
		in >>= 1;
	}
	in = in * 65535 / range;
	return (int)(in > 65535 ? 65535 : in);
}

static void hid_pointer(const struct layout *l, const u8 *r, int len)
{
	struct field b = { l->button_at, l->buttons, 0, 0 };
	u8 btn = (u8)bits_at(r, len, &b);
	s32 x, y, z = 0;

	/* All of it or none: half a position is somewhere else. */
	if ((l->id && r[0] != l->id) || l->x.at + l->x.bits > len * 8 ||
	    l->y.at + l->y.bits > len * 8)
		return;
	x = bits_at(r, len, &l->x);
	y = bits_at(r, len, &l->y);
	if (l->wheel.bits)
		z = bits_at(r, len, &l->wheel);
	if (l->absolute)
		mouse_place(part_of(x, &l->x), part_of(y, &l->y), btn, z);
	else
		mouse_inject(x, y, btn, z);
}

int usbhid_report(int slot, int proto, const u8 *buf, int len)
{
	if (slot >= 0 && slot < HID_SLOTS && layout[slot].x.bits) {
		hid_pointer(&layout[slot], buf, len);
		return proto;
	}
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

/* Whatever was here has been pulled out: it lets go of its keys, and what
 * comes next may be something else. */
void usbhid_forget(int slot)
{
	static const u8 nothing[8];

	if (slot < 0 || slot >= HID_SLOTS)
		return;
	hid_keyboard(slot, nothing, 8);
	memset(&layout[slot], 0, sizeof(layout[slot]));
}

/* ------------------------------------------------------------------ *
 * The poll
 *
 * One call for every caller, so the idle paths do not have to know
 * which controller this machine turned out to have. All of them are
 * cheap when absent: each returns immediately if it found nothing.
 * ------------------------------------------------------------------ */
void usb_poll(void)
{
	xhci_poll();
	ehci_poll();
	uhci_poll();
}
