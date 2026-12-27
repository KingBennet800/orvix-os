/* Orvix OS - a laptop's battery
 *
 * How to read it is different in every model, and only the firmware's own
 * tables say how. aml.c works that out; this finds the tables, and stands
 * between it and the machine.
 *
 * What it may do there is no more than it takes. It never sees memory that
 * is Orvix's, it changes no setting of a PCI device, and it does not write
 * to the ports of anything Orvix drives, nor to the one that would switch
 * the computer off. If it asks for any of those, there is no answer and
 * the battery is not shown.
 *
 * It is done a few milliseconds at a time, on a stack of its own (co.c). A
 * computer without a battery has nothing in its tables that looks like one,
 * and there it ends after a look at them.
 */
#ifndef HOSTED
#include "battery.h"
#include "aml.h"
#include "co.h"
#include "notes.h"
#include "picture.h"
#endif

#define EVERY  20000			/* ms between two looks */
#define SLICE  4
#define ROOM   (4u << 20)
#define TABLES 64

/* ------------------------------------------------------------------ *
 * The embedded controller
 *
 * A little computer that looks after the battery and the keys. It is asked
 * for one byte at a time, through two ports.
 * ------------------------------------------------------------------ */
static u16 ec_data = 0x62, ec_cmd = 0x66;
static int ec_dead;

#define EC_FULL 1			/* it has something for us */
#define EC_BUSY 2			/* it has not read the last thing yet */

static int ec_until(int bit, int want)
{
	int i;

	for (i = 0; i < 2000; i++) {	/* 20 ms, and it takes less than 1 */
		u8 s = inb(ec_cmd);

		if (s == 0xff)
			return 0;	/* there is none */
		if (!(s & bit) == !want)
			return 1;
		aml_wait(10);
	}
	return 0;
}

static int ec_talk(u8 what, u8 at, u8 *v, int out)
{
	int i;

	if (ec_dead > 5)
		return 0;
	/* Something nobody fetched would be taken for the answer. */
	for (i = 0; i < 8 && (inb(ec_cmd) & EC_FULL); i++) {
		inb(ec_data);
		aml_wait(10);
	}
	if (!ec_until(EC_BUSY, 0))
		goto dead;
	outb(ec_cmd, what);
	if (!ec_until(EC_BUSY, 0))
		goto dead;
	outb(ec_data, at);
	if (out) {
		if (!ec_until(EC_BUSY, 0))
			goto dead;
		outb(ec_data, *v);
		if (!ec_until(EC_BUSY, 0))
			goto dead;
	} else {
		if (!ec_until(EC_FULL, 1))
			goto dead;
		*v = inb(ec_data);
	}
	ec_dead = 0;
	return 1;
dead:
	ec_dead++;
	return 0;
}

/* ------------------------------------------------------------------ *
 * What the tables may touch
 * ------------------------------------------------------------------ */
static u16 sleep_port[2];		/* writing there can switch it off */

/* Memory of the firmware's or of a device. NULL: it is not for them. */
static volatile u8 *firmware(u64 at, u32 n)
{
	u32 a;

	if (at < 0x400 || at + n > 0xfffff000ull || mem_is_ours(at, n))
		return NULL;
	for (a = (u32)at & ~0xfffu; a < (u32)at + n; a += 0x1000)
		if (!paging_is_mapped(a) && !paging_map_mmio(a, 0x1000))
			return NULL;
	return (volatile u8 *)(u32)at;
}

static int port_ok(u32 p, int n)
{
	static const u16 not[][2] = {
		{ 0x00, 0x61 }, { 0x64, 0x64 }, { 0x70, 0x7f },
		{ 0x81, 0xb1 }, { 0xb4, 0xff }, { 0x170, 0x177 },
		{ 0x1f0, 0x1f7 }, { 0x376, 0x376 }, { 0x3b0, 0x3df },
		{ 0x3f0, 0x3ff }, { 0xcf8, 0xcff },
	};
	u32 i;

	for (i = 0; i < sizeof(not) / sizeof(not[0]); i++)
		if (p <= not[i][1] && p + (u32)n > not[i][0])
			return 0;
	for (i = 0; i < 2; i++)
		if (sleep_port[i] && p < sleep_port[i] + 4u &&
		    p + (u32)n > sleep_port[i])
			return 0;
	return 1;
}

int aml_in(int space, u64 at, int bytes, u32 *v)
{
	volatile u8 *m;
	u8 b;
	int i;

	*v = 0;
	switch (space) {
	case AML_MEMORY:
		m = firmware(at, (u32)bytes);
		if (!m)
			return 0;
		if (at & (u32)(bytes - 1))
			for (i = 0; i < bytes; i++)
				*v |= (u32)m[i] << (i * 8);
		else if (bytes == 4)
			*v = *(volatile u32 *)m;
		else if (bytes == 2)
			*v = *(volatile u16 *)m;
		else
			*v = *m;
		return 1;
	case AML_PORTS:
		if (at + (u32)bytes > 0x10000 ||
		    /* reading these takes something away from the keyboard */
		    (at <= 0x60 && at + (u32)bytes > 0x60) ||
		    (at < 0xd00 && at + (u32)bytes > 0xcf8))
			return 0;
		*v = bytes == 4 ? inl((u16)at) : bytes == 2 ? inw((u16)at) :
		     inb((u16)at);
		return 1;
	case AML_PCI:
		if ((at & 0xfff) + (u32)bytes > 0x100)
			return 0;
		for (i = 0; i < bytes; i++)
			*v |= (u32)pci_read8((u8)(at >> 20), at >> 15 & 31,
					     at >> 12 & 7, (u8)(at + (u32)i))
			      << (i * 8);
		return 1;
	case AML_EC:
		for (i = 0; i < bytes; i++) {
			if (at + (u32)i > 255 ||
			    !ec_talk(0x80, (u8)(at + (u32)i), &b, 0))
				return 0;
			*v |= (u32)b << (i * 8);
		}
		return 1;
	}
	return 0;
}

int aml_out(int space, u64 at, int bytes, u32 v)
{
	volatile u8 *m;
	u8 b;
	int i;

	switch (space) {
	case AML_MEMORY:
		m = firmware(at, (u32)bytes);
		if (!m || at < 0x100000)
			return 0;
		if (at & (u32)(bytes - 1))
			for (i = 0; i < bytes; i++)
				m[i] = (u8)(v >> (i * 8));
		else if (bytes == 4)
			*(volatile u32 *)m = v;
		else if (bytes == 2)
			*(volatile u16 *)m = (u16)v;
		else
			*m = (u8)v;
		return 1;
	case AML_PORTS:
		if (at + (u32)bytes > 0x10000 || !port_ok((u32)at, bytes))
			return 0;
		if (bytes == 4)
			outl((u16)at, v);
		else if (bytes == 2)
			outw((u16)at, (u16)v);
		else
			outb((u16)at, (u8)v);
		return 1;
	case AML_EC:
		for (i = 0; i < bytes; i++) {
			b = (u8)(v >> (i * 8));
			if (at + (u32)i > 255 ||
			    !ec_talk(0x81, (u8)(at + (u32)i), &b, 1))
				return 0;
		}
		return 1;
	}
	return 0;
}

#ifndef HOSTED
u32 aml_ms(void)
{
	work_beat();			/* others may want a turn */
	return timer_ms();
}

void aml_wait(u32 us)
{
	u32 from = timer_ms();

	if (us < 1000) {
		while (us--)
			inb(0x80);	/* takes about one */
		return;
	}
	while (timer_ms() - from <= us / 1000)
		if (work_beat())
			return;
}

/* ------------------------------------------------------------------ *
 * Finding the tables
 * ------------------------------------------------------------------ */
static const u8 *tables[TABLES];	/* copies, the DSDT first */
static int ntables;

static u32 get4(const u8 *p) { return *(const u32 *)p; }

static int adds_up(const u8 *p, u32 n)
{
	u8 sum = 0;

	while (n--)
		sum = (u8)(sum + *p++);
	return !sum;
}

static u8 *copy_table(u64 at)
{
	volatile u8 *m = firmware(at, 36);
	u32 n = m ? *(volatile u32 *)(m + 4) : 0, i;
	u8 *t;

	if (n < 36 || n > 0x100000 || !firmware(at, n))
		return NULL;
	t = big_alloc(n);
	if (!t)
		return NULL;
	for (i = 0; i < n; i++)
		t[i] = m[i];
	if (get4(t + 4) == n && adds_up(t, n))
		return t;
	big_free(t, n);
	return NULL;
}

static void drop(const u8 *t)
{
	if (t)
		big_free((void *)t, get4(t + 4));
}

static u64 root(void)
{
	static const char mark[] = "RSD PTR ";
	volatile u8 *m;
	u8 r[36];
	u32 at = g_boot->loader == BOOT_UEFI ? g_boot->acpi : 0, i, end = at;

	if (g_boot->loader != BOOT_UEFI) {
		at = 0xe0000;
		end = 0xffff0;
	}
	/* On a PC with a BIOS it is somewhere in here, or in the first
	 * kilobyte of what the BIOS keeps at the end of low memory. */
	for (; at && at <= end; at += 16) {
again:
		m = firmware(at, 36);
		if (!m)
			return 0;
		for (i = 0; i < 36; i++)
			r[i] = m[i];
		if (!memcmp(r, mark, 8) && adds_up(r, 20)) {
			u64 x = get4(r + 24) | (u64)get4(r + 28) << 32;

			return r[15] >= 2 && x && adds_up(r, 36) ? x :
			       get4(r + 16);
		}
	}
	if (g_boot->loader != BOOT_UEFI && end == 0xffff0) {
		m = firmware(0x40e, 2);
		at = m ? (u32)*(volatile u16 *)m << 4 : 0;
		if (at >= 0x80000 && at < 0xa0000) {
			end = at + 1024;
			goto again;
		}
	}
	return 0;
}

static int find_tables(void)
{
	u64 at = root();
	u8 *list = at ? copy_table(at) : NULL;
	u32 n, step, i;
	int found = 0, wide;

	if (!list)
		return 0;
	wide = !memcmp(list, "XSDT", 4);
	step = wide ? 8 : 4;
	n = get4(list + 4);
	ntables = 1;				/* room for the DSDT */
	for (i = 36; i + step <= n; i += step) {
		u64 a = get4(list + i) |
			(wide ? (u64)get4(list + i + 4) << 32 : 0);
		u8 *t = copy_table(a);
		u32 len;

		if (!t)
			continue;
		len = get4(t + 4);
		if (!memcmp(t, "SSDT", 4) && ntables < TABLES) {
			tables[ntables++] = t;
			continue;
		}
		if (!memcmp(t, "FACP", 4) && len >= 72) {
			u64 d = len >= 148 ? get4(t + 140) |
				(u64)get4(t + 144) << 32 : 0;

			sleep_port[0] = (u16)get4(t + 64);
			sleep_port[1] = (u16)get4(t + 68);
			if (!tables[0])
				tables[0] = copy_table(d ? d : get4(t + 40));
		} else if (!memcmp(t, "ECDT", 4) && len >= 60) {
			ec_cmd = (u16)get4(t + 40);
			ec_data = (u16)get4(t + 52);
		}
		drop(t);
	}
	drop(list);
	if (!tables[0])
		return 0;
	/* Does any of it look like a battery at all? */
	for (i = 0; i < (u32)ntables && !found; i++) {
		const u8 *t = tables[i];
		u32 k;

		n = get4(t + 4);
		for (k = 36; k + 8 <= n && !found; k++)
			found = (t[k] == 0x41 && get4(t + k) == 0x0a0cd041) ||
				(t[k] == 'P' && !memcmp(t + k, "PNP0C0A", 7));
	}
	return found;
}

/* ------------------------------------------------------------------ *
 * Asking
 * ------------------------------------------------------------------ */
static struct co *job;
static u32 last;
static int state;			/* 0 not looked, 1 found, -1 given up */
static int found, wrong;
static char what[96];			/* for the shell */

static struct { int percent, plugged, charging, minutes; } now =
	{ -1, 0, 0, 0 };

static void give_up(const char *why)
{
	int i;

	strzcpy(what, why, sizeof(what));
	kprintf("[orvix] battery: %s\n", why);
	aml_close();
	for (i = 0; i < ntables; i++) {
		drop(tables[i]);
		tables[i] = NULL;
	}
	ntables = 0;
	now.percent = -1;
	state = -1;
}

static void start(void)
{
	u16 d, c;
	int i;

	if (!find_tables()) {
		give_up("there is none");
		return;
	}
	if (!aml_open(ROOM)) {
		give_up("not enough memory to look for it");
		return;
	}
	for (i = 0; i < ntables; i++)
		if (!aml_table(tables[i]))
			kprintf("[orvix] battery: table %d: %s\n", i,
				aml_why());
	found = aml_ready();
	if (!found) {
		give_up("the firmware does not say where it is");
		return;
	}
	if (aml_ec_ports(&d, &c) && d >= 0x60 && c > d) {
		ec_data = d;
		ec_cmd = c;
	}
	kprintf("[orvix] battery: %d, by %d tables, controller at %x and %x\n",
		found, ntables, ec_data, ec_cmd);
	state = 1;
}

static void look(void *arg)
{
	int i, any = 0, bad = 0, percent = 0, minutes = 0;
	int charging = 0, discharging = 0, mains;
	u32 full = 0, left = 0, rate = 0;

	(void)arg;
	if (!state)
		start();
	if (state != 1)
		return;
	ec_dead = 0;
	for (i = 0; i < found; i++) {
		struct aml_battery b;

		if (!aml_battery(i, &b)) {
			bad = 1;
			snprintf(what, sizeof(what), "no answer: %s",
				 aml_why());
			continue;
		}
		/* Some say 65535 for "I do not know". */
		if (!b.here || b.full <= 0 || b.full >= 1000000 ||
		    b.left < 0 || b.left >= 1000000 ||
		    (b.full == 65535 && b.left == 65535))
			continue;
		any++;
		full += (u32)b.full;
		left += (u32)(b.left > b.full ? b.full : b.left);
		if (b.rate > 0 && b.rate < 1000000 && b.rate != 65535)
			rate += (u32)b.rate;
		charging |= b.charging;
		discharging |= b.discharging;
	}
	if (!any) {
		now.percent = -1;
		if (!bad)
			strcpy(what, "not in, or it does not say");
		else if (++wrong >= 3)
			give_up(what);
		return;
	}
	wrong = 0;
	mains = aml_mains();
	percent = (int)((left * 100 + full / 2) / full);
	if (discharging && rate)
		minutes = (int)(left * 60 / rate);
	if (now.percent < 0)
		kprintf("[orvix] battery: %d%%, %s\n", percent, discharging ?
			"in use" : charging ? "charging" : "plugged in");
	now.percent = percent;
	now.charging = charging && !discharging;
	now.plugged = mains >= 0 ? mains : !discharging;
	now.minutes = minutes < 24 * 60 ? minutes : 0;
	what[0] = '\0';
}

static void warn(void)
{
	static int said = 101;
	char b[64];
	int p = now.percent;

	if (p < 0)
		return;
	if (now.plugged || p > 20) {
		said = 101;
		return;
	}
	if ((p <= 5 && said > 5) || (p <= 10 && said > 10) || said > 20) {
		snprintf(b, sizeof(b), p <= 5 ? "%d%% left. Plug it in now" :
			 "%d%% left. Plug it in soon", p);
		gui_notice("The battery is low", b, NOTE_PLAIN, NULL);
		said = p;
	}
}

void battery_poll(void)
{
	if (state < 0 && !job)
		return;
	if (!job) {
		/* Not in the first seconds, when there is enough to do. */
		if (timer_ms() - last < (last ? EVERY : 3000))
			return;
		last = timer_ms();
		job = co_new(look, NULL);
		if (!job)
			return;
	}
	if (!co_run(job, SLICE))
		return;
	co_end(job);
	job = NULL;
	warn();
}

/* Somebody wants to know now. */
void battery_look(void)
{
	if (state == 1 && !job && timer_ms() - last > 1000)
		last = timer_ms() - EVERY;
}

int battery_percent(void) { return now.percent; }
int battery_charging(void) { return now.plugged || now.charging; }

const char *battery_says(void)
{
	static char b[64];

	if (now.percent < 0)
		return "";
	if (battery_charging())
		snprintf(b, sizeof(b), now.percent >= 100 ? "%d%%, full" :
			 now.charging ? "%d%%, charging" : "%d%%, plugged in",
			 now.percent);
	else if (now.minutes >= 60 && now.minutes % 60 < 10)
		snprintf(b, sizeof(b), "%d%%, about %d h left", now.percent,
			 now.minutes / 60);
	else if (now.minutes >= 60)
		snprintf(b, sizeof(b), "%d%%, about %d h %d min left",
			 now.percent, now.minutes / 60,
			 now.minutes % 60 / 10 * 10);
	else if (now.minutes > 0)
		snprintf(b, sizeof(b), "%d%%, about %d min left", now.percent,
			 now.minutes);
	else
		snprintf(b, sizeof(b), "%d%% left", now.percent);
	return b;
}

void battery_print(void)
{
	kprintf("  %s\n", now.percent >= 0 ? battery_says() :
		what[0] ? what : "not looked yet");
	battery_look();
}
#endif
