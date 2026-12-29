// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * The headset panel's picture (hud_panel.h): hud_state in, palette indices out. Plain, still
 * and instant: every setting at once, the selected row marked, nothing animated. The layouts
 * and their constants are described in hud_panel.h.
 *
 * Pure: writes only the caller's canvas, reads only its arguments and const tables; no FP, no
 * kernel calls, no writable globals (so no .bss or .data at all). Out-of-range state values
 * are clamped, never trusted (hud.py show writes them straight from xbdm).
 */
#include "hud_panel.h"
#include "hud_text.h" /* the words, in the 8 languages, and their extra glyphs */
#include "hud_cjk.h"

/* tests/test_panel.c: every text and shape's box, to prove nothing overlaps or leaves the
 * canvas. Nothing in the plugin build. */
#ifdef HP_HOST_TEST
enum { HP_T_TEXT, HP_T_SHAPE, HP_T_BOX };
void hp_test_box(int kind, int x, int y, int w, int h, const char *what);
#define TRACE(kind, x, y, w, h, what) hp_test_box(kind, x, y, w, h, what)
#else
#define TRACE(kind, x, y, w, h, what) ((void)0)
#endif

const u32 hp_palette[HP_COLOURS] = {
	0x141414, /* HP_BG: the panel, opaque by default */
	0xc8c8c8, /* HP_LABEL: labels and values */
	0xf4f4f4, /* HP_BRIGHT: the title, the selected row, the MIC MUTED text */
	0x4a4a4a, /* HP_DIM: unlit segments, the slider track, the rule, a spent arrow */
	0x107c10, /* HP_ACCENT: Xbox green; lit segments, the knob, the selection bar */
	0xc42b1c, /* HP_WARN: the MIC MUTED box, the toast's muted dot */
	0x8c1a10, /* HP_MARK: the mute mark's dot (dark red) */
	0x9a9a9a, /* HP_MARK_TEXT: the mute mark's MUTED (grey) */
	0x6cc62e, /* HP_GOOD: AnyLink's panel: connected, working */
	0xf0c020, /* HP_CAUTION: AnyLink's panel: waiting, needs a look */
};

/* ---- the font: 5 x 7, the hud_360.c set plus '<' and '>' ------------------------------------ */
static const char FONT_CHARS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-%+:/.<>";
static const u8 FONT[][HP_TEXT_H] = {
	{ 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 }, /* A */
	{ 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E }, /* B */
	{ 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E }, /* C */
	{ 0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E }, /* D */
	{ 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F }, /* E */
	{ 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 }, /* F */
	{ 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F }, /* G */
	{ 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 }, /* H */
	{ 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E }, /* I */
	{ 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C }, /* J */
	{ 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 }, /* K */
	{ 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F }, /* L */
	{ 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 }, /* M */
	{ 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11 }, /* N */
	{ 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E }, /* O */
	{ 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 }, /* P */
	{ 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D }, /* Q */
	{ 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 }, /* R */
	{ 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E }, /* S */
	{ 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 }, /* T */
	{ 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E }, /* U */
	{ 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 }, /* V */
	{ 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A }, /* W */
	{ 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 }, /* X */
	{ 0x11, 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04 }, /* Y */
	{ 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F }, /* Z */
	{ 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E }, /* 0 */
	{ 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E }, /* 1 */
	{ 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F }, /* 2 */
	{ 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E }, /* 3 */
	{ 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 }, /* 4 */
	{ 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E }, /* 5 */
	{ 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E }, /* 6 */
	{ 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 }, /* 7 */
	{ 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E }, /* 8 */
	{ 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C }, /* 9 */
	{ 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 }, /* - */
	{ 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03 }, /* % */
	{ 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 }, /* + */
	{ 0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00 }, /* : */
	{ 0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x00 }, /* / */
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C }, /* . */
	{ 0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02 }, /* < */
	{ 0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08 }, /* > */
};
_Static_assert(sizeof(FONT) / sizeof(FONT[0]) == sizeof(FONT_CHARS) - 1, "font table");

#define FONT_N ((int)(sizeof(FONT) / sizeof(FONT[0])))
#define HT_FONT_N ((int)(sizeof(HT_FONT) / sizeof(HT_FONT[0])))
_Static_assert(HP_TEXT_H == 7, "HT_FONT's glyphs are 7 lines tall, as FONT's");

/* 0 .. FONT_N - 1: FONT; from FONT_N: hud_text.h's accented and Cyrillic capitals */
static int glyph(char ch)
{
	int k = (int)(u8)ch - 0x80;

	if (k >= 0)
		return k < HT_FONT_N ? FONT_N + k : -1;
	for (int i = 0; FONT_CHARS[i]; i++)
		if (FONT_CHARS[i] == ch)
			return i;
	return -1; /* space and anything unknown: blank */
}

static const u8 *glyph_rows(int g)
{
	return g < FONT_N ? FONT[g] : HT_FONT[g - FONT_N];
}

/* the Chinese character that starts at s (hud_cjk.h), or -1; one takes two bytes and two cells,
 * so a text's width is its length whatever it holds */
static int han(const char *s)
{
	int hi = (int)(u8)s[0], lo = (int)(u8)s[1], k = (hi - 0xC0) << 7 | (lo & 0x7F);

	return hi >= 0xC0 && lo >= 0x80 && k < HC_COUNT ? k : -1;
}

static int han_dot(int k, int r, int b)
{
	int at = r * HC_SIZE + b;

	return HC_FONT[k][at >> 3] >> (7 - (at & 7)) & 1;
}

/* the text `id` in the state's language (an unknown number: English) */
static const char *tx(const struct hud_state *s, int id)
{
	return HT_TEXT[s->lang < HT_LANGS ? s->lang : 0][id];
}

static int clampi(int v, int lo, int hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

static int text_w(const char *s)
{
	int n = 0;

	while (s[n])
		n++;
	return n ? n * 6 - 1 : 0;
}

/* ---- drawing into the canvas (clipped to w x h) ---------------------------------------------- */

static void fill(struct hp_canvas *c, int x0, int y0, int w, int h, u8 colour)
{
	int x1 = x0 + w, y1 = y0 + h;

	if (x0 < 0)
		x0 = 0;
	if (y0 < 0)
		y0 = 0;
	if (x1 > c->w)
		x1 = c->w;
	if (y1 > c->h)
		y1 = c->h;
	for (int y = y0; y < y1; y++)
		for (int x = x0; x < x1; x++)
			c->px[y * HP_W + x] = colour;
}

static void text(struct hp_canvas *c, int x, int y, const char *s, u8 colour)
{
	TRACE(HP_T_TEXT, x, y, text_w(s), HP_TEXT_H, s);
	for (int n = 0; s[n]; n++) {
		int g = glyph(s[n]), k = han(s + n);

		if (k >= 0) {
			/* a line above and one below the capitals */
			for (int r = 0; r < HC_SIZE; r++)
				for (int b = 0; b < HC_SIZE; b++)
					if (han_dot(k, r, b))
						fill(c, x + n * 6 + 1 + b, y - 1 + r, 1, 1, colour);
			n++;
			continue;
		}
		if (g < 0)
			continue;
		for (int r = 0; r < HP_TEXT_H; r++)
			for (int b = 0; b < 5; b++)
				if (glyph_rows(g)[r] & (0x10 >> b))
					fill(c, x + n * 6 + b, y + r, 1, 1, colour);
	}
}

/* a 5 x 5 disc centred on (cx, cy) */
static void dot(struct hp_canvas *c, int cx, int cy, u8 colour)
{
	TRACE(HP_T_SHAPE, cx - 2, cy - 2, 5, 5, "dot");
	fill(c, cx - 2, cy - 1, 5, 3, colour);
	fill(c, cx - 1, cy - 2, 3, 5, colour);
}

/* 10 segments across the control column, 7 x 5 units, 1 apart; `lit` of them accented */
static void meter(struct hp_canvas *c, int y, int lit)
{
	TRACE(HP_T_SHAPE, HP_CTRL_X, y + 1, 79, 5, "meter");
	lit = clampi(lit, 0, 10);
	for (int k = 0; k < 10; k++)
		fill(c, HP_CTRL_X + k * 8, y + 1, 7, 5, k < lit ? HP_ACCENT : HP_DIM);
}

/* -5 (all game) .. +5 (all chat): a track with end ticks, a taller centre tick, the knob */
static void slider(struct hp_canvas *c, int y, int pos)
{
	TRACE(HP_T_SHAPE, HP_CTRL_X, y, HP_CTRL_W, HP_TEXT_H, "slider");
	int mid = HP_CTRL_X + HP_CTRL_W / 2, cx = mid + clampi(pos, -5, 5) * 7;

	fill(c, HP_CTRL_X, y + 3, HP_CTRL_W, 1, HP_DIM);
	fill(c, HP_CTRL_X, y + 2, 1, 3, HP_DIM);
	fill(c, HP_CTRL_X + HP_CTRL_W - 1, y + 2, 1, 3, HP_DIM);
	fill(c, mid, y, 1, HP_TEXT_H, HP_LABEL);
	dot(c, cx, y + 3, HP_ACCENT);
}

/* up to 8 small squares: consoles heard on the team channel, accented while talking */
static void peers(struct hp_canvas *c, int y, int n, u8 talking)
{
	TRACE(HP_T_SHAPE, HP_CTRL_X, y + 2, 8 * 8 - 5, 3, "peers");
	n = clampi(n, 0, 8);
	for (int k = 0; k < n; k++)
		fill(c, HP_CTRL_X + k * 8, y + 2, 3, 3, talking >> k & 1 ? HP_ACCENT : HP_LABEL);
}

/* a small unsigned number as text; buf holds at least 4 */
static const char *num(char *buf, int v)
{
	int i = 0;

	v = clampi(v, 0, 999);
	if (v >= 100)
		buf[i++] = (char)('0' + v / 100);
	if (v >= 10)
		buf[i++] = (char)('0' + v / 10 % 10);
	buf[i++] = (char)('0' + v % 10);
	buf[i] = 0;
	return buf;
}

/* ---- the rows ------------------------------------------------------------------------------- */

static const u8 ROW_LABEL[HUD_ROWS] = {
	HT_BALANCE, HT_VOLUME, HT_SIDETONE, HT_MIC_VOL, HT_GATE, HT_TONE, HT_TEAM_VOL, HT_TEAM_CH,
	HT_MIC_TEST, HT_PRESET, HT_SURROUND, HT_BASS, HT_MIDS, HT_TREBLE, HT_DEMO,
};

/* the help line: what the selected row does, in words a player knows (at most HP_HELP_COLS,
 * 36 characters). PRESET's is shown only when the selected preset has
 * no description (row_help). */
static const u8 ROW_HELP[HUD_ROWS] = {
	HT_H_BALANCE, HT_H_VOLUME, HT_H_SIDETONE, HT_H_MIC_VOL, HT_H_GATE, HT_H_TONE,
	HT_H_TEAM_VOL, HT_H_TEAM_CH, HT_H_MIC_TEST, HT_H_PRESET, HT_H_SURROUND,
	/* CUSTOM's controls: what Left / Right change, as a player hears it (no frequencies) */
	HT_H_BASS, HT_H_MIDS, HT_H_TREBLE, HT_H_DEMO,
};

static int mictest_of(const struct hud_state *s)
{
	return s->mictest <= HUD_MT_READY ? s->mictest : HUD_MT_IDLE;
}

/* the AUTO values (MIC VOLUME and NOISE GATE) can be picked: panel_360.c publishes
 * mic_auto_level 0 ("unknown") while they cannot. Only the arrows depend on it. */
static int auto_offered(const struct hud_state *s)
{
	return s->mic_auto_level != 0;
}

/* the selected preset is CUSTOM: its index is after the file's presets */
static int preset_custom(const struct hud_state *s)
{
	return s->preset_flags & HUD_PF_CUSTOM && s->preset == s->preset_count + 1;
}

/* the help line's text for the selected row (buf: HP_HELP_COLS + 1, for a description) */
static const char *row_help(const struct hud_state *s, int row, char *buf)
{
	switch (row) {
	case HUD_ROW_MICTEST:
		switch (mictest_of(s)) {
		case HUD_MT_RECORDING:
			return tx(s, HT_MT_REC);
		case HUD_MT_PLAYING:
			return tx(s, HT_MT_PLAY);
		case HUD_MT_PAUSED:
			return tx(s, HT_MT_PAUSED);
		case HUD_MT_READY:
			return tx(s, HT_MT_READY);
		}
		if (s->muted)
			return tx(s, HT_MT_UNMUTE);
		break;
	case HUD_ROW_MIC:
		if (s->mic_level == HUD_MIC_AUTO)
			return tx(s, HT_H_MIC_AUTO);
		break;
	case HUD_ROW_DEMO:
		if (s->demo)
			return tx(s, HT_H_DEMO_ON);
		break;
	case HUD_ROW_PRESET:
		if (!s->preset_count && !(s->preset_flags & HUD_PF_CUSTOM))
			return tx(s, HT_NO_PRESETS);
		/* what the selected preset sounds like, in place of what the row is. FLAT's and
		 * CUSTOM's are ours, so in the player's language; the rest is the file's text */
		if (s->desc[0] && !s->preset)
			return tx(s, HT_D_FLAT);
		if (s->desc[0] && preset_custom(s))
			return tx(s, HT_D_CUSTOM);
		if (hp_help_cut(s->desc, buf))
			return buf;
		break;
	}
	return tx(s, ROW_HELP[row]);
}

/* row `row`'s label and its colour (the selected row's is bright) */
static const char *row_label(const struct hud_state *s, int row, int sel, u8 *ink)
{
	*ink = sel ? HP_BRIGHT : HP_LABEL;
	if (row == HUD_ROW_DEMO && s->demo)
		*ink = HP_ACCENT; /* playing, as MIC TEST's PLAYING */
	if (row != HUD_ROW_MICTEST)
		return tx(s, ROW_LABEL[row]);
	switch (mictest_of(s)) {
	case HUD_MT_RECORDING:
		*ink = HP_WARN;
		return tx(s, HT_RECORDING);
	case HUD_MT_PLAYING:
		*ink = HP_ACCENT;
		return tx(s, HT_PLAYING);
	case HUD_MT_PAUSED:
		return tx(s, HT_PAUSED);
	case HUD_MT_READY:
		return tx(s, HT_CLIP);
	}
	return tx(s, ROW_LABEL[row]);
}

/* a thin bar across the control column, `pct` % of it accented */
static void progress(struct hp_canvas *c, int y, int pct)
{
	TRACE(HP_T_SHAPE, HP_CTRL_X, y + 2, HP_CTRL_W, 3, "progress");
	fill(c, HP_CTRL_X, y + 2, HP_CTRL_W, 3, HP_DIM);
	fill(c, HP_CTRL_X, y + 2, HP_CTRL_W * clampi(pct, 0, 100) / 100, 3, HP_ACCENT);
}

/* CUSTOM's -6..+6: 6 segments each side of a centre tick, lit from the centre out to v (a
 * bar that grows left for a cut and right for a boost reads at a glance, even at 480p) */
static void cbar(struct hp_canvas *c, int y, int v)
{
	TRACE(HP_T_SHAPE, HP_CTRL_X, y, HP_CTRL_W, HP_TEXT_H, "custom bar");
	v = clampi(v, -HP_CBAR_STEPS, HP_CBAR_STEPS);
	fill(c, HP_CBAR_MID, y, 1, HP_TEXT_H, HP_LABEL);
	for (int k = 1; k <= HP_CBAR_STEPS; k++) {
		int off = 2 + (k - 1) * 6;

		fill(c, HP_CBAR_MID - off - HP_CBAR_SEG + 1, y + 1, HP_CBAR_SEG, 5,
		     v <= -k ? HP_ACCENT : HP_DIM);
		fill(c, HP_CBAR_MID + off, y + 1, HP_CBAR_SEG, 5, v >= k ? HP_ACCENT : HP_DIM);
	}
}

/* `s` copied to buf; its length */
static int put(char *buf, const char *s)
{
	int n = 0;

	for (; s[n]; n++)
		buf[n] = s[n];
	buf[n] = 0;
	return n;
}

/* v followed by `tail` (buf: at least 12) */
static const char *num_with(char *buf, int v, const char *tail)
{
	int n = 0;

	num(buf, v);
	while (buf[n])
		n++;
	for (int i = 0; tail[i] && n < 11; i++)
		buf[n++] = tail[i];
	buf[n] = 0;
	return buf;
}

#define VAL_BUF (HUD_NAME_LEN + 4) /* row_draw's text: a preset name, or at most 11 */

/* row `row`'s control, at text line y; its value as text (buf: VAL_BUF) and where it stands
 * in its range (for the arrows) */
static const char *row_draw(struct hp_canvas *c, const struct hud_state *s, int row, int y,
			    char *buf, int *at_min, int *at_max)
{
	/* by HUD_GATE_* (stored number): OFF, 1, 2, AUTO, 3, 4 */
	static const char *const GATE[6] = { "", "1", "2", "", "3", "4" }; /* "": in words */
	static const char *const TONE[3] = { "", "440 HZ", "1 KHZ" };
	int v, hi;

	switch (row) {
	case HUD_ROW_BALANCE:
		v = clampi(s->balance, -5, 5);
		slider(c, y, v);
		*at_min = v == -5;
		*at_max = v == 5;
		if (!v)
			return tx(s, HT_EVEN);
		/* the side that is louder, and by how many steps: GAME 3, CHAT 5 */
		hi = put(buf, tx(s, v < 0 ? HT_GAME : HT_CHAT));
		buf[hi] = ' ';
		buf[hi + 1] = (char)('0' + (v < 0 ? -v : v));
		buf[hi + 2] = 0;
		return buf;
	case HUD_ROW_VOLUME:
		v = clampi(s->volume, 0, 10);
		meter(c, y, v);
		*at_min = v == 0;
		*at_max = v == 10;
		return num(buf, v);
	case HUD_ROW_SIDETONE:
		v = clampi(s->sidetone, 0, 10);
		meter(c, y, v);
		*at_min = v == 0;
		*at_max = v == 10;
		return v ? num(buf, v) : tx(s, HT_OFF);
	case HUD_ROW_MIC:
		/* MIC VOLUME: the control is the live mic meter (after this volume, before the
		 * noise gate: what the teammates get while they hear you), in AUTO too; the
		 * value is the setting. AUTO sits left of 1. */
		meter(c, y, s->mic_vu);
		if (s->mic_level == HUD_MIC_AUTO) {
			*at_min = 1;
			*at_max = 0;
			return tx(s, HT_AUTO);
		}
		v = clampi(s->mic_level, 1, 10);
		*at_min = v == 1 && !auto_offered(s);
		*at_max = v == 10;
		return num(buf, v);
	case HUD_ROW_GATE:
		/* the dot is lit while the gate passes the mic. The panel's order is AUTO, OFF,
		 * 1, 2, 3, 4 (panel_360.c); the stored numbers are HUD_GATE_*. */
		dot(c, HP_CTRL_X + 2, y + 3, s->gate_open ? HP_ACCENT : HP_DIM);
		v = clampi(s->gate, 0, 5);
		*at_min = v == HUD_GATE_AUTO || (v == HUD_GATE_OFF && !auto_offered(s));
		*at_max = v == HUD_GATE_4;
		return v == HUD_GATE_OFF ? tx(s, HT_OFF) : v == HUD_GATE_AUTO ? tx(s, HT_AUTO) : GATE[v];
	case HUD_ROW_PRESET:
		/* FLAT, CUSTOM if offered (its index is after the presets, its place in the walk
		 * right after FLAT: panel_360.c preset_pos), then the presets by name; drawn
		 * across both columns (build_panel) */
		hi = s->preset_count + (s->preset_flags & HUD_PF_CUSTOM ? 1 : 0);
		v = clampi(s->preset, 0, hi);
		*at_min = v == 0;
		*at_max = s->preset_flags & HUD_PF_CUSTOM ? v == (s->preset_count ? s->preset_count : hi)
							  : v >= hi;
		if (!v || !s->preset_name[0])
			return tx(s, HT_FLAT);
		if (preset_custom(s))
			return tx(s, HT_CUSTOM);
		for (v = 0; v < HUD_NAME_LEN && s->preset_name[v]; v++)
			buf[v] = s->preset_name[v]; /* not NUL-terminated when all 20 are used */
		buf[v] = 0;
		return buf;
	case HUD_ROW_SURROUND:
		/* the dot is lit while the game sends sound on its centre / surround channels */
		dot(c, HP_CTRL_X + 2, y + 3, s->surround_live ? HP_ACCENT : HP_DIM);
		v = s->surround != 0;
		*at_min = !v;
		*at_max = v;
		return tx(s, v ? HT_ON : HT_OFF);
	case HUD_ROW_DEMO:
		/* Right plays; while it plays, Left and Right both stop it */
		*at_min = !s->demo;
		*at_max = 0;
		if (!s->demo)
			return tx(s, HT_PLAY);
		v = put(buf, tx(s, HT_PLAYING));
		buf[v++] = ' ';
		num_with(buf + v, clampi(s->demo_secs, 0, 99), tx(s, HT_SEC));
		return buf;
	case HUD_ROW_BASS:
	case HUD_ROW_MIDS:
	case HUD_ROW_TREBLE:
		/* CUSTOM's steps: the bar, and the step signed (+3, 0, -2) */
		v = clampi(s->custom[row - HUD_ROW_BASS], -HP_CBAR_STEPS, HP_CBAR_STEPS);
		cbar(c, y, v);
		*at_min = v == -HP_CBAR_STEPS;
		*at_max = v == HP_CBAR_STEPS;
		if (!v)
			return "0";
		buf[0] = v < 0 ? '-' : '+';
		num(buf + 1, v < 0 ? -v : v);
		return buf;
	case HUD_ROW_TONE:
		v = clampi(s->tone, 0, 2);
		*at_min = v == 0;
		*at_max = v == 2;
		return v ? TONE[v] : tx(s, HT_OFF);
	case HUD_ROW_TEAM:
		v = clampi(s->team_level, 0, 10);
		meter(c, y, v);
		*at_min = v == 0;
		*at_max = v == 10;
		return num(buf, v);
	case HUD_ROW_MICTEST:
		/* Right: record, stop and play, pause, play on, play again (not while muted and
		 * idle); Left: discard (nothing to discard while idle) */
		*at_min = *at_max = 0;
		switch (mictest_of(s)) {
		case HUD_MT_RECORDING:
			meter(c, y, s->mic_vu); /* the live mic, as on MIC VOLUME */
			return num_with(buf, clampi(s->mictest_secs, 0, 99), tx(s, HT_SEC));
		case HUD_MT_PLAYING:
		case HUD_MT_PAUSED:
			progress(c, y, s->mictest_pct);
			return num_with(buf, clampi(s->mictest_pct, 0, 100), "%");
		case HUD_MT_READY:
			return num_with(buf, clampi(s->mictest_secs, 0, 99), tx(s, HT_SEC));
		}
		*at_min = 1;
		*at_max = s->muted != 0;
		return tx(s, s->muted ? HT_V_MUTED : HT_V_READY);
	default: /* HUD_ROW_CHANNEL */
		v = clampi(s->channel, 0, 8);
		if (v)
			peers(c, y, s->team_peers, s->team_talking);
		*at_min = v == 0;
		*at_max = v == 8;
		return v ? num(buf, v) : tx(s, HT_OFF);
	}
}

/* ---- the description in the help line ------------------------------------------------------ */

int hp_help_cut(const char *s, char *out)
{
	int n = 0, end = 0;

	while (n < HUD_DESC_LEN - 1 && s[n])
		n++;
	if (n > HP_HELP_COLS) {
		/* the last space that ends a whole word inside the line; none (one long first
		 * word): cut it at the line's end, so nothing is ever drawn past the panel */
		for (int i = HP_HELP_COLS; i > 0 && !end; i--)
			if (s[i] == ' ' && s[i - 1] != ' ')
				end = i;
		n = end ? end : HP_HELP_COLS;
	}
	while (n > 0 && s[n - 1] == ' ')
		n--;
	for (int i = 0; i < n; i++)
		out[i] = s[i];
	out[n] = 0;
	return n;
}

static void build_panel(struct hp_canvas *c, const struct hud_state *s)
{
	int line = 0, cur = s->cursor, y_last = -1;
	u32 rows = hud_rows(s);
	char help[HP_HELP_COLS + 1];

	text(c, HP_TITLE_X, HP_TITLE_Y, tx(s, HT_HEADSET), HP_BRIGHT);
	if (s->muted) {
		int x = HP_W - HP_TITLE_X - HP_MUTE_W;

		TRACE(HP_T_BOX, x, HP_TITLE_Y - 2, HP_MUTE_W, HP_MUTE_H, "mute box");
		fill(c, x, HP_TITLE_Y - 2, HP_MUTE_W, HP_MUTE_H, HP_WARN);
		text(c, x + (HP_MUTE_W - text_w(tx(s, HT_MIC_MUTED))) / 2, HP_TITLE_Y,
		     tx(s, HT_MIC_MUTED), HP_BRIGHT);
	}
	fill(c, HP_TITLE_X, HP_RULE_Y, HP_W - 2 * HP_TITLE_X, 1, HP_DIM);

	for (int i = 0; i < HUD_ROWS; i++) {
		int row = hud_row_order[i];
		int y = HP_ROW0_Y + line * HP_ROW_PITCH, sel = row == cur, lo = 0, hi = 0;
		int lt = HP_LT_X, vx = HP_VAL_X, vw = HP_VAL_W;
		u8 ink = sel ? HP_BRIGHT : HP_LABEL, lab;
		char buf[VAL_BUF];
		const char *val, *name;

		if (!(rows >> row & 1))
			continue;
		line++;
		y_last = y;
		if (sel)
			fill(c, HP_BAR_X, y - 1, HP_BAR_W, HP_BAR_H, HP_ACCENT);
		name = row_label(s, row, sel, &lab);
		/* CUSTOM's rows one character in: they are PRESET's, not rows of their own */
		text(c, HUD_ROWS_CUSTOM >> row & 1 ? HP_SUB_X : HP_LABEL_X, y, name, lab);
		val = row_draw(c, s, row, y, buf, &lo, &hi);
		if (row == HUD_ROW_PRESET) {
			/* the name is wide (up to 20 characters): across the control and value
			 * columns, its '<' moved left of it */
			lt = HP_NAME_X - 8;
			vx = HP_NAME_X;
			vw = HP_NAME_W;
		} else if (row == HUD_ROW_DEMO) {
			/* the label runs into the control column: the value sits right of it */
			lt = HP_DEMO_X - 8;
			vx = HP_DEMO_X;
			vw = HP_DEMO_W;
		} else if (text_w(val) > vw) {
			/* BALANCE where "game" has five letters (JUEGO 3): one more character than
			 * the column holds, so its '<' steps left of it */
			lt = vx + (vw - text_w(val)) / 2 - 8;
		}
		text(c, vx + (vw - text_w(val)) / 2, y, val, ink);
		if (sel) {
			text(c, lt, y, "<", lo ? HP_DIM : HP_BRIGHT);
			text(c, HP_GT_X, y, ">", hi ? HP_DIM : HP_BRIGHT);
		}
	}
	if (y_last < 0)
		return;
	/* the help line: what the selected row does (blank if it isn't shown) */
	fill(c, HP_TITLE_X, y_last + HP_HELP_RULE, HP_W - 2 * HP_TITLE_X, 1, HP_DIM);
	if (cur >= 0 && cur < HUD_ROWS && (rows >> cur & 1))
		text(c, HP_LABEL_X, y_last + HP_HELP_GAP, row_help(s, cur, help), HP_LABEL);
}

/* ---- the anchor text: the layout's first text, which carries the sentinels ------------------ */

struct anchor {
	const char *s;
	int x, y;
	char buf[24];
};

/* a toast that shows the mic test (the panel was let go of while one records or plays)
 * instead of the mute: no `flash` (hud_360.h). Paused or held: no toast (the clip is gone
 * once the panel has closed, xd_mictest_panel_closed). */
static int toast_mictest(const struct hud_state *s)
{
	return s->visible == HUD_TOAST && !s->flash &&
	       (mictest_of(s) == HUD_MT_RECORDING || mictest_of(s) == HUD_MT_PLAYING);
}

/* the mic test toast's text: REC 9 SEC / PLAYING 40% (buf: at least 24) */
static const char *mictest_toast(const struct hud_state *s, char *buf)
{
	bool rec = mictest_of(s) == HUD_MT_RECORDING;
	int n = put(buf, tx(s, rec ? HT_REC : HT_PLAYING));

	buf[n++] = ' ';
	if (rec)
		num_with(buf + n, clampi(s->mictest_secs, 0, 99), tx(s, HT_SEC));
	else
		num_with(buf + n, clampi(s->mictest_pct, 0, 100), "%");
	return buf;
}

/* the mute mark's burn-in steps (badge_shift): one unit each, around a 2 x 2 square */
static const u8 BADGE_SHIFT[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };

/* ---- AnyLink 360's panel (HUD_ANYLINK) ------------------------------------------------------ */
#define AL_H 148
#define AL_X 12
#define AL_R (HP_W - AL_X)       /* right edge of values and bars */
#define AL_TITLE "ANYLINK 360"
#define AL_TITLE_Y 5
#define AL_TAB_Y 19
#define AL_ROW0_Y 36
#define AL_PITCH 12
#define AL_SEGS 20
#define AL_BAR_X (AL_R - AL_SEGS * 6 + 1)
#define AL_HELP_Y 125

/* 7 x 7, by HUD_AL_I_* - 1 */
static const u8 AL_ICON[][7] = {
	{ 0x1C, 0x22, 0x41, 0x41, 0x63, 0x63, 0x63 }, /* headphones */
	{ 0x00, 0x3E, 0x55, 0x7F, 0x77, 0x63, 0x41 }, /* controller */
	{ 0x00, 0x7F, 0x55, 0x7F, 0x55, 0x63, 0x7F }, /* keyboard */
	{ 0x1C, 0x2A, 0x2A, 0x22, 0x22, 0x22, 0x1C }, /* mouse */
	{ 0x18, 0x54, 0x38, 0x10, 0x38, 0x54, 0x18 }, /* Bluetooth */
	{ 0x1C, 0x1C, 0x5D, 0x5D, 0x3E, 0x08, 0x1C }, /* microphone */
	{ 0x3E, 0x41, 0x1C, 0x22, 0x08, 0x1C, 0x08 }, /* Wi-Fi */
};

static u8 al_ink(int ink)
{
	static const u8 INK[5] = { HP_LABEL, HP_GOOD, HP_CAUTION, HP_WARN, HP_DIM };

	return INK[clampi(ink, 0, 4)];
}

static void al_icon(struct hp_canvas *c, int x, int y, int icon, u8 colour)
{
	if (icon < 1 || icon > (int)(sizeof(AL_ICON) / sizeof(AL_ICON[0])))
		return;
	TRACE(HP_T_SHAPE, x, y, 7, 7, "icon");
	for (int r = 0; r < 7; r++)
		for (int b = 0; b < 7; b++)
			if (AL_ICON[icon - 1][r] & (0x40 >> b))
				fill(c, x + b, y + r, 1, 1, colour);
}

/* s (at most cap - 1 characters, never trusted to end) cut to w units, at x */
static int al_text(struct hp_canvas *c, int x, int y, const char *s, int cap, int w, u8 colour)
{
	char buf[40];
	int n = 0;

	while (n < cap - 1 && n < 39 && s[n] && (n + 1) * 6 - 1 <= w) {
		buf[n] = s[n];
		n++;
		if ((u8)buf[n - 1] < 0xC0)
			continue;
		/* a Chinese character: both bytes or none */
		if (n >= cap - 1 || n >= 39 || !s[n] || (n + 1) * 6 - 1 > w) {
			n--;
			break;
		}
		buf[n] = s[n];
		n++;
	}
	buf[n] = 0;
	text(c, x, y, buf, colour);
	return n ? n * 6 - 1 : 0;
}

static int al_len(const char *s, int cap)
{
	int n = 0;

	while (n < cap - 1 && s[n])
		n++;
	return n ? n * 6 - 1 : 0;
}

static void build_anylink(struct hp_canvas *c, const struct hud_al *a)
{
	static const u8 STATE[4] = { HUD_AL_I_BT, HUD_AL_I_MIC, HUD_AL_I_AUDIO, HUD_AL_I_WIFI };
	int x, gap, sum = 0, rows = clampi(a->rows, 0, HUD_AL_ROWS);

	fill(c, 2, 0, HP_W - 4, 2, HP_ACCENT);
	text(c, AL_X, AL_TITLE_Y, AL_TITLE, HP_BRIGHT);
	for (int i = 0; i < 4; i++)
		al_icon(c, AL_R - 43 + i * 12, AL_TITLE_Y, STATE[i], al_ink(a->state[i]));

	/* the tabs, spread between LB and RB */
	text(c, AL_X, AL_TAB_Y, "LB", HP_MARK_TEXT);
	text(c, AL_R - 11, AL_TAB_Y, "RB", HP_MARK_TEXT);
	for (int i = 0; i < 4; i++)
		sum += al_len(a->tabs[i], 12);
	gap = clampi((AL_R - AL_X - 22 - sum) / 5, 1, 20);
	x = AL_X + 11 + gap;
	for (int i = 0; i < 4; i++) {
		int w = al_text(c, x, AL_TAB_Y, a->tabs[i], 12, HP_W, i == a->tab ? HP_BRIGHT : HP_MARK_TEXT);

		if (i == a->tab)
			fill(c, x, AL_TAB_Y + 9, w, 2, HP_ACCENT);
		x += w + gap;
	}
	fill(c, AL_X, AL_TAB_Y + 12, AL_R - AL_X, 1, HP_DIM);

	for (int r = 0; r < rows; r++) {
		const struct hud_al_row *q = &a->row[r];
		int y = AL_ROW0_Y + r * AL_PITCH, right = AL_R;
		u8 ink = r == a->sel ? HP_BRIGHT : HP_LABEL;

		x = AL_X;
		if (r == a->sel)
			fill(c, 4, y - 1, 3, 9, HP_ACCENT);
		if (q->icon) {
			al_icon(c, x, y, q->icon, ink);
			x += 11;
		}
		if (q->bar <= 100) {
			int lit = (q->bar + 4) / 5;

			TRACE(HP_T_SHAPE, AL_BAR_X, y, AL_SEGS * 6 - 1, 7, "bar");
			for (int k = 0; k < AL_SEGS; k++)
				fill(c, AL_BAR_X + k * 6, y, 5, 7,
				     k >= lit ? HP_DIM : q->ink == HUD_AL_BAD ? HP_MARK : HP_ACCENT);
			right = AL_BAR_X - 5;
		} else if (q->value[0]) {
			right = AL_R - al_len(q->value, 16);
			al_text(c, right, y, q->value, 16, HP_W, al_ink(q->ink));
			right -= 6;
		}
		al_text(c, x, y, q->text, 28, right - x, ink);
	}
	for (int k = 0; k < 3; k++) {
		if (a->more & 1)
			fill(c, HP_W - 7 - k, AL_ROW0_Y + k, 1 + 2 * k, 1, HP_LABEL);
		if (a->more & 2)
			fill(c, HP_W - 7 - k, AL_ROW0_Y + (HUD_AL_ROWS - 1) * AL_PITCH + 6 - k, 1 + 2 * k, 1, HP_LABEL);
	}

	fill(c, AL_X, AL_HELP_Y - 5, AL_R - AL_X, 1, HP_DIM);
	al_text(c, AL_X, AL_HELP_Y, a->help[0], 38, AL_R - AL_X, HP_LABEL);
	if (a->notice[0]) {
		fill(c, 4, AL_HELP_Y + 10, 3, 9, HP_GOOD);
		al_text(c, AL_X, AL_HELP_Y + 11, a->notice, 38, AL_R - AL_X, HP_BRIGHT);
	} else {
		al_text(c, AL_X, AL_HELP_Y + 11, a->help[1], 38, AL_R - AL_X, HP_LABEL);
	}
}

/* 0 = nothing to show; else the canvas size and its anchor text */
static int layout(const struct hud_state *s, int *w, int *h, struct anchor *a)
{
	if (s->visible == HUD_ANYLINK) {
		*w = HP_W;
		*h = AL_H;
		a->s = AL_TITLE;
		a->x = AL_X;
		a->y = AL_TITLE_Y;
		return 1;
	}
	if (s->visible == HUD_PANEL && s->headset) {
		*w = HP_W;
		*h = hp_panel_h(hud_rows(s));
		a->s = tx(s, HT_HEADSET);
		a->x = HP_TITLE_X;
		a->y = HP_TITLE_Y;
		return 1;
	}
	if (s->visible == HUD_PANEL || s->visible == HUD_TOAST) {
		/* the toast: a dot, a 4-unit gap, the text; centred together */
		int dw = s->visible == HUD_TOAST ? 9 : 0;

		*w = HP_SMALL_W;
		*h = HP_SMALL_H;
		if (toast_mictest(s))
			a->s = mictest_toast(s, a->buf);
		else
			a->s = tx(s, s->visible == HUD_PANEL ? HT_NO_HEADSET : s->muted ? HT_MIC_MUTED : HT_MIC_ON);
		a->x = (HP_SMALL_W - dw - text_w(a->s)) / 2 + dw;
		a->y = (HP_SMALL_H - HP_TEXT_H) / 2;
		return 1;
	}
	if (s->visible == HUD_BADGE && (s->badge & HUD_BADGE_MUTED)) {
		const u8 *d = BADGE_SHIFT[s->badge_shift & 3];

		*w = HP_BADGE_W;
		*h = HP_BADGE_H;
		a->s = tx(s, HT_BADGE);
		a->x = HP_BADGE_X + d[0] + HP_BADGE_TEXT;
		a->y = HP_BADGE_Y + d[1];
		return 1;
	}
	*w = *h = 0;
	return 0;
}

/* the mute mark: a one-unit shadow first (right and down), then the ink over it, so it
 * reads on a bright picture as well as a dark one without a box */
static void build_badge(struct hp_canvas *c, const struct anchor *a)
{
	int x = a->x - HP_BADGE_TEXT, y = a->y;

	dot(c, x + 3, y + 4, HP_BG);
	text(c, a->x + 1, y + 1, a->s, HP_BG);
	dot(c, x + 2, y + 3, HP_MARK);
	text(c, a->x, y, a->s, HP_MARK_TEXT);
}

void hp_build(struct hp_canvas *c, const struct hud_state *s)
{
	struct anchor a;
	int w, h, badge = s->visible == HUD_BADGE;

	layout(s, &w, &h, &a);
	c->w = (u16)w;
	c->h = (u16)h;
	c->anchor = badge ? HP_ANCHOR_BADGE : s->visible == HUD_ANYLINK ? HP_ANCHOR_ANYLINK
								       : HP_ANCHOR_BOTTOM_CENTRE;
	/* the mark has no background: transparent but for its ink and shadow */
	for (int y = 0; y < h; y++)
		for (int x = 0; x < HP_W; x++)
			c->px[y * HP_W + x] = x < w && !badge ? HP_BG : HP_CLEAR;
	if (!w)
		return;
	if (badge) {
		build_badge(c, &a);
		return;
	}
	/* rounded corners */
	c->px[0] = c->px[w - 1] = HP_CLEAR;
	c->px[(h - 1) * HP_W] = c->px[(h - 1) * HP_W + w - 1] = HP_CLEAR;

	if (s->visible == HUD_ANYLINK) {
		build_anylink(c, &s->al);
	} else if (s->visible == HUD_PANEL && s->headset) {
		build_panel(c, s);
	} else if (s->visible == HUD_PANEL) {
		text(c, a.x, a.y, a.s, HP_LABEL);
	} else if (toast_mictest(s)) {
		dot(c, a.x - 7, a.y + 3, mictest_of(s) == HUD_MT_RECORDING ? HP_WARN : HP_ACCENT);
		text(c, a.x, a.y, a.s, HP_BRIGHT);
	} else {
		dot(c, a.x - 7, a.y + 3, s->muted ? HP_WARN : HP_ACCENT);
		text(c, a.x, a.y, a.s, HP_BRIGHT);
	}
}

void hp_sentinels(const struct hud_state *s, u16 xy[4][2])
{
	struct anchor a;
	int w, h, k = 0;

	for (int i = 0; i < 4; i++)
		xy[i][0] = xy[i][1] = 0;
	if (!layout(s, &w, &h, &a))
		return;
	/* the anchor text's first four lit pixels in scan order (each string has more) */
	for (int r = -1; r <= HP_TEXT_H && k < 4; r++)
		for (int n = 0; a.s[n] && k < 4; n++) {
			int g = glyph(a.s[n]), t = han(a.s + n);

			if (t >= 0) {
				for (int b = 0; b < HC_SIZE && k < 4; b++)
					if (han_dot(t, r + 1, b)) {
						xy[k][0] = (u16)(a.x + n * 6 + 1 + b);
						xy[k][1] = (u16)(a.y + r);
						k++;
					}
				n++;
				continue;
			}

			if (g < 0 || r < 0 || r >= HP_TEXT_H)
				continue;
			for (int b = 0; b < 5 && k < 4; b++)
				if (glyph_rows(g)[r] & (0x10 >> b)) {
					xy[k][0] = (u16)(a.x + n * 6 + b);
					xy[k][1] = (u16)(a.y + r);
					k++;
				}
		}
}
