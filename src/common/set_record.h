// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// \Apps\AnyLink 360\installed.txt: que version hay puesta y que archivos la forman. Lo
// escriben igual el Manager y el instalador de PC, como un archivo mas del conjunto.
//   version= build= variant=
//   p=<papel>|<sha del paquete>            firmware, assets, licenses
//   f=<papel>|<sha>|<tamano>|<ruta>        ver set_rollback.h para las rutas
//   end=1
// Sirve para saber si el conjunto esta entero y para borrar lo que ya no existe: solo lo que
// esta aqui, dentro de las carpetas de AnyLink y sin cambios desde que se instalo.

#include "set_install.h"
#include "legacy_files.h"

#define SET_APPS    "\\Apps\\AnyLink 360"
#define SET_MANAGER "\\Apps\\AnyLink 360 Manager"
#define SET_RECORD  SET_APPS "\\installed.txt"

static const int kRecordFilesMax = 256;

struct RecordFile {
    char          path[160];
    char          sha[65];
    unsigned long size;
    unsigned char role;
};

struct SetRecord {
    char       version[32];
    char       build[40];
    char       variant[4];
    char       pack[UR_COUNT][65];
    RecordFile file[kRecordFilesMax];
    int        count;
};

inline bool SetRecord_Copy(char* out, size_t cap, const char* in) {
    if (strlen(in) >= cap) return false;
    strcpy(out, in);
    return true;
}

inline bool SetRecord_Read(const char* root, SetRecord& r) {
    char path[kSetPathMax], line[kSetLineMax];
    memset(&r, 0, sizeof(r));
    FILE* f = Set_Join(root, SET_RECORD, path, sizeof(path)) ? Set_Open(path) : NULL;
    if (!f) return false;
    bool ok = true;
    while (ok && Set_Line(f, line)) {
        if (strncmp(line, "version=", 8u) == 0) ok = SetRecord_Copy(r.version, sizeof(r.version), line + 8);
        else if (strncmp(line, "build=", 6u) == 0) ok = SetRecord_Copy(r.build, sizeof(r.build), line + 6);
        else if (strncmp(line, "variant=", 8u) == 0) ok = SetRecord_Copy(r.variant, sizeof(r.variant), line + 8);
        else if ((line[0] == 'p' || line[0] == 'f') && line[1] == '=') {
            const int role = line[2] - '0';
            char sha[65];
            if (role <= 0 || role >= UR_COUNT || line[3] != '|' || strlen(line) < 68u) { ok = false; break; }
            memcpy(sha, line + 4, 64u);
            sha[64] = '\0';
            if (!Upd_NormalizeSha(sha)) { ok = false; break; }
            if (line[0] == 'p') { strcpy(r.pack[role], sha); continue; }
            char* end = NULL;
            if (line[68] != '|' || r.count >= kRecordFilesMax) { ok = false; break; }
            RecordFile& x = r.file[r.count];
            x.size = strtoul(line + 69, &end, 10);
            if (!end || *end != '|' || !SetRecord_Copy(x.path, sizeof(x.path), end + 1) || !x.path[0]) { ok = false; break; }
            strcpy(x.sha, sha);
            x.role = static_cast<unsigned char>(role);
            ++r.count;
        }
    }
    fclose(f);
    if (!ok || !r.version[0] || !r.build[0]) { memset(&r, 0, sizeof(r)); return false; }
    return true;
}

inline bool SetRecord_Add(SetRecord& r, int role, const char* path, const char* sha, unsigned long size) {
    if (r.count >= kRecordFilesMax || strlen(path) >= sizeof(r.file[0].path)) return false;
    RecordFile& x = r.file[r.count++];
    strcpy(x.path, path);
    strcpy(x.sha, sha);
    x.size = size;
    x.role = static_cast<unsigned char>(role);
    return true;
}

// Texto con malloc; NULL sin memoria.
inline char* SetRecord_Text(const SetRecord& r, size_t& len) {
    char* t = static_cast<char*>(malloc(static_cast<size_t>(r.count) * 260u + 1024u));
    len = 0u;
    if (!t) return NULL;
    len += static_cast<size_t>(sprintf(t, "version=%s\r\nbuild=%s\r\nvariant=%s\r\n", r.version, r.build, r.variant));
    for (int i = 1; i < UR_COUNT; ++i) {
        if (r.pack[i][0]) len += static_cast<size_t>(sprintf(t + len, "p=%d|%s\r\n", i, r.pack[i]));
    }
    for (int i = 0; i < r.count; ++i) {
        const RecordFile& f = r.file[i];
        len += static_cast<size_t>(sprintf(t + len, "f=%d|%s|%lu|%s\r\n", f.role, f.sha, f.size, f.path));
    }
    len += static_cast<size_t>(sprintf(t + len, "end=1\r\n"));
    return t;
}

inline char Set_Low(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c; }

inline bool Set_SameText(const char* a, const char* b) {
    while (*a && Set_Low(*a) == Set_Low(*b)) { ++a; ++b; }
    return Set_Low(*a) == Set_Low(*b);
}

inline bool Set_Under(const char* path, const char* dir) {
    while (*dir) if (Set_Low(*path++) != Set_Low(*dir++)) return false;
    return *path == '\\';
}

// Lo que puede haber cambiado o puesto el usuario aunque un registro diga otra cosa.
inline bool Set_IsUserFile(const char* rel) {
    static const char* const kNames[] = {
        "config.ini", "wifi.ini", "periph.ini", "kbm.ini", "kbm_profiles.ini", "remap.ini", "dongle.ini",
        "camera_addresses.txt", "ble_bonds.bin", "pad_modes.ini", "wii_calib.bin", "title_exceptions.txt", "xw.presets", "AnyLink360.log", "AnyLink360.arranque",
        "manager.log", "launch.ini", "pploader.ini", "AnyLink360_Report.txt"
    };
    const char* leaf = strrchr(rel, '\\');
    leaf = leaf ? leaf + 1 : rel;
    for (size_t i = 0u; i < sizeof(kNames) / sizeof(kNames[0]); ++i) if (Set_SameText(leaf, kNames[i])) return true;
    const size_t n = strlen(leaf);
    if (n > 4u && (Set_SameText(leaf + n - 4u, ".bak") || Set_SameText(leaf + n - 4u, ".log"))) return true;
    if (strncmp(leaf, "xone_dongle", 11u) == 0 || strncmp(leaf, "FW_ACC", 6u) == 0) return true;
    return Set_Under(rel, SET_APPS "\\mappings") || Set_Under(rel, SET_APPS "\\profiles") || Set_Under(rel, "\\AnyLink\\firmware");
}

// Un archivo del registro anterior se borra si ya no esta en el conjunto nuevo y es de una
// carpeta de AnyLink. keepName: firmware que el usuario nombra en dongle.ini.
inline bool Set_IsStale(const RecordFile& old, const SetRecord& now, bool (*keepName)(const char* leaf, void* user), void* user) {
    if (strstr(old.path, "..") || Set_IsUserFile(old.path)) return false;
    if (!Set_Under(old.path, SET_APPS) && !Set_Under(old.path, SET_MANAGER)) return false;
    for (int i = 0; i < now.count; ++i) if (Set_SameText(now.file[i].path, old.path)) return false;
    const char* leaf = strrchr(old.path, '\\') + 1;
    return !(keepName && keepName(leaf, user));
}

// Lista de items que crece. Los strings de SetItem son grandes: va en el monticulo.
struct SetBuilder {
    SetItem* item;
    int      count, cap;
    bool     failed;
};

inline void SetBuilder_Init(SetBuilder& b) { b.item = NULL; b.count = b.cap = 0; b.failed = false; }
inline void SetBuilder_Free(SetBuilder& b) { free(b.item); SetBuilder_Init(b); }

inline SetItem* SetBuilder_Add(SetBuilder& b, SetKind kind, const char* path, const char* src, const char* sha,
                               unsigned long size, bool move) {
    for (int i = 0; i < b.count; ++i) {
        // Dos veces el mismo destino: valdria el ultimo segun el orden. No se acepta, salvo
        // varios hash para borrar el mismo archivo.
        if (kind != SK_DELETE && b.item[i].kind != SK_DELETE && Set_SameText(b.item[i].path, path)) b.failed = true;
    }
    if (b.count == b.cap) {
        const int cap = b.cap + 64;
        SetItem* grown = static_cast<SetItem*>(realloc(b.item, sizeof(SetItem) * static_cast<size_t>(cap)));
        if (!grown) { b.failed = true; return NULL; }
        b.item = grown;
        b.cap = cap;
    }
    if (strlen(path) >= sizeof(b.item[0].path) || strlen(src) >= sizeof(b.item[0].src) || strlen(sha) > 64u) {
        b.failed = true;
        return NULL;
    }
    SetItem* it = &b.item[b.count++];
    memset(it, 0, sizeof(*it));
    strcpy(it->path, path);
    strcpy(it->src, src);
    strcpy(it->sha, sha);
    it->size = size;
    it->kind = static_cast<unsigned char>(kind);
    it->moveSrc = move;
    return it;
}

// Nombre dentro de un paquete -> ruta en la unidad. false: no es de este paquete.
inline bool Set_PackPath(int role, const char* name, char out[160]) {
    const size_t n = strlen(name);
    if (n == 0u || n > 90u || strstr(name, "..") || name[0] == '/' || name[n - 1u] == '/') return false;
    int slashes = 0;
    size_t part = 0u;
    for (size_t i = 0u; i < n; ++i) {
        const char c = name[i];
        if (c == '/') {
            if (++slashes > 1 || role != UR_LICENSES) return false;
            part = 0u;
            continue;
        }
        if (++part > kFatxNameMax) return false;
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              c == '.' || c == '_' || c == '-')) return false;
    }
    const char* dir = NULL;
    if (role == UR_FIRMWARE) {
        const char* const kExt[] = { ".bin", ".hcd", ".sfi", ".ddc", ".bseq" };
        const char* dot = strrchr(name, '.');
        for (int i = 0; dot && i < 5; ++i) if (Set_SameText(dot, kExt[i])) dir = SET_APPS "\\firmware\\";
        if (Set_IsUserFile(name)) return false;          // xone_dongle*, FW_ACC*
    } else if (role == UR_LICENSES) {
        dir = SET_APPS "\\licenses\\";
    } else if (role == UR_ASSETS) {
        if (strcmp(name, "GCFFFF3601.asset") == 0 || strcmp(name, "BKFFFF3601.asset") == 0 ||
            strcmp(name, "GLFFFF3601.asset") == 0 || strcmp(name, "SSFFFF3601.asset") == 0) dir = SET_MANAGER "\\aurora_assets\\";
        else if (strcmp(name, "nxeart") == 0) dir = SET_MANAGER "\\";
        else if (strcmp(name, "xw.presets") == 0 || strcmp(name, "pads.db") == 0) dir = SET_APPS "\\";
    }
    if (!dir || strlen(dir) + n >= 160u) return false;
    strcpy(out, dir);
    strcat(out, name);
    for (char* p = out; *p; ++p) if (*p == '/') *p = '\\';
    return true;
}

// Trabajo que hace el Manager nuevo desde su copia temporal: el que esta abierto no puede
// sustituirse a si mismo. \AnyLink\update\job.txt, con las mismas reglas que los demas.
#define SET_JOB SET_DIR_UPDATE "\\job.txt"
enum { kJobTriesMax = 2 };

struct SetJobInfo {
    char op[12];               // install | goback
    char manager[kSetPathMax]; // destino del Manager
    char staged[kSetPathMax];
    char stagedSha[65];
    char version[32];
    char build[40];
    char fromVersion[32];
    char fromBuild[40];
    char fromVariant[4];
    int  tries;
};

inline bool SetJob_Write(FileTxnFs& fs, const char* root, const SetJobInfo& j, const SetBuilder& b) {
    char path[kSetPathMax];
    char* t = static_cast<char*>(malloc(static_cast<size_t>(b.count) * 600u + 2048u));
    if (!t) return false;
    size_t n = static_cast<size_t>(sprintf(t,
        "op=%s\r\ntries=%d\r\nmanager=%s\r\nstaged=%s\r\nstaged_sha=%s\r\nversion=%s\r\nbuild=%s\r\n"
        "from_version=%s\r\nfrom_build=%s\r\nfrom_variant=%s\r\n",
        j.op, j.tries, j.manager, j.staged, j.stagedSha, j.version, j.build, j.fromVersion, j.fromBuild, j.fromVariant));
    bool ok = true;
    for (int i = 0; ok && i < b.count; ++i) {
        const SetItem& it = b.item[i];
        ok = strlen(it.path) + strlen(it.src) + 90u < static_cast<size_t>(kSetLineMax);
        if (ok) n += static_cast<size_t>(sprintf(t + n, "i=%d|%d|%lu|%s|%s|%s\r\n", it.kind, it.moveSrc ? 1 : 0,
                                                 it.size, it.sha, it.src, it.path));
    }
    n += static_cast<size_t>(sprintf(t + n, "end=1\r\n"));
    ok = ok && Set_Join(root, SET_JOB, path, sizeof(path)) && FileTxn_WriteConfig(fs, path, t, n);
    free(t);
    return ok;
}

inline bool SetJob_Read(const char* root, SetJobInfo& j, SetBuilder& b) {
    char path[kSetPathMax], line[kSetLineMax], tries[8];
    memset(&j, 0, sizeof(j));
    if (!Set_Join(root, SET_JOB, path, sizeof(path)) || !Set_Value(path, "op", j.op, sizeof(j.op)) ||
        !Set_Value(path, "tries", tries, sizeof(tries)) || !Set_Value(path, "manager", j.manager, sizeof(j.manager)) ||
        !Set_Value(path, "staged", j.staged, sizeof(j.staged)) ||
        !Set_Value(path, "staged_sha", j.stagedSha, sizeof(j.stagedSha)) || strlen(j.stagedSha) != 64u) return false;
    j.tries = atoi(tries);
    Set_Value(path, "version", j.version, sizeof(j.version));
    Set_Value(path, "build", j.build, sizeof(j.build));
    Set_Value(path, "from_version", j.fromVersion, sizeof(j.fromVersion));
    Set_Value(path, "from_build", j.fromBuild, sizeof(j.fromBuild));
    Set_Value(path, "from_variant", j.fromVariant, sizeof(j.fromVariant));
    FILE* f = Set_Open(path);
    if (!f) return false;
    bool ok = true;
    while (ok && Set_Line(f, line)) {
        if (line[0] != 'i' || line[1] != '=') continue;
        char* part[6];
        int n = 0;
        part[n++] = line + 2;
        for (char* p = line + 2; *p && n < 6; ++p) if (*p == '|') { *p = '\0'; part[n++] = p + 1; }
        const int kind = atoi(part[0]);
        ok = n == 6 && kind >= SK_DATA && kind <= SK_DELETE &&
             SetBuilder_Add(b, static_cast<SetKind>(kind), part[5], part[4], part[3], strtoul(part[2], NULL, 10),
                            part[1][0] == '1') != NULL;
    }
    fclose(f);
    return ok && !b.failed;
}
