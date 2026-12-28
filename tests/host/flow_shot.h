// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A 640x480 el Manager reparte las pantallas con CompactFlow (RenderCompactSubmenu). Aqui se
// hace lo mismo para probar una pantalla suelta: los textos dibujados quedan en g_padText.
#include "compact_ui.h"

// draw(x, y, w, h) pinta la pantalla. Devuelve la zona segura, que nada puede pasar.
template <class Draw>
static CompactBox FlowShot(XboxClassicRenderer& r, const PadSkin& skin, const char* title, const CompactPrompt* prompts,
                           int count, float timeSec, Draw draw) {
    const float mx = r.GetSafeMarginX(), my = r.GetSafeMarginY();
    const CompactBox safe = { mx, my, r.GetWidth() - 2.0f * mx, r.GetHeight() - 2.0f * my };
    g_screenTextCount = 0;
    const float footH = CompactFlow::Prompts(r, prompts, count, mx, my + safe.h, safe.w, true);
    const CompactBox box = CompactFlow::Page(r, skin, title, 0u, 0.0f, footH);
    CompactFlow& flow = CompactFlow::Get();
    flow.Begin(1, box);
    draw(box.x, box.y, box.w, box.h);
    if (flow.On()) flow.Draw(r, skin, timeSec);
    flow.End();
    g_padTextCount = 0;
    CHECK(g_screenTextCount > 0 && g_screenTextCount <= 256);
    for (int i = 0; i < g_screenTextCount && i < 256; ++i) {
        const ScreenTextProbe& s = g_screenText[i];
        PadTextProbe& p = g_padText[g_padTextCount++];
        p.x0 = s.x0; p.y0 = s.y0; p.x1 = s.x1; p.y1 = s.y1; p.cut = s.cut;
        strncpy(p.text, s.text, sizeof(p.text) - 1);
        p.text[sizeof(p.text) - 1] = 0;
        CHECK(s.advReal > 7.99f && s.y1 - s.y0 > 12.79f);
    }
    return safe;
}
