// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stddef.h>
#include "ampjack/xbox360/hud_cjk_map.h"

// Texto UTF-16 a los codigos de la fuente 5x7 del HUD (ampjack\xbox360\hud_text.h): solo
// mayusculas, 0x80 + k es el glifo k de HT_FONT y las letras cirilicas iguales a una latina
// usan esa. Lo que la fuente no tiene sale como '?'. test_guide_nav.cpp compara la tabla.
inline unsigned char HudFont_Code(wchar_t w) {
    // Glifo de HT_FONT en ese orden; 0x80, el primero.
    static const unsigned short kGlyphs[] = {
        0x0027, 0x002C, 0x00C1, 0x00C0, 0x00C3, 0x00C4, 0x00C9, 0x00CA, 0x00CD, 0x00D3,
        0x00D5, 0x00D6, 0x00DA, 0x00DC, 0x0106, 0x015A, 0x0179, 0x017B, 0x00C7, 0x0104,
        0x0118, 0x0141, 0x0411, 0x0413, 0x0414, 0x0416, 0x0417, 0x0418, 0x0419, 0x041B,
        0x041F, 0x0423, 0x0424, 0x0427, 0x0428, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E,
        0x042F, 0x00D1, 0x00C8, 0x00D4, 0x0143, 0x0426, 0x0429, 0x003F, 0x0028, 0x0029, 0x005F,
        0x00C6, 0x00D8, 0x00C5
    };
    // Parejas: letra sin glifo propio y la que se le parece.
    static const unsigned short kLike[] = {
        0x0410, 'A', 0x0412, 'B', 0x0415, 'E', 0x0401, 'E', 0x041A, 'K', 0x041C, 'M', 0x041D, 'H',
        0x041E, 'O', 0x0420, 'P', 0x0421, 'C', 0x0422, 'T', 0x0425, 'X', 0x0406, 'I',
        0x00C2, 'A', 0x00CB, 'E', 0x00CC, 'I', 0x00CE, 'I', 0x00CF, 'I', 0x00D2, 'O',
        0x00D9, 'U', 0x00DB, 'U', 0x00DF, 'B', 0x2013, '-', 0x2014, '-', 0x2026, '.',
        0x005B, '(', 0x005D, ')', 0x00A0, ' ', '\n', ' '
    };
    unsigned c = static_cast<unsigned>(w) & 0xFFFFu;
    if (c >= 'a' && c <= 'z') c -= 32u;
    else if (c >= 0x00E0u && c <= 0x00FEu && c != 0x00F7u) c -= 32u;
    else if (c >= 0x0430u && c <= 0x044Fu) c -= 32u;
    else if (c == 0x0451u) c = 0x0401u;
    else if (c == 0x2019u || c == 0x0060u) c = '\'';
    else if (c == 0x0142u || c == 0x0144u || c == 0x017Au || c == 0x017Cu) --c;
    else if (c == 0x0105u || c == 0x0107u || c == 0x0119u || c == 0x015Bu) --c;
    for (unsigned i = 0u; i < sizeof(kLike) / sizeof(kLike[0]); i += 2u) {
        if (kLike[i] == c) { c = kLike[i + 1u]; break; }
    }
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ') return static_cast<unsigned char>(c);
    for (const char* p = "-%+:/.<>"; *p; ++p) {
        if (c == static_cast<unsigned char>(*p)) return static_cast<unsigned char>(c);
    }
    for (unsigned k = 0u; k < sizeof(kGlyphs) / sizeof(kGlyphs[0]); ++k) {
        if (kGlyphs[k] == c) return static_cast<unsigned char>(0x80u + k);
    }
    return 0xAFu; // ?
}

// Letra china de hud_cjk.h, o -1.
inline int HudFont_Cjk(wchar_t w) {
    int lo = 0, hi = static_cast<int>(sizeof(kHudCjkCp) / sizeof(kHudCjkCp[0])) - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (kHudCjkCp[mid] == w) return mid;
        if (kHudCjkCp[mid] < w) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}

// Anade src detras de lo que ya haya en dst (cadena terminada en cero).
inline void HudFont_Add(char* dst, size_t cap, const wchar_t* src) {
    if (!dst || cap == 0u || !src) return;
    size_t n = 0u;
    while (n + 1u < cap && dst[n]) ++n;
    for (; *src && n + 1u < cap; ++src) {
        if (*src == 0x00BF || *src == 0x00A1) continue; // signos de apertura
        const int han = HudFont_Cjk(*src);
        if (han >= 0) {     // dos bytes, dos huecos: entera o nada
            if (n + 2u >= cap) break;
            dst[n++] = static_cast<char>(0xC0 | (han >> 7));
            dst[n++] = static_cast<char>(0x80 | (han & 0x7F));
            continue;
        }
        dst[n++] = static_cast<char>(HudFont_Code(*src));
    }
    dst[n] = '\0';
}
