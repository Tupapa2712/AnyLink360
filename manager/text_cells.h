// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string.h>

// Ancho y corte del texto en medias celdas: una letra latina ocupa dos; una china, tres, o
// cuatro en la maqueta compacta, donde la letra es mas alta que ancha (Manager_WideHalves).

// U+3000..U+9FFF y las formas anchas U+FF00..U+FF60, en UTF-8.
static inline bool Text_Wide(const char* p) {
    const unsigned char b0 = static_cast<unsigned char>(p[0]);
    if (b0 < 0xE3u || (b0 > 0xE9u && b0 != 0xEFu)) return false;
    const unsigned char b1 = static_cast<unsigned char>(p[1]);
    if ((b1 & 0xC0u) != 0x80u) return false;
    const unsigned char b2 = static_cast<unsigned char>(p[2]);
    if ((b2 & 0xC0u) != 0x80u) return false;
    return b0 != 0xEFu || b1 == 0xBCu || (b1 == 0xBDu && b2 <= 0xA0u);
}

static inline const char* Text_Next(const char* p) {
    ++p;
    while ((*p & 0xC0) == 0x80) ++p;
    return p;
}

static inline int Text_Halves(const char* p, int wide) { return Text_Wide(p) ? wide : 2; }

static inline int Text_SpanHalves(const char* p, const char* end, int wide) {
    int n = 0;
    for (; p < end && *p; p = Text_Next(p)) n += Text_Halves(p, wide);
    return n;
}

static inline bool Text_OneOf(const char* p, const char* list) {
    for (; *list; list += 3) if (memcmp(p, list, 3) == 0) return true;
    return false;
}

// El chino no lleva espacios: la linea se puede partir junto a cualquier letra ancha, sin dejar un
// signo de cierre al principio ni uno de apertura al final.
static inline bool Text_BreakBefore(const char* line, const char* q) {
    const bool next = Text_Wide(q), prev = q - line >= 3 && Text_Wide(q - 3);
    if (q <= line || !*q || (!next && !prev)) return false;
    // ， 。 、 ： ； ！ ？ ） 》 】
    if (next ? Text_OneOf(q, "\xEF\xBC\x8C\xE3\x80\x82\xE3\x80\x81\xEF\xBC\x9A\xEF\xBC\x9B\xEF\xBC\x81\xEF\xBC\x9F\xEF\xBC\x89\xE3\x80\x8B\xE3\x80\x91")
             : strchr(".,:;!?)]%\"", *q) != NULL) return false;
    // （ 《 【
    return prev ? !Text_OneOf(q - 3, "\xEF\xBC\x88\xE3\x80\x8A\xE3\x80\x90") : strchr("([\"", q[-1]) == NULL;
}
