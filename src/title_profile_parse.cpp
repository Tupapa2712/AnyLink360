// SPDX-License-Identifier: GPL-3.0-or-later
// Lectura y aplicacion de un perfil por juego, sin disco ni estado. El Manager usa este mismo
// codigo para la lista, el editor y la vista previa.
#include "title_profile.h"
#include "hid_device_class_policy.h"
#include "ini_section.h"
#include "xinput_virtual.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>
#pragma optimize("s", on)
#endif

namespace {

const char* const kActions[KBM_ACTION_COUNT] = {
    "a", "b", "x", "y", "lb", "rb", "lt", "rt", "back", "start", "l3", "r3", "up", "down", "left", "right", "guide"
};
const u16 kBits[KBM_ACTION_COUNT] = {
    0x1000u, 0x2000u, 0x4000u, 0x8000u, 0x0100u, 0x0200u, 0u, 0u, 0x0020u, 0x0010u, 0x0040u, 0x0080u,
    0x0001u, 0x0002u, 0x0004u, 0x0008u, 0x0400u
};
const char* const kClasses[5] = { "gamepad", "guitar", "drums", "wheel", "pedals" };

const ProfileKey kPadKeys[TPV_COUNT] = {
    { "deadzone.left", 0, 90, 0 }, { "deadzone.right", 0, 90, 0 }, { "curve.left", 0, 2, 0 }, { "curve.right", 0, 2, 0 },
    { "invert.leftx", 0, 1, 0 }, { "invert.lefty", 0, 1, 0 }, { "invert.rightx", 0, 1, 0 }, { "invert.righty", 0, 1, 0 },
    { "trigger.left.start", 0, 90, 0 }, { "trigger.left.full", 10, 100, 100 },
    { "trigger.right.start", 0, 90, 0 }, { "trigger.right.full", 10, 100, 100 }
};

const int kKbmKeys = 12;
const ProfileKey kKbm[kKbmKeys] = {
    { "mouse_sensitivity_x", 1, 100, 50 }, { "mouse_sensitivity_y", 1, 100, 50 }, { "mouse_curve", 30, 200, 80 },
    { "deadzone", 0, 40, 8 }, { "smoothing", 0, 100, 35 }, { "invert_x", 0, 1, 0 }, { "invert_y", 0, 1, 0 },
    { "mouse_to_stick", 0, 1, 1 }, { "mousehook", 0, 1, 0 }, { "mh_sensitivity", 1, 400, 100 },
    { "mh_invert_x", 0, 1, 0 }, { "mh_invert_y", 0, 1, 0 }
};
const u8 kKbmAt[kKbmKeys] = {
    offsetof(KbmConfig, mouseSensitivity), offsetof(KbmConfig, mouseSensitivityY), 0xFFu,
    offsetof(KbmConfig, deadzone), offsetof(KbmConfig, smoothing), offsetof(KbmConfig, invertX),
    offsetof(KbmConfig, invertY), offsetof(KbmConfig, mouseToStick), offsetof(KbmConfig, mousehook),
    offsetof(KbmConfig, mhSensitivity), offsetof(KbmConfig, mhInvertX), offsetof(KbmConfig, mhInvertY)
};

bool Blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }

struct Text {
    const char* p;
    size_t n;
    bool Is(const char* w) const { return strlen(w) == n && strncmp(p, w, n) == 0; }
    bool Eat(const char* w) {
        const size_t k = strlen(w);
        if (n < k || strncmp(p, w, k) != 0) return false;
        p += k;
        n -= k;
        return true;
    }
};

int Find(const Text& t, const char* const* names, int count) {
    for (int i = 0; i < count; ++i) if (t.Is(names[i])) return i;
    return -1;
}

int Number(const Text& t) {
    if (t.n == 0u || t.n > 4u) return -1;
    int v = 0;
    for (size_t i = 0u; i < t.n; ++i) {
        if (t.p[i] < '0' || t.p[i] > '9') return -1;
        v = v * 10 + (t.p[i] - '0');
    }
    return v;
}

bool Hex4(const char* p, u16& out) {
    u32 v = 0u;
    for (int i = 0; i < 4; ++i) {
        const char c = p[i];
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10
                    : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0) return false;
        v = (v << 4) | static_cast<u32>(d);
    }
    out = static_cast<u16>(v);
    return true;
}

// -1 = no se entiende, -2 = [kbm]
int Section(TitleProfile& p, Text t) {
    ProfileSection s;
    memset(&s, 0, sizeof(s));
    if (t.Is("[kbm]")) return -2;
    if (t.n < 3u || t.p[t.n - 1u] != ']') return -1;
    if (t.Eat("[type:")) {
        --t.n;
        const int cls = Find(t, kClasses, 5);
        if (cls < 0) return -1;
        s.kind = TPS_TYPE;
        s.cls = static_cast<u8>(cls);
    } else if (!t.Is("[pads]")) {
        if (t.n != 11u || t.p[5] != ':' || !Hex4(t.p + 1, s.vid) || !Hex4(t.p + 6, s.pid)) return -1;
        s.kind = TPS_DEVICE;
    }
    for (int i = 0; i < p.count; ++i) {
        const ProfileSection& q = p.sec[i];
        if (q.kind == s.kind && q.cls == s.cls && q.vid == s.vid && q.pid == s.pid) return i;
    }
    if (p.count >= TPROF_SECTIONS) return -1;
    p.sec[p.count] = s;
    return p.count++;
}

bool PadLine(PadTweaks& t, Text key, const Text& value) {
    if (key.Eat("button.")) {
        const int from = Find(key, kActions, TPROF_SOURCES);
        const int to = Find(value, kActions, KBM_ACTION_COUNT);
        if (from < 0 || (to < 0 && !value.Is("none"))) return false;
        t.map[from] = to < 0 ? TPROF_NONE : static_cast<u8>(to + 1);
        return true;
    }
    const int v = Number(value);
    for (int i = 0; i < TPV_COUNT; ++i) {
        if (!key.Is(kPadKeys[i].name)) continue;
        if (v < kPadKeys[i].lo || v > kPadKeys[i].hi) return false;
        t.val[i] = static_cast<u8>(v);
        t.set = static_cast<u16>(t.set | (1u << i));
        return true;
    }
    return false;
}

void Put(TitleProfile& p, size_t at, int v, bool wide) {
    u8* const val = reinterpret_cast<u8*>(&p.kbm) + at;
    u8* const mask = reinterpret_cast<u8*>(&p.kbmMask) + at;
    if (wide) {
        const u16 w = static_cast<u16>(v);
        memcpy(val, &w, 2u);
        mask[0] = mask[1] = 0xFFu;
    } else {
        *val = static_cast<u8>(v);
        *mask = 0xFFu;
    }
    p.hasKbm = 1u;
}

bool KbmLine(TitleProfile& p, Text key, const Text& value) {
    const int v = Number(value);
    if (v < 0) return false;
    for (int i = 0; i < kKbmKeys; ++i) {
        if (!key.Is(kKbm[i].name)) continue;
        if (v < kKbm[i].lo || v > kKbm[i].hi) return false;
        if (kKbmAt[i] == 0xFFu) {
            p.mouseCurve = static_cast<u8>(v);
            p.hasKbm = 1u;
        } else {
            Put(p, kKbmAt[i], v, kKbm[i].hi > 255u);
        }
        return true;
    }
    size_t at;
    int limit = 255, count = KBM_ACTION_COUNT;
    if (key.Eat("key_")) at = offsetof(KbmConfig, keyMap);
    else if (key.Eat("key2_")) at = offsetof(KbmConfig, keyAltMap);
    else if (key.Eat("mouse_")) { at = offsetof(KbmConfig, mouseMap); limit = 5; count = KBM_MOUSE_ACTION_COUNT; }
    else return false;
    const int a = Find(key, kActions, count);
    if (a < 0 || v > limit) return false;
    Put(p, at + static_cast<size_t>(a) * (limit == 5 ? 1u : 2u), v, limit != 5);
    return true;
}

u8 Trigger(u8 v, const PadTweaks& t, int at) {
    if (!(t.set & (3u << at))) return v;
    const int start = (t.set & (1u << at)) ? t.val[at] * 255 / 100 : 0;
    int full = (t.set & (2u << at)) ? t.val[at + 1] * 255 / 100 : 255;
    if (full <= start) full = start + 1;
    if (v <= start) return 0u;
    return v >= full ? static_cast<u8>(255u) : static_cast<u8>((v - start) * 255 / (full - start));
}

} // namespace

const char* TitleProfile_ActionName(int a) { return a >= 0 && a < KBM_ACTION_COUNT ? kActions[a] : ""; }
const char* TitleProfile_ClassName(int c) { return c >= 0 && c < 5 ? kClasses[c] : ""; }
const ProfileKey* TitleProfile_PadKey(int v) { return v >= 0 && v < TPV_COUNT ? &kPadKeys[v] : NULL; }
int TitleProfile_KbmValue(const TitleProfile& p, int i) {
    if (i < 0 || i >= kKbmKeys) return -1;
    if (kKbmAt[i] == 0xFFu) return p.mouseCurve ? p.mouseCurve : -1;
    if (!reinterpret_cast<const u8*>(&p.kbmMask)[kKbmAt[i]]) return -1;
    const u8* const v = reinterpret_cast<const u8*>(&p.kbm) + kKbmAt[i];
    if (kKbm[i].hi <= 255u) return *v;
    u16 wide;
    memcpy(&wide, v, 2u);
    return wide;
}
const ProfileKey* TitleProfile_KbmKey(int i) { return i >= 0 && i < kKbmKeys ? &kKbm[i] : NULL; }

bool TitleProfile_Parse(const char* text, u32 len, TitleProfile& out) {
    memset(&out, 0, sizeof(out));
    if (!text || len > static_cast<u32>(TPROF_TEXT_MAX) || memchr(text, 0, len)) return false;
    const char* p = text;
    const char* const stop = text + len;
    if (len >= 3u && memcmp(p, "\xEF\xBB\xBF", 3u) == 0) p += 3;
    int sec = -3;       // antes de la primera seccion
    while (p < stop) {
        const char* e = static_cast<const char*>(memchr(p, '\n', static_cast<size_t>(stop - p)));
        if (!e) e = stop;
        const char* b = p;
        const char* end = e;
        p = e + 1;
        while (b < end && Blank(*b)) ++b;
        while (end > b && Blank(end[-1])) --end;
        if (b == end || *b == '#' || *b == ';') continue;
        Text key = { b, static_cast<size_t>(end - b) };
        bool ok;
        if (*b == '[') {
            key.n = static_cast<size_t>(IniSection_End(b, end) - b);
            sec = Section(out, key);
            ok = sec != -1;
        } else {
            const char* eq = static_cast<const char*>(memchr(b, '=', key.n));
            if (!eq) { ++out.errors; continue; }
            const char* ke = eq;
            while (ke > b && Blank(ke[-1])) --ke;
            key.n = static_cast<size_t>(ke - b);
            for (++eq; eq < end && Blank(*eq); ++eq) {}
            const Text value = { eq, static_cast<size_t>(end - eq) };
            if (sec >= 0) {
                ok = PadLine(out.sec[sec].t, key, value);
            } else if (sec == -2) {
                ok = KbmLine(out, key, value);
            } else if (sec == -3 && key.Is("name")) {
                size_t n = value.n < sizeof(out.name) - 1u ? value.n : sizeof(out.name) - 1u;
                // Sin partir un caracter UTF-8.
                if (n < value.n) while (n > 0u && (value.p[n] & 0xC0) == 0x80) --n;
                memcpy(out.name, value.p, n);
                out.name[n] = '\0';
                for (size_t i = 0u; i < n; ++i) if (static_cast<u8>(out.name[i]) < 32u) out.name[i] = ' ';
                ok = true;
            } else {
                ok = sec == -3 && key.Is("version") && Number(value) > 0;
            }
        }
        if (ok) ++out.lines;
        else ++out.errors;
    }
    if (out.lines != 0u) return true;
    memset(&out, 0, sizeof(out));
    return false;
}

void TitleProfile_Resolve(const TitleProfile& p, u16 vid, u16 pid, u8 cls, PadTweaks& out) {
    memset(&out, 0, sizeof(out));
    for (int kind = TPS_ALL; kind <= TPS_DEVICE; ++kind) {
        for (int i = 0; i < p.count; ++i) {
            const ProfileSection& s = p.sec[i];
            if (s.kind != kind || (kind == TPS_TYPE && s.cls != cls) ||
                (kind == TPS_DEVICE && (vid == 0u || s.vid != vid || s.pid != pid))) continue;
            for (int b = 0; b < TPROF_SOURCES; ++b) if (s.t.map[b]) out.map[b] = s.t.map[b];
            // Los sticks de una guitarra o un volante son otra cosa: solo si se nombran.
            if (kind == TPS_ALL && cls != HID_CLASS_GAMEPAD) continue;
            for (int v = 0; v < TPV_COUNT; ++v) if (s.t.set & (1u << v)) out.val[v] = s.t.val[v];
            out.set = static_cast<u16>(out.set | s.t.set);
        }
    }
}

void TitleProfile_ShapeMap(const PadTweaks& t, PadMap& m) {
    for (int i = 0; i < 2; ++i) {
        if (t.set & (1u << (TPV_DEAD_L + i))) m.deadzone[i] = t.val[TPV_DEAD_L + i];
        if (t.set & (1u << (TPV_CURVE_L + i))) m.curve[i] = t.val[TPV_CURVE_L + i];
    }
    for (int i = 0; i < 4; ++i) {
        if (!(t.set & (1u << (TPV_INV_LX + i)))) continue;
        m.invert = static_cast<u8>(t.val[TPV_INV_LX + i] ? m.invert | (1u << i) : m.invert & ~(1u << i));
    }
}

void TitleProfile_Output(const PadTweaks& t, u8 cls, HidPadState& st) {
    u8 trig[2];
    trig[0] = Trigger(st.leftTrigger, t, TPV_LT_START);
    trig[1] = Trigger(st.rightTrigger, t, TPV_RT_START);
    const u16 in = st.buttons;
    u8 out[2] = { trig[0], trig[1] };
    u16 off = 0u, on = 0u;
    for (int b = 0; b < TPROF_SOURCES; ++b) {
        if (t.map[b] == 0u) continue;
        off = static_cast<u16>(off | kBits[b]);
        if (b == KBM_LT || b == KBM_RT) out[b - KBM_LT] = 0u;
    }
    for (int b = 0; b < TPROF_SOURCES; ++b) {
        const int to = t.map[b];
        if (to == 0 || to == TPROF_NONE) continue;
        const u8 level = b == KBM_LT || b == KBM_RT ? trig[b - KBM_LT] : (in & kBits[b]) ? 255u : 0u;
        if (to - 1 == KBM_LT || to - 1 == KBM_RT) {
            u8& d = out[to - 1 - KBM_LT];
            if (level > d) d = level;
        } else if (level >= 128u) {
            on = static_cast<u16>(on | kBits[to - 1]);
        }
    }
    st.buttons = static_cast<u16>((in & ~off) | on);
    st.leftTrigger = out[0];
    st.rightTrigger = out[1];
    // El mando virtual quita siempre un margen fijo: con una zona muerta escrita en el perfil
    // se compensa, para que valga la que se escribio.
    short* const axis[4] = { &st.leftX, &st.leftY, &st.rightX, &st.rightY };
    for (int a = 0; a < 4; ++a) {
        if (!(t.set & (1u << (TPV_DEAD_L + a / 2))) || (a == 0 && cls == HID_CLASS_WHEEL)) continue;
        const int v = *axis[a];
        if (v == 0) continue;
        const int m = (v < 0 ? -v : v) * (32767 - XV_STICK_DEADZONE) / 32768 + XV_STICK_DEADZONE + 1;
        *axis[a] = static_cast<short>(v < 0 ? -m : m);
    }
}
