// SPDX-License-Identifier: GPL-3.0-or-later
#include "pad_wizard.h"

#include <math.h>
#include <string.h>

namespace {

const u8 kPad[] = { PT_A, PT_B, PT_X, PT_Y, PT_UP, PT_DOWN, PT_LEFT, PT_RIGHT, PT_LSHOULDER, PT_RSHOULDER,
                    PT_LTRIGGER, PT_RTRIGGER, PT_LS_UP, PT_LS_DOWN, PT_LS_LEFT, PT_LS_RIGHT, PT_LTHUMB,
                    PT_RS_UP, PT_RS_DOWN, PT_RS_LEFT, PT_RS_RIGHT, PT_RTHUMB, PT_START, PT_SELECT, PT_HOTKEY };
// Trastes verde, rojo, amarillo, azul y naranja; la pua es la cruceta y la inclinacion, RS arriba.
const u8 kGuitar[] = { PT_A, PT_B, PT_Y, PT_X, PT_LSHOULDER, PT_UP, PT_DOWN, PT_LEFT, PT_RIGHT, PT_WHAMMY, PT_RS_UP,
                       PT_START, PT_SELECT, PT_HOTKEY };
const u8 kDrums[] = { PT_DRUM_RED, PT_DRUM_YELLOW, PT_DRUM_BLUE, PT_DRUM_GREEN, PT_CYMBAL_YELLOW, PT_CYMBAL_BLUE,
                      PT_CYMBAL_GREEN, PT_LSHOULDER, PT_A, PT_B, PT_X, PT_Y, PT_UP, PT_DOWN, PT_LEFT, PT_RIGHT,
                      PT_START, PT_SELECT, PT_HOTKEY };
const u8 kWheel[] = { PT_LS_LEFT, PT_LS_RIGHT, PT_RTRIGGER, PT_LTRIGGER, PT_RS_UP, PT_LSHOULDER, PT_RSHOULDER,
                      PT_A, PT_B, PT_X, PT_Y, PT_UP, PT_DOWN, PT_LEFT, PT_RIGHT, PT_START, PT_SELECT, PT_HOTKEY };

const struct { const u8* steps; int count; } kKinds[PADWIZ_KIND_COUNT] = {
    { kPad, sizeof(kPad) }, { kGuitar, sizeof(kGuitar) }, { kDrums, sizeof(kDrums) }, { kWheel, sizeof(kWheel) }
};

const int kPressTravel = 55;    // % del recorrido para contar como movimiento a proposito
const int kRestTravel = 22;     // por debajo ya se da por suelto
const unsigned kQuietMs = 700u;
const unsigned kStuckMs = 3000u;

bool WantsAxis(int t) {
    return t == PT_LTRIGGER || t == PT_RTRIGGER || t == PT_WHAMMY || (t >= PT_LS_UP && t <= PT_RS_RIGHT);
}
bool IsDpad(int t) { return t >= PT_UP && t <= PT_RIGHT; }
bool TakesPair(int t) { return t == PT_HOTKEY || t >= PT_DRUM_RED; }

int Bits(u32 v) {
    int n = 0;
    for (; v != 0u; v &= v - 1u) ++n;
    return n;
}

} // namespace

void PadWizard::Start(int kind) {
    memset(this, 0, sizeof(*this));
    m_kind = kind >= 0 && kind < PADWIZ_KIND_COUNT ? kind : PADWIZ_PAD;
    m_count = kKinds[m_kind].count;
    memcpy(m_steps, kKinds[m_kind].steps, static_cast<size_t>(m_count));
    for (int i = 0; i < m_count; ++i) m_rule[i].target = m_steps[i];
    m_phase = PADWIZ_REST;
    m_usedBy = -1;
}

float PadWizard::Pos(const AnyLinkPadLive& in, int a) const {
    const double lo = in.axisLo[a], hi = in.axisHi[a];
    if (hi <= lo) return 0.5f;
    const double p = (in.axisValue[a] - lo) / (hi - lo);
    return static_cast<float>(p < 0.0 ? 0.0 : p > 1.0 ? 1.0 : p);
}

void PadWizard::LearnAxis(int a, float pos) {
    m_axis[a].rest = pos;
    m_axis[a].zone = pos < 0.18f ? -1 : pos > 0.82f ? 1 : 0;
    m_axis[a].seen = 1u;
}

int PadWizard::Travel(const AnyLinkPadLive& in, int a, u8& src) const {
    const Axis& x = m_axis[a];
    const float d = Pos(in, a) - x.rest;
    const u8 base = static_cast<u8>(PSRC_AXIS + a * 4);
    if (x.zone < 0) { src = static_cast<u8>(base + PSRC_FULL); return static_cast<int>(d / (1.0f - x.rest) * 100.0f); }
    if (x.zone > 0) { src = static_cast<u8>(base + PSRC_FULL_INV); return static_cast<int>(-d / x.rest * 100.0f); }
    src = static_cast<u8>(base + (d >= 0.0f ? PSRC_POS : PSRC_NEG));
    const float room = d >= 0.0f ? 1.0f - x.rest : x.rest;
    return static_cast<int>(fabsf(d) / room * 100.0f);
}

void PadWizard::ClearInput() {
    m_btn[0] = m_btn[1] = 0u;
    m_btnCount = 0;
    m_hat = 0u;
    m_axisSrc = 0u;
    m_axisTravel = 0;
    m_down = m_two = m_done = false;
    m_held = 0u;
}

void PadWizard::Collect(const AnyLinkPadLive& in) {
    // Los bits 16..19 repiten la cruceta en algunos mandos.
    u32 raw = in.rawButtons & ~m_ignore;
    if (in.hat != 0u) raw &= ~0x000F0000u;
    for (int b = 0; b < 32; ++b) {
        if (!(raw & (1u << b))) continue;
        const u8 s = static_cast<u8>(b + 1);
        if (m_btnCount < 2 && s != m_btn[0]) m_btn[m_btnCount++] = s;
        else if (m_btnCount == 2 && s != m_btn[0] && s != m_btn[1]) m_btnCount = 3;     // tres o mas: no vale
    }
    if (m_hat == 0u && Bits(in.hat) == 1) {
        for (int h = 0; h < 4; ++h) if (in.hat & (1u << h)) m_hat = static_cast<u8>(PSRC_HAT + h);
    }
    for (int a = 0; a < HID_AXIS_COUNT; ++a) {
        if (!(in.axisMask & (1u << a)) || !m_axis[a].seen) continue;
        u8 src = 0u;
        const int t = Travel(in, a, src);
        if (t >= kPressTravel && t > m_axisTravel) { m_axisTravel = t; m_axisSrc = src; }
    }
}

u8 PadWizard::SourceOf(int target) const {
    for (int i = 0; i < m_count; ++i) if (m_steps[i] == target) return m_rule[i].src[0];
    return 0u;
}

// Lo mismo ya esta en otra entrada. Un eje entero choca con sus dos mitades.
bool PadWizard::Taken(const PadRule& r) {
    for (int i = 0; i < m_step; ++i) {
        const PadRule& q = m_rule[i];
        if (q.src[0] == 0u || (q.src[1] != 0u) != (r.src[1] != 0u)) continue;
        bool same = (q.src[0] == r.src[0] && q.src[1] == r.src[1]) || (q.src[0] == r.src[1] && q.src[1] == r.src[0]);
        if (!same && r.src[1] == 0u && q.src[0] >= PSRC_AXIS && r.src[0] >= PSRC_AXIS && (q.src[0] >> 2) == (r.src[0] >> 2)) {
            same = (q.src[0] & 3) >= PSRC_FULL || (r.src[0] & 3) >= PSRC_FULL;
        }
        if (same) { m_usedBy = m_steps[i]; return true; }
    }
    return false;
}

PadWizEvent PadWizard::Next() {
    ClearInput();
    m_usedBy = -1;
    while (++m_step < m_count) {
        // Un stick de verdad: con un lado basta, el contrario es el otro medio eje.
        const int t = m_steps[m_step];
        m_auto[m_step] = false;
        const bool second = t == PT_LS_DOWN || t == PT_LS_RIGHT || t == PT_RS_DOWN || t == PT_RS_RIGHT;
        const PadRule& prev = m_rule[m_step - 1];
        if (!second || m_steps[m_step - 1] != t - 1 || prev.src[0] < PSRC_AXIS || (prev.src[0] & 3) > PSRC_NEG) break;
        m_rule[m_step].src[0] = static_cast<u8>(prev.src[0] ^ 1u);
        m_rule[m_step].src[1] = 0u;
        m_auto[m_step] = true;
    }
    if (m_step >= m_count) {
        m_step = m_count - 1;
        m_phase = PADWIZ_REVIEW;
        m_done = true;      // hasta soltar todo no se confirma nada
        return PADWIZ_EV_PHASE;
    }
    return PADWIZ_EV_SET;
}

PadWizEvent PadWizard::Skip() {
    if (m_phase != PADWIZ_ASK) return PADWIZ_EV_NONE;
    m_rule[m_step].src[0] = m_rule[m_step].src[1] = 0u;
    const PadWizEvent e = Next();
    return e == PADWIZ_EV_SET ? PADWIZ_EV_SKIP : e;
}

PadWizEvent PadWizard::Back() {
    if (m_phase == PADWIZ_REVIEW) m_phase = PADWIZ_ASK;
    else if (m_phase != PADWIZ_ASK) return PADWIZ_EV_NONE;
    else if (m_step > 0) {
        do --m_step; while (m_step > 0 && m_auto[m_step]);
    }
    ClearInput();
    m_usedBy = -1;
    m_rule[m_step].src[0] = m_rule[m_step].src[1] = 0u;
    return PADWIZ_EV_BACK;
}

PadWizEvent PadWizard::Commit() {
    const int t = m_steps[m_step];
    PadRule r;
    r.target = static_cast<u8>(t);
    r.src[0] = r.src[1] = 0u;
    if (m_btnCount == 2 && TakesPair(t)) {
        r.src[0] = m_btn[0];
        r.src[1] = m_btn[1];
    } else if (WantsAxis(t) && m_axisSrc) r.src[0] = m_axisSrc;
    else if (IsDpad(t) && m_hat) r.src[0] = m_hat;
    else if (m_btnCount == 1) r.src[0] = m_btn[0];
    else if (m_btnCount == 0 && m_hat) r.src[0] = m_hat;
    else if (m_btnCount == 0) r.src[0] = m_axisSrc;
    if (r.src[0] == 0u) { ClearInput(); return PADWIZ_EV_NONE; }    // varios botones a la vez: nada claro
    if (Taken(r)) {
        const int by = m_usedBy;
        ClearInput();
        m_usedBy = by;
        return PADWIZ_EV_USED;
    }
    m_rule[m_step] = r;
    return Next();
}

PadWizEvent PadWizard::Update(const AnyLinkPadLive& in, unsigned dtMs) {
    if (m_phase >= PADWIZ_SAVE) return PADWIZ_EV_NONE;
    if (m_phase == PADWIZ_REST) {
        // Un mando mudo o que no para quieto no puede dejar la pantalla bloqueada.
        m_idle += dtMs;
        if (m_idle >= PADWIZ_REST_MS) { m_phase = PADWIZ_CANCELLED; return PADWIZ_EV_PHASE; }
    }
    if (in.reports == 0u) return PADWIZ_EV_NONE;

    if (m_phase == PADWIZ_REST) {
        // Todo suelto y quieto durante un momento: esa es la posicion de reposo.
        bool still = true;
        for (int a = 0; a < HID_AXIS_COUNT; ++a) {
            if (!(in.axisMask & (1u << a))) continue;
            const float p = Pos(in, a);
            if (!m_axis[a].seen || fabsf(p - m_last[a]) > 0.04f) { still = false; m_last[a] = p; }
            m_axis[a].seen = 1u;
        }
        m_waited += dtMs;
        const bool loose = in.rawButtons == 0u && in.hat == 0u;
        if (!still || (!loose && m_waited < kStuckMs)) { m_quiet = 0u; return PADWIZ_EV_NONE; }
        m_quiet += dtMs;
        if (m_quiet < kQuietMs) return PADWIZ_EV_NONE;
        // Un boton que sigue pulsado tras tres segundos es un interruptor: no cuenta.
        m_ignore = in.rawButtons;
        for (int a = 0; a < HID_AXIS_COUNT; ++a) {
            m_axis[a].seen = 0u;
            if (in.axisMask & (1u << a)) LearnAxis(a, Pos(in, a));
        }
        m_phase = PADWIZ_ASK;
        m_idle = 0u;
        ClearInput();
        return PADWIZ_EV_PHASE;
    }

    // Un eje que no habia salido en ningun informe: su reposo es el punto natural mas cercano.
    for (int a = 0; a < HID_AXIS_COUNT; ++a) {
        if (!(in.axisMask & (1u << a)) || m_axis[a].seen) continue;
        const float p = Pos(in, a);
        LearnAxis(a, p < 0.25f ? 0.0f : p > 0.75f ? 1.0f : 0.5f);
    }

    u32 raw = in.rawButtons & ~m_ignore;
    if (in.hat != 0u) raw &= ~0x000F0000u;
    int moving = 0;
    for (int a = 0; a < HID_AXIS_COUNT; ++a) {
        u8 src;
        if ((in.axisMask & (1u << a)) && Travel(in, a, src) >= (m_down ? kRestTravel : kPressTravel)) ++moving;
    }
    const bool down = raw != 0u || in.hat != 0u || moving != 0;
    if (!down) {
        m_idle += dtMs;
        if (m_idle >= PADWIZ_IDLE_MS) { m_phase = PADWIZ_CANCELLED; return PADWIZ_EV_PHASE; }
    } else m_idle = 0u;

    if (m_done) {               // ya se hizo algo con esta pulsacion: esperar a que suelte
        if (!down) ClearInput();
        return PADWIZ_EV_NONE;
    }
    if (down) {
        if (!m_down) { ClearInput(); m_down = true; }
        Collect(in);
        const int inputs = Bits(raw) + (in.hat ? 1 : 0);
        // La segunda entrada empieza a contar cuando llega. Un parche de bateria que manda dos
        // botones de golpe no vuelve atras: es un toque y no llega al segundo.
        if (m_two && inputs < 2 && m_held >= PADWIZ_BACK_MS) {      // suelta primero una de las dos
            const PadWizEvent e = Back();
            m_done = m_down = true;
            return e;
        }
        if ((inputs >= 2) != m_two) { m_two = inputs >= 2; m_held = 0u; }
        else m_held += dtMs;
        if (m_two && m_held >= PADWIZ_CANCEL_MS) { m_phase = PADWIZ_CANCELLED; return PADWIZ_EV_PHASE; }
        if (m_phase == PADWIZ_ASK && !m_two && m_held >= PADWIZ_SKIP_MS) {
            const PadWizEvent e = Skip();
            m_done = m_down = true;
            return e;
        }
        if (m_phase == PADWIZ_REVIEW && !m_two && m_held >= PADWIZ_SKIP_MS) {
            const u8 pressed = m_btnCount == 1 ? m_btn[0] : m_btnCount ? 0u : m_hat ? m_hat : m_axisSrc;
            PadWizEvent e = PADWIZ_EV_PHASE;
            if (pressed != 0u && (pressed == SourceOf(PT_A) || !HasConfirm())) m_phase = PADWIZ_SAVE;
            else if (pressed != 0u && pressed == SourceOf(PT_B)) m_phase = PADWIZ_CANCELLED;
            else if (pressed != 0u && pressed == SourceOf(PT_X)) e = Back();
            else e = PADWIZ_EV_NONE;
            m_done = m_down = true;
            return e;
        }
        return PADWIZ_EV_NONE;
    }
    if (!m_down) return PADWIZ_EV_NONE;

    // Se ha soltado todo.
    if (m_two && m_held >= PADWIZ_BACK_MS) return Back();
    if (m_phase == PADWIZ_ASK) return Commit();
    ClearInput();
    return PADWIZ_EV_NONE;
}

void PadWizard::Result(const PadMap* keep, bool forTitle, PadMap& out) const {
    memset(&out, 0, sizeof(out));
    out.complete = 1u;
    for (int i = 0; i < m_count && out.count < PADMAP_MAX_RULES; ++i) {
        if (m_rule[i].src[0] == 0u && !forTitle) continue;
        out.rule[out.count++] = m_rule[i];
    }
    if (keep) for (int i = 0; i < 2; ++i) {
        out.deadzone[i] = keep->deadzone[i];
        out.curve[i] = keep->curve[i];
    }
    // Un stick que reposa lejos del centro iria solo: su zona muerta tiene que cubrirlo.
    static const u8 kSide[2][2] = { { PT_LS_UP, PT_LS_LEFT }, { PT_RS_UP, PT_RS_LEFT } };
    for (int s = 0; s < 2; ++s) for (int k = 0; k < 2; ++k) {
        const u8 src = SourceOf(kSide[s][k]);
        if (src < PSRC_AXIS || (src & 3) > PSRC_NEG) continue;
        const int off = static_cast<int>(fabsf(m_axis[(src - PSRC_AXIS) >> 2].rest - 0.5f) * 200.0f + 0.5f);
        const int need = off < 6 ? 0 : off + 5 > 90 ? 90 : off + 5;
        if (need > out.deadzone[s]) out.deadzone[s] = static_cast<u8>(need);
    }
}

int PadWizard::SourceLevel(const AnyLinkPadLive& in, u8 src) const {
    if (src == 0u) return 0;
    if (src < PSRC_HAT) return (in.rawButtons >> (src - 1)) & 1u ? 100 : 0;
    if (src < PSRC_AXIS) return (in.hat >> (src & 3)) & 1u ? 100 : 0;
    const int a = (src - PSRC_AXIS) >> 2;
    if (!(in.axisMask & (1u << a)) || !m_axis[a].seen) return 0;
    u8 now = 0u;
    const int t = Travel(in, a, now);
    return now == src && t > 0 ? (t > 100 ? 100 : t) : 0;
}

void PadWizard::Preview(const AnyLinkPadLive& in, PadArtState& st) const {
    static const u16 kBits[PT_COUNT] = {
        0x1000u, 0x2000u, 0x4000u, 0x8000u, 0x0010u, 0x0020u, 0x0400u, 0x0001u, 0x0002u, 0x0004u, 0x0008u,
        0x0100u, 0x0200u, 0x0040u, 0x0080u, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0x2080u, 0x8080u, 0x4080u, 0x1080u, 0x8201u, 0x4202u, 0x1200u
    };
    memset(&st, 0, sizeof(st));
    if (m_kind == PADWIZ_GUITAR) st.rx = -32768;
    for (int i = 0; i < m_count; ++i) {
        const PadRule& r = m_rule[i];
        int v = SourceLevel(in, r.src[0]);
        if (r.src[1]) { const int w = SourceLevel(in, r.src[1]); if (w < v) v = w; }
        const int t = m_steps[i];
        if (v <= 0) continue;
        if (v >= 50) st.buttons |= kBits[t];
        const short s = static_cast<short>(v * 32767 / 100);
        switch (t) {
            case PT_LTRIGGER: st.lt = static_cast<unsigned char>(v * 255 / 100); break;
            case PT_RTRIGGER: st.rt = static_cast<unsigned char>(v * 255 / 100); break;
            case PT_LS_UP:    st.ly = s; break;
            case PT_LS_DOWN:  st.ly = static_cast<short>(-s); break;
            case PT_LS_LEFT:  st.lx = static_cast<short>(-s); break;
            case PT_LS_RIGHT: st.lx = s; break;
            case PT_RS_UP:    st.ry = s; break;
            case PT_RS_DOWN:  st.ry = static_cast<short>(-s); break;
            case PT_RS_LEFT:  st.rx = static_cast<short>(-s); break;
            case PT_RS_RIGHT: st.rx = s; break;
            case PT_WHAMMY:   st.rx = static_cast<short>(v * 65535 / 100 - 32768); break;
            default: break;
        }
    }
}
