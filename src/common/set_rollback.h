// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Vuelta atras de una actualizacion. La comparten el plugin (al arrancar), el Manager y las
// pruebas; el instalador de PC escribe y lee los mismos archivos. Sin XTL y sin SHA: aqui
// basta el tamano y el CRC que se anotaron al hacer la copia.
//
// Todo va en la unidad donde esta Apps\AnyLink 360:
//   \AnyLink\update\journal.txt      existe solo mientras una instalacion no ha terminado
//       state=prepare                -> aun no se toco nada; el Manager quita los temporales
//       state=apply|rollback         -> deshacer con la copia "backup"
//       state=clean                  -> la version nueva ya esta comprobada; falta limpiar
//   \AnyLink\update\pending.txt      version nueva que aun no ha completado un arranque
//   \AnyLink\backup\<copia>\index.txt + 000, 001...
//       had=NNN|tamano|crc|ruta      archivo que habia; ini= igual, para el que carga el plugin
//       new=ruta                     archivo que no existia
//       put=000|tamano|crc|ruta      como dejo la instalacion el ini de la linea siguiente
//   En el diario de una vuelta atras, own=NNN|tamano|crc|ruta: el usuario cambio ese ini
//   despues de instalar, y debe quedar como el NNN de la copia, no como estaba antes.
//   \AnyLink\backup\list.txt         copias, la mas reciente primero
// Todos acaban en end=1: sin esa linea el archivo no vale. Las rutas que empiezan por '\' son
// de esa misma unidad; las demas llevan la suya.

#include "../file_txn.h"
#include "../launch_ini_editor.h"
#include <stdlib.h>

#define SET_DIR_UPDATE  "\\AnyLink\\update"
#define SET_DIR_BACKUP  "\\AnyLink\\backup"
#define SET_JOURNAL     SET_DIR_UPDATE "\\journal.txt"
#define SET_PENDING     SET_DIR_UPDATE "\\pending.txt"
#define SET_BACKUP_LIST SET_DIR_BACKUP "\\list.txt"

enum { kSetPathMax = 260, kSetLineMax = 320, kSetNameMax = 40 };

enum SetState { SET_NONE = 0, SET_PREPARE, SET_APPLY, SET_ROLLBACK, SET_CLEAN };

enum RollbackResult {
    RB_OK = 0,
    RB_NO_BACKUP,      // no hay copia o su indice no esta completo; no se toco nada
    RB_DAMAGED,        // la copia no esta integra; no se toco nada
    RB_FAILED,         // no se pudo restaurar todo; el diario sigue y se reintenta
    RB_DRIVE           // falta una unidad que usaba esa instalacion; no se toco nada
};

// Que se hizo con los ini que el usuario cambio despues de instalar.
enum { SETI_KEPT = 1, SETI_POINTED = 2, SETI_SAVED = 4 };   // se quedan; con la linea de AnyLink cambiada; en .bak

enum { kSetOwnMax = 4, kSetOwnLine = 232, kSetIniMax = 16384, kSetKeepMem = kSetIniMax * 3 + 512 };

inline bool Set_Join(const char* root, const char* path, char* out, size_t cap) {
    const size_t a = path[0] == '\\' ? strlen(root) : 0u;
    const size_t b = strlen(path);
    if (b == 0u || a + b + 1u > cap || strstr(path, "..")) return false;
    memcpy(out, root, a);
    memcpy(out + a, path, b + 1u);
    return true;
}

// Una linea sin salto; false al final o si no cabe (un archivo asi no es nuestro).
inline bool Set_Line(FILE* f, char* line) {
    if (!fgets(line, kSetLineMax, f)) return false;
    size_t n = strlen(line);
    if (n == static_cast<size_t>(kSetLineMax) - 1u) return false;
    while (n > 0u && (line[n - 1u] == '\n' || line[n - 1u] == '\r')) line[--n] = '\0';
    return true;
}

// Abre path, o su .new si un corte pillo el cambio de nombre. Solo si acaba en end=1.
inline FILE* Set_Open(const char* path) {
    char alt[kSetPathMax + 8];
    for (int i = 0; i < 2; ++i) {
        if (i == 1 && !FileTxn_Sidecar(path, ".new", alt, sizeof(alt))) return NULL;
        FILE* f = fopen(i == 0 ? path : alt, "rb");
        if (!f) continue;
        char line[kSetLineMax];
        bool whole = false;
        while (Set_Line(f, line)) whole = strcmp(line, "end=1") == 0;
        if (whole && fseek(f, 0L, SEEK_SET) == 0) return f;
        fclose(f);
    }
    return NULL;
}

inline bool Set_Value(const char* path, const char* key, char* out, size_t cap) {
    out[0] = '\0';
    FILE* f = Set_Open(path);
    if (!f) return false;
    char line[kSetLineMax];
    const size_t k = strlen(key);
    bool found = false;
    while (!found && Set_Line(f, line)) {
        if (strncmp(line, key, k) != 0 || line[k] != '=' || strlen(line + k + 1u) >= cap) continue;
        strcpy(out, line + k + 1u);
        found = true;
    }
    fclose(f);
    return found;
}

inline void Set_Forget(FileTxnFs& fs, const char* path) {
    char alt[kSetPathMax + 8];
    if (FileTxn_Sidecar(path, ".new", alt, sizeof(alt))) fs.Remove(alt);
    fs.Remove(path);
}

inline SetState Set_ReadState(const char* root, char* backup, size_t cap) {
    char path[kSetPathMax], state[16];
    if (!Set_Join(root, SET_JOURNAL, path, sizeof(path)) || !Set_Value(path, "state", state, sizeof(state)) ||
        !Set_Value(path, "backup", backup, cap)) return SET_NONE;
    return strcmp(state, "clean") == 0 ? SET_CLEAN : strcmp(state, "rollback") == 0 ? SET_ROLLBACK
         : strcmp(state, "apply") == 0 ? SET_APPLY : strcmp(state, "prepare") == 0 ? SET_PREPARE : SET_NONE;
}

inline bool Set_BackupFile(const char* root, const char* backup, const char* leaf, char* out, size_t cap) {
    const char* const parts[5] = { root, SET_DIR_BACKUP "\\", backup, "\\", leaf };
    size_t pos = 0u;
    if (!backup[0] || strpbrk(backup, "\\/:") || strstr(backup, "..")) return false;
    for (int i = 0; i < 5; ++i) {
        const size_t n = strlen(parts[i]);
        if (pos + n + 1u > cap) return false;
        memcpy(out + pos, parts[i], n + 1u);
        pos += n;
    }
    return true;
}

// "NNN|tamano|crc|ruta"
inline bool Set_ParseHad(const char* v, char leaf[4], FileDigest& d, const char** path) {
    char* end = NULL;
    if (strlen(v) < 8u || v[3] != '|') return false;
    memcpy(leaf, v, 3u);
    leaf[3] = '\0';
    d.size = strtoul(v + 4, &end, 10);
    if (!end || *end != '|') return false;
    d.crc = static_cast<unsigned int>(strtoul(end + 1, &end, 16));
    if (!end || *end != '|' || !end[1]) return false;
    *path = end + 1;
    return true;
}

// Lineas own= del diario.
struct SetOwn { int count; char line[kSetOwnMax][kSetOwnLine]; };

inline void Set_ReadOwn(const char* root, SetOwn& o) {
    char path[kSetPathMax], line[kSetLineMax];
    o.count = 0;
    FILE* f = Set_Join(root, SET_JOURNAL, path, sizeof(path)) ? Set_Open(path) : NULL;
    if (!f) return;
    while (o.count < kSetOwnMax && Set_Line(f, line)) {
        if (strncmp(line, "own=", 4u) == 0 && strlen(line + 4) < static_cast<size_t>(kSetOwnLine)) {
            strcpy(o.line[o.count++], line + 4);
        }
    }
    fclose(f);
}

// Ruta de un valor del indice: lo que va tras el ultimo '|', o todo.
inline const char* Set_PathOf(const char* v) {
    const char* const bar = strrchr(v, '|');
    return bar ? bar + 1 : v;
}

inline bool Set_Away(FileTxnFs& fs, const char* rel, const char* full) {
    return rel[0] != '\\' && !fs.Mounted(full);
}

// Una pasada por el indice. pass 0: comprobar; 1: archivos; 2: ini que carga el plugin;
// 3: quitar lo que no existia; 4: comprobar que todo quedo como estaba.
inline bool Set_RollbackPass(FileTxnFs& fs, const char* root, const char* backup, int pass) {
    char path[kSetPathMax], src[kSetPathMax], dst[kSetPathMax], side[kSetPathMax + 8];
    char line[kSetLineMax];
    if (!Set_BackupFile(root, backup, "index.txt", path, sizeof(path))) return false;
    FILE* f = Set_Open(path);
    if (!f) return false;
    SetOwn own;
    Set_ReadOwn(root, own);
    bool ok = true, away = false;
    while (Set_Line(f, line)) {
        const bool had = strncmp(line, "had=", 4u) == 0;
        bool ini = strncmp(line, "ini=", 4u) == 0;
        bool fresh = strncmp(line, "new=", 4u) == 0;
        const char* v = line + 4;
        for (int i = 0; (ini || fresh) && i < own.count; ++i) {
            if (strcmp(Set_PathOf(own.line[i]), Set_PathOf(v)) != 0) continue;
            v = own.line[i];
            ini = true;
            fresh = false;
            break;
        }
        if (had || ini) {
            char leaf[4];
            FileDigest d;
            const char* rel = NULL;
            if ((pass == 1 && ini) || (pass == 2 && had) || pass == 3) continue;
            if (!Set_ParseHad(v, leaf, d, &rel) || !Set_Join(root, rel, dst, sizeof(dst)) ||
                !Set_BackupFile(root, backup, leaf, src, sizeof(src))) { ok = false; break; }
            if (pass == 1 || pass == 2) {
                if (Set_Away(fs, rel, dst)) { away = true; continue; }
                FileTxn_Recover(fs, dst);
                if (FileTxn_Sidecar(dst, ".new", side, sizeof(side))) fs.Remove(side);
            }
            if (FileTxn_SameDigest(fs, dst, d)) continue;
            if (pass == 0) ok = FileTxn_SameDigest(fs, src, d);
            else if (pass == 4) ok = false;
            else ok = FileTxn_Replace(fs, src, dst, false) == TXN_OK;
        } else if (fresh && pass >= 3) {
            if (!Set_Join(root, v, dst, sizeof(dst))) { ok = false; break; }
            if (pass == 3) {
                Set_Forget(fs, dst);
                if (FileTxn_Sidecar(dst, ".old", side, sizeof(side))) fs.Remove(side);
            } else if (fs.Exists(dst)) {
                ok = false;
            }
        }
        if (!ok) break;
    }
    fclose(f);
    return ok && !away;
}

// Falta alguna unidad de las que nombra la copia.
inline bool Set_DriveAway(FileTxnFs& fs, const char* root, const char* backup) {
    char path[kSetPathMax], line[kSetLineMax];
    FILE* f = Set_BackupFile(root, backup, "index.txt", path, sizeof(path)) ? Set_Open(path) : NULL;
    bool away = false;
    while (f && !away && Set_Line(f, line)) {
        if (strncmp(line, "had=", 4u) != 0 && strncmp(line, "ini=", 4u) != 0 && strncmp(line, "new=", 4u) != 0) continue;
        const char* const rel = Set_PathOf(line + 4);
        away = Set_Away(fs, rel, rel);
    }
    if (f) fclose(f);
    return away;
}

// Se puede cortar y repetir en cualquier punto.
inline RollbackResult Set_Rollback(FileTxnFs& fs, const char* root, const char* backup) {
    char path[kSetPathMax];
    if (!Set_BackupFile(root, backup, "index.txt", path, sizeof(path))) return RB_NO_BACKUP;
    FILE* f = Set_Open(path);
    if (!f) return RB_NO_BACKUP;
    fclose(f);
    if (!Set_RollbackPass(fs, root, backup, 0)) return RB_DAMAGED;
    for (int pass = 1; pass <= 4; ++pass) {
        // Con una unidad quitada sus archivos parecen borrados: se termina cuando vuelva.
        if (pass == 3 && Set_DriveAway(fs, root, backup)) return RB_FAILED;
        if (!Set_RollbackPass(fs, root, backup, pass)) return RB_FAILED;
    }
    if (Set_Join(root, SET_PENDING, path, sizeof(path))) Set_Forget(fs, path);
    if (Set_Join(root, SET_JOURNAL, path, sizeof(path))) {
        Set_Forget(fs, path);
        if (fs.Exists(path)) return RB_FAILED;
    }
    return RB_OK;
}

// build: la compilacion que se instala. own: lineas own= ya escritas.
inline bool Set_WriteJournal(FileTxnFs& fs, const char* root, const char* state, const char* backup,
                             const char* build, const char* own = "") {
    char path[kSetPathMax], text[160 + kSetOwnMax * kSetOwnLine];
    if (!Set_Join(root, SET_JOURNAL, path, sizeof(path)) || strlen(backup) >= static_cast<size_t>(kSetNameMax) ||
        strlen(build) >= 40u || strlen(own) >= static_cast<size_t>(kSetOwnMax * kSetOwnLine)) return false;
    strcpy(text, "state=");
    strcat(text, state);
    strcat(text, "\r\nbackup=");
    strcat(text, backup);
    strcat(text, "\r\nbuild=");
    strcat(text, build);
    strcat(text, "\r\n");
    strcat(text, own);
    strcat(text, "end=1\r\n");
    return FileTxn_WriteConfig(fs, path, text, strlen(text));
}

// Si la vuelta atras quita el plugin que carga 'now', la ruta del que vuelve. "" = no hace falta
// o no se sabe.
inline void Set_OldPlugin(const char* index, const char* now, char* out, size_t cap) {
    char line[kSetLineMax];
    out[0] = '\0';
    const char* const colon = strchr(now, ':');
    FILE* f = colon ? Set_Open(index) : NULL;
    if (!f) return;
    bool gone = false;
    while (Set_Line(f, line)) {
        const bool fresh = strncmp(line, "new=", 4u) == 0;
        if (!fresh && strncmp(line, "had=", 4u) != 0) continue;
        const char* const rel = Set_PathOf(line + 4);
        if (fresh) {
            if (rel[0] == '\\' && LaunchIni_EqualsNoCase(rel, colon + 1)) gone = true;
        } else if (!out[0] && rel[0] == '\\') {
            const char* const leaf = strrchr(rel, '\\') + 1;
            const size_t n = strlen(leaf), drive = static_cast<size_t>(colon + 1 - now);
            if (n > 4u && LaunchIni_EqualsNoCase(leaf + n - 4u, ".xex") && LaunchIni_IsAnyLinkPlugin(leaf) &&
                !LaunchIni_ContainsNoCase(leaf, "Manager") && !LaunchIni_ContainsNoCase(leaf, "_update") &&
                drive + strlen(rel) < cap) {
                memcpy(out, now, drive);
                strcpy(out + drive, rel);
            }
        }
    }
    fclose(f);
    if (!gone) out[0] = '\0';
}

// Copia aparte del ini del usuario, sin pisar otra anterior.
inline bool Set_SaveIni(FileTxnFs& fs, const char* dst, const FileDigest& now) {
    char side[kSetPathMax + 8], fresh[kSetPathMax + 8], ext[8];
    if (!FileTxn_Sidecar(dst, ".bnw", fresh, sizeof(fresh))) return false;
    for (int i = 1; i < 10; ++i) {
        sprintf(ext, i == 1 ? ".bak" : ".bak%d", i);
        if (!FileTxn_Sidecar(dst, ext, side, sizeof(side))) return false;
        if (FileTxn_SameDigest(fs, side, now)) return true;
        if (fs.Exists(side)) continue;
        fs.Remove(fresh);
        return fs.Copy(dst, fresh) && FileTxn_SameDigest(fs, fresh, now) && fs.Rename(fresh, side);
    }
    return false;
}

// Empieza a deshacer una instalacion que ya habia terminado: los ini que el usuario cambio
// despues no se restauran ni se borran. Si no cargarian el plugin que vuelve se les cambia solo
// la linea de AnyLink; si no se puede, se dejan en .bak y se restaura el de antes. Todo queda
// decidido y anotado antes de tocar nada, y un corte lo termina cualquiera. mem: kSetKeepMem.
// false: no se toco nada.
inline bool Set_BeginRollback(FileTxnFs& fs, const char* root, const char* backup, const char* build,
                              char* mem, int& what) {
    char index[kSetPathMax], line[kSetLineMax], dst[kSetPathMax], file[kSetPathMax], value[kIniValueCap];
    char own[kSetOwnMax * kSetOwnLine], leaf[4];
    char* const now = mem;
    char* const old = mem + kSetIniMax;
    char* const edited = old + kSetIniMax;           // kSetIniMax + 512
    FILE* f = mem && Set_BackupFile(root, backup, "index.txt", index, sizeof(index)) ? Set_Open(index) : NULL;
    if (!f) return false;
    int next = 0, count = 0;
    while (Set_Line(f, line)) {
        if (strncmp(line, "had=", 4u) == 0 || strncmp(line, "ini=", 4u) == 0 || strncmp(line, "keep=", 5u) == 0) ++next;
    }
    bool ok = fseek(f, 0L, SEEK_SET) == 0, put = false;
    FileDigest was, prev, is;
    char putPath[kSetPathMax];
    own[0] = putPath[0] = '\0';
    was.size = 0ul;
    was.crc = 0u;
    while (ok && Set_Line(f, line)) {
        const char* rel = NULL;
        if (strncmp(line, "put=", 4u) == 0) {
            put = Set_ParseHad(line + 4, leaf, was, &rel) && strlen(rel) < sizeof(putPath);
            if (put) strcpy(putPath, rel);
            continue;
        }
        const bool ini = strncmp(line, "ini=", 4u) == 0;
        if (!ini && strncmp(line, "new=", 4u) != 0) continue;
        const bool known = put && strcmp(Set_PathOf(line + 4), putPath) == 0;
        if (!ini && !known) continue;
        if (ini) ok = Set_ParseHad(line + 4, leaf, prev, &rel);
        else rel = line + 4;
        if (!ok || !Set_Join(root, rel, dst, sizeof(dst)) || Set_Away(fs, rel, dst)) { ok = false; break; }
        FileTxn_Recover(fs, dst);
        if (!fs.Exists(dst)) continue;
        if (!fs.Digest(dst, is)) { ok = false; break; }
        if (is.size == 0ul || (known && is.size == was.size && is.crc == was.crc) ||
            (ini && is.size == prev.size && is.crc == prev.crc)) continue;

        // Cambiado despues de instalar.
        value[0] = '\0';
        LaunchIniSpots s;
        const char* text = NULL;
        if (FileTxn_ReadText(dst, now, kSetIniMax) == TXN_READ_OK && strlen(now) == is.size && !LaunchIni_IsUtf16(now)) {
            if (ini && Set_BackupFile(root, backup, leaf, file, sizeof(file)) &&
                FileTxn_ReadText(file, old, kSetIniMax) == TXN_READ_OK) {
                LaunchIni_FindSpots(old, NULL, s);
                if (s.any) LaunchIni_TrimCopy(old + s.at, s.len, value, sizeof(value));
            }
            LaunchIni_FindSpots(now, NULL, s);
            if (!value[0] && s.any) {
                char loads[kIniValueCap];
                LaunchIni_TrimCopy(now + s.at, s.len, loads, sizeof(loads));
                Set_OldPlugin(index, loads, value, sizeof(value));
            }
            LaunchIni_FindSpots(now, value, s);
            if (!value[0] || s.loads) text = now;
            else if (LaunchIni_PointTo(now, value, edited, kSetIniMax + 512)) text = edited;
        }
        if (!text) {
            ok = Set_SaveIni(fs, dst, is);
            what |= SETI_SAVED;
            continue;
        }
        const size_t len = strlen(text);
        if (count == kSetOwnMax || next > 999 || strlen(rel) >= 200u) { ok = false; break; }
        sprintf(leaf, "%03d", next++);
        ok = Set_BackupFile(root, backup, leaf, file, sizeof(file)) && fs.Write(file, text, len) &&
             fs.Digest(file, is) && is.size == static_cast<unsigned long>(len);
        if (ok) sprintf(own + strlen(own), "own=%s|%lu|%08x|%s\r\n", leaf, is.size, is.crc, rel);
        ++count;
        what |= text == edited ? SETI_KEPT | SETI_POINTED : SETI_KEPT;
    }
    fclose(f);
    return ok && Set_WriteJournal(fs, root, "rollback", backup, build, own);
}

// Arranque del plugin. failedBoots: los ultimos arranques de ESTA compilacion no terminaron.
// Solo deshace si hay una instalacion a medias, o una recien puesta que nunca llego a
// arrancar bien; un fallo posterior a un arranque bueno no tiene pending.txt y no la toca.
// Devuelve true si se intento volver atras. mem: kSetKeepMem, solo hace falta con failedBoots.
inline bool Set_GuardBoot(FileTxnFs& fs, const char* root, const char* build, bool failedBoots, char* mem,
                          RollbackResult& out, int& what) {
    char backup[kSetNameMax], path[kSetPathMax], want[40];
    const SetState st = Set_ReadState(root, backup, sizeof(backup));
    if (st == SET_PREPARE || (st == SET_CLEAN && !failedBoots)) return false;   // lo termina el Manager
    const bool pending = st == SET_NONE || st == SET_CLEAN;
    if (pending) {
        if (!failedBoots || !Set_Join(root, SET_PENDING, path, sizeof(path)) ||
            !Set_Value(path, "build", want, sizeof(want)) || strcmp(want, build) != 0 ||
            !Set_Value(path, "backup", backup, sizeof(backup))) return false;
        FILE* f = Set_BackupFile(root, backup, "index.txt", path, sizeof(path)) ? Set_Open(path) : NULL;
        if (f) fclose(f);
        if (f && !Set_BeginRollback(fs, root, backup, build, mem, what)) { out = RB_FAILED; return true; }
    }
    out = Set_Rollback(fs, root, backup);
    if (pending && (out == RB_NO_BACKUP || out == RB_DAMAGED)) {
        // Sin copia buena no hay nada que hacer: que no se repita en cada arranque.
        if (Set_Join(root, SET_JOURNAL, path, sizeof(path))) Set_Forget(fs, path);
        if (Set_Join(root, SET_PENDING, path, sizeof(path))) Set_Forget(fs, path);
    }
    return true;
}

// Primer arranque completo de la version nueva: ya no se deshace sola.
inline bool Set_GuardStable(FileTxnFs& fs, const char* root, const char* build) {
    char path[kSetPathMax], want[40];
    if (!Set_Join(root, SET_PENDING, path, sizeof(path)) || !Set_Value(path, "build", want, sizeof(want)) ||
        strcmp(want, build) != 0) return false;
    Set_Forget(fs, path);
    return true;
}
