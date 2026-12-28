// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// De una release publicada (o de una carpeta) al conjunto de archivos que instala set_install.h.
// Sin red ni XTL: quien llama da SetNet y SetFs, y asi se prueba entero en host.

#include "set_record.h"
#include "dash_detect.h"
#include "hack_detect.h"
#include "semver.h"
#include "release_sig.h"

#define SET_DIR_DL SET_DIR_UPDATE "\\dl"
static const unsigned long kSetXexMax = 32ul * 1024ul * 1024ul;
static const unsigned long kSetPackMax = 24ul * 1024ul * 1024ul;
static const unsigned int kSetPackFiles = 200u;

class SetNet {
public:
    // Estado HTTP: 200 solo con el cuerpo entero; 0 = no hubo respuesta. A mem o a file.
    virtual int Get(const char* url, char* mem, size_t cap, size_t* len,
                    const char* file, unsigned long maxBytes, char sha[65]) = 0;
};

enum RelResult {
    REL_OK = 0,
    REL_NET,             // sin respuesta o cortada
    REL_NO_MANIFEST,     // la release no lleva update_manifest.json
    REL_BAD_LIST,        // manifiesto, SHA256SUMS o conjunto incompletos
    REL_BAD_SIG,
    REL_BAD_FILE,        // un archivo no coincide
    REL_WRITE,           // no se pudo escribir en la unidad
    REL_HACK,            // no se sabe la variante
    REL_MEMORY
};

struct SetRelease {
    UpdManifest m;
    char        base[200];        // ".../releases/latest/download/"
    char        sums[8192];
    bool        old;              // sin manifiesto: descrita por su update.txt
    int         sig;              // SigResult
    char        failed[96];
};

inline RelResult Rel_Fail(SetRelease& r, RelResult code, const char* what) {
    strncpy(r.failed, what, sizeof(r.failed) - 1u);
    r.failed[sizeof(r.failed) - 1u] = '\0';
    return code;
}

inline int Rel_Get(SetNet& net, const SetRelease& r, const char* name, char* mem, size_t cap, size_t* len, char sha[65]) {
    char url[320];
    if (strlen(r.base) + strlen(name) >= sizeof(url)) return 0;
    strcpy(url, r.base);
    strcat(url, name);
    mem[0] = '\0';
    *len = 0u;
    const int st = net.Get(url, mem, cap - 1u, len, NULL, static_cast<unsigned long>(cap - 1u), sha);
    mem[st == 200 && *len < cap ? *len : 0u] = '\0';
    return st;
}

// Lee y comprueba las listas de la release. No escribe nada en la unidad.
inline RelResult Rel_Fetch(SetNet& net, const char* base, SetRelease& r) {
    memset(&r, 0, sizeof(r));
    if (strlen(base) >= sizeof(r.base)) return Rel_Fail(r, REL_NET, "url");
    strcpy(r.base, base);
    char sha[65], manSha[65], sig[200];
    size_t len = 0u, manLen = 0u;
    char* man = static_cast<char*>(malloc(kUpdManifestMax + 1u));
    if (!man) return Rel_Fail(r, REL_MEMORY, "memoria");
    RelResult out = REL_OK;
    int st = Rel_Get(net, r, "update_manifest.json", man, kUpdManifestMax + 1u, &manLen, manSha);
    if (st == 404) out = Rel_Fail(r, REL_NO_MANIFEST, "update_manifest.json");
    else if (st != 200) out = Rel_Fail(r, REL_NET, "update_manifest.json");
    if (out == REL_OK) {
        st = Rel_Get(net, r, "SHA256SUMS.txt", r.sums, sizeof(r.sums), &len, sha);
        if (st != 200) out = Rel_Fail(r, st == 404 ? REL_BAD_LIST : REL_NET, "SHA256SUMS.txt");
    }
    if (out == REL_OK) {
        size_t sl = 0u;
        char unused[65];
        st = Rel_Get(net, r, "SHA256SUMS.sig", sig, sizeof(sig), &sl, unused);
        if (st != 200 && st != 404) out = Rel_Fail(r, REL_NET, "SHA256SUMS.sig");
        unsigned char digest[32];
        for (int i = 0; out == REL_OK && i < 32; ++i) {
            const char hex[3] = { sha[i * 2], sha[i * 2 + 1], '\0' };
            digest[i] = static_cast<unsigned char>(strtoul(hex, NULL, 16));
        }
        if (out == REL_OK) {
            r.sig = ReleaseSig_Check(digest, st == 200 ? sig : NULL, kReleasePublicKey);
            if (r.sig == SIG_BAD) out = Rel_Fail(r, REL_BAD_SIG, "SHA256SUMS.sig");
        }
    }
    if (out == REL_OK && (!Upd_ManifestListed(r.sums, manSha) || UpdManifest_Parse(man, manLen, r.m) != UPM_OK)) {
        out = Rel_Fail(r, REL_BAD_LIST, "update_manifest.json");
    }
    free(man);
    return out;
}

inline bool Rel_TextValue(const char* text, const char* key, char* out, size_t cap) {
    const size_t k = strlen(key);
    out[0] = '\0';
    for (const char* p = text; p && *p; ) {
        const char* nl = strchr(p, '\n');
        size_t n = nl ? static_cast<size_t>(nl - p) : strlen(p);
        while (n > 0u && (p[n - 1u] == '\r' || p[n - 1u] == ' ')) --n;
        if (n > k && p[k] == '=' && memcmp(p, key, k) == 0 && n - k - 1u < cap) {
            memcpy(out, p + k + 1u, n - k - 1u);
            out[n - k - 1u] = '\0';
            return out[0] != '\0';
        }
        p = nl ? nl + 1 : NULL;
    }
    return false;
}

inline bool Rel_AddOld(SetRelease& r, const char* text, const char* nameKey, const char* shaKey, int role, const char* variant) {
    UpdFile f;
    memset(&f, 0, sizeof(f));
    if (!Rel_TextValue(text, nameKey, f.name, sizeof(f.name)) || !Rel_TextValue(text, shaKey, f.sha, sizeof(f.sha)) ||
        !Upd_SafeName(f.name) || !Upd_NormalizeSha(f.sha) || r.m.count >= kUpdFilesMax) return false;
    strcpy(f.variant, variant);
    f.role = role;                               // el tamano se sabe al bajarlo
    r.m.file[r.m.count++] = f;
    return true;
}

// Releases hasta la 5.3.0: update.txt y firmware.txt. Solo para "Instalar una version anterior".
inline RelResult Rel_FetchOld(SetNet& net, const char* base, SetRelease& r) {
    char text[4096], sha[65];
    size_t len = 0u;
    memset(&r, 0, sizeof(r));
    if (strlen(base) >= sizeof(r.base)) return Rel_Fail(r, REL_NET, "url");
    strcpy(r.base, base);
    r.old = true;
    int st = Rel_Get(net, r, "update.txt", text, sizeof(text), &len, sha);
    if (st != 200) return Rel_Fail(r, st == 404 ? REL_NO_MANIFEST : REL_NET, "update.txt");
    SemVer v;
    if (!Rel_TextValue(text, "version", r.m.version, sizeof(r.m.version)) || !SemVer_Parse(r.m.version, v) ||
        !Rel_AddOld(r, text, "rgh", "sha256_rgh", UR_PLUGIN, "rgh") || !Rel_AddOld(r, text, "xe", "sha256_xe", UR_PLUGIN, "xe") ||
        !Rel_AddOld(r, text, "pp", "sha256_pp", UR_PLUGIN, "pp") ||
        !Rel_AddOld(r, text, "manager", "sha256_manager", UR_MANAGER, "all")) return Rel_Fail(r, REL_BAD_LIST, "update.txt");
    if (!Rel_TextValue(text, "build", r.m.build, sizeof(r.m.build))) strcpy(r.m.build, r.m.version);
    Rel_AddOld(r, text, "assets", "sha256_assets", UR_ASSETS, "all");      // las mas viejas no lo llevan
    st = Rel_Get(net, r, "firmware.txt", text, sizeof(text), &len, sha);
    if (st != 200 && st != 404) return Rel_Fail(r, REL_NET, "firmware.txt");
    if (st == 200 && !Rel_AddOld(r, text, "pack", "sha256_pack", UR_FIRMWARE, "all")) return Rel_Fail(r, REL_BAD_LIST, "firmware.txt");
    return REL_OK;
}

// Lo que se instala y donde. Las rutas, como en set_rollback.h: '\' = unidad de AnyLink.
struct SetTarget {
    char root[96];
    int  hack;                       // HackKind
    char plugin[200];
    char manager[2][200];
    int  managers;
    char iniPath[200];               // "" = el ini no cambia
    char iniSrc[kSetPathMax];        // su texto nuevo, ya escrito en dl
    char aurora[8][160];             // carpetas FFFF3601_<id> que ya existen
    int  auroras;
    char gameData[4][160];           // Data\GameData donde buscar la carpeta inventada
    int  gameDatas;
    char keepFw[16][44];             // nombres que usa dongle.ini
    int  keepFws;
};

struct SetWork {
    SetRecord  now;                  // lo que quedara instalado
    SetRecord  before;               // lo que dice installed.txt ("" si no hay)
    SetBuilder b;
    char       failed[96];
    int        missing;              // papeles que faltan (bits), solo con origen local
};

inline void SetWork_Init(SetWork& w, const SetTarget& t) {
    memset(&w.now, 0, sizeof(w.now));
    w.failed[0] = '\0';
    w.missing = 0;
    SetBuilder_Init(w.b);
    SetRecord_Read(t.root, w.before);
}

inline bool Set_KeepFw(const char* leaf, void* user) {
    const SetTarget* t = static_cast<const SetTarget*>(user);
    for (int i = 0; i < t->keepFws; ++i) if (Set_SameText(leaf, t->keepFw[i])) return true;
    return false;
}

inline bool Work_Fail(SetWork& w, const char* what) {
    if (!w.failed[0]) {
        strncpy(w.failed, what, sizeof(w.failed) - 1u);
        w.failed[sizeof(w.failed) - 1u] = '\0';
    }
    return false;
}

// Las capturas solo se ponen donde no hay ninguna o siguen las que puso AnyLink: pueden ser del usuario.
inline bool Set_MayPlace(SetFs& fs, const char* at, const char* name, const SetRecord& before) {
    if (strcmp(name, kDashShots) != 0 || !fs.Exists(at)) return true;
    FileDigest d;
    char got[65];
    if (!fs.Digest(at, d)) return false;
    if (d.size <= kDashNoShots) return true;
    if (!fs.Sha256(at, got)) return false;
    for (int i = 0; i < before.count; ++i) {
        const char* leaf = strrchr(before.file[i].path, '\\');
        if (leaf && strcmp(leaf + 1, kDashShots) == 0 && strcmp(before.file[i].sha, got) == 0) return true;
    }
    return false;
}

// Un archivo suelto (de un paquete o de una carpeta) al conjunto.
inline bool Work_AddFile(SetFs& fs, const SetTarget& t, SetWork& w, int role, const char* name, const char* src,
                         const char* sha, unsigned long size, bool move) {
    char path[160], dst[kSetPathMax], got[65];
    if (size == 0ul) return Work_Fail(w, name);
    if (!Set_PackPath(role, name, path)) return true;          // de una version posterior: no se conoce
    const char* leaf = strrchr(path, '\\') + 1;
    if (role == UR_FIRMWARE && Set_KeepFw(leaf, const_cast<SetTarget*>(&t))) return true;
    if (role == UR_ASSETS && strcmp(name, "xw.presets") == 0 && Set_Join(t.root, path, dst, sizeof(dst)) &&
        fs.Exists(dst) && (!fs.Sha256(dst, got) || (strcmp(got, kFactoryPresetsSha) != 0 && strcmp(got, sha) != 0))) return true;
    if (!SetBuilder_Add(w.b, SK_DATA, path, src, sha, size, move && role != UR_ASSETS) ||
        !SetRecord_Add(w.now, role, path, sha, size)) return Work_Fail(w, name);
    if (role == UR_ASSETS && strstr(name, "FFFF3601.asset")) {
        for (int i = 0; i < t.auroras; ++i) {
            char at[200];
            if (strlen(t.aurora[i]) + strlen(name) + 2u > sizeof(at)) continue;
            sprintf(at, "%s\\%s", t.aurora[i], name);
            if (!Set_MayPlace(fs, at, name, w.before)) continue;
            if (!SetBuilder_Add(w.b, SK_DATA, at, src, sha, size, false)) return Work_Fail(w, name);
        }
    }
    return true;
}

inline unsigned int Pack_U32(const unsigned char* p) {
    return p[0] | (static_cast<unsigned int>(p[1]) << 8) | (static_cast<unsigned int>(p[2]) << 16) |
           (static_cast<unsigned int>(p[3]) << 24);
}

// Saca un paquete ALFWPACK ya comprobado a dir\<numero>. Cada trozo se vuelve a comprobar al instalar.
inline bool Work_Unpack(SetFs& fs, const SetTarget& t, SetWork& w, int role, const char* pack, const char* dir) {
    FILE* f = fopen(pack, "rb");
    if (!f) return Work_Fail(w, pack);
    unsigned char h[16];
    unsigned char* buf = static_cast<unsigned char*>(malloc(32768u));
    bool ok = buf && fread(h, 1u, 16u, f) == 16u && memcmp(h, "ALFWPACK", 8u) == 0 && Pack_U32(h + 8) == 1u;
    const unsigned int count = ok ? Pack_U32(h + 12) : 0u;
    ok = ok && count > 0u && count <= kSetPackFiles;
    for (unsigned int i = 0u; ok && i < count; ++i) {
        char name[96], out[kSetPathMax], sha[65];
        unsigned char l[4];
        ok = fread(l, 1u, 2u, f) == 2u;
        const unsigned int nl = ok ? static_cast<unsigned int>(l[0] | (l[1] << 8)) : 0u;
        ok = ok && nl > 0u && nl < sizeof(name) && fread(name, 1u, nl, f) == nl && fread(l, 1u, 4u, f) == 4u;
        if (!ok) break;
        name[nl] = '\0';
        const unsigned int size = Pack_U32(l);
        ok = size > 0u && size <= kSetPackMax && strlen(name) == nl && strlen(dir) + 12u < sizeof(out);
        if (!ok) break;
        sprintf(out, "%s\\%d_%03u", dir, role, i);
        FILE* o = fopen(out, "wb");
        ok = o != NULL;
        for (unsigned int left = size; ok && left > 0u; ) {
            const size_t n = left > 32768u ? 32768u : left;
            ok = fread(buf, 1u, n, f) == n && fwrite(buf, 1u, n, o) == n;
            left -= static_cast<unsigned int>(n);
        }
        if (o && fclose(o) != 0) ok = false;
        ok = ok && fs.Sha256(out, sha) && Work_AddFile(fs, t, w, role, name, out, sha, size, true);
    }
    unsigned char extra;
    if (ok && fread(&extra, 1u, 1u, f) != 0u) ok = false;
    free(buf);
    fclose(f);
    return ok || Work_Fail(w, pack);
}

// Los archivos de ese paquete ya estan puestos y sin tocar: no hace falta volver a bajarlo.
inline bool Work_ReusePack(SetFs& fs, const SetTarget& t, SetWork& w, int role, const char* packSha) {
    if (!packSha[0] || strcmp(w.before.pack[role], packSha) != 0) return false;
    const int was = w.now.count;
    char dst[kSetPathMax], got[65];
    for (int i = 0; i < w.before.count; ++i) {
        const RecordFile& f = w.before.file[i];
        if (f.role != role) continue;
        if (!Set_Join(t.root, f.path, dst, sizeof(dst)) || !fs.Sha256(dst, got) || strcmp(got, f.sha) != 0 ||
            !SetRecord_Add(w.now, role, f.path, f.sha, f.size)) { w.now.count = was; return false; }
    }
    if (w.now.count == was) return false;
    for (int i = was; role == UR_ASSETS && i < w.now.count; ++i) {       // Aurora pudo anadir el Manager despues
        const RecordFile& f = w.now.file[i];
        const char* leaf = strrchr(f.path, '\\');
        if (!leaf || !strstr(leaf, "FFFF3601.asset") || !Set_Join(t.root, f.path, dst, sizeof(dst))) continue;
        for (int a = 0; a < t.auroras; ++a) {
            char at[200];
            if (strlen(t.aurora[a]) + strlen(leaf) + 1u > sizeof(at)) continue;
            sprintf(at, "%s%s", t.aurora[a], leaf);
            if (!Set_MayPlace(fs, at, leaf + 1, w.before)) continue;
            if (!SetBuilder_Add(w.b, SK_DATA, at, dst, f.sha, f.size, false)) return Work_Fail(w, leaf);
        }
    }
    return true;
}

inline bool Work_AddXex(SetWork& w, const SetTarget& t, int role, const char* src, const char* sha, unsigned long size, bool move) {
    if (role == UR_PLUGIN) {
        return (SetBuilder_Add(w.b, SK_PLUGIN, t.plugin, src, sha, size, move) != NULL &&
                SetRecord_Add(w.now, role, t.plugin, sha, size)) || Work_Fail(w, t.plugin);
    }
    for (int i = 0; i < t.managers; ++i) {
        if (!SetBuilder_Add(w.b, SK_MANAGER, t.manager[i], src, sha, size, move && t.managers == 1) ||
            (strlen(t.manager[i]) < 160u && !SetRecord_Add(w.now, role, t.manager[i], sha, size))) return Work_Fail(w, t.manager[i]);
    }
    return true;
}

inline bool Work_DlDir(SetFs& fs, const char* root, char out[kSetPathMax]) {
    return Set_Join(root, SET_DIR_DL "\\x", out, kSetPathMax) && Set_MakeParents(fs, out) &&
           Set_Join(root, SET_DIR_DL, out, kSetPathMax);
}

struct RelProgress { void (*step)(const char* name, void* user); void* user; };

// Baja lo de la variante elegida, y solo eso, y lo deja comprobado en \AnyLink\update\dl.
inline RelResult Rel_Download(SetNet& net, SetFs& fs, SetRelease& r, const SetTarget& t, SetWork& w, RelProgress p) {
    const char* variant = Hack_VariantKey(t.hack);
    int at[UR_COUNT];
    int missing = 0;
    if (!variant[0]) return Rel_Fail(r, REL_HACK, "variante");
    if (!r.old && !UpdManifest_SelectSet(r.m, variant, at, &missing)) return Rel_Fail(r, REL_BAD_LIST, "update_manifest.json");
    if (r.old) {
        for (int role = UR_PLUGIN; role < UR_COUNT; ++role) at[role] = UpdManifest_Find(r.m, role, variant);
        if (at[UR_PLUGIN] < 0 || at[UR_MANAGER] < 0) return Rel_Fail(r, REL_BAD_LIST, "update.txt");
    }
    char dl[kSetPathMax];
    if (!Work_DlDir(fs, t.root, dl)) return Rel_Fail(r, REL_WRITE, SET_DIR_DL);
    strcpy(w.now.version, r.m.version);
    strcpy(w.now.build, r.m.build);
    strcpy(w.now.variant, variant);
    for (int role = UR_PLUGIN; role < UR_COUNT; ++role) {
        if (at[role] < 0) continue;
        UpdFile& f = r.m.file[at[role]];
        if (role >= UR_FIRMWARE) {
            strcpy(w.now.pack[role], f.sha);
            if (Work_ReusePack(fs, t, w, role, f.sha)) continue;
        }
        if (p.step) p.step(f.name, p.user);
        char url[320], out[kSetPathMax], sha[65];
        sprintf(out, "%s\\r%d.bin", dl, role);
        if (strlen(r.base) + strlen(f.name) >= sizeof(url)) return Rel_Fail(r, REL_BAD_LIST, f.name);
        sprintf(url, "%s%s", r.base, f.name);
        fs.Remove(out);
        FileDigest d;
        const unsigned long limit = r.old ? (role <= UR_MANAGER ? kSetXexMax : kSetPackMax) : f.size;
        if (limit > kSetXexMax) return Rel_Fail(r, REL_BAD_LIST, f.name);
        const int st = net.Get(url, NULL, 0u, NULL, out, limit, sha);
        if (st != 200) { fs.Remove(out); return Rel_Fail(r, st == 404 ? REL_BAD_LIST : REL_NET, f.name); }
        // Se comprueba lo que quedo en la unidad, no lo que paso por la red.
        if (!fs.Digest(out, d) || !fs.Sha256(out, sha)) return Rel_Fail(r, REL_WRITE, f.name);
        if (r.old) f.size = d.size;
        const bool good = r.old ? (d.size > 0ul && strcmp(sha, f.sha) == 0) : Upd_CheckFile(&f, r.sums, d.size, sha) == UV_OK;
        if (!good) { fs.Remove(out); return Rel_Fail(r, REL_BAD_FILE, f.name); }
        if (role <= UR_MANAGER) {
            if (!Work_AddXex(w, t, role, out, f.sha, f.size, true)) return Rel_Fail(r, REL_BAD_FILE, f.name);
            continue;
        }
        const bool ok = Work_Unpack(fs, t, w, role, out, dl);
        fs.Remove(out);
        if (!ok) return Rel_Fail(r, REL_BAD_FILE, f.name);
    }
    return REL_OK;
}

// Bytes que habra que bajar (0 = se desconoce).
inline unsigned long Rel_Size(const SetRelease& r, const SetTarget& t, const SetRecord& before) {
    int at[UR_COUNT];
    unsigned long n = 0ul;
    if (r.old || !UpdManifest_SelectSet(r.m, Hack_VariantKey(t.hack), at, NULL)) return 0ul;
    for (int role = UR_PLUGIN; role < UR_COUNT; ++role) {
        const UpdFile& f = r.m.file[at[role]];
        if (role < UR_FIRMWARE || strcmp(before.pack[role], f.sha) != 0) n += f.size;
    }
    return n;
}

// Lo ultimo: ini, config.ini en la copia, lo que sobra y el registro. Deja la lista lista para Set_Install.
inline bool Work_Finish(SetFs& fs, const SetTarget& t, SetWork& w) {
    char src[kSetPathMax], sha[65], path[200];
    FileDigest d;
    if (t.iniPath[0] && (!fs.Digest(t.iniSrc, d) || !fs.Sha256(t.iniSrc, sha) ||
                         !SetBuilder_Add(w.b, SK_LOADER, t.iniPath, t.iniSrc, sha, d.size, false))) return Work_Fail(w, t.iniPath);
    SetBuilder_Add(w.b, SK_KEEP, SET_APPS "\\config.ini", "", "", 0ul, false);
    for (int i = 0; i < w.before.count; ++i) {
        const RecordFile& f = w.before.file[i];
        // Un papel que esta vez no viene (origen local incompleto) no quiere decir que sobre.
        if (w.missing & (1 << f.role)) {
            if (!SetRecord_Add(w.now, f.role, f.path, f.sha, f.size)) return Work_Fail(w, f.path);
            continue;
        }
        if (Set_IsStale(f, w.now, Set_KeepFw, const_cast<SetTarget*>(&t))) SetBuilder_Add(w.b, SK_DELETE, f.path, "", f.sha, 0ul, false);
    }
    for (int i = 0; i < kLegacyFileCount; ++i) {
        const LegacyFile& l = kLegacyFiles[i];
        if (!l.sha) continue;                    // temporales: Work_DropTemps
        if (l.dir == 'G') {
            for (int g = 0; g < t.gameDatas; ++g) {
                if (strlen(t.gameData[g]) + strlen(l.name) + 20u > sizeof(path)) continue;
                sprintf(path, "%s\\FFFF3601_00000000\\%s", t.gameData[g], l.name);
                SetBuilder_Add(w.b, SK_DELETE, path, "", l.sha, 0ul, false);
            }
            continue;
        }
        sprintf(path, "%s\\%s", SET_APPS, l.name);
        if (Set_KeepFw(strrchr(path, '\\') + 1, const_cast<SetTarget*>(&t))) continue;
        SetBuilder_Add(w.b, SK_DELETE, path, "", l.sha, 0ul, false);
    }
    size_t len = 0u;
    char* text = SetRecord_Text(w.now, len);
    const bool ok = text && Set_Join(t.root, SET_DIR_DL "\\installed.txt", src, sizeof(src)) && Set_MakeParents(fs, src) &&
                    fs.Write(src, text, len) && fs.Sha256(src, sha) &&
                    SetBuilder_Add(w.b, SK_DATA, SET_RECORD, src, sha, static_cast<unsigned long>(len), false);
    free(text);
    return (ok && !w.b.failed) || Work_Fail(w, "installed.txt");
}

// El conjunto instalado esta entero y es de esta version. Rapido: no vuelve a leer los archivos.
inline bool SetRecord_Whole(SetFs& fs, const char* root, const SetRecord& r, const char* version, const char* build) {
    if (strcmp(r.version, version) != 0 || strcmp(r.build, build) != 0) return false;
    for (int i = UR_FIRMWARE; i < UR_COUNT; ++i) if (!r.pack[i][0]) return false;
    bool plugin = false;
    for (int i = 0; i < r.count; ++i) {
        char p[kSetPathMax];
        if (!Set_Join(root, r.file[i].path, p, sizeof(p)) || !fs.Exists(p)) return false;
        if (r.file[i].role == UR_PLUGIN) plugin = true;
    }
    return plugin;
}

// Restos de descargas de versiones anteriores, tras una instalacion buena.
inline void Work_DropTemps(SetFs& fs, const SetTarget& t) {
    char dir[200], path[kSetPathMax], full[kSetPathMax];
    for (int i = 0; i < kLegacyFileCount; ++i) {
        const LegacyFile& l = kLegacyFiles[i];
        if (l.sha) continue;
        strcpy(dir, l.dir == 'P' ? t.plugin : l.dir == 'M' ? SET_MANAGER : SET_APPS);
        char* cut = l.dir == 'P' ? strrchr(dir, '\\') : NULL;
        if (l.dir == 'P' && !cut) continue;
        if (cut) *cut = '\0';
        sprintf(path, "%s\\%s", dir, l.name);
        if (Set_Join(t.root, path, full, sizeof(full))) fs.Remove(full);
    }
    for (int g = 0; g < t.gameDatas; ++g) {
        sprintf(path, "%s\\FFFF3601_00000000", t.gameData[g]);
        fs.RemoveDir(path);                      // solo se va si quedo vacia
    }
}

inline void Work_DropDl(SetFs& fs, const char* root) {
    char p[kSetPathMax], one[kSetPathMax];
    if (!Set_Join(root, SET_DIR_DL, p, sizeof(p))) return;
    for (int role = 0; role < UR_COUNT; ++role) {
        sprintf(one, "%s\\r%d.bin", p, role);
        fs.Remove(one);
        for (unsigned int i = 0u; role >= UR_FIRMWARE && i < kSetPackFiles; ++i) {
            sprintf(one, "%s\\%d_%03u", p, role, i);
            fs.Remove(one);
        }
    }
    sprintf(one, "%s\\installed.txt", p);
    fs.Remove(one);
    sprintf(one, "%s\\loader.ini", p);
    fs.Remove(one);
    fs.RemoveDir(p);
}
