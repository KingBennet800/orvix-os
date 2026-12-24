/* Orvix OS - PS/2 mouse on IRQ12
 *
 * The mouse hangs off the 8042's auxiliary port. Packets are three bytes
 * (four with a scroll wheel, once the magic sample-rate knock enables it).
 * Byte 0 always has bit 3 set, which is the only way to resynchronise if a
 * byte is ever dropped.
 */
#include "include/orvix.h"

#define KBD_DATA   0x60
#define KBD_STATUS 0x64
#define KBD_CMD    0x64

static int  pos_x, pos_y;
static int  max_x, max_y;
static u8   buttons;
static int  wheel;
static int  have_wheel;
static int  packet_len = 3;
static u8   packet[4];
static int  phase;
static int  present;
static volatile u32 moved;	/* bumped on every state change */

/* Button transitions must be queued, not sampled.
 *
 * A click is a press and a release a few tens of milliseconds apart. If
 * the compositor is mid-frame when both arrive, a main loop that only
 * looks at the current button state sees nothing happened at all and the
 * click is silently lost. Recording every packet means no edge is missed
 * however long a frame takes. */
#define MQ_SIZE 128

struct mevt {
	s16 x, y;
	u8  btn;
};

static struct mevt mq[MQ_SIZE];
static volatile u32 mq_head, mq_tail;

static void mq_push(s16 x, s16 y, u8 btn)
{
	u32 next = (mq_head + 1) % MQ_SIZE;

	if (next == mq_tail)
		return;			/* full: drop the oldest motion */
	mq[mq_head].x = x;
	mq[mq_head].y = y;
	mq[mq_head].btn = btn;
	mq_head = next;
}

int mouse_poll(int *x, int *y, u8 *btn)
{
	if (mq_head == mq_tail)
		return 0;
	*x = mq[mq_tail].x;
	*y = mq[mq_tail].y;
	*btn = mq[mq_tail].btn;
	mq_tail = (mq_tail + 1) % MQ_SIZE;
	return 1;
}

static int wait_write(void)
{
	int guard = 0;

	while ((inb(KBD_STATUS) & 2) && guard++ < 200000)
		;
	return guard < 200000;
}

static int wait_read(void)
{
	int guard = 0;

	while (!(inb(KBD_STATUS) & 1) && guard++ < 200000)
		;
	return guard < 200000;
}

static void ctrl_cmd(u8 c)
{
	wait_write();
	outb(KBD_CMD, c);
}

static u8 read_data(void)
{
	wait_read();
	return inb(KBD_DATA);
}

/* Send a byte to the mouse itself (0xD4 redirects the next write). */
static u8 mouse_cmd(u8 c)
{
	ctrl_cmd(0xd4);
	wait_write();
	outb(KBD_DATA, c);
	return read_data();		/* 0xFA = ACK */
}

static void on_packet(void)
{
	s16 dx, dy;
	u8 flags = packet[0];

	/* Bit 3 is always 1 in a valid first byte. */
	if (!(flags & 0x08)) {
		phase = 0;
		return;
	}
	/* Overflow means the counters are meaningless; drop the motion. */
	if (flags & 0xc0) {
		dx = dy = 0;
	} else {
		dx = (s16)packet[1];
		dy = (s16)packet[2];
		if (flags & 0x10)
			dx |= (s16)0xff00;	/* sign extend */
		if (flags & 0x20)
			dy |= (s16)0xff00;
	}

	pos_x += dx;
	pos_y -= dy;			/* mouse Y grows upward, screens down */

	if (pos_x < 0) pos_x = 0;
	if (pos_y < 0) pos_y = 0;
	if (pos_x > max_x) pos_x = max_x;
	if (pos_y > max_y) pos_y = max_y;

	buttons = flags & 0x07;

	if (packet_len == 4) {
		s8 z = (s8)(packet[3] & 0x0f);

		if (z & 0x08)
			z |= (s8)0xf0;
		wheel -= z;		/* here down is plus; on USB, up is */
	}
	mq_push((s16)pos_x, (s16)pos_y, buttons);
	moved++;
}

/* Motion from somewhere other than the 8042.
 *
 * Same contract as kbd_inject(): the USB driver supplies deltas and a
 * button mask, and everything below -- pointer speed, clamping, the
 * event queue the compositor reads -- behaves exactly as it does for a
 * PS/2 mouse. `present` is set so the desktop draws a cursor even on a
 * machine with no PS/2 mouse at all. */
void mouse_inject(int dx, int dy, u8 btn, int dz)
{
	int k = cfg(S_PTR_SPEED);

	if (k < 1)
		k = 1;

	pos_x += dx * k / 2;
	pos_y += dy * k / 2;	/* HID y grows downward, like the screen */

	if (pos_x < 0) pos_x = 0;
	if (pos_y < 0) pos_y = 0;
	if (pos_x > max_x) pos_x = max_x;
	if (pos_y > max_y) pos_y = max_y;

	buttons = (u8)(btn & 0x07);
	wheel  += dz;
	present = 1;

	mq_push((s16)pos_x, (s16)pos_y, buttons);
	moved++;
}

/* A tablet or a touch screen says where, not how far. No pointer speed:
 * the finger is already on the spot. */
void mouse_place(int x, int y, u8 btn, int dz)
{
	pos_x = (int)((u32)x * (u32)(max_x + 1) >> 16);
	pos_y = (int)((u32)y * (u32)(max_y + 1) >> 16);
	buttons = (u8)(btn & 0x07);
	wheel += dz;
	present = 1;
	mq_push((s16)pos_x, (s16)pos_y, buttons);
	moved++;
}

static void on_irq(struct regs *r)
{
	u8 status = inb(KBD_STATUS);

	(void)r;
	/* Bit 5 distinguishes auxiliary-device bytes from keyboard bytes. */
	if (!(status & 0x01) || !(status & 0x20))
		return;

	packet[phase++] = inb(KBD_DATA);
	if (phase == 1 && !(packet[0] & 0x08)) {
		phase = 0;		/* out of sync: wait for a valid head */
		return;
	}
	if (phase >= packet_len) {
		phase = 0;
		on_packet();
	}
}

int  mouse_present(void) { return present; }
int  mouse_x(void)       { return pos_x; }
int  mouse_y(void)       { return pos_y; }
u8   mouse_buttons(void) { return buttons; }
u32  mouse_seq(void)     { return moved; }

int mouse_take_wheel(void)
{
	int w = wheel;

	wheel = 0;
	return w;
}

void mouse_warp(int x, int y)
{
	pos_x = x;
	pos_y = y;
}

/* The desktop lays out in fewer, larger pixels at a higher display
 * scale, and the pointer lives in the same units. Keep it over the same
 * spot on the glass. */
void mouse_bounds(int w, int h)
{
	int ow = max_x + 1, oh = max_y + 1;

	max_x = w - 1;
	max_y = h - 1;
	if (ow > 1 && oh > 1) {
		pos_x = pos_x * w / ow;
		pos_y = pos_y * h / oh;
	}
}

void mouse_init(int screen_w, int screen_h)
{
	u8 cfg;
	int guard = 0;

	max_x = screen_w - 1;
	max_y = screen_h - 1;
	pos_x = screen_w / 2;
	pos_y = screen_h / 2;

	/* Drain whatever is sitting in the controller. */
	while ((inb(KBD_STATUS) & 1) && guard++ < 64)
		(void)inb(KBD_DATA);

	ctrl_cmd(0xa8);			/* enable the auxiliary port */

	ctrl_cmd(0x20);			/* read the config byte */
	cfg = read_data();
	cfg |= 0x02;			/* IRQ12 on  */
	cfg &= (u8)~0x20;		/* aux clock on */
	ctrl_cmd(0x60);			/* write the config byte back */
	wait_write();
	outb(KBD_DATA, cfg);

	if (mouse_cmd(0xf6) != 0xfa)	/* restore defaults */
		return;

	/* The IntelliMouse knock: these three sample rates switch the device
	 * to 4-byte packets with a Z axis. If the ID still reads 0 it is a
	 * plain two-button mouse and we stay on 3-byte packets. */
	mouse_cmd(0xf3); mouse_cmd(200);
	mouse_cmd(0xf3); mouse_cmd(100);
	mouse_cmd(0xf3); mouse_cmd(80);
	mouse_cmd(0xf2);
	if (read_data() == 0x03) {
		have_wheel = 1;
		packet_len = 4;
	}

	mouse_cmd(0xf3); mouse_cmd(60);	/* 60 reports per second */

	if (mouse_cmd(0xf4) != 0xfa)	/* start reporting */
		return;

	present = 1;
	phase = 0;
	irq_install(12, on_irq);
}

int mouse_has_wheel(void) { return have_wheel; }
