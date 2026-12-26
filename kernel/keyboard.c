/* Orvix OS - PS/2 keyboard driver (scancode set 1) on IRQ1 */
#include "include/orvix.h"

#define KBD_DATA   0x60
#define KBD_STATUS 0x64

#define BUF_SIZE 128

static int  buf[BUF_SIZE];
static volatile u32 head, tail;

/* A second, parallel queue carrying untranslated set-1 scancodes.
 *
 * A game wants to know when a key goes down and when it comes up: holding
 * one is a state, not a stream of repeats. The cooked queue above cannot
 * say either -- it has no releases in it at all -- so both drivers publish
 * raw codes here as well. The desktop empties both, and gives a window what
 * it asked for. */
static u8   rawbuf[BUF_SIZE];
static volatile u32 rawhead, rawtail;

static void push_key(int k);
static int shifted, ctrled;		/* KEY_SHIFT, from the last key read */
static int shift, ctrl, alt, caps, num, scroll, extended;
static volatile int leds_dirty;

/* The key with a logo on it, pressed and let go again with nothing in
 * between, opens the Start menu. Held for long, or with another key, it was
 * meant for the machine this one may be running inside. */
static u32 logo_since;

void kbd_logo(int down)
{
	if (down) {
		logo_since = timer_ms() | 1;
		return;
	}
	if (logo_since && timer_ms() - logo_since < 600)
		push_key(KEY_ALT | ' ');
	logo_since = 0;
}

void kbd_logo_off(void) { logo_since = 0; }

static const char map_lower[0x60] = {
	0,   27, '1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
	'q','w','e','r','t','y','u','i','o','p','[',']','\n', 0,
	'a','s','d','f','g','h','j','k','l',';','\'','`', 0, '\\',
	'z','x','c','v','b','n','m',',','.','/', 0, '*', 0, ' ', 0,
	0,0,0,0,0,0,0,0,0,0,			/* F1-F10 */
	0, 0,
	'7','8','9','-','4','5','6','+','1','2','3','0','.',
	0, 0, 0, 0, 0
};

static const char map_upper[0x60] = {
	0,   27, '!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
	'Q','W','E','R','T','Y','U','I','O','P','{','}','\n', 0,
	'A','S','D','F','G','H','J','K','L',':','"','~', 0, '|',
	'Z','X','C','V','B','N','M','<','>','?', 0, '*', 0, ' ', 0,
	0,0,0,0,0,0,0,0,0,0,
	0, 0,
	'7','8','9','-','4','5','6','+','1','2','3','0','.',
	0, 0, 0, 0, 0
};

static void push_key(int k)
{
	u32 next = (head + 1) % BUF_SIZE;

	if (next != tail) {		/* drop on overflow rather than wrap */
		buf[head] = k;
		head = next;
	}
}

/* A key from somewhere other than the 8042.
 *
 * The USB HID driver translates its own scancodes into exactly what the
 * PS/2 path produces -- an ASCII byte or a KEY_* constant -- and hands
 * it over here, so nothing downstream has to know which keyboard a
 * keystroke came from, or that there are two. */
void kbd_inject(int key)
{
	if (key)
		push_key(key);
}

/* A raw set-1 scancode, release bit and all. The USB driver maps its HID
 * usages onto these so a USB keyboard is indistinguishable from a PS/2
 * one here too -- see hid_set1[] in usbhid.c. */
void kbd_raw_inject(u8 sc)
{
	u32 next = (rawhead + 1) % BUF_SIZE;

	if (next != rawtail) {
		rawbuf[rawhead] = sc;
		rawhead = next;
	}
}

/* 0 when there is nothing waiting. A scancode of 0 is not a key, so it
 * is safe as the empty answer. */
static int raw_poll(void)
{
	u8 sc;

	if (rawtail == rawhead)
		return 0;
	sc = rawbuf[rawtail];
	rawtail = (rawtail + 1) % BUF_SIZE;
	return sc;
}

/* The next key that went down or came up, by what is printed on it, or 0
 * for none. One that is held down is told of once. */
int kbd_press(int *down)
{
	static u8 held[16];
	static int prefix;
	int sc;

	while ((sc = raw_poll()) != 0) {
		int ext = prefix, k = 0, up = sc & 0x80;

		prefix = sc == 0xe0;
		if (prefix || sc == 0xe1)
			continue;
		sc &= 0x7f;
		/* Keyboards wrap arrows in a Shift nobody pressed. */
		if (ext && (sc == 0x2a || sc == 0x36))
			continue;
		switch (sc) {
		case 0x48: k = KEY_UP; break;
		case 0x50: k = KEY_DOWN; break;
		case 0x4b: k = KEY_LEFT; break;
		case 0x4d: k = KEY_RIGHT; break;
		case 0x47: k = KEY_HOME; break;
		case 0x4f: k = KEY_END; break;
		case 0x49: k = KEY_PGUP; break;
		case 0x51: k = KEY_PGDN; break;
		case 0x52: k = KEY_INSERT; break;
		case 0x53: k = KEY_DELETE; break;
		case 0x2a:
		case 0x36: k = KEY_P_SHIFT; break;
		case 0x1d: k = KEY_P_CTRL; break;
		case 0x38: k = KEY_P_ALT; break;
		case 0x57:
		case 0x58: k = KEY_F1 + 10 + sc - 0x57; break;
		default:
			if (sc >= 0x3b && sc <= 0x44)
				k = KEY_F1 + sc - 0x3b;
			else if (sc < 0x60)
				k = (u8)map_lower[sc];
		}
		if (!k || (!up && (held[sc >> 3] >> (sc & 7) & 1)))
			continue;
		if (up)
			held[sc >> 3] &= (u8)~(1 << (sc & 7));
		else
			held[sc >> 3] |= (u8)(1 << (sc & 7));
		*down = !up;
		return k;
	}
	return 0;
}

static void on_key(struct regs *r)
{
	u8 sc = inb(KBD_DATA);
	int release;
	char c;

	(void)r;

	/* Published before translation, because translation drops things
	 * the raw consumer needs: every release, and every key that maps
	 * to no character. */
	kbd_raw_inject(sc);

	if (sc == 0xe0) {
		extended = 1;
		return;
	}

	release = (sc & 0x80) != 0;
	sc &= 0x7f;

	if (extended) {
		int mods = (alt ? KEY_ALT : 0) | (shift ? KEY_SHIFT : 0) |
			   (alt && ctrl ? KEY_CTRL : 0);

		extended = 0;
		if (sc == 0x5b || sc == 0x5c) {
			if (release || !logo_since)	/* not its repeats */
				kbd_logo(!release);
			return;
		}
		if (!release)
			kbd_logo_off();

		/* Right Ctrl and right Alt arrive as 0xE0-prefixed 0x1D/0x38.
		 * Their releases are prefixed too, so they must be handled
		 * before the blanket "ignore extended releases" below -- or
		 * the modifier latches on forever. */
		if (sc == 0x1d) {
			ctrl = !release;
			return;
		}
		if (sc == 0x38) {
			alt = !release;
			return;
		}
		if (release)
			return;

		/* The Alt flag rides on these too. It used to be applied
		 * only on the ordinary-character path below, so Alt-Left
		 * was indistinguishable from Left and the desktop could
		 * not claim it. */
		switch (sc) {
		case 0x48: push_key(KEY_UP     | mods); return;
		case 0x50: push_key(KEY_DOWN   | mods); return;
		case 0x4b: push_key(KEY_LEFT   | mods); return;
		case 0x4d: push_key(KEY_RIGHT  | mods); return;
		case 0x47: push_key(KEY_HOME | mods);   return;
		case 0x4f: push_key(KEY_END | mods);   return;
		case 0x37: push_key(KEY_ALT | 'p');     return;	/* PrtSc */
		case 0x53: push_key(ctrl && alt ? KEY_CAD : KEY_DELETE); return;
		case 0x49: push_key(KEY_PGUP | mods);  return;
		case 0x51: push_key(KEY_PGDN | mods);  return;
		default:                     return;
		}
	}

	if (!release)
		kbd_logo_off();
	switch (sc) {
	case 0x2a:
	case 0x36:
		shift = !release;
		return;
	case 0x1d:
		ctrl = !release;
		return;
	case 0x38:
		alt = !release;
		return;
	case 0x3a:
		if (!release) {
			caps = !caps;
			leds_dirty = 1;
		}
		return;
	case 0x45:
		if (!release) {
			num = !num;
			leds_dirty = 1;
		}
		return;
	case 0x46:
		if (!release) {
			scroll = !scroll;
			leds_dirty = 1;
		}
		return;
	}

	if (release || sc >= 0x60)
		return;

	c = (shift ^ caps) ? map_upper[sc] : map_lower[sc];

	/* Caps lock must only affect letters, not the number row. */
	if (caps && !shift && !(map_lower[sc] >= 'a' && map_lower[sc] <= 'z'))
		c = map_lower[sc];
	if (caps && shift && (map_lower[sc] >= 'a' && map_lower[sc] <= 'z'))
		c = map_lower[sc];

	if (!c)
		return;

	/* Alt is a flag on the character rather than a character of its
	 * own, and it outranks Ctrl: the desktop claims every Alt chord
	 * before the focused window is offered anything, so Alt-W closes
	 * a window instead of being typed into it. Case is dropped first
	 * so Alt-W and Alt-Shift-W are the same shortcut.
	 *
	 * The USB path does exactly this in usbhid.c -- the two have to
	 * agree, or a shortcut would work on one keyboard and not the
	 * other. */
	if (alt) {
		if (c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 'a');
		push_key((int)(u8)c | KEY_ALT | (ctrl ? KEY_CTRL : 0));
		return;
	}

	if (ctrl) {
		if (c >= 'a' && c <= 'z')
			c = (char)(c - 'a' + 1);	/* Ctrl-A..Z = 1..26 */
		else if (c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 1);
	}
	push_key((int)(u8)c);
}

int kbd_shifted(void) { return shifted; }
int kbd_ctrled(void) { return ctrled; }

int kbd_caps(void) { return caps; }

/* Whether Alt is held right now, as opposed to whether an Alt chord has
 * arrived. The desktop asks because Alt-drag is a modifier on a mouse
 * gesture, and a mouse gesture never comes through the key queue.
 *
 * A USB keyboard's modifiers arrive as the first byte of every HID
 * report, and usbhid.c turns both edges of them into set-1 make and
 * break codes -- so this answers for either keyboard. */
int kbd_alt_held(void) { return alt; }
int kbd_shift_held(void) { return shift; }
int kbd_ctrl_held(void) { return ctrl; }

/* Push the lock state to the keyboard's LEDs.
 *
 * Runs from the main loop, never the interrupt handler: the keyboard
 * answers each byte with an 0xFA acknowledgement, and IRQ1 must not be the
 * one to eat it, so interrupts are masked for the exchange and the replies
 * are read directly.
 */
static void kbd_update_leds(void)
{
	u32 flags;
	u8  bits = (u8)((caps ? 4 : 0) | (num ? 2 : 0) | (scroll ? 1 : 0));
	int guard;

	__asm__ volatile("pushfl; popl %0" : "=r"(flags));
	cli();

	for (guard = 0; (inb(KBD_STATUS) & 2) && guard < 100000; guard++)
		;
	outb(KBD_DATA, 0xed);
	for (guard = 0; !(inb(KBD_STATUS) & 1) && guard < 100000; guard++)
		;
	(void)inb(KBD_DATA);			/* ACK */

	for (guard = 0; (inb(KBD_STATUS) & 2) && guard < 100000; guard++)
		;
	outb(KBD_DATA, bits);
	for (guard = 0; !(inb(KBD_STATUS) & 1) && guard < 100000; guard++)
		;
	(void)inb(KBD_DATA);			/* ACK */

	if (flags & 0x200)
		sti();
}

int kbd_poll(void)
{
	int k;

	if (leds_dirty) {
		leds_dirty = 0;
		kbd_update_leds();
	}
	if (head == tail)
		return 0;
	k = buf[tail];
	tail = (tail + 1) % BUF_SIZE;

	/* Most of what reads keys has no use for Shift on an arrow, so
	 * the flag comes off here and is there for whoever asks. */
	shifted = (k & KEY_SHIFT) != 0;
	ctrled = (k & KEY_CTRL) != 0;
	k &= ~(KEY_SHIFT | KEY_CTRL);

	/* Taken here, where the key is read rather than where it arrives,
	 * so that it works in the desktop and the text shell alike and the
	 * disk is never written from inside an interrupt. It comes back if
	 * something had unsaved work and is now asking about it. */
	if (k == KEY_CAD) {
		sys_restart();
		return 0;
	}
	return k;
}

int kbd_getkey(void)
{
	int k;

	for (;;) {
		k = kbd_poll();
		if (k)
			return k;
		hlt();			/* wake on the next interrupt */
	}
}

void keyboard_init(void)
{
	int guard = 0;

	/* Drain anything the BIOS left in the controller. */
	while ((inb(KBD_STATUS) & 1) && guard++ < 64)
		(void)inb(KBD_DATA);

	head = tail = 0;
	irq_install(1, on_key);
}
