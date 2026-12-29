// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "cjk_trad.h"

// Los avisos y los cuadros los pinta la consola con su fuente. Solo la del idioma chino simplificado
// trae todas las letras simplificadas; con los demas idiomas carga la tradicional o la japonesa, y a
// esas les faltan muchas. Ahi se escriben en tradicional, que esta en las dos.
enum { CONSOLE_LANG_SCHINESE = 0x11 };

inline void Cjk_ToTraditional(wchar_t* text) {
    const int n = static_cast<int>(sizeof(kCjkTrad) / sizeof(kCjkTrad[0]));
    for (; *text; ++text) {
        const unsigned c = static_cast<unsigned>(*text) & 0xFFFFu;
        if (c < 0x4E00u || c > 0x9FFFu) continue;
        int lo = 0, hi = n - 1;
        while (lo <= hi) {
            const int mid = (lo + hi) / 2;
            if (kCjkTrad[mid][0] == c) { *text = static_cast<wchar_t>(kCjkTrad[mid][1]); break; }
            if (kCjkTrad[mid][0] < c) lo = mid + 1; else hi = mid - 1;
        }
    }
}
