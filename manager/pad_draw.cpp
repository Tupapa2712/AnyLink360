// SPDX-License-Identifier: GPL-3.0-or-later
#include "pad_draw.h"
#include "compact_ui.h"

#include <stddef.h>
#include <string.h>

#ifdef PADSCREEN_TEST
PadTextProbe g_padText[256];
int g_padTextCount = 0;
#endif

namespace paddraw {

AnyLinkPadMapInfo g_io;

float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void Put(XboxClassicRenderer& r, float x, float y, float maxW, float scale, float minScale, D3DCOLOR col,
         const char* text, TextAlign align) {
    if (CompactFlow::Get().On()) {
        CompactFlow::Get().Text(col, text);
        return;
    }
#ifdef PADSCREEN_TEST
    if (text[0] && g_padTextCount < 256) {
        PadTextProbe& p = g_padText[g_padTextCount++];
        int n = 0;
        for (const char* c = text; *c; ++c) if ((*c & 0xC0) != 0x80) ++n;
        const ManagerTextFitResult f = r.FitText(n, maxW, scale, minScale);
        float tw = f.truncated ? maxW : r.MeasureTextWidth(text, f.scale);
        p.cut = f.truncated || !f.canDraw;
        p.x0 = align == TEXT_ALIGN_CENTER ? x - tw * 0.5f : align == TEXT_ALIGN_RIGHT ? x - tw : x;
        p.x1 = p.x0 + tw;
        p.y0 = y;
        p.y1 = y + 8.0f * r.EffectiveTextScale(f.scale);
        strncpy(p.text, text, sizeof(p.text) - 1);
        p.text[sizeof(p.text) - 1] = '\0';
    }
#endif
    r.DrawTextFitted(x, y, maxW, scale, minScale, col, text, align, (col & 0xFF00u) > 0x5000u);     // sobre fondo claro, sin sombra
}

// Parrafo en varias lineas. Devuelve la Y siguiente.
float Paragraph(XboxClassicRenderer& r, float x, float y, float maxW, float scale, float step, D3DCOLOR col,
                const char* text, int maxLines, TextAlign align) {
    if (CompactFlow::Get().On()) {
        CompactFlow::Get().Text(col, text);
        return y;
    }
    const int fit = static_cast<int>(maxW / r.TextAdvance(scale) + 0.01f);
    const char* p = text;
    for (int line = 0; *p && line < maxLines; ++line) {
        while (*p == ' ') ++p;
        const char* q = p;
        const char* cut = NULL;
        int n = 0;
        while (*q && n < fit) {
            if (*q == ' ') cut = q;
            ++q;
            while ((*q & 0xC0) == 0x80) ++q;
            ++n;
        }
        if (!*q || line == maxLines - 1) cut = q + strlen(q);
        else if (*q == ' ' || !cut) cut = q;
        char buf[256];
        int len = static_cast<int>(cut - p);
        if (len > static_cast<int>(sizeof(buf)) - 1) len = static_cast<int>(sizeof(buf)) - 1;
        memcpy(buf, p, static_cast<size_t>(len));
        buf[len] = '\0';
        Put(r, x, y, maxW, scale, scale, col, buf, align);
        y += step;
        p = cut;
    }
    return y;
}

void Card(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h, float u) {
    r.DrawBeveledPanel(x, y, w, h, 8.0f * u, 8.0f * u, D3DCOLOR_ARGB(150, 4, 18, 8), D3DCOLOR_ARGB(190, 2, 10, 4),
                       k.panelEdge, k.panelSheen);
}

const char* BusName(unsigned t) { return t == 1u ? "USB" : t == 2u ? "BT" : t == 3u ? "BLE" : "?"; }

bool SamePad(const AnyLinkPadMapInfo& a, const AnyLinkPadMapInfo& b) {
    return a.vid == b.vid && a.pid == b.pid && a.transport == b.transport && a.slot == b.slot && a.tag == b.tag;
}

void ReadLive(PadHost& host, PadTap& t) {
    t.hasLive = false;
    if (t.index < 0 || !host.PadOp(ANYLINK_PADMAP_LIVE, static_cast<u32>(t.index), g_io)) return;
    // Un plugin anterior no manda los ultimos campos.
    if (g_io.textLen < offsetof(AnyLinkPadLive, bare)) return;
    memset(&t.live, 0, sizeof(t.live));
    memcpy(&t.live, g_io.text, g_io.textLen < sizeof(t.live) ? g_io.textLen : sizeof(t.live));
    t.hasLive = t.live.magic == ANYLINK_PADLIVE_MAGIC;
}

void FillDevice(const PadTap& t, PadArtDevice& d) {
    d.vid = static_cast<unsigned short>(t.info.vid);
    d.pid = static_cast<unsigned short>(t.info.pid);
    d.nativeKind = static_cast<unsigned char>(t.info.nativeKind);
    d.nativeExt = static_cast<unsigned char>(t.info.nativeExt);
    if (t.hasLive && t.live.reports != 0u) {
        d.brand = static_cast<unsigned char>(t.live.brand);
        d.model = static_cast<unsigned char>(t.live.model);
        d.protocol = static_cast<unsigned char>(t.live.protocol);
        d.hidClass = static_cast<unsigned char>(t.live.hidClass);
    }
}

void StickDial(XboxClassicRenderer& r, const PadSkin& k, float cx, float cy, float rad, int sx, int sy, int deadzone) {
    r.DrawEllipseSolid(cx, cy, rad, rad, D3DCOLOR_ARGB(255, 5, 18, 8), k.panelEdge, 28);
    r.DrawEllipseSolid(cx, cy, rad - 1.5f, rad - 1.5f, D3DCOLOR_ARGB(255, 10, 28, 14), D3DCOLOR_ARGB(255, 5, 16, 8), 28);
    if (deadzone > 0) {
        const float d = rad * static_cast<float>(deadzone) / 100.0f;
        r.DrawEllipseSolid(cx, cy, d, d, D3DCOLOR_ARGB(70, 255, 205, 70), D3DCOLOR_ARGB(130, 255, 205, 70), 24);
    }
    const D3DCOLOR grid = (k.textDim & 0x00FFFFFFu) | 0x50000000u;
    r.DrawLine2D(cx - rad, cy, cx + rad, cy, grid, grid);
    r.DrawLine2D(cx, cy - rad, cx, cy + rad, grid, grid);
    const float px = cx + Clamp(sx / 32767.0f, -1.0f, 1.0f) * rad, py = cy - Clamp(sy / 32767.0f, -1.0f, 1.0f) * rad;
    r.SetBlendAdditive();
    r.DrawCircleGlow(px, py, rad * 0.30f, k.limeTop);
    r.SetBlendAlpha();
    r.DrawCircleSolid(px, py, rad * 0.11f + 1.0f, k.limeTop, k.limeBot, 14);
}

} // namespace paddraw
