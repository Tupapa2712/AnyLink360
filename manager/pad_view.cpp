// SPDX-License-Identifier: GPL-3.0-or-later
#include "pad_view.h"

#include <math.h>

namespace {

D3DCOLOR Tint(unsigned long rgb, float alpha) {
    if (alpha < 0.0f) alpha = 0.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    return (static_cast<D3DCOLOR>(alpha * 255.0f + 0.5f) << 24) | (rgb & 0xFFFFFFu);
}

float Clamp1(float v) { return v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v; }

} // namespace

PadView::PadView()
    : m_base(NULL), m_atlas(NULL), m_id(PAD_ART_COUNT), m_failed(0u), m_x(0.0f), m_y(0.0f), m_k(1.0f) {}

void PadView::Release(XboxClassicRenderer& r) {
    r.ReleaseTexture(m_base);
    r.ReleaseTexture(m_atlas);
    m_id = PAD_ART_COUNT;
}

bool PadView::Load(XboxClassicRenderer& r, PadArtId id) {
    if (m_id == id) return true;
    if (m_failed & (1u << id)) return false;
    Release(r);
    const PadArtSheet& s = PadArt_Sheet(id);
    for (int i = 0; i < 2; ++i) {
        int w = 0, h = 0;
        unsigned char* px = PadArt_Decode(s, i, w, h);
        if (px) (i == 0 ? m_base : m_atlas) = r.CreateTextureFromRGBA(w, h, px);
        PadArt_Free(px);
    }
    if (!m_base || !m_atlas) {
        ManagerLog("[MANDOS] No se pudo cargar el dibujo %s.", s.name);
        Release(r);
        m_failed |= 1u << id;
        return false;
    }
    m_id = id;
    return true;
}

// fromTop: 0 = pieza entera; 0.7 = solo el 30 % de abajo.
void PadView::DrawPart(XboxClassicRenderer& r, const PadArtSheet& s, const PadArtPart& p, float ox, float oy,
                       float angle, float fromTop, D3DCOLOR tint) const {
    const float top = p.h * fromTop;
    const float x0 = p.x + ox, x1 = x0 + p.w, y0 = p.y + oy + top, y1 = p.y + oy + p.h;
    float xy[8] = { x0, y0, x1, y0, x0, y1, x1, y1 };
    const float c = cosf(angle), sn = sinf(angle);
    for (int i = 0; i < 4; ++i) {
        float dx = xy[i * 2], dy = xy[i * 2 + 1];
        if (angle != 0.0f) {
            const float rx = dx - p.cx, ry = dy - p.cy;
            dx = p.cx + rx * c - ry * sn;
            dy = p.cy + rx * sn + ry * c;
        }
        xy[i * 2] = m_x + dx * m_k;
        xy[i * 2 + 1] = m_y + dy * m_k;
    }
    const float aw = static_cast<float>(s.atlasW), ah = static_cast<float>(s.atlasH);
    r.DrawTextureQuad(m_atlas, xy, p.u / aw, (p.v + top) / ah, (p.u + p.w) / aw, (p.v + p.h) / ah, tint);
}

void PadView::Draw(XboxClassicRenderer& r, PadArtId id, float x, float y, float w, float h,
                   const PadArtState& st, const PadMark* mark, float timeSec) {
    if (w <= 0.0f || h <= 0.0f) return;
    m_k = w / PAD_ART_W < h / PAD_ART_H ? w / PAD_ART_W : h / PAD_ART_H;
    m_x = floorf(x + (w - PAD_ART_W * m_k) * 0.5f + 0.5f);
    m_y = floorf(y + (h - PAD_ART_H * m_k) * 0.5f + 0.5f);

    // Sin el dibujo del mando, el generico; sin ninguno, solo los controles.
    bool art = Load(r, id);
    if (!art && id != PAD_ART_GENERIC) {
        id = PAD_ART_GENERIC;
        art = Load(r, id);
    }
    const PadArtSheet& s = PadArt_Sheet(id);
    float level[PAC_COUNT];
    PadArt_Levels(id, st, level);
    const float pulse = 0.5f + 0.5f * sinf(timeSec * 6.0f);

    r.SetBlendAlpha();
    if (art) r.DrawTexture2D(m_base, m_x, m_y, PAD_ART_W * m_k, PAD_ART_H * m_k, D3DCOLOR_ARGB(255, 255, 255, 255));

    for (int i = 0; i < s.count; ++i) {
        const PadArtPart& p = s.parts[i];
        if (p.kind != PAD_ART_PART_LIGHT) continue;
        const bool asked = mark && mark->ctl == p.ctl;
        float v = level[p.ctl];
        if (v < 0.04f) v = 0.0f;
        if (!art) {
            const float cx = m_x + (p.x + p.w * 0.5f) * m_k, cy = m_y + (p.y + p.h * 0.5f) * m_k;
            r.DrawEllipseSolid(cx, cy, p.w * 0.5f * m_k, p.h * 0.5f * m_k,
                               Tint(asked ? 0xFFF08Cu : p.color, 0.18f + 0.80f * (asked ? pulse : v)),
                               Tint(p.color, 0.35f), 20);
            continue;
        }
        if (v > 0.0f) {
            // Un gatillo se llena de abajo arriba; el resto se enciende entero.
            const bool fills = p.ctl == PAC_LT || p.ctl == PAC_RT || p.ctl == PAC_CLUTCH;
            const float cx = m_x + (p.x + p.w * 0.5f) * m_k, cy = m_y + (p.y + p.h * 0.5f) * m_k;
            const float rad = (p.w > p.h ? p.w : p.h) * 0.95f * m_k;
            r.SetBlendAdditive();
            r.DrawCircleGlow(cx, cy, rad, Tint(p.color, 0.45f * v));
            r.SetBlendAlpha();
            DrawPart(r, s, p, 0.0f, 0.0f, 0.0f, fills ? 1.0f - v : 0.0f, Tint(p.color, fills ? 0.92f : 0.35f + 0.60f * v));
        }
        if (asked) {
            const float cx = m_x + (p.x + p.w * 0.5f) * m_k, cy = m_y + (p.y + p.h * 0.5f) * m_k;
            const float rad = ((p.w > p.h ? p.w : p.h) * 0.8f + 14.0f + 8.0f * pulse) * m_k;
            r.SetBlendAdditive();
            r.DrawCircleGlow(cx, cy, rad, Tint(0xFFF08Cu, 0.55f + 0.35f * pulse));
            r.SetBlendAlpha();
            DrawPart(r, s, p, 0.0f, 0.0f, 0.0f, 0.0f, Tint(0xFFF08Cu, 0.45f + 0.50f * pulse));
        }
    }

    for (int i = 0; i < s.count; ++i) {
        const PadArtPart& p = s.parts[i];
        if (p.kind == PAD_ART_PART_LIGHT) continue;
        const bool asked = mark && mark->ctl == p.ctl;
        float ox = 0.0f, oy = 0.0f, angle = 0.0f;
        if (p.kind == PAD_ART_PART_STICK) {
            float sx = (p.ctl == PAC_RS ? st.rx : st.lx) / 32767.0f;
            float sy = (p.ctl == PAC_RS ? st.ry : st.ly) / 32767.0f;
            if (id == PAD_ART_FIGHTSTICK) {
                sx = level[PAC_RIGHT] - level[PAC_LEFT];
                sy = level[PAC_UP] - level[PAC_DOWN];
            }
            const float mag = sqrtf(sx * sx + sy * sy);
            if (mag > 1.0f) { sx /= mag; sy /= mag; }
            if (asked) {        // se mueve solo hacia donde hay que llevarlo
                sx = mark->dx * pulse;
                sy = -mark->dy * pulse;
            }
            ox = sx * p.travel;
            oy = -sy * p.travel;
        } else {
            angle = p.ctl == PAC_WHEEL ? Clamp1(st.lx / 32767.0f) * 2.1f : -level[PAC_WHAMMY] * 0.45f;
            if (asked && p.ctl == PAC_WHEEL) angle = mark->dx * pulse * 1.2f;
            if (asked && p.ctl == PAC_WHAMMY) angle = -pulse * 0.45f;
        }
        const float cx = m_x + (p.x + p.w * 0.5f + ox) * m_k, cy = m_y + (p.y + p.h * 0.5f + oy) * m_k;
        if (!art) {
            r.DrawEllipseSolid(cx, cy, p.w * 0.5f * m_k, p.h * 0.5f * m_k,
                               Tint(asked ? 0xFFF08Cu : 0x5A6E60u, 0.9f), Tint(0xBFE8C8u, 0.6f), 24);
            continue;
        }
        DrawPart(r, s, p, ox, oy, angle, 0.0f, D3DCOLOR_ARGB(255, 255, 255, 255));
        const bool click = p.kind == PAD_ART_PART_STICK && level[p.ctl] > 0.0f;
        const float push = p.kind == PAD_ART_PART_STICK ? sqrtf(ox * ox + oy * oy) / (p.travel > 0.0f ? p.travel : 1.0f) : 0.0f;
        const float glow = click ? 0.85f : push > 0.12f ? 0.40f * push : 0.0f;
        if ((glow > 0.0f || asked) && p.ctl != PAC_WHEEL) {
            r.SetBlendAdditive();
            const float rad = p.w * 0.72f * m_k;
            r.DrawCircleGlow(cx, cy, rad, asked ? Tint(0xFFF08Cu, 0.45f + 0.45f * pulse) : Tint(0x9BFF6Au, glow));
            if (click) r.DrawCircleGlow(cx, cy, rad * 0.8f, Tint(0xD8FFB0u, 0.6f));
            r.SetBlendAlpha();
        }
    }
}
