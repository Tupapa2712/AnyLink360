// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Comun a las pruebas de los asistentes (X5): el hueco que da RenderSubmenuLayer a una
// pantalla a todo el ancho, con el pie, y que ningun texto se corte, se salga ni se pise.
#include "x12a_test.h"
#include <string>
#include "screen_shot.h"
#include "pad_screen.h"
#include "i18n.h"
#include "flow_shot.h"

static const char* g_shots = NULL;
static XboxClassicRenderer g_r;
static PadView g_v;
static const PadSkin kSkin = { 0xFFC2EE2Au, 0xFF7FB514u, 0xFF0D1F06u, 0xFFE1FCCDu, 0xFFACE8A2u, 0xD70C3612u, 0xE6051A09u, 0xDC3EC444u, 0x46AFFF8Cu };
static const int kSize[2][2] = { { 1280, 720 }, { 640, 480 } };

struct Box { float x, y, w, h; };
static Box g_box;

static void Probes(const char* name, const Box& b) {
    for (int i = 0; i < g_padTextCount; ++i) {
        const PadTextProbe& a = g_padText[i];
        const bool in = a.x0 >= b.x - 1.5f && a.x1 <= b.x + b.w + 1.5f && a.y0 >= b.y - 1.5f && a.y1 <= b.y + b.h + 1.5f;
        if (a.cut) printf("  cortado %s/%s %d: %s\n", name, MLangCode(MGetLang()), g_r.GetHeight(), a.text);
        if (!in) printf("  fuera %s/%s %d: %s (%.0f %.0f %.0f %.0f)\n", name, MLangCode(MGetLang()), g_r.GetHeight(), a.text, a.x0, a.y0, a.x1, a.y1);
        CHECK(!a.cut); CHECK(in);
        for (int j = 0; j < i; ++j) {
            const PadTextProbe& c = g_padText[j];
            const bool hit = a.x0 < c.x1 - 1 && c.x0 < a.x1 - 1 && a.y0 < c.y1 - 1 && c.y0 < a.y1 - 1;
            if (hit) printf("  pisado %s/%s %d: %s | %s\n", name, MLangCode(MGetLang()), g_r.GetHeight(), a.text, c.text);
            CHECK(!hit);
        }
    }
}

static bool g_shotAll = false;      // los 7 idiomas en los dos tamanos (X6)
static bool WantShot() { return g_shots && (g_shotAll || MGetLang() == ML_ES || (MGetLang() == ML_DE && g_r.GetHeight() < 700)); }
static void Save(const char* name) {
    if (!WantShot()) return;
    char p[300];
    sprintf(p, "%s\\%d_%s_%s.bmp", g_shots, g_r.GetHeight(), name, MLangCode(MGetLang()));
    CHECK(ShotSave(p));
}

// draw(x, y, w, h) pinta el asistente; prompt(boton) da la etiqueta del pie.
template <class Draw, class Prompt>
static void Frame(const char* name, ManagerText title, Draw draw, Prompt prompt) {
    const float W = static_cast<float>(g_r.GetWidth()), H = static_cast<float>(g_r.GetHeight()), u = g_r.GetUiScale();
    const float px = g_r.GetSafeMarginX(), py = g_r.GetSafeMarginY(), pw = W - 2 * px, sh = H - 2 * py, ph = sh - 54.0f * u;
    g_fakeRaster = WantShot();
    g_padTextCount = 0;
    g_r.BeginFrame(); g_r.SetOrtho2D(); g_r.SetBlendAlpha(); g_r.DrawRectGrad(0, 0, W, H, 0xFF021004u, 0xFF082B0Bu);
    if (g_r.Compact()) {
        static const char kAll[4] = { 'B', 'A', 'X', 'Y' };
        CompactPrompt foot[4];
        int n = 0;
        for (int i = 0; i < 4; ++i) {
            if (prompt(kAll[i]) == MT_COUNT) continue;
            foot[n].btn = kAll[i]; foot[n].col = 0xFF55D230u; foot[n++].label = MText(prompt(kAll[i]));
        }
        const CompactBox safe = FlowShot(g_r, kSkin, MText(title), foot, n, 0.1f, draw);
        g_box.x = safe.x; g_box.y = safe.y; g_box.w = safe.w; g_box.h = safe.h;
        Probes(name, g_box);
        g_r.EndFrame();
        Save(name);
        return;
    }
    g_r.DrawBeveledPanel(px, py, pw, ph, 22 * u, 22 * u, kSkin.panelTop, kSkin.panelBot, kSkin.panelEdge, kSkin.panelSheen);
    float hs = 2.75f * u; if (hs < 1.45f) hs = 1.45f;
    g_r.DrawTextFitted(px + 28 * u, py + 18 * u, pw - 90 * u, hs, 0.9f, kSkin.limeTop, MText(title), TEXT_ALIGN_LEFT);
    g_box.x = px + 20 * u; g_box.y = py + 62 * u; g_box.w = pw - 40 * u; g_box.h = ph - 74 * u;
    draw(g_box.x, g_box.y, g_box.w, g_box.h);
    Probes(name, g_box);
    const float footerY = py + sh - 18.0f * u;
    if (prompt('B') != MT_COUNT)
        g_r.DrawButtonPrompt(px + 16.0f * u, footerY, 'B', 0xFFD7342Au, MText(prompt('B')), u);
    float right = px + pw;
    static const char kBtn[3] = { 'A', 'X', 'Y' };
    static const D3DCOLOR kCol[3] = { 0xFF55D230u, 0xFF2D82E6u, 0xFFE1BE26u };
    for (int i = 0; i < 3; ++i) {
        const ManagerText t = prompt(kBtn[i]);
        if (t == MT_COUNT) continue;
        const float width = 19.0f * u + g_r.MeasureTextWidth(MText(t), 1.90f * u);     // PromptWidth del Manager
        g_r.DrawButtonPrompt(right - width, footerY, kBtn[i], kCol[i], MText(t), u);
        right -= width + 32.0f * u;
    }
    if (prompt('B') != MT_COUNT) {          // el pie cabe: lo de la derecha no llega a la B
        const float left = px + 16.0f * u + 19.0f * u + g_r.MeasureTextWidth(MText(prompt('B')), 1.90f * u);
        if (left > right + 32.0f * u) printf("  pie %s/%s %d\n", name, MLangCode(MGetLang()), g_r.GetHeight());
        CHECK(left <= right + 32.0f * u);
    }
    g_r.EndFrame();
    Save(name);
}
