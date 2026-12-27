/* Orvix OS - sound
 *
 * One ring of 16-bit stereo that the card plays round and round, a mixer
 * that stays a little ahead of it, and three cards that can do the playing:
 *
 *   Intel HD Audio   nearly every PC since 2005, QEMU and UTM
 *   AC'97            the ones before that, and VirtualBox
 *   Sound Blaster 16 before that, and v86, which is what runs in a browser
 *
 * The mixer runs from the timer interrupt, so a note does not wait for a
 * window to finish drawing. While nothing sounds the card is stopped, and
 * it costs nothing.
 *
 * A machine without any of these still has its speaker, for the alarm.
 */
#include "include/orvix.h"
#include "sound.h"

#define RING   8192u			/* frames, 4 bytes each */
#define MASK   (RING - 1)
#define VOICES 24

struct card {
	const char *name;
	int  (*find)(void);
	void (*run)(int on);
	u32  (*at)(void);		/* the frame it is at */
	u32  rate;
	u32  ahead;			/* frames that are ready for it */
};

static s16 *ring;
static const struct card *card;
static u32 wrote, quiet;
static int running;

/* ------------------------------------------------------------------ *
 * Intel HD Audio
 *
 * The controller moves samples, and a codec behind it turns them into
 * sound. A codec is a handful of nodes wired together in whatever way its
 * maker liked, so every pin that leads to a speaker or a socket is followed
 * back to a converter, and all on the way is powered and unmuted.
 * ------------------------------------------------------------------ */
static volatile u8 *hd;
static u32 hd_s;			/* our stream's registers */
static u32 *corb;
static volatile u32 *rirb;
static u32 corb_n, rirb_n, rirb_at;
static u32 cad;

#define H8(r)  (*(volatile u8 *)(hd + (r)))
#define H16(r) (*(volatile u16 *)(hd + (r)))
#define H32(r) (*(volatile u32 *)(hd + (r)))

static int hd_wait(u32 reg, u32 mask, u32 want)
{
	u32 end = timer_ms() + 100;

	while ((H32(reg & ~3u) >> ((reg & 3) * 8) & mask) != want)
		if ((s32)(timer_ms() - end) > 0)
			return 0;
	return 1;
}

static u32 ask(u32 nid, u32 verb)
{
	u32 wp = (H16(0x48) + 1) % corb_n, end = timer_ms() + 50;

	corb[wp] = cad << 28 | nid << 20 | verb;
	__asm__ volatile("" ::: "memory");
	H16(0x48) = (u16)wp;
	while ((H16(0x58) & 0xff) == rirb_at)
		if ((s32)(timer_ms() - end) > 0)
			return 0;
	rirb_at = (rirb_at + 1) % rirb_n;
	H8(0x5d) = 5;			/* seen; QEMU waits for that */
	return rirb[rirb_at * 2];
}

static u32 param(u32 nid, u32 p) { return ask(nid, 0xf0000 | p); }

/* Unmuted, and as loud as it is without making it louder. */
static void amp(u32 nid, int out, u32 input, u32 caps)
{
	u32 have = param(nid, out ? 0x12 : 0x0d);

	if (!(caps & 8) || !have)	/* it has the group's */
		have = param(1, out ? 0x12 : 0x0d);
	ask(nid, 0x30000 | (out ? 0x8000u : 0x4000u) | 0x3000 | input << 8 |
	    (have & 0x7f));
}

/* From this node back to a converter, which is what it returns. */
static u32 follow(u32 nid, int deep)
{
	u32 caps = param(nid, 9), type = caps >> 20 & 15, n, i, k = 0, dac;
	u32 to[32], prev = 0;
	int wide;

	if (caps & 0x200)			/* digital */
		return 0;
	if (type == 0) {
		ask(nid, 0x70500);
		amp(nid, 1, 0, caps);
		return nid;
	}
	if (deep > 6 || (type != 2 && type != 3 && type != 4) ||
	    !(caps & 0x100))
		return 0;
	n = param(nid, 0x0e);
	wide = n & 0x80;
	n &= 0x7f;
	for (i = 0; i < n && k < 32; i++) {
		u32 per = wide ? 2 : 4, bits = wide ? 16 : 8;
		u32 v = ask(nid, 0xf0200 | (i / per * per)) >>
			(i % per * bits) & (wide ? 0xffff : 0xff);
		u32 top = wide ? 0x8000 : 0x80;

		if (v & top)			/* all from the last one on */
			while (++prev < (v & ~top) && k < 32)
				to[k++] = prev;
		prev = v & ~top;
		if (k < 32)
			to[k++] = prev;
	}
	for (i = 0; i < k; i++) {
		dac = to[i] ? follow(to[i], deep + 1) : 0;
		if (!dac)
			continue;
		ask(nid, 0x70500);
		if (type != 2 && k > 1)
			ask(nid, 0x70100 | i);
		if (caps & 2)
			amp(nid, 0, type == 2 || k > 1 ? i : 0, caps);
		if (caps & 4)
			amp(nid, 1, 0, caps);
		return dac;
	}
	return 0;
}

/* Every pin that is wired to something one can hear. */
static int hd_codec(void)
{
	u32 sub = param(0, 4), fg = sub >> 16 & 0xff, nfg = sub & 0xff;
	u32 i, k, n, first, dac, found = 0, any;

	for (i = fg; i < fg + nfg; i++) {
		if ((param(i, 5) & 0xff) != 1)
			continue;
		ask(i, 0x70500);
		sleep_ms(10);
		sub = param(i, 4);
		first = sub >> 16 & 0xff;
		n = sub & 0xff;
		for (any = 0; any < 2 && !found; any++)
			for (k = first; k < first + n; k++) {
				u32 caps = param(k, 9), conf, dev, pin;

				if ((caps >> 20 & 15) != 4)
					continue;
				pin = param(k, 0x0c);
				conf = ask(k, 0xf1c00);
				dev = conf >> 20 & 15;
				if (!(pin & 0x10) ||
				    (!any && (conf >> 30 == 1 || dev > 2)))
					continue;
				dac = follow(k, 0);
				if (!dac)
					continue;
				ask(k, 0x70700 | (dev == 2 && (pin & 8) ?
						  0xc0 : 0x40));
				if (pin & 0x10000)
					ask(k, 0x70c02);
				ask(dac, 0x20011);	/* 48 kHz, 16, two */
				ask(dac, 0x70610);	/* stream 1 */
				found++;
			}
	}
	return (int)found;
}

/* The most entries the ring may have, set in its size register. */
static u32 hd_ring(u32 reg)
{
	u8 v = H8(reg);
	u32 n = v & 0x40 ? 2 : v & 0x20 ? 1 : 0;

	H8(reg) = (u8)((v & ~3) | n);
	return n == 2 ? 256 : n == 1 ? 16 : 2;
}

static int hd_start(struct pci_dev *d)
{
	u32 size = d->bar_size[0] ? d->bar_size[0] : 0x4000, *bdl, i;
	static u8 *mem;

	if (!d->bar[0] || (d->bar_is_64[0] &&
			   pci_read32(d->bus, d->dev, d->fn, 0x14)))
		if (!pci_rebase_bar(d, 0, size))
			return 0;
	pci_enable(d);
	if (!paging_map_mmio(d->bar[0], size))
		return 0;
	if (!mem)
		mem = palloc_contig(1);
	if (!mem)
		return 0;
	hd = (volatile u8 *)d->bar[0];
	if (d->vendor == 0x8086) {	/* what the cache has is to be seen */
		i = pci_read32(d->bus, d->dev, d->fn, 0x44);
		pci_write32(d->bus, d->dev, d->fn, 0x44, i & ~7u);
	}
	H32(0x08) = H32(0x08) & ~1u;
	if (!hd_wait(0x08, 1, 0))
		return 0;
	sleep_ms(2);
	H32(0x08) = H32(0x08) | 1;
	if (!hd_wait(0x08, 1, 1))
		return 0;
	sleep_ms(2);			/* for codecs to say they are there */
	H32(0x20) = 0;			/* no interrupts */

	corb = (u32 *)mem;
	rirb = (volatile u32 *)(mem + 1024);
	bdl = (u32 *)(mem + 3072 + 128);
	H8(0x4c) = 0;
	H8(0x5c) = 0;
	hd_wait(0x4c, 2, 0);
	hd_wait(0x5c, 2, 0);
	corb_n = hd_ring(0x4e);
	rirb_n = hd_ring(0x5e);
	H32(0x40) = (u32)corb;
	H32(0x44) = 0;
	H32(0x50) = (u32)rirb;
	H32(0x54) = 0;
	H16(0x48) = 0;
	H16(0x4a) = 0x8000;
	for (i = 0; i < 1000 && !(H16(0x4a) & 0x8000); i++)
		io_wait();
	H16(0x4a) = 0;
	H16(0x58) = 0x8000;
	H16(0x5a) = 1;
	rirb_at = 0;
	H8(0x4c) = 2;
	H8(0x5c) = 3;

	for (cad = 0; cad < 15; cad++)
		if (H16(0x0e) & 1u << cad && hd_codec())
			break;
	if (cad == 15)
		return 0;

	hd_s = 0x80 + (H16(0) >> 8 & 15) * 0x20;
	H8(hd_s) = 1;
	hd_wait(hd_s, 1, 1);
	H8(hd_s) = 0;
	hd_wait(hd_s, 1, 0);
	for (i = 0; i < 4; i++) {
		bdl[i * 4] = (u32)ring + i * RING;	/* a quarter, in bytes */
		bdl[i * 4 + 1] = 0;
		bdl[i * 4 + 2] = RING;
		bdl[i * 4 + 3] = 0;
	}
	H32(hd_s + 0x08) = RING * 4;
	H16(hd_s + 0x0c) = 3;
	H16(hd_s + 0x12) = 0x11;
	H32(hd_s + 0x18) = (u32)bdl;
	H32(hd_s + 0x1c) = 0;
	H8(hd_s + 2) = 0x10;		/* stream 1 */
	return 1;
}

static int hd_find(void)
{
	int i;

	for (i = 0; i < pci_count(); i++) {
		struct pci_dev *d = pci_at(i);

		if (d->class == 4 && d->subclass == 3 && hd_start(d))
			return 1;
	}
	return 0;
}

static void hd_run(int on)
{
	H8(hd_s) = on ? 2 : 0;
}

static u32 hd_at(void) { return H32(hd_s + 4) / 4 & MASK; }

/* ------------------------------------------------------------------ *
 * AC'97
 * ------------------------------------------------------------------ */
static u16 mix, bus;

static int ac_find(void)
{
	struct pci_dev *d = pci_find_class(4, 1, -1, 0);
	u32 *bdl, i;

	if (!d || !d->bar_is_io[0] || !d->bar_is_io[1])
		return 0;
	bdl = palloc_contig(1);
	if (!bdl)
		return 0;
	pci_write16(d->bus, d->dev, d->fn, 4,
		    pci_read16(d->bus, d->dev, d->fn, 4) | 5);
	mix = (u16)d->bar[0];
	bus = (u16)d->bar[1];
	outl(bus + 0x2c, 2);			/* out of reset */
	for (i = 0; i < 60 && !(inl(bus + 0x30) & 0x100); i++)
		sleep_ms(10);
	if (i == 60)
		return 0;
	outw(mix, 0);
	outw(mix + 0x02, 0);			/* everything, */
	outw(mix + 0x04, 0);			/* headphones */
	outw(mix + 0x18, 0x0808);		/* and samples: 0 dB */
	if (inw(mix + 0x28) & 1) {
		outw(mix + 0x2a, inw(mix + 0x2a) | 1);
		outw(mix + 0x2c, 48000);
	}
	outb(bus + 0x1b, 2);
	for (i = 0; i < 100 && inb(bus + 0x1b) & 2; i++)
		sleep_ms(1);
	for (i = 0; i < 32; i++) {
		bdl[i * 2] = (u32)ring + i * (RING / 32) * 4;
		bdl[i * 2 + 1] = RING / 32 * 2;
	}
	outl(bus + 0x10, (u32)bdl);
	outb(bus + 0x15, 31);
	return 1;
}

static void ac_run(int on) { outb(bus + 0x1b, on ? 1 : 0); }

static u32 ac_at(void)
{
	u32 civ, left;

	do {
		civ = inb(bus + 0x14);
		left = inw(bus + 0x18);
	} while (civ != inb(bus + 0x14));
	outb(bus + 0x15, (u8)((civ - 1) & 31));	/* so it never gets there */
	return (civ * (RING / 32) + RING / 32 - left / 2) & MASK;
}

/* ------------------------------------------------------------------ *
 * Sound Blaster 16
 * ------------------------------------------------------------------ */
#define SB 0x220

static int sb_get(void)
{
	int i;

	for (i = 0; i < 2000; i++)
		if (inb(SB + 0xe) & 0x80)
			return inb(SB + 0xa);
		else
			io_wait();
	return -1;
}

static void sb_put(u8 v)
{
	int i;

	for (i = 0; i < 20000 && inb(SB + 0xc) & 0x80; i++)
		;
	outb(SB + 0xc, v);
}

static void sb_mix(u8 r, u8 v)
{
	outb(SB + 4, r);
	outb(SB + 5, v);
}

static void sb_irq(struct regs *r)
{
	(void)r;
	inb(SB + 0xf);
}

static int sb_find(void)
{
	u32 a = (u32)ring, n = RING * 2 - 1;
	int major;

	outb(SB + 6, 1);
	sleep_ms(1);
	outb(SB + 6, 0);
	if (sb_get() != 0xaa)
		return 0;
	sb_put(0xe1);
	major = sb_get();
	sb_get();
	if (major < 4)			/* no 16 bits before that */
		return 0;
	sb_mix(0x80, 2);		/* IRQ 5 */
	sb_mix(0x81, 0x22);		/* DMA 1 and 5 */
	irq_install(5, sb_irq);
	sb_mix(0x30, 0xf8);
	sb_mix(0x31, 0xf8);
	sb_mix(0x32, 0xf8);
	sb_mix(0x33, 0xf8);
	sb_put(0xd1);

	outb(0xd4, 5);			/* channel 5: all of it, over and */
	outb(0xd8, 0);			/* over */
	outb(0xd6, 0x59);
	outb(0xc4, (u8)(a >> 1));
	outb(0xc4, (u8)(a >> 9));
	outb(0xc6, (u8)n);
	outb(0xc6, (u8)(n >> 8));
	outb(0x8b, (u8)(a >> 16));
	outb(0xd4, 1);
	return 1;
}

static void sb_run(int on)
{
	static int begun;
	u32 n = RING / 4 * 2 - 1;	/* four times round */

	if (begun || !on) {
		sb_put(on ? 0xd6 : 0xd5);
		return;
	}
	begun = 1;
	sb_put(0x41);
	sb_put(44100 >> 8);
	sb_put(44100 & 255);
	sb_put(0xb6);
	sb_put(0x30);
	sb_put((u8)n);
	sb_put((u8)(n >> 8));
}

static u32 sb_at(void)
{
	u32 a, b;
	int i;

	for (i = 0, b = 0; i < 4; i++, b = a) {
		outb(0xd8, 0);
		a = inb(0xc6);
		a |= (u32)inb(0xc6) << 8;
		if (i && b - a < 64)	/* not caught between its halves */
			break;
	}
	return (RING * 2 - 1 - a) / 2 & MASK;
}

static const struct card cards[] = {
	{ "Intel HD Audio",   hd_find, hd_run, hd_at, 48000, 2400 },
	{ "AC'97",            ac_find, ac_run, ac_at, 48000, 2400 },
	{ "Sound Blaster 16", sb_find, sb_run, sb_at, 44100, 4096 },
};

/* ------------------------------------------------------------------ *
 * The mixer
 * ------------------------------------------------------------------ */
struct voice {
	int  on;
	int  held;			/* until it is let go */
	u32  wait;			/* frames before it begins */
	u32  phase, step;
	s32  level;			/* where it is, and is going: 0..32767 */
	s32  want;
	u32  left;			/* frames before it fades */
	int  fade;			/* a shift: how slowly */
	int  soft;			/* nothing but the note itself */
};

static struct voice voice[VOICES];
static struct voice tone;		/* what beep_on() turns on */
static struct sound_wave *wave;

static inline u32 hold(void)
{
	u32 f;

	__asm__ volatile("pushfl; popl %0; cli" : "=r"(f) :: "memory");
	return f;
}

static inline void let(u32 f)
{
	__asm__ volatile("pushl %0; popfl" :: "r"(f) : "memory", "cc");
}

/* A parabola does for a sine; nobody will hear which. */
static inline s32 sine(u32 phase)
{
	s32 x = (s16)(phase >> 16);

	return x * (32768 - (x < 0 ? -x : x)) >> 13;
}

static void add_voice(struct voice *v, s32 *out, int n)
{
	int i;

	for (i = 0; i < n; i++) {
		s32 s;

		if (v->wait) {
			v->wait--;
			continue;
		}
		if (!(i & 31)) {
			if (v->level < v->want)
				v->level += (v->want - v->level) / 4 + 32;
			else if (!v->want)
				v->level -= v->level / 8 + 1;
			if (v->want && !v->held) {
				v->want -= (v->want >> v->fade) + 1;
				if (v->level > v->want)
					v->level = v->want;
				if (v->left < 32)
					v->want = 0;
				else
					v->left -= 32;
			}
			if (v->want <= 0 && v->level < 24) {
				v->on = 0;
				return;
			}
		}
		s = sine(v->phase);
		if (!v->soft)
			s += sine(v->phase * 2) / 4 + sine(v->phase * 3) / 8;
		out[i * 2] += s * (v->level >> 3) >> 12;
		out[i * 2 + 1] += s * (v->level >> 3) >> 12;
		v->phase += v->step;
	}
}

static inline s32 sample(const struct sound_wave *w, u32 frame, int ch)
{
	const u8 *p;
	int b = w->bits / 8;

	if (frame >= w->frames)
		return 0;
	if (w->ring)
		frame &= w->ring - 1;
	p = w->data + (frame * (u32)w->channels +
		       (u32)(ch < w->channels ? ch : 0)) * (u32)b;
	/* The top 16 bits of whatever there is. */
	return b == 1 ? (p[0] - 128) * 256 : (s16)(p[b - 2] | p[b - 1] << 8);
}

static void add_wave(struct sound_wave *w, s32 *out, int n)
{
	int i, c;

	for (i = 0; i < n; i++) {
		if (w->at >= w->frames) {
			w->playing = 0;
			return;
		}
		if (w->ring && w->at + 1 >= w->ready && w->ready < w->frames)
			return;			/* it will be */
		for (c = 0; c < 2; c++) {
			s32 a = sample(w, w->at, c);
			s32 b = sample(w, w->at + 1, c);

			out[i * 2 + c] += a + ((b - a) *
					       (s32)(w->part >> 17) >> 15);
		}
		w->part += w->step;
		w->at += w->whole + (w->part < w->step);
	}
}

/* ---- the stream ---- */
static s16 st[STREAM * 2];
static volatile u32 st_in, st_out;	/* frames, ever */
static u32 st_rate, st_whole, st_step, st_part;

int sound_stream(const s16 *pcm, u32 n, u32 rate)
{
	u32 f, i, have;

	if (!card)
		return -1;
	f = hold();
	if (!pcm || rate != st_rate) {
		st_in = st_out = st_part = 0;
		st_rate = rate;
		if (rate) {
			st_whole = rate / card->rate;
			st_step = (u32)(((u64)(rate % card->rate) << 32) /
					card->rate);
		}
	}
	let(f);
	have = st_in - st_out;
	if (!pcm)
		return 0;
	if (n > STREAM - 1 - have)
		n = STREAM - 1 - have;
	for (i = 0; i < n; i++) {
		u32 at = (st_in + i) % STREAM * 2;

		st[at] = pcm[i * 2];
		st[at + 1] = pcm[i * 2 + 1];
	}
	st_in += n;
	return (int)(st_in - st_out);
}

static void add_stream(s32 *out, int n)
{
	for (; n-- && st_in - st_out > 1 + st_whole; out += 2) {
		const s16 *a = st + st_out % STREAM * 2;
		const s16 *b = st + (st_out + 1) % STREAM * 2;
		s32 k = (s32)(st_part >> 17);

		out[0] += a[0] + ((b[0] - a[0]) * k >> 15);
		out[1] += a[1] + ((b[1] - a[1]) * k >> 15);
		st_part += st_step;
		st_out += st_whole + (st_part < st_step);
	}
}

static int sounding(void)
{
	int i;

	for (i = 0; i < VOICES; i++)
		if (voice[i].on)
			return 1;
	return tone.on || (wave && wave->playing) ||
	       st_in - st_out > 1 + st_whole;
}

static void mix_some(int n)
{
	static s32 sum[256 * 2];
	static const s16 loud[4] = { 0, 40, 104, 256 };
	s32 vol = loud[cfg(S_VOLUME) & 3];
	int i;

	memset(sum, 0, (u32)n * 8);
	for (i = 0; i < VOICES; i++)
		if (voice[i].on)
			add_voice(&voice[i], sum, n);
	if (tone.on)
		add_voice(&tone, sum, n);
	if (wave && wave->playing)
		add_wave(wave, sum, n);
	add_stream(sum, n);
	for (i = 0; i < n; i++, wrote = (wrote + 1) & MASK) {
		int c;

		for (c = 0; c < 2; c++) {
			s32 s = sum[i * 2 + c];

			if (s > 32767) s = 32767;
			if (s < -32768) s = -32768;
			ring[wrote * 2 + (u32)c] = (s16)(s * vol >> 8);
		}
	}
}

/* From the timer interrupt. */
void sound_tick(void)
{
	u32 at, ready;

	if (!card)
		return;
	if (!running) {
		if (!sounding())
			return;
		memset(ring, 0, RING * 4);
		wrote = (card->at() + 256) & MASK;
		quiet = 0;
		running = 1;
		card->run(1);
	}
	at = card->at();
	ready = (wrote - at) & MASK;
	if (ready > RING - RING / 4) {		/* it has overtaken us */
		wrote = (at + 256) & MASK;
		ready = 256;
	}
	while (ready < card->ahead) {
		int n = card->ahead - ready > 256 ? 256
						  : (int)(card->ahead - ready);

		if (sounding())
			quiet = 0;
		else
			quiet += (u32)n;
		mix_some(n);
		ready += (u32)n;
	}
	if (quiet > RING) {
		card->run(0);
		running = 0;
	}
}

/* ------------------------------------------------------------------ *
 * What the rest of the system asks for
 * ------------------------------------------------------------------ */
int sound_ready(void)        { return card != NULL; }
const char *sound_card(void) { return card ? card->name : "PC speaker only"; }

void sound_init(void)
{
	u32 i;

	/* The Sound Blaster wants its samples below 16 MB, and not across
	 * a multiple of 128 KB. Half of this always fits: asking the
	 * compiler to line it up would move the Multiboot header too far
	 * into kernel.elf to be found. */
	static u8 room[RING * 8 + 128];

	ring = (s16 *)(((u32)room + RING * 4 - 1) & ~(u32)(RING * 4 - 1));
	for (i = 0; i < sizeof(cards) / sizeof(cards[0]); i++)
		if (cards[i].find()) {
			card = &cards[i];
			break;
		}
	kprintf("sound    %s\n", sound_card());
}

/* Hz, in 32 bits of a circle for every frame. */
static u32 step_of(u32 hz)
{
	return (u32)(((u64)hz << 32) / card->rate);
}

void sound_note(u32 hz, u32 after, u32 ms, int level, int soft)
{
	struct voice *v = NULL;
	u32 f;
	int i;

	if (!card || !cfg(S_VOLUME))
		return;
	for (i = 0; i < VOICES && !v; i++)
		if (!voice[i].on)
			v = &voice[i];
	if (!v)
		return;
	f = hold();
	memset(v, 0, sizeof(*v));
	v->step = step_of(hz);
	v->want = level > 100 ? 32767 : level * 327;
	v->wait = after * (card->rate / 1000);
	v->left = ms * (card->rate / 1000) + 32;
	v->fade = ms > 600 ? 10 : ms > 200 ? 8 : 7;
	v->soft = soft;
	v->on = 1;
	let(f);
}

/* One that stays until it is told otherwise. 0 lets it go. */
void sound_tone(u32 hz)
{
	u32 f = hold();

	if (!hz) {
		tone.want = 0;
		tone.held = 0;
	} else {
		if (!tone.on)
			memset(&tone, 0, sizeof(tone));
		tone.step = step_of(hz);
		tone.want = 11000;
		tone.held = tone.on = 1;
	}
	let(f);
}

/* NULL for silence. The one that played is let go of. */
void sound_wave(struct sound_wave *w)
{
	u32 f = hold();

	if (w && card) {
		u32 r = w->rate;

		w->whole = r / card->rate;
		w->step = (u32)(((u64)(r % card->rate) << 32) / card->rate);
	}
	wave = w;
	let(f);
}

void sound_play(int what)
{
	if (!cfg(S_SOUNDS))
		return;
	switch (what) {
	case SND_HELLO:
		sound_note(392, 0, 900, 16, 0);
		sound_note(587, 110, 900, 16, 0);
		sound_note(784, 220, 1100, 18, 0);
		sound_note(1175, 330, 1400, 10, 1);
		break;
	case SND_NOTICE:
		sound_note(880, 0, 260, 22, 1);
		sound_note(1319, 110, 520, 20, 1);
		break;
	case SND_ERROR:
		sound_note(311, 0, 180, 30, 0);
		sound_note(233, 130, 360, 30, 0);
		break;
	case SND_SNAP:
		sound_note(2093, 0, 40, 16, 1);
		sound_note(1568, 60, 60, 14, 1);
		break;
	case SND_TRASH:
		sound_note(330, 0, 90, 22, 1);
		sound_note(262, 60, 90, 20, 1);
		sound_note(196, 120, 160, 20, 1);
		break;
	case SND_TICK:
		sound_note(1047, 0, 90, 22, 1);
		break;
	}
}

/* ------------------------------------------------------------------ *
 * WAV files
 * ------------------------------------------------------------------ */
static u32 le(const u8 *p, int n)
{
	u32 v = 0;

	while (n--)
		v = v << 8 | p[n];
	return v;
}

int is_wave(const u8 *d, u32 n)
{
	return n > 44 && !memcmp(d, "RIFF", 4) && !memcmp(d + 8, "WAVE", 4);
}

/* What is in it. `w` points into `d`. 0 if it is not one we can play. */
int wave_read(const u8 *d, u32 n, struct sound_wave *w)
{
	u32 at = 12, len, kind = 0;

	memset(w, 0, sizeof(*w));
	if (!is_wave(d, n))
		return 0;
	while (at + 8 <= n) {
		len = le(d + at + 4, 4);
		if (len > n - at - 8)
			len = n - at - 8;
		if (!memcmp(d + at, "fmt ", 4) && len >= 16) {
			kind = le(d + at + 8, 2);
			if (kind == 0xfffe && len >= 26)
				kind = le(d + at + 32, 2);
			w->channels = (int)le(d + at + 10, 2);
			w->rate = le(d + at + 12, 4);
			w->bits = (int)le(d + at + 22, 2);
		} else if (!memcmp(d + at, "data", 4) && w->rate) {
			if (kind != 1 || w->channels < 1 || w->channels > 8 ||
			    w->rate < 1000 || w->rate > 200000 ||
			    w->bits < 8 || w->bits > 32 || w->bits & 7)
				return 0;
			w->data = d + at + 8;
			w->frames = len / ((u32)w->channels *
					   (u32)w->bits / 8);
			return w->frames > 0;
		}
		at += 8 + len + (len & 1);
	}
	return 0;
}
