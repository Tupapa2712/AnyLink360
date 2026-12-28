// SPDX-License-Identifier: GPL-3.0-or-later
#include "profile_cfg.h"
#include "../src/ini_section.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

bool Blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }

char Fold(char c) { return c >= 'a' && c <= 'f' ? static_cast<char>(c - 32) : c; }

// Linea sin espacios a los lados.
struct Line {
    const char* b;
    const char* e;
    const char* next;       // principio de la siguiente

    explicit Line(const char* p) {
        const char* n = strchr(p, '\n');
        next = n ? n + 1 : p + strlen(p);
        b = p;
        e = n ? n : next;
        while (b < e && Blank(*b)) ++b;
        while (e > b && Blank(e[-1])) --e;
    }
    bool Is(const char* s) const { return strlen(s) == static_cast<size_t>(e - b) && strncmp(b, s, static_cast<size_t>(e - b)) == 0; }
    bool Key(const char* key) const {
        const char* eq = static_cast<const char*>(memchr(b, '=', static_cast<size_t>(e - b)));
        if (!eq || *b == '#' || *b == ';') return false;
        while (eq > b && Blank(eq[-1])) --eq;
        return strlen(key) == static_cast<size_t>(eq - b) && strncmp(b, key, static_cast<size_t>(eq - b)) == 0;
    }
};

bool SameSection(const Line& whole, const char* section) {
    Line l = whole;
    l.e = IniSection_End(l.b, l.e);     // "[pads]  ; nota" es [pads]
    if (l.Is(section)) return true;
    // [045e:02ff] es la misma que [045E:02FF].
    if (l.e - l.b != 11 || strlen(section) != 11u || section[5] != ':') return false;
    for (int i = 0; i < 11; ++i) if (Fold(l.b[i]) != Fold(section[i])) return false;
    return true;
}

struct Out {
    char* p;
    int n, cap;
    bool ok;
    void Add(const char* s, size_t len) {
        if (!ok || n + static_cast<int>(len) >= cap) { ok = false; return; }
        memcpy(p + n, s, len);
        n += static_cast<int>(len);
    }
    void Add(const char* s) { Add(s, strlen(s)); }
    void Pair(const char* key, const char* value) { Add(key); Add("="); Add(value); Add("\n"); }
};

} // namespace

void ProfileCfg_Section(int kind, int cls, unsigned vid, unsigned pid, char* out, int cap) {
    if (kind == TPS_TYPE) _snprintf(out, static_cast<size_t>(cap - 1), "[type:%s]", TitleProfile_ClassName(cls));
    else if (kind == TPS_DEVICE) _snprintf(out, static_cast<size_t>(cap - 1), "[%04X:%04X]", vid & 0xFFFFu, pid & 0xFFFFu);
    else _snprintf(out, static_cast<size_t>(cap - 1), "[pads]");
    out[cap - 1] = '\0';
}

bool ProfileCfg_Set(char* text, int cap, const char* section, const char* key, const char* value) {
    const char* const start = strncmp(text, "\xEF\xBB\xBF", 3u) == 0 ? text + 3 : text;
    // Donde va la clave si es nueva: tras la ultima linea de la primera seccion con ese nombre.
    const char* at = section[0] ? NULL : start;
    bool here = !section[0], first = here, has = false, content = false;
    for (const char* p = start; *p;) {
        const Line l(p);
        p = l.next;
        if (l.b == l.e) continue;
        if (*l.b == '[') {
            here = section[0] && SameSection(l, section);
            first = here && !at;
            if (first) at = l.next;
            continue;
        }
        if (!here) continue;
        if (l.Key(key)) has = true;
        else content = true;
        if (first) at = l.next;
    }
    // Sin nada dentro, el encabezado sobra: solo caben TPROF_SECTIONS.
    const bool drop = !value && section[0] && !content;

    char* made = static_cast<char*>(malloc(static_cast<size_t>(cap)));
    if (!made) return false;
    Out o = { made, 0, cap, true };
    o.Add(text, static_cast<size_t>(start - text));
    here = !section[0];
    bool done = !value;
    for (const char* p = start; ; ) {
        if (!done && !has && p == at) {
            if (p > text && p[-1] != '\n' && p != start) o.Add("\n");
            o.Pair(key, value);
            done = true;
        }
        if (!*p) break;
        const Line l(p);
        const char* const from = p;
        p = l.next;
        if (l.b < l.e && *l.b == '[') {
            here = section[0] && SameSection(l, section);
            if (here && drop) {
                if (o.n > 1 && made[o.n - 1] == '\n' && made[o.n - 2] == '\n') --o.n;
                continue;
            }
        } else if (here && l.b < l.e && l.Key(key)) {
            if (!done) o.Pair(key, value);      // la primera; las repetidas sobran
            done = true;
            continue;
        }
        o.Add(from, static_cast<size_t>(p - from));
    }
    if (!done) {        // la seccion no estaba
        if (o.n > 0 && made[o.n - 1] != '\n') o.Add("\n");
        if (o.n > 0) o.Add("\n");
        o.Add(section);
        o.Add("\n");
        o.Pair(key, value);
    }
    if (o.ok) {
        memcpy(text, made, static_cast<size_t>(o.n));
        text[o.n] = '\0';
    }
    free(made);
    return o.ok;
}

void ProfileCfg_CleanName(char* s) {
    for (char* p = s; *p; ++p) if (static_cast<u8>(*p) < 32u) *p = ' ';
    char* b = s;
    while (*b == ' ') ++b;
    size_t n = strlen(b);
    while (n > 0u && b[n - 1u] == ' ') --n;
    // Los 39 bytes que lee el plugin, sin partir un caracter.
    const size_t most = sizeof(static_cast<TitleProfile*>(0)->name) - 1u;
    if (n > most) {
        n = most;
        while (n > 0u && (b[n] & 0xC0) == 0x80) --n;
    }
    memmove(s, b, n);
    s[n] = '\0';
}

u32 ProfileCfg_ParseId(const char* s) {
    while (*s == ' ') ++s;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    u32 v = 0u;
    int n = 0;
    for (; *s && *s != ' '; ++s, ++n) {
        const char c = *s;
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0 || n >= 8) return 0u;
        v = (v << 4) | static_cast<u32>(d);
    }
    while (*s == ' ') ++s;
    return n == 8 && !*s ? v : 0u;
}
