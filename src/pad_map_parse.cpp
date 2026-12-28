// SPDX-License-Identifier: GPL-3.0-or-later
// Lectura de los archivos de mapeo (docs\MAPEO_MANDOS.md) y forma de los sticks. Aparte de
// pad_map.cpp porque el Manager usa este mismo codigo para mostrar, editar y exportar un mapeo.
#include "pad_map.h"
#include "ini_section.h"

#include <stdlib.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>
#pragma optimize("s", on)
#endif

namespace {

const char* const kTargetNames[PT_COUNT] = {
    "a", "b", "x", "y", "start", "select", "hotkey", "up", "down", "left", "right",
    "leftshoulder", "rightshoulder", "leftthumb", "rightthumb", "lefttrigger", "righttrigger",
    "leftanalogup", "leftanalogdown", "leftanalogleft", "leftanalogright",
    "rightanalogup", "rightanalogdown", "rightanalogleft", "rightanalogright",
    "whammy", "drumred", "drumyellow", "drumblue", "drumgreen", "cymbalyellow", "cymbalblue", "cymbalgreen"
};

// ---- Texto ----

bool IsBlank(char c) { return c == ' ' || c == '\t' || c == '\r'; }

const char* Skip(const char* p, const char* end) {
    while (p < end && IsBlank(*p)) ++p;
    return p;
}

bool Word(const char*& p, const char* end, const char* w) {
    const size_t n = strlen(w);
    if (static_cast<size_t>(end - p) < n || strncmp(p, w, n) != 0) return false;
    p = Skip(p + n, end);
    return true;
}

bool Number(const char*& p, const char* end, int& out) {
    const bool neg = p < end && *p == '-';
    if (neg) ++p;
    if (p >= end || *p < '0' || *p > '9') return false;
    int v = 0;
    while (p < end && *p >= '0' && *p <= '9' && v < 100000) v = v * 10 + (*p++ - '0');
    out = neg ? -v : v;
    p = Skip(p, end);
    return true;
}

// button N | hat N 1/2/4/8 | axis N 1/-1/full/fullinv
bool Source(const char*& p, const char* end, u8& out) {
    int a = 0, b = 0;
    if (Word(p, end, "button")) {
        if (!Number(p, end, a) || a < 0 || a > 31) return false;
        out = static_cast<u8>(1 + a);
        return true;
    }
    if (Word(p, end, "hat")) {
        if (!Number(p, end, a) || a != 0 || !Number(p, end, b)) return false;
        if (b != 1 && b != 2 && b != 4 && b != 8) return false;
        out = static_cast<u8>(PSRC_HAT + (b == 1 ? 0 : b == 2 ? 1 : b == 4 ? 2 : 3));
        return true;
    }
    if (Word(p, end, "axis")) {
        if (!Number(p, end, a) || a < 0 || a >= HID_AXIS_COUNT) return false;
        u8 part = PSRC_FULL;
        if (Word(p, end, "fullinv")) part = PSRC_FULL_INV;
        else if (!Word(p, end, "full")) {
            if (!Number(p, end, b) || b < -1 || b > 1) return false;
            part = static_cast<u8>(b > 0 ? PSRC_POS : b < 0 ? PSRC_NEG : PSRC_FULL);
        }
        out = static_cast<u8>(PSRC_AXIS + a * 4 + part);
        return true;
    }
    return false;
}

void Drop(PadMap& m, int target) {
    int n = 0;
    for (int i = 0; i < m.count; ++i) if (m.rule[i].target != target) m.rule[n++] = m.rule[i];
    m.count = static_cast<u8>(n);
}

bool Add(PadMap& m, int target, u8 a, u8 b) {
    if (m.count >= PADMAP_MAX_RULES) return false;
    PadRule& r = m.rule[m.count++];
    r.target = static_cast<u8>(target);
    r.src[0] = a;
    r.src[1] = b;
    return true;
}

bool SetOption(PadMap& m, const char* key, size_t n, const char* p, const char* end, bool& known) {
    static const char* const kKeys[9] = { "complete", "deadzone.left", "deadzone.right", "curve.left",
        "curve.right", "invert.leftx", "invert.lefty", "invert.rightx", "invert.righty" };
    static const u8 kMax[9] = { 1u, 90u, 90u, 2u, 2u, 1u, 1u, 1u, 1u };
    known = false;
    for (int i = 0; i < 9; ++i) {
        if (strlen(kKeys[i]) != n || strncmp(key, kKeys[i], n) != 0) continue;
        known = true;
        int v = 0;
        if (!Number(p, end, v) || p != end || v < 0 || v > kMax[i]) return false;
        if (i == 0) m.complete = static_cast<u8>(v);
        else if (i <= 2) m.deadzone[i - 1] = static_cast<u8>(v);
        else if (i <= 4) m.curve[i - 3] = static_cast<u8>(v);
        else m.invert = static_cast<u8>(v ? (m.invert | (1u << (i - 5))) : (m.invert & ~(1u << (i - 5))));
        return true;
    }
    return true;
}

// Una linea "clave = valor". Las claves desconocidas se dejan pasar: son de versiones
// posteriores.
bool Line(PadMap& m, const char* p, const char* end, unsigned __int64& seen, u32& mine) {
    const char* eq = p;
    while (eq < end && *eq != '=') ++eq;
    if (eq == end) return false;
    const char* ke = eq;
    while (ke > p && IsBlank(ke[-1])) --ke;
    const size_t n = static_cast<size_t>(ke - p);
    const char* v = Skip(eq + 1, end);
    int target = -1;
    for (int i = 0; i < PT_COUNT; ++i) {
        if (strlen(kTargetNames[i]) == n && strncmp(p, kTargetNames[i], n) == 0) target = i;
    }
    if (target < 0) {
        bool known;
        const bool ok = SetOption(m, p, n, v, end, known);
        if (known && ok) mine = 1u;
        return ok;
    }
    PadRule rules[8];
    int count = 0;
    if (Word(v, end, "none")) {
        if (v != end) return false;
        rules[count].src[0] = rules[count].src[1] = 0u;
        ++count;
    } else {
        for (;;) {
            if (count >= 8) return false;
            PadRule& r = rules[count++];
            r.src[1] = 0u;
            if (!Source(v, end, r.src[0])) return false;
            if (Word(v, end, "+") && !Source(v, end, r.src[1])) return false;
            if (v == end) break;
            if (!Word(v, end, ",")) return false;
        }
    }
    // La primera mencion en una seccion sustituye a lo heredado.
    const unsigned __int64 bit = static_cast<unsigned __int64>(1u) << target;
    if (!(seen & bit)) Drop(m, target);
    seen |= bit;
    mine = 1u;
    for (int i = 0; i < count; ++i) if (!Add(m, target, rules[i].src[0], rules[i].src[1])) return false;
    return true;
}

u32 Sqrt(u32 v) {
    u32 r = 0u;
    for (u32 bit = 1u << 30; bit != 0u; bit >>= 2) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
    }
    return r;
}

void Shape(short& x, short& y, int deadPct, int curve) {
    if (deadPct == 0 && curve == 0) return;
    const int ax = x == -32768 ? 32767 : (x < 0 ? -x : x);
    const int ay = y == -32768 ? 32767 : (y < 0 ? -y : y);
    const int mag = static_cast<int>(Sqrt(static_cast<u32>(ax * ax) + static_cast<u32>(ay * ay)));
    const int dead = deadPct * 32767 / 100;
    if (mag <= dead || mag == 0) { x = y = 0; return; }
    int m = (mag - dead) * 32767 / (32767 - dead);
    if (m > 32767) m = 32767;
    if (curve == 1) m = m * m / 32767;
    if (curve == 2) m = 32767 - (32767 - m) * (32767 - m) / 32767;
    __int64 ox = static_cast<__int64>(x) * m / mag;
    __int64 oy = static_cast<__int64>(y) * m / mag;
    x = static_cast<short>(ox);
    y = static_cast<short>(oy);
}

} // namespace

void PadMap_Shape(const PadMap& m, HidPadState& st) {
    short* const axis[4] = { &st.leftX, &st.leftY, &st.rightX, &st.rightY };
    for (int a = 0; a < 4; ++a) {
        if (m.invert & (1u << a)) *axis[a] = *axis[a] == -32768 ? 32767 : static_cast<short>(-*axis[a]);
    }
    Shape(st.leftX, st.leftY, m.deadzone[0], m.curve[0]);
    Shape(st.rightX, st.rightY, m.deadzone[1], m.curve[1]);
}

const char* PadMap_TargetName(int target) {
    return target >= 0 && target < PT_COUNT ? kTargetNames[target] : "";
}

int PadMap_Parse(const char* text, u32 len, u32 titleId, bool titleOnly, PadMap& out) {
    memset(&out, 0, sizeof(out));
    if (!text) return 1;
    int errors = 0;
    for (int pass = titleOnly ? 1 : 0; pass < 2; ++pass) {
        const char* p = text;
        const char* const stop = text + len;
        bool on = pass == 0;
        unsigned __int64 seen = 0u;
        u32 mine = 0u;
        while (p < stop) {
            const char* e = p;
            while (e < stop && *e != '\n') ++e;
            const char* b = Skip(p, e);
            const char* end = e;
            while (end > b && IsBlank(end[-1])) --end;
            p = e + 1;
            if (b == end || *b == '#' || *b == ';') continue;
            if (*b == '[') {
                on = false;
                end = IniSection_End(b, end);
                if (Word(b, end, "[global]")) {
                    on = pass == 0;
                } else if (Word(b, end, "[title:")) {
                    char hex[9];
                    if (end - b != 9 || b[8] != ']') { errors += pass; continue; }
                    memcpy(hex, b, 8u);
                    hex[8] = '\0';
                    on = pass == 1 && titleId != 0u && strtoul(hex, NULL, 16) == titleId;
                }
                continue;
            }
            if (on && !Line(out, b, end, seen, mine)) ++errors;
        }
        if (pass == 1 && mine != 0u) out.title = 1u;
    }
    return errors;
}

bool PadMap_IsEmpty(const PadMap& m) {
    return m.count == 0u && m.complete == 0u && m.invert == 0u &&
           m.deadzone[0] == 0u && m.deadzone[1] == 0u && m.curve[0] == 0u && m.curve[1] == 0u;
}
