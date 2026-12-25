/* Orvix OS - Doom's sound: the effects, and the music
 *
 * GPL-2. The effects are samples in the game data. The music is notes: a
 * MUS file for each level, and GENMIDI, the instruments id Software drew up
 * for the Yamaha chip on a Sound Blaster. So this is that chip, as far as
 * it takes to play them: sixteen voices of two sine waves each, one bending
 * the other. All of it in whole numbers.
 */
#include <string.h>
#include <stdlib.h>
#include "engine/doomtype.h"
#include "engine/i_sound.h"
#include "engine/w_wad.h"
#include "engine/z_zone.h"
#include "engine/deh_str.h"
#include "engine/m_misc.h"
#include "orvix.h"
#include "port.h"
#include "fmtab.h"

#define RATE   22050
#define STEP   8			/* frames between looks at envelopes */
#define VOICES 16
#define TICKS  140			/* a MUS file, in a second */

/* ------------------------------------------------------------------ *
 * Effects
 * ------------------------------------------------------------------ */
struct effect {
	const byte *data;
	unsigned n, at, part, step;	/* part: 16 bits behind the point */
	int left, right;		/* 0-256 */
};
static struct effect fx[16];
static int have;

static void place(struct effect *e, int vol, int sep)
{
	int l = 254 - sep, r = sep;

	/* As a pan pot does it: the middle is not half. */
	l = l > 127 ? 256 : l * 2;
	r = r > 127 ? 256 : r * 2;
	e->left = vol * l / 127;
	e->right = vol * r / 127;
}

int I_GetSfxLumpNum(sfxinfo_t *s)
{
	char name[9];

	if (s->link)
		s = s->link;
	M_snprintf(name, sizeof(name), "ds%s", DEH_String(s->name));
	/* The shareware episode does not have them all. */
	return W_CheckNumForName(name);
}

int I_StartSound(sfxinfo_t *s, int ch, int vol, int sep)
{
	const byte *d;
	unsigned n, len;

	if (!have || ch < 0 || ch >= 16 || s->lumpnum < 0)
		return -1;
	n = (unsigned)W_LumpLength(s->lumpnum);
	d = W_CacheLumpNum(s->lumpnum, PU_STATIC);
	if (n < 8 + 32 || d[0] != 3 || d[1])
		return -1;
	len = d[4] | d[5] << 8 | d[6] << 16 | (unsigned)d[7] << 24;
	if (len > n - 8 || len <= 32)
		return -1;
	fx[ch].data = d + 8 + 16;	/* 16 of nothing at either end */
	fx[ch].n = len - 32;
	fx[ch].at = fx[ch].part = 0;
	fx[ch].step = ((unsigned)(d[2] | d[3] << 8) << 16) / RATE;
	place(&fx[ch], vol, sep);
	return ch;
}

void I_UpdateSoundParams(int ch, int vol, int sep)
{
	if (ch >= 0 && ch < 16)
		place(&fx[ch], vol, sep);
}

void I_StopSound(int ch)
{
	if (ch >= 0 && ch < 16)
		fx[ch].data = NULL;
}

boolean I_SoundIsPlaying(int ch)
{
	return ch >= 0 && ch < 16 && fx[ch].data;
}

static void add_effect(struct effect *e, int *out, int n)
{
	for (; n--; out += 2) {
		int a, b;

		if (e->at + 1 >= e->n) {
			e->data = NULL;
			return;
		}
		a = e->data[e->at] - 128;
		b = e->data[e->at + 1] - 128;
		a = a * 256 + (((b - a) * (int)(e->part >> 4)) >> 4);
		out[0] += a * e->left >> 8;
		out[1] += a * e->right >> 8;
		e->part += e->step;
		e->at += e->part >> 16;
		e->part &= 0xffff;
	}
}

/* ------------------------------------------------------------------ *
 * The chip
 * ------------------------------------------------------------------ */
struct gm_op { byte flags, attack, sustain, wave, scale, level; };
struct gm_voice {
	struct gm_op mod;
	byte feedback;
	struct gm_op car;
	byte unused;
	short base;
} __attribute__((packed));
struct gm_ins {
	unsigned short flags;		/* 1: one note only. 4: both voices */
	byte tune, note;
	struct gm_voice v[2];
} __attribute__((packed));

enum { ATTACK, DECAY, SUSTAIN, RELEASE, OFF };

struct op {
	const struct gm_op *g;
	unsigned phase, step;
	int env;			/* 16.16; 0 is loud, 511 nothing */
	int stage, rof, still;		/* still: what never changes of it */
};

struct voice {
	int ch, note, key;		/* key: the one that was pressed */
	int vol, second;
	unsigned age;
	const struct gm_voice *g;
	struct op mod, car;
	int back[2];
};

static struct channel { int ins, vol, last, bend; } chan[16];
static struct voice voice[VOICES];
static const struct gm_ins *bank;
static unsigned age, lfo;
static int music_vol = 64;

static const byte times[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 10, 12, 12,
				15, 15 };

static void tune(struct voice *v)
{
	static const byte ksl[16] = { 0, 32, 40, 45, 48, 51, 53, 55, 56, 58,
				      59, 60, 61, 62, 63, 64 };
	static const byte shift[4] = { 31, 1, 2, 0 };
	int i = 64 + v->note * 32 + chan[v->ch].bend, block = 0, quiet, code, k;
	unsigned step;

	if (v->second)
		i += bank[chan[v->ch].ins].tune / 2 - 64;
	if (i < 0)
		i = 0;
	if (i >= 284) {
		block = (i - 284) / 384;
		i = 284 + (i - 284) % 384;
		if (block > 7)
			block = 7;
	}
	k = curve[i];
	step = ((unsigned)k << block) * 9235u;	/* 49716 Hz, 20 bits */
	quiet = ksl[k >> 6] * 4 - (8 - block) * 32;
	if (quiet < 0)
		quiet = 0;
	code = block * 2 + (k >> 8 & 1);

	for (k = 0; k < 2; k++) {
		struct op *o = k ? &v->car : &v->mod;
		int m = times[o->g->flags & 15];

		/* Past the top it comes round again. Cymbals are made so. */
		o->step = m ? step * (unsigned)m : step / 2;
		o->rof = o->g->flags & 0x10 ? code : code >> 2;
		o->still = (o->still & ~0xffff) |
			   quiet >> shift[o->g->scale >> 6];
	}
}

static void level(struct voice *v)
{
	const struct channel *c = &chan[v->ch];
	int l = 2 * (loud[c->vol * music_vol / 127] + 1), m;

	l = 63 - (loud[v->vol] * l >> 9);
	v->car.still = (v->car.still & 0xffff) | l << 18;
	/* The first wave is only heard itself if it does not bend the
	 * other; if not, how loud it is makes the instrument. */
	m = v->g->mod.level & 63;
	if ((v->g->feedback & 1) && m != 63 && m < l)
		m = l;
	v->mod.still = (v->mod.still & 0xffff) | m << 18;
}

static void op_on(struct op *o, const struct gm_op *g)
{
	o->g = g;
	o->phase = 0;
	o->env = 511 << 16;
	o->stage = ATTACK;
	o->still = 0;
}

static unsigned fade(const struct op *o, int rate)
{
	int r = rate * 4 + o->rof;

	return rate ? fading[r > 63 ? 63 : r] : 0;
}

static void op_env(struct op *o)
{
	const struct gm_op *g = o->g;
	int hold = (g->sustain >> 4) * 16;

	if (hold == 15 * 16)
		hold = 31 * 16;
	switch (o->stage) {
	case ATTACK: {
		int r = (g->attack >> 4) * 4 + o->rof;
		unsigned by = fade(o, g->attack >> 4) >> 8;

		/* The closer, the slower: an eighth of what is left. */
		if (r >= 60 && r > 3)
			o->env = 0;
		else if (by > 2048)
			o->env -= (o->env >> 2) + 65536;
		else
			o->env -= (int)((unsigned)(o->env >> 11) * by) +
				  (by ? 256 : 0);
		if (o->env <= 0) {
			o->env = 0;
			o->stage = DECAY;
		}
		return;
	}
	case DECAY:
		o->env += (int)fade(o, g->attack & 15);
		if (o->env >= hold << 16) {
			o->env = hold << 16;
			o->stage = SUSTAIN;
		}
		break;
	case SUSTAIN:
		if (g->flags & 0x20)
			return;
		/* fall through */
	case RELEASE:
		o->env += (int)fade(o, g->sustain & 15);
		break;
	}
	if (o->env >= 511 << 16) {
		o->env = 511 << 16;
		if (o->stage == RELEASE)
			o->stage = OFF;
	}
}

static inline int op_out(int wave, unsigned p, int quiet)
{
	int e, v;

	if ((wave == 1 && (p & 512)) || (wave == 3 && (p & 256)))
		return 0;
	e = log_sin[p & 256 ? 255 - (p & 255) : p & 255] + quiet * 8;
	v = e >= 13 << 8 ? 0 : exp_two[e & 255] * 2 >> (e >> 8);
	return !wave && (p & 512) ? -v : v;
}

/* The slow up and down, 3.7 times a second. */
static int quiet_now(const struct op *o)
{
	int t = lfo * 8 / 210 % 52, q;

	q = (o->env >> 16) + (o->still >> 16) + (o->still & 0xffff);
	if (o->g->flags & 0x80)
		q += (t < 26 ? t : 52 - t) / 5;
	return q > 511 ? 511 : q;
}

static void add_voice(struct voice *v, int *out, int n)
{
	int fb = v->g->feedback >> 1 & 7, both = v->g->feedback & 1;
	int mw = v->g->mod.wave & 3, cw = v->g->car.wave & 3;
	int i, k, a = v->back[0], b = v->back[1];

	for (i = 0; i < n; i += STEP) {
		int mq, cq, wob = 0;

		op_env(&v->mod);
		op_env(&v->car);
		if (v->car.stage == OFF && (!both || v->mod.stage == OFF)) {
			v->ch = -1;
			return;
		}
		mq = quiet_now(&v->mod);
		cq = quiet_now(&v->car);
		if ((v->g->mod.flags | v->g->car.flags) & 0x40)
			wob = (lfo * STEP / 450 & 7) - 3;	/* 6.1 Hz */
		for (k = 0; k < STEP; k++, out += 2) {
			int m = op_out(mw, (v->mod.phase >> 22) +
				       (unsigned)(fb ? (a + b) >> (9 - fb)
						     : 0), mq), s;

			b = a;
			a = m;
			if (both)
				s = m + op_out(cw, v->car.phase >> 22, cq);
			else
				s = op_out(cw, (v->car.phase >> 22) +
					   (unsigned)m, cq);
			out[0] += s * 2;
			out[1] += s * 2;
			v->mod.phase += v->mod.step;
			v->car.phase += v->car.step;
		}
		if (wob) {
			if (v->g->mod.flags & 0x40)
				v->mod.phase += (unsigned)((int)(v->mod.step >>
							   9) * wob);
			if (v->g->car.flags & 0x40)
				v->car.phase += (unsigned)((int)(v->car.step >>
							   9) * wob);
		}
	}
	v->back[0] = a;
	v->back[1] = b;
}

/* ------------------------------------------------------------------ *
 * The notes
 * ------------------------------------------------------------------ */
static const byte *song, *song_at, *song_end;
static int loops, paused, wait;		/* wait: in frames * TICKS */

static struct voice *room(int ch)
{
	struct voice *best = NULL;
	int i;

	for (i = 0; i < VOICES; i++)
		if (voice[i].ch < 0)
			return &voice[i];
	/* The quietest that was let go of, or the oldest that matters no
	 * more than this one. */
	for (i = 0; i < VOICES; i++)
		if (voice[i].car.stage == RELEASE &&
		    (!best || voice[i].car.env > best->car.env))
			best = &voice[i];
	for (i = 0; !best && i < VOICES; i++)
		if (voice[i].second)
			best = &voice[i];
	if (!best)
		for (i = 0; i < VOICES; i++)
			if (voice[i].ch >= ch &&
			    (!best || voice[i].age < best->age))
				best = &voice[i];
	return best;
}

static void one_voice(int ch, const struct gm_ins *in, int k, int key,
		      int note)
{
	struct voice *v = room(ch);

	if (!v)
		return;
	if (!(in->flags & 1))
		note += in->v[k].base;
	while (note < 0)
		note += 12;
	while (note > 95)
		note -= 12;
	v->ch = ch;
	v->key = key;
	v->note = note;
	v->vol = chan[ch].last;
	v->second = k;
	v->age = ++age;
	v->g = &in->v[k];
	v->back[0] = v->back[1] = 0;
	op_on(&v->mod, &v->g->mod);
	op_on(&v->car, &v->g->car);
	tune(v);
	level(v);
}

static void note_off(int ch, int key)
{
	int i;

	for (i = 0; i < VOICES; i++)
		if (voice[i].ch == ch && (key < 0 || voice[i].key == key) &&
		    voice[i].car.stage < RELEASE)
			voice[i].mod.stage = voice[i].car.stage = RELEASE;
}

static void note_on(int ch, int key)
{
	const struct gm_ins *in;
	int note = key;

	if (ch == 15) {			/* drums: a key is an instrument */
		if (key < 35 || key > 81)
			return;
		chan[15].ins = 128 + key - 35;
		note = 60;
	}
	in = &bank[chan[ch].ins];
	if (in->flags & 1)
		note = in->note;
	one_voice(ch, in, 0, key, note);
	if (in->flags & 4)
		one_voice(ch, in, 1, key, note);
}

static void again(int ch)
{
	int i;

	for (i = 0; i < VOICES; i++)
		if (voice[i].ch == ch) {
			tune(&voice[i]);
			level(&voice[i]);
		}
}

static int next_byte(void)
{
	return song_at < song_end ? *song_at++ : 0x60;
}

static void song_start(void)
{
	unsigned n = song[4] | song[5] << 8, at = song[6] | song[7] << 8;
	int i;

	song_at = song + at;
	song_end = song_at + n;
	wait = 0;
	for (i = 0; i < 16; i++)
		chan[i] = (struct channel){ 0, 100, 100, 0 };
}

/* Everything that happens now. */
static void song_step(void)
{
	int e, ch, a, b, last;

	do {
		e = next_byte();
		ch = e & 15;
		last = e & 128;
		switch (e >> 4 & 7) {
		case 0:
			note_off(ch, next_byte() & 127);
			break;
		case 1:
			a = next_byte();
			if (a & 128)
				chan[ch].last = next_byte() & 127;
			note_on(ch, a & 127);
			break;
		case 2:
			chan[ch].bend = next_byte() / 2 - 64;
			again(ch);
			break;
		case 3:
			a = next_byte();
			if (a == 10 || a == 11)
				note_off(ch, -1);
			break;
		case 4:
			a = next_byte();
			b = next_byte() & 127;
			if (a == 0)
				chan[ch].ins = b;
			else if (a == 3)
				chan[ch].vol = b;
			if (a == 3)
				again(ch);
			break;
		case 6:
			if (loops)
				song_start();
			else
				song_at = NULL;
			for (ch = 0; ch < 16; ch++)
				note_off(ch, -1);
			return;
		}
	} while (!last);
	a = 0;
	do {
		b = next_byte();
		a = a * 128 + (b & 127);
	} while ((b & 128) && song_at < song_end);
	wait += a * RATE;
}

static void add_music(int *out, int n)
{
	int i, k;

	if (!bank || paused || !music_vol)
		return;
	for (i = 0; i < n; i += STEP, out += STEP * 2) {
		for (k = 0; song_at && wait <= 0 && k < 200; k++)
			song_step();
		wait -= STEP * TICKS;
		lfo++;
		for (k = 0; k < VOICES; k++)
			if (voice[k].ch >= 0)
				add_voice(&voice[k], out, STEP);
	}
}

void I_InitMusic(void)     { }
void I_ShutdownMusic(void) { }
void I_PauseSong(void)     { paused = 1; }
void I_ResumeSong(void)    { paused = 0; }
void I_UnRegisterSong(void *h) { (void)h; }
boolean I_MusicIsPlaying(void) { return song_at != NULL; }

void I_SetMusicVolume(int v)
{
	int i;

	music_vol = v;
	for (i = 0; i < 16; i++)
		again(i);
}

void *I_RegisterSong(void *data, int len)
{
	const byte *d = data;

	return len > 16 && !memcmp(d, "MUS\x1a", 4) &&
	       (d[4] | d[5] << 8) + (d[6] | d[7] << 8) <= len ? data : NULL;
}

void I_PlaySong(void *h, boolean looping)
{
	int i;

	for (i = 0; i < VOICES; i++)
		voice[i].ch = -1;
	song = h;
	song_at = NULL;
	loops = looping;
	paused = 0;
	if (h && bank)
		song_start();
}

void I_StopSong(void) { I_PlaySong(NULL, 0); }

/* ------------------------------------------------------------------ *
 * Both together, a little ahead of the card
 * ------------------------------------------------------------------ */
#define CHUNK 256

/* The chip leans to one side, which a card's own output takes out. And a
 * little louder, next to the effects. */
static void level_out(int *out, int n)
{
	static int lean;

	for (; n--; out += 2) {
		int s = out[0];

		lean += (s * 256 - lean) >> 10;
		s -= lean >> 8;
		out[0] = out[1] = s + s / 2;
	}
}

void snd_more(void)
{
	static int sum[CHUNK * 2];
	static short pcm[CHUNK * 2];
	static int ahead = RATE / 14, was;
	int waiting, i;

	if (!have)
		return;
	waiting = ox->sound(pcm, 0, RATE);
	if (waiting < 0) {
		have = 0;
		return;
	}
	/* It ran dry: this machine needs more of a start. */
	if (!waiting && was && ahead < RATE / 4)
		ahead += RATE / 50;
	was = 1;
	while (waiting < ahead) {
		memset(sum, 0, sizeof(sum));
		add_music(sum, CHUNK);
		level_out(sum, CHUNK);
		for (i = 0; i < 16; i++)
			if (fx[i].data)
				add_effect(&fx[i], sum, CHUNK);
		for (i = 0; i < CHUNK * 2; i++)
			pcm[i] = (short)(sum[i] > 32767 ? 32767 :
					 sum[i] < -32768 ? -32768 : sum[i]);
		if (ox->sound(pcm, CHUNK, RATE) < 0)
			break;
		waiting += CHUNK;
	}
}

void snd_init(void)
{
	static const short none[2];

	have = ox->sound(none, 0, RATE) >= 0;
}

int snd_musicdevice = SNDDEVICE_SB, snd_sfxdevice = SNDDEVICE_SB;
int snd_samplerate = RATE, snd_cachesize, snd_maxslicetime_ms;
char *snd_musiccmd = "";

void I_InitSound(boolean prefix)
{
	int n = W_CheckNumForName("GENMIDI"), i;

	(void)prefix;
	for (i = 0; i < VOICES; i++)
		voice[i].ch = -1;
	if (n >= 0 && W_LumpLength(n) >= 8 + 175 * (int)sizeof(*bank))
		bank = (const struct gm_ins *)
			((const byte *)W_CacheLumpNum(n, PU_STATIC) + 8);
}
void I_ShutdownSound(void) { }
void I_UpdateSound(void)   { }
void I_PrecacheSounds(sfxinfo_t *s, int n) { (void)s; (void)n; }
void I_BindSoundVariables(void) { }
