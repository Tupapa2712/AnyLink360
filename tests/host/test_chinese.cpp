// SPDX-License-Identifier: GPL-3.0-or-later
// El chino: cada letra esta en la fuente que la pinta (Manager, panel de la Guia y consola), y el
// texto se mide y se parte por donde debe.
#include "../../manager/i18n.h"
#include "../../manager/manager_font.h"
#include "../../manager/manager_layout.h"
#include "../../manager/text_cells.h"
#include "../../src/lang.h"
#include "../../src/hud_font_map.h"
#include "../../src/cjk_system.h"
#include <stdio.h>
#include <string.h>
#include <windows.h>

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const char* what, unsigned a = 0u, unsigned b = 0u) {
    ++g_checks;
    if (!ok && ++g_fails < 40) printf("FAIL %s (%u, U+%04X)\n", what, a, b);
}

static bool Wide(wchar_t c) { return (c >= 0x3000 && c <= 0x9FFF) || (c >= 0xFF00 && c <= 0xFF60); }

// La letra existe en esa pagina de codigos, sin sustituirla por otra.
static int Encode(unsigned page, wchar_t c, unsigned char (&out)[8]) {
    BOOL lost = FALSE;
    const int n = WideCharToMultiByte(page, WC_NO_BEST_FIT_CHARS, &c, 1, reinterpret_cast<char*>(out), 8, NULL, &lost);
    return lost ? 0 : n;
}
// JIS X 0208 dentro de la 932: fuera quedan las ampliaciones de NEC e IBM.
static bool Jis(wchar_t c) {
    unsigned char b[8];
    return Encode(932, c, b) == 2 && ((b[0] >= 0x81 && b[0] <= 0x84) || (b[0] >= 0x88 && b[0] <= 0x9F) || (b[0] >= 0xE0 && b[0] <= 0xEA));
}
static bool Big5(wchar_t c) { unsigned char b[8]; return Encode(950, c, b) == 2; }
static bool Gb(wchar_t c) { unsigned char b[8]; return Encode(936, c, b) == 2 && b[0] >= 0xA1 && b[1] >= 0xA1; }

static void TestFonts() {
    for (int i = 1; i < MANAGER_CJK_COUNT; ++i) ck(kManagerCjkCp[i] > kManagerCjkCp[i - 1], "tabla del Manager en orden", i);
    for (int i = 0; i < MANAGER_CJK_COUNT; ++i) {
        unsigned any = 0u;
        for (int k = 0; k < MANAGER_CJK_WORDS; ++k) any |= kManagerCjkBits[i * MANAGER_CJK_WORDS + k];
        ck(any != 0u || kManagerCjkCp[i] == 0x3000, "dibujo vacio", i, kManagerCjkCp[i]);
        char u[4] = { static_cast<char>(0xE0 | (kManagerCjkCp[i] >> 12)), static_cast<char>(0x80 | ((kManagerCjkCp[i] >> 6) & 0x3F)),
                      static_cast<char>(0x80 | (kManagerCjkCp[i] & 0x3F)), 0 };
        ck(Text_Wide(u) && Text_Next(u) == u + 3, "se mide como ancha", i, kManagerCjkCp[i]);
    }
    // Los nombres de redes y mandos: las 3755 letras corrientes.
    int level1 = 0;
    for (unsigned hi = 0xB0; hi <= 0xD7; ++hi) for (unsigned lo = 0xA1; lo <= 0xFE; ++lo) {
        if (hi == 0xD7 && lo > 0xF9) continue;
        const char b[2] = { static_cast<char>(hi), static_cast<char>(lo) };
        wchar_t w = 0;
        ck(MultiByteToWideChar(936, 0, b, 2, &w, 1) == 1 && ManagerFont_CjkIndex(w) >= 0, "falta una letra corriente", hi, w);
        ++level1;
    }
    ck(level1 == 3755, "nivel 1 completo", level1);
    ck(ManagerFont_CjkIndex(0x4E27) < 0 || ManagerFont_CjkIndex(0x4E27) < MANAGER_CJK_COUNT, "indice");
    ck(ManagerFont_CjkIndex('A') < 0 && ManagerFont_CjkIndex(0xFFFF) < 0 && ManagerFont_CjkIndex(0) < 0, "fuera de la tabla");
}

static void TestPluginTexts() {
    ck(Lang_Set(LANG_ZH), "textos en chino");
    ck(strcmp(MLangCode(ML_ZH), "ZH") == 0 && strcmp(MLangName(ML_ZH), "\xE7\xAE\x80\xE4\xBD\x93\xE4\xB8\xAD\xE6\x96\x87") == 0, "nombre del idioma");
    for (int id = 0; id < LT_COUNT; ++id) {
        const wchar_t* t = LT(static_cast<LangText>(id));
        const bool panel = id >= LT_PN_PANEL, both = id >= LT_GP_SOUND && id <= LT_GP_MGR_NOT_FOUND;
        wchar_t trad[256];
        ck(wcslen(t) < 256u, "largo", id);
        wcscpy(trad, t);
        Cjk_ToTraditional(trad);
        ck(wcslen(trad) == wcslen(t), "la conversion no cambia el largo", id);
        for (int i = 0; t[i]; ++i) {
            if (!Wide(t[i])) { ck(trad[i] == t[i], "lo que no es chino no cambia", id, t[i]); continue; }
            ck(Gb(t[i]), "simplificado", id, t[i]);
            if (panel || both) ck(HudFont_Cjk(t[i]) >= 0, "el panel no tiene la letra", id, t[i]);
            if (!panel) ck(Jis(trad[i]) && Big5(trad[i]), "la consola no tiene la letra", id, trad[i]);
        }
    }
    for (unsigned i = 1; i < sizeof(kCjkTrad) / sizeof(kCjkTrad[0]); ++i) ck(kCjkTrad[i][0] > kCjkTrad[i - 1][0], "tabla en orden", i);
    wchar_t s[] = { 0x84DD, 0x7259, L' ', L'B', 0 };
    Cjk_ToTraditional(s);
    ck(s[0] == 0x85CD && s[1] == 0x7259 && s[3] == L'B', "ejemplo");
    Lang_Set(LANG_EN);
}

static void TestHudPairs() {
    const wchar_t w[] = { L'A', 0x97F3, 0x91CF, 0 };
    char d[8];
    d[0] = '\0'; HudFont_Add(d, sizeof(d), w);
    ck(strlen(d) == 5 && d[0] == 'A' && static_cast<unsigned char>(d[1]) >= 0xC0 && (static_cast<unsigned char>(d[2]) & 0x80), "dos bytes por letra");
    for (size_t cap = 1; cap <= 6; ++cap) {
        memset(d, 0x55, sizeof(d)); d[0] = '\0';
        HudFont_Add(d, cap, w);
        const size_t n = strlen(d);
        ck(n < cap && (n == 0 || n == 1 || n == 3 || n == 5), "nunca media letra", static_cast<unsigned>(cap));
        ck(d[cap] == 0x55, "no se pasa", static_cast<unsigned>(cap));
    }
}

static void TestCells() {
    // "网络，Wi-Fi 已连接。"
    const char* t = "\xE7\xBD\x91\xE7\xBB\x9C\xEF\xBC\x8CWi-Fi \xE5\xB7\xB2\xE8\xBF\x9E\xE6\x8E\xA5\xE3\x80\x82";
    ck(Text_SpanHalves(t, t + strlen(t), 3) == 7 * 3 + 6 * 2 && Text_SpanHalves(t, t + strlen(t), 4) == 7 * 4 + 6 * 2, "ancho");
    ck(!Text_BreakBefore(t, t) && Text_BreakBefore(t, t + 3) && !Text_BreakBefore(t, t + 6), "la coma no empieza linea");
    ck(Text_BreakBefore(t, t + 9) && !Text_BreakBefore(t, t + 10), "tras la coma si; dentro de Wi-Fi no");
    ck(!Text_BreakBefore(t, t + strlen(t) - 3) && !Text_BreakBefore(t, t + strlen(t)), "ni el punto ni el final");
    const char* p = "\xE8\xAF\xB7\xEF\xBC\x88\xE7\x9C\x8B\xEF\xBC\x89";
    ck(Text_BreakBefore(p, p + 3) && !Text_BreakBefore(p, p + 6) && !Text_BreakBefore(p, p + 9), "parentesis");
    ck(!Text_Wide("\xC3\xB1") && !Text_Wide("\xE2\x80\x93") && !Text_Wide("\xE7") && !Text_Wide("\xE7\xBD") && !Text_Wide("") &&
       !Text_Wide("\xEA\xB0\x80") && Text_Wide("\xEF\xBC\x81") && Text_Wide("\xEF\xBD\xA0") && !Text_Wide("\xEF\xBD\xA1") && !Text_Wide("\xEF\xBB\xBF"), "que es ancho");
    const ManagerTextGrid hd = Manager_ComputeLayout(1280, 720, true).text, sd = Manager_ComputeLayout(640, 480, false).text;
    ck(Manager_WideHalves(hd) == 3 && Manager_WideHalves(sd) == 4, "celdas por letra");
    ck(Manager_ComputeTextFit(10.5f, 10.5f * 16.0f, 2.0f, 1.0f, hd).scale > 1.99f && Manager_ComputeTextFit(10.5f, 60.0f, 2.0f, 1.0f, hd).truncated, "media celda");
}

int main() {
    TestFonts(); TestPluginTexts(); TestHudPairs(); TestCells();
    printf("test_chinese: %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
