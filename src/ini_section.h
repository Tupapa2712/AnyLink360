// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Linea "[seccion]  ; comentario": donde acaba la seccion. b y e son la linea sin blancos
// en los bordes. Si detras del corchete hay algo que no es un comentario, devuelve e y el
// lector la rechaza entera.
static inline const char* IniSection_End(const char* b, const char* e) {
    const char* p = b;
    while (p < e && *p != ']') ++p;
    if (p == e) return e;
    const char* const close = ++p;
    while (p < e && (*p == ' ' || *p == '\t' || *p == '\r')) ++p;
    return p == e || *p == ';' || *p == '#' ? close : e;
}
