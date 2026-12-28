// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// config.ini: mezcla el texto recien generado con el que habia en disco sin
// perder claves, comentarios ni secciones que esta version no conozca (6.0 fase
// 7). Cabecera pura, compartida por el plugin, el Manager y las pruebas host.

#include <stddef.h>
#include <string.h>

// Ultima linea de los archivos escritos por 6.0: permite saber si un .new que
// quedo de un guardado cortado esta completo. Las versiones viejas la ignoran.
static const char kConfigEndMarker[] = "config_end=1";

// Clave de una linea "clave=valor" (sin espacios). Falso en comentarios,
// secciones y lineas sin '='.
inline bool ConfigMerge_Key(const char* line, size_t len, const char** key, size_t* keyLen) {
    size_t i = 0;
    while (i < len && (line[i] == ' ' || line[i] == '\t')) ++i;
    if (i >= len || line[i] == ';' || line[i] == '#' || line[i] == '[') return false;
    const size_t start = i;
    while (i < len && line[i] != '=') ++i;
    if (i >= len) return false;
    size_t end = i;
    while (end > start && (line[end - 1u] == ' ' || line[end - 1u] == '\t')) --end;
    if (end == start) return false;
    *key = line + start;
    *keyLen = end - start;
    return true;
}

inline const char* ConfigMerge_NextLine(const char* p, size_t* len) {
    const char* nl = strchr(p, '\n');
    size_t n = nl ? static_cast<size_t>(nl - p) : strlen(p);
    if (n > 0u && p[n - 1u] == '\r') --n;
    *len = n;
    return nl ? nl + 1 : p + strlen(p);
}

// Linea de 'text' con esa clave, o NULL.
inline const char* ConfigMerge_Find(const char* text, const char* key, size_t keyLen, size_t* lineLen) {
    const char* p = text;
    while (p && *p) {
        size_t len = 0;
        const char* next = ConfigMerge_NextLine(p, &len);
        const char* k = NULL;
        size_t kl = 0;
        if (ConfigMerge_Key(p, len, &k, &kl) && kl == keyLen && memcmp(k, key, kl) == 0) {
            *lineLen = len;
            return p;
        }
        p = next;
    }
    return NULL;
}

inline bool ConfigMerge_Put(char* out, size_t cap, size_t& pos, const char* s, size_t n) {
    if (pos + n + 3u > cap) return false;
    memcpy(out + pos, s, n);
    pos += n;
    out[pos++] = '\r';
    out[pos++] = '\n';
    out[pos] = '\0';
    return true;
}

// generated: lineas "clave=valor" que esta version quiere escribir.
// ownedPrefix (o NULL): claves de esa familia que ya no esten en generated se
// borran (saved_* de un dispositivo olvidado). El plugin pasa "saved_"; quien
// solo cambia unas claves sueltas pasa NULL y todo lo demas se conserva.
// Devuelve falso si no cabe: entonces no se debe escribir nada.
inline bool ConfigMerge_Build(const char* oldText, const char* generated,
                              const char* ownedPrefix, char* out, size_t cap) {
    if (!generated || !out || cap < 16u) return false;
    size_t pos = 0;
    out[0] = '\0';
    const size_t endKeyLen = strlen(kConfigEndMarker) - 2u;
    const size_t ownedLen = ownedPrefix ? strlen(ownedPrefix) : 0u;
    const char* p = oldText ? oldText : "";
    while (*p) {
        size_t len = 0;
        const char* next = ConfigMerge_NextLine(p, &len);
        const char* k = NULL;
        size_t kl = 0;
        if (ConfigMerge_Key(p, len, &k, &kl)) {
            size_t tmp = 0;
            const bool isEnd = (kl == endKeyLen && memcmp(k, kConfigEndMarker, kl) == 0);
            const char* gen = isEnd ? NULL : ConfigMerge_Find(generated, k, kl, &tmp);
            if (isEnd) {
                // se vuelve a poner al final
            } else if (gen) {
                // Claves repetidas: solo la primera, con el valor nuevo.
                if (!ConfigMerge_Find(out, k, kl, &len)) {
                    if (!ConfigMerge_Put(out, cap, pos, gen, tmp)) return false;
                }
            } else if (!(ownedLen && kl >= ownedLen && memcmp(k, ownedPrefix, ownedLen) == 0)) {
                if (!ConfigMerge_Put(out, cap, pos, p, len)) return false;
            }
        } else if (len > 0u) {
            if (!ConfigMerge_Put(out, cap, pos, p, len)) return false;
        }
        p = next;
    }
    p = generated;
    while (*p) {
        size_t len = 0;
        const char* next = ConfigMerge_NextLine(p, &len);
        const char* k = NULL;
        size_t kl = 0;
        size_t tmp = 0;
        const bool hasKey = ConfigMerge_Key(p, len, &k, &kl);
        bool present = false;
        if (hasKey) present = ConfigMerge_Find(out, k, kl, &tmp) != NULL;
        else if (len > 0u) present = strstr(out, "[") != NULL;   // cabecera ya presente
        if (!present && len > 0u) {
            if (!ConfigMerge_Put(out, cap, pos, p, len)) return false;
        }
        p = next;
    }
    return ConfigMerge_Put(out, cap, pos, kConfigEndMarker, strlen(kConfigEndMarker));
}

// El archivo termina con la marca: no esta cortado.
inline bool ConfigMerge_IsComplete(const char* text) {
    if (!text) return false;
    size_t n = strlen(text);
    while (n > 0u && (text[n - 1u] == '\n' || text[n - 1u] == '\r')) --n;
    const size_t m = strlen(kConfigEndMarker);
    return n >= m && memcmp(text + n - m, kConfigEndMarker, m) == 0 &&
           (n == m || text[n - m - 1u] == '\n');
}
