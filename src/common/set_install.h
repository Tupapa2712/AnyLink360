// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Instalacion de un conjunto entero de archivos: o quedan todos los nuevos o todos los de
// antes. Cabecera pura; el instalador de PC sigue los mismos pasos (installer\src\SetInstaller.cs)
// y los mismos archivos, asi que cada uno puede deshacer lo que hizo el otro.
//
//  1. Se comprueba cada archivo de origen (tamano y SHA-256) y el sitio libre.
//  2. Copia de lo que va a cambiar, comprobada, en \AnyLink\backup\<version>.
//  3. Los nuevos se dejan al lado como .new y se comprueban.
//  4. Diario "apply": desde aqui un corte se deshace solo.
//  5. Se cambian los nombres: datos, Manager, plugin y, el ultimo, el ini que lo carga.
//  6. Se vuelve a leer todo. Diario "clean": la version nueva es la buena.
//  7. Solo entonces se borra lo que sobra, y las copias de mas.

#include "set_rollback.h"
#include "update_manifest.h"

enum SetKind { SK_DATA = 0, SK_MANAGER, SK_PLUGIN, SK_LOADER, SK_KEEP, SK_DELETE };

struct SetItem {
    char          path[200];     // ver set_rollback.h
    char          src[kSetPathMax];
    char          sha[65];       // SK_DELETE: vacio = vale cualquiera
    unsigned long size;
    unsigned char kind;
    bool          moveSrc;       // el origen es nuestro y esta en la misma unidad
    // Los rellena Set_Install:
    bool          change;
    bool          had;
    FileDigest    prev;
};

class SetFs : public FileTxnFs {
public:
    virtual bool MakeDir(const char* path) = 0;                       // true si ya existe
    virtual bool RemoveDir(const char* path) = 0;
    virtual bool Sha256(const char* path, char hex[65]) = 0;
    virtual bool FreeKb(const char* path, unsigned long& kb) = 0;     // false = no se sabe
};

enum SetResult {
    SETR_OK = 0,
    SETR_NOTHING,         // ya estaba todo igual
    SETR_SOURCE,          // un origen no coincide con el manifiesto; no se toco nada
    SETR_SPACE,           // no cabe; no se toco nada
    SETR_BACKUP,          // no se pudo hacer la copia; no se toco nada
    SETR_STAGE,           // no se pudieron dejar los nuevos; no se toco nada
    SETR_ROLLED_BACK,     // fallo a medias y se restauro lo anterior
    SETR_ROLLBACK_FAILED  // fallo y falta restaurar: se reintenta al abrir el Manager o arrancar
};

struct SetPlan {
    SetItem*    item;
    int         count;
    const char* root;            // "Hdd1:"
    char        backup[kSetNameMax];   // lo rellena Set_Install si llega a hacerla
    char        failed[200];     // ruta en la que fallo
    char        fromVersion[32]; // lo instalado ahora ("" = nada)
    char        fromBuild[40];
    char        fromVariant[4];
    char        build[40];       // lo que se instala
    void      (*progress)(int done, int total, void* user);
    void*       user;
};

inline bool Set_MakeParents(SetFs& fs, const char* path) {
    char dir[kSetPathMax];
    const size_t n = strlen(path);
    if (n >= sizeof(dir)) return false;
    memcpy(dir, path, n + 1u);
    for (size_t i = 1u; i < n; ++i) {
        if (dir[i] != '\\' || dir[i - 1u] == ':' || dir[i - 1u] == '\\') continue;
        dir[i] = '\0';
        const bool ok = fs.MakeDir(dir);
        dir[i] = '\\';
        if (!ok) return false;
    }
    return true;
}

inline void Set_Tick(SetPlan& p, int done) {
    if (p.progress) p.progress(done, p.count * 4, p.user);
}

// version_AAAAMMDD-HHMM; el '+' de build_id no vale en FATX.
inline void Set_BackupName(const char* version, const char* build, int tryNo, char out[kSetNameMax]) {
    size_t n = 0u;
    const char* const parts[2] = { version[0] ? version : "0", build };
    for (int k = 0; k < 2; ++k) {
        size_t taken = 0u;
        for (const char* c = parts[k]; *c && *c != '+' && taken < (k ? 13u : 18u); ++c, ++taken) {
            const bool ok = (*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
                            *c == '.' || *c == '-';
            out[n++] = ok ? *c : '_';
        }
        if (k == 0) out[n++] = '_';
    }
    if (tryNo > 0) { out[n++] = '_'; out[n++] = static_cast<char>('0' + tryNo); }
    out[n] = '\0';
}

static const int kSetBackupsKept = 2;
static const int kSetListMax = 8;
struct SetBackupList { char name[kSetListMax][kSetNameMax]; int count; };

inline void Set_ReadList(const char* root, SetBackupList& l) {
    char path[kSetPathMax], line[kSetLineMax], index[kSetPathMax];
    l.count = 0;
    FILE* f = Set_Join(root, SET_BACKUP_LIST, path, sizeof(path)) ? Set_Open(path) : NULL;
    if (!f) return;
    while (l.count < kSetListMax && Set_Line(f, line)) {
        if (strncmp(line, "b=", 2u) != 0 || strlen(line + 2) >= static_cast<size_t>(kSetNameMax)) continue;
        if (!Set_BackupFile(root, line + 2, "index.txt", index, sizeof(index))) continue;
        FILE* g = Set_Open(index);
        if (!g) continue;                       // borrada o a medias
        fclose(g);
        strcpy(l.name[l.count++], line + 2);
    }
    fclose(f);
}

inline bool Set_WriteList(FileTxnFs& fs, const char* root, const SetBackupList& l) {
    char path[kSetPathMax], text[kSetListMax * (kSetNameMax + 4) + 16];
    size_t n = 0u;
    for (int i = 0; i < l.count; ++i) {
        n += static_cast<size_t>(sprintf(text + n, "b=%s\r\n", l.name[i]));
    }
    n += static_cast<size_t>(sprintf(text + n, "end=1\r\n"));
    return Set_Join(root, SET_BACKUP_LIST, path, sizeof(path)) && FileTxn_WriteConfig(fs, path, text, n);
}

// Borra una copia: primero el indice, para que a medio borrar ya no cuente.
inline void Set_DropBackup(SetFs& fs, const char* root, const char* name) {
    char index[kSetPathMax], file[kSetPathMax], leaf[8];
    if (!Set_BackupFile(root, name, "index.txt", index, sizeof(index))) return;
    Set_Forget(fs, index);
    for (int i = 0; i < 1000; ++i) {
        sprintf(leaf, "%03d", i);
        if (!Set_BackupFile(root, name, leaf, file, sizeof(file)) || !fs.Exists(file)) break;
        fs.Remove(file);
    }
    if (Set_BackupFile(root, name, "", file, sizeof(file))) {
        file[strlen(file) - 1u] = '\0';
        fs.RemoveDir(file);
    }
}

inline bool Set_BackupValue(const char* root, const char* name, const char* key, char* out, size_t cap) {
    char index[kSetPathMax];
    out[0] = '\0';
    return Set_BackupFile(root, name, "index.txt", index, sizeof(index)) && Set_Value(index, key, out, cap);
}

// Pone name la primera y deja las de las dos ultimas compilaciones distintas de la instalada.
// Las de la misma (reparar, completar) no cuentan: hacen falta para deshacer en orden.
inline void Set_KeepBackup(SetFs& fs, const char* root, const char* name, const char* installedBuild) {
    SetBackupList l, out;
    Set_ReadList(root, l);
    out.count = 0;
    int others = 0;
    char last[40] = "";
    for (int i = -1; i < l.count; ++i) {
        const char* one = i < 0 ? name : l.name[i];
        char build[40];
        if (!one[0] || (i >= 0 && strcmp(one, name) == 0)) continue;
        Set_BackupValue(root, one, "build", build, sizeof(build));
        if (strcmp(build, installedBuild) != 0 && (others == 0 || strcmp(build, last) != 0)) {
            ++others;
            strcpy(last, build);
        }
        if (others <= kSetBackupsKept && out.count < kSetListMax) strcpy(out.name[out.count++], one);
        else Set_DropBackup(fs, root, one);
    }
    Set_WriteList(fs, root, out);
}

// Lo que sobra (del= del indice). Solo si sigue siendo el archivo que se copio.
inline void Set_Clean(SetFs& fs, const char* root, const char* backup) {
    char path[kSetPathMax], line[kSetLineMax], dst[kSetPathMax], side[kSetPathMax + 8];
    FILE* f = Set_BackupFile(root, backup, "index.txt", path, sizeof(path)) ? Set_Open(path) : NULL;
    if (f) {
        FileDigest last;
        last.size = 0ul;
        last.crc = 0u;
        while (Set_Line(f, line)) {
            char leaf[4];
            const char* rel = NULL;
            if (strncmp(line, "had=", 4u) == 0) {
                if (!Set_ParseHad(line + 4, leaf, last, &rel)) break;
            } else if (strncmp(line, "del=", 4u) == 0 && Set_Join(root, line + 4, dst, sizeof(dst))) {
                if (FileTxn_SameDigest(fs, dst, last)) fs.Remove(dst);
            }
            // Restos .old del cambio de nombres.
            if (rel && Set_Join(root, rel, dst, sizeof(dst)) && FileTxn_Sidecar(dst, ".old", side, sizeof(side)) &&
                fs.Exists(dst)) fs.Remove(side);
        }
        fclose(f);
    }
    if (Set_Join(root, SET_JOURNAL, path, sizeof(path))) {
        char build[40];
        Set_Value(path, "build", build, sizeof(build));
        Set_KeepBackup(fs, root, backup, build);
        Set_Forget(fs, path);
    }
}

// Corte mientras se preparaba: fuera los .new y la copia sin usar.
inline void Set_Unprepare(SetFs& fs, const char* root, const char* backup) {
    char path[kSetPathMax], line[kSetLineMax], dst[kSetPathMax], side[kSetPathMax + 8];
    FILE* f = Set_BackupFile(root, backup, "index.txt", path, sizeof(path)) ? Set_Open(path) : NULL;
    while (f && Set_Line(f, line)) {
        char leaf[4];
        FileDigest d;
        const char* rel = strncmp(line, "new=", 4u) == 0 ? line + 4 : NULL;
        if (!rel && strncmp(line, "had=", 4u) != 0 && strncmp(line, "ini=", 4u) != 0) continue;
        if (!rel && !Set_ParseHad(line + 4, leaf, d, &rel)) continue;
        if (Set_Join(root, rel, dst, sizeof(dst)) && FileTxn_Sidecar(dst, ".new", side, sizeof(side))) fs.Remove(side);
    }
    if (f) fclose(f);
    Set_DropBackup(fs, root, backup);
    if (Set_Join(root, SET_JOURNAL, path, sizeof(path))) Set_Forget(fs, path);
}

enum SetRecover { SETV_NOTHING = 0, SETV_FINISHED, SETV_RESTORED, SETV_BROKEN };

// Lo primero antes de instalar nada y al abrir el Manager.
inline SetRecover Set_Recover(SetFs& fs, const char* root) {
    char backup[kSetNameMax];
    const SetState st = Set_ReadState(root, backup, sizeof(backup));
    if (st == SET_NONE) return SETV_NOTHING;
    if (st == SET_CLEAN) { Set_Clean(fs, root, backup); return SETV_FINISHED; }
    if (st == SET_PREPARE) { Set_Unprepare(fs, root, backup); return SETV_NOTHING; }
    return Set_Rollback(fs, root, backup) == RB_OK ? SETV_RESTORED : SETV_BROKEN;
}

// La copia a la que se volveria: la mas reciente de otra compilacion. false si no hay.
inline bool Set_Previous(const char* root, const char* installedBuild, char name[kSetNameMax]) {
    SetBackupList l;
    Set_ReadList(root, l);
    for (int i = 0; i < l.count; ++i) {
        char build[40], version[32];
        Set_BackupValue(root, l.name[i], "build", build, sizeof(build));
        Set_BackupValue(root, l.name[i], "version", version, sizeof(version));
        if (!version[0] || strcmp(build, installedBuild) == 0) continue;   // sin version: no habia nada
        strcpy(name, l.name[i]);
        return true;
    }
    return false;
}

// "Volver a la version anterior": deshace en orden hasta esa copia, incluida.
// what: SETI_*, lo que se hizo con los ini que el usuario cambio despues de instalar.
inline RollbackResult Set_GoBack(SetFs& fs, const char* root, const char* installedBuild, int& what) {
    char target[kSetNameMax];
    what = 0;
    if (!Set_Previous(root, installedBuild, target)) return RB_NO_BACKUP;
    SetBackupList l;
    Set_ReadList(root, l);
    for (int i = 0; i < l.count; ++i) {
        if (Set_DriveAway(fs, root, l.name[i])) return RB_DRIVE;
        if (strcmp(l.name[i], target) == 0) break;
    }
    char* mem = static_cast<char*>(malloc(kSetKeepMem));
    RollbackResult r = mem ? RB_OK : RB_FAILED;
    for (int i = 0; r == RB_OK && i < l.count; ++i) {
        if (!Set_RollbackPass(fs, root, l.name[i], 0)) { r = RB_DAMAGED; break; }
        r = Set_BeginRollback(fs, root, l.name[i], installedBuild, mem, what) ? Set_Rollback(fs, root, l.name[i]) : RB_FAILED;
        if (r != RB_OK) break;
        Set_DropBackup(fs, root, l.name[i]);
        if (strcmp(l.name[i], target) == 0) break;
    }
    free(mem);
    if (r != RB_OK) return r;
    Set_ReadList(root, l);
    Set_WriteList(fs, root, l);
    return RB_OK;
}

inline bool Set_Fail(SetPlan& p, const char* path) {
    strncpy(p.failed, path, sizeof(p.failed) - 1u);
    p.failed[sizeof(p.failed) - 1u] = '\0';
    return false;
}

inline bool Set_SameSha(SetFs& fs, const char* path, const char* sha) {
    char got[65];
    return fs.Sha256(path, got) && strcmp(got, sha) == 0;
}

inline SetResult Set_Check(SetFs& fs, SetPlan& p) {
    char dst[kSetPathMax];
    unsigned long needKb = 256ul;
    bool any = false;
    for (int i = 0; i < p.count; ++i) {
        SetItem& it = p.item[i];
        Set_Tick(p, i);
        it.change = it.had = false;
        if (!Set_Join(p.root, it.path, dst, sizeof(dst))) { Set_Fail(p, it.path); return SETR_SOURCE; }
        if (it.kind < SK_KEEP) {
            FileDigest d;
            if (!fs.Digest(it.src, d) || d.size != it.size || it.size == 0ul || !Set_SameSha(fs, it.src, it.sha)) {
                Set_Fail(p, it.path);
                return SETR_SOURCE;
            }
        }
        FileTxn_Recover(fs, dst);
        it.had = fs.Exists(dst);
        if (it.had) {
            if (!fs.Digest(dst, it.prev)) { Set_Fail(p, it.path); return SETR_BACKUP; }
            if (it.prev.size == 0ul) it.had = false;      // vacio: como si no estuviera
        }
        if (it.kind == SK_KEEP) it.change = it.had;
        else if (it.kind == SK_DELETE) it.change = it.had && (!it.sha[0] || Set_SameSha(fs, dst, it.sha));
        else it.change = !(it.had && it.prev.size == it.size && Set_SameSha(fs, dst, it.sha));
        if (!it.change) continue;
        if (it.kind != SK_KEEP) any = true;
        if (it.had) needKb += it.prev.size / 1024ul + 32ul;
        if (it.kind < SK_KEEP && !it.moveSrc) needKb += it.size / 1024ul + 32ul;
    }
    unsigned long freeKb = 0ul;
    if (any && fs.FreeKb(p.root, freeKb) && freeKb < needKb) return SETR_SPACE;
    return any ? SETR_OK : SETR_NOTHING;
}

inline bool Set_MakeBackup(SetFs& fs, SetPlan& p) {
    char file[kSetPathMax], src[kSetPathMax], leaf[8];
    for (int t = 0; t < 10; ++t) {
        Set_BackupName(p.fromVersion, p.fromBuild, t, p.backup);
        if (!Set_BackupFile(p.root, p.backup, "index.txt", file, sizeof(file))) return Set_Fail(p, p.backup);
        FILE* f = Set_Open(file);
        if (!f) break;                          // libre, o una copia a medias
        fclose(f);
        if (t == 9) { p.backup[0] = '\0'; return Set_Fail(p, SET_DIR_BACKUP); }
    }
    if (!Set_MakeParents(fs, file)) return Set_Fail(p, SET_DIR_BACKUP);
    if (!Set_Join(p.root, SET_JOURNAL, src, sizeof(src)) || !Set_MakeParents(fs, src) ||
        !Set_WriteJournal(fs, p.root, "prepare", p.backup, p.build)) return Set_Fail(p, SET_JOURNAL);
    Set_Forget(fs, file);
    const size_t cap = static_cast<size_t>(p.count) * 2u * kSetPathMax + 256u;
    char* text = static_cast<char*>(malloc(cap));
    if (!text) return Set_Fail(p, "memoria");
    size_t n = static_cast<size_t>(sprintf(text, "version=%s\r\nbuild=%s\r\nvariant=%s\r\n",
                                           p.fromVersion, p.fromBuild, p.fromVariant));
    bool ok = true;
    int number = 0;
    for (int i = 0; ok && i < p.count; ++i) {
        const SetItem& it = p.item[i];
        Set_Tick(p, p.count + i);
        if (!it.change) continue;
        if (it.kind == SK_LOADER) {
            FileDigest d;
            if (!fs.Digest(it.src, d)) { ok = Set_Fail(p, it.path); break; }
            n += static_cast<size_t>(sprintf(text + n, "put=000|%lu|%08x|%s\r\n", d.size, d.crc, it.path));
        }
        if (!it.had) {
            n += static_cast<size_t>(sprintf(text + n, "new=%s\r\n", it.path));
            continue;
        }
        sprintf(leaf, "%03d", number++);
        ok = number < 1000 && Set_Join(p.root, it.path, src, sizeof(src)) &&
             Set_BackupFile(p.root, p.backup, leaf, file, sizeof(file)) &&
             fs.Copy(src, file) && FileTxn_SameDigest(fs, file, it.prev);
        if (!ok) { Set_Fail(p, it.path); break; }
        n += static_cast<size_t>(sprintf(text + n, "%s=%s|%lu|%08x|%s\r\n",
            it.kind == SK_LOADER ? "ini" : it.kind == SK_KEEP ? "keep" : "had",
            leaf, it.prev.size, it.prev.crc, it.path));
        if (it.kind == SK_DELETE) n += static_cast<size_t>(sprintf(text + n, "del=%s\r\n", it.path));
    }
    if (ok) {
        n += static_cast<size_t>(sprintf(text + n, "end=1\r\n"));
        ok = Set_BackupFile(p.root, p.backup, "index.txt", file, sizeof(file)) &&
             FileTxn_WriteConfig(fs, file, text, n);
        if (!ok) Set_Fail(p, "index.txt");
    }
    free(text);
    return ok;
}

inline bool Set_Stage(SetFs& fs, SetPlan& p) {
    char dst[kSetPathMax], side[kSetPathMax + 8];
    for (int i = 0; i < p.count; ++i) {
        const SetItem& it = p.item[i];
        Set_Tick(p, p.count * 2 + i);
        if (!it.change || it.kind >= SK_KEEP) continue;
        if (!Set_Join(p.root, it.path, dst, sizeof(dst)) || !FileTxn_Sidecar(dst, ".new", side, sizeof(side)) ||
            !Set_MakeParents(fs, dst)) return Set_Fail(p, it.path);
        fs.Remove(side);
        if (!(it.moveSrc && fs.Rename(it.src, side)) && !fs.Copy(it.src, side)) return Set_Fail(p, it.path);
        if (!Set_SameSha(fs, side, it.sha)) return Set_Fail(p, it.path);
    }
    return true;
}

inline void Set_DropStage(SetFs& fs, const SetPlan& p) {
    char dst[kSetPathMax], side[kSetPathMax + 8];
    for (int i = 0; i < p.count; ++i) {
        const SetItem& it = p.item[i];
        if (it.change && it.kind < SK_KEEP && Set_Join(p.root, it.path, dst, sizeof(dst)) &&
            FileTxn_Sidecar(dst, ".new", side, sizeof(side))) fs.Remove(side);
    }
}

inline bool Set_Swap(SetFs& fs, const SetPlan& p, const SetItem& it) {
    char dst[kSetPathMax], fresh[kSetPathMax + 8], old[kSetPathMax + 8];
    if (!Set_Join(p.root, it.path, dst, sizeof(dst)) || !FileTxn_Sidecar(dst, ".new", fresh, sizeof(fresh)) ||
        !FileTxn_Sidecar(dst, ".old", old, sizeof(old))) return false;
    fs.Remove(old);
    if (fs.Exists(dst) && !fs.Rename(dst, old)) {
        // Un .xex en uso puede no dejar que le cambien el nombre: se borra o se escribe encima,
        // que la copia ya esta hecha y el diario la restaura. El ini nunca: a medias afectaria
        // a toda la consola.
        if (it.kind == SK_LOADER) return false;
        if (fs.Remove(dst)) return fs.Rename(fresh, dst);
        if (!fs.Copy(fresh, dst)) return false;
        fs.Remove(fresh);
        return true;
    }
    if (!fs.Rename(fresh, dst)) return false;
    fs.Remove(old);
    return true;
}

inline bool Set_Commit(SetFs& fs, SetPlan& p) {
    char dst[kSetPathMax], text[160];
    // El orden es el de SetKind: el ini que carga el plugin va cuando su .xex ya esta puesto.
    for (int kind = SK_DATA; kind <= SK_LOADER; ++kind) {
        for (int i = 0; i < p.count; ++i) {
            const SetItem& it = p.item[i];
            if (!it.change || it.kind != kind) continue;
            Set_Tick(p, p.count * 3 + i);
            if (!Set_Swap(fs, p, it) || !Set_Join(p.root, it.path, dst, sizeof(dst)) ||
                !Set_SameSha(fs, dst, it.sha)) return Set_Fail(p, it.path);
        }
    }
    for (int i = 0; i < p.count; ++i) {
        const SetItem& it = p.item[i];
        if (it.kind < SK_KEEP && (!Set_Join(p.root, it.path, dst, sizeof(dst)) || !Set_SameSha(fs, dst, it.sha))) {
            return Set_Fail(p, it.path);
        }
    }
    // Solo hay a que volver si ya habia un plugin y cambia.
    bool guard = false;
    for (int i = 0; i < p.count; ++i) {
        if (p.item[i].kind == SK_PLUGIN && p.item[i].change && p.item[i].had) guard = true;
    }
    if (!Set_Join(p.root, SET_PENDING, dst, sizeof(dst))) return Set_Fail(p, SET_PENDING);
    if (guard) {
        sprintf(text, "build=%s\r\nbackup=%s\r\nend=1\r\n", p.build, p.backup);
        if (!FileTxn_WriteConfig(fs, dst, text, strlen(text))) return Set_Fail(p, SET_PENDING);
    }
    if (!Set_WriteJournal(fs, p.root, "clean", p.backup, p.build)) return Set_Fail(p, SET_JOURNAL);
    return true;
}

// El que llama ya paso por Set_Recover.
inline SetResult Set_Install(SetFs& fs, SetPlan& p) {
    p.failed[0] = p.backup[0] = '\0';
    const SetResult ck = Set_Check(fs, p);
    if (ck != SETR_OK) return ck;
    const bool saved = Set_MakeBackup(fs, p);
    if (!saved || !Set_Stage(fs, p) || !Set_WriteJournal(fs, p.root, "apply", p.backup, p.build)) {
        if (saved && !p.failed[0]) Set_Fail(p, SET_JOURNAL);
        Set_DropStage(fs, p);
        if (p.backup[0]) Set_Unprepare(fs, p.root, p.backup);
        return saved ? SETR_STAGE : SETR_BACKUP;
    }
    if (!Set_Commit(fs, p)) {
        char name[kSetNameMax];
        // Si lo que fallo fue anotar "clean", puede haber quedado anotado: entonces vale.
        if (Set_ReadState(p.root, name, sizeof(name)) != SET_CLEAN) {
            Set_WriteJournal(fs, p.root, "rollback", p.backup, p.build);
            if (Set_Rollback(fs, p.root, p.backup) != RB_OK) return SETR_ROLLBACK_FAILED;
            Set_DropBackup(fs, p.root, p.backup);
            return SETR_ROLLED_BACK;
        }
    }
    Set_Clean(fs, p.root, p.backup);
    return SETR_OK;
}
