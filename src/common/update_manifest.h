// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// update_manifest.json (lo que lleva cada release) y SHA256SUMS.txt. Cabecera pura.
//
// {"schema":1,"version":"6.0.0","build":"...","channel":"stable","min_version":"4.1.0",
//  "files":[{"file":"AnyLink360_RGH.xex","variant":"rgh","role":"plugin",
//            "size":123,"sha256":"..."}, ...]}
//
// variant: rgh, xe, pp o all. role: plugin, manager, firmware, assets, licenses.
// Las claves y papeles que no se conocen se ignoran: una version futura puede anadir mas.
// Un archivo se acepta solo si esta aqui y en SHA256SUMS.txt con el mismo hash.

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static const size_t kUpdManifestMax = 16384u;
static const int kUpdFilesMax = 32;

enum UpdRole { UR_OTHER = 0, UR_PLUGIN, UR_MANAGER, UR_FIRMWARE, UR_ASSETS, UR_LICENSES, UR_COUNT };

struct UpdFile {
    char          name[96];
    char          variant[8];
    char          sha[65];
    unsigned long size;
    int           role;
};

struct UpdManifest {
    char    version[32];
    char    build[40];
    char    minVersion[32];
    char    channel[12];
    UpdFile file[kUpdFilesMax];
    int     count;
};

enum UpdParse {
    UPM_OK = 0,
    UPM_SYNTAX,          // no es JSON o esta cortado
    UPM_SCHEMA,          // otro formato
    UPM_FIELD            // falta un campo o su valor no vale
};

inline bool Upd_SafeName(const char* s) {
    const size_t n = s ? strlen(s) : 0u;
    if (n == 0u || n >= 96u || strstr(s, "..")) return false;
    for (size_t i = 0u; i < n; ++i) {
        const char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              c == '.' || c == '_' || c == '-')) return false;
    }
    return true;
}

// Comprueba y pasa a minusculas.
inline bool Upd_NormalizeSha(char* s) {
    if (!s || strlen(s) != 64u) return false;
    for (int i = 0; i < 64; ++i) {
        if (s[i] >= 'A' && s[i] <= 'F') s[i] = static_cast<char>(s[i] - 'A' + 'a');
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
    }
    return true;
}

// Lector minimo de JSON: objetos, listas, cadenas, enteros, true/false/null.
class UpdJson {
public:
    UpdJson(const char* text, size_t len) : p_(text), end_(text + len), ok_(true) {}
    bool Ok() const { return ok_; }
    bool AtEnd() { Space(); return p_ == end_; }

    bool Eat(char c) {
        Space();
        if (p_ < end_ && *p_ == c) { ++p_; return true; }
        return false;
    }
    void Need(char c) { if (!Eat(c)) ok_ = false; }

    // Devuelve false si no cabe o no es una cadena.
    bool String(char* out, size_t cap) {
        size_t n = 0u;
        bool fits = true;
        if (out && cap) out[0] = '\0';
        if (!Eat('"')) { ok_ = false; return false; }
        while (ok_) {
            if (p_ >= end_ || static_cast<unsigned char>(*p_) < 0x20u) { ok_ = false; break; }
            char c = *p_++;
            if (c == '"') break;
            if (c == '\\') {
                if (p_ >= end_) { ok_ = false; break; }
                c = *p_++;
                if (c == 'u') {
                    if (end_ - p_ < 4) { ok_ = false; break; }
                    p_ += 4;
                    c = '?';
                } else if (c == 'n' || c == 'r' || c == 't' || c == 'b' || c == 'f') {
                    c = ' ';
                } else if (c != '"' && c != '\\' && c != '/') {
                    ok_ = false;
                    break;
                }
            }
            if (out && n + 1u < cap) { out[n++] = c; out[n] = '\0'; }
            else if (out) fits = false;
        }
        return ok_ && fits;
    }

    bool Number(unsigned long& out) {
        Space();
        out = 0ul;
        if (p_ >= end_ || *p_ < '0' || *p_ > '9') { ok_ = false; return false; }
        while (p_ < end_ && *p_ >= '0' && *p_ <= '9') {
            const unsigned long d = static_cast<unsigned long>(*p_ - '0');
            if (out > (0x7FFFFFFFul - d) / 10ul) { ok_ = false; return false; }
            out = out * 10ul + d;
            ++p_;
        }
        if (p_ < end_ && (*p_ == '.' || *p_ == 'e' || *p_ == 'E')) ok_ = false;
        return ok_;
    }

    void Skip(int depth) {
        Space();
        if (p_ >= end_ || depth > 16) { ok_ = false; return; }
        if (*p_ == '"') { String(NULL, 0u); return; }
        if (*p_ == '{' || *p_ == '[') {
            const bool object = *p_ == '{';
            const char close = object ? '}' : ']';
            ++p_;
            if (Eat(close)) return;
            do {
                if (object) { String(NULL, 0u); Need(':'); }
                if (!ok_) return;
                Skip(depth + 1);
            } while (ok_ && Eat(','));
            Need(close);
            return;
        }
        const char* from = p_;
        while (p_ < end_ && ((*p_ >= '0' && *p_ <= '9') || (*p_ >= 'a' && *p_ <= 'z') ||
                             *p_ == '-' || *p_ == '+' || *p_ == '.' || *p_ == 'E')) ++p_;
        if (p_ == from) ok_ = false;
    }

private:
    void Space() {
        while (p_ < end_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\r' || *p_ == '\n')) ++p_;
    }
    const char* p_;
    const char* end_;
    bool ok_;
};

inline int Upd_ParseRole(const char* r) {
    static const char* const kNames[UR_COUNT] = { "", "plugin", "manager", "firmware", "assets", "licenses" };
    for (int i = 1; i < UR_COUNT; ++i) if (strcmp(r, kNames[i]) == 0) return i;
    return UR_OTHER;
}

inline UpdParse UpdManifest_Parse(const char* text, size_t len, UpdManifest& m) {
    memset(&m, 0, sizeof(m));
    if (!text || len == 0u || len > kUpdManifestMax) return UPM_SYNTAX;
    if (len >= 3u && memcmp(text, "\xEF\xBB\xBF", 3u) == 0) { text += 3; len -= 3u; }
    UpdJson j(text, len);
    unsigned long schema = 0ul;
    bool bad = false;
    j.Need('{');
    if (!j.Ok()) return UPM_SYNTAX;
    do {
        char key[24];
        const bool known = j.String(key, sizeof(key));
        j.Need(':');
        if (!j.Ok()) return UPM_SYNTAX;
        if (!known) j.Skip(0);
        else if (strcmp(key, "schema") == 0) j.Number(schema);
        else if (strcmp(key, "version") == 0) bad |= !j.String(m.version, sizeof(m.version));
        else if (strcmp(key, "build") == 0) bad |= !j.String(m.build, sizeof(m.build));
        else if (strcmp(key, "min_version") == 0) bad |= !j.String(m.minVersion, sizeof(m.minVersion));
        else if (strcmp(key, "channel") == 0) bad |= !j.String(m.channel, sizeof(m.channel));
        else if (strcmp(key, "files") == 0) {
            j.Need('[');
            if (!j.Eat(']')) {
                do {
                    UpdFile f;
                    char role[16];
                    memset(&f, 0, sizeof(f));
                    role[0] = '\0';
                    j.Need('{');
                    do {
                        const bool k = j.String(key, sizeof(key));
                        j.Need(':');
                        if (!j.Ok()) return UPM_SYNTAX;
                        if (!k) j.Skip(0);
                        else if (strcmp(key, "file") == 0) bad |= !j.String(f.name, sizeof(f.name));
                        else if (strcmp(key, "variant") == 0) bad |= !j.String(f.variant, sizeof(f.variant));
                        else if (strcmp(key, "role") == 0) j.String(role, sizeof(role));
                        else if (strcmp(key, "sha256") == 0) bad |= !j.String(f.sha, sizeof(f.sha));
                        else if (strcmp(key, "size") == 0) j.Number(f.size);
                        else j.Skip(0);
                    } while (j.Ok() && j.Eat(','));
                    j.Need('}');
                    if (!j.Ok()) return UPM_SYNTAX;
                    f.role = Upd_ParseRole(role);
                    if (f.role == UR_OTHER) continue;
                    if (!Upd_SafeName(f.name) || !Upd_NormalizeSha(f.sha) || f.size == 0ul || !f.variant[0] ||
                        m.count >= kUpdFilesMax) bad = true;
                    else m.file[m.count++] = f;
                } while (j.Eat(','));
                j.Need(']');
            }
        } else j.Skip(0);
    } while (j.Ok() && j.Eat(','));
    j.Need('}');
    if (!j.Ok() || !j.AtEnd()) return UPM_SYNTAX;
    if (schema != 1ul) return UPM_SCHEMA;
    if (bad || !m.version[0] || !m.build[0] || m.count == 0) return UPM_FIELD;
    return UPM_OK;
}

// Archivo de un papel para una variante ("rgh", "xe", "pp"); -1 si no esta o si esta repetido.
inline int UpdManifest_Find(const UpdManifest& m, int role, const char* variant) {
    int at = -1;
    for (int i = 0; i < m.count; ++i) {
        const UpdFile& f = m.file[i];
        if (f.role != role) continue;
        if (strcmp(f.variant, "all") != 0 && strcmp(f.variant, variant) != 0) continue;
        if (at >= 0) return -1;
        at = i;
    }
    return at;
}

// El conjunto entero o nada. missing recibe el papel que falta.
inline bool UpdManifest_SelectSet(const UpdManifest& m, const char* variant, int out[UR_COUNT], int* missing) {
    if (missing) *missing = UR_OTHER;
    if (!variant || !variant[0]) { if (missing) *missing = UR_PLUGIN; return false; }
    for (int r = UR_PLUGIN; r < UR_COUNT; ++r) {
        out[r] = UpdManifest_Find(m, r, variant);
        if (out[r] < 0 || (r == UR_PLUGIN && strcmp(m.file[out[r]].variant, variant) != 0)) {
            if (missing) *missing = r;
            return false;
        }
    }
    return true;
}

// Hash de name en un SHA256SUMS ("<hash>  <nombre>", o "<hash> *<nombre>").
inline bool Sha256Sums_Find(const char* text, const char* name, char out[65]) {
    out[0] = '\0';
    const size_t want = strlen(name);
    for (const char* p = text; p && *p; ) {
        const char* nl = strchr(p, '\n');
        size_t n = nl ? static_cast<size_t>(nl - p) : strlen(p);
        while (n > 0u && (p[n - 1u] == '\r' || p[n - 1u] == ' ')) --n;
        if (n == 66u + want && p[64] == ' ' && (p[65] == ' ' || p[65] == '*') &&
            memcmp(p + 66, name, want) == 0) {
            char sha[65];
            memcpy(sha, p, 64u);
            sha[64] = '\0';
            if (out[0] || !Upd_NormalizeSha(sha)) { out[0] = '\0'; return false; }   // repetido o roto
            memcpy(out, sha, 65u);
        }
        p = nl ? nl + 1 : NULL;
    }
    return out[0] != '\0';
}

enum UpdVerify {
    UV_OK = 0,
    UV_NOT_LISTED,      // falta en el manifiesto o en SHA256SUMS
    UV_LISTS_DIFFER,    // las dos listas no dicen lo mismo
    UV_SIZE,
    UV_HASH
};

inline UpdVerify Upd_CheckFile(const UpdFile* f, const char* sums, unsigned long gotSize, const char* gotSha) {
    char listed[65];
    if (!f || !f->sha[0] || !Sha256Sums_Find(sums, f->name, listed)) return UV_NOT_LISTED;
    if (strcmp(listed, f->sha) != 0) return UV_LISTS_DIFFER;
    if (gotSize != f->size) return UV_SIZE;
    char got[65];
    if (!gotSha || strlen(gotSha) != 64u) return UV_HASH;
    memcpy(got, gotSha, 65u);
    return Upd_NormalizeSha(got) && strcmp(got, f->sha) == 0 ? UV_OK : UV_HASH;
}

// El propio manifiesto tambien va en SHA256SUMS: asi la firma de ese archivo lo cubre todo.
inline bool Upd_ManifestListed(const char* sums, const char* gotSha) {
    char listed[65];
    return gotSha && Sha256Sums_Find(sums, "update_manifest.json", listed) && strcmp(listed, gotSha) == 0;
}
