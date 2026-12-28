// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Versiones mayor.menor.parche[-prerelease] y decision de actualizar. Cabecera pura (CRT):
// la usan el Manager y las pruebas; el instalador de PC lleva la misma logica en C#.

#include <stddef.h>
#include <string.h>

struct SemVer {
    unsigned long part[3];
    char          pre[32];   // sin el guion; vacio = version final
};

inline bool SemVer_IsDigit(char c) { return c >= '0' && c <= '9'; }

// "6.0.0", "v6.0.0-beta.2", "6.0.0+build". Tambien "6.0" (parche 0), que usaron tags viejos.
inline bool SemVer_Parse(const char* s, SemVer& out) {
    memset(&out, 0, sizeof(out));
    if (!s) return false;
    while (*s == ' ' || *s == '\t') ++s;
    if (*s == 'v' || *s == 'V') ++s;
    int n = 0;
    for (;;) {
        if (!SemVer_IsDigit(*s)) return false;
        unsigned long v = 0ul;
        while (SemVer_IsDigit(*s)) {
            v = v * 10ul + static_cast<unsigned long>(*s - '0');
            if (v > 65535ul) return false;
            ++s;
        }
        out.part[n++] = v;
        if (*s != '.' || n == 3) break;
        ++s;
    }
    if (n < 2) return false;
    if (*s == '-') {
        ++s;
        size_t k = 0u;
        while (*s && *s != '+' && *s != ' ' && *s != '\t' && *s != '\r' && *s != '\n') {
            const char c = *s;
            const bool ok = SemVer_IsDigit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                            c == '.' || c == '-';
            if (!ok || k + 1u >= sizeof(out.pre)) return false;
            out.pre[k++] = c;
            ++s;
        }
        if (k == 0u) return false;
    }
    if (*s == '+') {
        while (*s && *s != ' ' && *s != '\t' && *s != '\r' && *s != '\n') ++s;
    }
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') ++s;
    return *s == '\0';
}

// Un identificador del prerelease; end apunta al punto o al final.
inline int SemVer_CompareId(const char* a, size_t an, const char* b, size_t bn) {
    bool ad = an != 0u, bd = bn != 0u;
    for (size_t i = 0u; i < an; ++i) if (!SemVer_IsDigit(a[i])) ad = false;
    for (size_t i = 0u; i < bn; ++i) if (!SemVer_IsDigit(b[i])) bd = false;
    if (ad != bd) return ad ? -1 : 1;           // los numericos van antes
    if (ad) {
        while (an > 1u && *a == '0') { ++a; --an; }
        while (bn > 1u && *b == '0') { ++b; --bn; }
        if (an != bn) return an < bn ? -1 : 1;
    }
    const size_t m = an < bn ? an : bn;
    const int c = strncmp(a, b, m);
    if (c != 0) return c < 0 ? -1 : 1;
    return an == bn ? 0 : (an < bn ? -1 : 1);
}

inline int SemVer_Compare(const SemVer& a, const SemVer& b) {
    for (int i = 0; i < 3; ++i) {
        if (a.part[i] != b.part[i]) return a.part[i] < b.part[i] ? -1 : 1;
    }
    if (!a.pre[0] || !b.pre[0]) {
        if (!a.pre[0] && !b.pre[0]) return 0;
        return a.pre[0] ? -1 : 1;               // 6.0.0-beta.2 < 6.0.0
    }
    const char* p = a.pre;
    const char* q = b.pre;
    for (;;) {
        const size_t pn = strcspn(p, ".");
        const size_t qn = strcspn(q, ".");
        const int c = SemVer_CompareId(p, pn, q, qn);
        if (c != 0) return c;
        p += pn;
        q += qn;
        if (!*p || !*q) return *p ? 1 : (*q ? -1 : 0);
        ++p;
        ++q;
    }
}

// Los build_id empiezan por AAAAMMDD-HHMM: 1 si a es posterior a b, -1 si anterior, 0 si no se sabe.
inline int BuildId_Compare(const char* a, const char* b) {
    if (!a || !b || strlen(a) < 13u || strlen(b) < 13u) return 0;
    for (int i = 0; i < 13; ++i) {
        const bool ok = i == 8 ? (a[i] == '-' && b[i] == '-') : (SemVer_IsDigit(a[i]) && SemVer_IsDigit(b[i]));
        if (!ok) return 0;
    }
    const int c = strncmp(a, b, 13u);
    return c < 0 ? -1 : (c > 0 ? 1 : 0);
}

enum UpdateChannel { UPD_CHANNEL_STABLE = 0, UPD_CHANNEL_TEST = 1 };

enum UpdateVerdict {
    UPD_INVALID = 0,     // version que no se entiende
    UPD_NEWER,           // version mayor, o la misma con una compilacion posterior
    UPD_SAME,            // la instalada
    UPD_OLDER,           // menor: solo con "Instalar una version anterior"
    UPD_CHANNEL_OFF,     // prerelease y el canal es el estable
    UPD_TOO_OLD          // hay que pasar antes por otra version (min_version)
};

inline UpdateVerdict Update_Decide(const char* installed, const char* installedBuild,
                                   const char* offered, const char* offeredBuild,
                                   const char* minVersion, int channel) {
    SemVer have, want, least;
    if (!SemVer_Parse(installed, have) || !SemVer_Parse(offered, want)) return UPD_INVALID;
    const int c = SemVer_Compare(want, have);
    if (c < 0) return UPD_OLDER;
    if (c == 0) {
        const int b = BuildId_Compare(offeredBuild, installedBuild);
        if (b == 0) return UPD_SAME;
        if (b < 0) return UPD_OLDER;
    }
    if (want.pre[0] && channel != UPD_CHANNEL_TEST) return UPD_CHANNEL_OFF;
    if (minVersion && minVersion[0]) {
        if (!SemVer_Parse(minVersion, least)) return UPD_INVALID;
        if (SemVer_Compare(have, least) < 0) return UPD_TOO_OLD;
    }
    return UPD_NEWER;
}

// Tags de releases.atom de GitHub (".../releases/tag/v6.0.0"), sin repetir.
static const int kReleaseTagsMax = 12;
struct ReleaseTags {
    char tag[kReleaseTagsMax][40];
    int  count;
};

inline void ReleaseTags_Parse(const char* atom, ReleaseTags& out) {
    static const char kMark[] = "/releases/tag/";
    out.count = 0;
    const char* p = atom;
    while (p && out.count < kReleaseTagsMax && (p = strstr(p, kMark)) != NULL) {
        p += sizeof(kMark) - 1u;
        const size_t n = strcspn(p, "\"'<>&?# \r\n\t/");
        char t[40];
        SemVer v;
        if (n == 0u || n >= sizeof(t)) continue;
        memcpy(t, p, n);
        t[n] = '\0';
        if (!SemVer_Parse(t, v)) continue;
        bool dup = false;
        for (int i = 0; i < out.count; ++i) if (strcmp(out.tag[i], t) == 0) dup = true;
        if (!dup) strcpy(out.tag[out.count++], t);
    }
}

// Tag mas alto que admite el canal, o -1.
inline int ReleaseTags_Best(const ReleaseTags& tags, int channel) {
    int best = -1;
    SemVer bv;
    memset(&bv, 0, sizeof(bv));
    for (int i = 0; i < tags.count; ++i) {
        SemVer v;
        if (!SemVer_Parse(tags.tag[i], v) || (v.pre[0] && channel != UPD_CHANNEL_TEST)) continue;
        if (best < 0 || SemVer_Compare(v, bv) > 0) { best = i; bv = v; }
    }
    return best;
}
