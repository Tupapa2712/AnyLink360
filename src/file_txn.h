// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Sustitucion de archivos sin dejar nunca el destino a medias (6.0 fase 7).
// Cabecera pura (CRT), compartida por el plugin, el Manager y las pruebas host.
//
// Orden: copia a <dst>.new -> se comprueban tamano y hash -> copia .bak del
// destino -> <dst> pasa a <dst>.old -> <dst>.new pasa a <dst> -> comprobacion ->
// se borra <dst>.old. Ante cualquier fallo el destino anterior queda o vuelve.
// El destino no se abre nunca para escribir (salvo si no se puede renombrar).

#include <stddef.h>
#include <stdio.h>
#include <string.h>

enum TxnResult {
    TXN_OK = 0,
    TXN_SOURCE_MISSING,       // no hay origen, esta vacio o no se puede leer
    TXN_COPY_FAILED,          // no se pudo escribir la copia (disco lleno...)
    TXN_VERIFY_FAILED,        // la copia no coincide con el origen
    TXN_BACKUP_FAILED,        // no se pudo hacer el .bak; no se toco el destino
    TXN_SWAP_FAILED,          // no se pudo sustituir; el destino anterior sigue
    TXN_RESTORE_FAILED        // fallo y ademas no se pudo restaurar: usar .bak
};

inline const char* TxnResultName(TxnResult r) {
    static const char* const kNames[] = {
        "OK", "SOURCE_MISSING", "COPY_FAILED", "VERIFY_FAILED",
        "BACKUP_FAILED", "SWAP_FAILED", "RESTORE_FAILED"
    };
    return (r >= TXN_OK && r <= TXN_RESTORE_FAILED) ? kNames[r] : "?";
}

struct FileDigest {
    unsigned long size;
    unsigned int  crc;
};

// FATX admite nombres de 42 caracteres: si <leaf><suffix> no cabe se recorta leaf.
static const size_t kFatxNameMax = 42u;

inline bool FileTxn_Sidecar(const char* path, const char* suffix, char* out, size_t cap) {
    if (!path || !suffix || !out || cap == 0u) return false;
    const char* leaf = path;
    for (const char* p = path; *p; ++p) {
        if (*p == '\\' || *p == '/' || *p == ':') leaf = p + 1;
    }
    const size_t dirLen = static_cast<size_t>(leaf - path);
    const size_t sufLen = strlen(suffix);
    size_t leafLen = strlen(leaf);
    if (leafLen == 0u || sufLen >= kFatxNameMax) return false;
    if (leafLen + sufLen > kFatxNameMax) leafLen = kFatxNameMax - sufLen;
    if (dirLen + leafLen + sufLen + 1u > cap) return false;
    memcpy(out, path, dirLen + leafLen);
    memcpy(out + dirLen + leafLen, suffix, sufLen + 1u);
    return true;
}

// Sistema de archivos sobre stdio. Las pruebas heredan de el para provocar fallos.
class FileTxnFs {
public:
    // Sin destructor virtual a proposito: se usa como objeto local dentro de
    // funciones con __try (C2712) y nunca se borra por puntero a la base.

    virtual bool Exists(const char* path) {
        FILE* f = fopen(path, "rb");
        if (!f) return false;
        fclose(f);
        return true;
    }

    virtual bool Digest(const char* path, FileDigest& out) {
        out.size = 0ul;
        out.crc = 0xFFFFFFFFu;
        FILE* f = fopen(path, "rb");
        if (!f) return false;
        unsigned char buf[4096];
        for (;;) {
            const size_t n = fread(buf, 1u, sizeof(buf), f);
            if (n == 0u) break;
            for (size_t i = 0; i < n; ++i) {
                out.crc ^= buf[i];
                for (int b = 0; b < 8; ++b) {
                    out.crc = (out.crc >> 1) ^ (0xEDB88320u & (0u - (out.crc & 1u)));
                }
            }
            out.size += static_cast<unsigned long>(n);
        }
        const bool ok = !ferror(f);
        fclose(f);
        return ok;
    }

    virtual bool Copy(const char* src, const char* dst) {
        FILE* in = fopen(src, "rb");
        if (!in) return false;
        FILE* outF = fopen(dst, "wb");
        if (!outF) { fclose(in); return false; }
        unsigned char buf[4096];
        bool ok = true;
        for (;;) {
            const size_t n = fread(buf, 1u, sizeof(buf), in);
            if (n == 0u) break;
            if (fwrite(buf, 1u, n, outF) != n) { ok = false; break; }
        }
        if (ferror(in)) ok = false;
        if (fflush(outF) != 0) ok = false;
        if (fclose(outF) != 0) ok = false;
        fclose(in);
        return ok;
    }

    virtual bool Write(const char* path, const void* data, size_t len) {
        FILE* f = fopen(path, "wb");
        if (!f) return false;
        bool ok = (len == 0u) || (fwrite(data, 1u, len, f) == len);
        if (fflush(f) != 0) ok = false;
        if (fclose(f) != 0) ok = false;
        return ok;
    }

    virtual bool Rename(const char* from, const char* to) { return rename(from, to) == 0; }
    virtual bool Remove(const char* path) { return remove(path) == 0; }
    // La unidad de esa ruta esta puesta. Solo se pregunta por unidades que no son la de AnyLink.
    virtual bool Mounted(const char*) { return true; }
};

inline bool FileTxn_SameDigest(FileTxnFs& fs, const char* path, const FileDigest& want) {
    FileDigest d;
    return fs.Digest(path, d) && d.size == want.size && d.crc == want.crc;
}

// Deshace un intercambio cortado a medias (apagon entre los dos renombrados).
inline void FileTxn_Recover(FileTxnFs& fs, const char* dst) {
    char oldPath[300];
    if (!FileTxn_Sidecar(dst, ".old", oldPath, sizeof(oldPath))) return;
    if (!fs.Exists(oldPath)) return;
    if (!fs.Exists(dst)) fs.Rename(oldPath, dst);
    else fs.Remove(oldPath);
}

// Copia src sobre dst. keepBak deja <dst>.bak con el contenido anterior.
inline TxnResult FileTxn_Replace(FileTxnFs& fs, const char* src, const char* dst, bool keepBak) {
    if (!src || !dst || !src[0] || !dst[0]) return TXN_SOURCE_MISSING;
    char newPath[300], oldPath[300], bakPath[300], bakNew[300];
    if (!FileTxn_Sidecar(dst, ".new", newPath, sizeof(newPath)) ||
        !FileTxn_Sidecar(dst, ".old", oldPath, sizeof(oldPath)) ||
        !FileTxn_Sidecar(dst, ".bak", bakPath, sizeof(bakPath)) ||
        !FileTxn_Sidecar(dst, ".bnw", bakNew, sizeof(bakNew))) {
        return TXN_COPY_FAILED;
    }
    FileDigest want;
    if (!fs.Digest(src, want) || want.size == 0ul) return TXN_SOURCE_MISSING;
    if (strcmp(src, dst) == 0) return TXN_OK;

    FileTxn_Recover(fs, dst);
    fs.Remove(newPath);
    if (!fs.Copy(src, newPath)) { fs.Remove(newPath); return TXN_COPY_FAILED; }
    if (!FileTxn_SameDigest(fs, newPath, want)) { fs.Remove(newPath); return TXN_VERIFY_FAILED; }

    const bool had = fs.Exists(dst);
    FileDigest prev;
    prev.size = 0ul;
    prev.crc = 0u;
    if (had && !fs.Digest(dst, prev)) { fs.Remove(newPath); return TXN_BACKUP_FAILED; }
    if (had && keepBak) {
        fs.Remove(bakNew);
        if (!fs.Copy(dst, bakNew) || !FileTxn_SameDigest(fs, bakNew, prev)) {
            fs.Remove(bakNew);
            fs.Remove(newPath);
            return TXN_BACKUP_FAILED;
        }
        fs.Remove(bakPath);
        if (!fs.Rename(bakNew, bakPath)) {
            fs.Remove(bakNew);
            fs.Remove(newPath);
            return TXN_BACKUP_FAILED;
        }
    }

    if (had) {
        if (!fs.Rename(dst, oldPath)) {
            // Archivo en uso que no admite renombrar: sobrescribir en el sitio,
            // con la copia anterior a mano para volver.
            if (!keepBak && !fs.Copy(dst, bakPath)) {
                fs.Remove(bakPath);
                fs.Remove(newPath);
                return TXN_BACKUP_FAILED;
            }
            const bool copied = fs.Copy(newPath, dst) && FileTxn_SameDigest(fs, dst, want);
            fs.Remove(newPath);
            if (copied) {
                if (!keepBak) fs.Remove(bakPath);
                return TXN_OK;
            }
            if (FileTxn_SameDigest(fs, dst, prev)) return TXN_SWAP_FAILED;
            if (fs.Copy(bakPath, dst) && FileTxn_SameDigest(fs, dst, prev)) return TXN_SWAP_FAILED;
            return TXN_RESTORE_FAILED;
        }
    }
    if (!fs.Rename(newPath, dst)) {
        fs.Remove(newPath);
        if (had && !fs.Rename(oldPath, dst)) return TXN_RESTORE_FAILED;
        return TXN_SWAP_FAILED;
    }
    if (!FileTxn_SameDigest(fs, dst, want)) {
        fs.Remove(dst);
        if (had && !fs.Rename(oldPath, dst)) return TXN_RESTORE_FAILED;
        return TXN_VERIFY_FAILED;
    }
    if (had) fs.Remove(oldPath);
    return TXN_OK;
}

// Igual que Replace, con el contenido en memoria.
inline TxnResult FileTxn_WriteBuffer(FileTxnFs& fs, const char* dst, const void* data,
                                     size_t len, bool keepBak) {
    char src[300];
    if (!dst || !data || len == 0u || !FileTxn_Sidecar(dst, ".src", src, sizeof(src))) {
        return TXN_SOURCE_MISSING;
    }
    if (!fs.Write(src, data, len)) { fs.Remove(src); return TXN_COPY_FAILED; }
    FileDigest d;
    if (!fs.Digest(src, d) || d.size != static_cast<unsigned long>(len)) {
        fs.Remove(src);
        return TXN_VERIFY_FAILED;
    }
    const TxnResult r = FileTxn_Replace(fs, src, dst, keepBak);
    fs.Remove(src);
    return r;
}

enum TxnReadResult { TXN_READ_OK = 0, TXN_READ_MISSING, TXN_READ_TOO_BIG, TXN_READ_ERROR };

// Lee un texto completo. Nunca devuelve una version recortada como buena: quien
// reescriba el archivo perderia la cola.
inline TxnReadResult FileTxn_ReadText(const char* path, char* out, size_t cap) {
    if (!path || !out || cap < 2u) return TXN_READ_ERROR;
    out[0] = '\0';
    FILE* f = fopen(path, "rb");
    if (!f) return TXN_READ_MISSING;
    const size_t n = fread(out, 1u, cap - 1u, f);
    out[n] = '\0';
    const bool err = ferror(f) != 0;
    const bool more = !err && (n == cap - 1u) && (fgetc(f) != EOF);
    fclose(f);
    if (err) { out[0] = '\0'; return TXN_READ_ERROR; }
    if (more) { out[0] = '\0'; return TXN_READ_TOO_BIG; }
    return TXN_READ_OK;
}

// config.ini: escribe <path>.new completo, lo comprueba y lo renombra. Si se
// corta entre medias, quien lee usa el .new (ver config_merge.h).
inline bool FileTxn_WriteConfig(FileTxnFs& fs, const char* path, const void* data, size_t len) {
    char newPath[300];
    if (!path || !data || len == 0u || !FileTxn_Sidecar(path, ".new", newPath, sizeof(newPath))) {
        return false;
    }
    fs.Remove(newPath);
    FileDigest d;
    if (!fs.Write(newPath, data, len) || !fs.Digest(newPath, d) ||
        d.size != static_cast<unsigned long>(len)) {
        fs.Remove(newPath);
        return false;
    }
    fs.Remove(path);
    if (fs.Rename(newPath, path)) return true;
    if (!fs.Write(path, data, len)) return false;   // el .new completo se queda
    fs.Remove(newPath);
    return true;
}
