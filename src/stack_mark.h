// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Cuanta pila ha llegado a usar un hilo: se rellena con un patron lo que queda libre por
// debajo y luego se mira hasta donde se ha pisado. Solo lo hace el propio hilo sobre su
// pila, nunca otro: la de un hilo que termino ya no existe. Logica pura; los limites
// (StackBase y StackLimit del PCR) los lee health.cpp.

#include <stddef.h>
#include "health_policy.h"

// Los hilos con latido y, detras, los que no lo tienen.
enum HealthStackId {
    HS_GUIDE = HT_COUNT, HS_WIFI_USB, HS_WIFI_AIC, HS_AIC_BOOT, HS_AJ_FILES, HS_AJ_TEAM, HS_AJ_INIT, HS_AJ_RESCAN,
    HS_TETHER,
    HS_COUNT
};

static inline const char* StackMark_Name(int id) {
    static const char* const kExtra[HS_COUNT - HT_COUNT] = {
        "guia", "wifi-usb", "wifi-aic", "aic-carga", "ampjack-archivos", "ampjack-equipo", "ampjack-inicio",
        "ampjack-barrido", "movil-usb"
    };
    if (id < HT_COUNT) return Health_ThreadName(id);
    return id < HS_COUNT ? kExtra[id - HT_COUNT] : "?";
}

static const unsigned kStackPattern   = 0x5AC3A55Au;
static const unsigned kStackMinBytes  = 0x2000u;
static const unsigned kStackMaxBytes  = 0x100000u;
static const unsigned kStackKeepBytes = 1024u;     // sin tocar por debajo del marco actual
static const int      kStackMaxStarts = 16;        // rellenos por hilo y arranque de consola

struct StackMark {
    size_t   lo, hi;            // solo las toca el propio hilo; lo == 0: sin medir ahora
    unsigned round;             // ultima peticion atendida
    int      starts;
    volatile unsigned used;     // maximo visto, en bytes; lo lee el hilo principal
    volatile unsigned total;    // 0: nunca medido
};

static inline bool StackMark_Inside(const StackMark& m, size_t sp) { return m.lo != 0u && sp >= m.lo && sp < m.hi; }

static inline bool StackMark_Plausible(size_t lo, size_t hi, size_t sp) {
    return lo != 0u && (lo & 7u) == 0u && (hi & 7u) == 0u && hi > lo && hi - lo >= kStackMinBytes &&
           hi - lo <= kStackMaxBytes && sp > lo && sp < hi;
}

// Rellena [lo, sp - kStackKeepBytes). No llama a nada: su propio marco queda en el hueco.
static inline void StackMark_Fill(size_t lo, size_t sp) {
    if (sp - lo <= kStackKeepBytes) return;
    volatile unsigned* p = reinterpret_cast<volatile unsigned*>(lo);
    volatile unsigned* const end = reinterpret_cast<volatile unsigned*>((sp - kStackKeepBytes) & ~static_cast<size_t>(7u));
    while (p < end) *p++ = kStackPattern;
}

static inline unsigned StackMark_Used(size_t lo, size_t hi) {
    const volatile unsigned* p = reinterpret_cast<const volatile unsigned*>(lo);
    const volatile unsigned* const end = reinterpret_cast<const volatile unsigned*>(hi);
    while (p < end && *p == kStackPattern) ++p;
    return static_cast<unsigned>(hi - reinterpret_cast<size_t>(p));
}

static inline void StackMark_Begin(StackMark& m, size_t lo, size_t hi) {
    m.lo = lo;
    m.hi = hi;
    m.total = static_cast<unsigned>(hi - lo);
}

static inline void StackMark_Read(StackMark& m) {
    const unsigned now = StackMark_Used(m.lo, m.hi);
    if (now > m.used) m.used = now;
}

// "principal=5120/65536 ...": bytes usados y totales de los hilos medidos.
static inline void StackMark_Format(const StackMark* m, char* out, size_t cap) {
    size_t used = 0u;
    out[0] = '\0';
    for (int i = 0; i < HS_COUNT; ++i) {
        const unsigned total = m[i].total, top = m[i].used;
        if (total == 0u || top == 0u) continue;
        const int n = _snprintf(out + used, cap - used - 1u, "%s%s=%u/%u", used ? " " : "", StackMark_Name(i), top, total);
        if (n <= 0 || used + static_cast<size_t>(n) >= cap - 1u) { out[used] = '\0'; break; }
        used += static_cast<size_t>(n);
    }
    out[cap - 1u] = '\0';
}
