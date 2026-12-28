// SPDX-License-Identifier: GPL-3.0-or-later
#include "pad_draw.h"
#include "hid_device_class_policy.h"
#include "i18n.h"
#include "native_pad.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "compact_ui.h"

using namespace paddraw;

namespace {

void Cell(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h, const char* text, bool on, float scale) {
    r.DrawRectSolid(x, y, w - 1.0f, h - 1.0f, on ? k.limeTop : D3DCOLOR_ARGB(150, 16, 46, 22));
    Put(r, x + (w - 1.0f) * 0.5f, y + (h - 1.0f - 8.0f * r.EffectiveTextScale(scale)) * 0.5f, w + 4.0f, scale, scale,
        on ? k.textDark : k.textDim, text, TEXT_ALIGN_CENTER);
}

// Barra de un eje: recorrido visto (banda clara), centro y valor.
void AxisBar(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h, float at, float lo, float hi, bool centred) {
    r.DrawRectSolid(x, y, w, h, D3DCOLOR_ARGB(200, 10, 30, 14));
    if (hi > lo) r.DrawRectSolid(x + w * lo, y, w * (hi - lo), h, D3DCOLOR_ARGB(150, 60, 110, 60));
    const float from = centred ? 0.5f : 0.0f;
    const float a = at < from ? at : from, b = at < from ? from : at;
    if (b - a > 0.002f) r.DrawRectGrad(x + w * a, y + 1.0f, w * (b - a), h - 2.0f, k.limeTop, k.limeBot);
    if (centred) r.DrawRectSolid(x + floorf(w * 0.5f), y, 1.0f, h, k.textDim);
    r.DrawRectSolid(x + Clamp(w * at - 1.0f, 0.0f, w - 2.0f), y - 1.0f, 2.0f, h + 2.0f, k.textLight);
}

// Texto del archivo del mando. Alcance 0: no tiene.
int ReadText(PadHost& host, int index, char* text, int cap, int& scope) {
    scope = 0;
    text[0] = '\0';
    if (index < 0 || !host.PadOp(ANYLINK_PADMAP_READ, static_cast<u32>(index), g_io)) return 0;
    if (g_io.textLen >= static_cast<unsigned>(cap)) return 0;
    memcpy(text, g_io.text, g_io.textLen);
    text[g_io.textLen] = '\0';
    scope = static_cast<int>(g_io.value);
    return static_cast<int>(g_io.textLen);
}

// Entradas pulsadas, con la notacion de los .cfg. rest: donde estaba cada eje al llegar.
void RawText(const AnyLinkPadLive& v, u32 seen, const int* rest, char* out, int cap) {
    int n = 0;
    out[0] = '\0';
    char one[24];
    for (int i = 0; i < 32 + 4 + ANYLINK_PERIPH_AXES && n < cap - 24; ++i) {
        u8 src = 0u;
        if (i < 32) { if ((v.rawButtons >> i) & 1u) src = static_cast<u8>(i + 1); }
        else if (i < 36) { if ((v.hat >> (i - 32)) & 1u) src = static_cast<u8>(PSRC_HAT + i - 32); }
        else {
            const int a = i - 36;
            if (!((v.axisMask & seen) >> a & 1u) || v.axisHi[a] <= v.axisLo[a]) continue;
            const double span = static_cast<double>(v.axisHi[a]) - v.axisLo[a];
            const double from = (static_cast<double>(rest[a]) - v.axisLo[a]) / span;
            const double d = (static_cast<double>(v.axisValue[a]) - v.axisLo[a]) / span - from;
            if (d < 0.25 && d > -0.25) continue;
            // Un eje que descansa en un extremo es un gatillo: cuenta entero.
            const int part = from < 0.18 ? PSRC_FULL : from > 0.82 ? PSRC_FULL_INV : d > 0.0 ? PSRC_POS : PSRC_NEG;
            src = static_cast<u8>(PSRC_AXIS + a * 4 + part);
        }
        if (src == 0u) continue;
        PadCfg_Source(src, one, sizeof(one));
        n += _snprintf(out + n, static_cast<size_t>(cap - n - 1), "%s%s", n ? ", " : "", one);
    }
    out[cap - 1] = '\0';
}

const struct { unsigned mask; u8 target; } kOut[] = {
    { 0x1000u, PT_A }, { 0x2000u, PT_B }, { 0x4000u, PT_X }, { 0x8000u, PT_Y }, { 0x0010u, PT_START },
    { 0x0020u, PT_SELECT }, { 0x0400u, PT_HOTKEY }, { 0x0001u, PT_UP }, { 0x0002u, PT_DOWN }, { 0x0004u, PT_LEFT },
    { 0x0008u, PT_RIGHT }, { 0x0100u, PT_LSHOULDER }, { 0x0200u, PT_RSHOULDER }, { 0x0040u, PT_LTHUMB }, { 0x0080u, PT_RTHUMB }
};
const int kOutCount = sizeof(kOut) / sizeof(kOut[0]);

void MappedText(const PadArtState& s, char* out, int cap) {
    int n = 0;
    out[0] = '\0';
    const int kFar = 16000;
    const bool ax[10] = { s.lt > 60, s.rt > 60, s.ly > kFar, s.ly < -kFar, s.lx < -kFar, s.lx > kFar,
                          s.ry > kFar, s.ry < -kFar, s.rx < -kFar, s.rx > kFar };
    for (int i = 0; i < kOutCount + 10 && n < cap - 24; ++i) {
        const bool on = i < kOutCount ? (s.buttons & kOut[i].mask) != 0u : ax[i - kOutCount];
        const int t = i < kOutCount ? kOut[i].target : PT_LTRIGGER + i - kOutCount;
        if (on) n += _snprintf(out + n, static_cast<size_t>(cap - n - 1), "%s%s", n ? ", " : "", PadMap_TargetName(t));
    }
    out[cap - 1] = '\0';
}

} // namespace

const char* PadScreen_ArtTitle(PadArtId id) {
    switch (id) {
        case PAD_ART_GUITAR:     return MText(MT_PADWIZ_K_GUITAR);
        case PAD_ART_DRUMS:      return MText(MT_PADWIZ_K_DRUMS);
        case PAD_ART_WHEEL:      return MText(MT_PADWIZ_K_WHEEL);
        case PAD_ART_FIGHTSTICK: return MText(MT_PADWIZ_K_STICK);
        case PAD_ART_GENERIC:    return MText(MT_PADWIZ_K_PAD);
        default:                 return PadArt_Name(id);
    }
}

// ---------------------------------------------------------------- Probador

PadTester::PadTester() : m_art(PAD_ART_GENERIC), m_player(-1), m_online(false), m_seen(0u) { Open(); }

void PadTester::Open() {
    m_newDevice[0] = '\0';
    memset(&m_tap, 0, sizeof(m_tap));
    memset(&m_map, 0, sizeof(m_map));
    memset(&m_state, 0, sizeof(m_state));
    memset(&m_drawn, 0, sizeof(m_drawn));
    memset(&m_dev, 0, sizeof(m_dev));
    m_tap.index = -1;
    m_player = -1;
    m_online = false;
    m_art = PAD_ART_GENERIC;
    ClearSeen();
}

void PadTester::ClearSeen() { m_seen = 0u; }

void PadTester::Update(PadHost& host, int player) {
    const unsigned now = host.NowMs();
    if (player != m_player || now - m_tap.polled >= 250u) {
        const bool other = player != m_player;
        AnyLinkPadMapInfo was = m_tap.info;
        const int before = m_tap.index;
        m_player = player;
        m_tap.polled = now;
        m_tap.index = -1;
        host.NewDevice(m_newDevice, sizeof(m_newDevice));
        // Con el primer jugador vale tambien un mando que aun no tiene numero.
        PadArtState st;
        PadArtDevice dev;
        memset(&st, 0, sizeof(st));
        memset(&dev, 0, sizeof(dev));
        const bool any = player == 0 && host.ReadPlayer(0, st, dev);
        for (int pass = 0; pass < (any ? 2 : 1) && m_tap.index < 0; ++pass) {
            unsigned count = 1u;
            for (unsigned i = 0; i < count && m_tap.index < 0; ++i) {
                if (!host.QueryPad(static_cast<int>(i), 0u, m_tap.info)) break;
                count = m_tap.info.count;
                if (i >= count) break;
                const AnyLinkPadMapInfo& q = m_tap.info;
                if (pass == 0 ? q.player == static_cast<unsigned>(player) : q.player >= 4u && q.vid == dev.vid && q.pid == dev.pid) {
                    m_tap.index = static_cast<int>(i);
                }
            }
        }
        if (other || m_tap.index < 0 || before < 0 || !SamePad(was, m_tap.info) || was.hasFile != m_tap.info.hasFile) {
            ClearSeen();
            memset(&m_map, 0, sizeof(m_map));
            memset(&m_tap.live, 0, sizeof(m_tap.live));
            static char text[ANYLINK_PADMAP_TEXT];
            int scope = 0;
            const int len = ReadText(host, m_tap.index, text, sizeof(text), scope);
            PadMap_Parse(text, static_cast<u32>(len), 0u, false, m_map);
        }
    }
    ReadLive(host, m_tap);
    if (m_tap.index >= 0 && !m_tap.hasLive) m_tap.polled = now - 250u;     // se ha ido: buscarlo ya

    memset(&m_state, 0, sizeof(m_state));
    memset(&m_dev, 0, sizeof(m_dev));
    m_online = host.ReadPlayer(player, m_state, m_dev);
    if (m_tap.index >= 0) FillDevice(m_tap, m_dev);
    m_art = PadArt_ForDevice(m_dev);
    m_drawn = m_state;
    const AnyLinkPadLive& v = m_tap.live;
    if (m_tap.hasLive && v.reports != 0u) {
        m_online = true;
        m_state.buttons |= v.mappedButtons & 0x0400u;       // XInput no enseña la guia
        m_drawn.buttons = v.mappedButtons;
        m_drawn.lt = static_cast<unsigned char>(v.leftTrigger);
        m_drawn.rt = static_cast<unsigned char>(v.rightTrigger);
        m_drawn.lx = static_cast<short>(v.leftX);
        m_drawn.ly = static_cast<short>(v.leftY);
        m_drawn.rx = static_cast<short>(v.rightX);
        m_drawn.ry = static_cast<short>(v.rightY);
        m_drawn.native = m_tap.info.nativeKind != 0u;
        m_drawn.nativeButtons = v.nativeButtons;
        for (int a = 0; a < ANYLINK_PERIPH_AXES; ++a) {
            if (!((v.axisMask >> a) & 1u)) continue;
            if (!((m_seen >> a) & 1u)) m_lo[a] = m_hi[a] = m_rest[a] = v.axisValue[a];
            m_seen |= 1u << a;
            if (v.axisValue[a] < m_lo[a]) m_lo[a] = v.axisValue[a];
            if (v.axisValue[a] > m_hi[a]) m_hi[a] = v.axisValue[a];
        }
    }
}

void PadTester::Draw(XboxClassicRenderer& r, PadView& view, const PadSkin& k, int player, bool online,
                     const char* name, float x, float y, float w, float h, float timeSec) {
    if (r.Compact()) {
        CompactFlow& flow = CompactFlow::Get();
        const bool on = flow.On();
        flow.End();
        DrawCompact(r, view, k, player, online, name, x, y, w, h, timeSec);
        if (on) flow.Resume();
        return;
    }
    const float u = r.GetUiScale();
    const float gap = 8.0f * u, pad = 8.0f * u;
    const float colW = floorf(w * 0.27f), midX = x + colW + gap, midW = w - 2.0f * (colW + gap);
    const float s = Clamp(1.2f * u, 0.9f, 1.8f), glyph = 8.0f * r.EffectiveTextScale(s);
    const float row = h / 29.0f;
    char buf[256], num[16];
    const AnyLinkPadLive& v = m_tap.live;
    const bool raw = m_tap.hasLive && v.reports != 0u;

    // ---- Crudo
    Card(r, k, x, y, colW, h, u);
    float cy = y + pad;
    const float inX = x + pad, inW = colW - 2.0f * pad;
    Put(r, inX, cy, inW, s * 1.15f, s, k.limeTop, MText(MT_PADTEST_RAW));
    cy += row * 1.4f;
    if (!raw) {
        if (online) Paragraph(r, inX, cy, inW, s, row, k.textDim, MText(m_tap.index >= 0 ? MT_PADWIZ_REST : MT_PADTEST_NO_RAW), 12);
        if (m_newDevice[0] && m_tap.index < 0) {
            // Aqui no hay mando que ensenar: que se vea lo que se acaba de enchufar.
            cy = y + h * 0.36f;
            Paragraph(r, inX, cy, inW, s, row, k.limeTop, MText(MT_NEWDEV), 2);
            Paragraph(r, inX, cy + row * 2.4f, inW, s, row, k.textLight, m_newDevice, 16);
        }
    } else {
        Put(r, inX, cy, inW, s, s, k.textDim, "button");
        cy += row;
        const int shown = v.buttonCount > 16u || (v.rawButtons >> 16) ? 32 : 16;
        for (int b = 0; b < shown; ++b) {
            _snprintf(num, sizeof(num) - 1u, "%d", b);
            Cell(r, k, inX + floorf(inW / 8.0f) * static_cast<float>(b & 7), cy + row * 1.25f * static_cast<float>(b >> 3),
                 floorf(inW / 8.0f), row * 1.25f, num, ((v.rawButtons >> b) & 1u) != 0u, s);
        }
        cy += row * 1.25f * static_cast<float>(shown / 8) + row * 0.5f;
        if (v.hasHat) {
            static const char* const kHat[4] = { "1", "2", "4", "8" };
            Put(r, inX, cy + (row * 1.25f - glyph) * 0.5f, inW * 0.45f, s, s, k.textDim, "hat 0");
            for (int d = 0; d < 4; ++d) {
                Cell(r, k, inX + inW * 0.5f + floorf(inW / 8.0f) * static_cast<float>(d), cy, floorf(inW / 8.0f), row * 1.25f,
                     kHat[d], ((v.hat >> d) & 1u) != 0u, s);
            }
            cy += row * 1.75f;
        }
        Put(r, inX, cy, inW, s, s, k.textDim, "axis  (min/max)");
        cy += row * 1.1f;
        int axes = 0;
        for (int a = 0; a < ANYLINK_PERIPH_AXES; ++a) if ((v.axisMask >> a) & 1u) ++axes;
        const float left = y + h - pad - cy;
        float step = axes ? left / static_cast<float>(axes) : row;
        if (step > row * 1.5f) step = row * 1.5f;
        const float numW = 6.0f * glyph, tagW = 2.5f * glyph;
        for (int a = 0; a < ANYLINK_PERIPH_AXES; ++a) {
            if (!((v.axisMask >> a) & 1u)) continue;
            const double lo = v.axisLo[a], span = static_cast<double>(v.axisHi[a]) - lo;
            const float at = span > 0.0 ? Clamp(static_cast<float>((v.axisValue[a] - lo) / span), 0.0f, 1.0f) : 0.5f;
            const float sLo = span > 0.0 ? Clamp(static_cast<float>((m_lo[a] - lo) / span), 0.0f, 1.0f) : 0.5f;
            const float sHi = span > 0.0 ? Clamp(static_cast<float>((m_hi[a] - lo) / span), 0.0f, 1.0f) : 0.5f;
            _snprintf(num, sizeof(num) - 1u, "%d", a);
            Put(r, inX, cy, tagW, s, s, k.textLight, num);
            AxisBar(r, k, inX + tagW, cy, inW - tagW - numW, glyph, at, sLo, sHi, true);
            _snprintf(num, sizeof(num) - 1u, "%d", v.axisValue[a]);
            Put(r, inX + inW, cy, numW, s, s, k.textLight, num, TEXT_ALIGN_RIGHT);
            cy += step;
        }
    }

    // ---- Mapeado
    const float mx = x + w - colW, mIn = mx + pad;
    Card(r, k, mx, y, colW, h, u);
    cy = y + pad;
    Put(r, mIn, cy, inW, s * 1.15f, s, k.limeTop, MText(MT_PADTEST_MAPPED));
    cy += row * 1.4f;
    for (int i = 0; i < kOutCount; ++i) {
        const bool on = (m_state.buttons & kOut[i].mask) != 0u;
        if (on) r.DrawRectSolid(mIn - 2.0f, cy - 1.0f, inW + 4.0f, glyph + 2.0f, k.limeTop);
        Put(r, mIn, cy, inW, s, s, on ? k.textDark : k.textDim, PadMap_TargetName(kOut[i].target));
        cy += row * 1.18f;
    }
    cy += row * 0.4f;
    static const char* const kAx[6] = { "LX", "LY", "RX", "RY", "LT", "RT" };
    const int val[6] = { m_state.lx, m_state.ly, m_state.rx, m_state.ry, m_state.lt, m_state.rt };
    for (int i = 0; i < 6; ++i) {
        const float at = i < 4 ? Clamp(0.5f + val[i] / 65534.0f, 0.0f, 1.0f) : val[i] / 255.0f;
        Put(r, mIn, cy, 3.0f * glyph, s, s, k.textLight, kAx[i]);
        AxisBar(r, k, mIn + 2.5f * glyph, cy, inW - 8.5f * glyph, glyph, at, 0.0f, 0.0f, i < 4);
        _snprintf(num, sizeof(num) - 1u, "%d", val[i]);
        Put(r, mIn + inW, cy, 6.0f * glyph, s, s, k.textLight, num, TEXT_ALIGN_RIGHT);
        cy += row * 1.3f;
    }

    // ---- Dibujo
    const float centre = midX + midW * 0.5f;
    if (!online) {
        _snprintf(buf, sizeof(buf) - 1u, "P%d: %s", player + 1, MText(MT_TESTER_NO_PAD));
        buf[sizeof(buf) - 1u] = '\0';
        view.Draw(r, PAD_ART_GENERIC, midX, y + row * 2.0f, midW, midW * 0.625f, m_drawn, NULL, timeSec);
        Paragraph(r, centre, y + 2.0f * u, midW, s, row, D3DCOLOR_ARGB(255, 255, 175, 110), buf, 2, TEXT_ALIGN_CENTER);
        return;
    }
    if (m_tap.index >= 0) {
        _snprintf(buf, sizeof(buf) - 1u, "%s  %s %04X:%04X", PadScreen_ArtTitle(m_art), BusName(m_tap.info.transport), m_tap.info.vid, m_tap.info.pid);
    } else {
        _snprintf(buf, sizeof(buf) - 1u, "%s", PadScreen_ArtTitle(m_art));
    }
    buf[sizeof(buf) - 1u] = '\0';
    Put(r, centre, y + 2.0f * u, midW, s * 1.1f, s * 0.8f, k.limeTop, buf, TEXT_ALIGN_CENTER);
    if (name && name[0]) Put(r, centre, y + 2.0f * u + row, midW, s, s * 0.8f, k.textDim, name, TEXT_ALIGN_CENTER);
    float artH = midW * 0.625f;
    if (artH > h * 0.56f) artH = h * 0.56f;
    const float artY = y + row * 2.4f;
    view.Draw(r, m_art, midX, artY, midW, artH, m_drawn, NULL, timeSec);

    // Lo pulsado, con el nombre crudo y con el de RetroBat
    cy = artY + artH + row * 0.5f;
    if (raw) {
        RawText(v, m_seen, m_rest, buf, sizeof(buf));
        Paragraph(r, centre, cy, midW, s, row, k.textLight, buf[0] ? buf : "-", 2, TEXT_ALIGN_CENTER);
    }
    cy += row * 2.1f;
    MappedText(m_state, buf, sizeof(buf));
    Paragraph(r, centre, cy, midW, s, row, k.limeTop, buf[0] ? buf : "-", 2, TEXT_ALIGN_CENTER);
    cy += row * 2.4f;

    // Sticks con la zona muerta que aplica AnyLink
    const float room = y + h - cy;
    float rad = (room - row * 2.4f) * 0.5f;
    if (rad > midW * 0.17f) rad = midW * 0.17f;
    if (rad < 8.0f) return;
    for (int i = 0; i < 2; ++i) {
        const float sx = midX + midW * (i ? 0.75f : 0.25f), sy = cy + rad;
        StickDial(r, k, sx, sy, rad, i ? m_state.rx : m_state.lx, i ? m_state.ry : m_state.ly, m_map.deadzone[i]);
        Put(r, sx, sy + rad + row * 0.4f, midW * 0.49f, s, s * 0.8f, k.textLight, i ? "RS" : "LS", TEXT_ALIGN_CENTER);
        _snprintf(buf, sizeof(buf) - 1u, "%s %d%%", MText(MT_ANALOG_DZ), m_map.deadzone[i]);
        Put(r, sx, sy + rad + row * 1.4f, midW * 0.49f, s, s * 0.8f, m_map.deadzone[i] ? D3DCOLOR_ARGB(255, 255, 205, 70) : k.textDim, buf, TEXT_ALIGN_CENTER);
    }
}

// SD y 4:3: a la izquierda lo que manda el mando; a la derecha, el dibujo y lo que recibe el juego.
void PadTester::DrawCompact(XboxClassicRenderer& r, PadView& view, const PadSkin& k, int player, bool online,
                            const char* name, float x, float y, float w, float h, float timeSec) {
    const float s = r.GetBodyScale(), adv = r.TextAdvance(s), glyph = 8.0f * r.EffectiveTextScale(s);
    const float step = CompactFlow::Step(r), gap = adv, bottom = y + h;
    const AnyLinkPadLive& v = m_tap.live;
    const bool raw = m_tap.hasLive && v.reports != 0u;
    char buf[256], num[16];
    if (!online) {
        _snprintf(buf, sizeof(buf) - 1u, "P%d: %s", player + 1, MText(MT_TESTER_NO_PAD));
        buf[sizeof(buf) - 1u] = '\0';
        float cy = CompactFlow::Paragraph(r, x, y, w, D3DCOLOR_ARGB(255, 255, 175, 110), buf);
        if (m_newDevice[0] && m_tap.index < 0) {
            cy = CompactFlow::Paragraph(r, x, cy + step * 0.3f, w, k.limeTop, MText(MT_NEWDEV));
            cy = CompactFlow::Paragraph(r, x, cy, w, k.textLight, m_newDevice);
        }
        if (bottom - cy > step * 2.0f) view.Draw(r, PAD_ART_GENERIC, x, cy + 4.0f, w, bottom - cy - 8.0f, m_drawn, NULL, timeSec);
        return;
    }
    // Abajo, a todo el ancho, lo pulsado con los nombres de los .cfg.
    MappedText(m_state, buf, sizeof(buf));
    float footY = bottom - 2.0f * step;
    CompactFlow::Paragraph(r, x, footY + (CompactFlow::Lines(r, w, buf) < 2 ? step : 0.0f), w, k.limeTop, buf[0] ? buf : "-");
    if (raw) {
        RawText(v, m_seen, m_rest, buf, sizeof(buf));
        const int chars = static_cast<int>(w / adv);
        if (static_cast<int>(strlen(buf)) > chars) buf[chars] = '\0';
        footY -= step;
        Put(r, x, footY, w, s, s, k.textLight, buf[0] ? buf : "-");
    }
    footY -= 3.0f;

    const float colW = floorf((w - gap) * 0.5f), rx = x + w - colW;
    float cy = CompactFlow::Paragraph(r, x, y, colW, k.limeTop, MText(MT_PADTEST_RAW));
    if (!raw) {
        CompactFlow::Paragraph(r, x, cy, colW, k.textDim, MText(m_tap.index >= 0 ? MT_PADWIZ_REST : MT_PADTEST_NO_RAW));
    } else {
        int axes = 0;
        for (int a = 0; a < ANYLINK_PERIPH_AXES; ++a) if ((v.axisMask >> a) & 1u) ++axes;
        const int shown = v.buttonCount > 16u || (v.rawButtons >> 16) ? 32 : 16;
        const float rows = static_cast<float>(shown / 8 + (v.hasHat ? 1 : 0) + axes);
        float row = (footY - cy) / rows;
        if (row > step * 1.2f) row = step * 1.2f;
        const float cell = floorf(colW / 8.0f);
        for (int b = 0; b < shown; ++b) {
            _snprintf(num, sizeof(num) - 1u, "%d", b);
            Cell(r, k, x + cell * static_cast<float>(b & 7), cy + row * static_cast<float>(b >> 3), cell, row, num,
                 ((v.rawButtons >> b) & 1u) != 0u, s);
        }
        cy += row * static_cast<float>(shown / 8);
        if (v.hasHat) {
            static const char* const kHat[4] = { "1", "2", "4", "8" };
            Put(r, x, cy + (row - glyph) * 0.5f, cell * 4.0f, s, s, k.textDim, "hat 0");
            for (int d = 0; d < 4; ++d) {
                Cell(r, k, x + cell * static_cast<float>(d + 4), cy, cell, row, kHat[d], ((v.hat >> d) & 1u) != 0u, s);
            }
            cy += row;
        }
        for (int a = 0; a < ANYLINK_PERIPH_AXES; ++a) {
            if (!((v.axisMask >> a) & 1u)) continue;
            const double lo = v.axisLo[a], span = static_cast<double>(v.axisHi[a]) - lo;
            const float at = span > 0.0 ? Clamp(static_cast<float>((v.axisValue[a] - lo) / span), 0.0f, 1.0f) : 0.5f;
            const float sLo = span > 0.0 ? Clamp(static_cast<float>((m_lo[a] - lo) / span), 0.0f, 1.0f) : 0.5f;
            const float sHi = span > 0.0 ? Clamp(static_cast<float>((m_hi[a] - lo) / span), 0.0f, 1.0f) : 0.5f;
            const float ty = cy + (row - glyph) * 0.5f;
            _snprintf(num, sizeof(num) - 1u, "axis %d", a);
            Put(r, x, ty, adv * 6.0f + 1.0f, s, s, k.textDim, num);
            AxisBar(r, k, x + adv * 6.6f, ty, colW - adv * 13.2f, glyph, at, sLo, sHi, true);
            _snprintf(num, sizeof(num) - 1u, "%d", v.axisValue[a]);
            Put(r, x + colW, ty, adv * 6.0f + 1.0f, s, s, k.textLight, num, TEXT_ALIGN_RIGHT);
            cy += row;
        }
    }

    cy = y;
    if (m_tap.index >= 0) {
        _snprintf(buf, sizeof(buf) - 1u, "%s %s %04X:%04X", PadScreen_ArtTitle(m_art), BusName(m_tap.info.transport), m_tap.info.vid, m_tap.info.pid);
    } else {
        _snprintf(buf, sizeof(buf) - 1u, "%s", name && name[0] ? name : PadScreen_ArtTitle(m_art));
    }
    buf[sizeof(buf) - 1u] = '\0';
    cy = CompactFlow::Paragraph(r, rx, cy, colW, k.limeTop, buf);
    float axisY = footY - step * 7.0f;
    if (axisY - cy > step * 1.5f) view.Draw(r, m_art, rx, cy, colW, axisY - cy - 3.0f, m_drawn, NULL, timeSec);
    static const char* const kAx[6] = { "LX", "LY", "RX", "RY", "LT", "RT" };
    const int val[6] = { m_state.lx, m_state.ly, m_state.rx, m_state.ry, m_state.lt, m_state.rt };
    for (int i = 0; i < 6; ++i) {
        const float at = i < 4 ? Clamp(0.5f + val[i] / 65534.0f, 0.0f, 1.0f) : val[i] / 255.0f;
        Put(r, rx, axisY, adv * 2.0f + 1.0f, s, s, k.textLight, kAx[i]);
        AxisBar(r, k, rx + adv * 2.6f, axisY, colW - adv * 9.2f, glyph, at, 0.0f, 0.0f, i < 4);
        _snprintf(num, sizeof(num) - 1u, "%d", val[i]);
        Put(r, rx + colW, axisY, adv * 6.0f + 1.0f, s, s, k.textLight, num, TEXT_ALIGN_RIGHT);
        axisY += step;
    }
    // Zona muerta que aplica AnyLink a cada stick.
    _snprintf(buf, sizeof(buf) - 1u, "%s %d%% %d%%", MText(MT_ANALOG_DZ), m_map.deadzone[0], m_map.deadzone[1]);
    buf[sizeof(buf) - 1u] = '\0';
    Put(r, rx, axisY, colW, s, s * 0.8f, m_map.deadzone[0] || m_map.deadzone[1] ? D3DCOLOR_ARGB(255, 255, 205, 70) : k.textDim, buf);
}

// ---------------------------------------------------------------- Asistente

PadWizardScreen::PadWizardScreen()
    : m_cursor(0), m_kind(0), m_scope(1), m_game(0), m_fileScope(0), m_hasSection(false), m_kindTouched(false), m_sure(false),
      m_running(false), m_block(0u), m_others(0u), m_othersReady(0u), m_usedMs(0u), m_len(0) {
    memset(&m_tap, 0, sizeof(m_tap));
    memset(&m_dev, 0, sizeof(m_dev));
    m_tap.index = -1;
    m_text[0] = '\0';
    m_wiz.Start(PADWIZ_PAD);
}

void PadWizardScreen::Open(PadHost& host, u32 title) {
    m_cursor = 0;
    m_game = 0;
    for (int i = 0; title != 0u && i < host.TitleCount(); ++i) if (host.TitleAt(i) == title) m_game = i + 1;
    m_scope = 1;
    m_running = m_sure = m_kindTouched = false;
    m_tap.index = 0;
    m_tap.info.count = 0u;
    m_block = host.NowMs() + 300u;
    Refresh(host);
}

u32 PadWizardScreen::Title(PadHost& host) const {
    return m_game > 0 && m_game <= host.TitleCount() ? host.TitleAt(m_game - 1) : 0u;
}

PadArtId PadWizardScreen::Art() const {
    // Lo que elige el usuario manda sobre lo detectado.
    if (m_kind == PADWIZ_GUITAR) return PAD_ART_GUITAR;
    if (m_kind == PADWIZ_DRUMS) return PAD_ART_DRUMS;
    if (m_kind == PADWIZ_WHEEL) return PAD_ART_WHEEL;
    const PadArtId id = PadArt_ForDevice(m_dev);
    return id == PAD_ART_GUITAR || id == PAD_ART_DRUMS || id == PAD_ART_WHEEL ? PAD_ART_GENERIC : id;
}

bool PadWizardScreen::ScopeOk(int scope) const {
    if (scope < 1 || scope > 3) return false;
    // Un archivo mas general quedaria tapado por el que ya hay.
    return scope >= m_fileScope && (scope == 3 ? m_tap.info.tag != 0u : m_tap.info.vid != 0u);
}

bool PadWizardScreen::Refresh(PadHost& host) {
    const AnyLinkPadMapInfo was = m_tap.info;
    m_tap.polled = host.NowMs();
    if (!host.QueryPad(m_tap.index, Title(host), m_tap.info)) m_tap.info.count = 0u;
    if (m_tap.index >= static_cast<int>(m_tap.info.count) && m_tap.index > 0) {
        m_tap.index = 0;
        if (!host.QueryPad(0, Title(host), m_tap.info)) m_tap.info.count = 0u;
    }
    if (m_tap.info.count == 0u) {
        m_tap.hasLive = false;
        m_len = m_fileScope = 0;
        m_hasSection = false;
        return false;
    }
    const bool other = was.count == 0u || !SamePad(was, m_tap.info);
    if (other) memset(&m_tap.live, 0, sizeof(m_tap.live));
    m_len = ReadText(host, m_tap.index, m_text, sizeof(m_text), m_fileScope);
    m_hasSection = PadCfg_HasSection(m_text, m_len, Title(host));
    memset(&m_dev, 0, sizeof(m_dev));
    FillDevice(m_tap, m_dev);
    if (other) m_kindTouched = false;
    if (!ScopeOk(m_scope)) for (int s = 1; s <= 3; ++s) if (ScopeOk(s)) { m_scope = s; break; }
    return true;
}

bool PadWizardScreen::Update(PadHost& host, const PadKeys& keys, unsigned dtMs) {
    if (m_running) {
        Run(host, dtMs);
        return true;
    }
    const unsigned now = host.NowMs();
    if (now - m_tap.polled >= 500u) Refresh(host);
    ReadLive(host, m_tap);
    if (m_tap.hasLive && m_tap.live.reports != 0u) {
        FillDevice(m_tap, m_dev);
        if (!m_kindTouched) {
            const PadArtId id = PadArt_ForDevice(m_dev);
            m_kind = id == PAD_ART_GUITAR ? PADWIZ_GUITAR : id == PAD_ART_DRUMS ? PADWIZ_DRUMS : id == PAD_ART_WHEEL ? PADWIZ_WHEEL : PADWIZ_PAD;
        }
    }
    if (static_cast<int>(m_block - now) > 0) return true;
    if (keys.b) return false;
    if (keys.up || keys.down) {
        m_cursor = (m_cursor + (keys.up ? ROW_COUNT - 1 : 1)) % ROW_COUNT;
        m_sure = false;
    }
    if (m_tap.info.count == 0u) return true;
    const int step = keys.left ? -1 : keys.right || keys.a ? 1 : 0;
    if (step == 0) return true;
    if (m_cursor != ROW_DELETE) m_sure = false;
    switch (m_cursor) {
        case ROW_DEVICE: {
            const int n = static_cast<int>(m_tap.info.count);
            m_tap.index = (m_tap.index + step + n) % n;
            Refresh(host);
            break;
        }
        case ROW_KIND:
            m_kind = (m_kind + step + PADWIZ_KIND_COUNT) % PADWIZ_KIND_COUNT;
            m_kindTouched = true;
            break;
        case ROW_SCOPE:
            for (int i = 0, s = m_scope; i < 3; ++i) {
                s = (s - 1 + step + 3) % 3 + 1;
                if (ScopeOk(s)) { m_scope = s; break; }
            }
            break;
        case ROW_GAME: {
            const int n = host.TitleCount() + 1;
            m_game = (m_game + step + n) % n;
            Refresh(host);
            break;
        }
        case ROW_START:  if (keys.a) Begin(host); break;
        case ROW_EXPORT: if (keys.a) Export(host); break;
        case ROW_DELETE:
            if (!keys.a || !m_hasSection) break;
            if (m_sure) Delete(host);
            m_sure = !m_sure;
            break;
        default: break;
    }
    return true;
}

void PadWizardScreen::Begin(PadHost& host) {
    // Sin datos en vivo (un plugin anterior) no hay nada que aprender.
    ReadLive(host, m_tap);
    if (!Refresh(host) || !ScopeOk(m_scope) || !m_tap.hasLive) { host.Toast(MText(MT_UNAVAILABLE)); return; }
    m_wiz.Start(m_kind);
    m_running = true;
    m_othersReady = 0u;
    m_usedMs = 0u;
}

void PadWizardScreen::Run(PadHost& host, unsigned dtMs) {
    const unsigned now = host.NowMs();
    if (now - m_tap.polled >= 250u || !m_tap.hasLive) {
        // El mismo mando, aunque cambie de sitio en la lista al irse otro.
        m_tap.polled = now;
        int found = -1;
        unsigned count = 1u;
        for (unsigned i = 0; i < count && found < 0; ++i) {
            if (!host.QueryPad(static_cast<int>(i), 0u, g_io)) break;
            count = g_io.count;
            if (i < count && SamePad(g_io, m_tap.info)) found = static_cast<int>(i);
        }
        if (found < 0) {
            m_running = false;
            m_block = now + 500u;
            host.Toast(MText(MT_PADWIZ_LOST));
            Refresh(host);
            return;
        }
        m_tap.index = found;
    }
    ReadLive(host, m_tap);
    if (m_usedMs > dtMs) m_usedMs -= dtMs; else m_usedMs = 0u;

    // Los demas mandos: X saltar, Y volver, B cancelar, A guardar al final.
    u8 others = 0u;
    for (int p = 0; p < 4; ++p) {
        if (static_cast<unsigned>(p) == m_tap.info.player) continue;
        PadArtState st;
        PadArtDevice dev;
        memset(&st, 0, sizeof(st));
        memset(&dev, 0, sizeof(dev));
        if (!host.ReadPlayer(p, st, dev)) continue;
        // El que se configura, si aun no tiene jugador, no es otro.
        if (m_tap.info.player >= 4u && dev.vid == m_tap.info.vid && dev.pid == m_tap.info.pid) continue;
        others = static_cast<u8>(others | ((st.buttons >> 12) & 0x0Fu));
    }
    const u8 fresh = m_othersReady ? static_cast<u8>(others & ~m_others) : 0u;
    m_others = others;
    m_othersReady = 1u;
    PadWizEvent e = PADWIZ_EV_NONE;
    if (fresh & 2u) m_wiz.Cancel();
    else if (fresh & 8u) e = m_wiz.Back();
    else if (fresh & 4u) e = m_wiz.Phase() == PADWIZ_ASK ? m_wiz.Skip() : m_wiz.Phase() == PADWIZ_REVIEW ? m_wiz.Back() : e;
    else if (fresh & 1u) m_wiz.Accept();
    else if (m_tap.hasLive) e = m_wiz.Update(m_tap.live, dtMs);
    if (e == PADWIZ_EV_USED) m_usedMs = 2500u;
    else if (e != PADWIZ_EV_NONE) m_usedMs = 0u;

    if (m_wiz.Phase() == PADWIZ_CANCELLED) {
        m_running = false;
        m_block = now + 700u;
        host.Toast(MText(MT_PADWIZ_CANCELLED));
    } else if (m_wiz.Phase() == PADWIZ_SAVE) {
        m_running = false;
        m_block = now + 700u;
        Finish(host);
    }
}

bool PadWizardScreen::Write(PadHost& host, int len, int scope) {
    // g_io.text ya lleva el texto.
    if (len < 0) return false;
    g_io.textLen = static_cast<unsigned>(len);
    g_io.value = static_cast<unsigned>(scope);
    g_io.titleId = Title(host);
    return host.PadOp(ANYLINK_PADMAP_WRITE, static_cast<u32>(m_tap.index), g_io);
}

void PadWizardScreen::Finish(PadHost& host) {
    // Lo que haya ahora en el disco: puede haber cambiado mientras tanto.
    const u32 title = Title(host);
    m_len = ReadText(host, m_tap.index, m_text, sizeof(m_text), m_fileScope);
    static PadMap keep, made;
    PadMap_Parse(m_text, static_cast<u32>(m_len), title, false, keep);
    m_wiz.Result(m_fileScope ? &keep : NULL, title != 0u, made);
    static char body[ANYLINK_PADMAP_TEXT];
    bool ok = ScopeOk(m_scope) && PadCfg_Body(made, title != 0u, body, sizeof(body)) > 0;
    if (ok) ok = Write(host, PadCfg_ReplaceSection(m_text, m_len, title, body, g_io.text, sizeof(g_io.text)), m_scope);
    host.Toast(MText(ok ? MT_PADWIZ_SAVED : MT_PADWIZ_SAVE_FAIL));
    Refresh(host);
}

void PadWizardScreen::Delete(PadHost& host) {
    int len = PadCfg_ReplaceSection(m_text, m_len, Title(host), "", g_io.text, sizeof(g_io.text));
    if (len > 0 && !PadCfg_HasContent(g_io.text, len)) len = 0;     // solo quedan notas: fuera el archivo
    host.Toast(MText(Write(host, len, m_fileScope) ? MT_PADWIZ_DELETED : MT_UNAVAILABLE));
    Refresh(host);
}

void PadWizardScreen::Export(PadHost& host) {
    static PadMap map;
    static char xml[4096];
    PadMap_Parse(m_text, static_cast<u32>(m_len), Title(host), false, map);
    int skipped = 0;
    AnyLinkPadLive live = m_tap.live;
    if (!m_tap.hasLive) memset(&live, 0, sizeof(live));
    const char* name = m_tap.info.player < 4u ? host.PlayerName(static_cast<int>(m_tap.info.player)) : "";
    const PadExport e = PadCfg_EsInput(map, live, m_tap.info.vid, m_tap.info.pid, name, xml, sizeof(xml), skipped);
    if (e == PADEXP_NO_MAP) { host.Toast(MText(MT_PADWIZ_EXP_NO_MAP)); return; }
    if (e == PADEXP_KNOWN_PAD) {
        // Sin ningun informe todavia no se sabe que mando es.
        host.Toast(MText(live.reports == 0u ? MT_UNAVAILABLE : MT_PADWIZ_EXP_KNOWN));
        return;
    }
    char file[48], shown[128], msg[224];
    _snprintf(file, sizeof(file) - 1u, "%04X_%04X_es_input.cfg", m_tap.info.vid, m_tap.info.pid);
    file[sizeof(file) - 1u] = '\0';
    shown[0] = '\0';
    if (e != PADEXP_OK || !host.SaveExport(file, xml, static_cast<int>(strlen(xml)), shown, sizeof(shown))) {
        host.Toast(MText(MT_UNAVAILABLE));
        return;
    }
    _snprintf(msg, sizeof(msg) - 1u, MText(MT_PADWIZ_EXPORTED), shown);
    msg[sizeof(msg) - 1u] = '\0';
    host.Toast(msg);
}

// Nombre de la entrada tal como la ve el usuario en su mando.
const char* PadWizardScreen::Label(int t) const {
    static char buf[2][96];
    static int turn = 0;
    if (m_kind == PADWIZ_GUITAR) {
        switch (t) {
            case PT_A: return MText(MT_PAD_FRET_G);
            case PT_B: return MText(MT_PAD_FRET_R);
            case PT_Y: return MText(MT_PAD_FRET_Y);
            case PT_X: return MText(MT_PAD_FRET_B);
            case PT_LSHOULDER: return MText(MT_PAD_FRET_O);
            case PT_UP: return MText(MT_PAD_STRUM_UP);
            case PT_DOWN: return MText(MT_PAD_STRUM_DOWN);
            case PT_RS_UP: return MText(MT_PAD_TILT);
            default: break;
        }
    }
    if (m_kind == PADWIZ_DRUMS && t == PT_LSHOULDER) return MText(MT_PAD_KICK);
    if (m_kind == PADWIZ_WHEEL) {
        switch (t) {
            case PT_LS_LEFT: return MText(MT_PAD_STEER_L);
            case PT_LS_RIGHT: return MText(MT_PAD_STEER_R);
            case PT_RTRIGGER: return MText(MT_PAD_GAS);
            case PT_LTRIGGER: return MText(MT_PAD_BRAKE);
            case PT_RS_UP: return MText(MT_PAD_CLUTCH);
            default: break;
        }
    }
    if (t >= PT_WHAMMY && t < PT_COUNT) {
        static const ManagerText k[PT_COUNT - PT_WHAMMY] = {
            MT_PAD_WHAMMY, MT_PAD_DRUM_R, MT_PAD_DRUM_Y, MT_PAD_DRUM_B, MT_PAD_DRUM_G, MT_PAD_CYM_Y, MT_PAD_CYM_B, MT_PAD_CYM_G
        };
        return MText(k[t - PT_WHAMMY]);
    }
    static const ManagerText kDpad[4] = { MT_DPAD_UP, MT_DPAD_DOWN, MT_DPAD_LEFT, MT_DPAD_RIGHT };
    if (t >= PT_UP && t <= PT_RIGHT) return MText(kDpad[t - PT_UP]);
    static const ManagerText kDir[4] = { MT_PAD_UP, MT_PAD_DOWN, MT_PAD_LEFT, MT_PAD_RIGHT };
    const bool stick = t >= PT_LS_UP && t <= PT_RS_RIGHT;
    if (stick || t == PT_LTHUMB || t == PT_RTHUMB) {
        const bool right = t == PT_RTHUMB || t >= PT_RS_UP;
        char* out = buf[turn ^= 1];
        _snprintf(out, sizeof(buf[0]) - 1u, "%s: %s", MText(right ? MT_PAD_RS : MT_PAD_LS), MText(stick ? kDir[(t - PT_LS_UP) & 3] : MT_PAD_CLICK));
        out[sizeof(buf[0]) - 1u] = '\0';
        return out;
    }
    if (Art() == PAD_ART_GENERIC && t <= PT_Y) {     // sin saber que letras lleva, por el sitio
        static const ManagerText kAt[4] = { MT_PAD_DOWN, MT_PAD_RIGHT, MT_PAD_LEFT, MT_PAD_UP };
        char* out = buf[turn ^= 1];
        _snprintf(out, sizeof(buf[0]) - 1u, "%s (%s)", PadArt_ButtonName(PAD_ART_GENERIC, t), MText(kAt[t]));
        out[sizeof(buf[0]) - 1u] = '\0';
        return out;
    }
    return PadArt_ButtonName(Art(), t);
}

void PadWizardScreen::Draw(XboxClassicRenderer& r, PadView& view, const PadSkin& k, PadHost& host,
                           float x, float y, float w, float h, float timeSec) {
    if (m_running) DrawRun(r, view, k, x, y, w, h, timeSec);
    else DrawSetup(r, view, k, host, x, y, w, h, timeSec);
}

void PadWizardScreen::DrawSetup(XboxClassicRenderer& r, PadView& view, const PadSkin& k, PadHost& host,
                                float x, float y, float w, float h, float timeSec) {
    const float u = r.GetUiScale();
    const float s = Clamp(1.45f * u, 0.95f, 2.1f), glyph = 8.0f * r.EffectiveTextScale(s);
    const float listW = floorf(w * 0.60f), gap = 14.0f * u, artX = x + listW + gap, artW = w - listW - gap;
    const float hintS = Clamp(1.2f * u, 0.9f, 1.8f), hintStep = 8.0f * r.EffectiveTextScale(hintS) + 4.0f * u + 1.0f;
    const float hintH = hintStep * 2.0f + 14.0f * u;
    const float step = (h - hintH) / ROW_COUNT, rowH = step * 0.84f;
    static const ManagerText kLabel[ROW_COUNT] = { MT_PERIPH_DEVICE, MT_PADWIZ_KIND, MT_PERIPH_SCOPE, MT_PADWIZ_GAME, MT_PADWIZ_START, MT_PADWIZ_EXPORT, MT_PADWIZ_DELETE };
    static const ManagerText kKind[PADWIZ_KIND_COUNT] = { MT_PADWIZ_K_PAD, MT_PADWIZ_K_GUITAR, MT_PADWIZ_K_DRUMS, MT_PADWIZ_K_WHEEL };
    const bool have = m_tap.info.count != 0u;
    CompactFlow& flow = CompactFlow::Get();
    for (int i = 0; i < ROW_COUNT; ++i) {
        const bool sel = i == m_cursor;
        const float ry = y + step * static_cast<float>(i);
        if (!flow.On()) r.DrawBeveledPanel(x, ry, listW, rowH, 7.0f * u, 7.0f * u, sel ? k.limeTop : D3DCOLOR_ARGB(118, 6, 27, 10),
                           sel ? k.limeBot : D3DCOLOR_ARGB(148, 3, 16, 6), sel ? D3DCOLOR_ARGB(235, 235, 255, 165) : k.panelEdge, k.panelSheen);
        char badge[96];
        const char* b = have ? MText(MT_PRESS_A) : "-";
        if (have) switch (i) {
            case ROW_DEVICE:
                _snprintf(badge, sizeof(badge) - 1u, "%s %04X:%04X  %d/%u", BusName(m_tap.info.transport), m_tap.info.vid, m_tap.info.pid, m_tap.index + 1, m_tap.info.count);
                b = badge;
                break;
            case ROW_KIND: b = MText(kKind[m_kind]); break;
            case ROW_SCOPE:
                if (m_scope == 2) { _snprintf(badge, sizeof(badge) - 1u, MText(MT_PADWIZ_S_BUS), BusName(m_tap.info.transport)); b = badge; }
                else b = MText(m_scope == 3 ? MT_PADWIZ_S_ONE : MT_PADWIZ_S_MODEL);
                break;
            case ROW_GAME:
                if (Title(host) == 0u) b = MText(MT_PERIPH_ALL_GAMES);
                else { _snprintf(badge, sizeof(badge) - 1u, "%08X", static_cast<unsigned>(Title(host))); b = badge; }
                break;
            case ROW_START: if (m_hasSection) b = MText(MT_PADWIZ_SAVED_BADGE); break;
            case ROW_DELETE: b = !m_hasSection ? "-" : MText(m_sure ? MT_PADWIZ_SURE : MT_PRESS_A); break;
            default: break;
        }
        badge[sizeof(badge) - 1u] = '\0';
        if (flow.On()) {
            flow.Row(MText(kLabel[i]), b, sel);
            continue;
        }
        const float ty = ry + (rowH - glyph) * 0.5f, in = 12.0f * u;
        const float lw = r.MeasureTextWidth(MText(kLabel[i]), s), room = listW - 2.0f * in;
        float bw = r.MeasureTextWidth(b, s);
        float left = lw;
        if (lw + bw + 12.0f * u > room) {       // no caben los dos: el texto cede hasta la mitad
            if (bw > room * 0.56f) bw = room * 0.56f;
            left = room - bw - 12.0f * u;
        }
        Put(r, x + in, ty, left + 1.0f, s, s * 0.62f, sel ? k.textDark : k.textLight, MText(kLabel[i]));
        Put(r, x + listW - in, ty, bw + 1.0f, s, s * 0.62f, sel ? k.textDark : k.limeTop, b, TEXT_ALIGN_RIGHT);
    }

    const PadArtId art = Art();
    PadArtState st;
    memset(&st, 0, sizeof(st));
    if (m_tap.hasLive && m_tap.live.reports != 0u) {
        const AnyLinkPadLive& v = m_tap.live;
        st.buttons = v.mappedButtons;
        st.lt = static_cast<unsigned char>(v.leftTrigger);
        st.rt = static_cast<unsigned char>(v.rightTrigger);
        st.lx = static_cast<short>(v.leftX);
        st.ly = static_cast<short>(v.leftY);
        st.rx = static_cast<short>(v.rightX);
        st.ry = static_cast<short>(v.rightY);
        st.native = m_tap.info.nativeKind != 0u;
        st.nativeButtons = v.nativeButtons;
    } else if (m_kind == PADWIZ_GUITAR) {
        st.rx = -32768;
    }
    const float areaH = h - hintH;
    if (flow.On()) {
        const CompactBox b = flow.Picture(0.30f);
        view.Draw(r, art, b.x, b.y, b.w, b.h, st, NULL, timeSec);
    } else {
        Card(r, k, artX, y, artW, areaH - step * 0.16f, u);
        view.Draw(r, art, artX + 4.0f * u, y + glyph * 1.5f, artW - 8.0f * u, areaH - glyph * 3.0f, st, NULL, timeSec);
    }
    Paragraph(r, artX + artW * 0.5f, y + 10.0f * u, artW - 16.0f * u, hintS, hintStep, k.limeTop, have ? PadScreen_ArtTitle(art) : MText(MT_PERIPH_NO_DEVICE), 2, TEXT_ALIGN_CENTER);

    const bool tight = m_cursor == ROW_SCOPE && m_fileScope > 1;
    Paragraph(r, x, y + h - hintH + 8.0f * u, w, hintS, hintStep, tight ? k.limeTop : k.textDim, MText(tight ? MT_PADWIZ_SCOPE_HINT : MT_PADWIZ_HINT), 2);
}

void PadWizardScreen::DrawRun(XboxClassicRenderer& r, PadView& view, const PadSkin& k, float x, float y, float w, float h, float timeSec) {
    const float u = r.GetUiScale();
    const float s = Clamp(1.25f * u, 0.95f, 1.9f), glyph = 8.0f * r.EffectiveTextScale(s), line = glyph + 5.0f * u;
    const float artW = floorf(w * 0.60f), gap = 14.0f * u, colX = x + artW + gap, colW = w - artW - gap;
    const float helpH = line * 4.0f, artH = h - helpH - 10.0f * u;
    const PadWizPhase phase = m_wiz.Phase();
    const PadArtId art = Art();

    PadArtState st;
    m_wiz.Preview(m_tap.live, st);
    PadMark mark;
    mark.ctl = PadArt_ControlForTarget(art, m_wiz.Target(), mark.dx, mark.dy);
    CompactFlow& flow = CompactFlow::Get();
    if (flow.On()) {
        const CompactBox b = flow.Picture(0.40f);
        view.Draw(r, art, b.x, b.y, b.w, b.h, st, phase == PADWIZ_ASK ? &mark : NULL, timeSec);
        DrawRunCompact(k);
        return;
    }
    Card(r, k, x, y, artW, artH, u);
    view.Draw(r, art, x + 6.0f * u, y + 6.0f * u, artW - 12.0f * u, artH - 12.0f * u, st, phase == PADWIZ_ASK ? &mark : NULL, timeSec);
    Card(r, k, colX, y, colW, artH, u);

    const float in = colX + 12.0f * u, inW = colW - 24.0f * u;
    float cy = y + 12.0f * u;
    char buf[192];
    if (phase == PADWIZ_REST) {
        Paragraph(r, in, cy, inW, s, line, k.textLight, MText(MT_PADWIZ_REST), 9);
    } else if (phase == PADWIZ_REVIEW) {
        cy = Paragraph(r, in, cy, inW, s * 1.15f, line * 1.15f, k.limeTop, MText(MT_PADWIZ_REVIEW), 2);
    } else {
        _snprintf(buf, sizeof(buf) - 1u, "%d / %d", m_wiz.Step() + 1, m_wiz.StepCount());
        Put(r, in, cy, inW, s, s, k.textDim, buf);
        cy += line;
        Put(r, in, cy, inW, s, s * 0.7f, k.textDim, MText(MT_PADWIZ_PRESS));
        cy += line * 1.3f;
        const float big = Clamp(2.4f * u, 1.1f, 3.4f);
        cy = Paragraph(r, in, cy, inW, big, 8.0f * r.EffectiveTextScale(big) + 4.0f * u, k.limeTop, Label(m_wiz.Target()), 2);
        Put(r, in, cy + 2.0f * u, inW, s, s * 0.7f, k.textDim, PadMap_TargetName(m_wiz.Target()));
        cy += line * 1.4f;
        // Cuanto falta para saltar, volver o cancelar
        const float limit = static_cast<float>(!m_wiz.TwoHeld() ? PADWIZ_SKIP_MS : m_wiz.HeldMs() < PADWIZ_BACK_MS ? PADWIZ_BACK_MS : PADWIZ_CANCEL_MS);
        r.DrawRectSolid(in, cy, inW, 6.0f * u, D3DCOLOR_ARGB(200, 10, 30, 14));
        r.DrawRectSolid(in, cy, inW * Clamp(static_cast<float>(m_wiz.HeldMs()) / limit, 0.0f, 1.0f), 6.0f * u,
                        m_wiz.TwoHeld() ? D3DCOLOR_ARGB(255, 235, 95, 55) : k.limeTop);
        cy += 14.0f * u;
        if (m_usedMs != 0u && m_wiz.UsedBy() >= 0) {
            _snprintf(buf, sizeof(buf) - 1u, MText(MT_PADWIZ_USED), Label(m_wiz.UsedBy()));
            buf[sizeof(buf) - 1u] = '\0';
            Paragraph(r, in, cy, inW, s, line, D3DCOLOR_ARGB(255, 255, 175, 110), buf, 2);
        } else if (m_wiz.Target() == PT_HOTKEY || m_wiz.Target() >= PT_DRUM_RED) {
            Paragraph(r, in, cy, inW, s, line, k.textDim, MText(MT_PADWIZ_PAIR), 2);
        }
        cy += line * 2.0f;
    }
    // Lo ultimo asignado
    if (phase != PADWIZ_REST) {
        const int fits = static_cast<int>((y + artH - 8.0f * u - cy) / line);
        const int last = phase == PADWIZ_REVIEW ? m_wiz.StepCount() : m_wiz.Step();
        for (int i = last - fits < 0 ? 0 : last - fits; i < last; ++i) {
            const PadRule& q = m_wiz.RuleAt(i);
            char a[24], b[24];
            PadCfg_Source(q.src[0], a, sizeof(a));
            PadCfg_Source(q.src[1], b, sizeof(b));
            _snprintf(buf, sizeof(buf) - 1u, "%s%s%s", a[0] ? a : "-", b[0] ? "+" : "", b);
            buf[sizeof(buf) - 1u] = '\0';
            const float vw = r.MeasureTextWidth(buf, s);
            Put(r, in, cy, inW - vw - 6.0f * u, s, s * 0.7f, k.textDim, PadMap_TargetName(m_wiz.TargetAt(i)));
            Put(r, in + inW, cy, vw + 1.0f, s, s, a[0] ? k.textLight : k.textDim, buf, TEXT_ALIGN_RIGHT);
            cy += line;
        }
    }
    cy = y + artH + 10.0f * u;
    if (phase == PADWIZ_REVIEW) {
        Put(r, x, cy, w, s * 1.1f, s * 0.7f, k.limeTop, MText(m_wiz.HasConfirm() ? MT_PADWIZ_REVIEW_KEYS : MT_PADWIZ_REVIEW_NO_A));
        cy += line;
    } else {
        Put(r, x, cy, w, s, s * 0.7f, k.textLight, MText(MT_PADWIZ_HELP_SKIP));
        cy += line;
    }
    Put(r, x, cy, w, s, s * 0.7f, k.textLight, MText(MT_PADWIZ_HELP_BACK));
    Put(r, x, cy + line, w, s, s * 0.7f, k.textLight, MText(MT_PADWIZ_HELP_CANCEL));
    Put(r, x, cy + line * 2.0f, w, s, s * 0.7f, k.textDim, MText(MT_PADWIZ_HELP_OTHER));
}

void PadWizardScreen::DrawRunCompact(const PadSkin& k) const {
    CompactFlow& flow = CompactFlow::Get();
    const PadWizPhase phase = m_wiz.Phase();
    char buf[256];
    if (phase == PADWIZ_REST) {
        flow.Text(k.textLight, MText(MT_PADWIZ_REST));
    } else if (phase == PADWIZ_REVIEW) {
        flow.Text(k.limeTop, MText(MT_PADWIZ_REVIEW));
        flow.Text(k.limeTop, MText(m_wiz.HasConfirm() ? MT_PADWIZ_REVIEW_KEYS : MT_PADWIZ_REVIEW_NO_A));
    } else {
        _snprintf(buf, sizeof(buf) - 1u, "%d / %d  %s", m_wiz.Step() + 1, m_wiz.StepCount(), MText(MT_PADWIZ_PRESS));
        buf[sizeof(buf) - 1u] = '\0';
        flow.Text(k.textDim, buf);
        flow.Row(Label(m_wiz.Target()), PadMap_TargetName(m_wiz.Target()), true);
        const float limit = static_cast<float>(!m_wiz.TwoHeld() ? PADWIZ_SKIP_MS : m_wiz.HeldMs() < PADWIZ_BACK_MS ? PADWIZ_BACK_MS : PADWIZ_CANCEL_MS);
        flow.Bar(static_cast<float>(m_wiz.HeldMs()) / limit, m_wiz.TwoHeld() ? D3DCOLOR_ARGB(255, 235, 95, 55) : k.limeTop);
        if (m_usedMs != 0u && m_wiz.UsedBy() >= 0) {
            _snprintf(buf, sizeof(buf) - 1u, MText(MT_PADWIZ_USED), Label(m_wiz.UsedBy()));
            buf[sizeof(buf) - 1u] = '\0';
            flow.Text(D3DCOLOR_ARGB(255, 255, 175, 110), buf);
        } else if (m_wiz.Target() == PT_HOTKEY || m_wiz.Target() >= PT_DRUM_RED) {
            flow.Text(k.textDim, MText(MT_PADWIZ_PAIR));
        }
    }
    // Lo ultimo asignado; en el repaso, todo.
    if (phase != PADWIZ_REST) {
        const int last = phase == PADWIZ_REVIEW ? m_wiz.StepCount() : m_wiz.Step();
        int n = 0;
        buf[0] = '\0';
        for (int i = phase == PADWIZ_REVIEW || last < 3 ? 0 : last - 3; i < last; ++i) {
            const PadRule& q = m_wiz.RuleAt(i);
            char a[24], b[24];
            PadCfg_Source(q.src[0], a, sizeof(a));
            PadCfg_Source(q.src[1], b, sizeof(b));
            char one[96];
            _snprintf(one, sizeof(one) - 1u, "%s%s=%s%s%s", n ? "  " : "", PadMap_TargetName(m_wiz.TargetAt(i)), a[0] ? a : "-", b[0] ? "+" : "", b);
            one[sizeof(one) - 1u] = '\0';
            const int len = static_cast<int>(strlen(one));
            if (n + len >= static_cast<int>(sizeof(buf))) {
                flow.Text(k.textLight, buf);
                n = 0;
            }
            memcpy(buf + n, one, static_cast<size_t>(len) + 1u);
            n += len;
        }
        flow.Text(k.textLight, buf);
    }
    if (phase != PADWIZ_REVIEW) flow.Text(k.textDim, MText(MT_PADWIZ_HELP_SKIP));
    flow.Text(k.textDim, MText(MT_PADWIZ_HELP_BACK));
    flow.Text(k.textDim, MText(MT_PADWIZ_HELP_CANCEL));
    flow.Text(k.textDim, MText(MT_PADWIZ_HELP_OTHER));
}
