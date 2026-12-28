// SPDX-License-Identifier: GPL-3.0-or-later
// Fila "Internet del movil por USB" de la pantalla Wi-Fi: que se dice en cada estado y que
// cabe en los 7 idiomas a 1280x720 y 640x480. RenderSubWifi vive en manager_app.cpp, que no
// se puede compilar en el PC: aqui se repite su geometria (aviso de dos lineas y filas).
// Con un argumento guarda ahi las capturas.
#include "wizard_shot.h"
#include "wifi_text.h"
#include "../../src/wifi/usb_tether.h"

static void Row(float x, float y, float w, float h, const char* left, const char* right, bool on) {
    const float u = g_r.GetUiScale();
    g_r.DrawBeveledPanel(x, y, w, h, 6 * u, 6 * u, on ? kSkin.limeTop : 0x76061B0Au, on ? kSkin.limeBot : 0x94031006u,
                         kSkin.panelEdge, kSkin.panelSheen);
    const float pad = 14.0f * u < 8.0f ? 8.0f : 14.0f * u, gap = 18.0f * u < 16.0f ? 16.0f : 18.0f * u, usable = w - 2 * pad;
    float ls = 1.75f * u, rs = 1.60f * u;
    if (ls < 0.92f) ls = 0.92f;
    if (rs < 0.88f) rs = 0.88f;
    float rw = g_r.MeasureTextWidth(right, rs);
    if (rw > usable * 0.52f) rw = usable * 0.52f;
    const D3DCOLOR c = on ? kSkin.textDark : kSkin.textLight;
    const float room = usable - rw - gap;
    // DrawTextFitted encoge hasta el 72 %: por debajo de eso cortaria.
    if (g_r.MeasureTextWidth(left, ls) * 0.72f > room) printf("  no cabe %s %d: %s\n", MLangCode(MGetLang()), g_r.GetHeight(), left);
    CHECK(g_r.MeasureTextWidth(left, ls) * 0.72f <= room);
    g_r.DrawTextFitted(x + pad, y + (h - g_r.EffectiveTextScale(ls) * 8) * 0.5f, room, ls, ls * 0.72f, c, left, TEXT_ALIGN_LEFT, !on);
    g_r.DrawTextFitted(x + w - pad, y + (h - g_r.EffectiveTextScale(rs) * 8) * 0.5f, rw, rs, rs * 0.72f, on ? kSkin.textDark : kSkin.limeTop,
                       right, TEXT_ALIGN_RIGHT, !on);
}

// Lineas que ocupa el texto con el mismo reparto que DrawTextWrapped.
static int Lines(const char* t, int fit) {
    int lines = 0;
    while (*t) {
        while (*t == ' ') ++t;
        const char* p = t; const char* space = NULL;
        int n = 0;
        while (*p && n < fit) { if (*p == ' ') space = p; ++p; while ((*p & 0xC0) == 0x80) ++p; ++n; }
        if (!*p || *p == ' ') t = p;
        else t = space ? space : p;
        ++lines;
        if (!*t) break;
    }
    return lines;
}

struct Screen {
    bool on; unsigned state;
    void operator()(float x, float y, float w, float h) const {
        CompactFlow& flow = CompactFlow::Get();
        if (flow.On()) {        // 640x480: los textos saltan de linea y no hay geometria que repetir
            flow.Text(0xFFF0DC82u, MText(MT_WIFI_OFF));
            flow.Text(0xFFF0DC82u, MText(WifiText_Tether(on, state)));
            flow.Row(MText(MT_WIFI_TITLE), MText(MT_OFF), false);
            flow.Row(MText(MT_TETHER), MText(on ? MT_ON : MT_OFF), true);
            flow.Row(MText(MT_WIFI_SAVED_NETS), "0", false);
            return;
        }
        const float u = g_r.GetUiScale();
        float s = 1.35f * u;
        if (s < 0.80f) s = 0.80f;
        const float lineH = g_r.EffectiveTextScale(s) * 11.0f, bx = x + 2 * u, bw = w - 4 * u;
        g_r.DrawTextWrapped(bx, y + 2 * u, bw, s, lineH, 0xFFF0DC82u, MText(MT_WIFI_OFF), 4);
        const float hy = y + 2 * u + 4 * lineH + 3 * u;
        const char* hint = MText(WifiText_Tether(on, state));
        const int lines = Lines(hint, static_cast<int>(bw / (8.0f * g_r.EffectiveTextScale(s))));
        if (lines > 2) printf("  %d lineas %s %d: %s\n", lines, MLangCode(MGetLang()), g_r.GetHeight(), hint);
        CHECK(lines <= 2);
        g_r.DrawTextWrapped(bx, hy, bw, s, lineH, 0xFFF0DC82u, hint, 2);
        const float top = hy + 2 * lineH + 5 * u, step = (y + h - top) / 8.0f;
        char value[64];
        sprintf(value, on != (state != 0u) ? "%s *%s*" : "%s", MText(on ? MT_ON : MT_OFF), MText(MT_RESTART_WORD));
        Row(x, top, w, step * 0.86f, MText(MT_WIFI_TITLE), MText(MT_OFF), false);
        Row(x, top + step, w, step * 0.86f, MText(MT_WIFI_COUNTRY), "< ES >", false);
        Row(x, top + 2 * step, w, step * 0.86f, MText(MT_TETHER), value, true);
        Row(x, top + 3 * step, w, step * 0.86f, MText(MT_WIFI_SAVED_NETS), "0", false);
        g_padTextCount = 0;     // lo que cabe ya se ha medido arriba
    }
};
static ManagerText Foot(char b) { return b == 'B' ? MT_PROMPT_BACK : MT_COUNT; }

int main(int argc, char** argv) {
    if (argc > 2) g_shots = argv[2];
    CHECK(WifiText_Tether(false, TETHER_UI_OFF) == MT_TETHER_HINT && WifiText_Tether(false, TETHER_UI_CONNECTED) == MT_TETHER_RESTART);
    CHECK(WifiText_Tether(true, TETHER_UI_OFF) == MT_TETHER_RESTART && WifiText_Tether(true, 200u) == MT_TETHER_RESTART);
    CHECK(WifiText_Tether(true, TETHER_UI_NONE) == MT_TETHER_NONE && WifiText_Tether(true, TETHER_UI_STARTING) == MT_TETHER_STARTING);
    CHECK(WifiText_Tether(true, TETHER_UI_CONNECTED) == MT_TETHER_CONNECTED && WifiText_Tether(true, TETHER_UI_NO_DATA) == MT_TETHER_NO_DATA);
    CHECK(WifiText_Tether(true, TETHER_UI_WAIT_WIFI) == MT_TETHER_WAIT_WIFI && WifiText_Tether(true, TETHER_UI_ERROR) == MT_TETHER_ERROR);
    CHECK(WifiText_Tether(true, TETHER_UI_LOW_MEMORY) == MT_TETHER_LOW_MEMORY &&
          WifiText_Tether(true, TETHER_UI_UNAVAILABLE) == MT_TETHER_UNAVAILABLE);
    static const char* const kName[TETHER_UI_COUNT + 1] = { "movil_ayuda", "movil_1", "movil_2", "movil_conectado", "movil_4", "movil_5",
                                                            "movil_6", "movil_7", "movil_8", "movil_reiniciar" };
    for (int m = 0; m < 2; ++m) {
        CHECK(ShotInit(g_r, kSize[m][0], kSize[m][1]));
        for (int l = 0; l < ML_COUNT; ++l) {
            MSetLang(l);
            for (unsigned s = 0; s <= TETHER_UI_COUNT; ++s) {
                Screen sc = { s != 0u, s == TETHER_UI_COUNT ? 0u : s };
                Frame(kName[s], MT_WIFI_TITLE, sc, Foot);
            }
        }
    }
    g_r.Shutdown();
    return Finish("test_tether_screen");
}
