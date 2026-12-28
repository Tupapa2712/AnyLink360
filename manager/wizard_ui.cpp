// SPDX-License-Identifier: GPL-3.0-or-later
#include "wizard_ui.h"
#include "compact_ui.h"
#include <stdio.h>

namespace wizui {

float Header(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, int step, int total, ManagerText name) {
    char buf[160];
    _snprintf(buf, sizeof(buf) - 1u, MText(MT_WZ_STEP), step, total, MText(name));
    buf[sizeof(buf) - 1u] = '\0';
    if (CompactFlow::Get().On()) {
        CompactFlow::Get().Text(k.limeTop, buf);
        return y;
    }
    const float s = Scale(r) * 1.15f;
    paddraw::Put(r, x, y, w, s, 1.0f, k.limeTop, buf);
    const float bottom = y + 8.0f * r.EffectiveTextScale(s) + 6.0f * r.GetUiScale();
    r.DrawLine2D(x, bottom, x + w, bottom, k.panelEdge, k.panelEdge);
    return bottom + 10.0f * r.GetUiScale();
}

float Text(XboxClassicRenderer& r, float x, float y, float w, D3DCOLOR col, const char* text, int maxLines) {
    return paddraw::Paragraph(r, x, y, w, Scale(r), Line(r), col, text, maxLines) + Line(r) * 0.4f;
}

void Row(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h, const char* label,
         const char* badge, bool selected) {
    if (CompactFlow::Get().On()) {
        CompactFlow::Get().Row(label, badge, selected);
        return;
    }
    const float u = r.GetUiScale(), s = Scale(r);
    r.DrawBeveledPanel(x, y, w, h, 6.0f * u, 6.0f * u, selected ? k.limeTop : k.panelTop,
                       selected ? k.limeBot : k.panelBot, selected ? k.textLight : k.panelEdge, k.panelSheen);
    const D3DCOLOR col = selected ? k.textDark : k.textLight;
    const float ty = y + (h - 8.0f * r.EffectiveTextScale(s)) * 0.5f;
    const float pad = 10.0f * u;
    const float bw = badge && badge[0] ? w * 0.34f : 0.0f;
    paddraw::Put(r, x + pad, ty, w - 3.0f * pad - bw, s, 1.0f, col, label);
    if (bw > 0.0f) paddraw::Put(r, x + w - pad, ty, bw, s, 1.0f, col, badge, TEXT_ALIGN_RIGHT);
}

int Scroll(int cursor, int count, int visible, int scroll) {
    if (cursor < scroll) scroll = cursor;
    if (cursor >= scroll + visible) scroll = cursor - visible + 1;
    if (scroll > count - visible) scroll = count - visible;
    return scroll < 0 ? 0 : scroll;
}

} // namespace wizui
