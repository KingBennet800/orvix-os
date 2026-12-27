/* Orvix OS - live configuration
 *
 * One table describes every knob: its key, its label, its type and its
 * range. The shell and the applications read values through cfg() at
 * draw time rather than caching them, so changing a setting takes
 * effect on the very next frame with no reload and no restart.
 *
 * Every change is written to settings.conf as it is made, and that file
 * is read back at boot. There is no save button because there is nothing
 * for one to do.
 */
#include "gui.h"

struct setting {
	const char *key;
	const char *label;
	const char *help;
	u8   cat;
	u8   type;
	s16  def, min, max;
	const char *const *choices;
	u8   nchoices;
	s16  value;
};

static const char *const ch_theme[]   = { "Paper", "Ink", "Slate", "Mono" };
static const char *const ch_accent[]  = { "Vermilion", "Indigo", "Moss",
					  "Amber", "Plum", "Teal" };
static const char *const ch_wall[]    = { "Folds", "Peaks", "Contours",
					  "Aurora", "Orbit", "Bloom",
					  "Strokes", "Plain" };
static const char *const ch_density[] = { "Comfortable", "Compact" };
static const char *const ch_side[]    = { "Left", "Right" };
static const char *const ch_width[]   = { "Small", "Medium", "Large" };
static const char *const ch_dbl[]     = { "Maximise", "Minimise" };
static const char *const ch_open[]    = { "Cascade", "Centred" };
static const char *const ch_update[]  = { "Automatic", "Ask", "Off" };
static const char *const ch_volume[]  = { "Off", "Low", "Medium", "Full" };
static const char *const ch_lock[]    = { "Never", "5", "15", "30" };
static const char *const ch_speed[]   = { "Auto", "Full", "Light" };
static const char *const ch_scale[]   = { "Auto", "100%", "150%", "200%" };

#define BOOL(k, l, h, c, d) \
	{ k, l, h, c, ST_BOOL, d, 0, 1, NULL, 0, d }
#define INTV(k, l, h, c, d, lo, hi) \
	{ k, l, h, c, ST_INT, d, lo, hi, NULL, 0, d }
#define ENUMV(k, l, h, c, d, arr) \
	{ k, l, h, c, ST_ENUM, d, 0, \
	  (s16)(sizeof(arr) / sizeof(arr[0]) - 1), arr, \
	  (u8)(sizeof(arr) / sizeof(arr[0])), d }

static struct setting tbl[S_COUNT] = {
	[S_NEW_LOOK] = BOOL("look.new", "Dock and color",
			    "Off is how Orvix looked before 2.0",
			    SC_LOOK, 1),
	[S_GLASS] = BOOL("look.glass", "Liquid glass",
			 "The dock and the buttons bend what is behind them",
			 SC_LOOK, 0),
	[S_THEME] = ENUMV("look.theme", "Theme",
			  "Palette for windows, rail and desktop",
			  SC_LOOK, 0, ch_theme),
	[S_ACCENT] = ENUMV("look.accent", "Accent",
			   "Selection, focus rule and primary buttons",
			   SC_LOOK, 0, ch_accent),
	[S_WALL] = ENUMV("look.wallpaper", "Wallpaper",
			 "Drawn for this screen, in the accent color",
			 SC_LOOK, 0, ch_wall),
	[S_SCALE] = ENUMV("look.scale", "Display scale",
			  "Size of text and controls",
			  SC_LOOK, 0, ch_scale),
	[S_RADIUS] = INTV("look.radius", "Corner radius",
			  "Rounding on panels and controls",
			  SC_LOOK, 10, 0, 14),
	[S_RULERS] = BOOL("look.desktopgrid", "Desktop grid",
			  "Faint dots across the desktop",
			  SC_LOOK, 0),
	[S_FOCUS_RULE] = BOOL("look.focusrule", "Focus rule",
			      "Accent bar across the focused window",
			      SC_LOOK, 1),
	[S_SHADOWS] = BOOL("look.shadows", "Window shadows",
			   "Soft shadow behind every window",
			   SC_LOOK, 1),

	[S_GAP] = INTV("layout.margin", "Screen margin",
		       "Gap a maximised window leaves at the edges",
		       SC_LAYOUT, 10, 0, 40),
	[S_RAIL_SIDE] = ENUMV("layout.railside", "Rail side",
			      "Which edge the rail lives on",
			      SC_LAYOUT, 0, ch_side),
	[S_RAIL_W] = INTV("layout.railwidth", "Rail width",
			  "Width of the launcher strip",
			  SC_LAYOUT, 64, 48, 104),
	[S_DENSITY] = ENUMV("layout.density", "Density",
			    "Title bar height and row spacing",
			    SC_LAYOUT, 0, ch_density),
	[S_DEF_WIDTH] = ENUMV("layout.newsize", "New window size",
			      "Scales the size an application asks for",
			      SC_LAYOUT, 1, ch_width),
	[S_OPEN_SIDE] = ENUMV("layout.openwhere", "New window position",
			      "Where a newly opened window is placed",
			      SC_LAYOUT, 0, ch_open),

	[S_CLOCK24] = BOOL("clock.24hour", "24-hour clock",
			   "Off shows a 12-hour clock",
			   SC_LOOK, 1),
	[S_SECONDS] = BOOL("clock.seconds", "Show seconds",
			   "In the Clock's digital readout",
			   SC_LOOK, 1),
	[S_CAPS] = BOOL("clock.caps", "Caps lock warning",
			"A sign by the dock when caps lock is on",
			SC_LOOK, 1),

	[S_FOCUS_FOLLOW] = BOOL("input.focusfollows", "Focus follows pointer",
				"Hovering a window gives it the keyboard",
				SC_BEHAVIOUR, 0),
	[S_DBLCLICK] = ENUMV("input.doubleclick", "Double-click header",
			     "What a double-click on a header does",
			     SC_BEHAVIOUR, 0, ch_dbl),
	[S_WHEEL] = INTV("input.wheelstep", "Wheel step",
			 "Rows a list scrolls per wheel notch",
			 SC_BEHAVIOUR, 3, 1, 10),
	[S_PTR_SPEED] = INTV("input.pointerspeed", "Pointer speed",
			     "Multiplier on mouse movement, 2 is 1:1",
			     SC_BEHAVIOUR, 2, 1, 6),
	[S_SOLO] = BOOL("input.solo", "Solo mode",
			"Minimise every other window when one takes focus",
			SC_BEHAVIOUR, 0),

	[S_UPDATE] = ENUMV("system.updates", "Updates",
			   "Fetch new versions, and start them next time",
			   SC_SYSTEM, 0, ch_update),
	[S_SPEED] = ENUMV("system.effects", "Effects",
			  "Light is for slow machines, UTM SE among them",
			  SC_SYSTEM, 0, ch_speed),
	[S_VOLUME] = ENUMV("sound.volume", "Volume",
			   "For everything that makes a sound",
			   SC_SYSTEM, 2, ch_volume),
	[S_SOUNDS] = BOOL("sound.system", "System sounds",
			  "Starting, notices, screenshots, emptying Trash",
			  SC_SYSTEM, 1),
	[S_LOCK] = ENUMV("system.lock", "Lock by itself",
			 "After so many minutes with nobody here",
			 SC_SAFE, 0, ch_lock),
	[S_QUIET] = BOOL("system.quiet", "Do not disturb",
			 "Notices wait in the quick settings. Alarms still ring",
			 SC_SYSTEM, 0),
	[S_SERIAL] = BOOL("system.serial", "Mirror to serial",
			  "Copy console output to COM1",
			  SC_SYSTEM, 1),
};

/* ------------------------------------------------------------------ *
 * Palettes
 * ------------------------------------------------------------------ */
u32 theme[TH_COUNT];

struct palette {
	u32 win, head, head_off, sep, field, chip;
	u32 text, text2, text3, off;
	u32 rail, track;
	u32 dwin, dhead, dhead_off, dsep, dtext, dtext2;
};

static const struct palette palettes[4] = {
	/* The three text weights are chosen against the four surfaces they
	 * land on -- window, header, inactive header and field -- so that
	 * even the lightest is 4.5:1 or better on all of them, which is
	 * the WCAG AA line for text this size. */

	/* Paper: warm off-white panels on near-black */
	{ 0xf7f5f0, 0xece9e2, 0xf2f0ea, 0xdcd8cf, 0xfffdf8, 0xe6e2d9,
	  0x16161a, 0x4a4a54, 0x68686f, 0x9a9aa4,
	  0x151518, 0x0c0c0f,
	  0x121216, 0x1c1c22, 0x18181d, 0x2e2e38, 0xe8e4dc, 0x9a9aa5 },

	/* Ink: dark panels throughout */
	{ 0x1b1b20, 0x24242b, 0x1f1f25, 0x33333d, 0x15151a, 0x2c2c35,
	  0xe9e9f0, 0xb4b4c0, 0x9090a0, 0x6a6a76,
	  0x0e0e12, 0x08080a,
	  0x121216, 0x1c1c22, 0x18181d, 0x2e2e38, 0xe8e4dc, 0x9a9aa5 },

	/* Slate: cool grey, cooler paper */
	{ 0xeef1f5, 0xdfe4ea, 0xe7ebf0, 0xc9d0da, 0xffffff, 0xdde3ea,
	  0x1a1f27, 0x444d5a, 0x5c6675, 0x929bab,
	  0x1a1f27, 0x0f1218,
	  0x151a21, 0x1f2630, 0x1a2029, 0x323b48, 0xe6ebf2, 0x9ba4b4 },

	/* Mono: maximum contrast, no mid tones */
	{ 0xffffff, 0xf0f0f0, 0xf6f6f6, 0x000000, 0xffffff, 0xe4e4e4,
	  0x000000, 0x333333, 0x5a5a5a, 0x8c8c8c,
	  0x000000, 0x1a1a1a,
	  0x000000, 0x111111, 0x0a0a0a, 0x444444, 0xffffff, 0xbbbbbb },
};

/* Each accent five ways: the colour itself, a fill that white text is
 * legible on, that fill pressed, and the accent as text on a light
 * window and on a dark one. */
static const u32 accents[6][5] = {
	{ 0xe4572e, 0xc64c28, 0xa94022, 0xad4223, 0xef5b30 },	/* vermilion */
	{ 0x4a5dd8, 0x4a5dd8, 0x3f4fb8, 0x4759cf, 0x6882ff },	/* indigo    */
	{ 0x3f8f55, 0x39824d, 0x316f42, 0x327143, 0x459d5e },	/* moss      */
	{ 0xd9930f, 0x9e6b0b, 0x875b09, 0x875b09, 0xd9930f },	/* amber     */
	{ 0x8b4bb8, 0x8b4bb8, 0x76409c, 0x8548b1, 0xb964f5 },	/* plum      */
	{ 0x1f8c8c, 0x1d8181, 0x186d6d, 0x197070, 0x229b9b },	/* teal      */
};
enum { THEME_PAPER, THEME_INK, THEME_SLATE, THEME_MONO };

u32 cfg_accent(int i)
{
	return accents[i][0];
}

/* A window of a theme: itself, its title, its words and its lines. */
void cfg_theme_sample(int t, u32 out[4])
{
	const struct palette *p = &palettes[t & 3];

	out[0] = p->win;
	out[1] = p->head;
	out[2] = p->text;
	out[3] = p->sep;
}

/* The new look has a little of the accent in all of its greys. Mono stays
 * without any. */
static void tint(void)
{
	static const struct { u8 what, much; } wash[] = {
		{ TH_WIN, 4 }, { TH_HEAD, 9 }, { TH_HEAD_OFF, 6 },
		{ TH_SEP, 17 }, { TH_CHIP, 13 }, { TH_FIELD, 0 },
		{ TH_DWIN, 5 }, { TH_DHEAD, 9 }, { TH_DHEAD_OFF, 7 },
		{ TH_DSEP, 18 },
	};
	int t = tbl[S_THEME].value, i;
	u32 a = accents[tbl[S_ACCENT].value][0];

	theme[TH_RAIL] = t == THEME_INK ? rgb_mix(0x141419, a, 8, 100)
					: 0xffffff;
	if (t == THEME_MONO)
		return;
	for (i = 0; i < (int)(sizeof(wash) / sizeof(wash[0])); i++) {
		int w = wash[i].what, dark = w >= TH_DWIN || t == THEME_INK;
		u32 base = t == THEME_PAPER && !dark ? 0xffffff :
			   dark && w >= TH_DWIN ? 0x101014 : theme[w];

		theme[w] = rgb_mix(base, a, wash[i].much, 100);
	}
}

static void theme_apply(void)
{
	const struct palette *p = &palettes[tbl[S_THEME].value];
	int a = tbl[S_ACCENT].value;

	theme[TH_WIN]       = p->win;
	theme[TH_HEAD]      = p->head;
	theme[TH_HEAD_OFF]  = p->head_off;
	theme[TH_SEP]       = p->sep;
	theme[TH_FIELD]     = p->field;
	theme[TH_CHIP]      = p->chip;
	theme[TH_TEXT]      = p->text;
	theme[TH_TEXT2]     = p->text2;
	theme[TH_TEXT3]     = p->text3;
	theme[TH_OFF]       = p->off;
	theme[TH_RAIL]      = p->rail;
	theme[TH_TRACK]     = p->track;
	/* The desktop is a gradient now, and a palette only names one
	 * colour for it. Lift the top end by a few points of each
	 * channel rather than inventing a second entry per theme: the
	 * step has to stay small enough not to band on 8 bits. */
	{
		u32 t = p->track;
		u32 r = (t >> 16) & 0xff, g = (t >> 8) & 0xff, b = t & 0xff;

		r = r + 10 > 255 ? 255 : r + 10;
		g = g + 10 > 255 ? 255 : g + 10;
		b = b + 12 > 255 ? 255 : b + 12;
		theme[TH_TRACK_TOP] = (r << 16) | (g << 8) | b;
	}
	theme[TH_DWIN]      = p->dwin;
	theme[TH_DHEAD]     = p->dhead;
	theme[TH_DHEAD_OFF] = p->dhead_off;
	theme[TH_DSEP]      = p->dsep;
	theme[TH_DTEXT]     = p->dtext;
	theme[TH_DTEXT2]    = p->dtext2;
	theme[TH_ACCENT]    = accents[a][0];
	theme[TH_FILL]      = accents[a][1];
	theme[TH_FILL_D]    = accents[a][2];
	theme[TH_ACCENT_T]  = accents[a][tbl[S_THEME].value == THEME_INK ? 4 : 3];
	theme[TH_ACCENT_D]  = accents[a][4];
	theme[TH_OK]        = 0x2f8f6f;
	theme[TH_WARN]      = 0xd99a2b;
	if (tbl[S_NEW_LOOK].value)
		tint();
}

/* ------------------------------------------------------------------ *
 * Access
 * ------------------------------------------------------------------ */
int  cfg(int id)            { return (id >= 0 && id < S_COUNT) ? tbl[id].value : 0; }
int  cfg_type(int id)       { return tbl[id].type; }
int  cfg_cat(int id)        { return tbl[id].cat; }
int  cfg_min(int id)        { return tbl[id].min; }
int  cfg_max(int id)        { return tbl[id].max; }
int  cfg_default(int id)    { return tbl[id].def; }
int  cfg_nchoices(int id)   { return tbl[id].nchoices; }
const char *cfg_key(int id)   { return tbl[id].key; }
const char *cfg_label(int id) { return tbl[id].label; }
const char *cfg_help(int id)  { return tbl[id].help; }

const char *cfg_choice(int id, int i)
{
	if (!tbl[id].choices || i < 0 || i >= tbl[id].nchoices)
		return "?";
	return tbl[id].choices[i];
}

const char *cfg_cat_name(int c)
{
	static const char *const names[SC_COUNT] = {
		"Appearance", "Layout", "Behavior", "System",
		"Security"
	};

	return (c >= 0 && c < SC_COUNT) ? names[c] : "?";
}

/* Most settings are read at draw time and need nothing but a repaint.
 * These are the ones something was derived from. */
static void apply(int id)
{
	if (id == S_THEME || id == S_ACCENT || id == S_NEW_LOOK)
		theme_apply();
	if (id == S_NEW_LOOK)
		gui_refit();
	if (id == S_SCALE)
		gui_apply_scale();
	gui_invalidate();
}

void cfg_set(int id, int v)
{
	if (id < 0 || id >= S_COUNT)
		return;
	if (v < tbl[id].min) v = tbl[id].min;
	if (v > tbl[id].max) v = tbl[id].max;
	if (tbl[id].value == v)
		return;
	tbl[id].value = (s16)v;

	apply(id);
	cfg_write_file();
}

/* Step a value: enums and bools wrap, integers saturate. */
void cfg_bump(int id, int dir)
{
	int v = tbl[id].value;

	if (tbl[id].type == ST_INT) {
		int step = (tbl[id].max - tbl[id].min) > 40 ? 10 : 1;

		cfg_set(id, v + dir * step);
		return;
	}
	v += dir;
	if (v > tbl[id].max) v = tbl[id].min;
	if (v < tbl[id].min) v = tbl[id].max;
	cfg_set(id, v);
}

int cfg_find(const char *key)
{
	int i;

	/* What they were called while they were in beta. */
	if (!strcmp(key, "beta.look"))
		return S_NEW_LOOK;
	if (!strcmp(key, "beta.glass"))
		return S_GLASS;
	for (i = 0; i < S_COUNT; i++)
		if (tbl[i].key && strcmp(tbl[i].key, key) == 0)
			return i;
	return -1;
}

const char *cfg_value_text(int id, char *buf, int n)
{
	switch (tbl[id].type) {
	case ST_BOOL:
		return tbl[id].value ? "on" : "off";
	case ST_ENUM:
		return cfg_choice(id, tbl[id].value);
	default:
		snprintf(buf, (size_t)n, "%d", tbl[id].value);
		return buf;
	}
}

void cfg_reset_all(void)
{
	int i;

	for (i = 0; i < S_COUNT; i++)
		tbl[i].value = tbl[i].def;
	dock_from(NULL);
	apply(S_THEME);
	apply(S_SCALE);
	gui_refit();
	cfg_write_file();
}

/* Write the current configuration to settings.conf. The volume takes it
 * from there, a moment later, along with anything else that changed. */
int cfg_write_file(void)
{
	char out[2400];
	char vbuf[16];
	int i, n = 0;

	n += snprintf(out + n, sizeof(out) - n,
		      "# Orvix settings\n"
		      "# read back at boot; edit by hand if you like\n\n");
	for (i = 0; i < S_COUNT && n < (int)sizeof(out) - 480; i++) {
		if (!tbl[i].key)
			continue;
		n += snprintf(out + n, sizeof(out) - n, "%-22s %s\n",
			      tbl[i].key, cfg_value_text(i, vbuf,
							 sizeof(vbuf)));
	}
	n += snprintf(out + n, sizeof(out) - n, "%-22s %s\n", "dock.apps",
		      dock_text());
	return fs_write("settings.conf", out, (u32)n);
}

/* The palette, before anything has been loaded.
 *
 * The loading screen paints long before settings_init() can run -- it
 * has to, since most of what it is reporting happens first -- and it
 * draws with the same theme[] everything else does. Without this the
 * array is all zeros for the first half of the boot, which is black
 * text on a black background: the screen looked like a hang. */
void settings_theme_defaults(void)
{
	int i;

	for (i = 0; i < S_COUNT; i++)
		tbl[i].value = tbl[i].def;
	theme_apply();
}

/* ------------------------------------------------------------------ *
 * settings.conf
 *
 * One "key value" per line, the same spelling cfg_write_file() emits,
 * so the file really is editable by hand. Unknown keys are skipped
 * rather than rejected: a settings file written by a newer build should
 * cost an older one the settings it does not know about, and nothing
 * else.
 * ------------------------------------------------------------------ */
static int cfg_parse_value(int id, const char *v)
{
	int i;

	switch (cfg_type(id)) {
	case ST_BOOL:
		if (strcmp(v, "on") == 0 || strcmp(v, "1") == 0)
			return 1;
		if (strcmp(v, "off") == 0 || strcmp(v, "0") == 0)
			return 0;
		return -1;
	case ST_ENUM:
		/* By name, because that is what was written. */
		for (i = tbl[id].min; i <= tbl[id].max; i++)
			if (strcasecmp(v, cfg_choice(id, i)) == 0)
				return i;
		return -1;
	default: {
		int n = atoi(v);

		if (n < tbl[id].min || n > tbl[id].max)
			return -1;
		return n;
	}
	}
}

static int cfg_read_file(void)
{
	struct fs_file *f = fs_find("settings.conf");
	const char *p, *end;
	int applied = 0, seen_wall = 0;

	if (!f || !f->size)
		return 0;

	p = f->data;
	end = f->data + f->size;

	while (p < end) {
		char key[32], val[400];
		int k = 0, v = 0, id, parsed;

		while (p < end && (*p == ' ' || *p == '\t'))
			p++;
		if (p < end && *p == '#') {		/* a comment line */
			while (p < end && *p != '\n')
				p++;
			p++;
			continue;
		}
		while (p < end && *p != ' ' && *p != '\t' && *p != '\n' &&
		       k < (int)sizeof(key) - 1)
			key[k++] = *p++;
		key[k] = '\0';

		while (p < end && (*p == ' ' || *p == '\t'))
			p++;
		while (p < end && *p != '\n' && *p != '\r' &&
		       v < (int)sizeof(val) - 1)
			val[v++] = *p++;
		while (v > 0 && (val[v - 1] == ' ' || val[v - 1] == '\t'))
			v--;			/* trailing space */
		val[v] = '\0';

		while (p < end && *p != '\n')
			p++;
		p++;

		if (!k || !v)
			continue;
		if (!strcmp(key, "dock.apps")) {
			dock_from(val);
			continue;
		}
		id = cfg_find(key);
		if (id < 0)
			continue;
		parsed = cfg_parse_value(id, val);
		if (parsed < 0)
			continue;
		/* As below: off was what it said unless somebody had gone
		 * and tried it, and since 2.0 it is how Orvix looks. */
		if (id == S_NEW_LOOK && !parsed && key[0] == 'b')
			continue;
		tbl[id].value = (s16)parsed;
		if (id == S_WALL)
			seen_wall = 1;
		applied++;
	}

	/* The file holds every setting, chosen or not, so one written
	 * before there was a wallpaper would hold the desktop to the old
	 * look for good. Where it still says what the old defaults said,
	 * take that as no choice having been made. */
	if (applied && !seen_wall) {
		if (tbl[S_RADIUS].value == 6)
			tbl[S_RADIUS].value = tbl[S_RADIUS].def;
		if (tbl[S_RULERS].value == 1)
			tbl[S_RULERS].value = tbl[S_RULERS].def;
		if (tbl[S_SHADOWS].value == 0)
			tbl[S_SHADOWS].value = tbl[S_SHADOWS].def;
	}
	return applied;
}

void settings_init(void)
{
	settings_theme_defaults();

	/* Defaults first, then whatever the volume remembered on top:
	 * that way a file naming half the settings leaves the rest at
	 * their defaults rather than at zero. */
	if (cfg_read_file())
		theme_apply();
	gui_apply_scale();
}
