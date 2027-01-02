// SPDX-License-Identifier: GPL-3.0-or-later
// W8b: el HUD de AmpJack en los 8 idiomas (el panel de AnyLink: test_guide_tabs.cpp). Dibuja todos los
// estados del panel con hud_panel.c real y comprueba que nada se pisa ni se sale,
// que cada letra tiene glifo y que los centinelas caen sobre el texto.
//   cl /EHsc /I. tests\host\test_hud_language.cpp
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#define _Static_assert(c, m) static_assert(c, m)
static inline unsigned aj_ctz32(unsigned v) { unsigned n = 0; while (v && !(v & 1u)) { v >>= 1; ++n; } return n; }
static inline unsigned short aj_bswap16(unsigned short v) { return (unsigned short)(v << 8 | v >> 8); }
#define HP_HOST_TEST 1
#include "src/ampjack/xbox360/hud_panel.c"
#include "src/lang.h"

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const char* what, int lang, int n) {
    ++g_checks;
    if (!ok && ++g_fails < 40) printf("FAIL lang=%d caso=%d: %s\n", lang, n, what);
}

struct Box { int kind, x, y, w, h; char what[64]; };
static Box g_box[256];
static int g_boxes = 0;
void hp_test_box(int kind, int x, int y, int w, int h, const char* what) {
    if (g_boxes >= 256) return;
    Box& b = g_box[g_boxes++];
    b.kind = kind; b.x = x; b.y = y; b.w = w; b.h = h;
    _snprintf(b.what, sizeof(b.what) - 1, "%s", what);
    b.what[sizeof(b.what) - 1] = '\0';
}

// Cada letra tiene dibujo; una china son dos bytes seguidos.
static bool Drawn(const char* p) {
    for (; *p; ++p) {
        if (han(p) >= 0) ++p;
        else if (*p != ' ' && glyph(*p) < 0) return false;
    }
    return true;
}

static struct hp_canvas g_c;
static int g_case = 0;

static void Draw(struct hud_state& s, int lang) {
    ++g_case;
    s.lang = (u8)lang;
    g_boxes = 0;
    hp_build(&g_c, &s);
    // La marca de silencio y el recuadro MIC MUTED se dibujan encima a proposito.
    const bool badge = s.visible == HUD_BADGE;
    for (int i = 0; i < g_boxes; ++i) {
        const Box& a = g_box[i];
        ck(a.x >= 0 && a.y >= 0 && a.x + a.w <= g_c.w && a.y + a.h <= g_c.h, a.what, lang, g_case);
        if (a.kind == HP_T_TEXT)
            ck(Drawn(a.what), "letra sin glifo", lang, g_case);
        for (int j = i + 1; j < g_boxes && !badge; ++j) {
            const Box& b = g_box[j];
            if (a.kind == HP_T_SHAPE && b.kind == HP_T_SHAPE) continue; // el mando sobre su guia
            if (a.kind == HP_T_BOX || b.kind == HP_T_BOX) {
                const Box& o = a.kind == HP_T_BOX ? a : b;
                const Box& t = a.kind == HP_T_BOX ? b : a;
                const bool out = t.x >= o.x + o.w || t.x + t.w <= o.x || t.y >= o.y + o.h || t.y + t.h <= o.y;
                ck(out || (t.x > o.x && t.x + t.w < o.x + o.w), t.what, lang, g_case);
                continue;
            }
            // '<' y '>' dejan en blanco su primera columna: basta con no tocarse.
            const bool apart = a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y;
            ck(apart, a.what, lang, g_case);
        }
    }
    u16 xy[4][2];
    hp_sentinels(&s, xy);
    for (int k = 0; k < 4 && g_c.w; ++k) {
        const u8 px = g_c.px[xy[k][1] * HP_W + xy[k][0]];
        ck(px == HP_LABEL || px == HP_BRIGHT || px == HP_MARK_TEXT, "centinela fuera del texto", lang, g_case);
        for (int m = 0; m < k; ++m)
            ck(xy[k][0] != xy[m][0] || xy[k][1] != xy[m][1], "centinelas repetidos", lang, g_case);
    }
}

static void Base(struct hud_state& s, int visible) {
    memset(&s, 0, sizeof(s));
    s.visible = (u8)visible;
    s.headset = 1;
    s.rows = 0xFF;
    s.rows_hi = 0x7F;
    s.preset_count = 3;
    s.preset_flags = HUD_PF_CUSTOM;
    s.mic_auto_level = 5;
}

int main() {
    ck((int)HT_LANGS == (int)LANG_COUNT, "mismos idiomas que lang.h", 0, 0);
    for (int lang = 0; lang < HT_LANGS; ++lang) {
        for (int id = 0; id < HT_COUNT; ++id) {
            const char* t = HT_TEXT[lang][id];
            ck(t && t[0], "texto vacio", lang, id);
            ck(Drawn(t), "letra sin glifo", lang, id);
        }
        struct hud_state s;
        for (int row = 0; row < HUD_ROWS; ++row) {
            Base(s, HUD_PANEL);
            s.cursor = (u8)row;
            Draw(s, lang);
            for (int v = -5; v <= 5; ++v) { s.balance = (s8)v; Draw(s, lang); }
            for (int m = 0; m <= HUD_MT_READY; ++m) {
                for (int mu = 0; mu < 2; ++mu) {
                    s.mictest = (u8)m; s.mictest_secs = 99; s.mictest_pct = 100; s.muted = (u8)mu;
                    Draw(s, lang);
                }
            }
            for (int g = 0; g < 6; ++g) {
                s.gate = (u8)g; s.tone = (u8)(g % 3); s.surround = (u8)(g & 1); s.demo = (u8)(g & 1); s.demo_secs = 99;
                s.mic_level = (u8)(g ? 10 : HUD_MIC_AUTO); s.channel = (u8)g; s.sidetone = (u8)(g * 2);
                Draw(s, lang);
            }
            for (int p = 0; p <= 4; ++p) {
                s.preset = (u8)p;
                memcpy(s.preset_name, "MMMMMMMMMMMMMMMMMMMM", HUD_NAME_LEN);
                strcpy(s.desc, "A PRESET FROM THE FILE WITH A LONG DESCRIPTION OF ITS SOUND");
                Draw(s, lang);
                char buf[HP_HELP_COLS + 1], val[VAL_BUF];
                int lo, hi;
                const char* help = row_help(&s, HUD_ROW_PRESET, buf);
                const char* name = row_draw(&g_c, &s, HUD_ROW_PRESET, 20, val, &lo, &hi);
                ck((p == 0) == (help == HT_TEXT[lang][HT_D_FLAT]), "FLAT con su descripcion", lang, p);
                ck((p == 4) == (help == HT_TEXT[lang][HT_D_CUSTOM]), "CUSTOM con su descripcion", lang, p);
                ck((p == 0) == (name == HT_TEXT[lang][HT_FLAT]), "FLAT con su nombre", lang, p);
                ck((p == 4) == (name == HT_TEXT[lang][HT_CUSTOM]), "CUSTOM con su nombre", lang, p);
            }
            s.preset = 0; s.preset_count = 0; s.preset_flags = 0; s.preset_name[0] = 0; s.desc[0] = 0;
            Draw(s, lang);
        }
        Base(s, HUD_PANEL); s.headset = 0; Draw(s, lang);
        for (int m = 0; m <= HUD_MT_READY; ++m)
            for (int f = 0; f < 4; ++f) {
                Base(s, HUD_TOAST);
                s.flash = (u8)(f & 1); s.muted = (u8)(f >> 1);
                s.mictest = (u8)m; s.mictest_secs = 99; s.mictest_pct = 100;
                Draw(s, lang);
            }
        for (int d = 0; d < 4; ++d) {
            Base(s, HUD_BADGE); s.badge = HUD_BADGE_MUTED; s.badge_shift = (u8)d; Draw(s, lang);
        }
    }
    // Un idioma fuera de rango se dibuja en ingles, y el ingles no ha cambiado.
    struct hud_state s;
    static struct hp_canvas en;
    Base(s, HUD_PANEL); Draw(s, 0); en = g_c;
    s.lang = HT_LANGS; hp_build(&g_c, &s); ck(memcmp(&en, &g_c, sizeof(en)) == 0, "idioma fuera de rango -> ingles", HT_LANGS, 0);
    s.lang = 255; hp_build(&g_c, &s); ck(memcmp(&en, &g_c, sizeof(en)) == 0, "idioma 255 -> ingles", 7, 0);
    ck(strcmp(HT_TEXT[0][HT_MIC_MUTED], "MIC MUTED") == 0,
       "textos en ingles de siempre", 0, 0);
    printf("test_hud_language: %d comprobaciones, %d dibujos, %d fallos\n", g_checks, g_case, g_fails);
    return g_fails ? 1 : 0;
}
