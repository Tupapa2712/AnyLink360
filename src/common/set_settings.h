// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Restaurar la configuracion (X6). El plugin guarda sus ajustes desde memoria, asi que
// nadie los cambia con el en marcha: el Manager deja los archivos ya terminados en
//   \AnyLink\update\settings\000, 001... + index.txt
// y el plugin los pone en su sitio en el siguiente arranque, antes de leer ninguno.
//
//   index.txt:  put=NNN|tamano|crc|ruta     archivo que se sustituye
//               add=NNN|tamano|crc|ruta     no existia al prepararlo
//               end=1
//
// El indice se escribe el ultimo: sin el no hay nada que hacer. Solo se cambian nombres
// dentro de la misma unidad, asi que no hace falta sitio, y el anterior espera al lado
// como .old hasta que estan todos. Un corte en cualquier punto se termina, o se deshace, en
// el arranque siguiente; como se hace antes de leer nada, nadie ve una mezcla.
//
// Al acabar, el indice pasa a llamarse done.txt (o undone.txt) y solo entonces se limpia: desde
// ahi el plugin ya usa y cambia esos archivos, y el indice no puede volver a mandar sobre ellos.

#include "set_rollback.h"

#define SET_DIR_SETTINGS SET_DIR_UPDATE "\\settings"
enum { kSetSettingsMax = 500 };

enum SettingsResult {
    SETS_NOTHING = 0,
    SETS_DONE,
    SETS_UNDONE,        // no se pudo o estaba danado: todo como antes
    SETS_FAILED         // tampoco se pudo deshacer: se reintenta en el siguiente arranque
};

inline bool Set_SettingsFile(const char* root, const char* leaf, char* out, size_t cap) {
    return Set_Join(root, SET_DIR_SETTINGS "\\", out, cap - 12u) && strlen(leaf) < 12u && strcat(out, leaf) != NULL;
}

// pass 0: comprobar; 1: cambiar; 2: comprobar lo cambiado; 3: deshacer; 4: limpiar tras cambiar;
// 5: limpiar tras deshacer. list: el indice, con el nombre que toque.
inline bool Set_SettingsPass(FileTxnFs& fs, const char* appsDir, const char* root, const char* list, int pass) {
    char path[kSetPathMax], dst[kSetPathMax], old[kSetPathMax + 8], line[kSetLineMax], leaf[4];
    const char* const base = appsDir + strlen(root);        // "\Apps\AnyLink 360"
    const size_t n = strlen(base);
    FILE* f = Set_SettingsFile(root, list, path, sizeof(path)) ? Set_Open(path) : NULL;
    if (!f) return false;
    bool ok = true;
    while (Set_Line(f, line)) {
        const bool add = strncmp(line, "add=", 4u) == 0;
        const char* rel = NULL;
        FileDigest d;
        if (!add && strncmp(line, "put=", 4u) != 0) continue;
        if (!Set_ParseHad(line + 4, leaf, d, &rel) || strncmp(rel, base, n) != 0 || rel[n] != '\\' ||
            !Set_Join(root, rel, dst, sizeof(dst)) || !FileTxn_Sidecar(dst, ".old", old, sizeof(old)) ||
            !Set_SettingsFile(root, leaf, path, sizeof(path))) {
            if (pass >= 3) continue;        // no se llego a usar
            ok = false;
            break;
        }
        const bool now = pass < 3 && FileTxn_SameDigest(fs, dst, d);
        if (pass == 0) ok = now || FileTxn_SameDigest(fs, path, d);
        else if (pass == 2) ok = now;
        else if (pass == 1 && !now) {
            FileTxn_Recover(fs, dst);
            ok = (!fs.Exists(dst) || fs.Rename(dst, old)) && fs.Rename(path, dst);
        } else if (pass == 3) {
            if (fs.Exists(old)) {
                fs.Remove(dst);
                ok = fs.Rename(old, dst) && ok;
            } else if (add && !fs.Exists(path) && fs.Exists(dst)) {
                ok = fs.Remove(dst) && ok;      // el preparado ya no esta: se movio aqui
            }
        } else if (pass == 4) {
            fs.Remove(old);
            fs.Remove(path);
            // Un .new completo de un guardado cortado mandaria sobre lo restaurado.
            if (FileTxn_Sidecar(dst, ".new", old, sizeof(old))) fs.Remove(old);
        } else {
            fs.Remove(path);
        }
        if (!ok && pass < 3) break;
    }
    fclose(f);
    return ok;
}

// Termina de limpiar lo de una vez anterior. false: no habia nada.
inline bool Set_CleanSettings(FileTxnFs& fs, const char* appsDir, const char* root, bool done) {
    char path[kSetPathMax];
    const char* const list = done ? "done.txt" : "undone.txt";
    if (!Set_SettingsPass(fs, appsDir, root, list, done ? 4 : 5)) return false;
    if (Set_SettingsFile(root, list, path, sizeof(path))) fs.Remove(path);
    return true;
}

// appsDir: la carpeta de AnyLink ("Hdd1:\Apps\AnyLink 360"); root: su unidad ("Hdd1:").
// Se puede cortar y repetir en cualquier punto.
inline SettingsResult Set_ApplySettings(FileTxnFs& fs, const char* appsDir, const char* root) {
    char index[kSetPathMax], alt[kSetPathMax + 8];
    Set_CleanSettings(fs, appsDir, root, true);
    Set_CleanSettings(fs, appsDir, root, false);
    FILE* f = Set_SettingsFile(root, "index.txt", index, sizeof(index)) ? Set_Open(index) : NULL;
    if (!f) return SETS_NOTHING;
    fclose(f);
    // Un corte al escribirlo puede dejarlo solo como .new.
    if (!FileTxn_Sidecar(index, ".new", alt, sizeof(alt))) return SETS_FAILED;
    if (fs.Exists(index)) fs.Remove(alt);
    else fs.Rename(alt, index);
    if (fs.Exists(alt)) return SETS_FAILED;
    bool done = true;
    for (int pass = 0; done && pass < 3; ++pass) done = Set_SettingsPass(fs, appsDir, root, "index.txt", pass);
    if (done) done = Set_SettingsFile(root, "done.txt", alt, sizeof(alt)) && fs.Rename(index, alt);
    if (!done && !(Set_SettingsPass(fs, appsDir, root, "index.txt", 3) &&
                   Set_SettingsFile(root, "undone.txt", alt, sizeof(alt)) && fs.Rename(index, alt))) return SETS_FAILED;
    Set_CleanSettings(fs, appsDir, root, done);
    return done ? SETS_DONE : SETS_UNDONE;
}
