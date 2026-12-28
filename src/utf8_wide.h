// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stddef.h>

// Texto UTF-8/ASCII (nombres de dispositivo, MAC) a UTF-16 para los avisos de la
// consola y los dialogos de la Guia. Copiar byte a byte convierte un nombre como
// "Mando de Jose" con acento en letras sueltas. Solo BMP; las secuencias
// invalidas y los caracteres de control salen como '?'. Siempre termina en cero.
inline void Utf8ToWideSafe(wchar_t* dst, size_t cap, const char* src) {
    if (!dst || cap == 0u) return;
    size_t o = 0u;
    if (src) {
        const unsigned char* p = reinterpret_cast<const unsigned char*>(src);
        while (*p != 0u && o + 1u < cap) {
            unsigned long cp = 0xFFFDu;
            unsigned len = 1u;
            const unsigned char c = *p;
            if (c < 0x80u) {
                cp = c;
            } else if ((c & 0xE0u) == 0xC0u && (p[1] & 0xC0u) == 0x80u) {
                cp = ((c & 0x1Fu) << 6) | (p[1] & 0x3Fu);
                len = 2u;
            } else if ((c & 0xF0u) == 0xE0u && (p[1] & 0xC0u) == 0x80u && (p[2] & 0xC0u) == 0x80u) {
                cp = ((c & 0x0Fu) << 12) | ((p[1] & 0x3Fu) << 6) | (p[2] & 0x3Fu);
                len = 3u;
            } else if ((c & 0xF8u) == 0xF0u && (p[1] & 0xC0u) == 0x80u &&
                       (p[2] & 0xC0u) == 0x80u && (p[3] & 0xC0u) == 0x80u) {
                cp = 0xFFFDu; // fuera del BMP: no representable en un wchar_t
                len = 4u;
            }
            if (cp < 0x20u || cp == 0xFFFDu || cp > 0xFFFFu) cp = L'?';
            dst[o++] = static_cast<wchar_t>(cp);
            p += len;
        }
    }
    dst[o] = L'\0';
}
