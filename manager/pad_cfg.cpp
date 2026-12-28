// SPDX-License-Identifier: GPL-3.0-or-later
#include "pad_cfg.h"
#include "../src/ini_section.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

struct Out {
    char* p;
    int cap, len;
    bool ok;
    Out(char* o, int c) : p(o), cap(c), len(0), ok(c > 0) { if (ok) p[0] = '\0'; }
    void Raw(const char* s, int n) {
        if (!ok || len + n >= cap) { ok = false; return; }
        memcpy(p + len, s, static_cast<size_t>(n));
        len += n;
        p[len] = '\0';
    }
    void F(const char* fmt, ...) {
        char b[256];
        va_list a;
        va_start(a, fmt);
        const int n = _vsnprintf(b, sizeof(b) - 1u, fmt, a);
        va_end(a);
        b[sizeof(b) - 1u] = '\0';
        if (n < 0) ok = false; else Raw(b, n);
    }
    int Done() const { return ok ? len : -1; }
};

bool Blank(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

// Una linea [b, e). kind: 0 en blanco o comentario, 1 contenido, 2 cabecera. En una
// cabecera, title es el juego, 0 = [global] y sect false = otra seccion.
struct LineInfo { const char* b; const char* e; const char* next; int kind; bool known; u32 title; };

LineInfo NextLine(const char* p, const char* stop) {
    LineInfo l;
    l.b = p;
    l.e = p;
    while (l.e < stop && *l.e != '\n') ++l.e;
    l.next = l.e < stop ? l.e + 1 : stop;
    const char* b = p;
    const char* e = l.e;
    while (b < e && Blank(*b)) ++b;
    while (e > b && Blank(e[-1])) --e;
    l.known = false;
    l.title = 0u;
    l.kind = (b == e || *b == '#' || *b == ';') ? 0 : *b == '[' ? 2 : 1;
    if (l.kind == 2) {
        const int n = static_cast<int>(IniSection_End(b, e) - b);
        if (n == 8 && memcmp(b, "[global]", 8) == 0) l.known = true;
        else if (n == 16 && memcmp(b, "[title:", 7) == 0) {
            char hex[9];
            memcpy(hex, b + 7, 8);
            hex[8] = '\0';
            l.title = strtoul(hex, NULL, 16);
            l.known = l.title != 0u;
        }
    }
    return l;
}

} // namespace

void PadCfg_Source(u8 src, char* out, int cap) {
    static const char* const kPart[4] = { "1", "-1", "full", "fullinv" };
    out[0] = '\0';
    if (src >= PSRC_AXIS) _snprintf(out, cap - 1, "axis %d %s", (src - PSRC_AXIS) >> 2, kPart[src & 3]);
    else if (src >= PSRC_HAT) _snprintf(out, cap - 1, "hat 0 %d", 1 << (src & 3));
    else if (src != 0u) _snprintf(out, cap - 1, "button %d", src - 1);
    out[cap - 1] = '\0';
}

bool PadCfg_HasSection(const char* text, int len, u32 title) {
    const char* const stop = text + len;
    bool in = title == 0u;
    for (const char* p = text; p < stop;) {
        const LineInfo l = NextLine(p, stop);
        if (l.kind == 2) in = l.known && l.title == title;
        else if (l.kind == 1 && in) return true;
        p = l.next;
    }
    return false;
}

bool PadCfg_HasContent(const char* text, int len) {
    const char* const stop = text + len;
    for (const char* p = text; p < stop;) {
        const LineInfo l = NextLine(p, stop);
        if (l.kind == 1) return true;
        p = l.next;
    }
    return false;
}

int PadCfg_ReplaceSection(const char* text, int len, u32 title, const char* body, char* out, int cap) {
    Out o(out, cap);
    const char* const stop = text + len;
    const bool put = body && body[0];
    bool in = title == 0u;      // lo escrito antes de la primera cabecera es comun
    bool written = false;
    // Lo comun va primero, pero detras de los comentarios con los que empiece el archivo.
    for (const char* p = text; p < stop;) {
        const LineInfo l = NextLine(p, stop);
        if (title == 0u && !written && l.kind != 0) {
            if (put) o.Raw("[global]\n", 9);
            if (put) o.Raw(body, static_cast<int>(strlen(body)));
            written = true;
        }
        if (l.kind == 2) {
            in = l.known && l.title == title;
            if (in && title != 0u && !written) {
                if (put) o.F("[title:%08X]\n", static_cast<unsigned>(title));
                if (put) o.Raw(body, static_cast<int>(strlen(body)));
                written = true;
            }
        }
        // De la seccion que se cambia solo quedan los comentarios.
        if (!in || l.kind == 0) {
            o.Raw(l.b, static_cast<int>(l.e - l.b));
            o.Raw("\n", 1);
        }
        p = l.next;
    }
    if (put && !written) {
        if (o.len > 0 && title != 0u) o.Raw("\n", 1);
        if (title != 0u) o.F("[title:%08X]\n", static_cast<unsigned>(title));
        else o.Raw("[global]\n", 9);
        o.Raw(body, static_cast<int>(strlen(body)));
    }
    return o.Done();
}

int PadCfg_Body(const PadMap& m, bool clearInvert, char* out, int cap) {
    Out o(out, cap);
    char a[24], b[24];
    if (m.complete) o.F("complete = 1\n");
    for (int t = 0; t < PT_COUNT; ++t) {
        bool first = true;
        for (int i = 0; i < m.count; ++i) {
            const PadRule& r = m.rule[i];
            if (r.target != t) continue;
            PadCfg_Source(r.src[0], a, sizeof(a));
            PadCfg_Source(r.src[1], b, sizeof(b));
            if (first) o.F("%s = %s", PadMap_TargetName(t), a[0] ? a : "none");
            else o.F(", %s", a);
            if (b[0]) o.F(" + %s", b);
            first = false;
        }
        if (!first) o.Raw("\n", 1);
    }
    static const char* const kSide[2] = { "left", "right" };
    static const char* const kInv[4] = { "leftx", "lefty", "rightx", "righty" };
    for (int i = 0; i < 2; ++i) if (m.deadzone[i]) o.F("deadzone.%s = %d\n", kSide[i], m.deadzone[i]);
    for (int i = 0; i < 2; ++i) if (m.curve[i]) o.F("curve.%s = %d\n", kSide[i], m.curve[i]);
    for (int i = 0; i < 4; ++i) if (clearInvert || (m.invert & (1 << i))) o.F("invert.%s = %d\n", kInv[i], (m.invert >> i) & 1);
    return o.Done();
}

// Formato comprobado en EmulationStation de RetroBat (InputManager::writeDeviceConfig e
// InputConfig, licencia MIT): entradas por orden alfabetico; en cada stick solo arriba e
// izquierda, y lo contrario se deduce. a/b y x/y van por la posicion de Nintendo: "b" es el
// boton de abajo.
PadExport PadCfg_EsInput(const PadMap& m, const AnyLinkPadLive& live, unsigned vid, unsigned pid,
                         const char* name, char* out, int cap, int& skipped) {
    static const struct { const char* es; u8 target; } kNames[] = {
        { "a", PT_B }, { "b", PT_A }, { "down", PT_DOWN }, { "hotkey", PT_HOTKEY },
        { "joystick1left", PT_LS_LEFT }, { "joystick1up", PT_LS_UP },
        { "joystick2left", PT_RS_LEFT }, { "joystick2up", PT_RS_UP }, { "l2", PT_LTRIGGER }, { "l3", PT_LTHUMB },
        { "left", PT_LEFT }, { "pagedown", PT_RSHOULDER }, { "pageup", PT_LSHOULDER }, { "r2", PT_RTRIGGER },
        { "r3", PT_RTHUMB }, { "right", PT_RIGHT }, { "select", PT_SELECT }, { "start", PT_START }, { "up", PT_UP },
        { "x", PT_Y }, { "y", PT_X }
    };
    skipped = 0;
    if (m.count == 0u) return PADEXP_NO_MAP;
    if (live.family != HID_FAMILY_GENERIC || live.rawAxes == 0u || vid == 0u) return PADEXP_KNOWN_PAD;
    Out o(out, cap);
    o.F("<?xml version=\"1.0\"?>\n<inputList>\n\t<inputConfig type=\"joystick\" deviceName=\"");
    for (const char* p = name && name[0] ? name : "HID"; *p; ++p) {
        if (*p == '&') o.F("&amp;");
        else if (*p == '<') o.F("&lt;");
        else if (*p == '>') o.F("&gt;");
        else if (*p == '"') o.F("&quot;");
        else if (static_cast<unsigned char>(*p) >= 0x20u) o.Raw(p, 1);
    }
    // GUID de SDL para DirectInput: bus USB, sin CRC del nombre, VID y PID en little-endian.
    o.F("\" deviceGUID=\"03000000%02x%02x0000%02x%02x000000000000\">\n",
        vid & 0xFFu, (vid >> 8) & 0xFFu, pid & 0xFFu, (pid >> 8) & 0xFFu);
    for (size_t n = 0; n < sizeof(kNames) / sizeof(kNames[0]); ++n) {
        const PadRule* r = NULL;
        for (int i = 0; i < m.count && !r; ++i) if (m.rule[i].target == kNames[n].target && m.rule[i].src[0]) r = &m.rule[i];
        if (!r) continue;
        const u8 s = r->src[0];
        const char* type = "button";
        int id = s - 1, value = 1;
        bool can = r->src[1] == 0u && (s >= PSRC_HAT || s <= live.buttonCount);
        if (s >= PSRC_AXIS) {
            // Windows numera los ejes que hay, en el orden X, Y, Z, Rx, Ry, Rz, Slider.
            const int axis = (s - PSRC_AXIS) >> 2;
            type = "axis";
            id = 0;
            for (int i = 0; i < axis; ++i) if (live.axisMask & (1u << i)) ++id;
            value = (s & 3) == PSRC_NEG || (s & 3) == PSRC_FULL_INV ? -1 : 1;
            can = can && axis <= HID_AXIS_SLIDER;
        } else if (s >= PSRC_HAT) {
            type = "hat";
            id = 0;
            value = 1 << (s & 3);
        }
        if (!can) { ++skipped; continue; }
        o.F("\t\t<input name=\"%s\" type=\"%s\" id=\"%d\" value=\"%d\" />\n", kNames[n].es, type, id, value);
    }
    o.F("\t</inputConfig>\n</inputList>\n");
    return o.ok ? PADEXP_OK : PADEXP_TOO_BIG;
}
