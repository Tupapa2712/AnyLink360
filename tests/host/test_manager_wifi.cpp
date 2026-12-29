// SPDX-License-Identifier: GPL-3.0-or-later
// Pantalla Wi-Fi del Manager: nombres de red, clave, paises y que los textos
// quepan en los ocho idiomas tambien a 640x480 en 4:3.
#include "../../manager/wifi_text.h"
#include "../../manager/manager_font.h"
#include "../../manager/manager_layout.h"
#include "../../manager/text_cells.h"
#include "../../src/wifi/wifi_device_db.h"
#include "../../src/wifi/wifi_frame.h"
#include <stdio.h>
#include <string.h>
#include <string>

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("FAIL %s\n", what); }
}

static std::string Ssid(const char* s, unsigned int n, size_t cap = 33) {
    char out[33];
    memset(out, 'x', sizeof(out));
    WifiText_Ssid((const unsigned char*)s, n, out, cap);
    return out;
}

static void TestSsid() {
    ck(Ssid("Mi=\"Red\"", 8) == "Mi=\"Red\"", "comillas e igual");
    ck(Ssid("Caf\xC3\xA9", 5) == "Caf\xC3\xA9", "UTF-8 valido");
    ck(Ssid("a\0b\n\x7F", 5) == "a?b??", "cero y controles");
    ck(Ssid("\xC3", 1) == "?" && Ssid("\xC0\x80z", 3) == "??z" && Ssid("\xED\xA0\x80", 3) == "???", "UTF-8 roto");
    ck(Ssid("\xC2\x85k", 3) == "?k", "control C1");
    ck(Ssid("\xF0\x9F\x98\x80", 4) == "\xF0\x9F\x98\x80", "cuatro bytes");
    const std::string full(32, 'M');
    ck(Ssid(full.c_str(), 32) == full, "32 bytes");
    ck(Ssid("ab\xC3\xA9", 4, 4) == "ab", "no parte un caracter al recortar");
    ck(Ssid("", 0).empty(), "vacio");
}

static void TestWide() {
    unsigned char b[32];
    ck(WifiText_WideToUtf8(L"Red", b, 32) == 3 && memcmp(b, "Red", 3) == 0, "ASCII");
    const wchar_t mix[] = { 0x00F1, 0x20AC, 0xD83D, 0xDE00, 0 };
    ck(WifiText_WideToUtf8(mix, b, 32) == 9 && memcmp(b, "\xC3\xB1\xE2\x82\xAC\xF0\x9F\x98\x80", 9) == 0, "dos, tres y cuatro bytes");
    const wchar_t lone[] = { 0xD83D, 0 }, low[] = { 0xDE00, 0 };
    ck(WifiText_WideToUtf8(lone, b, 32) < 0 && WifiText_WideToUtf8(low, b, 32) < 0 && WifiText_WideToUtf8(L"", b, 32) < 0, "no validos");
    wchar_t w[40];
    for (int i = 0; i < 33; ++i) w[i] = L'a';
    w[33] = 0;
    ck(WifiText_WideToUtf8(w, b, 32) < 0, "33 bytes no caben");
    w[32] = 0;
    ck(WifiText_WideToUtf8(w, b, 32) == 32, "32 si");
    w[31] = 0x00F1;
    ck(WifiText_WideToUtf8(w, b, 32) < 0, "el ultimo ocupa dos y no cabe");
    WifiText_Utf8ToWide("\xC3\xB1\xE2\x82\xAC\xF0\x9F\x98\x80\xFF", w, 40);
    ck(w[0] == 0x00F1 && w[1] == 0x20AC && w[2] == (wchar_t)0xD83D && w[3] == (wchar_t)0xDE00 && w[4] == L'?' && w[5] == 0, "de vuelta");
    WifiText_Utf8ToWide("abcdefgh", w, 5);
    ck(wcslen(w) <= 4, "respeta el tamano");
}

static bool Pass(const char* s, unsigned char sec, AnyLinkWifiRequest* r) {
    wchar_t w[80];
    int i = 0;
    for (; s[i]; ++i) w[i] = (unsigned char)s[i];
    w[i] = 0;
    memset(r, 0, sizeof(*r));
    return WifiText_Password(w, sec, r);
}

static void TestPassword() {
    AnyLinkWifiRequest r;
    ck(Pass("con espacio =\"#", WIFI_NET_WPA2, &r) && r.passLen == 15 && r.passMode == ANYLINK_WIFI_PASS_SET && strcmp(r.pass, "con espacio =\"#") == 0, "simbolos");
    ck(!Pass("1234567", WIFI_NET_WPA2, &r) && r.passLen == 0 && r.passMode == ANYLINK_WIFI_PASS_KEEP && r.pass[0] == 0, "siete no, y no copia nada");
    ck(Pass("1234567", WIFI_NET_WPA3, &r) && !Pass("", WIFI_NET_WPA3, &r) && !Pass("1234567", WIFI_NET_WPA2_WPA3, &r), "corta solo si la red es WPA3");
    const std::string hex(64, 'a'), text(64, 'z'), long65(65, 'a'), p63(63, 'z');
    ck(Pass(hex.c_str(), WIFI_NET_WPA2, &r) && r.passLen == 64, "64 hexadecimales");
    ck(!Pass(text.c_str(), WIFI_NET_WPA2, &r) && !Pass(long65.c_str(), WIFI_NET_WPA2, &r) && Pass(p63.c_str(), WIFI_NET_WPA2, &r), "63 y 64");
    ck(!Pass("contrase\xF1" "a", WIFI_NET_WPA2, &r) && !Pass("tab\tulador", WIFI_NET_WPA2, &r), "fuera de ASCII");
    WifiText_Wipe(&r, sizeof(r));
    ck(r.pass[0] == 0, "borrado");
}

static void TestChoices() {
    const unsigned char two = (1u << WIFI_DRV_MT76X2) | (1u << WIFI_DRV_MT7921);
    ck(WifiText_NextDriver(two, 0, 0, 1) == WIFI_DRV_MT76X2 && WifiText_NextDriver(two, 0, WIFI_DRV_MT76X2, 1) == WIFI_DRV_MT7921 &&
       WifiText_NextDriver(two, 0, WIFI_DRV_MT7921, 1) == 0 && WifiText_NextDriver(two, 0, 0, -1) == WIFI_DRV_MT7921, "automatico y candidatos");
    ck(WifiText_NextDriver(two, 1u << WIFI_DRV_MT76X2, 0, 1) == WIFI_DRV_MT7921 && WifiText_NextDriver(two, two, 0, 1) == 0, "los fallidos se saltan");
    ck(WifiText_NextDriver(0, 0, WIFI_DRV_RTW88, 1) == 0, "sin candidatos vuelve a automatico");

    char cc[3];
    WifiText_CountryAt(0, cc);
    ck(cc[0] == 0 && WifiText_CountryFind("") == 0 && WifiText_CountryFind("00") == 0 && WifiText_CountryFind("ZZ") == 0, "automatico");
    bool ok = WifiText_CountryCount() > 100;
    for (int i = 1; i < WifiText_CountryCount(); ++i) {
        WifiText_CountryAt(i, cc);
        ok = ok && cc[0] >= 'A' && cc[0] <= 'Z' && cc[1] >= 'A' && cc[1] <= 'Z' && WifiText_CountryFind(cc) == i;
    }
    ck(ok && WifiText_CountryFind("ES") > 0 && WifiText_CountryFind("US") > 0, "paises");
    WifiText_CountryAt(9999, cc);
    ck(cc[0] == 0, "fuera de la lista");

    ck(WifiText_Blocked(WIFI_SEC_UNSUP_WEP) == MT_WIFI_B_OLD && WifiText_Blocked(WIFI_SEC_UNSUP_WPA3_ONLY) == MT_WIFI_B_WPA3 &&
       WifiText_Blocked(WIFI_SEC_UNSUP_WPA3_NO_H2E) == MT_WIFI_B_H2E && WifiText_Blocked(WIFI_SEC_UNSUP_AKM) == MT_WIFI_B_OTHER, "motivo");
    ck(!strcmp(WifiText_Bars(-40), "||||") && !strcmp(WifiText_Bars(-60), "|||.") && !strcmp(WifiText_Bars(-90), "|..."), "senal");
    ck(!strcmp(WifiText_Band(3), "2.4/5G") && !strcmp(WifiText_Band(2), "5G") && !strcmp(WifiText_Driver(WIFI_DRV_AIC8800), "AIC8800"), "banda y driver");
}

// --- Textos ---------------------------------------------------------------------
static int Chars(const char* s) {
    int n = 0;
    for (; *s; ++s) n += ((unsigned char)*s & 0xC0) != 0x80;
    return n;
}
// Letras de ancho latino: en HD una china ocupa una y media.
static float Cells(const char* s) { return Text_SpanHalves(s, s + strlen(s), 3) * 0.5f; }

// Letras que la fuente del Manager tiene (manager_font.h) y ASCII.
static bool Drawable(const char* s) {
    const unsigned char* p = (const unsigned char*)s;
    while (*p) {
        if (*p < 0x80) { if (*p < 0x20) return false; ++p; continue; }
        if (Text_Wide((const char*)p)) {
            if (!ManagerFont_HasGlyph(((p[0] & 0x0Fu) << 12) | ((p[1] & 0x3Fu) << 6) | (p[2] & 0x3Fu))) return false;
            p += 3;
            continue;
        }
        if ((*p & 0xE0) != 0xC0 || (p[1] & 0xC0) != 0x80) return false;
        if (!ManagerFont_HasGlyph(((p[0] & 0x1Fu) << 6) | (p[1] & 0x3Fu))) return false;
        p += 2;
    }
    return true;
}

// Lineas que ocupa con el reparto de DrawTextWrapped.
static int Lines(const char* s, int width) {
    int lines = 0;
    std::string t(s);
    size_t at = 0;
    while (at < t.size()) {
        while (at < t.size() && t[at] == ' ') ++at;
        if (at >= t.size()) break;
        int n = 0;
        size_t i = at, space = std::string::npos;
        for (; i < t.size(); i = Text_Next(t.c_str() + i) - t.c_str()) {
            if (t[i] == ' ' || Text_BreakBefore(t.c_str() + at, t.c_str() + i)) space = i;
            n += Text_Halves(t.c_str() + i, 3);
            if (n > width * 2) break;
        }
        ++lines;
        at = i < t.size() && space != std::string::npos ? space : i;
    }
    return lines;
}

static float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

struct Panel { float pw, ph, u; ManagerLayoutInfo in; };
// Columna derecha de RenderSubmenuLayer.
static Panel MakePanel(int w, int h, bool wide) {
    Panel p;
    p.in = Manager_ComputeLayout(w, h, wide);
    const float safeW = (float)w - 2.0f * p.in.safeMarginX, safeH = (float)h - 2.0f * p.in.safeMarginY;
    p.u = p.in.uiScale;
    p.pw = safeW * (1.0f - (p.in.is4x3 ? 0.28f : 0.33f) - 0.025f);
    p.ph = safeH - 54.0f * p.u;
    return p;
}

// Las cuentas de DrawMenuRow: se ve entero, sin puntos suspensivos.
static bool RowFits(const Panel& p, const char* left, const char* right) {
    const float width = p.pw - 40.0f * p.u;
    const float pad = 14.0f * p.u < 8.0f ? 8.0f : 14.0f * p.u, gap = 18.0f * p.u < 16.0f ? 16.0f : 18.0f * p.u;
    const float usable = width - 2.0f * pad;
    const float ls = Clamp(1.75f * p.u, 0.92f, 2.4f), rs = Clamp(1.60f * p.u, 0.88f, 2.2f);
    float rw = Manager_MeasureTextWidth(Cells(right), rs, p.in.text);
    if (rw > usable * 0.52f) rw = usable * 0.52f;
    return !Manager_ComputeTextFit(Cells(right), rw + 0.5f, rs, rs * 0.80f, p.in.text).truncated &&
           !Manager_ComputeTextFit(Cells(left), usable - rw - gap, ls, ls * 0.72f, p.in.text).truncated;
}

static void TestTexts() {
    // SD y 4:3 usan la maqueta compacta: los comprueba test_manager_screens.
    const Panel panels[2] = { MakePanel(1280, 720, true), MakePanel(1920, 1080, true) };
    for (int l = 0; l < ML_COUNT; ++l) {
        MSetLang(l);
        for (int i = MT_WIFI_OFF; i <= MT_WIFI_KB_SSID_HINT; ++i) {
            const char* t = MText((ManagerText)i);
            if (!t[0] || !Drawable(t)) { ck(false, "texto vacio o con letras sin dibujo"); printf("  %s %d %s\n", MLangCode(l), i, t); }
        }
        ck(true, "textos dibujables");
        for (int k = 0; k < 2; ++k) {
            const Panel& p = panels[k];
            const float scale = Manager_TextHeight(Clamp(1.35f * p.u, 0.80f, 1.9f), p.in.text) / 8.0f;
            const int width = (int)((p.pw - 44.0f * p.u) / (8.0f * scale));
            bool ok = true;
            for (int i = MT_WIFI_STARTING; i <= MT_WIFI_NO_DRIVER; ++i) ok = ok && Lines(MText((ManagerText)i), width) <= 4;
            for (int i = MT_WIFI_NO_ADAPTER; i < MT_WIFI_KB_PASS; ++i) {
                const int n = Lines(MText((ManagerText)i), width), max = i == MT_WIFI_OLD_PLUGIN ? 6 : 2;
                if (n > max) { ok = false; printf("  %s %d: %d lineas a %d: %s\n", MLangCode(l), i, n, k, MText((ManagerText)i)); }
            }
            ck(ok, "estado y avisos en su sitio");
            // Seis lineas de texto y ocho filas: cada fila mas alta que su letra.
            const float rows = p.ph - 64.0f * p.u - 6.0f * scale * 11.0f - 20.0f * p.u;
            ck(rows / 8.0f * 0.86f > Manager_TextHeight(Clamp(1.75f * p.u, 0.92f, 2.4f), p.in.text) + 4.0f, "alto de las filas");

            char a[96], b[64], c[64];
            _snprintf(a, sizeof(a), "%s 0E8D:7961", MText(MT_WIFI_ADAPTER));
            _snprintf(b, sizeof(b), "AIC8800 (%s)", MText(MT_WIFI_MANUAL));
            _snprintf(c, sizeof(c), "< %s > %s", MText(MT_DEFAULT), MText(MT_PRESS_A));
            char on[64];
            _snprintf(on, sizeof(on), "%s *%s*", MText(MT_ON), MText(MT_RESTART_WORD));
            const char* pairs[][2] = {
                { a, b }, { MText(MT_WIFI_COUNTRY), c }, { MText(MT_WIFI_TITLE), on }, { MText(MT_WIFI_SAVED_NETS), "8" },
                { MText(MT_WIFI_SCAN), MText(MT_WIFI_SCANNING) }, { MText(MT_WIFI_SCAN), MText(MT_PRESS_A) },
                { MText(MT_WIFI_HIDDEN), MText(MT_PRESS_A) }, { MText(MT_PROMPT_CONNECT), MText(MT_PRESS_A) },
                { MText(MT_WIFI_AUTOJOIN), MText(MT_OFF) }, { MText(MT_WIFI_SECURITY_ROW), MText(MT_DEFAULT) },
                { MText(MT_WIFI_CHANGE_PASS), MText(MT_PRESS_A) }, { MText(MT_WIFI_FORGET), MText(MT_CONFIRM_A) },
                { "MiCasa_5GHz", "2.4/5G WPA2/WPA3 ||||" }
            };
            for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); ++i) {
                const bool fit = RowFits(p, pairs[i][0], pairs[i][1]);
                if (!fit) printf("  %s panel %d: \"%s\" / \"%s\"\n", MLangCode(l), k, pairs[i][0], pairs[i][1]);
                ck(fit, "fila entera");
            }
        }
        // Buferes del teclado: titulo de 64, ayuda de 128 con el nombre delante.
        ck(Chars(MText(MT_WIFI_KB_PASS)) < 62 && Chars(MText(MT_WIFI_KB_SSID)) < 62 && Chars(MText(MT_WIFI_KB_PASS_OPEN)) + 34 < 126 &&
           Chars(MText(MT_WIFI_KB_SSID_HINT)) < 126, "textos del teclado");
    }
    // El polaco y el aleman llegan como UTF-8, no como lo ve un editor.
    MSetLang(ML_PL);
    ck(strstr(MText(MT_WIFI_OFF), "WY\xC5\x81\xC4\x84" "CZONE") != NULL, "polaco");
    MSetLang(ML_DE);
    ck(strstr(MText(MT_WIFI_SCANNING), "L\xC3\x84UFT") != NULL, "aleman");
    MSetLang(ML_ES);
    ck(strstr(MText(MT_WIFI_COUNTRY), "PA\xC3\x8DS") != NULL, "espanol");
}

int main() {
    TestSsid();
    TestWide();
    TestPassword();
    TestChoices();
    TestTexts();
    printf("test_manager_wifi: %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails != 0;
}
